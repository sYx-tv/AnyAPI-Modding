// Parts on angled plates live in their own grid: { origin: [x,y,z] cells, dir: [x,y,z] ints, components }.
// The game builds the grid frame from dir (vehicle_grid_util, proven against saves: local y = 0 lies in the
// plate's plane): y = dir, x = y × up (up = +Y, or +Z when dir is vertical), z = x × y, all normalised.
// A local cell p sits at origin + x*p.x + y*p.y + z*p.z (in cells).
import { rotOf, rotMul } from './geom.js';

const cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]];
const dot = (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
const norm = (a) => { const l = Math.hypot(...a) || 1; return a.map((x) => x / l); };
const gcd = (a, b) => (b ? gcd(b, a % b) : Math.abs(a));
export function smallestInt(v) { const g = v.reduce((m, x) => gcd(m, Math.round(x)), 0) || 1; return v.map((x) => Math.round(x) / g); }
const isParallel = (a, b) => cross(a, b).every((x) => x === 0);

export function intAxes(dir) {
  const up = isParallel(dir, [0, 1, 0]) ? [0, 0, 1] : [0, 1, 0];
  const y = smallestInt(dir), x = smallestInt(cross(y, up)), z = smallestInt(cross(x, y));
  return { x, y, z };
}

const cache = new Map();
export function gridFrame(g) {
  const k = g.dir.join() + '|' + g.origin.join();
  let f = cache.get(k);
  if (!f) {
    const up = isParallel(g.dir, [0, 1, 0]) ? [0, 0, 1] : [0, 1, 0];
    const y = norm(g.dir), x = norm(cross(y, up)), z = norm(cross(x, y));
    // column-major 3x3 (columns = images of local x, y, z), like part rotations
    const R = [x[0], x[1], x[2], y[0], y[1], y[2], z[0], z[1], z[2]];
    // render the grid so local y = 0 cells sit on the plate surface (likely: half a strut out)
    const off = 0.5 * (Math.abs(y[0]) + Math.abs(y[1]) + Math.abs(y[2]));
    f = { R, x, y, z, origin: g.origin, off, t0: [0, 1, 2].map((a) => g.origin[a] + y[a] * off) };
    cache.set(k, f);
  }
  return f;
}

const mul = (R, v) => [R[0] * v[0] + R[3] * v[1] + R[6] * v[2], R[1] * v[0] + R[4] * v[1] + R[7] * v[2], R[2] * v[0] + R[5] * v[1] + R[8] * v[2]];
const mulT = (R, v) => [R[0] * v[0] + R[1] * v[1] + R[2] * v[2], R[3] * v[0] + R[4] * v[1] + R[5] * v[2], R[6] * v[0] + R[7] * v[1] + R[8] * v[2]];

// grid-local (cells, may be fractional) -> world cells, and back
export function toWorld(g, p) { const f = gridFrame(g); const r = mul(f.R, p); return [r[0] + f.t0[0], r[1] + f.t0[1], r[2] + f.t0[2]]; }
export function toLocal(g, w) { const f = gridFrame(g); return mulT(f.R, [w[0] - f.t0[0], w[1] - f.t0[1], w[2] - f.t0[2]]); }
export function dirToWorld(g, d) { return mul(gridFrame(g).R, d); }
export function dirToLocal(g, d) { return mulT(gridFrame(g).R, d); }

// world transform of a component: { R (column-major 3x3 floats), t (world cells) }
export function worldXf(c) {
  const g = c._grid;
  if (!g || !g.origin) return { R: rotOf(c), t: c.pos || [0, 0, 0] };
  return { R: rotMul(gridFrame(g).R, rotOf(c)), t: toWorld(g, c.pos || [0, 0, 0]) };
}

// the game keeps one grid per plane: origin moved to the cell nearest the world origin
export function consistentGrid(pos, dir) {
  const { x, y, z } = intAxes(dir);
  const fl = (a, b) => Math.floor(a / b);
  const kx = fl(dot(pos, x), dot(x, x)), kz = fl(dot(pos, z), dot(z, z));
  return { origin: [0, 1, 2].map((a) => pos[a] - kx * x[a] - kz * z[a]), dir: y };
}

export function sameGrid(a, b) {
  if (!a.origin || !b.origin) return false;
  const da = smallestInt(a.dir), db = smallestInt(b.dir);
  if (da.join() !== db.join()) return false;
  return dot([0, 1, 2].map((i) => a.origin[i] - b.origin[i]), da) === 0;
}

// integer normal of a plate from its corner cells, smallest form; null if the plate is degenerate
export function plateDir(pts) {
  for (let i = 1; i + 1 < pts.length; i++) {
    const a = [0, 1, 2].map((k) => pts[i][k] - pts[0][k]), b = [0, 1, 2].map((k) => pts[i + 1][k] - pts[0][k]);
    const n = cross(a, b);
    if (n.some((v) => v !== 0)) return smallestInt(n);
  }
  return null;
}
export const isAxisDir = (d) => d.filter((x) => x !== 0).length === 1;
export { dot, cross };
