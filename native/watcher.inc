// XAML may install the callback and then fail while enumerating other roots.
// Keep that HRESULT separate from the health of the live taskbar subscription.
PCWSTR ActivationErrorKey() {
    return quickSettings::shellHost ? L"QuickSettingsActivationError" : L"ActivationError";
}

HRESULT VisualTreeWatcher::Start() {
    HRESULT hr = E_ABORT;
    AcquireSRWLockShared(&g_visualTreeWatcherLock);
    if (g_visualTreeWatcher.get() == this) {
        // Advise dispatches synchronously to the UI threads, including SetSite's.
        // Keep the DLL mapped even if the UI dispatcher outlasts the teardown timeout.
        HMODULE module = nullptr;
        if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, L"", &module)) {
            AddRef();
            m_worker.attach(CreateThread(nullptr, 0, [](LPVOID param) -> DWORD {
                auto watcher = static_cast<VisualTreeWatcher*>(param);
                watcher->Advise();
                watcher->Release();
                FreeLibraryAndExitThread(GetCurrentModuleHandle(), 0);
            }, this, 0, nullptr));
        }
        if (m_worker) {
            hr = S_OK;
        } else {
            hr = HRESULT_FROM_WIN32(GetLastError());
            if (SUCCEEDED(hr)) hr = E_FAIL;
            Wh_SetIntValue(ActivationErrorKey(), hr);
            g_initialized = false;
            if (module) {
                Release();
                FreeLibrary(module);
            }
        }
    }
    ReleaseSRWLockShared(&g_visualTreeWatcherLock);
    return hr;
}

void VisualTreeWatcher::WaitForActivation() {
    // Only Windhawk teardown waits, never SetSite or a XAML callback.
    if (m_worker && WaitForSingleObject(m_worker.get(), kUnadvisedVisualTreeWatcherWaitTimeout) != WAIT_OBJECT_0)
        Wh_Log(L"XAML activation still pending on teardown");
}

void VisualTreeWatcher::Advise() noexcept {
    if (m_retired.load()) return;
    HRESULT hr;
    try {
        auto service = m_XamlDiagnostics.as<IVisualTreeService3>();
        g_reportCompositionDiagAsDisabled = true;
        hr = service->AdviseVisualTreeChange(this);
        // Never replay a partially delivered tree. Retry an empty enumeration
        // only once, after the service confirms it removed our subscription.
        if (hr == E_UNEXPECTED && !m_retired.load() && GetCallbackThreadIds().empty() &&
            SUCCEEDED(service->UnadviseVisualTreeChange(this))) {
            if (m_retired.load()) {
                g_reportCompositionDiagAsDisabled = false;
                return;
            }
            Wh_Log(L"Retrying empty XAML enumeration");
            hr = service->AdviseVisualTreeChange(this);
        }
        m_needsUnadvise = true;
    } catch (...) {
        hr = winrt::to_hresult();
    }
    g_reportCompositionDiagAsDisabled = false;

    // Arm before writing diagnostics. A concurrent Add publishes its proof last.
    AcquireSRWLockExclusive(&g_visualTreeWatcherLock);
    const bool current = g_visualTreeWatcher.get() == this;
    if (current) {
        const bool shell = quickSettings::shellHost;
        m_checkTaskbar = !shell && hr == E_UNEXPECTED;
        Wh_SetIntValue(shell ? L"QuickSettingsAdviseResult" : L"DockAdviseResult", hr);
        Wh_SetIntValue(ActivationErrorKey(), FAILED(hr) ? hr : S_OK);
        if (FAILED(hr)) Wh_Log(L"AdviseVisualTreeChange returned %08X", hr);
    }
    ReleaseSRWLockExclusive(&g_visualTreeWatcherLock);
    if (!current) UnadviseVisualTreeChange();
}

void VisualTreeWatcher::ConfirmTaskbar(wux::FrameworkElement const& element) noexcept try {
    // Only a new, successfully processed Add on the actual Dock root counts.
    if (!prism::isDockRoot(element.XamlRoot()) || !m_checkTaskbar.exchange(false)) return;
    AcquireSRWLockShared(&g_visualTreeWatcherLock);
    if (g_visualTreeWatcher.get() == this) {
        Wh_Log(L"Live Dock XAML updates confirmed after incomplete enumeration");
        Wh_SetIntValue(L"DockLiveAfterAdvise", 1);
        Wh_SetIntValue(L"ActivationError", S_OK);
    }
    ReleaseSRWLockShared(&g_visualTreeWatcherLock);
} catch (...) {
    Wh_Log(L"Checking taskbar XAML root failed: %08X", winrt::to_hresult());
}
