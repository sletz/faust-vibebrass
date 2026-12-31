declare name "A trumpet in a hall";
declare description "Played with a key, a velocity, a gate and a breath, and heard by two microphones. Its numbers are for a sample rate of 96000 Hz";
declare author "Grame, after VibeBrass by Pemace Electro";
declare license "GPL-3.0-only";
vb = library("vibebrass.lib");
process = vb.stage_ui(library("trumpet.lib"));     // any other instrument of this folder too
