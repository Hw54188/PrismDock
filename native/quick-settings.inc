#include <algorithm>
#include <cstdint>
#include <memory>
#include <unordered_map>

void InitializeForCurrentThread();
void InitializeSettingsAndTap();

namespace quickSettings {

constexpr wchar_t anchorProperty[] = L"PrismDock.QuickSettings.Anchor.v1";
constexpr wchar_t baselineProperty[] = L"PrismDock.QuickSettings.NativeX.v2";
constexpr wchar_t windowClass[] = L"ControlCenterWindow";
bool shellHost = false;
std::atomic<bool> enabled{false};
std::atomic<bool> anchored{false};

bool Enabled() noexcept {
    return enabled.load(std::memory_order_relaxed);
}

bool Positioned() noexcept {
    return Enabled() && anchored.load(std::memory_order_relaxed);
}

void LoadSettings() noexcept {
    enabled = Wh_GetIntSetting(L"QuickSettings") != 0 &&
              Wh_GetIntSetting(L"MeasureOnly") == 0;
    anchored = Wh_GetIntSetting(L"Dock") != 0;
}

bool HasClass(HWND window, PCWSTR expected) noexcept {
    wchar_t name[64];
    return GetClassNameW(window, name, ARRAYSIZE(name)) &&
           wcscmp(name, expected) == 0;
}

bool IsPanel(HWND window) noexcept {
    DWORD pid = 0;
    return GetWindowThreadProcessId(window, &pid) &&
           pid == GetCurrentProcessId() && HasClass(window, windowClass);
}

// Keep the anchor in taskbar client pixels so it stays valid during auto-hide
// animations. Explorer publishes it on its own window, per monitor.
UINT AnchorChangedMessage() noexcept {
    static const UINT message =
        RegisterWindowMessageW(L"PrismDock.QuickSettings.AnchorChanged.v1");
    return message;
}

void ClearAnchor(HWND taskbar) noexcept {
    if (RemovePropW(taskbar, anchorProperty)) {
        PostMessageW(HWND_BROADCAST, AnchorChangedMessage(), 0, 0);
        if (Wh_GetIntSetting(L"Advanced.Diagnostics")) {
            Wh_SetStringValue(L"QuickSettingsAnchor", L"Removed");
        }
    }
}

void PublishAnchor(HWND taskbar, POINT clientPoint) noexcept {
    if (clientPoint.x < 0 || clientPoint.y < 0 ||
        clientPoint.x > UINT16_MAX || clientPoint.y > UINT16_MAX) {
        ClearAnchor(taskbar);
        return;
    }
    ULONG_PTR packed = 1 + static_cast<ULONG_PTR>(
        static_cast<DWORD>(MAKELONG(clientPoint.x, clientPoint.y)));
    auto value = reinterpret_cast<HANDLE>(packed);
    if (GetPropW(taskbar, anchorProperty) != value) {
        if (!SetPropW(taskbar, anchorProperty, value)) {
            return;
        }
        PostMessageW(HWND_BROADCAST, AnchorChangedMessage(), 0, 0);
        if (Wh_GetIntSetting(L"Advanced.Diagnostics")) {
            wchar_t detail[64];
            swprintf_s(detail, L"Client=%ld,%ld", clientPoint.x, clientPoint.y);
            Wh_SetStringValue(L"QuickSettingsAnchor", detail);
        }
    }
}

struct Anchor {
    HMONITOR monitor;
    MONITORINFO info;
    POINT point{};
    bool found = false;
};

BOOL CALLBACK FindAnchor(HWND taskbar, LPARAM parameter) noexcept {
    auto& anchor = *reinterpret_cast<Anchor*>(parameter);
    if ((!HasClass(taskbar, L"Shell_TrayWnd") &&
         !HasClass(taskbar, L"Shell_SecondaryTrayWnd")) ||
        MonitorFromWindow(taskbar, MONITOR_DEFAULTTONEAREST) != anchor.monitor) {
        return TRUE;
    }

    auto value = reinterpret_cast<ULONG_PTR>(GetPropW(taskbar, anchorProperty));
    RECT bounds{};
    if (!value || !GetWindowRect(taskbar, &bounds)) {
        return TRUE;
    }
    const LONG height = bounds.bottom - bounds.top;
    const RECT& monitor = anchor.info.rcMonitor;
    if (height <= 0 || bounds.right - bounds.left <= height ||
        bounds.bottom < monitor.bottom - height / 2) {
        return TRUE;
    }

    POINT point{LOWORD(value - 1), HIWORD(value - 1)};
    if (!ClientToScreen(taskbar, &point) ||
        point.x < monitor.left || point.x >= monitor.right) {
        return TRUE;
    }
    point.y -= std::max(0L, bounds.bottom - monitor.bottom);
    anchor.point = point;
    anchor.found = true;
    return FALSE;
}

struct PanelPosition {
    LONG nativeX = 0;
    bool baselineKnown = false;
    bool moved = false;
    bool positioning = false;
};
thread_local std::unordered_map<HWND, PanelPosition> panels;
decltype(&SetWindowPos) setWindowPosOriginal = nullptr;

HANDLE EncodeBaseline(LONG x) noexcept {
    return reinterpret_cast<HANDLE>(static_cast<ULONG_PTR>(
        static_cast<LONG_PTR>(x) + 0x80000000LL));
}
bool ReadBaseline(HWND window, LONG& x) noexcept {
    const auto value = reinterpret_cast<LONG_PTR>(GetPropW(window, baselineProperty));
    if (!value) return false;
    x = static_cast<LONG>(value - 0x80000000LL);
    return true;
}
void RememberBaseline(HWND window, PanelPosition& state, LONG x) noexcept {
    state.nativeX = x;
    state.baselineKnown = true;
    SetPropW(window, baselineProperty, EncodeBaseline(x));
}

void RecordPositionStatus(PCWSTR status) noexcept {
    if (Wh_GetIntSetting(L"Advanced.Diagnostics")) {
        Wh_SetStringValue(L"QuickSettingsPositionStatus", status);
    }
}

bool AdjustPosition(HWND window, WINDOWPOS& pos, PanelPosition& state) noexcept {
    if (!Positioned()) {
        return false;
    }
    if ((pos.flags & SWP_HIDEWINDOW) ||
        ((pos.flags & (SWP_NOMOVE | SWP_NOSIZE)) ==
             (SWP_NOMOVE | SWP_NOSIZE) && !(pos.flags & SWP_SHOWWINDOW))) {
        return false;
    }
    RECT current{};
    if (!GetWindowRect(window, &current)) {
        return false;
    }
    const POINT requested = (pos.flags & SWP_NOMOVE)
        ? POINT{state.moved ? state.nativeX : current.left, current.top}
        : POINT{pos.x, pos.y};
    const int width = (pos.flags & SWP_NOSIZE)
        ? current.right - current.left : pos.cx;
    const int height = (pos.flags & SWP_NOSIZE)
        ? current.bottom - current.top : pos.cy;
    if (width <= 0 || height <= 0) {
        return false;
    }
    const bool inferredFromCurrent = (pos.flags & SWP_NOMOVE) != 0;
    if (!state.baselineKnown) {
        // The first real placement before we moved anything is the native
        // baseline. A module reload restores this value from the window.
        RememberBaseline(window, state, requested.x);
    } else if (!inferredFromCurrent && !state.positioning &&
               requested.x != state.nativeX) {
        // A fresh explicit shell placement supersedes an older baseline.
        // SWP_NOMOVE callbacks only mirror our current position and must not
        // turn an already moved panel into its own "native" value.
        RememberBaseline(window, state, requested.x);
    }

    const RECT native{requested.x, requested.y, requested.x + width,
                      requested.y + height};
    Anchor anchor{MonitorFromRect(&native, MONITOR_DEFAULTTONULL),
                  {sizeof(MONITORINFO)}};
    if (!anchor.monitor || !GetMonitorInfoW(anchor.monitor, &anchor.info)) {
        RecordPositionStatus(L"No monitor for native bounds");
        return false;
    }
    EnumWindows(FindAnchor, reinterpret_cast<LPARAM>(&anchor));
    if (!anchor.found) {
        RecordPositionStatus(L"No taskbar anchor on panel monitor");
        return false;
    }

    const int gap = MulDiv(8, GetDpiForWindow(window), 96);
    const RECT& work = anchor.info.rcWork;
    const LONG left = work.left + gap;
    const LONG right = work.right - width - gap;
    if (left > right) {
        RecordPositionStatus(L"Panel wider than monitor work area");
        return false;
    }

    pos.x = std::clamp(anchor.point.x - width / 2, left, right);
    // The native host is nearly monitor-height. Its XAML panel is bottom
    // aligned inside it. Keep the shell's vertical placement and animation.
    pos.y = requested.y;
    pos.flags &= ~SWP_NOMOVE;

    if (Wh_GetIntSetting(L"Advanced.Diagnostics")) {
        wchar_t detail[192];
        swprintf_s(detail, L"Anchor=%ld,%ld Native=%ld,%ld Panel=%d,%d Size=%d,%d",
                   anchor.point.x, anchor.point.y, requested.x, requested.y,
                   pos.x, pos.y, width, height);
        Wh_SetStringValue(L"QuickSettingsPosition", detail);
    }
    RecordPositionStatus(L"Anchored");
    return true;
}

// SetWindowPos can synchronously reenter the subclass or destroy the panel.
bool FinishPosition(HWND window, LONG targetX, BOOL success, bool anchored) noexcept {
    RECT actual{};
    const bool verified = success && GetWindowRect(window, &actual) &&
        std::abs(actual.left - targetX) <= 1;
    if (auto entry = panels.find(window); entry != panels.end()) {
        entry->second.positioning = false;
        if (verified) entry->second.moved = anchored;
        else if (success) entry->second.moved = true;
    }
    return verified;
}

BOOL WINAPI SetWindowPosHook(HWND window, HWND after, int x, int y, int cx,
                             int cy, UINT flags) {
    WINDOWPOS pos{window, after, x, y, cx, cy, flags};
    auto state = panels.find(window);
    if (state != panels.end() && !state->second.positioning) {
        const bool skipped = (pos.flags & SWP_HIDEWINDOW) ||
            (((pos.flags & (SWP_NOMOVE | SWP_NOSIZE)) ==
                  (SWP_NOMOVE | SWP_NOSIZE)) &&
             !(pos.flags & SWP_SHOWWINDOW));
        if (!skipped) {
            const bool adjusted = Positioned() &&
                AdjustPosition(window, pos, state->second);
            if (!adjusted && state->second.moved) {
                // The anchor is gone or this call failed. Do not leave an
                // already moved panel pinned to an obsolete anchor.
                if (pos.flags & SWP_NOMOVE) {
                    // Neither coordinate supplied with SWP_NOMOVE is valid.
                    // Keep the native vertical animation and retry on failure.
                    RECT current{};
                    if (GetWindowRect(window, &current)) {
                        pos.x = state->second.nativeX;
                        pos.y = current.top;
                        pos.flags &= ~SWP_NOMOVE;
                    }
                }
            }
            if ((adjusted || state->second.moved) && !(pos.flags & SWP_NOMOVE)) {
                state->second.positioning = true;
                const BOOL result = setWindowPosOriginal(window, after, pos.x, pos.y, cx, cy, pos.flags);
                FinishPosition(window, pos.x, result, adjusted);
                return result;
            }
        }
    }
    return setWindowPosOriginal(window, after, pos.x, pos.y, cx, cy, pos.flags);
}

bool RestoreNativePosition(HWND window, PanelPosition& state) noexcept {
    if (!state.moved) {
        return true;
    }
    if (!state.baselineKnown) {
        RecordPositionStatus(L"RestoreFailed: missing native baseline");
        return false;
    }
    const LONG nativeX = state.nativeX;
    RECT before{};
    if (!GetWindowRect(window, &before)) {
        RecordPositionStatus(L"RestoreNativeFailed");
        return false;
    }
    state.positioning = true;
    const BOOL restored = SetWindowPos(window, nullptr, nativeX, before.top, 0, 0,
                                       SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    const bool verified = FinishPosition(window, nativeX, restored, false);
    RecordPositionStatus(verified ? L"RestoredNativeVerified" : L"RestoreNativeFailed");
    return verified;
}

void PositionVisiblePanel(HWND window, PanelPosition& state) noexcept {
    if (!IsWindowVisible(window) || state.positioning) {
        return;
    }
    if (!Positioned()) {
        RestoreNativePosition(window, state);
        return;
    }
    RECT current{};
    if (!GetWindowRect(window, &current)) {
        return;
    }
    // Some show/size paths land here without a user32 SetWindowPos call from
    // ShellHost. Use the same geometry and leave activation and Z order alone.
    WINDOWPOS pos{window, nullptr, 0, 0, 0, 0,
                  SWP_SHOWWINDOW | SWP_NOMOVE | SWP_NOSIZE |
                  SWP_NOZORDER | SWP_NOACTIVATE};
    if (!AdjustPosition(window, pos, state)) {
        RestoreNativePosition(window, state);
        return;
    }
    if (pos.x == current.left && pos.y == current.top) {
        state.moved = current.left != state.nativeX;
        return;
    }
    state.positioning = true;
    const BOOL result = SetWindowPos(window, nullptr, pos.x, pos.y, 0, 0,
                                     SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    FinishPosition(window, pos.x, result, true);
}

UINT InitializeMessage() noexcept {
    static const UINT message = RegisterWindowMessageW(
        L"PrismDock.QuickSettings.Initialize");
    return message;
}

LRESULT CALLBACK PanelSubclass(HWND window, UINT message, WPARAM wParam,
                               LPARAM lParam, UINT_PTR id, DWORD_PTR) {
    if (message == WM_NCDESTROY) {
        RemoveWindowSubclass(window, PanelSubclass, id);
        panels.erase(window);
    } else if (message == AnchorChangedMessage()) {
        if (Enabled()) {
            if (auto state = panels.find(window); state != panels.end()) {
                PositionVisiblePanel(window, state->second);
            }
        }
        return 0;
    } else if (Enabled()) {
        if (message == InitializeMessage()) {
            if (Wh_GetIntSetting(L"Advanced.Diagnostics")) {
                Wh_SetIntValue(L"QuickSettingsInitialized", 1);
            }
            InitializeForCurrentThread();
            InitializeSettingsAndTap();
            return 0;
        }
        if (message == WM_WINDOWPOSCHANGED || message == WM_SHOWWINDOW) {
            const LRESULT result = DefSubclassProc(window, message, wParam, lParam);
            if (auto state = panels.find(window); state != panels.end()) {
                PositionVisiblePanel(window, state->second);
            }
            return result;
        }
    }
    return DefSubclassProc(window, message, wParam, lParam);
}

bool Attach(HWND window, bool deferXaml) {
    auto [state, added] = panels.try_emplace(window);
    LONG remembered = 0;
    if (added && ReadBaseline(window, remembered)) {
        state->second.nativeX = remembered;
        state->second.baselineKnown = true;
    }
    if (added && !SetWindowSubclass(window, PanelSubclass, 0, 0)) {
        panels.erase(state);
        return false;
    }
    if (Wh_GetIntSetting(L"Advanced.Diagnostics")) {
        Wh_SetIntValue(L"QuickSettingsAttached", added ? 1 : 2);
    }
    if (deferXaml) {
        // XAML for a new ControlCenterWindow isn't ready during CreateWindow.
        PostMessageW(window, InitializeMessage(), 0, 0);
    } else {
        InitializeForCurrentThread();
        if (auto entry = panels.find(window); entry != panels.end()) {
            PositionVisiblePanel(window, entry->second);
        }
    }
    return true;
}

void Detach(HWND window) noexcept {
    auto state = panels.find(window);
    if (state == panels.end() ||
        !RemoveWindowSubclass(window, PanelSubclass, 0)) {
        return;
    }
    RestoreNativePosition(window, state->second);
    panels.erase(window);
    if (Wh_GetIntSetting(L"Advanced.Diagnostics")) {
        Wh_SetIntValue(L"QuickSettingsAttached", 0);
        Wh_SetIntValue(L"QuickSettingsInitialized", 0);
    }
}

void RestoreNativePositions() noexcept {
    std::vector<HWND> windows;
    windows.reserve(panels.size());
    for (auto const& [window, state] : panels) {
        if (state.moved) {
            windows.push_back(window);
        }
    }
    for (HWND window : windows) {
        if (auto state = panels.find(window); state != panels.end()) {
            RestoreNativePosition(window, state->second);
        }
    }
}

void RefreshPositions() noexcept {
    std::vector<HWND> windows;
    windows.reserve(panels.size());
    for (auto const& [window, state] : panels) {
        windows.push_back(window);
    }
    for (HWND window : windows) {
        if (auto state = panels.find(window); state != panels.end()) {
            PositionVisiblePanel(window, state->second);
        }
    }
}

}  // namespace quickSettings
