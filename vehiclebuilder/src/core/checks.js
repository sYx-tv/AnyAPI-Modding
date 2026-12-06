// Build checks: everything the editor can tell is wrong or unfinished.
// Each finding: { level: 'error'|'warning'|'info', code, msg, comps: [ids], nodes: [ids] }
import { DIRS, key, add, sub, det, rotOf } from './geom.js';
import { placedGeometry, kindOfNodeType, kindOfSaveKey, LINK_KINDS } from './catalog.js';

const ENGINE_NEEDS = [
  ['air_manifold', 1, 'an air manifold'], ['fuel_manifold', 1, 'a fuel manifold'],
  ['oil_manifold', 2, 'two oil manifolds (in and out)'], ['coolant_manifold', 2, 'two coolant manifolds (in and out)'],
  ['exhaust_manifold', 1, 'an exhaust manifold'],
];
const POWERED_CLASSES = new Set(['microcontroller', 'motor', 'light_spot', 'light_omni', 'light_rotate', 'seven_segment', 'indicator', 'radiator_fan', 'speaker', 'electric_relay', 'liquid_pump', 'gas_pump_centrifugal', 'horn', 'horn_klaxon', 'antenna', 'radio']);
const DRIVETRAIN = new Set(['gearbox', 'drive_shaft', 'differential_gearbox', 'clutch', 'torque_clutch', 'gearbox_torque']);
const MAX_SAFE_PLATE_SIDES = 6000;

export function rasterLine(a, b) {
  const d = sub(b, a), n = Math.max(Math.abs(d[0]), Math.abs(d[1]), Math.abs(d[2]));
  const out = [];
  for (let i = 0; i <= n; i++) { const t = n ? i / n : 0; out.push([Math.round(a[0] + d[0] * t), Math.round(a[1] + d[1] * t), Math.round(a[2] + d[2] * t)]); }
  return out;
}

export function frameCells(v) {
  const N = new Map(v.nodes.map((n) => [n.id, n.pos]));
  const cells = new Set();
  for (const n of v.nodes) cells.add(key(n.pos));
  for (const e of v.edges) { const a = N.get(e.n0), b = N.get(e.n1); if (a && b) for (const c of rasterLine(a, b)) cells.add(key(c)); }
  for (const p of v.plates) {
    const pts = p.nodes.map((id) => N.get(id)).filter(Boolean);
    for (let i = 1; i + 1 < pts.length; i++) {
      const A = pts[0], B = pts[i], C = pts[i + 1];
      const n = Math.max(1, Math.ceil(Math.max(...sub(B, A).map(Math.abs), ...sub(C, A).map(Math.abs)) * 2));
      for (let u = 0; u <= n; u++) for (let w = 0; w <= n - u; w++) {
        const s = u / n, t = w / n;
        cells.add(key([0, 1, 2].map((k) => Math.round(A[k] + (B[k] - A[k]) * s + (C[k] - A[k]) * t))));
      }
    }
  }
  return cells;
}

function cross(a, b) { return [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]]; }
function dot(a, b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

export function plateProblem(v, plate, edgeSet, N) {
  const pts = plate.nodes.map((id) => N.get(id));
  if (pts.length < 3) return 'needs at least 3 corners';
  if (pts.some((p) => !p)) return 'uses a corner that does not exist';
  for (let i = 0; i < pts.length; i++) {
    const a = plate.nodes[i], b = plate.nodes[(i + 1) % pts.length];
    if (!edgeSet.has(a < b ? a + ':' + b : b + ':' + a)) return 'has a side with no strut under it';
  }
  let nrm = null;
  for (let i = 0; i < pts.length && !nrm; i++) {
    const c = cross(sub(pts[(i + 1) % pts.length], pts[i]), sub(pts[(i + 2) % pts.length], pts[(i + 1) % pts.length]));
    if (dot(c, c) > 0) nrm = c;
  }
  if (!nrm) return 'is flat as a line (corners in a row)';
  for (const p of pts) if (dot(nrm, sub(p, pts[0])) !== 0) return 'BENT';
  let sign = 0;
  for (let i = 0; i < pts.length; i++) {
    const c = dot(cross(sub(pts[(i + 1) % pts.length], pts[i]), sub(pts[(i + 2) % pts.length], pts[(i + 1) % pts.length])), nrm);
    if (c === 0) continue;
    const s = Math.sign(c);
    if (sign && s !== sign) return 'is not convex (bends inwards)';
    sign = s;
  }
  return null;
}

export function runChecks(creation, catalog, vi = 0) {
  const out = [];
  const v = creation.vehicles[vi];
  if (!v) return out;
  const parts = creation.parts(v);
  const push = (level, code, msg, comps = [], nodes = []) => out.push({ level, code, msg, comps, nodes });

  // ---- frame
  const N = new Map(), edgeSet = new Set(), nodeUse = new Map();
  for (const n of v.nodes) { if (N.has(n.id)) push('error', 'dup-node', `Two strut corners share id ${n.id}.`, [], [n.id]); N.set(n.id, n.pos); }
  const segs = [];
  for (const e of v.edges) {
    if (!N.has(e.n0) || !N.has(e.n1)) { push('error', 'edge-missing-node', 'A strut ends at a corner that does not exist.', [], [e.n0, e.n1]); continue; }
    if (e.n0 === e.n1) { push('error', 'edge-zero', 'A strut starts and ends at the same corner.', [], [e.n0]); continue; }
    const k = e.n0 < e.n1 ? e.n0 + ':' + e.n1 : e.n1 + ':' + e.n0;
    if (edgeSet.has(k)) push('warning', 'edge-dup', 'Two struts lie on top of each other.', [], [e.n0, e.n1]);
    edgeSet.add(k);
    nodeUse.set(e.n0, (nodeUse.get(e.n0) || 0) + 1); nodeUse.set(e.n1, (nodeUse.get(e.n1) || 0) + 1);
    segs.push([N.get(e.n0), N.get(e.n1), e]);
  }
  // collinear overlapping struts (the game refuses them)
  const byDir = new Map();
  for (const s of segs) {
    const d = sub(s[1], s[0]); const g = gcd3(d); const u = d.map((x) => x / g);
    const sgn = (u[0] || u[1] || u[2]) < 0 ? -1 : 1; const du = u.map((x) => x * sgn);
    const lineKey = du.join(',') + '|' + key(lineAnchor(s[0], du));
    if (!byDir.has(lineKey)) byDir.set(lineKey, []);
    const t0 = dot(s[0], du), t1 = dot(s[1], du);
    byDir.get(lineKey).push([Math.min(t0, t1), Math.max(t0, t1), s[2]]);
  }
  for (const list of byDir.values()) {
    if (list.length < 2) continue;
    list.sort((a, b) => a[0] - b[0]);
    for (let i = 1; i < list.length; i++) if (list[i][0] < list[i - 1][1]) push('warning', 'edge-overlap', 'Two struts overlap on the same line. Wasted weight, and the editor in game may refuse it.', [], [list[i][2].n0, list[i][2].n1]);
  }
  for (const n of v.nodes) if (!nodeUse.get(n.id)) push('info', 'node-alone', 'A strut corner has no struts on it.', [], [n.id]);
  let plateSides = 0;
  for (const p of v.plates) {
    plateSides += p.nodes.length;
    const why = plateProblem(v, p, edgeSet, N);
    if (why === 'BENT') push('warning', 'plate-bent', 'A plate is bent (its corners are not on one flat plane). The game may draw it oddly.', [], p.nodes);
    else if (why) push('error', 'plate-bad', `A plate ${why}.`, [], p.nodes);
  }
  if (plateSides > MAX_SAFE_PLATE_SIDES) push('warning', 'plates-heavy', `${v.plates.length} plates (${plateSides} sides): the game loads plates slowly; merge small plates into bigger ones.`);

  // ---- parts
  const geo = new Map(), occ = new Map(), byId = new Map(), cellOwner = new Map();
  for (const g of v.grids) if (g.origin) for (const c of g.components) byId.set(c.id, c);
  for (const c of parts) {
    if (byId.has(c.id)) push('error', 'dup-id', `Two parts share id ${c.id}.`, [c.id]);
    byId.set(c.id, c);
    const def = catalog.get(c._did);
    if (!def || def.missing) { push('error', 'missing-def', `"${c._did}" is not installed (its mod is missing or turned off). It will be dropped in game.`, [c.id]); continue; }
    const g = placedGeometry(def, c); geo.set(c.id, { c, def, g });
    for (const cell of g.cells) cellOwner.set(key(cell), c.id);
    const rot = rotOf(c);
    if (det(rot) < 0) push('error', 'mirror-rot', `${def.name} is mirrored inside out (a reflected rotation).`, [c.id]);
    const ext = c.ext || [0, 0, 0];
    for (let a = 0; a < 3; a++) {
      if (!ext[a]) continue;
      const m = def.modes[a];
      if (m !== 'stretch' && m !== 'tile') push('error', 'ext-axis', `${def.name} can't be stretched along ${'XYZ'[a]}.`, [c.id]);
      else if (def.extMax && ext[a] > def.extMax[a]) push('error', 'ext-max', `${def.name} is longer than the game allows (${'XYZ'[a]} ${ext[a]} > ${def.extMax[a]}).`, [c.id]);
      else if (m === 'tile' && def.interval[a] > 1 && ext[a] % def.interval[a]) push('warning', 'ext-step', `${def.name} length should be in steps of ${def.interval[a]}.`, [c.id]);
      if (ext[a] < 0) push('error', 'ext-neg', `${def.name} has a negative length.`, [c.id]);
    }
    for (const cell of g.physCells) {
      const k = key(cell), o = occ.get(k);
      if (o !== undefined && o !== c.id) push('error', 'overlap', `${def.name} overlaps ${geo.get(o).def.name}.`, [c.id, o]);
      occ.set(k, c.id);
    }
  }
  // parts on angled plates: checked inside their own plate grid
  for (const gr of v.grids) {
    if (!gr.origin) continue;
    const gocc = new Map(), gname = new Map();
    for (const c of gr.components) {
      const def = catalog.get(c._did);
      if (!def || def.missing) { push('error', 'missing-def', `"${c._did}" is not installed (its mod is missing or turned off). It will be dropped in game.`, [c.id]); continue; }
      gname.set(c.id, def.name);
      if (det(rotOf(c)) < 0) push('error', 'mirror-rot', `${def.name} is mirrored inside out (a reflected rotation).`, [c.id]);
      for (const cell of placedGeometry(def, c).physCells) {
        const k = key(cell), o = gocc.get(k);
        if (o !== undefined && o !== c.id) push('error', 'overlap', `${def.name} overlaps ${gname.get(o)} on an angled plate.`, [c.id, o]);
        gocc.set(k, c.id);
      }
    }
  }
  dedupe(out, 'overlap');

  // ---- faces: attachment, port mating, torque
  const faces = new Map();
  for (const { c, g } of geo.values()) for (const s of g.surfaces) for (const cell of s.cells) {
    const k = key(cell) + '|' + s.dirw;
    if (!faces.has(k)) faces.set(k, []);
    faces.get(k).push({ c, s });
  }
  const frame = frameCells(v);
  const adj = new Map([...geo.keys()].map((id) => [id, new Set()]));
  const anchored = new Set(), mates = new Map([...geo.keys()].map((id) => [id, []]));
  for (const [k, list] of faces) {
    const [ck, dw] = k.split('|'); const cell = ck.split(',').map(Number); const d = +dw;
    const c2 = add(cell, DIRS[d]);
    const other = faces.get(key(c2) + '|' + (d ^ 1)) || [];
    for (const a of list) {
      if (frame.has(key(c2))) anchored.add(a.c.id);
      for (const b of other) {
        if (b.c.id === a.c.id) continue;
        adj.get(a.c.id).add(b.c.id);
        mates.get(a.c.id).push({ mine: a.s, other: b.s, comp: b.c });
      }
    }
  }
  // touching: any part cell next to the frame or to another part's cell
  {
    const touch = new Map([...geo.keys()].map((id) => [id, new Set()]));
    const held = new Set();
    for (const { c, g } of geo.values()) for (const cell of g.cells) for (const d of DIRS) {
      const k = key(add(cell, d));
      if (frame.has(k)) held.add(c.id);
      const o = cellOwner.get(k);
      if (o !== undefined && o !== c.id) touch.get(c.id).add(o);
    }
    for (const id of anchored) held.add(id);
    if (frame.size) {
      const seen = new Set(held), stack = [...held];
      while (stack.length) { const x = stack.pop(); for (const y of touch.get(x) || []) if (!seen.has(y)) { seen.add(y); stack.push(y); } }
      for (const { c, def } of geo.values()) if (!seen.has(c.id)) push('info', 'loose', `${def.name} isn't touching the frame or a part that is. Check it's held on.`, [c.id]);
    } else if (geo.size) push('info', 'no-frame', 'This build has no struts. Parts need a frame to hold on to.');
  }

  for (const { c, def, g } of geo.values()) {
    const m = mates.get(c.id);
    if (def.cls === 'engine') {
      const have = new Map();
      for (const x of m) { const od = catalog.get(x.comp._did); if (od) have.set(od.cls, new Set([...(have.get(od.cls) || []), x.comp.id])); }
      const torque = m.some((x) => x.mine.type.startsWith('torque_engine') && x.other.type.startsWith('torque_engine'));
      const missing = ENGINE_NEEDS.filter(([cls, n]) => ((have.get(cls) || new Set()).size + (cls === 'exhaust_manifold' ? [...have.keys()].filter((k) => k.startsWith('exhaust') || k.startsWith('header')).length : 0)) < n).map((x) => x[2]);
      if (missing.length) push('warning', 'engine-ports', `${def.name} is missing ${missing.join(', ')}.`, [c.id]);
      if (!torque) push('warning', 'engine-torque', `${def.name} has nothing on its crank (fit an engine wheel or gearbox).`, [c.id]);
    }
    if (DRIVETRAIN.has(def.cls)) {
      const free = g.surfaces.filter((s) => s.type.startsWith('torque') && !m.some((x) => x.mine === s && x.other.type.startsWith('torque')));
      if (free.length) push('info', 'torque-open', `${def.name} has ${free.length === 1 ? 'a shaft end' : free.length + ' shaft ends'} with nothing on it.`, [c.id]);
    }
    const male = g.surfaces.filter((s) => s.type === 'port' && s.gender === 1);
    if (/manifold/.test(def.cls) && male.length && !male.some((s) => m.some((x) => x.mine === s && x.other.type === 'port' && x.other.gender === 2)))
      push('warning', 'port-unfitted', `${def.name} isn't fitted to a port face.`, [c.id]);
  }

  // ---- links
  const nodeLinks = new Map();
  for (const sk of Object.values(LINK_KINDS).map((k) => k.save)) {
    const kind = kindOfSaveKey(sk);
    const seenLinks = new Set();
    for (const l of v[sk] || []) {
      const ends = [l.p0, l.p1].map((p) => {
        const gg = geo.get(p && p.comp);
        if (!gg) return { bad: !byId.has(p && p.comp) ? 'missing' : 'unknown' };
        const n = gg.g.logic[p.pos || 0];
        return { gg, n };
      });
      const label = LINK_KINDS[kind].label.toLowerCase();
      const comps = [l.p0 && l.p0.comp, l.p1 && l.p1.comp].filter((x) => x !== undefined);
      if (ends.some((e) => e.bad === 'missing')) { push('error', 'link-dangling', `A ${label} link goes to a part that isn't there.`, comps); continue; }
      if (ends.some((e) => e.bad)) continue; // part of a missing mod: reported above
      for (const e of ends) {
        if (!e.n) push('error', 'link-node', `A ${label} link uses a connection ${e.gg.def.name} doesn't have.`, comps);
        else if (kindOfNodeType(e.n.type) !== kind) push('error', 'link-type', `A ${label} link is plugged into ${e.gg.def.name}'s ${e.n.type.replace('_', ' ')} connection.`, comps);
        else { const nk = e.gg.c.id + ':' + e.n.idx; nodeLinks.set(nk, (nodeLinks.get(nk) || 0) + 1); }
      }
      if (ends[0].n && ends[1].n) {
        if (kind === 'mechanical') {
          const t = [ends[0].n.type, ends[1].n.type].sort().join();
          if (t !== 'mechanical_in,mechanical_out') push('warning', 'link-dir', `A mechanical link joins two ${ends[0].n.type === 'mechanical_in' ? 'inputs' : 'outputs'}; it needs one output and one input.`, comps);
        }
        if (kind === 'belt' && ends[0].n.type !== ends[1].n.type) push('warning', 'belt-width', 'A belt joins wheels of different belt widths.', comps);
        if (comps[0] === comps[1] && (l.p0.pos || 0) === (l.p1.pos || 0)) push('error', 'link-self', `A ${label} link starts and ends at the same connection.`, comps);
      }
      const lk = sk + [l.p0.comp, l.p0.pos || 0, l.p1.comp, l.p1.pos || 0].join(':');
      if (seenLinks.has(lk)) push('warning', 'link-dup', `Two identical ${label} links.`, comps);
      seenLinks.add(lk);
    }
  }
  for (const { c, def, g } of geo.values()) {
    for (const n of g.logic) {
      const kind = kindOfNodeType(n.type);
      if (!kind || kind === 'mechanical' || kind === 'belt') continue;
      if (nodeLinks.get(c.id + ':' + n.idx)) continue;
      if (/fill_port/.test(def.cls + ' ' + def.id)) continue; // filled by hand in game
      const portish = /port|bracket|interface|manifold|valve|junction|vent|pipe/.test(def.cls + ' ' + def.id);
      const what = kind === 'electric' ? 'wire' : kind === 'data' ? 'data wire' : 'pipe';
      push(portish ? 'warning' : 'info', 'node-open', `${def.name}${n.id ? ' (' + n.id + ')' : ''} has no ${what} connected.`, [c.id]);
    }
  }

  // ---- power
  const classes = new Set([...geo.values()].map((x) => x.def.cls));
  const needPower = [...geo.values()].filter((x) => POWERED_CLASSES.has(x.def.cls));
  if (needPower.length && !classes.has('battery') && ![...geo.values()].some((x) => /battery/.test(x.def.id))) push('info', 'no-battery', `No battery: ${needPower.length} part(s) need power (${[...new Set(needPower.map((x) => x.def.name))].slice(0, 3).join(', ')}...).`, needPower.map((x) => x.c.id));
  for (const { c, def } of geo.values()) if (def.cls === 'microcontroller' && !(c.script || '').trim()) push('info', 'mc-empty', 'A microcontroller has no program yet.', [c.id]);

  const order = { error: 0, warning: 1, info: 2 };
  out.sort((a, b) => order[a.level] - order[b.level]);
  return out;
}

function dedupe(out, code) {
  const seen = new Set();
  for (let i = out.length - 1; i >= 0; i--) {
    if (out[i].code !== code) continue;
    const k = [...out[i].comps].sort().join();
    if (seen.has(k)) out.splice(i, 1); else seen.add(k);
  }
}
function gcd(a, b) { a = Math.abs(a); b = Math.abs(b); while (b) [a, b] = [b, a % b]; return a; }
function gcd3(d) { return gcd(gcd(d[0], d[1]), d[2]) || 1; }
function lineAnchor(p, u) {
  // canonical point of the line through p with direction u: remove the component along u (integer-safe)
  const uu = dot(u, u), t = dot(p, u);
  return p.map((x, i) => x * uu - t * u[i]);
}
