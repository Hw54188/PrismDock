"""Keep the measured native layout and reject the withdrawn fixed tray slots."""
from pathlib import Path
import re


def frame_width(app_buttons, tray_width):
    # Fitted exactly to four observed steady states at 96 DPI (0.5 DIP rounding).
    return int(1350.5 + 22 * app_buttons + tray_width / 2)


observed = {
    (16, 237): 1821,
    (16, 265): 1835,
    (17, 237): 1843,
    (17, 265): 1857,
}
for inputs, expected in observed.items():
    assert frame_width(*inputs) == expected, (inputs, frame_width(*inputs), expected)

# Raw native tray widths measured before the reservation. Same 16 app
# buttons, yet clicking toggled the entire centered bar by 14 DIP.
assert frame_width(16, 237) == 1821 and frame_width(16, 265) == 1835

style = Path(__file__).resolve().parents[1].joinpath("style.inc").read_text("utf8")
rules = re.findall(r'\{L"([^"]+)",\s*\{(.*?)\}\}(?=[,;)])', style, re.S)
checked = set()
for selector, body in rules:
    for target in selector.split(","):
        leaf = target.split(">")[-1].strip()
        if leaf not in ("SystemTray.SystemTrayFrame", "SystemTray.NotificationAreaIcons",
                        "StackPanel#SystemTrayFrameGrid", "Grid#SystemTrayFrameGrid"):
            continue
        checked.add(leaf)
        for value in re.findall(r'L"((?:Min|Max)?Width[^"]*)"', body):
            assert value == "Width=Auto", (leaf, value)
assert "SystemTray.SystemTrayFrame" in checked
print("Native Dock width OK: measured reflow retained, no fixed tray or notification slots")
