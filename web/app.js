// The page: it draws the band (band.json, written by scripts/describe_wasm.mjs), loads its WebAssembly module and plays it in processor.js.
import { seats } from "./seats.js";

const $ = (id) => document.getElementById(id);
const el = (tag, props = {}, ...children) => { const e = Object.assign(document.createElement(tag), props); e.append(...children); return e; };
const { sizes: { each: EACH, chairs: CHAIRS }, parameters, instruments, ensembles, halls } = await fetch("band.json").then((r) => r.json());

// ---- Parameters, numbered as in plugin/BrassHost.h
const WHOLE = CHAIRS * EACH, INSTRUMENT = parameters.length - CHAIRS;
const own = Object.fromEntries(parameters.slice(0, EACH).map(([name], k) => [name.slice(2), k]));
const all = Object.fromEntries(parameters.slice(WHOLE, INSTRUMENT).map(([name], k) => [name, WHOLE + k]));
const of = (chair, name) => chair * EACH + own[name];
const choicesOf = (k) => (k >= INSTRUMENT ? parameters[INSTRUMENT] : k < WHOLE ? parameters[k % EACH] : parameters[k])[6];
const values = parameters.map(([, , , , , usual]) => usual);
const seatOf = (chair) => instruments[values[INSTRUMENT + chair] - 1]; // undefined: nobody

let context, node, starting, chosen = 0, demo = false, learning = false, notes = Array(CHAIRS).fill(-1);
const send = (...messages) => node?.port.postMessage(messages);
const listeners = new Map(); // by parameter: what draws its value
const show = (k) => listeners.get(k)?.forEach((f) => f());
const watch = (k, f) => { if (!listeners.has(k)) listeners.set(k, []); listeners.get(k).push(f); f(); };
function change(...pairs) {
  for (const [k, x] of pairs) values[k] = x;
  send(["set", pairs]);
  for (const [k] of pairs) show(k);
  if (pairs.some(([k]) => k >= INSTRUMENT)) draw();
  paint();
}

// ---- Settings
const GROUPS = [
  ["Musician", ["Channel", "Level", "Breath", "Vibrato", "Auto vibrato", "Vibrato rate", "Brightness", "Plunger"]],
  ["Hall", ["Hall", "Room level", "Microphones", "Mic. back", "Mic. height", "Layout", "Spacing"]],
  ["All of them", ["Unison", "Humanise", "Round robin", "In tune", "Noises", "Bend range", "Volume"]]];
const HINTS = {
  Channel: "The MIDI channel. Those who share one play in unison", Breath: "From pp to ff. It does not start the notes", "Auto vibrato": "Comes by itself on the long notes",
  Brightness: "Dark to bright, for the same loudness", Plunger: "How open the hand holds the plunger, with this mute", Level: "0 dB: the balance of the real instruments",
  "Room level": "0 dB: the balance of the real hall", "Mic. back": "From the conductor towards the hall", Unison: "Everyone plays what the first musician is given, in the octave that suits the instrument",
  Humanise: "How freely they play. At 0 they are exactly together", "Round robin": "How much each note differs from the last one",
  "In tune": "From the harmonics of the instruments, a little out of tune, to equal temperament", Noises: "Breath, valves and slides",
};
const HALL = ["Room level", "Microphones", "Mic. back", "Mic. height"];
function control(name) {
  const mine = name in own, k = mine ? of(chosen, name) : all[name], [, unit, low, high, step, usual] = parameters[k], choices = choicesOf(k);
  const output = el("output"), input = choices ? el("select", {}, ...choices.map((c, i) => el("option", { value: i, textContent: c }))) : el("input", { type: "range", min: low, max: high, step });
  const text = (x) => (unit === "%" ? `${Math.round(100 * x)} %` : low === -40 && x <= low ? "off" : `${x.toFixed(1)} ${unit}`);
  const label = el("label", { title: HINTS[name] ?? "" }, name, output, input);
  label.addEventListener("click", (e) => {
    if (!learning) return;
    e.preventDefault();
    send(["learn", mine ? own[name] : EACH + k - WHOLE]);
    $("status").textContent = `Move the controller for: ${name}`;
    learn(false);
  });
  input.addEventListener(choices ? "change" : "input", () => change([k, Number(input.value)]));
  if (!choices) input.addEventListener("dblclick", () => change([k, usual]));
  watch(k, () => { input.value = values[k]; if (!choices) output.textContent = text(values[k]); });
  if (name === "Plunger") label.classList.toggle("dead", !seatOf(chosen)?.mutes.includes(4));
  if (HALL.includes(name)) watch(all.Hall, () => label.classList.toggle("dead", values[all.Hall] === 0));
  return label;
}
function choices(name, allowed) {
  const k = of(chosen, name), buttons = allowed.map((i) => el("button", { textContent: choicesOf(k)[i], onclick: () => change([k, i]) }));
  watch(k, () => buttons.forEach((b, at) => b.setAttribute("aria-pressed", allowed[at] === values[k])));
  return el("div", { className: "choices" }, ...buttons);
}

/** The articulation, the mute and the knobs of the chosen musician, but not the level, for all the others. */
function share() {
  const pairs = [];
  for (let c = 0; c < CHAIRS; c += 1) {
    for (let x = own.Articulation; x < EACH && c !== chosen; x += 1) {
      const value = values[chosen * EACH + x];
      if (x !== own.Mute || seatOf(c)?.mutes.includes(value)) pairs.push([c * EACH + x, value]);
    }
  }
  change(...pairs);
}

const noteName = (n) => `${["C", "C♯", "D", "D♯", "E", "F", "F♯", "G", "G♯", "A", "A♯", "B"][n % 12]}${Math.floor(n / 12) - 1}`;
function draw() {
  listeners.clear();
  $("chairs").replaceChildren(...values.slice(INSTRUMENT).map((_, c) => {
    const what = el("select", { ariaLabel: `Instrument of musician ${c + 1}` }, ...choicesOf(INSTRUMENT).map((name, i) => el("option", { value: i, textContent: name, selected: i === values[INSTRUMENT + c] })));
    const heard = el("span"), box = el("div", { className: c === chosen ? "chosen" : "" }, el("p", {}, el("span", { textContent: c + 1 }), heard), what);
    what.addEventListener("change", () => { chosen = c; change([INSTRUMENT + c, Number(what.value)]); });
    const tell = () => { const n = values[of(c, "Channel")]; heard.textContent = !seatOf(c) ? "" : values[all.Unison] ? "unison" : n ? `ch. ${n}` : "all ch."; };
    watch(of(c, "Channel"), tell);
    watch(all.Unison, tell);
    box.addEventListener("click", (e) => { if (e.target !== what && c !== chosen) choose(c); });
    return box;
  }));
  const x = seatOf(chosen);
  $("musician").replaceChildren(el("header", {}, el("h2", { textContent: `Musician ${chosen + 1}: ${x?.name ?? "nobody"}` }), ...(x ? [el("button", { textContent: "All alike", title: "Gives the articulation, the mute and the settings of this musician, but not the level, to the others", onclick: share })] : [])),
    ...(x ? [el("p", { textContent: "Articulation" }), choices("Articulation", choicesOf(own.Articulation).map((_, i) => i)), el("p", { textContent: "In the bell" }), choices("Mute", x.mutes),
      el("p", { textContent: `The green keys, ${noteName(x.first)} to ${noteName(x.first + x.count - 1)}, choose them too.` })] : [el("p", { textContent: "Give this chair an instrument in the row above." })]));
  $("settings").replaceChildren(...GROUPS.map(([title, names]) => el("fieldset", {}, el("legend", { textContent: title === "Musician" ? `Musician ${chosen + 1}` : title }), ...names.map(control))));
  keyboard(x);
  const seated = ensembles.findIndex(([, , form]) => form.every(([k, value]) => (k < INSTRUMENT && (k >= WHOLE ? k !== all.Unison : !seatOf(Math.floor(k / EACH)))) || values[k] === value));
  $("ensemble").value = seated;
  $("demo").title = ensembles[Math.max(0, seated)][1];
  light();
}
function choose(chair) { release(); chosen = chair; draw(); paint(); }
function light() { [...$("chairs").children].forEach((box, c) => { box.classList.toggle("plays", notes[c] >= 0); }); }

// ---- The keyboard
const isBlack = (n) => [1, 3, 6, 8, 10].includes(n % 12);
const whites = (n) => Math.floor(n / 12) * 7 + [0, 1, 1, 2, 2, 3, 4, 4, 5, 5, 6, 6][n % 12]; // white keys below
let keys = [];
function keyboard(x) {
  keys = [];
  $("keys").replaceChildren();
  if (!x) return;
  const isSwitch = (n) => n >= x.first && n < x.first + x.count;
  let low = Math.min(x.low, x.first), high = Math.max(x.high, x.first + x.count - 1);
  if (isBlack(low)) low -= 1;
  if (isBlack(high)) high += 1;
  const first = whites(low), w = 100 / (whites(high) + 1 - first);
  for (let n = low; n <= high; n += 1) {
    const speaks = n >= x.low && n <= x.high, left = (whites(n) - first) * w;
    const k = el("i", { className: `${isBlack(n) ? "black" : ""} ${isSwitch(n) ? "switch" : speaks ? "" : "none"}` });
    if (speaks || isSwitch(n)) k.dataset.note = n;
    k.style.left = `${isBlack(n) ? left - 0.3 * w : left}%`;
    k.style.width = `${isBlack(n) ? 0.6 * w : w}%`;
    keys[n] = k;
    $("keys").append(k);
  }
}
const pointers = new Map();
function slide(e, n) { // the new key first: a slur
  const was = pointers.get(e.pointerId) ?? null;
  if (n === was) return;
  if (n !== null) send(["key", chosen, n, 1]);
  if (was !== null) send(["key", chosen, was, 0]);
  pointers.set(e.pointerId, n);
}
const under = (e) => { const n = document.elementFromPoint(e.clientX, e.clientY)?.dataset?.note; return n === undefined ? null : Number(n); };
$("keys").addEventListener("pointerdown", async (e) => {
  e.preventDefault();
  if (!node) { await start(); return; }
  $("keys").setPointerCapture(e.pointerId);
  pointers.set(e.pointerId, null);
  slide(e, under(e));
});
$("keys").addEventListener("pointermove", (e) => { if (pointers.has(e.pointerId)) slide(e, under(e)); });
for (const end of ["pointerup", "pointercancel"]) $("keys").addEventListener(end, (e) => { if (pointers.has(e.pointerId)) { slide(e, null); pointers.delete(e.pointerId); } });

// ---- The hall from above, the stage at the top
const canvas = $("plan"), GAP = 0.3, clamp = (x, a, b) => Math.min(b, Math.max(a, x));
let spots = [], microphones = null, metre = 10;
function paint() {
  const g = canvas.getContext("2d"), scale = devicePixelRatio, width = canvas.clientWidth, height = canvas.clientHeight, hall = halls[values[all.Hall]];
  if (canvas.width !== width * scale || canvas.height !== height * scale) { canvas.width = width * scale; canvas.height = height * scale; }
  g.setTransform(scale, 0, 0, scale, 0, 0);
  g.clearRect(0, 0, width, height);
  g.font = "13px system-ui";
  g.textBaseline = "middle";
  g.textAlign = "center";
  spots = [];
  microphones = null;
  if (!hall) { g.fillStyle = "#b2a183"; g.fillText("No hall: the musicians alone", width / 2, height / 2); return; }
  const [wide, long, , cx, cy] = hall, decca = values[all.Microphones] === 5;
  let back = clamp(cy + values[all["Mic. back"]], GAP, long - GAP);
  if (decca) back = Math.max(back, 1.5 + GAP); // its third microphone is in front
  const seated = [...Array(CHAIRS).keys()].filter(seatOf), places = seats(values[all.Layout], values[all.Spacing], seated.length);
  // What matters: from behind the last musician to behind the microphones
  const from = Math.max(0, cy + Math.min(-1.5, ...places.map(([, y]) => y)) - 1.4), to = Math.min(long, Math.max(back, cy) + 1.2);
  const aside = 2 * Math.max(2, ...places.map(([x]) => Math.abs(x) + 1));
  metre = Math.min((width - 20) / Math.min(wide, aside), (height - 20) / (to - from));
  const at = (x, y) => [width / 2 + (x - cx) * metre, 10 + (y - from) * metre];
  const [left, top] = at(0, from), [right, bottom] = at(wide, to), l = Math.max(10, left), r = Math.min(width - 10, right);
  g.fillStyle = "#362e23";
  g.fillRect(l, top, r - l, bottom - top);
  g.strokeStyle = "#544732";
  g.lineWidth = 2;
  const [x0, y0] = at(cx, cy);
  g.beginPath(); if (from === 0) { g.moveTo(l, top); g.lineTo(r, top); } g.moveTo(x0 - 6, y0); g.lineTo(x0 + 6, y0); g.stroke();
  const size = clamp(0.35 * metre, 9, 15);
  places.forEach(([sx, sy, turn], s) => {
    const k = seated[s], plays = notes[k] >= 0, a = turn * Math.PI / 180;
    const [x, y] = at(clamp(cx + sx, GAP, wide - GAP), clamp(cy + sy, GAP, long - GAP));
    g.strokeStyle = plays ? "#e8ba58" : "#b2a183";
    g.lineWidth = 3;
    g.beginPath(); g.moveTo(x, y); g.lineTo(x + 1.9 * size * Math.sin(a), y + 1.9 * size * Math.cos(a)); g.stroke();
    g.fillStyle = plays ? "#e8ba58" : k === chosen ? "#c98e2d" : "#42382a";
    g.strokeStyle = k === chosen ? "#e8ba58" : "#544732";
    g.lineWidth = 1.5;
    g.beginPath(); g.arc(x, y, size, 0, 7); g.fill(); g.stroke();
    g.fillStyle = plays ? "#1b1814" : "#f4ead4";
    g.fillText(k + 1, x, y + 1);
    spots.push([x, y, size, k]);
  });
  const [mx, my] = at(cx, back);
  microphones = [mx, my];
  g.fillStyle = "#f4ead4";
  for (const d of [-5, 5]) { g.beginPath(); g.arc(mx + d, my, 4, 0, 7); g.fill(); }
  g.fillStyle = "#b2a183";
  g.textAlign = "left";
  g.fillText(choicesOf(all.Microphones)[values[all.Microphones]], mx + 16, my);
  g.fillText(choicesOf(all.Hall)[values[all.Hall]], 14, height - 16);
}
let dragging = null;
canvas.addEventListener("pointerdown", (e) => {
  const r = canvas.getBoundingClientRect(), x = e.clientX - r.left, y = e.clientY - r.top;
  const spot = spots.find(([a, b, size]) => Math.hypot(x - a, y - b) < size + 3);
  if (spot) choose(spot[3]);
  else if (microphones && Math.hypot(x - microphones[0], y - microphones[1]) < 18) { dragging = [y, values[all["Mic. back"]]]; canvas.setPointerCapture(e.pointerId); }
});
canvas.addEventListener("pointermove", (e) => {
  if (!dragging) return;
  const k = all["Mic. back"], [, , low, high] = parameters[k], y = e.clientY - canvas.getBoundingClientRect().top;
  change([k, clamp(dragging[1] + (y - dragging[0]) / metre, low, high)]);
});
for (const end of ["pointerup", "pointercancel"]) canvas.addEventListener(end, () => { dragging = null; });

// ---- Sound
function start() { return (starting ??= begin().finally(() => { starting = null; })); }
async function begin() {
  if (!context) {
    context = new AudioContext({ sampleRate: 48000, latencyHint: "interactive" });
    context.onstatechange = status;
    await context.audioWorklet.addModule("processor.js");
  }
  await context.resume();
  if (!node) {
    $("status").textContent = "Loading the band…";
    const answer = await fetch("wasm/band.wasm");
    if (!answer.ok) throw new Error("no module: run make web");
    const module = await WebAssembly.compile(await answer.arrayBuffer());
    const next = new AudioWorkletNode(context, "vibebrass", { numberOfInputs: 0, outputChannelCount: [2] });
    next.onprocessorerror = () => { $("status").textContent = "The audio engine stopped: reload the page"; };
    await new Promise((ready) => {
      next.port.onmessage = ({ data }) => { if (data.ready) ready(); else telemetry(data); };
      next.port.postMessage([["use", module, values.map((x, k) => [k, x])]]);
    });
    next.connect(context.destination);
    node = next;
  }
  status();
}
function status() {
  const on = context?.state === "running" && node, seated = values.slice(INSTRUMENT).filter((x) => x > 0).length;
  $("audio").textContent = on ? "Audio on" : "Start audio";
  $("audio").classList.toggle("lit", !on);
  $("status").textContent = on ? `${seated} musician${seated === 1 ? "" : "s"}` : "Audio is off";
}
let refused = 0, waited = -1;
function telemetry(t) {
  if (demo !== t.demo) {
    demo = t.demo;
    $("demo").setAttribute("aria-pressed", demo);
    if (demo) $("status").textContent = $("demo").title; else status();
  }
  if (t.learning < 0 && waited >= 0) status();
  waited = t.learning;
  if (t.refused > refused) $("status").textContent = "An instrument does not have this note";
  refused = t.refused;
  for (const [k, value] of t.moved) { values[k] = value; show(k); }
  if (t.notes.some((n, c) => n !== notes[c])) {
    keys[notes[chosen]]?.classList.remove("down");
    notes = t.notes;
    keys[notes[chosen]]?.classList.add("down");
    light();
    paint();
  }
}

// ---- Buttons, computer keyboard, MIDI
$("ensemble").append(el("option", { value: -1, textContent: "Another ensemble", hidden: true }), ...ensembles.map(([name], i) => el("option", { value: i, textContent: name })));
$("ensemble").addEventListener("change", () => {
  stop();
  chosen = 0;
  change(...ensembles[Number($("ensemble").value)][2]);
  if (node) status();
});
$("audio").addEventListener("click", () => (context?.state === "running" ? context.suspend() : start().catch(failed)));
const failed = (e) => { $("status").textContent = e.message; };
$("demo").addEventListener("click", async () => { const on = !demo; try { await start(); send(["demo", on]); } catch (e) { failed(e); } });
const stop = () => { held.clear(); send(["stop"]); };
$("stop").addEventListener("click", stop);
function learn(on) {
  learning = on;
  document.body.classList.toggle("learning", on);
  $("learn").setAttribute("aria-pressed", on);
}
$("learn").addEventListener("click", async () => {
  if (learning || waited >= 0) { learn(false); send(["learn", -1]); status(); return; }
  learn(true);
  $("status").textContent = "Click a setting";
});

// By position, so that AZERTY and QWERTY play the same keys
const CODES = ["KeyA", "KeyW", "KeyS", "KeyE", "KeyD", "KeyF", "KeyT", "KeyG", "KeyY", "KeyH", "KeyU", "KeyJ", "KeyK", "KeyO", "KeyL", "KeyP", "Semicolon"];
const held = new Map();
let octave = 1;
const release = () => { held.forEach((n) => send(["key", chosen, n, 0])); held.clear(); };
addEventListener("keydown", (e) => {
  if (e.metaKey || e.ctrlKey || e.altKey || e.repeat || e.target.matches?.("select, input")) return;
  if (e.code === "Escape") stop();
  if (e.code === "Digit1" || e.code === "Digit2") octave = clamp(octave + (e.code === "Digit2" ? 1 : -1), 0, 3);
  const k = CODES.indexOf(e.code), x = seatOf(chosen);
  if (k < 0 || held.has(e.code) || !x) return;
  const n = 12 * (Math.floor(x.low / 12) + octave) + k;
  if (n > x.high || n < x.low) return;
  held.set(e.code, n);
  send(["key", chosen, n, 1]);
});
addEventListener("keyup", (e) => { if (held.has(e.code)) { send(["key", chosen, held.get(e.code), 0]); held.delete(e.code); } });
addEventListener("blur", release);
addEventListener("resize", paint);

let access = null;
$("midi").addEventListener("click", async () => {
  if (!navigator.requestMIDIAccess) { $("status").textContent = "This browser has no MIDI input: use Chrome, Edge or Firefox"; return; }
  try {
    access ??= await navigator.requestMIDIAccess();
  } catch (e) { $("status").textContent = `MIDI refused by the browser: ${e.message}`; return; }
  await start();
  access.onstatechange = listen;
  listen();
});
function listen() {
  const inputs = [...access.inputs.values()].filter((input) => input.state === "connected");
  for (const input of inputs) input.onmidimessage = ({ data: [status, a = 0, b = 0] }) => { if (status < 0xf0) send(["midi", status, a, b]); };
  $("midi").textContent = `MIDI: ${inputs.length || "no"} input${inputs.length > 1 ? "s" : ""}`;
  $("midi").title = inputs.map((input) => input.name).join(", ") || "Plug in a MIDI keyboard: it will be found";
  $("midi").setAttribute("aria-pressed", inputs.length > 0);
}

draw();
paint();
