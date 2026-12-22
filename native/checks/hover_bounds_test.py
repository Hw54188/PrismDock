"""Pure policy checks for the tray-edge hover bound (mirrors motion.inc).

The fixture values are the measured pre-fix steady/transient layouts at 96 DPI.
No WinRT or live mod access: this locks the geometry rule, while the live
`MotionGeometry` diagnostic locks the actual runtime writes.
"""
import math

CLEARANCE = 2.0
ICON = 24.0


def legacy(box_x, box_width, goal, shift):
    center = box_x + box_width * .5
    return center + ICON * goal * .5 + shift


def bound(box_x, box_width, goal, shift, tray_left, icon=ICON, clearance=CLEARANCE):
    """Return (goal, shift, visual_right, bounded) for one app image."""
    center = box_x + box_width * .5
    right = center + icon * goal * .5 + shift
    if box_x + box_width + 2 * clearance <= tray_left:
        return goal, shift, right, False
    padding = min(clearance, (box_width - icon) * .5)
    left_edge = box_x + padding
    right_limit = min(tray_left, box_x + box_width) - padding
    left_edge = min(left_edge, right_limit - 4.0)
    goal = min(goal, (right_limit - left_edge) / icon)
    half_width = icon * goal * .5
    shift = min(max(shift, left_edge + half_width - center), right_limit - half_width - center)
    right = center + icon * goal * .5 + shift
    return goal, shift, right, True


# Steady layout observed in two independent sessions: the last button ends at
# the tray edge, magnification peaks at about 1.35, and the icon stays clear.
for tray in (1584.0, 1606.0, 1628.0, 1634.0):
    box_x = tray - 44.0
    goal, shift, right, bounded = bound(box_x, 44.0, 1.35, 1.0, tray)
    assert right <= tray - CLEARANCE
    assert abs(goal - 1.35) < 1e-12 and abs(shift - 1.0) < 1e-12

# Measured regression: 16.609 s after sample start, after a real left-up at
# (1557,1423). Native button reflow put the rightmost button at x=1561.97
# while the expanded tray started at 1592. Legacy magnification painted
# 8.427 DIP into the tray. The bound keeps the icon in the visible slot.
x, tray, goal, shift = 1561.97, 1592.0, 1.32528, 0.54917
old_right = legacy(x, 44.0, goal, shift)
assert old_right - tray > 8.4
new_goal, new_shift, new_right, bounded = bound(x, 44.0, goal, shift, tray)
assert bounded and new_goal < goal and new_shift < 0
assert new_right <= tray - CLEARANCE + 1e-9
assert math.isclose(new_right, tray - CLEARANCE, abs_tol=1e-9)

# A second measured collision at 22.391 s (button x=1539.70, tray x=1570).
x, tray, goal, shift = 1539.70, 1570.0, 1.13239, .736
old_right = legacy(x, 44.0, goal, shift)
assert old_right - tray > 5.9
new_goal, new_shift, new_right, bounded = bound(x, 44.0, goal, shift, tray)
assert bounded and new_right <= tray - CLEARANCE + 1e-9

# An earlier settled button has no tray constraint.
goal, shift, right, bounded = bound(1518.0, 44.0, 1.35, 1.0, 1606.0)
assert not bounded and goal == 1.35 and shift == 1.0

# The edge button can overlap the tray while the image still fits.
for overlap in (.01, .68, 1.79, 4.49, 8.):
    goal, shift, right, _ = bound(0., 44., 1., 0., 44.-overlap)
    assert (goal, shift, right) == (1., 0., 34.)
goal, shift, right, _ = bound(0., 44., 1., 0., 34.)
assert goal == 1. and shift == -2. and right == 32.

# A severe (short-lived) overlap still fits by shrinking below 1x if needed.
goal, shift, right, bounded = bound(1580.0, 44.0, 1.35, .8, 1592.0)
assert bounded and goal < 1.0 and right <= 1592.0 - CLEARANCE + 1e-9

# With background plates, a lateral shift was previously suppressed. The
# collision bound is a visibility guard and still applies while overlapping.
goal, shift, right, bounded = bound(x, 44.0, 1.13239, 0.0, tray)
assert bounded and right <= tray - CLEARANCE + 1e-9

print("Hover tray-edge bound OK: steady layout unchanged; two measured native-reflow collisions contained with 2 DIP clearance")
