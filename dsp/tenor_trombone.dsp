declare name "Tenor trombone with F attachment";
declare description "Played with a key, a velocity, a gate and a breath. Its numbers are for a sample rate of 96000 Hz";
declare author "Grame, after VibeBrass by Pemace Electro";
declare license "GPL-3.0-only";
vb = library("vibebrass.lib");
process = vb.brass_ui(library("tenor_trombone.lib"));
