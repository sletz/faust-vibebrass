declare name "The hall of the stage, for a host";
declare author "Grame, after VibeBrass by Pemace Electro";
declare license "GPL-3.0-only";

// From the seats of all the musicians (seat.dsp), added, to the two outputs: the filters of the walls, the echoes and the reverberation.
process = library("host.lib").hall;
