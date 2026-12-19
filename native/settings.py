"""Unified Windhawk settings. Running this file only previews the migration."""
from configparser import ConfigParser
import json
from pathlib import Path
import sys


def text(en, zh):
    return {"en": en, "zh-CN": zh}


MATERIAL_PRESETS = ("custom", "clear", "balanced", "rich")
MATERIAL_OPTIONS = {
    "Material.Preset": (
        ("custom", "Custom (0.5.x)"),
        ("clear", "Clear"),
        ("balanced", "Balanced"),
        ("rich", "Rich"),
    ),
}


def glass(start=False):
    tint_hint = (
        text("45–85. A higher value can make light text easier to read.",
             "45–85。调高可让浅色文字更清楚。") if start else
        text("0–85. Quick Settings uses at least 59% to keep text readable.",
             "0–85。快速设置面板最低使用 59%，保证文字可读。")
    )
    return [
        ("GlassAlpha", 75 if start else 34, text("Tint (%)", "底色浓度（%）"), tint_hint),
        ("Blur", 16 if start else 8, text("Blur radius", "模糊半径"),
         text("0–30. Higher values blur the background more.", "0–30。数值越大，背景越模糊。")),
        ("Corner", 16, text("Corner radius", "圆角半径"),
         text("6–24 logical pixels.", "6–24 个逻辑像素。")),
        ("Refraction", 10 if start else 72, text("Edge refraction", "边缘折射"),
         text("0–100. Setting it to 0 also disables dispersion.", "0–100。设为 0 同时关闭色散。")),
        ("Dispersion", 35, text("Edge dispersion", "边缘色散"),
         text("0–100. Set to 0 to turn off dispersion without affecting refraction.",
              "0–100。设为 0 可单独关闭色散。")),
    ]


# None denotes top-level switches. Keep keys and order stable when refining labels.
GROUPS = [
    (None, None, [
        ("Dock", True, text("Taskbar Dock", "任务栏 Dock"),
         text("Controls taskbar layout, glass, animations, and the notification area.",
              "控制任务栏布局、玻璃、动画和通知区域。")),
        ("StartMenu", True, text("Start menu", "开始菜单"),
         text("Controls the main panel, search box, and mobile-device sidebar.",
              "控制主面板、搜索框和手机侧栏。")),
        ("QuickSettings", True, text("Quick Settings", "快速设置"),
         text("Uses the Dock glass. If the taskbar buttons cannot be found, it keeps its system position.",
              "使用 Dock 玻璃。找不到任务栏按钮时保留系统位置。")),
    ]),
    ("Motion", text("Dock animation", "Dock 动画"), [
        ("Animation", True, text("Enable hover animation", "启用悬停动画"),
         text("Controls icon scaling, neighboring icon movement, and the pointer-following highlight.",
              "控制图标缩放、相邻图标移动和跟随高光。")),
        ("Magnify", 130, text("Icon magnification (%)", "图标放大比例（%）"),
         text("100–150. Set to 100 to keep the highlight without enlarging icons.",
              "100–150。设为 100 保留高光，关闭放大。")),
        ("Radius", 96, text("Mouse influence radius", "鼠标影响半径"),
         text("40–220 logical pixels. Higher values include more icons in the animation.",
              "40–220 个逻辑像素。数值越大，参与动画的图标越多。")),
    ]),
    ("Layout", text("Task buttons and notification area", "任务按钮与通知区域"), [
        ("AppBackground", False, text("Show app-button backgrounds", "显示应用按钮背景"),
         text("When enabled, limits magnification so icons stay inside their background plates.",
              "开启后会限制放大幅度，避免图标超出底板。")),
        ("SingleLine", True, text("Time-only clock", "时钟只显示时间"),
         text("Turn off to restore the date.", "关闭后恢复日期。")),
        ("GridIcon", True, text("Use four-square tray icon", "使用四格托盘图标"),
         text("Turn off to restore the hidden-icons arrow.", "关闭后恢复隐藏图标箭头。")),
    ]),
    ("DockGlass", text("Dock and Quick Settings · Glass", "Dock 与快速设置 · 玻璃"), glass()),
    ("StartGlass", text("Start menu · Glass", "开始菜单 · 玻璃"), glass(start=True)),
    ("Advanced", text("Advanced and diagnostics", "高级与诊断"), [
        ("Diagnostics", False, text("Log taskbar layout", "记录任务栏布局"),
         text("For debugging only. Briefly rescales one icon and records its dimensions.",
              "仅供调试。会短暂缩放一个图标并记录尺寸。")),
    ]),
    # Appended after the original twenty keys so their order and defaults stay
    # byte-for-byte stable for existing installations and rollback tooling.
    ("Material", text("Material finish", "材质收尾"), [
        ("Preset", "custom", text("Glass finish preset", "玻璃材质预设"),
         text("Custom keeps the 0.5.x appearance. Clear, Balanced and Rich are opt-in Lume-inspired finishes and never replace your stored tint, blur, corner, refraction or dispersion.",
              "自定义保留 0.5.x 外观。通透、均衡、丰润是需主动选择的 Lume 风格收尾，不会替换已保存的底色、模糊、圆角、折射或色散数值。")),
    ]),
]


def localized_lines(indent, key, value):
    return [f"{indent}{key}: {value['en']}",
            f"{indent}{key}:zh-CN: {value['zh-CN']}"]


def metadata():
    lines = ["// ==WindhawkModSettings==", "/*"]
    for group, title, fields in GROUPS:
        indent = "  " if group else ""
        if group:
            lines.append(f"- {group}:")
        for key, default, label, hint in fields:
            lines.append(f"{indent}- {key}: {str(default).lower()}")
            lines.extend(localized_lines(indent + "  ", "$name", label))
            lines.extend(localized_lines(indent + "  ", "$description", hint))
            path = f"{group}.{key}" if group else key
            if path in MATERIAL_OPTIONS:
                lines.append(f"{indent}  $options:")
                for value, label_text in MATERIAL_OPTIONS[path]:
                    lines.append(f"{indent}  - {value}: {label_text}")
        if group:
            lines.extend(localized_lines("  ", "$name", title))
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
            if isinstance(default, str):
                value = str(old.get(path, legacy.get(key, default))).strip().lower()
                result[path] = value if value in MATERIAL_PRESETS else "custom"
            else:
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
