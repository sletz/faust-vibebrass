#!/usr/bin/env python3
"""A musician alone, message by message: the performer of VibeBrass on its own kernel, and on the Faust programs.

    compare_performer.py ORIGINAL PORT VIBEBRASS [INSTRUMENT ...]

Every articulation, every mute, slurs, falls, bends, vibrato, the hand of a plunger, the brightness and the noises of the valves, without the noise of the
breath, which is random. Then this noise, whose level is compared. ORIGINAL and PORT: build/original_play_performer and build/port_play_performer.
"""
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import numpy as np

THEIRS = dict(trumpet="trumpet_bb", tuba="tuba_bb", tenor_trombone="trombone_tenor", bass_trombone="trombone_bass", horn="horn_double")
MIDDLE = dict(trumpet=65, tuba=41, tenor_trombone=53, bass_trombone=45, horn=57)
HOPS = 6000                                    # in a second
LATE = 3                                       # samples: the filters of the bell compute four samples at once


def scores(name):
    """name of the case, then its messages: hop, words."""
    m = MIDDLE[name]
    for way in ("normal", "tenuto", "accent", "staccato", "staccatissimo", "flutter", "scoop", "rip", "fall", "doit"):
        yield way, [(0, f"articulation {way}"), (10, f"on {m} 90"), (3000, f"off {m}"), (4200, f"on {m + 7} 110"), (6500, f"off {m + 7}"), (9000, "end")]
    for mute in ("straight", "cup", "harmon", "stopped"):
        yield mute, [(0, f"mute {mute}"), (10, f"on {m} 90"), (3000, f"on {m + 2} 90"), (3100, f"off {m}"), (6000, f"off {m + 2}"), (7500, "end")]
    yield "plunger", [(0, "mute plunger"), (10, f"on {m} 90"), (1500, "control hand 1"), (3000, "control hand 0.3"), (4500, f"on {m + 2} 90"), (6000, f"off {m + 2}"), (6100, f"off {m}"), (8000, "end")]
    tune = [0, 2, 4, 5, 7, 12, 7, 4, 0, -5]
    slurs = [(10 + 1500 * k, f"on {m + x} {70 + 5 * k}") for k, x in enumerate(tune)] + [(1510 + 1500 * k + 60, f"off {m + x}") for k, x in enumerate(tune)]
    yield "slurs", sorted(slurs) + [(17500, "end")]
    yield "expression", [(0, "control breath 0.2"), (10, f"on {m} 80"), (600, "control breath 0.95"), (2500, "control vibrato 0.8"), (4000, "control brightness 1"), (5500, "control brightness 0"),
                         (6500, "bend 1.5"), (7500, "bend 0"), (8500, "control rate 0.9"), (10000, f"off {m}"), (12000, "end")]
    yield "panic", [(10, f"on {m} 80"), (2000, "panic"), (12500, f"on {m + 1} 80"), (14500, f"off {m + 1}"), (15500, "end")]


def play(program, instrument, score, breath=0, moves=0):
    with tempfile.TemporaryDirectory() as d:
        Path(d, "m.txt").write_text("".join(f"{t} {w}\n" for t, w in score))
        subprocess.run([program, instrument, f"{d}/m.txt", f"{d}/o.f64", "0.5", "32", str(breath), str(moves)], check=True, stdout=subprocess.DEVNULL)
        return np.fromfile(f"{d}/o.f64")


def compare(job):
    original, port, theirs, name, case, score, moves = job
    a = play(original, f"{theirs}/instruments/{THEIRS[name]}.vbinst", score, 0, moves)
    b = play(port, f"instruments/{name}.vbinst", score, 0, moves)
    a, b = a[:-LATE], b[LATE:]
    top = max(np.abs(a).max(), np.abs(b).max())
    return name, case, np.abs(a - b).max() / max(top, 1e-30), 10 * np.log10(np.sum((a - b) ** 2) / max(np.sum(a ** 2), 1e-30) + 1e-30), top


def main():
    original, port, theirs, names = sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4:] or list(THEIRS)
    jobs = [(original, port, theirs, n, case, score, moves) for n in names for moves in ((0, 1) if n not in ("tenor_trombone", "bass_trombone") else (0,)) for case, score in scores(n)
            if moves == 0 or case == "slurs"]                          # the slide has a random noise too
    bad = 0
    with ThreadPoolExecutor(6) as pool:
        for name, case, apart, energy, top in pool.map(compare, jobs):
            if top == 0:                       # the instrument does not have this mute
                continue
            wrong = not apart < 0.01
            bad += wrong
            print(f"{'BAD ' if wrong else ''}{name:15} {case:14} largest difference {apart:.1e} of the peak ({top:.3g} Pa), {energy:.0f} dB")
    for name in names:                         # the noise of the breath: what is between the harmonics of a long note
        score = [(10, f"on {MIDDLE[name]} 80"), (30000, "end")]
        def noise(program, file, breath):
            x = play(program, file, score, breath)[-4 * 96000:]
            y = np.abs(np.fft.rfft(x * np.blackman(len(x)))) ** 2
            f = np.fft.rfftfreq(len(x), 1 / 96000)
            low = (f > 30) & (f < 1.3 * 440 * 2 ** ((MIDDLE[name] - 69) / 12))
            f0 = f[low][np.argmax(y[low])]
            away = np.abs(f / f0 - np.rint(f / f0)) * f0
            between = (away > 0.25 * f0) & (f > 200) & (f < 10000)
            return 10 * np.log10(y[between].sum() / y.sum())
        a, b = (noise(p, f, 1) for p, f in ((original, f"{theirs}/instruments/{THEIRS[name]}.vbinst"), (port, f"instruments/{name}.vbinst")))
        still = noise(port, f"instruments/{name}.vbinst", 0)
        wrong = abs(a - b) > 1
        bad += wrong
        print(f"{'BAD ' if wrong else ''}{name:15} noise of the breath between the harmonics: {b:.1f} dB, original {a:.1f}, without it {still:.0f}")
    sys.exit(bool(bad))


if __name__ == "__main__":
    main()
