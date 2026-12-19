"""Check localized settings metadata and its stable runtime defaults."""
from configparser import ConfigParser
from pathlib import Path
import re
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import settings


expected = [
    ("Dock", True),
    ("StartMenu", True),
    ("QuickSettings", True),
    ("Motion.Animation", True),
    ("Motion.Magnify", 130),
    ("Motion.Radius", 96),
    ("Layout.AppBackground", False),
    ("Layout.SingleLine", True),
    ("Layout.GridIcon", True),
    ("DockGlass.GlassAlpha", 34),
    ("DockGlass.Blur", 8),
    ("DockGlass.Corner", 16),
    ("DockGlass.Refraction", 72),
    ("DockGlass.Dispersion", 35),
    ("StartGlass.GlassAlpha", 75),
    ("StartGlass.Blur", 16),
    ("StartGlass.Corner", 16),
    ("StartGlass.Refraction", 10),
    ("StartGlass.Dispersion", 35),
    ("Advanced.Diagnostics", False),
]

flattened = [
    (f"{group}.{key}" if group else key, default)
    for group, _, fields in settings.GROUPS
    for key, default, _, _ in fields
]
assert flattened == expected, "Runtime setting keys, order, or defaults changed"
assert settings.migrate(ConfigParser(), ConfigParser()) == {
    key: int(default) for key, default in expected
}

english_names, chinese_names = [], []
english_hints, chinese_hints = [], []
for group, title, fields in settings.GROUPS:
    for key, _, label, hint in fields:
        assert set(label) == {"en", "zh-CN"}, key
        assert set(hint) == {"en", "zh-CN"}, key
        english_names.append(label["en"])
        chinese_names.append(label["zh-CN"])
        english_hints.append(hint["en"])
        chinese_hints.append(hint["zh-CN"])
    if group:
        assert set(title) == {"en", "zh-CN"}, group
        english_names.append(title["en"])
        chinese_names.append(title["zh-CN"])

cjk = re.compile(r"[\u4e00-\u9fff]")
assert all(value.strip() and not cjk.search(value) for value in english_names + english_hints)
assert all(cjk.search(value) for value in chinese_names + chinese_hints)
assert len(english_names) == len(chinese_names) == 25
repeated = {value for value in english_names if english_names.count(value) > 1}
assert repeated == {"Tint (%)", "Blur radius", "Corner radius", "Edge refraction", "Edge dispersion"}

block = settings.metadata()
assert block.startswith("// ==WindhawkModSettings==\n/*\n")
assert block.endswith("*/\n// ==/WindhawkModSettings==\n")
for prefix, expected_values in (
    (r"^\s*\$name: (.+)$", english_names),
    (r"^\s*\$name:zh-CN: (.+)$", chinese_names),
    (r"^\s*\$description: (.+)$", english_hints),
    (r"^\s*\$description:zh-CN: (.+)$", chinese_hints),
):
    assert re.findall(prefix, block, re.M) == expected_values, prefix

assert len(re.findall(r"^\s*- [A-Za-z]+: ", block, re.M)) == len(expected)
print(f"{len(expected)} settings, {len(english_names) - len(expected)} groups: English and zh-CN metadata OK; defaults unchanged")
