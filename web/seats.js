// Where the musicians stand: `seats` of Placement.cpp, for the plan of the page, which is drawn before the module is there (tests/compare_page.mjs compares them).
const NEAREST = 1.5, DEPTH = 1.15, WIDEST = 140 * Math.PI / 180;

/** @returns {[number, number, number][]} x and y (m, around the conductor, the hall towards +y) and the turn of the bell (degrees) */
export function seats(layout, spacing, players) {
  const out = [];
  const row = (number, count, shift) => {
    for (let k = 0; k < count; k += 1) out.push([(k - 0.5 * (count - 1) + (number % 2 ? shift : -shift)) * spacing, -NEAREST - number * DEPTH * spacing, 0]);
  };
  if (layout === 1) { // a square
    const side = Math.ceil(Math.sqrt(players));
    for (let k = 0; k < players; k += side) row(k / side, Math.min(side, players - k), 0);
  } else if (layout === 2) { // an arc
    const radius = Math.max(NEAREST, (players - 1) * spacing / WIDEST);
    for (let k = 0; k < players; k += 1) {
      const a = (k - 0.5 * (players - 1)) * spacing / radius;
      out.push([radius * Math.sin(a), -radius * Math.cos(a), -a * 180 / Math.PI]);
    }
  } else if (layout === 3) { // two rows
    const front = Math.floor((players + 1) / 2), shift = players % 2 ? 0 : 0.25;
    row(0, front, shift);
    row(1, players - front, shift);
  } else row(0, players, 0);
  return out;
}
