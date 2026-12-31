#!/usr/bin/env python3
"""Writes dsp/halls.lib: what the room of dsp/vibebrass.lib knows of the four halls of VibeBrass.

    gen_halls.py

A port of what cpp/engine/Room.cpp and RoomTaps.h of VibeBrass prepare from the size and the materials of a hall alone. What depends on the places of
the musicians and of the microphones is computed by the Faust program. Everything is for 96 kHz, the rate of the instruments.
"""
import site
import sys
from pathlib import Path

sys.path.append(site.getusersitepackages())
import numpy as np  # noqa: E402

RATE = 96000.0
BANDS = np.array([125.0, 250.0, 500.0, 1000.0, 2000.0, 4000.0, 8000.0])
# name, width, length and height (m), where the conductor stands (m, from the left wall and from the stage wall), walls, ceiling and floor
HALLS = (("Small room", 5.0, 6.0, 2.6, 2.5, 2.4, "gypsum", "plaster", "furnished"),
         ("Chamber hall", 12.3, 22.9, 10.2, 6.15, 6.87, "gypsum", "plaster", "audience and stage"),
         ("Concert hall", 19.1, 48.9, 17.75, 9.55, 14.67, "hall walls", "plaster", "seated audience"),
         ("Church", 14.0, 35.0, 15.0, 7.0, 10.5, "rough stone", "wood panelling", "pews"))
# Random-incidence absorption at 125 Hz to 4 kHz
ABSORPTION = {"gypsum": (0.29, 0.10, 0.05, 0.04, 0.07, 0.09), "plaster": (0.01, 0.02, 0.02, 0.03, 0.04, 0.05), "furnished": (0.10, 0.45, 0.62, 0.64, 0.64, 0.64),
              "audience and stage": (0.35, 0.50, 0.70, 0.81, 0.79, 0.75), "hall walls": (0.25, 0.19, 0.13, 0.09, 0.10, 0.11),
              "seated audience": (0.39, 0.57, 0.80, 0.94, 0.92, 0.87), "rough stone": (0.02, 0.02, 0.03, 0.04, 0.05, 0.05),
              "wood panelling": (0.28, 0.22, 0.17, 0.09, 0.10, 0.11), "pews": (0.24, 0.30, 0.33, 0.41, 0.43, 0.43)}
HITS = ((1, 0, 0), (0, 1, 0), (0, 0, 1), (2, 0, 0), (1, 1, 0), (1, 0, 1), (0, 1, 1))      # on the walls, the ceiling and the floor, by class
SCATTERING, TEMPERATURE, HUMIDITY = 0.2, 20.0, 50.0
SPEED = 331.3 * np.sqrt(1 + TEMPERATURE / 273.15)
DECAY = np.log(1e6)
IN_MS, OUT_MS, IN_GAIN, OUT_GAIN = ((3.1, 4.7, 7.3, 11.3), (3.7, 5.3, 8.1, 12.1)), ((1.7, 4.3), (2.3, 5.1)), 0.45, 0.5
LINES = 16
AGES = 9                                       # colours of a field that are written, from its start to the latest that is needed
LATEST = 0.4                                   # s: no tap of the early field is heard after it in these halls (tests/compare_room.cpp)


def air_loss(f):
    """Energy attenuation of the air, 1/m: ISO 9613-1 at 101.325 kPa."""
    t = TEMPERATURE + 273.15
    ratio, f2 = t / 293.15, f * f
    h = HUMIDITY * 10 ** (-6.8346 * (273.16 / t) ** 1.261 + 4.6151)
    oxygen = 24 + 4.04e4 * h * (0.02 + h) / (0.391 + h)
    nitrogen = ratio ** -0.5 * (9 + 280 * h * np.exp(-4.170 * (ratio ** (-1 / 3) - 1)))
    relaxation = 0.01275 * np.exp(-2239.1 / t) / (oxygen + f2 / oxygen) + 0.1068 * np.exp(-3352.0 / t) / (nitrogen + f2 / nitrogen)
    return 2 * f2 * (1.84e-11 * np.sqrt(ratio) + ratio ** -2.5 * relaxation)


def section(k, decibels):
    """Band k of the cascade: b0, b1, b2, a1, a2 of a low shelf, a peak or a high shelf."""
    a = 10 ** (decibels / 40)
    if 0 < k < 6:
        w = 2 * np.pi * BANDS[k] / RATE
        alpha = np.sin(w) * np.sinh(np.log(2) / 2)
        b, d = (1 + alpha * a, -2 * np.cos(w), 1 - alpha * a), (1 + alpha / a, -2 * np.cos(w), 1 - alpha / a)
    else:
        low, sign = (0, 1.0) if k == 0 else (5, -1.0)
        w = 2 * np.pi * np.sqrt(BANDS[low] * BANDS[low + 1]) / RATE
        c, s = sign * np.cos(w), np.sqrt(2 * a) * np.sin(w)
        b = (a * (a + 1 - (a - 1) * c + s), sign * 2 * a * (a - 1 - (a + 1) * c), a * (a + 1 - (a - 1) * c - s))
        d = (a + 1 + (a - 1) * c + s, sign * -2 * (a - 1 + (a + 1) * c), a + 1 + (a - 1) * c - s)
    return np.array([b[0], b[1], b[2], d[1], d[2]]) / d[0]


def response(c, f):
    z = np.exp(-2j * np.pi * np.asarray(f) / RATE)
    return 20 * np.log10(np.abs((c[0] + z * (c[1] + z * c[2])) / (1 + z * (c[3] + z * c[4]))))


def fit(wanted, inside_loop=False):
    """Gains in dB of the seven bands, and of the whole, for the response to go through `wanted`."""
    f = np.concatenate([BANDS, np.sqrt(BANDS[1:] * BANDS[:-1]), [BANDS[0] / 1.6, BANDS[0] / 3, BANDS[-1] * 1.4, BANDS[-1] * 2]])
    weight = np.concatenate([np.full(7, 3.0), np.full(6, 1.0), np.full(4, 0.5)])
    target = np.interp(np.log(f), np.log(BANDS), wanted)
    gains, offset = np.full(7, -1.0), 0.0
    for _ in range(4):
        probe = np.where(np.abs(gains) < 0.05, -0.05, gains)
        a = np.stack([response(section(k, g), f) / g for k, g in enumerate(probe)] + [np.ones(len(f))], axis=1)
        x = np.linalg.lstsq(a * weight[:, None], target * weight, rcond=None)[0]
        gains, offset = x[:7], x[7]
    if inside_loop:                             # below 0 dB at every frequency
        at = np.concatenate([[0.0], 10 * (RATE / 20) ** (np.arange(400) / 399)])
        offset = min(offset, -0.02 - sum(response(section(k, g), at) for k, g in enumerate(gains)).max())
    return np.append(gains, offset)


def filter_of(x):
    out = np.array([section(k, g) for k, g in enumerate(x[:7])])
    out[0, :3] *= 10 ** (x[7] / 20)
    return out


def prime(n):
    return n > 1 and all(n % d for d in range(2, int(n ** 0.5) + 1))


def spread(gain, ms, rate):
    """Energy gain of all-pass filters in series on a field that decays at `rate` nepers a second."""
    g2, x = gain * gain, np.exp(rate * np.array(ms) * 1e-3)
    return np.prod(g2 + (1 - g2) ** 2 * x / np.maximum(1 - g2 * x, 0.1))


def field_taps():
    """time (s), sign and group of the echoes of the early diffuse field: the draw of VibeBrass."""
    rng = np.random.default_rng(1)
    times, t = [], rng.random() * 0.4e-3
    while t < 1.6:
        times.append(t)
        t += (0.4e-3 + 0.006 * t) * (0.5 + rng.random())
    sign = rng.choice([-1.0, 1.0], len(times))
    group = (np.arange(len(times)) + np.repeat(rng.integers(0, 2, len(times)), 2)[:len(times)]) % 2
    return np.array(times), sign, group


def main():
    tables = {k: [] for k in ("sizes", "reflections", "network", "lengths", "colours", "field")}
    times, sign, group = field_taps()
    kept = times < LATEST
    times, sign, group = times[kept], sign[kept], group[kept]
    order = np.argsort(group, kind="stable")
    each = int(np.ceil(max((group == g).sum() for g in (0, 1)) / 8) * 8)      # the two groups one after the other, filled up to a multiple of 8
    delays, taps = np.zeros((2, each), int), np.zeros((2, each))
    for g in (0, 1):
        delays[g, :(group == g).sum()] = np.rint(times[group == g] * RATE)
        taps[g, :(group == g).sum()] = times[group == g]
        delays[g, (group == g).sum():], taps[g, (group == g).sum():] = np.rint(LATEST * RATE), LATEST
    longest = []
    for name, w, l, h, cx, cy, walls, ceiling, floor in HALLS:
        volume, ground, sides = w * l * h, w * l, 2 * (w + l) * h
        area = sides + 2 * ground
        path = 4 * volume / area
        a = np.array([[ABSORPTION[m][min(b, 5)] for b in range(7)] for m in (walls, ceiling, floor)])
        mean = (sides * a[0] + ground * (a[1] + a[2])) / area
        decay = np.clip(0.161 * volume / (-area * np.log(1 - mean) + 4 * air_loss(BANDS) * volume), 0.1, 30)
        middle, energy = np.exp(np.log(decay[2:5]).mean()), 4 * np.pi * SPEED / (volume * RATE)
        longest.append(decay.max())
        # the lines of the network: primes, spread evenly on a scale of ratios
        base = 11.0 * (41.0 / 11.0) ** (np.arange(LINES) / (LINES - 1))
        scale, last, lengths = np.clip(path / SPEED / (base.mean() * 1e-3), 0.25, 6), 1, np.zeros(LINES, int)
        for j in range(LINES):
            last = max(int(base[j] * 1e-3 * scale * RATE), last + 1)
            while not prime(last):
                last += 1
            lengths[(j % 4) * 4 + j // 4] = last
        assert lengths.max() < 8192
        rate = DECAY / middle
        step = (2.2 * l / SPEED + 0.04) / (AGES - 1)      # s, between two colours
        smear = np.mean([spread(IN_GAIN, ms, rate) for ms in IN_MS]) * np.mean([spread(OUT_GAIN, ms, rate) for ms in OUT_MS])
        tables["sizes"] += [w, l, h, cx, cy, middle, energy, *(1 - a[:, 2]), lengths.min(), lengths.max(), lengths.sum(), np.log(smear) / rate, step]
        tables["lengths"] += list(lengths)
        for hits in HITS:
            tables["reflections"] += list(filter_of(fit(10 * np.dot(hits, np.log10(1 - a)))).ravel())
        for n in lengths:
            tables["network"] += list(filter_of(fit(-60 * n / (RATE * decay), True)).ravel())
        colour = lambda s: fit(-60 * s * (1 / decay - 1 / middle))
        ages = [colour(s) for s in step * np.arange(AGES)]
        tables["colours"] += list(np.ravel(ages))
        for s in step * np.linspace(0.05, AGES - 1.05, 30):   # between two of them, straight lines do
            k = int(s / step)
            x = ages[k] + (s / step - k) * (ages[k + 1] - ages[k])
            f = np.geomspace(40, 20000, 100)
            total = lambda y: sum(response(c, f) for c in filter_of(y))
            assert np.abs(total(x) - total(colour(s))).max() < 0.02, (name, s)
        # energy of each echo: what the images leave out, times the time until the next one
        n, q = taps * SPEED / path, 1 - SCATTERING
        specular, rendered = np.exp(-n * SCATTERING), np.exp(-n) * (1 + n * q + 0.5 * (n * q) ** 2)
        share = 1 - specular + np.maximum(0, specular - rendered)
        tables["field"] += list((energy * np.exp(-DECAY * taps / middle) * share * (0.4e-3 + 0.006 * taps) * RATE).ravel())
    signs = np.ones((2, each))
    for g in (0, 1):
        signs[g, :(group == g).sum()] = sign[group == g]
    tables["echo_delay"], tables["echo_time"], tables["echo_sign"] = delays.ravel(), taps.ravel(), signs.ravel().astype(int)

    def rows(x):
        words = [str(int(v)) if float(v).is_integer() else repr(float(v)) for v in x]
        lines, line = [], ""
        for v in words:
            if len(line) + len(v) > 146:
                lines.append(line.rstrip())
                line = ""
            line += v + ", "
        return "\n    ".join(lines + [line.rstrip(", ")])

    said = {"sizes": "width, length, height (m); the conductor from the left wall and from the stage wall (m); decay by 60 dB from 500 Hz to 2 kHz (s); energy that a sound\n"
                     "// of 1 Pa at 1 m leaves in the diffuse field, for each sample; share of the energy that the walls, the ceiling and the floor send back at 500 Hz; shortest and\n"
                     "// longest line of the network, their sum (samples); how much later the all-pass filters make the late field seem to start (s); time between two ages of `colours` (s)",
            "reflections": "[hall][class][band][b0, b1, b2, a1, a2]: what a reflection loses, by the surfaces it meets",
            "network": "[hall][line][band][b0, b1, b2, a1, a2]: the decay in the lines of the network", "lengths": "[hall][line]: samples",
            "colours": f"[hall][{AGES} ages][band, then the whole]: dB, of a field that decayed for some time",
            "echo_delay": f"[group][echo]: samples; {each} in each group", "echo_time": "s", "echo_sign": "1 or -1",
            "field": "[hall][group][echo]: energy of the echoes of the early diffuse field"}
    text = ['declare name "Halls";\ndeclare author "Grame, after VibeBrass by Pemace Electro";\ndeclare copyright "Copyright (C) 2026 Pemace Electro (VibeBrass), Grame (Faust port)";\n'
            'declare license "GPL-3.0-only";\n\n'
            "// Written by scripts/gen_halls.py: do not edit.\n// The four halls of VibeBrass, for `room` of vibebrass.lib, at 96 kHz: " + ", ".join(f"{k} {x[0].lower()}" for k, x in enumerate(HALLS)) + ".\n\n"
            f"rate = {RATE:.0f};\nspeed = {SPEED:.17g};                                 // m/s, of sound\nscattering = {SCATTERING};                                        // share of the energy at each reflection\n"
            f"echoes = {each};                                              // in each of the two groups\n"
            f"longest_decay = {', '.join(f'{x:.4g}' for x in longest)};                      // s, by 60 dB, at the frequency where it is the longest\n\n"]
    text += [f"// {said[k]}\n{k} = waveform{{\n    {rows(tables[k])}}};\n\n" for k in said]
    (Path(__file__).resolve().parent.parent / "dsp/halls.lib").write_text("".join(text).rstrip() + "\n")


if __name__ == "__main__":
    main()
