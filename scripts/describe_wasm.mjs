// What the page has to know before it loads the band, asked to the module itself: describe_wasm.mjs OUT
import { readFileSync, writeFileSync } from "node:fs";
import { open } from "../web/brass-wasm.js";

const band = open(readFileSync(new URL("../web/wasm/band.wasm", import.meta.url)));
const all = band.describe();
const lines = (list) => `[\n  ${list.map((x) => JSON.stringify(x)).join(",\n  ")}]`;
const { parameters, instruments, ensembles, halls, ...sizes } = all;
writeFileSync(process.argv[2], `{"sizes": ${JSON.stringify(sizes)},\n"parameters": ${lines(parameters)},\n"instruments": ${lines(instruments)},\n"ensembles": ${lines(ensembles)},\n"halls": ${JSON.stringify(halls)}}\n`);
