# Changes

## 0.6.0

What VibeBrass 0.1.1 to 0.1.3 changed in the sound, in the plugin, on the page and in the programs that play alone:

- **Slurs are those of players, no longer of a synthesizer.** The lips bend the end of a note towards the next one, which starts a little flat; a valve that moves lets less
  sound through. A slide leaves before the new note, crosses the middle of its way fast, and a light tongue hides it. No two slurs are alike. The new note of a slur comes 18 ms after its
  key.
- **The pitch wheel** moves the slide of a trombone, which rustles and stops where it ends. On the other instruments the lips bend the note, which gets softer.
- **The instruments are equally loud** at the same dynamics, in a hall and without one: a horn is 3 dB louder than before in a hall, a trombone 1.8 dB softer.
- The small changes of loudness that nobody plays are half as large; the pitch of a trombone wavers a little more.
- In the library: `balance` and `slideRustle`; the numbers of an instrument have `slide_length`.
- `make parity` also compares the wheel, its noise, and keys pressed before a slur has begun. The reverberation of the two bands now turns in step.

## 0.5.1

- The bells take the tubes of a new fingering at once: the delay of one sample that an error of faust-rs asked for is gone. A fingering
  that changes as a block of four samples begins is heard four samples sooner. Nothing else changes in the sound.
- The project now needs faust-rs 0.11.2, where this error is corrected.

## 0.5.0

The first version of the Faust port of [VibeBrass](https://github.com/pemaceelectro-cmd/vibebrass) 0.1.0.

- Five instruments: trumpet in B flat, double horn, tenor and bass trombones, tuba in B flat, with their mutes (straight, cup, harmon,
  plunger, stopped horn), ten articulations, slurs, bends and vibrato.
- Up to eight musicians in four halls, heard by one of seven arrays of microphones; six ensembles, with a piece for each.
- The instruments, their noises and the halls are Faust programs on `dsp/vibebrass.lib`; the hands are those of VibeBrass, in C++.
- Six programs play alone, in Faust only: the five instruments, and a trumpet in a hall.
- The iPlug2 plugin and the web page play the same host, `plugin/BrassHost.h`.
- `make parity` compares every part with VibeBrass (docs/port.md).
