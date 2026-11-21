"""Building blocks for the oracle's key/touch scripts (a game's tools/scenarios.py).

A script is a list of (tick, op, arg): op "+"/"-" presses/releases key code arg; "P"/"D"/"R" press,
drag and release the pointer at arg = "x y" (screen pixels).
"""
UP, DOWN, LEFT, RIGHT, FIRE, SOFT_L, SOFT_R = -1, -2, -3, -4, -5, -6, -7
NUM = {n: 48 + n for n in range(10)}
STAR, POUND = 42, 35


def tap(events, tick, key, hold=1):
    events.append((tick, "+", key))
    events.append((tick + hold, "-", key))


def touch(events, tick, x, y, hold=1, drag=None):
    """A tap (or a swipe to drag=(x2, y2)) at screen pixel (x, y)."""
    events.append((tick, "P", f"{x} {y}"))
    if drag is not None:
        for k in range(1, hold):
            events.append((tick + k, "D", f"{x + (drag[0] - x) * k // hold} {y + (drag[1] - y) * k // hold}"))
        x, y = drag
    events.append((tick + hold, "R", f"{x} {y}"))


def mash(events, rng, start, end, keys):
    """Random overlapping key holds, like mashing a keypad."""
    t = start
    while t < end:
        key = rng.choice(keys)
        hold = rng.choice((1, 1, 2, 3, 5, 8, 13, 21, 34))
        tap(events, t, key, hold)
        t += rng.choice((1, 1, 2, 3, 4, 6, 9))


def write_script(path, events):
    path.write_text("".join(f"{t} {op} {key}\n" for t, op, key in sorted(events, key=lambda e: e[0])), encoding="ascii")


def keypad_mash(events, rng, start, end, keys, max_held=3):
    """mash as a phone keypad allows it: a key is not pressed again while it is held, and at most
    max_held keys are down at once. Games that count or toggle held keys (Devil May Cry 4's o.g,
    Devil May Cry 3D's XOR on release) go wrong on presses a keypad cannot make."""
    held_until = {}
    t = start
    while t < end:
        key = rng.choice(keys)
        hold = rng.choice((1, 1, 2, 3, 5, 8, 13, 21, 34))
        held = sum(1 for u in held_until.values() if u >= t)
        if held_until.get(key, -1) < t and held < max_held:
            tap(events, t, key, hold)
            held_until[key] = t + hold
        t += rng.choice((1, 1, 2, 3, 4, 6, 9))
