"""The oracle's scenarios for @@TITLE@@ (`j2pk oracle`, `j2pk verify`).

SYS_PROPS are what the original class files see (oracle.sys.* = System.getProperty, oracle.prop.* =
the manifest); scenario(seed, ticks) is the scripted input, the same for both sides.
"""
import random

from j2pk.script import DOWN, FIRE, LEFT, NUM, RIGHT, SOFT_L, SOFT_R, UP, mash, tap

# The JAR's manifest, as game_host.h's appProperty table (keep the two the same).
MANIFEST = @@MANIFEST_PY@@
SYS_PROPS = {"oracle.sys.microedition.platform": "@@PLATFORM@@", **{"oracle.prop." + k: v for k, v in MANIFEST.items()},
             "oracle.width": "@@BASE_W@@", "oracle.height": "@@BASE_H@@"}


def boot(events, start):
    """TODO: the presses from the splash screens to gameplay. Returns the next free tick."""
    t = start
    for _ in range(10):
        tap(events, t, FIRE)
        t += 20
    return t + 20


def scenario(seed, ticks):
    rng = random.Random(seed)
    events = []
    t = boot(events, 150)
    move = [LEFT, RIGHT, RIGHT, UP, DOWN, FIRE, FIRE, NUM[0], NUM[5]]
    if seed % 3 == 0:
        move += [SOFT_L, SOFT_R]   # menus
    mash(events, rng, t, ticks, move)
    return events
