// Square-bend pipe/wire router: A* over empty grid cells, preferring few bends,
// returns only the corner cells (what the game stores as a link's "points").
import { key, add, DIRS } from './geom.js';

export function route(start, startDir, goal, goalDir, blocked, opts = {}) {
  const s = add(start, DIRS[startDir] || [0, 0, 0]);
  const g = add(goal, DIRS[goalDir] || [0, 0, 0]);
  const pad = opts.pad ?? 8;
  const lo = [0, 1, 2].map((a) => Math.min(s[a], g[a]) - pad), hi = [0, 1, 2].map((a) => Math.max(s[a], g[a]) + pad);
  const inBox = (c) => c[0] >= lo[0] && c[0] <= hi[0] && c[1] >= lo[1] && c[1] <= hi[1] && c[2] >= lo[2] && c[2] <= hi[2];
  const free = (c) => !blocked.has(key(c)) || key(c) === key(s) || key(c) === key(g);
  const h = (c) => Math.abs(c[0] - g[0]) + Math.abs(c[1] - g[1]) + Math.abs(c[2] - g[2]);
  const BEND = opts.bendCost ?? 4;
  // state = cell + direction of travel
  const open = new Heap((a, b) => a.f - b.f);
  const best = new Map();
  const startState = { c: s, d: -1, g: 0, f: h(s), prev: null };
  open.push(startState);
  best.set(key(s) + '|-1', 0);
  let n = 0;
  while (open.size) {
    const cur = open.pop();
    if (key(cur.c) === key(g)) return corners(cur, start, goal);
    if (++n > (opts.maxNodes || 80000)) break;
    for (let d = 0; d < 6; d++) {
      const nc = add(cur.c, DIRS[d]);
      if (!inBox(nc) || !free(nc)) continue;
      const cost = cur.g + 1 + (cur.d !== -1 && cur.d !== d ? BEND : 0);
      const sk = key(nc) + '|' + d;
      if (best.has(sk) && best.get(sk) <= cost) continue;
      best.set(sk, cost);
      open.push({ c: nc, d, g: cost, f: cost + h(nc), prev: cur });
    }
  }
  return null;
}

function corners(end, start, goal) {
  const path = [];
  for (let s = end; s; s = s.prev) path.push(s.c);
  path.reverse();
  // keep cells where the direction changes, plus the first and last cells
  const full = path;
  const out = [];
  for (let i = 0; i < full.length; i++) {
    if (i === 0 || i === full.length - 1) { out.push(full[i]); continue; }
    const a = full[i - 1], b = full[i], c = full[i + 1];
    const d1 = [b[0] - a[0], b[1] - a[1], b[2] - a[2]].join(), d2 = [c[0] - b[0], c[1] - b[1], c[2] - b[2]].join();
    if (d1 !== d2) out.push(b);
  }
  return out;
}

class Heap {
  constructor(cmp) { this.a = []; this.cmp = cmp; }
  get size() { return this.a.length; }
  push(x) { const a = this.a; a.push(x); let i = a.length - 1; while (i > 0) { const p = (i - 1) >> 1; if (this.cmp(a[i], a[p]) >= 0) break; [a[i], a[p]] = [a[p], a[i]]; i = p; } }
  pop() {
    const a = this.a, top = a[0], last = a.pop();
    if (a.length) { a[0] = last; let i = 0; for (;;) { const l = 2 * i + 1, r = l + 1; let m = i; if (l < a.length && this.cmp(a[l], a[m]) < 0) m = l; if (r < a.length && this.cmp(a[r], a[m]) < 0) m = r; if (m === i) break; [a[i], a[m]] = [a[m], a[i]]; i = m; } }
    return top;
  }
}
