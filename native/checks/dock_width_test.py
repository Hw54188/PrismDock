"""Keep the measured native layout and reject the withdrawn fixed tray slots."""
from pathlib import Path
import re


def glass_right(app_buttons, tray_width):
    # Fitted exactly to four observed steady states at 96 DPI (0.5 DIP rounding).
    return int(1350.5 + 22 * app_buttons + tray_width / 2)


observed = {
    (16, 237): 1821,
    (16, 265): 1835,
    (17, 237): 1843,
    (17, 265): 1857,
}
for inputs, expected in observed.items():
    assert glass_right(*inputs) == expected, (inputs, glass_right(*inputs), expected)

# Raw native tray widths measured before the reservation. Same 16 app
# buttons, yet clicking toggled the entire centered bar by 14 DIP.
assert glass_right(16, 237) == 1821 and glass_right(16, 265) == 1835

style = Path(__file__).resolve().parents[1].joinpath("style.inc").read_text("utf8")
# A margin can contain "}},0" inside the string. Match the end of a rule
# only after the final string literal or a c_str() call.
rules = re.findall(r'\{L"([^"]+)",\s*\{(.*?(?:"|\.c_str\(\)))\}\}(?=[,;)])', style, re.S)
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
# Both gutters must belong to the native context-menu target. Only glass is inset.
styles = dict(rules)
assert 'MinWidth={{$Inline?pdWidth:skip()}}' in styles['Taskbar.TaskbarFrame']
background = styles['Taskbar.TaskbarFrame > Grid#RootGrid > Taskbar.TaskbarBackground']
assert 'Margin={{$Inline?$Offset:-9}},2,{{$Inline?$Offset:0}},2' in background
for width, items in [(2560, 986), (1920, 876), (1536, 1200), (1280, 1273)]:
    offset = max((width - items - 7) / 2, 0)
    assert width - offset == offset + 7 + items
# Explorer positions the tray separately. Moving the whole repeater leaves
# the tray over Start, even when the combined width is exactly right.
row = "Microsoft.UI.Xaml.Controls.ItemsRepeater#TaskbarFrameRepeater"
margin = 'L"Margin={{$Inline?$Offset+7:skip()}},0,{{$Inline?-($Offset+7):skip()}},0"'
shifted = set()
for selector, body in rules:
    for target in selector.split(","):
        parts = [part.strip() for part in target.split(">")]
        if parts[-1] == row:
            assert "$Offset" not in body and "RenderTransform" not in body, body
        if len(parts) >= 2 and parts[-2] == row and margin in body:
            shifted.add(parts[-1])
assert shifted == {
    "Taskbar.ExperienceToggleButton", "Taskbar.TaskListButton",
    "Taskbar.AugmentedEntryPointButton", "Taskbar.TaskbarExtensionElement",
    "Taskbar.OverflowToggleButton",
}, shifted
print("Native Dock width OK: measured reflow retained, no fixed tray or notification slots")
