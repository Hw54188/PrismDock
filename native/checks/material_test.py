"""Pure policy checks for the Material recipe; does not touch the live mod."""
from pathlib import Path
import re
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import material
import settings


raw = {"GlassAlpha": 34, "Blur": 8, "Corner": 16, "Refraction": 72, "Dispersion": 35}
for role in material.ROLES:
    r = material.resolve(role, "custom", raw)
    assert r["alpha"] == (59 if role == "quickSettings" else
                          45 if role.startswith("start") else 34)
    assert r["corner"] == 16 and r["chromatic"]
    assert material.resolve(role, "unknown", raw)["preset"] == "custom"

for role in material.ROLES:
    assert material.resolve(role, "rich", {**raw, "Corner": 99, "GlassAlpha": 0})["corner"] == 24
    assert material.resolve(role, "balanced", raw)["finish"].pointer_alpha == 0x30
    assert material.resolve(role, "custom", raw)["finish"] == material.PRESETS["custom"]
    assert not material.resolve(role, "custom", {**raw, "Dispersion": 0})["chromatic"]
    assert not material.resolve(role, "custom", {**raw, "Refraction": 0})["chromatic"]
    no_dispersion = material.resolve(role, "custom", {**raw, "Dispersion": 0})
    assert no_dispersion["dispersion"] == 0
    assert material.resolve(role, "custom", {**raw, "GlassAlpha": 85})["alpha"] == 85
assert not material.resolve("startMain", "custom", {**raw, "Blur": 0})["chromatic"]
assert material.resolve("quickSettings", "rich", {**raw, "GlassAlpha": 85})["alpha"] == 85
assert material.resolve("startMain", "rich", raw)["alpha"] == 52
assert abs(material.pointer_span(1000, material.resolve("dock", "custom", raw)) - .096) < 1e-9
assert abs(material.pointer_span(100, material.resolve("dock", "custom", raw)) - .42) < 1e-9
assert material.PRESETS["custom"].pointer_alpha == 0x27
assert len({material.PRESETS[name].pointer_alpha for name in material.PRESETS}) == 4
for name in material.PRESETS:
    finish = material.PRESETS[name]
    assert material.pointer_span(1000, material.resolve("dock", name, raw)) == min(
        finish.pointer_spread, finish.pointer_base / 1000)
try:
    material.resolve("dock", "custom", {"GlassAlpha": 1})
    raise AssertionError("missing raw keys accepted")
except ValueError:
    pass

# Raw optical values are the user's; resolving a finish must never mutate or
# discard them, and the public option list is the policy's preset list.
original = dict(raw)
assert tuple(material.PRESETS) == settings.MATERIAL_PRESETS == ("custom", "clear", "balanced", "rich")
for preset in material.PRESETS:
    for role in material.ROLES:
        result = material.resolve(role, preset, raw)
        assert result["finish"] is material.PRESETS[preset]
        assert result["refraction"] == raw["Refraction"]
assert raw == original

# The generated C++ table must carry every finish value exactly. This is the
# bridge between the pure policy and the runtime; no hand-copied second table.
generated = material.runtime_tables()
assert f"kFinishRuntimeEnabled = {str(material.FINISH_RUNTIME_ENABLED).lower()}" in generated
rows = re.findall(r'\{L"([a-z]+)", \{([^}]+)\}\}', generated)
assert tuple(name for name, _ in rows) == tuple(material.PRESETS)
for name, values in rows:
    parsed = [float(value.rstrip("f")) for value in values.split(",")]
    finish = material.PRESETS[name]
    expected = [float(getattr(finish, key)) for key in material.FINISH_KEYS]
    assert parsed == expected, (name, parsed, expected)
print(f"Material pure recipes OK: {len(material.ROLES)} roles, {len(material.PRESETS)} presets, clamps, readability floors, chromatic path")
print(f"Material runtime table OK: {len(rows)} presets match exactly; finish runtime enabled={material.FINISH_RUNTIME_ENABLED}")
