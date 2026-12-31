// The band of the page (web/wasm) against the host of the plugin, compiled for this machine: the piece of each ensemble, in its hall.
//   node tests/compare_page.mjs build/render_demo [seconds=8]
// SPDX-License-Identifier: GPL-3.0-only
import { execFile } from "node:child_process";
import { mkdtempSync, readFileSync, rmSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { promisify } from "node:util";
import { open } from "../web/brass-wasm.js";
import { seats } from "../web/seats.js";

const RATE = 48000, BLOCK = 128, [render, seconds = "8"] = process.argv.slice(2);
const code = new WebAssembly.Module(readFileSync(new URL("../web/wasm/band.wasm", import.meta.url)));
const { ensembles } = JSON.parse(readFileSync(new URL("../web/band.json", import.meta.url)));
const folder = mkdtempSync(join(tmpdir(), "brass-"));
const db = (x) => 20 * Math.log10(x + 1e-20);
let bad = 0;

const page = open(code);
for (const layout of [0, 1, 2, 3]) for (let n = 1; n <= 8; n += 1) for (const spacing of [0.8, 1.3, 4]) {
  const wanted = page.seats(layout, spacing, n), found = seats(layout, spacing, n).flat();
  if (wanted.length !== found.length || wanted.some((x, i) => Math.abs(x - found[i]) > 1e-4)) { bad += 1; console.log(`layout ${layout}, ${n} musicians: web/seats.js is not Placement.cpp`); }
}

const files = await Promise.all(ensembles.map(async (_, e) => {
  const file = join(folder, `${e}.wav`);
  await promisify(execFile)(render, [file, String(e), `rate=${RATE}`, `block=${BLOCK}`, `seconds=${seconds}`]);
  return readFileSync(file);
}));
ensembles.forEach(([name], e) => {
  const wav = files[e], native = new Float32Array(wav.buffer.slice(wav.byteOffset + 44, wav.byteOffset + wav.length));
  const band = open(code);
  band.describe();
  band.form(e);
  band.start(RATE);
  band.demo(1);
  const blocks = Math.floor(native.length / 2 / BLOCK), started = performance.now();
  let most = 0, high = 0;
  for (let k = 0; k < blocks; k += 1) {
    const out = band.process();
    for (let i = 0; i < BLOCK; i += 1) for (const c of [0, 1]) {
      const x = native[2 * (k * BLOCK + i) + c];
      most = Math.max(most, Math.abs(x - out[c * BLOCK + i]));
      high = Math.max(high, Math.abs(x));
    }
  }
  const load = (performance.now() - started) / 1000 / (blocks * BLOCK / RATE), apart = db(most / high), good = high > 0.01 && apart < -60;
  bad += !good;
  console.log(`${name.padEnd(22)} difference ${apart.toFixed(1).padStart(7)} dB of the peak in ${seconds} s; ${load.toFixed(2)} of the real time${good ? "" : "  <- too far"}`);
});
rmSync(folder, { recursive: true });
if (bad) { console.error(`${bad} differences between the page and the plugin`); process.exit(1); }
