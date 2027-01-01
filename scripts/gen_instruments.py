#!/usr/bin/env python3
"""Writes dsp/<instrument>.lib, the numbers of an instrument for vibebrass.lib, and instruments/<instrument>.vbinst, those of the hands,
from the .vbinst files of VibeBrass.

    gen_instruments.py VIBEBRASS [name ...]

VIBEBRASS: a checkout of VibeBrass at the commit of reference/UPSTREAM_COMMIT. Needs numpy.

The numbers are those of the original. The responses of the bells are in single precision, as in its C++ engine, each row without the zeros
at its end and with its last coefficient first; the others parse back to the same double. The .vbinst files written here are those of the
original without the responses, which are in the Faust program, and without what only its editor reads.
"""
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
from vbinst import load, save  # noqa: E402

HERE = Path(__file__).resolve().parent.parent
FILES = {"trumpet": "trumpet_bb", "tenor_trombone": "trombone_tenor", "bass_trombone": "trombone_bass", "horn": "horn_double", "tuba": "tuba_bb"}
KINDS = ["valved", "slide", "horn", "tuba"]
MUTES = ["open", "straight", "cup", "harmon", "plunger", "stopped"]
LAYERS = 5
BLOCK = 32                                   # coefficients that vibebrass.lib takes in one turn
SPEED, DENSITY, STEEP, REFERENCE = 347.2, 1.177, 1.2, 233.08      # cpp/engine/Kernel.h, Instrument.cpp
UNUSED = ("air/bells", "air/horn", "notes/centroid", "notes/error_cents", "notes/error_db", "preset")


def number(x):
    x = float(x)
    return str(int(x)) if x.is_integer() and abs(x) < 1e9 else repr(x)


def single(x):
    x = np.float32(x)
    return "0" if x == 0 else np.format_float_scientific(x, unique=True, trim="-", exp_digits=1).replace("e+", "e") if abs(x) < 1e-3 else np.format_float_positional(x, unique=True, trim="-")


def wave(name, values, note, each=number):
    words = [each(v) for v in np.asarray(values).ravel()]
    lines, line = [], ""
    for w in words:
        if len(line) + len(w) > 138:
            lines.append(line)
            line = ""
        line += w + ","
    return f"// {note}\n{name} = waveform{{" + "\n".join(lines + [line[:-1]]) + "};\n"


def rows(table, lengths):
    """The rows one after the other, each cut to its length and turned round; where each starts, and its blocks."""
    starts, out = [], []
    for row, n in zip(table, lengths):
        if n % BLOCK or np.any(row[n:]):
            sys.exit("a response is not cut where the file says")
        starts.append(sum(map(len, out)))
        out.append(row[:n][::-1])
    return np.concatenate(out), starts, [int(n) // BLOCK for n in lengths]


def library(name, x):
    c, reach, states, kind = x["air/constants"], x["air/reach"], x["air/states"], KINDS.index(x["kind"])
    lips = list(x["play/lips"]) + [0.0] * (8 - x["play/lips"].size)
    fs = float(x["fs"])
    bells, bell_start, bell_turns = rows(x["air/bells"], [reach[s, 0] for s in states])
    horns, horn_start, horn_turns = rows(x["air/horn"], reach[:, 1])
    low, high = int(x["lowest"]), int(x["highest"])
    note, mute, opening = x["notes/note"], x["notes/mute"], x["notes/opening"]
    stopped = x.get("notes/stopped", np.zeros(note.size, int))
    zeros = np.zeros(note.size)
    # The usual way to play each note with each mute, and at each place of the plunger: the first row of the file that has it
    variants = [(m, o) for m in range(5) for o in sorted(set(opening[mute == m]))] + ([(5, 0.0)] if stopped.any() else [])
    ways = []
    for m, o in variants:
        for n in range(low, high + 1):
            found = np.flatnonzero((note == n) & (mute == (0 if m == 5 else m)) & (opening == o) & (stopped == (m == 5)))
            r = found[0] if found.size else -1
            speaks = r >= 0 and np.all(x["notes/pressure"][r] > 0)
            ways.append([1, x["notes/fingering"][r, 0], x["notes/fingering"][r, 1], *x["notes/frequency"][r], x["notes/lift"][r], x["notes/rise"][r, 2],
                         x.get("notes/slide", zeros)[r], x.get("notes/beyond", zeros)[r], *np.log(x["notes/pressure"][r]), *x["notes/trim"][r]] if speaks else [0] * 19)
    first = [next((i for i, (m, _) in enumerate(variants) if m == k), -1) for k in range(6)]
    steepening = STEEP * float(x["play/brassiness"]) * float(x["air/length"]) / (DENSITY * SPEED**3) * fs / int(x["segments"])
    title = x["name"]
    text = [f"// {title}: the numbers of VibeBrass for vibebrass.lib.\n// Written by scripts/gen_instruments.py: do not edit. SPDX-License-Identifier: GPL-3.0-only\n\n"]
    one = lambda key, value, note: text.append(f"{key} = {value if isinstance(value, str) else number(value)};  // {note}\n")
    one("rate", fs, "Hz, the sample rate of these numbers")
    one("kind", kind, "0: valves, 1: slide, 2: horn, 3: tuba")
    one("low_key", low, "MIDI key")
    one("high_key", high, "MIDI key")
    one("variants", len(variants), "mutes, each place of the plunger being one")
    one("variant", "(" + ", ".join(map(str, first)) + ")", "the first one of each mute: " + ", ".join(MUTES) + "; -1: there is none")
    one("places", int(np.sum([m == 4 for m, _ in variants])), "of the plunger")
    one("apart", int(c[8]), "tubes from one place of the plunger to the next")
    one("tubes", states.size, "lengths of the tube, for each mute")
    one("reach", 1 << int(np.ceil(np.log2(reach.max()))), "samples of the wave at the bell that are kept")
    one("compliance", c[0], "of the cup, m3/Pa")
    one("inertance", c[1], "of the throat, kg/m4")
    one("impedance", c[2], "of the first cell, kg/(m4 s)")
    one("throat", c[7], "m2")
    one("segments", int(x["segments"]), "of the outward tube")
    one("segment", c[5], "samples")
    one("steepening", steepening, "samples per Pa, of a segment")
    one("lip_width", lips[5], "m")
    one("lip_roundness", REFERENCE * lips[7], "m Hz")
    one("lip_soft", lips[0], "share of the note at which the lips resonate, pp")
    one("lip_loud", lips[1], "the same, ff")
    one("lip_mass", lips[2], "kg/m2, at 233.08 Hz")
    one("lip_slope", lips[6], "of the mass with the pitch")
    one("lip_tension", lips[3], "")
    one("lip_quality", lips[4], "")
    one("breath_noise", x["play/breath_noise"], "")
    one("valve_noise", x["play/valve_noise_db"], "dB at 1 m")
    one("slide_noise", x["play/slide_noise_db"], "dB at 1 m")
    one("slide_length", x["play/slide_length"], "m of tube, from the first position to the last one")
    one("loudest", x["play/loudest_db"], "dB at 1 m, ff")
    one("unaided", x["play/unaided"], "share of the rise of a note that is left once the tongue helps")
    one("radius", "(" + ", ".join(number(v) for v in [*x["play/radius"], x["play/radius"][0]]) + ")", "m, of what the sound comes out of, for each mute")
    one("cells", x["air/scatter"].size, "of the mouthpipe")
    text.append(f"scatter = ({', '.join(number(v) for v in x['air/scatter'])});  // reflection from each cell to the next\n")
    text.append(wave("delays", x["air/delays"], "[tube]: samples of the way back"))
    text.append(wave("pressed", np.resize(x["play/pressed"], states.size), "[tube]: valves that are down, one bit each"))
    text.append(wave("state", states, "[tube]: which bell goes with it"))
    text.append(wave("bell_start", bell_start, "[tube]: first coefficient of what comes back from the bell"))
    text.append(wave("bell_turns", bell_turns, f"[tube]: blocks of {BLOCK} coefficients"))
    text.append(wave("horn_start", np.asarray(horn_start) + bells.size, "[bell]: first coefficient of what is heard"))
    text.append(wave("horn_turns", horn_turns, f"[bell]: blocks of {BLOCK} coefficients"))
    text.append(wave("ways", ways, "[variant, key - low_key, 19]: 1 if it speaks, harmonic, tube, Hz (natural, equal temperament), lift, rise (s), m of slide, m beyond;\n"
                     "// then for each dynamic, pp to ff: log of the pressure in the mouth (Pa), and cents"))
    text.append(wave("responses", np.concatenate([bells, horns]), "for each tube, what comes back from the bell; then for each bell, the pressure at 1 m on the axis. The last coefficient first", single))
    (HERE / "dsp" / f"{name}.lib").write_text("".join(text))
    kept = {k: v for k, v in x.items() if k not in UNUSED}
    kept["id"] = name
    save(HERE / "instruments" / f"{name}.vbinst", kept)
    print(f"{name}: {states.size} tubes, {bells.size + horns.size} coefficients, {len(ways)} ways, {(HERE / 'dsp' / (name + '.lib')).stat().st_size / 1e6:.2f} MB; hands {(HERE / 'instruments' / (name + '.vbinst')).stat().st_size / 1e3:.0f} kB")


if __name__ == "__main__":
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    for name in sys.argv[2:] or FILES:
        library(name, load(Path(sys.argv[1]) / "instruments" / f"{FILES[name]}.vbinst"))
