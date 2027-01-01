# The port

What of VibeBrass became Faust, how the two were compared, and what differs. The original is VibeBrass 0.1.4 with the slurs that
followed it, at the commit of [`reference/UPSTREAM_COMMIT`](../reference/UPSTREAM_COMMIT).

## What became Faust

| VibeBrass, C++ | Here |
| --- | --- |
| `Kernel.cpp`: lips, cup, mouthpipe, tube, bells | `lips`, `mouthpipe`, `steepen`, `bells`, and `brass`, which puts them in one loop, in [`vibebrass.lib`](../dsp/vibebrass.lib) |
| `Performer.cpp`: the noises of the valves and of the slide, the brightness | `valveKnockOf`, `slideNoise`, `slideRustle`, `brightness` |
| `Musician.cpp`: what goes behind the bell | `behindBell` |
| `Room.cpp`, `RoomTaps.h`: reflections, echoes, reverberation, microphones | `room`: a `seat` for each musician, one `reverb` |
| `Performer.cpp`: keys, breath, tongue, slurs, valves | an adapted copy, in [`plugin/third_party/vibebrass`](../plugin/third_party/vibebrass), which gives its controls to the Faust programs through [`plugin/FaustBrass.cpp`](../plugin/FaustBrass.cpp) |
| `Ensemble.cpp`, `Placement.cpp`, `Band.cpp`, `Settings.h`, `Helper.cpp`: the band, its seats, its settings, its threads | the same, adapted |
| `*.vbinst`: the numbers of the instruments | the libraries `dsp/<instrument>.lib`, and for the hands the files of [`instruments/`](../instruments), without the bells |

The hands decide 6000 times a second, with a memory of what was played: they stay in C++. A smaller hand is also written in Faust
(`player`), for the six programs that play alone: one key at a time, six of the ten articulations, the slurs, the mutes, the plunger and the pitch wheel. Its
gestures are those of the original, number for number.

`BrassHost` is new. It holds the band, the instruments of its chairs and the demonstrations; the plugin and the page both use it.

## How it is computed

- **The bells take most of the time**: 768 to 4096 coefficients for what goes back into the tube, 256 to 2048 for what is heard, twice while a valve
  moves, and twice more between two places of a plunger. An `ondemand` block computes them for four samples at once: it turns once for each 32
  coefficients, and adds 8 products side by side for each of the four samples. The compilers of C++ and WebAssembly make vectors of them. The sound is
  three samples late; the loop is three samples shorter, so that the pitch does not change.
- **The mouthpipe goes by groups of 16 cells**, each in a loop of its own, with a sample between two groups. One loop with all the cells has more
  values than a processor can hold at once: the groups take a third off the time.
- **The hall is the same for everyone.** What depends on a musician (25 ways to each microphone) is in `seat`, what does not in `reverb`: the filters of the
  walls, the echoes and the network of the reverberation run once for eight musicians. The coefficients of a scene are computed in an `ondemand` block when the scene changes.
- **What is too small to hear is dropped.** A wave under 1e-15 Pa becomes 0, and filters get 1e-20 more: without this, the lips, the network and the
  filters end on subnormal numbers, which some processors compute a hundred times slower.

## How it was compared

`make parity VIBEBRASS=DIR` compiles the original from its own sources and runs seven comparisons. Each fails when a figure passes its bound.

| Target | What it does | Bound |
| --- | --- | --- |
| `parity-kernel` | the kernel alone, by the controls of the hands: notes over the whole range from pp to ff, slurs with and without a buzz, each mute, the plunger between two places | 1e-3 of the peak |
| `parity-performer` | a musician, message by message, on both kernels: ten articulations, the lowest and the highest notes from pp to ff, five mutes, slurs, trills, keys pressed before a slur has begun, falls, pitch wheel, vibrato, brightness, noises | 1e-2 of the peak; 1 dB for the noises of the breath and of a slide that the wheel moves |
| `parity-players` | the programs in Faust alone against the original: articulations, the lowest and the highest notes from pp to ff, mutes, slurs, keys pressed before a slur has begun, pitch wheel, short notes, a key struck again | 1e-2 of the peak |
| `parity-band` | a quintet, four trombones and an octet, at 96, 48 and 44.1 kHz, dry and in the four halls | -60 dB dry at 96 kHz; else 0.2 dB, and 0.7 dB in an octave |
| `parity-room` | the halls, impulse by impulse: each with each array of microphones, then 40 scenes at random, then a soloist all in Faust | -50 dB |
| `parity-stress` | the test of VibeBrass that plays at random: no fault, no memory taken, nothing beyond full scale | |
| `parity-page` | the page (WebAssembly) against the host of the plugin: the piece of each ensemble, in its hall | -60 dB |

The lines of the reverberation turn slowly. Those of the port have already turned for 2048 samples when its programs are ready, so `parity-room` and `parity-band` turn those of the
original as much: otherwise a quiet octave of the small room differs by up to 3 dB, one way or the other, for a few short notes.

The breath of a brass player is a noise, and the two generators differ: it is left out of the subtractions, and its level compared (it
is within 1 dB). So are the slow changes that nobody plays.

A note is the same in both to 1e-5 of its peak or so. The largest difference, 3.3e-4, comes with the plunger of the trumpet; with the hands in Faust, 6.1e-5,
with a stopped horn. The bells are in single precision in the original and in double here.

## What differs

- **The hall is computed at 96 kHz**, whatever the rate of the session, and the result is converted. The original converts the sound of each musician first, and
  computes its hall at the rate of the session, with other echoes at each rate: an octave of its small room can change by 2 dB from one rate to
  another. The port sounds like the original at 96 kHz.
- **Behind the bell**, two biquads replace a filter of up to several hundred coefficients. They follow the law of the original, a bell of radius *a* that sends
  (1 + (*ka*)²)^-0.75 behind it, to 0.08 dB. In the halls, an octave differs by 0.04 dB at 96 kHz. The 0.68 dB of the table of the README come at 48 kHz, where the keys fall on other samples:
  they are in the octave of 62 Hz of four trombones, 44 dB under the whole, which the original itself moves by 0.3 dB when everything is played 0.2 ms later.
- **An echo of the diffuse field cannot come less than 3 samples after the direct sound**: it comes after 3. This is the difference of -52 dB, in a few scenes with a
  microphone next to a bell.
- **Chance falls elsewhere.** No two slurs, and no two attacks, are alike. The original draws them from the same dice as the noise of the slide, which is in Faust here: the
  differences are as large, but not the same ones.
- **The middle of a valve that moves under a slur falls on the same gesture everywhere.** On a trumpet the original cuts 1.5 × 9 ms - 18 ms, 27 gestures, to 26 or to 27: it depends on
  whether the compiler multiplies and adds in one step. It is 26 here, as in the original on an Apple processor; otherwise the page would not play as the plugin does (-34 dB).
- **The band has its instruments in the program.** VibeBrass reads instrument files; here the bells are compiled, and a chair chooses among the five.
- **Settings**: those of VibeBrass, then the instrument of each chair, which can be automated.

## What the tests found in the port

Corrected before the first version, and still tested:

- The vibrato clicked, 27 to 31 dB above the sound around it, when its slider jumped (`faustcheck clicks`): it is smoothed in 20 ms.
- Lips, filters and reverberation went on for ever with subnormal numbers once a note had died (`faustcheck long`).
- The slow changes that nobody plays were timed by adding steps, and drew their numbers one sample earlier or later in single precision than in double: the level
  of a whole second moved by 1.2 % (`faustcheck precision`). They count samples now.
- In the player in Faust, a note let go lasted one gesture too long, since 0.035 × 6000 is a hair above 210. The buzz of a short note then left the lips elsewhere: its end was up to
  2 % of the peak away. Found in 0.7.0 (*short notes*).
- A stopped horn has fewer notes than an open one: the first version of one demonstration asked for some that it does not have (`build/render_demo` counts the notes refused).

The deviations that are accepted: two slurs of a third are on their pitch after 95 ms, where `faustcheck pitch` asks for 60. The lips of the tuba, from A2 to C3, are still
57 cents below after 90 ms; those of the bass trombone, from E3 to G3, pass 33 cents above after 85 ms. VibeBrass does the same, to 1e-5 (`parity-players`, *slur of a third*).
