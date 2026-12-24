# Prism Dock

**English** | [Chinese](README.zh-CN.md)

Prism Dock is a single [Windhawk](https://windhawk.net/) mod that brings prism-style glass to the Windows 11 taskbar, Start menu, and Quick Settings. Each surface can be toggled independently, and Windows keeps its native buttons, menus, and click targets. Right-click the empty taskbar space on either side of the centered glass to open the native menu with Task Manager and Taskbar settings.

> [!IMPORTANT]
> **Compatibility:** Prism Dock 0.6.11 only initializes on Windows 11 x64, OS build 26300. Press `Win + R`, run `winver`, and check the OS build before installing. The current layout is tuned for a centered horizontal taskbar along the bottom of the screen; multi-monitor setups and other DPI or scaling settings have not been fully tested.

[Full source](native/prism-dock.wh.cpp) · [Download current single-file source](https://raw.githubusercontent.com/Hw54188/PrismDock/main/native/prism-dock.wh.cpp) · [Report an issue](https://github.com/Hw54188/PrismDock/issues)

## Installation

1. In Windhawk, disable any styling or animation mods that affect the same surfaces. If you have used the standalone Prism Start Menu mod, disable it as well.
2. Open the single-file source link above and copy all of the C++ source. In Windhawk, create a new mod, replace the template in the editor with the source, then save and compile.
3. Enable Prism Dock and open its settings. The three switches at the top control Taskbar Dock, Start menu, and Quick Settings, respectively.

If Windhawk uses a process whitelist, make sure `explorer.exe`, `StartMenuExperienceHost.exe`, and `ShellHost.exe` are allowed. To restore native Windows styling, turn off the corresponding switches or disable the entire mod. In high-contrast mode, the mod does not initialize.

## Appearance and tuning

Setting labels and descriptions follow Windhawk's display language. Both English and Simplified Chinese are included; the table below lists their English names, default values, and ranges. The mod's built-in Details page presents a bilingual overview with highlights, a quick start, and compatibility notes side by side.

| Settings group | Controls |
| --- | --- |
| **Top-level switches** | **Taskbar Dock**, **Start menu**, and **Quick Settings** are all enabled by default. |
| **Dock animation** | **Enable hover animation**: on. **Icon magnification (%)**: 130%, range 100–150%; set it to 100% to keep the pointer-following highlight without enlarging icons. **Mouse influence radius**: 96 logical pixels, range 40–220. |
| **Task buttons and notification area** | **Show app-button backgrounds**: off; enabling this limits magnification so icons stay inside their plates. **Time-only clock**: on; turn off to restore the date. **Use four-square tray icon**: on; turn off to restore the hidden-icons arrow. |
| **Dock and Quick Settings · Glass** | **Tint (%)**: 34%, range 0–85. **Blur radius**: 8, range 0–30. **Corner radius**: 16 logical pixels, range 6–24. **Edge refraction**: 72, range 0–100. **Edge dispersion**: 35, range 0–100. Quick Settings uses this glass with a minimum tint of 59% and tries to follow the network, volume, and battery button group; if it cannot find that group, it keeps its native position. |
| **Start menu · Glass** | **Tint (%)**: 75%, range 45–85. **Blur radius**: 16, range 0–30. **Corner radius**: 16 logical pixels, range 6–24. **Edge refraction**: 10, range 0–100. **Edge dispersion**: 35, range 0–100. The main panel and mobile-device sidebar share these values, which are stored separately from the Dock values. |
| **Advanced and diagnostics** | **Log taskbar layout**: off. For debugging only; briefly rescales one icon and records its dimensions. Leave it off for normal use. |
| **Material** | **Preset** defaults to `custom`, which keeps your glass settings. Switch to `clear`, `balanced` or `rich` to adjust highlights and tint. |

For crisper glass edges, set **Edge dispersion** to 0 first. To keep only ordinary blur, set **Edge refraction** to 0; this also disables dispersion.

## Development

The generated single-file mod, [native/prism-dock.wh.cpp](native/prism-dock.wh.cpp), is all you need to install Prism Dock. For development, edit the `.inc` source files and the [settings definitions](native/settings.py), then regenerate the single file. Do not edit the generated file by hand: [native/build.py](native/build.py) overwrites it and verifies the SHA-256 hashes of both pinned upstream sources.

On Windows with Python 3.9+:

```powershell
python native/build.py --source
git diff --exit-code -- native/prism-dock.wh.cpp
```

The second command confirms that regenerating the source leaves the committed single file unchanged.

Local compilation and the animation test use the portable Windhawk 1.7.3 installation and its compiler under `%LOCALAPPDATA%\Windhawk`. The following commands only build and test; they do not replace the mod currently in use.

```powershell
python native/build.py
python native/checks/motion_test.py
python native/checks/settings_test.py
python native/checks/material_test.py
python native/checks/hover_bounds_test.py
python native/checks/chevron_test.py
python native/checks/dock_width_test.py
python native/checks/runtime_policy_test.py
python native/checks/timer_benchmark.py
```

`build.py` compiles `native/prism-dock.dll` and writes a `native/build.json` manifest. Regression tests cover icon damping at 8, 16, and 32 ms intervals, bilingual settings compatibility, materials, tray bounds and width, timer scheduling, texture caching and Quick Settings fallback positioning.

`timer_benchmark.py` simulates 250 Hz mouse movement for up to 120 ms in a message-only window and measures time to the first `WM_TIMER`. Pass a trusted older `motion.inc` path to compare versions. Each version runs 51 trials without moving the desktop pointer. Results depend on system scheduling and do not measure frame rate or on-screen latency.

Changing hover animation, magnification or radius updates the existing taskbar in place. After a click, the Dock tracks native button and tray positions until they settle for several frames, for up to one second. Magnification fades as the pointer reaches the system tray. During a resize, adjacent icons share the available gap while enlarging and returning to rest. The tray boundary is checked as soon as the bar changes width. With animation enabled, the left edge of the centered glass follows the Start button during app changes. Its right edge stays aligned with the tray. The glass follows the Start button even when the tray briefly reverses direction as several apps open or close. When you move an icon into or out of the hidden icons menu, the glass waits for the native Start button to slide. During fast transitions, the Dock averages two consecutive frame intervals to reduce small shifts in the gap beside Start. Native buttons can still briefly touch during rearrangement. Windows can still resize the bar when apps or tray contents change.

The Windhawk entry points and per-process update logic live in [mod.inc](native/mod.inc); [config.inc](native/config.inc) defines which settings each host reads. The taskbar combines [layout](native/style.inc), [animation](native/motion.inc), and [refraction](native/lens.inc). [Quick Settings](native/quick-settings.inc) handles panel positioning, while the [Start menu](native/start/start.inc) uses its own [lens algorithm](native/start/lens.inc).

## License and credits

Prism Dock is released under the [GNU GPL v3.0](LICENSE), identified as `GPL-3.0-only`. Prism Dock 0.6.11 (2026-12-23) modifies the original window integration, XAML styling, and brush logic, and adds Dock layout, hover animation, glass refraction, Quick Settings positioning, unified settings, and English and Simplified Chinese localization.

- m417z's [Windows 11 Taskbar Styler 1.11.2](https://windhawk.net/mods/windows-11-taskbar-styler) and [Windows 11 Start Menu Styler 1.8](https://windhawk.net/mods/windows-11-start-menu-styler) provide the upstream foundation. This repository retains pinned copies of both versions and their original attribution.
- XAML observation and brush implementation are derived from [TranslucentTB ExplorerTAP](https://github.com/TranslucentTB/TranslucentTB/tree/release/ExplorerTAP).
- Layout is informed by the [Windows 11 Taskbar Styling Guide](https://github.com/ramensoftware/windows-11-taskbar-styling-guide), and hover interaction is inspired by Ph0en1x-dev's Taskbar Dock Animation.
