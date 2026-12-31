// AudioWorklet of the page: the band.
import { open } from "./brass-wasm.js";

const BLOCK = 128, SHOW = Math.round(sampleRate / 30 / BLOCK), PARAMETERS = 102, CHAIRS = 8;

registerProcessor("vibebrass", class extends AudioWorkletProcessor {
  constructor() {
    super();
    this.band = null;
    this.wait = 0;
    this.spent = 0; // what the engine took of the real time, smoothed
    this.port.onmessage = ({ data }) => { for (const [what, ...args] of data) this[what](...args); };
  }
  /** settings: [number, value] pairs. */
  use(module, settings) {
    const band = open(module);
    band.describe(); // makes the host
    for (const [k, value] of settings) band.set(k, value);
    band.start(sampleRate);
    this.band = band;
    this.port.postMessage({ ready: true });
  }
  set(settings) {
    for (const [k, value] of settings) this.band?.set(k, value);
    this.stale = true;
  }
  midi(status, a, b) { this.band?.midi(status, a, b); }
  key(chair, note, down) { this.band?.key(chair, note, down ? 1 : 0); }
  demo(on) { this.band?.demo(on ? 1 : 0); }
  learn(movable) { this.band?.learn(movable); }
  stop() { this.band?.stop(); }

  process(_, [[left, right]]) {
    const { band } = this;
    if (!band) return true;
    if (this.stale) { this.stale = false; band.refresh(); }
    const y = band.process();
    left.set(y.subarray(0, BLOCK));
    right.set(y.subarray(BLOCK, 2 * BLOCK));
    if ((this.wait -= 1) <= 0) {
      this.wait = SHOW;
      band.refresh(); // the hall follows the settings, and what no longer plays is given back
      const notes = [], moved = [];
      for (let k = 0; k < CHAIRS; k += 1) notes.push(band.note(k));
      for (let k = 0; k < PARAMETERS; k += 1) if (band.moved(k)) moved.push([k, band.get(k)]);
      this.port.postMessage({ notes, moved, demo: band.playing() !== 0, learning: band.learning(), refused: band.refused() });
    }
    return true;
  }
});
