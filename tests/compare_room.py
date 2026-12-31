#!/usr/bin/env python3
"""The halls, impulse by impulse: the Room of VibeBrass against the Faust programs.

    compare_room.py ORIGINAL PORT SOLOIST [SCENES]

Every hall with every array of microphones, then SCENES (40) drawn at random: the places of the microphones, the layout, how far the musicians are from
each other, who plays, and whether the sound goes ahead of the bell or behind it. The network of the reverberation is the same, line by line, so the whole
answer is compared sample by sample. ORIGINAL and PORT: build/original_room and build/port_room (tests/room.cpp). SOLOIST: build/soloist, where
everything is computed in Faust, for one musician.
"""
import random
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

import numpy as np

HALLS = ["none", "small room", "chamber hall", "concert hall", "church"]
ARRAYS = ["A/B", "X/Y", "ORTF", "NOS", "Blumlein", "Decca tree", "mid-side"]


def answer(program, scene, seconds):
    with tempfile.NamedTemporaryFile(suffix=".f64") as f:
        subprocess.run([program, f.name, str(seconds), *map(str, scene)], check=True, stdout=subprocess.DEVNULL)
        return np.fromfile(f.name).reshape(-1, 2)


def compare(job):
    original, port, scene = job
    a = answer(original, scene, 1.0)
    b = answer(port, (*scene[:4], scene[8]) if len(scene) == 9 and "soloist" in port else scene, 1.0)[: len(a)]
    early, late = slice(0, 4800), slice(4800, None)
    apart = [10 * np.log10(np.sum((a[s] - b[s]) ** 2) / max(np.sum(a[s] ** 2), 1e-30) + 1e-30) for s in (early, late)]
    return scene, apart, 10 * np.log10(np.sum(b ** 2) / np.sum(a ** 2))


def main():
    rng = random.Random(1)
    scenes = [(h, a, 2.8, 1.8, 2, 1.3, 0, 2, 0, 0, 1, 2, 4) for h in range(5) for a in range(7 if h else 1)]
    for _ in range(int(sys.argv[4]) if len(sys.argv) > 4 else 40):
        kinds = [rng.randrange(5) for _ in range(rng.randint(1, 8))]
        scenes.append((rng.randint(1, 4), rng.randrange(7), round(rng.uniform(-2, 12), 2), round(rng.uniform(0.5, 8), 2), rng.randrange(4), round(rng.uniform(0.6, 3), 2),
                       rng.randrange(-1, len(kinds)), rng.randrange(3), *kinds))
    jobs = [(sys.argv[1], sys.argv[2], s) for s in scenes]
    # a soloist in the usual place; both sides of the bell at once
    jobs += [(sys.argv[1], sys.argv[3], (h, a, round(rng.uniform(-1, 10), 2), round(rng.uniform(0.5, 6), 2), 2, 1.3, 0, 2, rng.randrange(4))) for h in range(1, 5) for a in range(7)]
    bad, worst = 0, [-300.0, -300.0]
    with ThreadPoolExecutor(6) as pool:
        for scene, apart, level in pool.map(compare, jobs):
            # an echo of the diffuse field that would come less than 3 samples after the first sound comes after 3: the echoes are computed four samples at once
            wrong = not (apart[0] < -50 and apart[1] < -50 and abs(level) < 0.02)
            bad += wrong
            worst = [max(w, x) for w, x in zip(worst, apart)]
            print(f"{'BAD ' if wrong else ''}{HALLS[scene[0]]:13} {ARRAYS[scene[1]]:10} {scene[8:]!s:32} first 50 ms {apart[0]:5.0f} dB, after {apart[1]:5.0f} dB, level {level:+.4f} dB")
    print(f"{len(jobs)} scenes, {bad} bad; the greatest differences: {worst[0]:.0f} dB in the first 50 ms, {worst[1]:.0f} dB after")
    sys.exit(bool(bad))


if __name__ == "__main__":
    main()
