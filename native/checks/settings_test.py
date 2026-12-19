"""Check localized settings metadata and its stable runtime defaults."""
from configparser import ConfigParser
from pathlib import Path
import re
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import settings


legacy_expected = [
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
expected = legacy_expected + [("Material.Preset", "custom")]

flattened = [
    (f"{group}.{key}" if group else key, default)
    for group, _, fields in settings.GROUPS
    for key, default, _, _ in fields
]
assert flattened == expected, "Runtime setting keys, order, or defaults changed"
assert flattened[:20] == legacy_expected, "The original twenty keys or their order changed"
assert settings.migrate(ConfigParser(), ConfigParser()) == {
    key: (default if isinstance(default, str) else int(default)) for key, default in expected
}
# Existing configurations without the new key get custom; stored raw values do
# not change, and an unknown finish name is never allowed to override custom.
existing = ConfigParser()
existing.optionxform = str
existing.read_dict({"Settings": {
    "DockGlass.GlassAlpha": "41", "StartGlass.Blur": "11", "DockGlass.Corner": "24",
    "StartGlass.GlassAlpha": "77", "DockGlass.Blur": "9", "DockGlass.Refraction": "10",
    "DockGlass.Dispersion": "0", "StartGlass.Corner": "20", "StartGlass.Refraction": "0",
    "StartGlass.Dispersion": "12",
}})
migrated = settings.migrate(existing, ConfigParser())
assert migrated["Material.Preset"] == "custom"
assert (migrated["DockGlass.GlassAlpha"], migrated["StartGlass.Blur"],
        migrated["DockGlass.Corner"], migrated["StartGlass.GlassAlpha"]) == (41, 11, 24, 77)
existing.set("Settings", "Material.Preset", "rich")
assert settings.migrate(existing, ConfigParser())["Material.Preset"] == "rich"
existing.set("Settings", "Material.Preset", "not-a-preset")
assert settings.migrate(existing, ConfigParser())["Material.Preset"] == "custom"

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
assert len(english_names) == len(chinese_names) == 27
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

assert len(re.findall(r"^\s*- [A-Za-z.]+: (?:true|false|\d+|custom)$", block, re.M)) == len(expected)
assert block.count("$options:") == 1
assert re.findall(r"^\s*- ([a-z]+): ", block.split("$options:", 1)[1], re.M) == list(settings.MATERIAL_PRESETS)
print(f"{len(expected)} settings ({len(legacy_expected)} legacy unchanged + Material.Preset), {len(english_names) - len(expected)} groups: English and zh-CN metadata OK; defaults unchanged")
