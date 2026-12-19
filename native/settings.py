"""Unified Windhawk settings. Running this file only previews the migration."""
from configparser import ConfigParser
import json
from pathlib import Path
import sys


def glass(start=False):
    return [
        ("GlassAlpha", 75 if start else 34, "底色浓度（%）",
         "45–85。调高可让浅色文字更清楚。" if start else
         "0–85。快速设置面板最低使用 59%，保证文字可读。"),
        ("Blur", 16 if start else 8, "模糊半径", "0–30。数值越大，背景越模糊。"),
        ("Corner", 16, "圆角半径", "6–24 个逻辑像素。"),
        ("Refraction", 10 if start else 72, "边缘折射", "0–100。设为 0 同时关闭色散。"),
        ("Dispersion", 35, "边缘色散", "0–100。设为 0 可单独关闭色散。"),
    ]


# None denotes top-level switches. Keep keys stable when refining labels.
GROUPS = [
    (None, "", [
        ("Dock", True, "任务栏 Dock", "控制任务栏布局、玻璃、动画和通知区域。"),
        ("StartMenu", True, "开始菜单", "控制主面板、搜索框和手机侧栏。"),
        ("QuickSettings", True, "快速设置", "使用 Dock 玻璃。找不到任务栏按钮时保留系统位置。"),
    ]),
    ("Motion", "Dock 动画", [
        ("Animation", True, "启用悬停动画", "控制图标缩放、相邻图标移动和跟随高光。"),
        ("Magnify", 130, "图标放大比例（%）", "100–150。设为 100 保留高光，关闭放大。"),
        ("Radius", 96, "鼠标影响半径", "40–220 个逻辑像素。数值越大，参与动画的图标越多。"),
    ]),
    ("Layout", "任务按钮与通知区域", [
        ("AppBackground", False, "显示应用按钮背景", "开启后会限制放大幅度，避免图标超出底板。"),
        ("SingleLine", True, "时钟只显示时间", "关闭后恢复日期。"),
        ("GridIcon", True, "使用四格托盘图标", "关闭后恢复隐藏图标箭头。"),
    ]),
    ("DockGlass", "Dock 与快速设置 · 玻璃", glass()),
    ("StartGlass", "开始菜单 · 玻璃", glass(start=True)),
    ("Advanced", "高级与诊断", [
        ("Diagnostics", False, "记录任务栏布局", "仅供调试。会短暂缩放一个图标并记录尺寸。"),
    ]),
]


def metadata():
    lines = ["// ==WindhawkModSettings==", "/*"]
    for group, title, fields in GROUPS:
        indent = "  " if group else ""
        if group:
            lines.append(f"- {group}:")
        for key, default, label, hint in fields:
            lines.extend([f"{indent}- {key}: {str(default).lower()}",
                          f"{indent}  $name: {label}",
                          f"{indent}  $description: {hint}"])
        if group:
            lines.append(f"  $name: {title}")
    return "\n".join(lines + ["*/", "// ==/WindhawkModSettings==", ""])


def read_ini(path):
    parser = ConfigParser(interpolation=None)
    parser.optionxform = str
    if path.exists():
        data = path.read_bytes()
        parser.read_string(data.decode("utf-16" if data.startswith(b"\xff\xfe") else "utf-8-sig"))
    return parser


def migrate(dock, start):
    """Prefer unified values, then legacy values from the owning mod."""
    old = dock["Settings"] if "Settings" in dock else {}
    menu = start["Settings"] if "Settings" in start else {}
    result = {}
    for group, _, fields in GROUPS:
        for key, default, _, _ in fields:
            path = f"{group}.{key}" if group else key
            if key in ("Dock", "StartMenu"):
                owner = dock if key == "Dock" else start
                default = not owner.getboolean("Mod", "Disabled", fallback=False)
            legacy = menu if group == "StartGlass" else old
            result[path] = int(old.get(path, legacy.get(key, default)))
    return result


if __name__ == "__main__":
    if len(sys.argv) == 4 and sys.argv[1] == "--migrate-json":
        migrated = migrate(read_ini(Path(sys.argv[2])), read_ini(Path(sys.argv[3])))
        print(json.dumps(migrated, ensure_ascii=True))
        sys.exit(0)
    config = Path(__file__).resolve().parents[1] / "config"
    print(metadata())
    print("[Settings]")
    for name, value in migrate(*(read_ini(config / f"local@prism-{mod}.ini")
                                 for mod in ("dock", "start"))).items():
        print(f"{name}={value}")
