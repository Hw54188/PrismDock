# Prism Dock · 棱镜 Dock

一个 [Windhawk](https://windhawk.net/) 插件，为 Windows 11 的任务栏、开始菜单和快速设置加上玻璃背景。三个区域可以单独开关，保留系统原生按钮、菜单和点击区域。

**兼容性**　0.5.0 仅在 Windows 11 x64 **内部版本 26300** 上启用。按 `Win + R` 运行 `winver` 查看版本。当前布局针对底部居中的横向任务栏，多显示器和其他 DPI 尚未充分测试。

[查看完整源码](native/prism-dock.wh.cpp) · [下载 0.5.0 单文件](https://raw.githubusercontent.com/Hw54188/PrismDock/v0.5.0/native/prism-dock.wh.cpp) · [反馈问题](https://github.com/Hw54188/PrismDock/issues)

## 安装

1. 在 Windhawk 中停用会修改相同区域的样式和动画插件。如果使用过独立版「棱镜开始菜单」，也请先将它停用。
2. 打开上方单文件链接，复制全部 C++ 源码。在 Windhawk 中选择「创建新 Mod」，用源码替换编辑器里的模板，保存并编译。
3. 启用「棱镜 Dock」，打开设置页。顶部的三个开关分别控制任务栏、开始菜单和快速设置。

若 Windhawk 使用进程白名单，请检查是否允许 `explorer.exe`、`StartMenuExperienceHost.exe` 和 `ShellHost.exe`。若想恢复系统样式，可关闭相应开关或停用整个插件。高对比度下插件不会初始化。

## 调整外观

| 区域 | 可以调整的效果 |
| --- | --- |
| 任务栏 | 悬停放大和跟随高光。放大比例设为 100% 时只保留高光。 |
| 按钮与通知区域 | 应用按钮底板、单行时钟、四格托盘图标。 |
| Dock 与快速设置 | 共用底色、模糊、圆角、折射和色散。快速设置底色至少为 59%，面板尽量跟随网络和音量按钮。 |
| 开始菜单 | 主面板和手机侧栏有独立玻璃参数。底色默认 75%，模糊半径默认 16。 |

想让边缘更清晰，可以先把色散调到 0。想只保留普通模糊，把折射调到 0 即可。高级设置中的布局诊断会短暂缩放一个图标，日常使用建议关闭。

## 开发

直接安装只需要 [prism-dock.wh.cpp](native/prism-dock.wh.cpp)。开发时修改 `.inc` 文件和 [设置定义](native/settings.py)，再生成单文件。构建脚本会校验两份上游源码的 SHA-256。

```powershell
python native/build.py --source
git diff --exit-code -- native/prism-dock.wh.cpp
```

在 Windows 上使用 Python 3.9+。本地编译和动画测试使用安装在 `%LOCALAPPDATA%\Windhawk` 的 Windhawk 1.7.3 便携版及其编译器。下列命令只构建和测试，不会替换正在使用的插件。

```powershell
python native/build.py
python native/checks/motion_test.py
```

入口和按进程更新逻辑见 [mod.inc](native/mod.inc) 与 [config.inc](native/config.inc)。任务栏由 [布局](native/style.inc)、[动画](native/motion.inc) 和 [折射](native/lens.inc) 组成。[快速设置](native/quick-settings.inc) 负责面板定位，[开始菜单](native/start/start.inc) 使用[独立折射算法](native/start/lens.inc)。

## 许可与来源

按 [GNU GPL v3.0](LICENSE) 发布，标识为 `GPL-3.0-only`。Prism Dock 0.5.0（2026-12-19）修改了原有的窗口接入、XAML 样式和画刷逻辑，加入 Dock 布局、悬停动画、玻璃折射、快速设置定位和统一设置。

- m417z 的 [Windows 11 Taskbar Styler 1.11.2](https://windhawk.net/mods/windows-11-taskbar-styler) 和 [Windows 11 Start Menu Styler 1.8](https://windhawk.net/mods/windows-11-start-menu-styler) 提供上游基础，仓库保留两份固定版本的源码与原始署名。
- XAML 观察与画刷实现源自 [TranslucentTB ExplorerTAP](https://github.com/TranslucentTB/TranslucentTB/tree/release/ExplorerTAP)。
- 布局参考 [Windows 11 Taskbar Styling Guide](https://github.com/ramensoftware/windows-11-taskbar-styling-guide)，悬停交互参考 Ph0en1x-dev 的 Taskbar Dock Animation。
