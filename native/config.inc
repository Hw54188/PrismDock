// One grouped Windhawk setting set shared by all three hosts. Each process
// snapshots only the values that can change its own work.
namespace prismConfig {
enum class Host { Explorer, ShellHost, StartMenu };
inline Host host = Host::Explorer;
inline std::atomic<bool> dockActive{false};

inline int Read(PCWSTR key) { return Wh_GetIntSetting(key); }

struct ExplorerScene {
    int dock, quickSettings;
    int animation, magnify, radius;
    int appBackground, singleLine, gridIcon;
    int glassAlpha, blur, corner, refraction, dispersion;
    int material;
    int diagnostics, measureOnly;
    bool operator==(ExplorerScene const&) const = default;
};

struct ShellScene {
    int quickSettings, dock;
    int glassAlpha, blur, corner, refraction, dispersion;
    int material;
    int diagnostics, measureOnly;
    bool operator==(ShellScene const&) const = default;
};

struct StartScene {
    int startMenu;
    int glassAlpha, blur, corner, refraction, dispersion;
    int material;
    int baseline;
    bool operator==(StartScene const&) const = default;
};

inline ExplorerScene explorerScene{};
inline ShellScene shellScene{};
inline StartScene startScene{};

inline ExplorerScene ReadExplorerScene() {
    ExplorerScene s{};
    s.dock = Read(L"Dock");
    s.quickSettings = Read(L"QuickSettings");
    s.animation = Read(L"Motion.Animation");
    s.magnify = Read(L"Motion.Magnify");
    s.radius = Read(L"Motion.Radius");
    s.appBackground = Read(L"Layout.AppBackground");
    s.singleLine = Read(L"Layout.SingleLine");
    s.gridIcon = Read(L"Layout.GridIcon");
    s.glassAlpha = Read(L"DockGlass.GlassAlpha");
    s.blur = Read(L"DockGlass.Blur");
    s.corner = Read(L"DockGlass.Corner");
    s.refraction = Read(L"DockGlass.Refraction");
    s.dispersion = Read(L"DockGlass.Dispersion");
    s.material = static_cast<int>(prismMaterial::ReadRequested());
    s.diagnostics = Read(L"Advanced.Diagnostics");
    s.measureOnly = Read(L"MeasureOnly");
    return s;
}

inline ShellScene ReadShellScene() {
    ShellScene s{};
    s.quickSettings = Read(L"QuickSettings");
    s.dock = Read(L"Dock");
    s.glassAlpha = Read(L"DockGlass.GlassAlpha");
    s.blur = Read(L"DockGlass.Blur");
    s.corner = Read(L"DockGlass.Corner");
    s.refraction = Read(L"DockGlass.Refraction");
    s.dispersion = Read(L"DockGlass.Dispersion");
    s.material = static_cast<int>(prismMaterial::ReadRequested());
    s.diagnostics = Read(L"Advanced.Diagnostics");
    s.measureOnly = Read(L"MeasureOnly");
    return s;
}

inline StartScene ReadStartScene() {
    StartScene s{};
    s.startMenu = Read(L"StartMenu");
    s.glassAlpha = Read(L"StartGlass.GlassAlpha");
    s.blur = Read(L"StartGlass.Blur");
    s.corner = Read(L"StartGlass.Corner");
    s.refraction = Read(L"StartGlass.Refraction");
    s.dispersion = Read(L"StartGlass.Dispersion");
    s.material = static_cast<int>(prismMaterial::ReadRequested());
    s.baseline = Read(L"Baseline");
    return s;
}
}  // namespace prismConfig

namespace prismStart {
void onWindowCreated(HWND h, PCWSTR cls);
}
