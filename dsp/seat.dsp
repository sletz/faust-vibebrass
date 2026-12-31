declare name "A seat of the stage, for a host";
declare author "Grame, after VibeBrass by Pemace Electro";
declare license "GPL-3.0-only";

// What the microphones of a hall hear of one musician, before the filters of the walls: see `room` in vibebrass.lib, and hall.dsp, which takes the sum of
// all the seats.
process = library("host.lib").seat;
