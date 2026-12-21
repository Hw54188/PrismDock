// XAML may install the callback and then fail while enumerating other roots.
// Keep that HRESULT separate from the health of the live taskbar subscription.
void VisualTreeWatcher::Start() {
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
        if (!m_worker) {
            HRESULT hr = HRESULT_FROM_WIN32(GetLastError());
            Wh_SetIntValue(quickSettings::shellHost ? L"QuickSettingsActivationError" : L"ActivationError", hr);
            if (module) {
                Release();
                FreeLibrary(module);
            }
        }
    }
    ReleaseSRWLockShared(&g_visualTreeWatcherLock);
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

    AcquireSRWLockShared(&g_visualTreeWatcherLock);
    const bool current = g_visualTreeWatcher.get() == this;
    if (current) {
        const bool shell = quickSettings::shellHost;
        Wh_SetIntValue(shell ? L"QuickSettingsAdviseResult" : L"DockAdviseResult", hr);
        Wh_SetIntValue(shell ? L"QuickSettingsActivationError" : L"ActivationError", FAILED(hr) ? hr : S_OK);
        if (FAILED(hr)) Wh_Log(L"AdviseVisualTreeChange returned %08X", hr);
        m_checkTaskbar = !shell && hr == E_UNEXPECTED;
    }
    ReleaseSRWLockShared(&g_visualTreeWatcherLock);
    if (!current) UnadviseVisualTreeChange();
}

void VisualTreeWatcher::ConfirmTaskbar(wux::FrameworkElement const& element) noexcept try {
    // Only a new, successfully processed Add on the actual Dock root counts.
    auto root = element.XamlRoot();
    if (!root || prism::nodes.empty()) return;
    bool surface = false, tray = false;
    for (const auto& [id, node] : prism::nodes) {
        if (node->kind != L"surface" && node->kind != L"tray") continue;
        auto e = node->weak.get();
        if (!e || e.XamlRoot() != root) continue;
        surface |= node->kind == L"surface";
        tray |= node->kind == L"tray";
    }
    if (!surface || !tray || !m_checkTaskbar.exchange(false)) return;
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
