# Prism Dock（棱镜 Dock）

[English](README.md) | **简体中文**

Prism Dock 是为 Windows 11 开发的 [Windhawk](https://windhawk.net/) Mod。一个 Mod 就能为任务栏、开始菜单和快速设置加上玻璃效果，三个区域可以独立开关，无需另外安装样式或动画 Mod。

**自研的 Dock 布局、动画与玻璃折射**会随系统界面一起变化。打开应用或拖动托盘图标时，玻璃左缘跟随「开始」按钮，右缘贴合通知区域。鼠标滑过时，应用图标根据相邻按钮的可用空间放大，靠近托盘时逐渐回落。

Windows 保留原生按钮、菜单和点击区域。右键单击居中玻璃两侧的任务栏空白处，仍能打开含「任务管理器」和「任务栏设置」的系统菜单。

> [!IMPORTANT]
> **兼容性：** Prism Dock 0.6.11 仅在 Windows 11 x64 **内部版本 26300** 上初始化。安装前按 `Win + R` 运行 `winver`，确认系统内部版本。当前布局针对屏幕底部居中的横向任务栏调校；多显示器、其他 DPI 或缩放设置尚未充分测试。

[查看完整源码](native/prism-dock.wh.cpp) · [下载当前单文件源码](https://raw.githubusercontent.com/Hw54188/PrismDock/main/native/prism-dock.wh.cpp) · [反馈问题](https://github.com/Hw54188/PrismDock/issues)

## 安装

1. 在 Windhawk 中停用会修改相同区域的样式和动画 Mod。如果使用过独立版「棱镜开始菜单」，也请先停用它。
2. 打开上方单文件源码链接，复制全部 C++ 源码。在 Windhawk 中选择「创建新 Mod」，用源码替换编辑器里的模板，保存并编译。
3. 启用「棱镜 Dock」并打开设置。顶部的三个开关分别控制任务栏 Dock、开始菜单和快速设置。

若 Windhawk 使用进程白名单，请确认已允许 `explorer.exe`、`StartMenuExperienceHost.exe` 和 `ShellHost.exe`。关闭相应开关或停用整个 Mod 即可恢复系统原生样式。高对比度下 Mod 不会初始化。

## 外观与调节

设置项名称和说明跟随 Windhawk 的界面语言：英文界面显示英文，简体中文界面显示中文。

Mod 内置的「详情」页也采用中英双语并排排版，包含功能亮点、快速上手与兼容性说明。

| 设置组 | 选项、默认值与范围 |
| --- | --- |
| **顶层开关** | **任务栏 Dock**、**开始菜单**、**快速设置**默认全部开启，可分别关闭。 |
| **Dock 动画** | **启用悬停动画**：默认开启。**图标放大比例（%）**：130%，范围 100–150%；设为 100% 时保留跟随高光，不再放大图标。**鼠标影响半径**：96 个逻辑像素，范围 40–220。 |
| **任务按钮与通知区域** | **显示应用按钮背景**：默认关闭；开启后会限制放大幅度，避免图标超出底板。**时钟只显示时间**：默认开启，关闭后恢复日期。**使用四格托盘图标**：默认开启，关闭后恢复隐藏图标箭头。 |
| **Dock 与快速设置 · 玻璃** | **底色浓度（%）**：34%，范围 0–85。**模糊半径**：8，范围 0–30。**圆角半径**：16 个逻辑像素，范围 6–24。**边缘折射**：72，范围 0–100。**边缘色散**：35，范围 0–100。快速设置使用这组玻璃参数，底色浓度最低为 59%，并尽量跟随网络、音量、电池按钮组；找不到该按钮组时保留系统原生位置。 |
| **开始菜单 · 玻璃** | **底色浓度（%）**：75%，范围 45–85。**模糊半径**：16，范围 0–30。**圆角半径**：16 个逻辑像素，范围 6–24。**边缘折射**：10，范围 0–100。**边缘色散**：35，范围 0–100。主面板和手机侧栏共用这组值，并与 Dock 参数独立保存。 |
| **高级与诊断** | **记录任务栏布局**：默认关闭。仅供调试：会短暂缩放一个图标并记录其尺寸，日常使用建议关闭。 |
| **材质** | 默认预设为 `custom`，沿用已有玻璃设置。可选择 `clear`、`balanced` 或 `rich` 调整高光和底色。 |

想让玻璃边缘更清晰，可先将**边缘色散**调到 0。想只保留普通模糊，可将**边缘折射**调到 0，这会同时关闭色散。

## 开发

生成的单文件 [native/prism-dock.wh.cpp](native/prism-dock.wh.cpp) 可直接用于安装。开发时请修改 `.inc` 源文件和[设置定义](native/settings.py)，再重新生成单文件。不要手动编辑生成文件：[native/build.py](native/build.py) 会覆盖它，并在生成时校验两份固定上游源码的 SHA-256。

在 Windows 上使用 Python 3.9+：

```powershell
python native/build.py --source
git diff --exit-code -- native/prism-dock.wh.cpp
```

第二条命令用于确认重新生成后，仓库中的单文件源码没有变化。

本地编译和动画测试使用安装在 `%LOCALAPPDATA%\Windhawk` 下的 Windhawk 1.7.3 便携版及其编译器。下列命令只构建和测试，不会替换正在使用的 Mod。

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

`build.py` 会编译 `native/prism-dock.dll` 并写入 `native/build.json` 构建清单。回归测试覆盖 8、16、32 ms 的图标阻尼曲线、双语设置兼容性、材质、托盘边界与宽度、计时器调度、贴图缓存和快速设置定位回退。

`timer_benchmark.py` 在独立消息窗口中模拟 250 Hz 鼠标移动，最长持续 120 ms，测量首次收到 `WM_TIMER` 的时间。可传入本机可信的旧版 `motion.inc` 路径做对照。每版运行 51 次，不移动桌面光标。结果受系统调度影响，无法据此判断实际帧率或屏幕显示延迟。

### 动画如何跟随 Windows

- 调整动画开关、放大比例或影响半径后，当前任务栏直接应用新设置。点击后，Dock 跟踪按钮和托盘位置，连续几帧稳定后停止，最长跟踪一秒。
- Windows 根据应用和托盘内容调整整栏宽度。开启动画时，玻璃左缘会等待原生「开始」按钮移动。相邻两次快速更新的间隔相近时，Dock 使用平均间隔来减少留白抖动。
- 连续开关多个窗口时，原生按钮可能短暂贴合，开始区宽度也可能有几像素的瞬时偏差。

Windhawk 入口和按进程更新逻辑位于 [mod.inc](native/mod.inc)，[config.inc](native/config.inc) 定义各宿主读取哪些设置。任务栏由[布局](native/style.inc)、[动画](native/motion.inc) 和[折射](native/lens.inc) 组成。[快速设置](native/quick-settings.inc) 负责面板定位，[开始菜单](native/start/start.inc) 使用[独立折射算法](native/start/lens.inc)。

## 许可与来源

按 [GNU GPL v3.0](LICENSE) 发布，标识为 `GPL-3.0-only`。Prism Dock 0.6.11（2026-12-23）修改了原有的窗口接入、XAML 样式和画刷逻辑，加入 Dock 布局、悬停动画、玻璃折射、快速设置定位、统一设置，以及英文与简体中文本地化。

- m417z 的 [Windows 11 Taskbar Styler 1.11.2](https://windhawk.net/mods/windows-11-taskbar-styler) 和 [Windows 11 Start Menu Styler 1.8](https://windhawk.net/mods/windows-11-start-menu-styler) 提供上游基础，仓库保留两份固定版本的源码与原始署名。
- XAML 观察与画刷实现源自 [TranslucentTB ExplorerTAP](https://github.com/TranslucentTB/TranslucentTB/tree/release/ExplorerTAP)。
- 布局参考 [Windows 11 Taskbar Styling Guide](https://github.com/ramensoftware/windows-11-taskbar-styling-guide)，悬停交互参考 Ph0en1x-dev 的 Taskbar Dock Animation。
