// ==WindhawkMod==
// @id              prism-dock
// @name            Prism Dock
// @name:zh-CN      棱镜 Dock
// @description     Prism glass for the Windows 11 taskbar, Start menu and Quick Settings in one Windhawk mod
// @description:zh-CN 一体式棱镜玻璃：任务栏 Dock、开始菜单与快速设置统一由一个 Windhawk 模块控制
// @version         0.5.0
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
# 棱镜 Dock

适配 Windows 11 26H2 x64 横向居中任务栏。一个模块同时控制 Dock、开始菜单和快速设置，三项可在设置中分别开关。
请在 Windhawk 中停用原来的「棱镜开始菜单」0.1.0，并关闭另外两个任务栏样式和动画插件。
使用 Windows 原生任务按钮、通知区域、隐藏图标面板、显示桌面、开始菜单与快速设置。
系统决定显示哪些图标。可在 Windows 设置中调整任务栏行为。
玻璃边缘分别采样实时背景的红、绿、蓝三个通道，近似曲面折射。色散设为 0 可以只保留折射，折射设为 0 可恢复普通模糊。
默认隐藏应用按钮的固定背景，保留运行指示条。可单独开关 Dock 动画，图标缩放不改变按钮的点击范围。
快速设置使用 Dock 的玻璃材质，并在网络、音量、电池按钮组上方展开。关闭 Dock 时快速设置回到系统位置。
开始菜单的底色、模糊、圆角和折射有独立参数。高对比度下由系统接管样式。

停用此 Mod 可恢复 Windows 布局。若需要旧外观，停用本 Mod 后再开启原 Taskbar Styler。

XAML engine based on Windows 11 Taskbar Styler v1.11.2 and Windows 11 Start
Menu Styler v1.8 by m417z, licensed under GNU GPL v3.
The VisualTreeWatcher implementation is based on XAML Diagnostics, see source comments.
*/
// ==/WindhawkModReadme==
