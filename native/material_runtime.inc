// Runtime half of native/material.py. The preset/finish tables above are
// generated from the pure Python policy; this file only mirrors resolve().
enum class Role : uint8_t { Dock = 0, QuickSettings = 1, StartMain = 2, StartCompanion = 3, Preview = 4 };
enum class Preset : uint8_t { Custom = 0, Clear = 1, Balanced = 2, Rich = 3 };

struct Raw {
    int glassAlpha = 0, blur = 0, corner = 0, refraction = 0, dispersion = 0;
};
struct Recipe {
    Role role = Role::Dock;
    Preset preset = Preset::Custom;
    int alpha = 0, blur = 0, corner = 0, refraction = 0, dispersion = 0;
    bool chromatic = false;
    Finish finish{};
};
struct CurrentRecipe {
    Preset requested = Preset::Custom;
    Recipe recipe{};
};

inline int clampInt(int value, int lo, int hi) noexcept {
    return value < lo ? lo : value > hi ? hi : value;
}
inline PCWSTR PresetName(Preset preset) noexcept {
    const auto index = static_cast<size_t>(preset);
    return index < std::size(kPresetSpecs) ? kPresetSpecs[index].name : L"custom";
}
inline PCWSTR RoleName(Role role) noexcept {
    switch (role) {
        case Role::Dock: return L"dock";
        case Role::QuickSettings: return L"quickSettings";
        case Role::StartMain: return L"startMain";
        case Role::StartCompanion: return L"startCompanion";
        case Role::Preview: return L"preview";
    }
    return L"dock";
}
inline PCWSTR DiagnosticField(Role role) noexcept {
    switch (role) {
        case Role::Dock: return L"MaterialDock";
        case Role::QuickSettings: return L"MaterialQuickSettings";
        case Role::StartMain: return L"MaterialStartMain";
        case Role::StartCompanion: return L"MaterialStartCompanion";
        case Role::Preview: return L"MaterialPreview";
    }
    return L"MaterialDock";
}
inline Preset ParsePreset(PCWSTR raw) noexcept {
    if (!raw || !*raw) return Preset::Custom;
    for (size_t i = 0; i < std::size(kPresetSpecs); ++i) {
        if (_wcsicmp(raw, kPresetSpecs[i].name) == 0) return static_cast<Preset>(i);
    }
    // Old configurations have no key, and unknown values are never a reason
    // to change appearance. Both resolve to the 0.5.x custom finish.
    return Preset::Custom;
}
inline std::wstring ReadPresetName() {
    PCWSTR raw = Wh_GetStringSetting(L"Material.Preset");
    std::wstring value = raw ? raw : L"";
    if (raw) Wh_FreeStringSetting(raw);
    return value;
}
inline Preset ReadRequested() noexcept {
    try { return ParsePreset(ReadPresetName().c_str()); } catch (...) { return Preset::Custom; }
}
// The public opt-in switch is enabled only with the generated Lume finish
// runtime. Before that point non-custom names are accepted but stay inert.
inline Preset Effective(Preset requested) noexcept {
    return kFinishRuntimeEnabled ? requested : Preset::Custom;
}
inline Raw ReadRaw(Role role) noexcept {
    const bool start = role == Role::StartMain || role == Role::StartCompanion;
    Raw raw{};
    if (start) {
        raw.glassAlpha = Wh_GetIntSetting(L"StartGlass.GlassAlpha");
        raw.blur = Wh_GetIntSetting(L"StartGlass.Blur");
        raw.corner = Wh_GetIntSetting(L"StartGlass.Corner");
        raw.refraction = Wh_GetIntSetting(L"StartGlass.Refraction");
        raw.dispersion = Wh_GetIntSetting(L"StartGlass.Dispersion");
    } else {
        raw.glassAlpha = Wh_GetIntSetting(L"DockGlass.GlassAlpha");
        raw.blur = Wh_GetIntSetting(L"DockGlass.Blur");
        raw.corner = Wh_GetIntSetting(L"DockGlass.Corner");
        raw.refraction = Wh_GetIntSetting(L"DockGlass.Refraction");
        raw.dispersion = Wh_GetIntSetting(L"DockGlass.Dispersion");
    }
    return raw;
}
inline Recipe Resolve(Role role, Preset preset, Raw const& raw) noexcept {
    const Finish finish = kPresetSpecs[static_cast<size_t>(preset)].finish;
    Recipe r{};
    r.role = role;
    r.preset = preset;
    r.finish = finish;
    r.alpha = clampInt(raw.glassAlpha, 0, 85);
    if (role == Role::QuickSettings) {
        r.alpha = std::max(r.alpha, finish.floorQuick);
    } else if (role == Role::StartMain || role == Role::StartCompanion) {
        r.alpha = std::max(clampInt(raw.glassAlpha, 45, 85), finish.floorStart);
    } else {
        r.alpha = std::max(r.alpha, finish.floorDock);
    }
    r.blur = clampInt(raw.blur, 0, 30);
    r.corner = clampInt(raw.corner, 6, 24);
    r.refraction = clampInt(raw.refraction, 0, 100);
    const int dispersion = clampInt(raw.dispersion, 0, 100);
    // Refraction controls the lens path. Without it (or without a Start blur)
    // no chromatic separation can physically occur.
    r.chromatic = dispersion > 0 && r.refraction > 0;
    if (role == Role::StartMain || role == Role::StartCompanion) {
        r.chromatic = r.chromatic && r.blur > 0;
    }
    r.dispersion = r.chromatic ? dispersion : 0;
    return r;
}
inline CurrentRecipe ReadRecipe(Role role) noexcept {
    const Preset requested = ReadRequested();
    return CurrentRecipe{requested, Resolve(role, Effective(requested), ReadRaw(role))};
}
inline int TintPercent(Recipe const& recipe) noexcept;
inline void Report(Role role, CurrentRecipe const& current) noexcept {
    if (!Wh_GetIntSetting(L"Advanced.Diagnostics")) return;
    Wh_SetStringValue(L"MaterialRequested", PresetName(current.requested));
    Wh_SetStringValue(L"MaterialPreset", PresetName(current.recipe.preset));
    wchar_t text[300];
    const auto& r = current.recipe;
    swprintf_s(text, L"Role=%s Alpha=%d TintPercent=%d Blur=%d Corner=%d Refraction=%d Dispersion=%d Chromatic=%d PointerAlpha=%d PointerSpread=%.3f PointerBase=%.1f Sheen=%.3f Bevel=%.3f Scrim=%.3f",
        RoleName(role), r.alpha, TintPercent(r), r.blur, r.corner, r.refraction, r.dispersion,
        r.chromatic ? 1 : 0, r.finish.pointerAlpha, r.finish.pointerSpread,
        r.finish.pointerBase, r.finish.sheen, r.finish.bevel, r.finish.scrim);
    Wh_SetStringValue(DiagnosticField(role), text);
}
inline float PointerSpan(int width, Finish const& finish) noexcept {
    if (width <= 0) return 0.f;
    return std::min(finish.pointerSpread, finish.pointerBase / static_cast<float>(width));
}

// Lume finish colours. Every formula is the identity for the custom
// finish (all three values are zero), so custom keeps the 0.5.x byte-for-byte
// gradient values. Only an explicitly selected non-custom preset moves these.
inline int TintPercent(Recipe const& recipe) noexcept {
    return std::min(100, recipe.alpha + static_cast<int>(recipe.finish.scrim * 100.f + .5f));
}
inline uint32_t FinishColor(uint32_t argb, Finish const& finish, bool lit) noexcept {
    const float gain = 1.f + finish.bevel * (lit ? 1.15f : .8f) + (lit ? finish.sheen * 1.5f : 0.f);
    const int alpha = static_cast<int>(((argb >> 24) & 0xFF) * gain + .5f);
    return (argb & 0xFFFFFFu) | (static_cast<uint32_t>(std::clamp(alpha, 0, 255)) << 24);
}
inline uint32_t SheenColor(uint32_t argb, Finish const& finish) noexcept {
    const int alpha = static_cast<int>((argb >> 24) & 0xFF) +
        static_cast<int>(finish.sheen * 255.f * 1.6f + .5f);
    return (argb & 0xFFFFFFu) | (static_cast<uint32_t>(std::clamp(alpha, 0, 255)) << 24);
}
inline std::wstring HexArgb(uint32_t argb) {
    wchar_t text[16];
    swprintf_s(text, L"#%08X", static_cast<unsigned>(argb));
    return text;
}
inline std::wstring DockEdge(Recipe const& recipe) {
    const auto& f = recipe.finish;
    const uint32_t stops[][3] = {
        {0xEDFFFFFFu, 0, 1}, {0x86FFFFFFu, 105, 1},
        {0x38DBF3FFu, 520, 0}, {0x6499B3CCu, 800, 0}, {0xC7FFFFFFu, 1000, 1},
    };
    std::wstring value = L"Edge=<LinearGradientBrush StartPoint=\"0,0\" EndPoint=\"0.08,1\">";
    static constexpr PCWSTR offsets[] = {L"0", L"0.105", L"0.52", L"0.8", L"1"};
    for (size_t i = 0; i < std::size(stops); ++i) {
        const auto& stop = stops[i];
        value += L"<GradientStop Color=\"" + HexArgb(FinishColor(stop[0], f, stop[2] != 0)) +
            L"\" Offset=\"" + offsets[i] + L"\"/>";
    }
    return value + L"</LinearGradientBrush>";
}
inline std::wstring HighlightStroke(Recipe const& recipe) {
    const auto& f = recipe.finish;
    const uint32_t stops[][3] = {
        {0x62F1FBFFu, 0, 1}, {0x1DFBFAFFu, 180, 1},
        {0x16152539u, 600, 0}, {0x42304660u, 920, 0}, {0x47ECFAFFu, 1000, 1},
    };
    std::wstring value = L"Stroke:=<LinearGradientBrush StartPoint=\"0,0\" EndPoint=\"0,1\">";
    static constexpr PCWSTR offsets[] = {L"0", L".18", L".6", L".92", L"1"};
    for (size_t i = 0; i < std::size(stops); ++i) {
        const auto& stop = stops[i];
        value += L"<GradientStop Color=\"" + HexArgb(FinishColor(stop[0], f, stop[2] != 0)) +
            L"\" Offset=\"" + offsets[i] + L"\"/>";
    }
    return value + L"</LinearGradientBrush>";
}
inline std::wstring HighlightFill(Recipe const& recipe) {
    wchar_t center[16];
    swprintf_s(center, L"#%02XF5FDFF", static_cast<unsigned>(recipe.finish.pointerAlpha));
    return std::wstring(L"Fill:=<LinearGradientBrush StartPoint=\"-2,0\" EndPoint=\"-1,0\">"
        L"<GradientStop Color=\"#00CEEEFF\" Offset=\"0\"/>")
        + L"<GradientStop Color=\"" + center + L"\" Offset=\".5\"/>"
        + L"<GradientStop Color=\"#00CEEEFF\" Offset=\"1\"/></LinearGradientBrush>";
}
