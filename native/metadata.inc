// ==WindhawkMod==
// @id              prism-dock
// @name            Prism Dock
// @name:zh-CN      棱镜 Dock
// @description     Prism glass for the Windows 11 taskbar, Start menu and Quick Settings in one Windhawk mod
// @description:zh-CN 一体式棱镜玻璃：任务栏 Dock、开始菜单与快速设置统一由一个 Windhawk 模块控制
// @version         0.6.14
// @author          Prism Dock local project
// @include         explorer.exe
// @include         ShellHost.exe
// @include         StartMenuExperienceHost.exe
// @architecture    x86-64
// @compilerOptions -lcomctl32 -lgdi32 -lole32 -loleaut32 -lruntimeobject -lshcore -lshlwapi -lwindowsapp -luser32 -ladvapi32
// ==/WindhawkMod==

// SPDX-License-Identifier: GPL-3.0-only
// Local derivative of m417z's Windows 11 Taskbar Styler v1.11.2 (GPLv3).
// https://github.com/m417z/my-windhawk-mods
// https://github.com/ramensoftware/windhawk-mods
// Start menu integration also derives from m417z's Windows 11 Start Menu
// Styler v1.8 (GPLv3) and its TranslucentTB brush and window plumbing.
// https://github.com/m417z/my-windhawk-mods
// Dock geometry informed by the Windows 11 Taskbar Styling Guide and
// Taskbar Dock Animation by Ph0en1x-dev. Prism motion and layout are custom.
// ==WindhawkModReadme==
/*
# ✨ Prism Dock · 棱镜 Dock

**Prism glass for the Windows 11 taskbar, Start menu, and Quick Settings.**

**为 Windows 11 的任务栏、开始菜单和快速设置添上棱镜玻璃。**

| 🪟 Platform | ⚙️ Tested with | ⚖️ License |
| :---: | :---: | :---: |
| **Windows 11 x64** · Build 26300 | **Windhawk 1.7.3** | **GPL-3.0-only** |

## ✦ Highlights · 功能亮点

| | English | 简体中文 |
| :---: | :--- | :--- |
| 🎛️ | **One mod, three surfaces.** Toggle Taskbar Dock, Start menu, and Quick Settings independently, with native buttons, menus, and click targets intact. | **一个 Mod，三处界面。** 任务栏 Dock、开始菜单与快速设置可分别开关，保留原生按钮、菜单和点击区域。 |
| 💎 | **Glass you can shape.** Tune tint, blur, corner radius, edge refraction, and dispersion. Dock and Start menu have separate glass settings; Quick Settings shares the Dock glass. | **随心雕琢的玻璃。** 可调底色浓度、模糊、圆角、边缘折射与色散。Dock 与开始菜单各有独立的玻璃参数，快速设置沿用 Dock 的玻璃。 |
| 🧲 | **Hover in motion.** Icons magnify smoothly as the pointer approaches, neighboring icons follow, and a highlight tracks across the Dock. Click areas stay unchanged. | **指尖下的灵动悬停。** 图标随鼠标接近平滑放大，相邻图标联动，高光沿 Dock 跟随；点击范围保持不变。 |
| 🎚️ | **Details, your way.** Hover animation is optional. App-button backgrounds, a time-only clock, and the four-square tray icon can each be configured. | **细节，按你的喜好。** 悬停动画可开关；应用按钮背景、只显示时间的时钟和四格托盘图标均可分别设置。 |
| 🧩 | **Native by design.** Uses Windows' own task buttons, notification area, hidden-icons panel, Show desktop, Start menu, and Quick Settings. | **原生体验。** 沿用 Windows 原生任务按钮、通知区域、隐藏图标面板、显示桌面、开始菜单和快速设置。 |
| 🌐 | **Bilingual settings.** Labels and descriptions follow Windhawk's display language: English or Simplified Chinese. | **双语设置。** 设置项名称和说明跟随 Windhawk 界面语言，支持英文与简体中文。 |

✨ **Tuning tip:** Set **Edge dispersion** to 0 for cleaner edges. To keep only ordinary blur, set **Edge refraction** to 0; this also disables dispersion.

✨ **调参小贴士：** 想让边缘更清晰，可先将**边缘色散**调到 0。想只保留普通模糊，将**边缘折射**调到 0，这会同时关闭色散。

## 🚀 Quick start · 快速上手

| | English | 简体中文 |
| :---: | :--- | :--- |
| 1️⃣ | **Clear the way.** Disable other Windhawk mods that style or animate these surfaces, including the legacy standalone Prism Start Menu 0.1.0. | **先排除冲突。** 停用其他会修改这些界面样式或动画的 Windhawk Mod，包括旧版独立「棱镜开始菜单」0.1.0。 |
| 2️⃣ | **Enable and tune.** Turn on Prism Dock, open its settings, and use the switches at the top to choose your surfaces. | **启用并调节。** 启用「棱镜 Dock」并打开设置，用顶部开关选择要使用的界面区域。 |
| 3️⃣ | **Restore anytime.** Turn off a switch to restore that surface, or disable the whole mod to return to the native Windows layout. | **随时恢复。** 关闭对应开关即可恢复该区域，停用整个 Mod 则恢复 Windows 原生布局。 |

## ⚠️ Compatibility · 兼容性

**English —** Prism Dock only initializes on **Windows 11 x64, OS build 26300** (run `winver` to check). The layout is tuned for a centered horizontal taskbar at the bottom of the screen; multi-monitor setups and other DPI or scaling settings have not been fully tested. High-contrast mode leaves native Windows styling in place.

**简体中文 —** Prism Dock 仅在 **Windows 11 x64 内部版本 26300** 上初始化（可运行 `winver` 查看）。当前布局针对屏幕底部居中的横向任务栏；多显示器、其他 DPI 或缩放设置尚未充分测试。高对比度下由 Windows 接管原生样式。

---

*GPL-3.0-only · Built on m417z's [Windows 11 Taskbar Styler 1.11.2](https://windhawk.net/mods/windows-11-taskbar-styler) and [Windows 11 Start Menu Styler 1.8](https://windhawk.net/mods/windows-11-start-menu-styler). XAML and brush paths also draw on TranslucentTB ExplorerTAP; layout and motion are informed by the Windows 11 Taskbar Styling Guide and Taskbar Dock Animation.*
*/
// ==/WindhawkModReadme==
