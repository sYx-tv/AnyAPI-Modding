// Part catalog: every part definition (stock from the game's install, plus
// modded ones), and the grid geometry of a part at a given stretch (ext).
import { DIRS, key, rotApply, add, dirIndex, I3, rotOf } from './geom.js';

export const LINK_KINDS = {
  mechanical: { save: 'mechanical_links', label: 'Mechanical', nodeTypes: ['mechanical_out', 'mechanical_in'], color: 49 },
  electric: { save: 'electric_links', label: 'Electric', nodeTypes: ['electric'], color: 34 },
  data: { save: 'data_links', label: 'Data', nodeTypes: ['data'], color: 74 },
  liquid: { save: 'liquid_links', label: 'Liquid', nodeTypes: ['liquid'], color: 52 },
  gas: { save: 'gas_links', label: 'Gas', nodeTypes: ['gas'], color: 81 },
  belt: { save: 'belt_links', label: 'Belt', nodeTypes: ['belt', 'belt_track', 'belt_track_narrow', 'belt_track_wide'], color: null },
};
export const LINK_SAVE_KEYS = Object.values(LINK_KINDS).map((k) => k.save);
export function kindOfNodeType(t) {
  for (const [k, v] of Object.entries(LINK_KINDS)) if (v.nodeTypes.includes(t)) return k;
  return null;
}
export function kindOfSaveKey(s) {
  for (const [k, v] of Object.entries(LINK_KINDS)) if (v.save === s) return k;
  return null;
}

export const CATEGORY_LABELS = {
  engine: 'Engines', torque: 'Drivetrain', wheel: 'Wheels', mechanical: 'Mechanical', control: 'Controls',
  interface: 'Interface', electric: 'Electric', data: 'Data & Logic', sensor: 'Sensors', liquid: 'Liquid',
  gas: 'Gas & Air', connector: 'Connectors', hydraulic: 'Hydraulics', light: 'Lights', sound: 'Sound',
  radio: 'Radio', aircraft: 'Aircraft', weapon: 'Weapons', storage: 'Storage', furniture: 'Furniture',
  building: 'Building', miscellaneous: 'Misc',
};

function surfAxes(d) { return [[2, 1], [2, 1], [0, 2], [0, 2], [0, 1], [0, 1]][d]; }

export class PartDef {
  constructor(raw, source) {
    this.raw = raw;
    this.id = raw.id;
    this.name = raw.name || raw.id;
    this.description = raw.description || '';
    this.category = raw.category || 'miscellaneous';
    this.cls = raw.class || '';
    this.source = source || 'Anymaker';
    this.tier = raw.tech_tier ?? null;
    this.modes = [raw.mode_x || 'none', raw.mode_y || 'none', raw.mode_z || 'none'];
    this.interval = raw.interval || [1, 1, 1];
    this.hasCS = Array.isArray(raw.center_stretch);
    this.cs = raw.center_stretch || [0, 0, 0];
    this.extMax = raw.ext_max || null;
    this.stretchable = this.modes.some((m) => m === 'stretch' || m === 'tile');
    this.orientations = raw.constraint_orientations || [];
    this.isBuilding = !!(raw.is_building_component || raw.is_building_furniture);
    this.logic = (raw.logic_nodes || []).map((n, i) => ({
      idx: i, id: n.id || '', type: n.type || 'mechanical_out', pos: n.pos || [0, 0, 0], dir: n.direction || 0,
    }));
    this.dataDescriptors = raw.data_descriptors || [];
    this._cache = new Map();
  }

  // the name a microcontroller uses for an unnamed part: every non-letter becomes _ (from saves: "7 Segment LCD Display" -> __Segment_LCD_Display)
  get defaultAlias() { return this.name.replace(/[^A-Za-z_]/g, '_'); }

  searchText() {
    return (this.name + ' ' + this.id + ' ' + this.category + ' ' + this.cls + ' ' + this.source + ' ' + this.description).toLowerCase();
  }

  // coordinates of a local point after stretching
  _shiftPoint(p, ext) {
    const q = [...p];
    for (let a = 0; a < 3; a++) {
      if (!ext[a]) continue;
      if (this.modes[a] === 'stretch' && p[a] > this.cs[a]) q[a] += ext[a];
    }
    return q;
  }

  geometry(ext) {
    ext = ext || [0, 0, 0];
    const k = ext.join(',');
    if (this._cache.has(k)) return this._cache.get(k);
    const g = { cells: this._cells(ext, false), physCells: this._cells(ext, true), surfaces: this._surfaces(ext), logic: this._logic(ext) };
    // local bounds
    let lo = [1e9, 1e9, 1e9], hi = [-1e9, -1e9, -1e9];
    for (const c of g.cells) for (let a = 0; a < 3; a++) { lo[a] = Math.min(lo[a], c[a]); hi[a] = Math.max(hi[a], c[a]); }
    if (!g.cells.length) { lo = [0, 0, 0]; hi = [0, 0, 0]; }
    g.lo = lo; g.hi = hi;
    this._cache.set(k, g);
    return g;
  }

  _cells(ext, physOnly) {
    const out = new Map();
    const zones = this.raw.zones && this.raw.zones.length ? this.raw.zones : [{}];
    for (const z of zones) {
      if (physOnly && z.is_physics === false) continue;
      const lo = [...(z.bounds_min || [0, 0, 0])], hi = [...(z.bounds_max || [0, 0, 0])];
      for (let a = 0; a < 3; a++) {
        if (!ext[a]) continue;
        if (this.modes[a] === 'stretch') {
          if (lo[a] === hi[a] && hi[a] === this.cs[a]) hi[a] += ext[a];
          else { if (lo[a] > this.cs[a]) lo[a] += ext[a]; if (hi[a] > this.cs[a]) hi[a] += ext[a]; }
        } else if (this.modes[a] === 'tile') hi[a] += ext[a];
      }
      for (let x = lo[0]; x <= hi[0]; x++) for (let y = lo[1]; y <= hi[1]; y++) for (let w = lo[2]; w <= hi[2]; w++) out.set(key([x, y, w]), [x, y, w]);
    }
    return [...out.values()];
  }

  _surfaces(ext) {
    const out = [];
    (this.raw.surfaces || []).forEach((s, idx) => {
      const d = s.dir || 0, na = d >> 1, ax = surfAxes(d);
      const size = s.size || [1, 1];
      let rects = [{ lo: [...(s.pos || [0, 0, 0])], hi: [...(s.pos || [0, 0, 0])] }];
      rects[0].hi[ax[0]] += size[0] - 1; rects[0].hi[ax[1]] += size[1] - 1;
      for (let a = 0; a < 3; a++) {
        if (!ext[a]) continue;
        const cs = this.cs[a];
        if (this.modes[a] === 'stretch') {
          for (const r of rects) {
            if (a === na) {
              if (r.lo[a] > cs || (!this.hasCS && r.lo[a] === cs && (d & 1))) { r.lo[a] += ext[a]; r.hi[a] += ext[a]; }
            } else if (r.lo[a] === r.hi[a] && r.lo[a] === cs && !this.hasCS) r.hi[a] += ext[a];
            else { if (r.lo[a] > cs) r.lo[a] += ext[a]; if (r.hi[a] > cs) r.hi[a] += ext[a]; }
          }
        } else if (this.modes[a] === 'tile') {
          const iv = this.interval[a] || 1, n = Math.floor(ext[a] / iv);
          if (a === na) { if (d & 1) for (const r of rects) { r.lo[a] += n * iv; r.hi[a] += n * iv; } }
          else {
            const nr = [];
            for (let i = 0; i <= n; i++) for (const r of rects) { const c = { lo: [...r.lo], hi: [...r.hi] }; c.lo[a] += i * iv; c.hi[a] += i * iv; nr.push(c); }
            rects = nr;
          }
        }
      }
      const cells = [];
      for (const r of rects) for (let x = r.lo[0]; x <= r.hi[0]; x++) for (let y = r.lo[1]; y <= r.hi[1]; y++) for (let w = r.lo[2]; w <= r.hi[2]; w++) cells.push([x, y, w]);
      out.push({ idx, cells, dir: d, type: s.type || '', gender: s.gender || 0, id: s.id || '' });
    });
    return out;
  }

  _logic(ext) {
    return this.logic.map((n) => ({ ...n, pos: this._shiftPoint(n.pos, ext) }));
  }

  allowsRotation(rot) {
    if (!this.orientations.length) return true;
    return this.orientations.some((o) => o.every((v, i) => v === rot[i]));
  }

  defaultRotation() { return this.orientations.length ? this.orientations[0] : I3; }
}

export class Catalog {
  constructor() { this.defs = new Map(); this.sources = new Map(); }

  addAll(list, source) {
    let n = 0;
    for (const raw of list) {
      if (!raw || !raw.id) continue;
      this.defs.set(raw.id, new PartDef(raw, source));
      n++;
    }
    this.sources.set(source, n);
    return n;
  }

  get(id) { return this.defs.get(id); }
  has(id) { return this.defs.has(id); }
  all() { return [...this.defs.values()]; }

  // a stand-in for parts the catalog does not know (a mod not installed)
  unknown(id) {
    if (!this.defs.has(id)) {
      const d = new PartDef({ id, name: id + ' (missing part)', category: 'miscellaneous', zones: [{}], surfaces: [], logic_nodes: [] }, 'Missing');
      d.missing = true;
      this.defs.set(id, d);
    }
    return this.defs.get(id);
  }
}

// world-space geometry of a placed part
export function placedGeometry(def, comp) {
  const g = def.geometry(comp.ext);
  const rot = rotOf(comp), pos = comp.pos || [0, 0, 0];
  const tw = (v) => add(rotApply(rot, v), pos);
  return {
    cells: g.cells.map(tw),
    physCells: g.physCells.map(tw),
    surfaces: g.surfaces.map((s) => ({ ...s, cells: s.cells.map(tw), dirw: dirIndex(rotApply(rot, DIRS[s.dir])) })),
    logic: g.logic.map((n) => ({ ...n, posw: tw(n.pos), dirw: dirIndex(rotApply(rot, DIRS[n.dir])) })),
  };
}
