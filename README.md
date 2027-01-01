# Faust VibeBrass

Five physically modelled brass instruments, and bands of up to eight musicians in a hall, as a Faust library, a plugin and a
web page. No sample is played: the lips, the air of the tube, the bell with its mutes and the reflections of the hall are
computed, sample by sample.

This is the Faust port of [VibeBrass](https://github.com/pemaceelectro-cmd/vibebrass) by Pemace Electro (C++ and Python,
GPL-3.0), version 0.1.4 and the slurs that followed it, at the commit of [`reference/UPSTREAM_COMMIT`](reference/UPSTREAM_COMMIT). The instruments, their
noises and the halls are Faust; in the plugin and on the page, the hands that slur, tongue and choose the valves are those of
the original, in C++.

**[Play it in the browser](https://sletz.github.io/faust-vibebrass/)** ·
**[Download the plugin](https://github.com/sletz/faust-vibebrass/releases/latest)** ·
**[Documentation of the library, with its diagrams](docs/vibebrass.md)** ·
**[How the port was made and what differs](docs/port.md)**

![The plugin: eight brass players in two rows, in the concert hall](docs/images/plugin.jpg)

*The plugin (iPlug2), with its octet in the concert hall.*

![The web page: the octet plays its demo, a note lit on the keyboard](docs/images/web.jpg)

*The web page: the same programs compiled to WebAssembly, playing the Ode to joy.*

## What is in it

| | |
| --- | --- |
| [`dsp/vibebrass.lib`](dsp/vibebrass.lib) | the library, prefix `vb`: lips, tube, bells, a player, halls |
| `dsp/trumpet.dsp` … `dsp/tuba.dsp`, [`dsp/stage.dsp`](dsp/stage.dsp) | the five instruments to play in any Faust host, and one of them in a hall |
| `dsp/trumpet.lib` … `dsp/tuba.lib` | their numbers, written by [`scripts/gen_instruments.py`](scripts/gen_instruments.py) from the files of VibeBrass |
| `dsp/halls.lib` | those of the four halls, written by [`scripts/gen_halls.py`](scripts/gen_halls.py) |
| `dsp/*_host.dsp`, `dsp/seat.dsp`, `dsp/hall.dsp`, `dsp/host.lib` | the programs that the plugin and the page host |
| [`instruments/`](instruments) | what the hands need to know of the five instruments, from the files of VibeBrass |
| [`plugin/`](plugin) | the host and the iPlug2 plugin: standalone, VST3, CLAP, Audio Unit |
| [`web/`](web) | the page and its AudioWorklet |

| Instrument | Keys | Tube | Mutes |
| --- | --- | --- | --- |
| Trumpet in B flat | E3 to C6 | three valves | straight, cup, harmon, plunger |
| Double horn | B1 to F5 | valves of a double horn | straight, and stopped by the hand |
| Tenor trombone | C2 to D5 | slide, and one valve | straight, cup, harmon, plunger |
| Bass trombone | B♭1 to B♭4 | slide, and two valves | straight, cup, harmon, plunger |
| Tuba in B flat | D1 to C4 | valves | straight |

A player blows between two lips, which open and close as many times a second as the note. The wave they make goes through
the mouthpipe and the tube, where the crests of a loud note catch up with its troughs: that is what makes it brassy. The bell sends a
part of the wave back, on which the lips lock, and lets the rest out. A valve goes from one tube to another, a slide makes the
same one longer. Under a slur, the breath gives way while the lips bend the end of a note towards the next one, and a valve or a light tongue lets less sound
through for a moment. After the tongue, a note starts soon but takes some 50 ms to get all its breath.

## The library

```faust
import("stdfaust.lib");
vb = library("vibebrass.lib");

// a trumpet: key, velocity, gate, breath, vibrato, mute
process = vb.brass_ui(library("trumpet.lib"));
```

The bells and the halls need [faust-rs](https://github.com/grame-cncm/faust-rs): they run in `ondemand`. The other parts (lips,
mouthpipe, steepening, noises, filters) also compile with the C++ `faust`. The programs run at the rate of their numbers, 96 kHz.
Every function is documented in [docs/vibebrass.md](docs/vibebrass.md); `make check-lib` compiles and runs what the documentation
shows.

## The plugin

Install it from the [releases](https://github.com/sletz/faust-vibebrass/releases), for macOS (Apple silicon and Intel) and
Windows. The binaries are **not notarized** by Apple: on macOS, run this on the unpacked folder first.

```sh
xattr -dr com.apple.quarantine "Faust VibeBrass"
```

Then copy the plugins you use into the folders of `~/Library/Audio/Plug-Ins` (`Components`, `VST3`, `CLAP`), or open the
application.

- **The band**: choose an ensemble at the top, or the instrument of each of the eight chairs. *Demo* plays a piece for it.
- **MIDI**: each musician listens to a channel; those who share one play in unison. A key pressed while another is held is slurred. The
  green keys, which are silent, choose the articulation and the mute. Controller 2 is the breath, 1 the vibrato and 76 its rate, 74 the
  brightness, 4 the plunger, 7 the level. The pitch wheel moves the slide of a trombone, as far as it goes; the lips bend the other instruments. *MIDI learn*, then a click on a knob, gives it another controller.
- **The hall**: four halls or none, seven arrays of microphones, which you drag on the plan; the musicians in a line, a square, an arc or two
  rows.
- It runs at 96 kHz and converts to the rate of the session.

To build it, with `faust-rs`, the headers of `faust`, CMake and a C++20 compiler:

```sh
make iplug2     # iPlug2 and the VST3 and CLAP SDKs, at pinned versions, in build/iPlug2
make plugin     # build/plugin/out/FaustVibeBrass.{app,vst3,clap,component}; installs nothing
```

[The workflow](.github/workflows/plugins.yml) builds the same on GitHub, runs Steinberg's validator and `auval` on the
macOS plugins, and publishes a release for each tag `vX.Y.Z`.

## The web page

`make web-serve` serves it on <http://127.0.0.1:8092/web/>; the compiled program is in the repository. It plays from the
mouse, a touch screen, the computer keyboard, or a MIDI keyboard once *MIDI* is clicked (Chrome, Edge, Firefox). It loads 7 MB.

## Checked against the original

`make parity` compiles VibeBrass from its own sources, gives both the same messages and subtracts the two sounds.

| | The difference with the original |
| --- | --- |
| Lips to bell, every instrument, mute and dynamic | 1.0e-4 of the peak at worst (-80 dB) |
| A musician: ten articulations, mutes, slurs, falls, pitch wheel, vibrato, plunger | 3.3e-4 of the peak at worst (-70 dB) |
| A quintet, four trombones, an octet, without a hall | -107 dB or less |
| The same in the halls | 0.06 dB of level; 0.04 dB in any octave at 96 kHz, 0.68 dB at 48 kHz |
| The halls alone, 97 scenes, impulse by impulse | -52 dB in the first 50 ms, -77 dB after |
| The player whose hands are in Faust against the original | 6.1e-5 of the peak at worst (-84 dB) |
| Page against plugin | -157 dB or less |

The noises are drawn by other generators, so only their level is compared. [docs/port.md](docs/port.md) says how all this was
measured, and what differs on purpose.

`make check-robust` runs [faustcheck](https://github.com/grame-cncm/faustcheck) on the six programs: controls at their bounds and
jumping between them, clicks, second `init`, one minute held, single against double precision, pitch. The two deviations
accepted, slurs that VibeBrass plays in the same way, are in `tests/pitch-baseline.json` with their reasons.

## What it costs

The share of one core of an Apple M5, blocks of 256 samples at 48 kHz:

| | Faust VibeBrass | VibeBrass |
| --- | ---: | ---: |
| A trumpet, without a hall | 0.020 | 0.011 |
| A tuba, without a hall | 0.068 | 0.028 |
| Eight musicians in the concert hall, on several cores | 0.19 | 0.08 |

The time goes to the bells: up to 6144 coefficients for each sample. VibeBrass has them in single precision, in vectors written by hand;
here everything is in double precision, and the compiler makes the vectors. The page plays on one core: 0.08 for a trumpet, 0.6 for eight musicians.

## Not ported

- The editor of VibeBrass, its calibration, its scores (MusicXML) and its Python engine. `scripts/gen_instruments.py` reads the
  files that its editor exports.
- An instrument of your own, dropped on a musician: here the bells are compiled in the programs.

The window and the page are new.

## License

GPL-3.0-only, as the original: see [LICENSE](LICENSE), and [NOTICE](NOTICE) for who wrote what. The instruments and their models are the
work of Pemace Electro.
