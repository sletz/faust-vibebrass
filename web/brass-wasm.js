// The band: its WebAssembly module (web/page.cpp) and what it needs from outside, for the AudioWorklet and for Node.

/** @param {BufferSource|WebAssembly.Module} code */
export function open(code) {
  const module = code instanceof WebAssembly.Module ? code : new WebAssembly.Module(code);
  let memory;
  const view = () => new DataView(memory.buffer);
  const stopped = (what) => { throw new Error(`the band stopped: ${what}`); };
  // What a module of Emscripten may ask for; the time only serves to show the load.
  const known = {
    clock_time_get: (clock, precision, at) => { view().setBigUint64(at, BigInt(Math.round(Date.now() * 1e6)), true); return 0; },
    fd_write: (fd, from, count, written) => {
      let n = 0;
      for (let k = 0; k < count; k += 1) n += view().getUint32(from + 8 * k + 4, true);
      view().setUint32(written, n, true);
      return 0;
    },
    environ_sizes_get: (count, size) => { view().setUint32(count, 0, true); view().setUint32(size, 0, true); return 0; },
    environ_get: () => 0,
    proc_exit: (status) => stopped(`exit ${status}`),
    emscripten_resize_heap: (bytes) => { memory.grow(Math.ceil(((bytes >>> 0) - memory.buffer.byteLength) / 65536)); return 1; },
    emscripten_get_now: () => Date.now(),
    emscripten_date_now: () => Date.now(),
  };
  const imports = {};
  for (const { module: from, name } of WebAssembly.Module.imports(module)) {
    (imports[from] ??= {})[name] = known[name] ?? (name.startsWith("fd_") ? () => 0 : () => stopped(name));
  }
  const x = new WebAssembly.Instance(module, imports).exports;
  memory = x.memory;
  x.__wasm_call_ctors();
  const text = (at) => {
    const bytes = new Uint8Array(memory.buffer, at);
    return String.fromCharCode(...bytes.subarray(0, bytes.indexOf(0)));
  };
  return {
    start: x.vb_start, set: x.vb_set, get: x.vb_get, refresh: x.vb_refresh, moved: x.vb_moved, form: x.vb_form, ensemble: x.vb_ensemble, midi: x.vb_midi, key: x.vb_key,
    demo: x.vb_demo, playing: x.vb_playing, stop: x.vb_stop, note: x.vb_note, refused: x.vb_refused, learn: x.vb_learn, learning: x.vb_learning,
    describe: () => JSON.parse(decodeURIComponent(escape(text(x.vb_describe())))),
    /** 128 samples of the left channel, then 128 of the right one: valid until the next call. */
    process: () => new Float32Array(memory.buffer, x.vb_process(), 256),
    seats: (layout, spacing, players) => Array.from(new Float32Array(memory.buffer, x.vb_seats(layout, spacing, players), 3 * players)),
  };
}
