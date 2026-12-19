# Prism Dock

**English** | [简体中文](README.zh-CN.md)

Prism Dock is a single [Windhawk](https://windhawk.net/) mod that brings prism-style glass to the Windows 11 taskbar, Start menu, and Quick Settings. Each surface can be toggled independently, and Windows keeps its native buttons, menus, and click targets.

> [!IMPORTANT]
> **Compatibility:** Prism Dock 0.5.0 only initializes on Windows 11 x64, OS build 26300. Press `Win + R`, run `winver`, and check the OS build before installing. The current layout is tuned for a centered horizontal taskbar along the bottom of the screen; multi-monitor setups and other DPI or scaling settings have not been fully tested.

[Full source](native/prism-dock.wh.cpp) · [Download the 0.5.0 single-file source](https://raw.githubusercontent.com/Hw54188/PrismDock/v0.5.0/native/prism-dock.wh.cpp) · [Report an issue](https://github.com/Hw54188/PrismDock/issues)

## Installation

1. In Windhawk, disable any styling or animation mods that affect the same surfaces. If you have used the standalone Prism Start Menu mod, disable it as well.
2. Open the single-file source link above and copy all of the C++ source. In Windhawk, create a new mod, replace the template in the editor with the source, then save and compile.
3. Enable Prism Dock and open its settings. The three switches at the top control Taskbar Dock, Start menu, and Quick Settings, respectively.

If Windhawk uses a process whitelist, make sure `explorer.exe`, `StartMenuExperienceHost.exe`, and `ShellHost.exe` are allowed. To restore native Windows styling, turn off the corresponding switches or disable the entire mod. In high-contrast mode, the mod does not initialize.

## Appearance and tuning

The in-app setting labels are currently in Chinese. The table below gives their English names, default values, and ranges.

| Settings group | Controls |
| --- | --- |
| **Top-level switches** | **Taskbar Dock** (`任务栏 Dock`), **Start menu** (`开始菜单`), and **Quick Settings** (`快速设置`) are all enabled by default. |
| **Dock animation** (`Dock 动画`) | **Enable hover animation** (`启用悬停动画`): on. **Icon magnification** (`图标放大比例`): 130%, range 100–150%; set it to 100% to keep the pointer-following highlight without enlarging icons. **Mouse influence radius** (`鼠标影响半径`): 96 logical pixels, range 40–220. |
| **Task buttons and notification area** (`任务按钮与通知区域`) | **App-button backgrounds** (`显示应用按钮背景`): off; enabling them limits magnification so icons stay inside their plates. **Time-only clock** (`时钟只显示时间`): on; turn off to restore the date. **Four-square tray icon** (`使用四格托盘图标`): on; turn off to restore the hidden-icons arrow. |
| **Dock and Quick Settings glass** (`Dock 与快速设置 · 玻璃`) | **Tint** (`底色浓度`): 34%, range 0–85. **Blur radius** (`模糊半径`): 8, range 0–30. **Corner radius** (`圆角半径`): 16 logical pixels, range 6–24. **Edge refraction** (`边缘折射`): 72, range 0–100. **Edge dispersion** (`边缘色散`): 35, range 0–100. Quick Settings uses this glass with a minimum tint of 59% and tries to follow the network, volume, and battery button group; if it cannot find that group, it keeps its native position. |
| **Start menu glass** (`开始菜单 · 玻璃`) | **Tint** (`底色浓度`): 75%, range 45–85. **Blur radius** (`模糊半径`): 16, range 0–30. **Corner radius** (`圆角半径`): 16 logical pixels, range 6–24. **Edge refraction** (`边缘折射`): 10, range 0–100. **Edge dispersion** (`边缘色散`): 35, range 0–100. The main panel and mobile-device sidebar share these values, which are stored separately from the Dock values. |
| **Advanced and diagnostics** (`高级与诊断`) | **Log taskbar layout** (`记录任务栏布局`): off. For debugging only; briefly rescales one icon and records layout information. Leave it off for normal use. |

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
```

`build.py` compiles `native/prism-dock.dll` and writes a `native/build.json` manifest. `motion_test.py` checks the icon damping curve at 8, 16, and 32 ms timer intervals; it is not a GPU frame-rate or latency benchmark.

The Windhawk entry points and per-process update logic live in [mod.inc](native/mod.inc); [config.inc](native/config.inc) defines which settings each host reads. The taskbar combines [layout](native/style.inc), [animation](native/motion.inc), and [refraction](native/lens.inc). [Quick Settings](native/quick-settings.inc) handles panel positioning, while the [Start menu](native/start/start.inc) uses its own [lens algorithm](native/start/lens.inc).

## License and credits

Prism Dock is released under the [GNU GPL v3.0](LICENSE), identified as `GPL-3.0-only`. Prism Dock 0.5.0 (2026-12-19) modifies the original window integration, XAML styling, and brush logic, and adds Dock layout, hover animation, glass refraction, Quick Settings positioning, and unified settings.

- m417z's [Windows 11 Taskbar Styler 1.11.2](https://windhawk.net/mods/windows-11-taskbar-styler) and [Windows 11 Start Menu Styler 1.8](https://windhawk.net/mods/windows-11-start-menu-styler) provide the upstream foundation. This repository retains pinned copies of both versions and their original attribution.
- XAML observation and brush implementation are derived from [TranslucentTB ExplorerTAP](https://github.com/TranslucentTB/TranslucentTB/tree/release/ExplorerTAP).
- Layout is informed by the [Windows 11 Taskbar Styling Guide](https://github.com/ramensoftware/windows-11-taskbar-styling-guide), and hover interaction is inspired by Ph0en1x-dev's Taskbar Dock Animation.
