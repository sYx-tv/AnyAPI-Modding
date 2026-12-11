// Grid geometry: integer vectors, the 24 axis rotations, directions.
// Rotation matrices are 9 numbers, column-major as the game saves them:
// m[0..2] = image of +x, m[3..5] = image of +y, m[6..8] = image of +z.

export const GRID = 0.08; // metres per grid cell
export const DIRS = [[-1, 0, 0], [1, 0, 0], [0, -1, 0], [0, 1, 0], [0, 0, -1], [0, 0, 1]];
export const I3 = [1, 0, 0, 0, 1, 0, 0, 0, 1];

export const add = (a, b) => [a[0] + b[0], a[1] + b[1], a[2] + b[2]];
export const sub = (a, b) => [a[0] - b[0], a[1] - b[1], a[2] - b[2]];
export const eq = (a, b) => a[0] === b[0] && a[1] === b[1] && a[2] === b[2];
export const key = (v) => v[0] + ',' + v[1] + ',' + v[2];
export const unkey = (k) => k.split(',').map(Number);

export function dirIndex(v) {
  for (let i = 0; i < 6; i++) if (eq(DIRS[i], v)) return i;
  return -1;
}

export function rotApply(m, v) {
  return [
    m[0] * v[0] + m[3] * v[1] + m[6] * v[2],
    m[1] * v[0] + m[4] * v[1] + m[7] * v[2],
    m[2] * v[0] + m[5] * v[1] + m[8] * v[2],
  ];
}

// a*b (apply b then a)
export function rotMul(a, b) {
  const r = new Array(9);
  for (let c = 0; c < 3; c++) {
    const col = rotApply(a, [b[c * 3], b[c * 3 + 1], b[c * 3 + 2]]);
    r[c * 3] = col[0]; r[c * 3 + 1] = col[1]; r[c * 3 + 2] = col[2];
  }
  return r.map((x) => (x === 0 ? 0 : x)); // no -0
}

export function rotInverse(m) { // orthonormal: transpose
  return [m[0], m[3], m[6], m[1], m[4], m[7], m[2], m[5], m[8]];
}

export function rotEq(a, b) { for (let i = 0; i < 9; i++) if (a[i] !== b[i]) return false; return true; }

export function det(m) {
  return m[0] * (m[4] * m[8] - m[7] * m[5]) - m[3] * (m[1] * m[8] - m[7] * m[2]) + m[6] * (m[1] * m[5] - m[4] * m[2]);
}

// 90 degree turns about world axes
export const ROT_X = [1, 0, 0, 0, 0, 1, 0, -1, 0];
export const ROT_Y = [0, 0, -1, 0, 1, 0, 1, 0, 0];
export const ROT_Z = [0, 1, 0, -1, 0, 0, 0, 0, 1];

// all 24 proper rotations
export const ROTATIONS = (() => {
  const out = [I3];
  const seen = new Set([I3.join()]);
  for (let i = 0; i < out.length; i++) {
    for (const g of [ROT_X, ROT_Y, ROT_Z]) {
      const r = rotMul(g, out[i]);
      if (!seen.has(r.join())) { seen.add(r.join()); out.push(r); }
    }
  }
  return out;
})();

// reflection across the plane normal to axis (0=x,1=y,2=z)
export function mirrorMatrix(axis) {
  const m = [1, 0, 0, 0, 1, 0, 0, 0, 1];
  m[axis * 4] = -1;
  return m;
}

export function clampInt(v) { return Math.round(v); }

// a component's rotation matrix ("rot" is also a scalar angle on some parts)
export function rotOf(c) { return Array.isArray(c.rot) && c.rot.length === 9 ? c.rot : I3; }
