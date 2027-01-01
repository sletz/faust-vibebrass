#!/usr/bin/env python3
"""A whole band: the engine of VibeBrass against the port, from the same MIDI messages.

    compare_band.py ORIGINAL PORT VIBEBRASS

A chorale with crescendos, slurs, mutes, key switches, a unison and human differences. The noises, which are random, are taken out. Without a hall, at
96 kHz, the two sounds are compared sample by sample. In a hall, what is behind the bells goes through a filter that is not the same on both sides (a
FIR filter there, two biquads here): the levels are compared, by octave. VibeBrass computes its hall at the rate of the host, with other echoes at
each rate, and an octave of the small room can differ by 2 dB from one rate to another. The port always computes it at 96 kHz: whatever the rate, it is
compared with VibeBrass at 96 kHz. The lines of the reverberation turn slowly: those of the original have turned as long as those of the port (tests/ready.h).
ORIGINAL and PORT: build/original_play_band and build/port_play_band.
"""
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import numpy as np

NAMES = dict(trumpet="trumpet_bb", tuba="tuba_bb", tenor_trombone="trombone_tenor", bass_trombone="trombone_bass", horn="horn_double")
BANDS = dict(quintet=("trumpet", "trumpet", "horn", "tenor_trombone", "tuba"), trombones=("tenor_trombone", "tenor_trombone", "tenor_trombone", "bass_trombone"),
             octet=("trumpet", "trumpet", "trumpet", "horn", "horn", "tenor_trombone", "bass_trombone", "tuba"))
RANGE = dict(trumpet=65, horn=55, tenor_trombone=50, bass_trombone=43, tuba=36)
EACH, CHAIRS = 10, 8
VOLUME, HUMAN, UNISON, VARIATION, NOISE, HALL, ARRAY = (CHAIRS * EACH + k for k in (0, 2, 3, 4, 6, 9, 11))


def score(players, rate, hall, array):
    lines = [(0, "set", (NOISE, -40)), (0, "set", (HALL, hall)), (0, "set", (ARRAY, array)), (0, "set", (HUMAN, 2)), (0, "set", (VOLUME, -6))]
    beat = 0.32
    steps = [0, 2, 4, 5, 7, 5, 4, 2, 0, -1, 0, 4]
    for k, name in enumerate(players):
        last = None
        for n, step in enumerate(steps):
            note, at = RANGE[name] + step + (3 if k % 2 else 0), 0.05 + n * beat
            lines.append((at, "midi", (0x90 | k, note, 50 + 6 * n)))
            if last is not None:
                lines.append((at + (0.04 if n % 4 else -0.03), "midi", (0x80 | k, last, 0)))
            last = note
        lines.append((0.05 + len(steps) * beat, "midi", (0x80 | k, last, 0)))
        lines += [(1.2, "midi", (0xB0 | k, 1, 60)), (2.2, "midi", (0xB0 | k, 1, 0)), (2.5, "midi", (0xE0 | k, 0, 80)), (2.7, "midi", (0xE0 | k, 0, 64))]
    lines += [(1.9, "set", (3, 1)), (2.9, "set", (3, 0)), (3.0, "set", (UNISON, 1)), (3.5, "set", (UNISON, 0)), (5.0, "end", ())]
    return "".join(f"{round(t * rate)} {w} {' '.join(map(str, x))}\n" for t, w, x in sorted(lines, key=lambda l: l[0]))


def play(program, files, text, rate, block=256):
    with tempfile.TemporaryDirectory() as d:
        Path(d, "m.txt").write_text(text)
        said = subprocess.run([program, f"{d}/m.txt", f"{d}/o.f64", str(rate), str(block), *files], check=True, capture_output=True, text=True).stdout
        return np.fromfile(f"{d}/o.f64").reshape(-1, 2), said.splitlines()[0]


def octaves(x, rate):
    y = np.abs(np.fft.rfft(x, axis=0)) ** 2
    f = np.fft.rfftfreq(len(x), 1 / rate)
    return 10 * np.log10(np.array([y[(f >= c / 2 ** 0.5) & (f < c * 2 ** 0.5)].sum() for c in 62.5 * 2.0 ** np.arange(8)]) / y.sum() + 1e-30), 10 * np.log10(y.sum())


def compare(job):
    original, port, theirs, name, rate, hall, array = job
    players = BANDS[name]
    files = [f"{theirs}/instruments/{NAMES[p]}.vbinst" for p in players]
    a, said = play(original, files, score(players, rate, hall, array), rate)
    b, also = play(port, [f"instruments/{p}.vbinst" for p in players], score(players, rate, hall, array), rate)
    title = f"{name:10} {rate:6} Hz, hall {hall}, array {array}"
    late = [int(s.split()[1]) for s in (said, also)]
    if not hall and rate == 96000:
        a, b = a[: len(a) - 3], b[3:]
        apart = 10 * np.log10(np.sum((a - b) ** 2) / np.sum(a ** 2))
        return apart < -60, f"{title}: difference {apart:.0f} dB; latency {late}"
    if hall and rate != 96000:
        a, _ = play(original, files, score(players, 96000, hall, array), 96000)
        (la, wa), (lb, wb) = octaves(a, 96000), octaves(b, rate)
        wb += 20 * np.log10(96000 / rate)               # as many times fewer samples, and bins
    else:
        (la, wa), (lb, wb) = octaves(a, rate), octaves(b, rate)
    heard = la > -45
    apart = np.abs((lb + wb - la - wa)[heard]).max()
    return apart < 0.7 and abs(wa - wb) < 0.2, f"{title}: level {wb - wa:+.2f} dB, octaves within {apart:.2f} dB; latency {late}"


def main():
    jobs = [(*sys.argv[1:4], name, rate, hall, 2 if name == "quintet" else 5) for name in BANDS for rate, hall in ((96000, 0), (96000, 2), (96000, 3), (48000, 0), (48000, 1), (44100, 4))]
    bad = 0
    with ThreadPoolExecutor(5) as pool:
        for good, line in pool.map(compare, jobs):
            bad += not good
            print(("" if good else "BAD ") + line)
    sys.exit(bool(bad))


if __name__ == "__main__":
    main()
