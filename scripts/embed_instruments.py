#!/usr/bin/env python3
"""Writes the C++ that gives the engine its instruments.

    embed_instruments.py OUT NAME [NAME ...]

The numbers of the hands (instruments/NAME.vbinst) as bytes, in the order of the arguments, and the function that makes the Faust program of each
instrument. Then the piece that shows each ensemble (music/pieces.txt).
"""
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent.parent


# In the order of the enumerations of Instrument.h
ARTICULATIONS = ["normal", "tenuto", "accent", "staccato", "staccatissimo", "flutter", "scoop", "rip", "fall", "doit"]
MUTES = ["open", "straight", "cup", "harmon", "plunger", "stopped"]
RELEASE, ARTICULATION, MUTE, STRIKE = range(4)         # those of Piece::Event, in the order to follow at the same instant


def pieces():
    """title, chairs and events (time in seconds, chair, what, value, velocity) of each piece, in the order of the time."""
    out = []
    for line in (HERE / "music/pieces.txt").read_text().splitlines():
        if not line.strip() or line.startswith("#"):
            continue
        if line.startswith("piece"):
            _, title, tempo, up = (x.strip() for x in line.split("|"))
            beat, up = 60 / float(tempo), int(up)
            out.append([title, 0, []])
            continue
        at, velocity, held, events = 0.0, 90, 0.95, []
        for word in line.split():
            if word[0] == "!":
                velocity = int(word[1:])
            elif word[0] == "~":
                held = float(word[1:])
            elif word[0] in "@^":
                what, names = (ARTICULATION, ARTICULATIONS) if word[0] == "@" else (MUTE, MUTES)
                events.append((max(0.0, at * beat - 0.02), what, names.index(word[1:]), 0))      # before the note, for it is read at the start of a block
            else:
                key, beats = word.split(":")
                if key != "-":
                    letter, sharp, octave = re.fullmatch(r"([A-G])([#b]?)(\d)", key).groups()
                    number = 12 * (int(octave) + 1) + dict(C=0, D=2, E=4, F=5, G=7, A=9, B=11)[letter] + {"": 0, "#": 1, "b": -1}[sharp] + up
                    events += [(at * beat, STRIKE, number, velocity), ((at + held * float(beats)) * beat, RELEASE, number, 0)]
                at += float(beats)
        out[-1][2] += [(when, out[-1][1], *what) for when, *what in events]
        out[-1][1] += 1
    return [(title, chairs, sorted(events, key=lambda e: (round(e[0], 6), e[2]))) for title, chairs, events in out]


def main():
    out, names = Path(sys.argv[1]), sys.argv[2:]
    text = ['// Written by scripts/embed_instruments.py: do not edit.\n#include "FaustBrass.h"\n#include "Instruments.h"\n#include "base.h"\n\n']
    text += [f"namespace faustvibebrass {{ std::unique_ptr<::dsp> new_{n}(); }}\n" for n in names]
    text += ["\nnamespace vibebrass {\n\nstd::unique_ptr<::dsp> makeBrass(const std::string& instrument) {\n"]
    text += [f'  if (instrument == "{n}") return faustvibebrass::new_{n}();\n' for n in names]
    text += ["  return nullptr;\n}\n\n"]
    for n in names:
        data = (HERE / "instruments" / f"{n}.vbinst").read_bytes()
        words = [f"0x{int.from_bytes(data[i:i + 8], 'little'):x}u" for i in range(0, len(data), 8)]
        rows = [",".join(words[i:i + 10]) + ",\n" for i in range(0, len(words), 10)]
        text += [f"static const unsigned long long k_{n}[] = {{\n", *rows, "};\n"]
    text += ["\nconst std::vector<Embedded>& embedded() {\n  static const std::vector<Embedded> all = {\n"]
    text += [f'    {{"{n}", k_{n}, {(HERE / "instruments" / f"{n}.vbinst").stat().st_size}}},\n' for n in names]
    text += ["  };\n  return all;\n}\n\n"]
    music = pieces()
    for k, (_, _, events) in enumerate(music):
        text.append(f"static const Piece::Event e_{k}[] = {{" + ", ".join(f"{{{a:.4f}, {c}, {w}, {v}, {s}}}" for a, c, w, v, s in events) + "};\n")
    text += ["\nconst std::vector<Piece>& pieces() {\n  static const std::vector<Piece> all = {\n"]
    text += [f'    {{"{title}", {chairs}, e_{k}, {len(events)}}},\n' for k, (title, chairs, events) in enumerate(music)]
    text += ["  };\n  return all;\n}\n\n}  // namespace vibebrass\n"]
    out.write_text("".join(text))


if __name__ == "__main__":
    main()
