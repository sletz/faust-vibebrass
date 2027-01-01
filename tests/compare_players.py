#!/usr/bin/env python3
"""`player` of vibebrass.lib, whose hands are in Faust, against the performer of VibeBrass, note by note.

    compare_players.py ORIGINAL PORTS VIBEBRASS [INSTRUMENT ...]

ORIGINAL: build/original_play_performer; PORTS: the start of the names of the programs, build/port_player_. The player has the same hands for one key at a
time: the attacks, over the range and from pp to ff, the slurs, the mutes, the plunger, the pitch wheel. Nothing is random in either. The largest difference over each phrase is compared.

The first note starts at once: the performer computes nothing before it, while the lips of the player are already at rest.
"""
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import numpy as np

from compare_performer import ENDS, MIDDLE, THEIRS, play

LATE = 3                                       # samples: the filters of the bell compute four samples at once
STYLES = ["normal", "tenuto", "accent", "staccato", "staccatissimo", "flutter"]
MUTES = ["open", "straight", "cup", "harmon", "plunger", "stopped"]


def phrases(name):
    """name, style, mute, then the keys: hop, key (0: let go), velocity; or hop, "bend", semitones; or hop, "breath", 0 to 1."""
    m, (low, high) = MIDDLE[name], ENDS[name]
    for k, style in enumerate(STYLES):
        yield style, k, 0, [(0, m, 90), (3000, 0, 0), (3600, m + 7, 110), (6000, 0, 0), (9000, m - 5, 60), (12000, 0, 0)]
    # how much of the breath is missing at the start goes with the note and with the velocity. The breath moves while nothing sounds: it takes 12 ms there
    yield "attacks", 0, 0, [(0, low, 1), (3000, 0, 0), (3600, "breath", 0.3), (4800, high, 127), (6600, 0, 0), (7200, "breath", 0.95), (8400, m, 40), (10200, 0, 0)]
    for k in range(1, 6):
        yield MUTES[k], 0, k, [(0, m, 90), (2400, m + 2, 90), (4800, m + 7, 80), (7200, 0, 0)]
    yield "near slurs", 0, 0, [(1800 * k, m + x, 70 + 4 * k) for k, x in enumerate((0, 2, 4, 5, 7, 5, 4, 2, 0, -1, 0))] + [(21000, 0, 0)]
    yield "far slurs", 1, 0, [(1800 * k, m + x, 80) for k, x in enumerate((0, 7, 0, 12, 0, 4, -5, 7, -3))] + [(18000, 0, 0)]
    yield "slur of a third", 0, 0, [(0, m + 4, 100), (4500, m + 7, 100), (9000, 0, 0)]      # tests/pitch-baseline.json
    yield "second thoughts", 0, 0, [(0, m, 90), (3000, m + 2, 90), (3060, m + 5, 90), (6000, m + 7, 90), (6050, m + 5, 90), (9000, 0, 0)]
    yield "wheel", 0, 0, [(0, m, 90), (1500, "bend", 2), (4500, "bend", -2), (7500, m + 4, 90), (9000, "bend", 0.5), (10500, 0, 0)]
    # let go while the buzz still opens and closes the lips, which then stay as they are: one gesture more or less is heard
    yield "short notes", 0, 0, [(t + j, (m + x) * (1 - j // 500), 80) for t, x in ((0, 0), (1500, 7), (3000, 2), (4500, -5), (6000, 12)) for j in (0, 500)]
    yield "same key again", 0, 0, [(0, m, 90), (1500, 0, 0), (1520, m, 90), (3000, 0, 0), (3100, m, 90), (5000, 0, 0)]


def compare(job):
    original, ports, theirs, name, (title, style, mute, keys) = job
    end = keys[-1][0] + 1500
    left, right, held = [(0, f"articulation {STYLES[style]}"), (0, f"mute {MUTES[mute]}")], [(0, "articulation", style), (0, "mute", mute)], None
    for t, key, velocity in keys:
        if key == "bend":
            left.append((t, f"bend {velocity}"))
            right.append((16 * t, "bend", velocity))
            continue
        if key == "breath":
            left.append((t, f"control breath {velocity}"))
            right.append((16 * t, "breath", velocity))
            continue
        if key:
            left.append((t, f"on {key} {velocity}"))
            right += [(16 * t, "key", key), (16 * t, "velocity", velocity), (16 * t, "gate", 1)]
        if held:
            left.append((t, f"off {held}"))
        if not key:
            right.append((16 * t, "gate", 0))
        held = key
    a = play(original, f"{theirs}/instruments/{THEIRS[name]}.vbinst", left + [(end, "end")], chunk=1)          # the wheel moves hop by hop
    with tempfile.TemporaryDirectory() as d:
        Path(d, "m.txt").write_text("".join(f"{t} {n} {x}\n" for t, n, x in right))
        subprocess.run([ports + name, f"{d}/m.txt", f"{d}/o.f64", str(end / 6000)], check=True)
        b = np.fromfile(f"{d}/o.f64")
    a, b = a[:-LATE], b[LATE:]
    top = max(np.abs(a).max(), np.abs(b).max())
    return name, title, np.abs(a - b).max() / max(top, 1e-30), top, next((k for k in range(len(a)) if abs(a[k] - b[k]) > 0.01 * top), None) if top else None


def main():
    names = sys.argv[4:] or list(THEIRS)
    bad = 0
    with ThreadPoolExecutor(6) as pool:
        for name, title, apart, top, first in pool.map(compare, [(*sys.argv[1:4], n, p) for n in names for p in phrases(n)]):
            if top < 1e-6:                     # the instrument does not have this mute
                continue
            wrong = not apart < 0.01
            bad += wrong
            print(f"{'BAD ' if wrong else ''}{name:15} {title:15} largest difference {apart:.1e} of the peak ({top:.3g} Pa)" + (f", from {first / 96000:.4f} s" if wrong and first else ""))
    sys.exit(bool(bad))


if __name__ == "__main__":
    main()
