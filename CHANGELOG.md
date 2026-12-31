# Changes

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
