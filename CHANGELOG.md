# Changes

## 0.7.0

What VibeBrass 0.1.4 and the commit after it changed, in the plugin, on the page and in the programs that play alone:

- **Tongued notes bloom like those of players.** They still start soon, but 40 % of the breath is missing at first, and comes in the 50 ms or so that follow; 20 % under an
  accent, less for a note that is slow to rise by itself, for a tuba and for a stopped horn. The tongue takes 15 ms instead of 5. Staccatos do not change.
- **A slur lets go of a note before it leaves it.** The breath gives way during the 18 ms between the key and the new note, where it held until the change and then fell in 5 ms.
  A valve that moves lets less sound through 15 to 20 ms sooner. In the plugin and on the page, a trombone that comes back to a key still down, on another
  harmonic, now takes these 18 ms too.
- In the programs that play alone, a note ends one gesture (0.2 ms) sooner, as in VibeBrass. The end of a short note was up to 2 % of the peak away from it.
- `make parity` also compares the lowest and the highest notes, from pp to ff, trills, and short notes.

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
