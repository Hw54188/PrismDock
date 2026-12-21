// One Windhawk entry point for the three hosts. Explorer renders the Dock,
// ShellHost renders Quick Settings, and StartMenuExperienceHost only handles
// its own CoreWindow. Each branch installs only what that host needs.
namespace prismMod {
using namespace prismConfig;

ExplorerScene explorerPrevious{};
ShellScene shellPrevious{};
StartScene startPrevious{};
int dockGeneration=0;
int shellGeneration=0;
int startGeneration=0;

bool DiagnosticsOn() {
    return Wh_GetIntSetting(L"Advanced.Diagnostics") != 0;
}
void ReportDock(bool active) {
    if (DiagnosticsOn()) {
        Wh_SetIntValue(L"DockActive", active ? 1 : 0);
        Wh_SetIntValue(L"DockGeneration", dockGeneration);
    }
}
void ReportShell(bool active) {
    if (DiagnosticsOn()) {
        Wh_SetIntValue(L"QuickSettingsActive", active ? 1 : 0);
        Wh_SetIntValue(L"QuickSettingsGeneration", shellGeneration);
    }
}
void ReportStart(bool active) {
    if (DiagnosticsOn()) {
        Wh_SetIntValue(L"StartActive", active ? 1 : 0);
        Wh_SetIntValue(L"StartGeneration", startGeneration);
    }
}

void LoadSettings() {
    g_settings.clickThroughTaskbar = false;
    g_settings.xamlDiagnosticsHandling = XamlDiagnosticsHandling::kAllow;
    quickSettings::LoadSettings();
}

void HookWindowCreation() {
    HMODULE user32Module =
        LoadLibraryExW(L"user32.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!user32Module) {
        return;
    }
    auto pCreateWindowInBand = reinterpret_cast<CreateWindowInBand_t>(
        GetProcAddress(user32Module, "CreateWindowInBand"));
    if (pCreateWindowInBand) {
        WindhawkUtils::SetFunctionHook(pCreateWindowInBand,
                                       CreateWindowInBand_Hook,
                                       &CreateWindowInBand_Original);
    }
    auto pCreateWindowInBandEx = reinterpret_cast<CreateWindowInBandEx_t>(
        GetProcAddress(user32Module, "CreateWindowInBandEx"));
    if (pCreateWindowInBandEx) {
        WindhawkUtils::SetFunctionHook(pCreateWindowInBandEx,
                                       CreateWindowInBandEx_Hook,
                                       &CreateWindowInBandEx_Original);
    }
}

void AttachExistingExplorer() {
    bool initialize = false;
    HWND hTaskbarUiWnd = GetTaskbarUiWnd();
    if (hTaskbarUiWnd) {
        Wh_Log(L"Initializing - Found DesktopWindowContentBridge window");
        initialize |= RunFromWindowThread(
            hTaskbarUiWnd, [](PVOID) { InitializeForCurrentThread(); },
            nullptr);
    }
    for (auto hXamlHostWnd : GetXamlHostWnds()) {
        Wh_Log(L"Initializing for %08X", (DWORD)(ULONG_PTR)hXamlHostWnd);
        initialize |= RunFromWindowThread(
            hXamlHostWnd, [](PVOID) { InitializeForCurrentThread(); },
            hXamlHostWnd);
    }
    if (initialize) {
        InitializeSettingsAndTap();
        ++dockGeneration;
        ReportDock(true);
    }
}

void TeardownExplorer() {
    auto unadvisedWatcher = UninitializeSettingsAndTap();
    HWND hTaskbarUiWnd = GetTaskbarUiWnd();
    if (hTaskbarUiWnd) {
        Wh_Log(L"Uninitializing - Found DesktopWindowContentBridge window");
        RunFromWindowThread(
            hTaskbarUiWnd, [](PVOID) { UninitializeForCurrentThread(); },
            nullptr);
    }
    for (auto hXamlHostWnd : GetXamlHostWnds()) {
        Wh_Log(L"Uninitializing for %08X", (DWORD)(ULONG_PTR)hXamlHostWnd);
        RunFromWindowThread(
            hXamlHostWnd, [](PVOID) { UninitializeForCurrentThread(); },
            hXamlHostWnd);
    }
    ReleaseUnadvisedVisualTreeWatcher(std::move(unadvisedWatcher));
}

void RebuildExplorer() {
    auto unadvisedWatcher = UninitializeSettingsAndTap();
    bool initialize = false;
    HWND hTaskbarUiWnd = GetTaskbarUiWnd();
    if (hTaskbarUiWnd) {
        Wh_Log(L"Reinitializing - Found DesktopWindowContentBridge window");
        initialize |= RunFromWindowThread(
            hTaskbarUiWnd,
            [](PVOID) {
                UninitializeForCurrentThread();
                InitializeForCurrentThread();
            },
            nullptr);
    }
    for (auto hXamlHostWnd : GetXamlHostWnds()) {
        Wh_Log(L"Reinitializing for %08X", (DWORD)(ULONG_PTR)hXamlHostWnd);
        initialize |= RunFromWindowThread(
            hXamlHostWnd,
            [](PVOID) {
                UninitializeForCurrentThread();
                InitializeForCurrentThread();
            },
            hXamlHostWnd);
    }
    ReleaseUnadvisedVisualTreeWatcher(std::move(unadvisedWatcher));
    if (initialize) {
        InitializeSettingsAndTap();
        ++dockGeneration;
        ReportDock(true);
    }
}

void RefreshExplorerAnchors() {
    if (auto hTaskbarUiWnd = GetTaskbarUiWnd()) {
        RunFromWindowThread(
            hTaskbarUiWnd, [](PVOID) { prism::refreshQuickSettingsAnchors(); },
            nullptr);
    }
}

bool AttachShellWindow(HWND hPanel) {
    struct Call{HWND window;bool attached=false;};
    Call call{hPanel};
    const bool ran=RunFromWindowThread(hPanel,[](PVOID parameter){
        auto& call=*static_cast<Call*>(parameter);
        call.attached=quickSettings::Attach(call.window,false);
    },&call);
    return ran && call.attached;
}

bool AttachExistingShell() {
    bool initialize = false;
    for (auto hPanel : GetXamlHostWnds()) {
        initialize |= AttachShellWindow(hPanel);
    }
    if (initialize) {
        InitializeSettingsAndTap();
        ++shellGeneration;
        ReportShell(true);
    }
    return initialize;
}

void RebuildShell() {
    auto unadvisedWatcher = UninitializeSettingsAndTap();
    bool initialize = false;
    for (auto hPanel : GetXamlHostWnds()) {
        struct Call{HWND window;bool attached=false;};
        Call call{hPanel};
        const bool ran=RunFromWindowThread(hPanel,[](PVOID parameter){
            auto& call=*static_cast<Call*>(parameter);
            UninitializeForCurrentThread();
            call.attached=quickSettings::Attach(call.window,false);
        },&call);
        initialize |= ran && call.attached;
    }
    ReleaseUnadvisedVisualTreeWatcher(std::move(unadvisedWatcher));
    if (initialize) {
        InitializeSettingsAndTap();
        ++shellGeneration;
        ReportShell(true);
    }
}

void DetachExistingShell() {
    auto unadvisedWatcher = UninitializeSettingsAndTap();
    for (auto hPanel : GetXamlHostWnds()) {
        RunFromWindowThread(
            hPanel,
            [](PVOID parameter) {
                auto window = static_cast<HWND>(parameter);
                quickSettings::Detach(window);
                UninitializeForCurrentThread();
            },
            hPanel);
    }
    ReleaseUnadvisedVisualTreeWatcher(std::move(unadvisedWatcher));
}

void RefreshShellPositions() {
    for (auto hPanel : GetXamlHostWnds()) {
        RunFromWindowThread(
            hPanel,
            [](PVOID parameter) {
                if (quickSettings::Positioned()) {
                    quickSettings::RefreshPositions();
                } else {
                    quickSettings::RestoreNativePositions();
                }
            },
            hPanel);
    }
}

bool ExplorerStyleChanged(ExplorerScene const& a, ExplorerScene const& b) {
    return a.appBackground != b.appBackground ||
           a.singleLine != b.singleLine || a.gridIcon != b.gridIcon ||
           a.glassAlpha != b.glassAlpha || a.blur != b.blur ||
           a.corner != b.corner || a.refraction != b.refraction ||
           a.dispersion != b.dispersion || a.material != b.material ||
           a.diagnostics != b.diagnostics ||
           a.measureOnly != b.measureOnly;
}

bool ShellGlassChanged(ShellScene const& a, ShellScene const& b) {
    return a.glassAlpha != b.glassAlpha || a.blur != b.blur ||
           a.corner != b.corner || a.refraction != b.refraction ||
           a.dispersion != b.dispersion || a.material != b.material;
}
}  // namespace prismMod

BOOL Wh_ModInit() {
    using namespace prismConfig;
    Wh_Log(L">");
    if (!prism::Allowed()) {
        return FALSE;
    }
    prism::shuttingDown.store(false, std::memory_order_relaxed);
    wchar_t processPath[MAX_PATH]{};
    GetModuleFileNameW(nullptr, processPath, ARRAYSIZE(processPath));
    PCWSTR processName = PathFindFileNameW(processPath);
    if (_wcsicmp(processName, L"StartMenuExperienceHost.exe") == 0) {
        host = Host::StartMenu;
    } else if (_wcsicmp(processName, L"ShellHost.exe") == 0) {
        host = Host::ShellHost;
        quickSettings::shellHost = true;
    } else {
        host = Host::Explorer;
    }
    if (host == Host::StartMenu) {
        prismMod::startPrevious = ReadStartScene();
        startScene = prismMod::startPrevious;
        prismStart::enabled = startScene.startMenu != 0;
        prismMod::ReportStart(false);
        prismMod::HookWindowCreation();
        return TRUE;
    }

    prismMod::LoadSettings();
    WindhawkUtils::SetFunctionHook(CreateWindowExW, CreateWindowExW_Hook,
                                   &CreateWindowExW_Original);
    prismMod::HookWindowCreation();

    if (host == Host::ShellHost) {
        prismMod::shellPrevious = ReadShellScene();
        shellScene = prismMod::shellPrevious;
        prismMod::ReportShell(false);
        WindhawkUtils::SetFunctionHook(SetWindowPos,
                                       quickSettings::SetWindowPosHook,
                                       &quickSettings::setWindowPosOriginal);
        return TRUE;
    }

    prismMod::explorerPrevious = ReadExplorerScene();
    explorerScene = prismMod::explorerPrevious;
    dockActive = explorerScene.dock != 0;
    prismMod::ReportDock(dockActive.load());

    HMODULE kernelBaseModule = GetModuleHandleW(L"kernelbase.dll");
    auto pKernelBaseLoadLibraryExW = reinterpret_cast<decltype(&LoadLibraryExW)>(
        GetProcAddress(kernelBaseModule, "LoadLibraryExW"));
    WindhawkUtils::SetFunctionHook(pKernelBaseLoadLibraryExW,
                                   LoadLibraryExW_Hook,
                                   &LoadLibraryExW_Original);
    auto pKernelBaseRegOpenKeyExW = reinterpret_cast<RegOpenKeyExW_t>(
        GetProcAddress(kernelBaseModule, "RegOpenKeyExW"));
    WindhawkUtils::SetFunctionHook(pKernelBaseRegOpenKeyExW,
                                   RegOpenKeyExW_Hook, &RegOpenKeyExW_Original);
    auto pKernelBaseRegQueryValueExW = reinterpret_cast<RegQueryValueExW_t>(
        GetProcAddress(kernelBaseModule, "RegQueryValueExW"));
    WindhawkUtils::SetFunctionHook(pKernelBaseRegQueryValueExW,
                                   RegQueryValueExW_Hook,
                                   &RegQueryValueExW_Original);
    HookInitializeXamlDiagnosticsExIfNeeded();
    return TRUE;
}

void Wh_ModAfterInit() {
    using namespace prismConfig;
    Wh_Log(L">");
    if (host == Host::StartMenu) {
        if (prismStart::attachExisting()) {
            ++prismMod::startGeneration;
            prismMod::ReportStart(true);
        } else prismMod::ReportStart(false);
    } else if (host == Host::ShellHost) {
        if (quickSettings::Enabled()) {
            prismMod::AttachExistingShell();
        }
    } else if (dockActive.load()) {
        prismMod::AttachExistingExplorer();
    }
}

void Wh_ModUninit() {
    using namespace prismConfig;
    Wh_Log(L">");
    prism::shuttingDown.store(true, std::memory_order_relaxed);
    if (host == Host::StartMenu) {
        prismStart::enabled = false;
        prismStart::uninitialize();
        prismMod::ReportStart(false);
        return;
    }
    if (host == Host::ShellHost) {
        quickSettings::enabled = false;
        StopImageDownloads();
        StopImageLoadRetries();
        prismMod::DetachExistingShell();
        prismMod::ReportShell(false);
        return;
    }
    quickSettings::enabled = false;
    dockActive = false;
    StopImageDownloads();
    StopImageLoadRetries();
    prismMod::TeardownExplorer();
    prismMod::ReportDock(false);
}

void Wh_ModSettingsChanged() {
    using namespace prismConfig;
    Wh_Log(L">");
    if (host == Host::StartMenu) {
        auto next = ReadStartScene();
        if (next == startScene) {
            return;
        }
        auto previous = startScene;
        startScene = next;
        const bool wasEnabled = previous.startMenu != 0;
        const bool nowEnabled = next.startMenu != 0;
        if (!nowEnabled) {
            if (wasEnabled) {
                prismStart::enabled = false;
                prismStart::uninitialize();
                prismMod::ReportStart(false);
            } else {
                prismMod::ReportStart(false);
            }
            return;
        }
        prismStart::enabled = true;
        if (!wasEnabled) {
            if(prismStart::attachExisting()){
                ++prismMod::startGeneration;
                prismMod::ReportStart(true);
            }else prismMod::ReportStart(false);
        } else {
            prismStart::settingsChanged();
            ++prismMod::startGeneration;
            prismMod::ReportStart(true);
        }
        return;
    }

    if (host == Host::ShellHost) {
        auto next = ReadShellScene();
        if (next == shellScene) {
            return;
        }
        auto previous = shellScene;
        shellScene = next;
        quickSettings::LoadSettings();
        const bool wasEnabled = previous.quickSettings != 0 &&
                                previous.measureOnly == 0;
        const bool nowEnabled = next.quickSettings != 0 &&
                                next.measureOnly == 0;
        if (!nowEnabled) {
            if (wasEnabled) {
                prismMod::DetachExistingShell();
                prismMod::ReportShell(false);
            } else {
                prismMod::ReportShell(false);
            }
            return;
        }
        if (!wasEnabled) {
            prismMod::AttachExistingShell();
            return;
        }
        if (prismMod::ShellGlassChanged(previous, next)) {
            prismMod::RebuildShell();
        } else if (previous.dock != next.dock) {
            prismMod::RefreshShellPositions();
            if (prismMod::DiagnosticsOn()) {
                prismMod::ReportShell(true);
            }
        }
        return;
    }

    auto next = ReadExplorerScene();
    if (next == explorerScene) {
        return;
    }
    auto previous = explorerScene;
    explorerScene = next;
    quickSettings::LoadSettings();
    const bool wasEnabled = previous.dock != 0;
    const bool nowEnabled = next.dock != 0;
    if (wasEnabled && !nowEnabled) {
        dockActive = false;
        prismMod::TeardownExplorer();
        prismMod::ReportDock(false);
        return;
    }
    if (!wasEnabled) {
        if (nowEnabled) {
            dockActive = true;
            prismMod::AttachExistingExplorer();
        }
        return;
    }
    if (prismMod::ExplorerStyleChanged(previous, next)) {
        prismMod::RebuildExplorer();
        return;
    }
    // Motion settings never require rebuilding glass, anchors or native layouts.
    if (previous.animation != next.animation || previous.magnify != next.magnify ||
        previous.radius != next.radius) {
        // A missed wake still picks up this version on the next frame.
        ++prism::motionVersion;
        if (auto taskbar = GetTaskbarUiWnd()) {
            RunFromWindowThread(taskbar, [](PVOID) {
                for (auto h : g_taskbarSurfaceSubclassedWindows) prism::requestFrame(h);
            }, nullptr);
        }
    }
    if (previous.quickSettings != next.quickSettings ||
        previous.measureOnly != next.measureOnly) {
        prismMod::RefreshExplorerAnchors();
    }
}
