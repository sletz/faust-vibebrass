declare name "Tenor trombone, for a host";
declare author "Grame, after VibeBrass by Pemace Electro";
declare license "GPL-3.0-only";

// The instrument alone, played by the hands of the plugin and of the page: see host.lib. Outputs: the pressure at 1 m, in Pa, ahead of the bell and
// behind it.
process = library("host.lib").musician(library("tenor_trombone.lib"));
