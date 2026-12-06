// Edit operations on a Creation (pure data; the app records history around them).
import { add, sub, key, rotMul, rotApply, mirrorMatrix, rotOf, I3, eq, DIRS } from './geom.js';
import { toWorld } from './grids.js';
import { placedGeometry, LINK_KINDS, LINK_SAVE_KEYS, kindOfNodeType } from './catalog.js';

export function partById(cr, v, id) { return cr.allParts(v).find((c) => c.id === id); }

// world cells a part covers (angled-plate parts: rounded to the nearest world cell)
export function cellsOf(catalog, c) {
  const def = catalog.get(c._did) || catalog.unknown(c._did);
  const cells = placedGeometry(def, c).cells;
  if (!c._grid) return cells;
  return cells.map((p) => toWorld(c._grid, p).map(Math.round));
}

// occupancy of physical cells, optionally ignoring some part ids
export function occupancy(cr, v, catalog, skip) {
  const occ = new Map();
  for (const c of cr.parts(v)) {
    if (skip && skip.has(c.id)) continue;
    const def = catalog.get(c._did); if (!def) continue;
    for (const cell of placedGeometry(def, c).physCells) occ.set(key(cell), c.id);
  }
  return occ;
}

export function fits(catalog, occ, def, comp) {
  for (const cell of placedGeometry(def, comp).physCells) if (occ.has(key(cell))) return false;
  return true;
}

export function addPart(cr, v, did, pos, rot, ext, extra, grid) {
  const c = cr.newComponent(v, did, pos, rot, ext);
  if (extra) for (const [k, val] of Object.entries(extra)) if (!['def', 'id', 'pos', 'rot', 'ext'].includes(k)) c[k] = JSON.parse(JSON.stringify(val));
  if (grid && grid.origin) {
    // angled plate: join the grid for that plane (reuse an existing one, as the game does)
    let g = v.grids.find((x) => x === grid) || v.grids.find((x) => x.origin && x.origin.join() === grid.origin.join() && x.dir.join() === grid.dir.join());
    if (!g) { g = { origin: [...grid.origin], dir: [...grid.dir], components: [] }; v.grids.push(g); }
    g.components.push(c);
    c._grid = g;
  } else cr.mainGrid(v).components.push(c);
  return c;
}

// occupied local cells of the parts in one angled grid
export function gridOccupancy(cr, v, catalog, grid, skip) {
  const occ = new Map();
  const g = v.grids.find((x) => x.origin && grid.origin && x.origin.join() === grid.origin.join() && x.dir.join() === grid.dir.join());
  if (!g) return occ;
  for (const c of g.components) {
    if (skip && skip.has(c.id)) continue;
    const def = catalog.get(c._did); if (!def) continue;
    for (const cell of placedGeometry(def, c).physCells) occ.set(key(cell), c.id);
  }
  return occ;
}

export function removeParts(cr, v, ids) {
  const set = new Set(ids);
  for (const g of v.grids) g.components = g.components.filter((c) => !set.has(c.id));
  for (const sk of LINK_SAVE_KEYS) v[sk] = (v[sk] || []).filter((l) => !set.has(l.p0 && l.p0.comp) && !set.has(l.p1 && l.p1.comp));
}

export function moveParts(cr, v, ids, delta) {
  const set = new Set(ids);
  for (const c of cr.allParts(v)) if (set.has(c.id)) c.pos = add(c.pos || [0, 0, 0], delta);
  for (const sk of LINK_SAVE_KEYS) for (const l of v[sk] || []) {
    if (set.has(l.p0.comp) && set.has(l.p1.comp) && l.points) l.points = l.points.map((p) => add(p, delta));
  }
}

// rotate parts as a group about a pivot cell
export function rotateParts(cr, v, ids, r, pivot) {
  const set = new Set(ids);
  for (const c of cr.allParts(v)) {
    if (!set.has(c.id)) continue;
    c.pos = add(rotApply(r, sub(c.pos || [0, 0, 0], pivot)), pivot);
    const nr = rotMul(r, rotOf(c));
    if (nr.join() === I3.join()) delete c.rot; else c.rot = nr;
  }
  for (const sk of LINK_SAVE_KEYS) for (const l of v[sk] || []) {
    if (set.has(l.p0.comp) && set.has(l.p1.comp) && l.points) l.points = l.points.map((p) => add(rotApply(r, sub(p, pivot)), pivot));
  }
}

export function groupCenter(catalog, parts) {
  const lo = [1e9, 1e9, 1e9], hi = [-1e9, -1e9, -1e9];
  for (const c of parts) for (const cell of cellsOf(catalog, c)) for (let a = 0; a < 3; a++) { lo[a] = Math.min(lo[a], cell[a]); hi[a] = Math.max(hi[a], cell[a]); }
  return lo.map((x, a) => Math.round((x + hi[a]) / 2));
}

// mirror partner ids: AVO headers have hand-made mirrored twins (_m)
export function mirrorId(catalog, did) {
  if (did.endsWith('_m') && catalog.has(did.slice(0, -2))) return did.slice(0, -2);
  if (catalog.has(did + '_m')) return did + '_m';
  for (const [a, b] of [['_left', '_right'], ['_l', '_r'], ['left_', 'right_']]) {
    if (did.includes(a) && catalog.has(did.replace(a, b))) return did.replace(a, b);
    if (did.includes(b) && catalog.has(did.replace(b, a))) return did.replace(b, a);
  }
  return did;
}

const reflectCell = (c, axis, plane2) => { const r = [...c]; r[axis] = plane2 - c[axis]; return r; };

// where a part lands when mirrored across the plane coordinate plane2/2 on axis
export function mirroredComponent(catalog, c, axis, plane2) {
  const M = mirrorMatrix(axis);
  const did = mirrorId(catalog, c._did);
  const def = catalog.get(did) || catalog.unknown(did);
  // conjugate rotation keeps it a proper rotation: R' = M R M
  const rot = rotMul(rotMul(M, rotOf(c)), M);
  const want = cellsOf(catalog, c).map((cell) => reflectCell(cell, axis, plane2));
  const probe = { _did: did, pos: reflectCell(c.pos || [0, 0, 0], axis, plane2), rot, ext: c.ext };
  const got = placedGeometry(def, probe).cells;
  // line the bounding boxes up (parts are not symmetric about their own origin)
  const bb = (cells) => { const lo = [1e9, 1e9, 1e9]; for (const x of cells) for (let a = 0; a < 3; a++) lo[a] = Math.min(lo[a], x[a]); return lo; };
  const shift = sub(bb(want), bb(got));
  probe.pos = add(probe.pos, shift);
  return { did, pos: probe.pos, rot, ext: c.ext ? [...c.ext] : undefined, same: eq(probe.pos, c.pos || [0, 0, 0]) && rot.join() === rotOf(c).join() && did === c._did };
}

export function copyExtras(c) {
  const out = {};
  for (const [k, v] of Object.entries(c)) if (!['def', 'id', 'pos', 'rot', 'ext'].includes(k) || (k === 'rot' && !Array.isArray(v))) out[k] = JSON.parse(JSON.stringify(v));
  return out;
}

// duplicate parts (and links among them) with a transform; returns new ids map old->new
export function duplicateParts(cr, v, catalog, ids, xf) {
  const set = new Set(ids), map = new Map();
  for (const c of cr.parts(v).filter((x) => set.has(x.id))) {
    const t = xf(c);
    const n = addPart(cr, v, t.did || c._did, t.pos, t.rot || rotOf(c), t.ext || c.ext, copyExtras(c));
    if (n.user_defined_alias && t.alias !== false) n.user_defined_alias = uniqueAlias(cr, v, n.user_defined_alias, n.id);
    map.set(c.id, n.id);
  }
  for (const sk of LINK_SAVE_KEYS) {
    const extra = [];
    for (const l of v[sk] || []) {
      if (map.has(l.p0.comp) && map.has(l.p1.comp)) {
        const nl = JSON.parse(JSON.stringify(l));
        nl.p0.comp = map.get(l.p0.comp); nl.p1.comp = map.get(l.p1.comp);
        if (nl.points && xf.point) nl.points = nl.points.map(xf.point);
        extra.push(nl);
      }
    }
    v[sk].push(...extra);
  }
  return map;
}

export function uniqueAlias(cr, v, base, selfId) {
  const used = new Set(cr.parts(v).filter((c) => c.id !== selfId).map((c) => c.user_defined_alias).filter(Boolean));
  if (!used.has(base)) return base;
  const m = base.match(/^(.*?)(\d+)$/);
  const stem = m ? m[1] : base + '_';
  for (let i = m ? +m[2] + 1 : 2; ; i++) if (!used.has(stem + i)) return stem + i;
}

// ---------- frame
export function nodeAt(v, pos) { return v.nodes.find((n) => eq(n.pos, pos)); }
export function ensureNode(cr, v, pos) {
  let n = nodeAt(v, pos);
  if (!n) { n = { id: cr.nextNodeId(v), pos: [...pos] }; v.nodes.push(n); }
  return n;
}
export function hasEdge(v, a, b) { return v.edges.some((e) => (e.n0 === a && e.n1 === b) || (e.n0 === b && e.n1 === a)); }
export function addEdge(cr, v, pa, pb, col) {
  if (eq(pa, pb)) return null;
  const a = ensureNode(cr, v, pa), b = ensureNode(cr, v, pb);
  if (hasEdge(v, a.id, b.id)) return null;
  const e = { n0: a.id, n1: b.id };
  if (col !== undefined && col !== null) e.col = col;
  v.edges.push(e);
  return e;
}
export function removeNodes(v, ids) {
  const set = new Set(ids);
  v.nodes = v.nodes.filter((n) => !set.has(n.id));
  v.edges = v.edges.filter((e) => !set.has(e.n0) && !set.has(e.n1));
  const goneP = new Set(v.plates.filter((p) => p.nodes.some((n) => set.has(n))).map((p) => p.id));
  v.plates = v.plates.filter((p) => !goneP.has(p.id));
  v.plate_paint = (v.plate_paint || []).filter((pp) => !goneP.has(pp.plate_id));
}
export function removeEdge(v, a, b) {
  v.edges = v.edges.filter((e) => !((e.n0 === a && e.n1 === b) || (e.n0 === b && e.n1 === a)));
  const goneP = new Set(v.plates.filter((p) => p.nodes.some((n, i) => { const m = p.nodes[(i + 1) % p.nodes.length]; return (n === a && m === b) || (n === b && m === a); })).map((p) => p.id));
  v.plates = v.plates.filter((p) => !goneP.has(p.id));
  // drop corners left with no struts
  const used = new Set(v.edges.flatMap((e) => [e.n0, e.n1]));
  v.nodes = v.nodes.filter((n) => used.has(n.id) || v.plates.some((p) => p.nodes.includes(n.id)));
}
export function removePlate(v, id) {
  v.plates = v.plates.filter((p) => p.id !== id);
  v.plate_paint = (v.plate_paint || []).filter((pp) => pp.plate_id !== id);
}
export function addPlate(cr, v, nodeIds, type, col) {
  for (let i = 0; i < nodeIds.length; i++) {
    const a = nodeIds[i], b = nodeIds[(i + 1) % nodeIds.length];
    if (!hasEdge(v, a, b)) { const e = { n0: a, n1: b }; if (col !== undefined) e.col = col; v.edges.push(e); }
  }
  const p = { id: cr.nextPlateId(v), nodes: [...nodeIds], glass_impacts: [] };
  if (col !== undefined && col !== null) { p.col_front = col; p.col_back = col; }
  if (type && type !== 'basic') p.type = type;
  v.plates.push(p);
  return p;
}

// ---------- links
export function linkKindBetween(na, nb) {
  const ka = kindOfNodeType(na.type), kb = kindOfNodeType(nb.type);
  return ka && ka === kb ? ka : null;
}
export function addLink(v, kind, a, b, points, color) {
  const info = LINK_KINDS[kind];
  // mechanical links run output -> input
  let p0 = { comp: a.comp }, p1 = { comp: b.comp };
  if (a.idx) p0.pos = a.idx;
  if (b.idx) p1.pos = b.idx;
  if (kind === 'mechanical' && a.type === 'mechanical_in' && b.type === 'mechanical_out') [p0, p1] = [p1, p0];
  const l = kind === 'belt' ? { p0, p1 } : { p0, p1, points: (points || []).map((p) => [...p]), color: color ?? info.color };
  v[info.save].push(l);
  return l;
}
export function findLinks(v, comp, idx) {
  const out = [];
  for (const sk of LINK_SAVE_KEYS) (v[sk] || []).forEach((l, i) => {
    if ((l.p0.comp === comp && (l.p0.pos || 0) === idx) || (l.p1.comp === comp && (l.p1.pos || 0) === idx)) out.push({ save: sk, index: i });
  });
  return out;
}
export function removeLink(v, save, index) { v[save].splice(index, 1); }

export { DIRS };
