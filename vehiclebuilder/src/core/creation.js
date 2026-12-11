// A creation (the game's .data + .meta pair) held as the save JSON itself, so
// every key the editor does not understand is written back unchanged.
import { LINK_SAVE_KEYS } from './catalog.js';
import { GRID, I3 } from './geom.js';

const DEFAULT_COLORS = () => [79, 79, 79, 79, 79, 79, 79, 79, 79, 79];

export function emptyVehicle(id = 1) {
  return {
    id, transform: { m: [1, 0, 0, 0, 1, 0, 0, 0, 1], t: [0, 0, 0] },
    nodes: [], edges: [], plates: [], plate_paint: [], grids: [{ components: [] }],
    electric_links: [], mechanical_links: [], liquid_links: [], gas_links: [], belt_links: [], data_links: [],
    loot_locations: [], creature_locations: [], buoyancy_fill: [0],
  };
}

export class Creation {
  constructor(data) {
    this.data = data || { definitions: { components: [] }, vehicles: { vehicles: [emptyVehicle(1)] } };
    if (!this.data.vehicles) this.data.vehicles = { vehicles: [] };
    if (!this.data.vehicles.vehicles.length) this.data.vehicles.vehicles.push(emptyVehicle(1));
    const names = (this.data.definitions && this.data.definitions.components) || [];
    for (const v of this.vehicles) {
      for (const k of ['nodes', 'edges', 'plates', 'plate_paint', ...LINK_SAVE_KEYS]) if (!v[k]) v[k] = [];
      if (!v.grids || !v.grids.length) v.grids = [{ components: [] }];
      if (!v.grids.some((g) => !g.origin)) v.grids.unshift({ components: [] });
      for (const g of v.grids) for (const c of g.components) {
        Object.defineProperty(c, '_did', { value: names[c.def], writable: true, enumerable: false, configurable: true });
        Object.defineProperty(c, '_grid', { value: g.origin ? g : null, writable: true, enumerable: false, configurable: true });
      }
    }
  }

  static fromJSON(text) { return new Creation(JSON.parse(text)); }

  get vehicles() { return this.data.vehicles.vehicles; }

  // main grid of a vehicle (the one without a plate origin)
  mainGrid(v) { return v.grids.find((g) => !g.origin); }

  // every component on the main grid
  parts(v) { return this.mainGrid(v).components; }

  // every component, angled-plate grids included (each has a non-enumerable _grid; null on the main grid)
  allParts(v) { return v.grids.flatMap((g) => g.components); }

  surfaceGridParts(v) { return v.grids.filter((g) => g.origin).reduce((n, g) => n + g.components.length, 0); }

  nextComponentId(v) {
    let m = 0;
    for (const g of v.grids) for (const c of g.components) m = Math.max(m, c.id);
    return m + 1;
  }
  nextNodeId(v) { return v.nodes.reduce((m, n) => Math.max(m, n.id), 0) + 1; }
  nextPlateId(v) { return v.plates.reduce((m, p) => Math.max(m, p.id), 0) + 1; }

  newComponent(v, did, pos, rot, ext) {
    const c = { def: 0, id: this.nextComponentId(v), colors: DEFAULT_COLORS(), pos: [...pos] };
    if (rot && rot.join() !== I3.join()) c.rot = [...rot];
    if (ext && ext.some((x) => x)) c.ext = [...ext];
    Object.defineProperty(c, '_did', { value: did, writable: true, enumerable: false, configurable: true });
    Object.defineProperty(c, '_grid', { value: null, writable: true, enumerable: false, configurable: true });
    return c;
  }

  // JSON text of the .data file
  toData() {
    const names = [], index = new Map();
    const out = JSON.parse(JSON.stringify(this.data));
    out.vehicles.vehicles.forEach((v, vi) => {
      const src = this.vehicles[vi];
      v.grids.forEach((g, gi) => g.components.forEach((c, ci) => {
        const did = src.grids[gi].components[ci]._did;
        if (!index.has(did)) { index.set(did, names.length); names.push(did); }
        c.def = index.get(did);
        if (Array.isArray(c.rot) && c.rot.join() === I3.join()) delete c.rot;
        if (c.ext && !c.ext.some((x) => x)) delete c.ext;
      }));
      v.grids = v.grids.filter((g) => g.components.length || !g.origin);
    });
    out.definitions = out.definitions || {};
    out.definitions.components = names;
    return JSON.stringify(out);
  }

  // JSON text of the .meta file: per vehicle its transform and bounds in metres
  toMeta(catalog, placedGeometry) {
    const vs = this.vehicles.map((v) => {
      let lo = [Infinity, Infinity, Infinity], hi = [-Infinity, -Infinity, -Infinity];
      const grow = (p) => { for (let a = 0; a < 3; a++) { lo[a] = Math.min(lo[a], p[a]); hi[a] = Math.max(hi[a], p[a]); } };
      for (const n of v.nodes) grow(n.pos);
      for (const c of this.parts(v)) {
        const def = catalog.get(c._did) || catalog.unknown(c._did);
        for (const cell of placedGeometry(def, c).cells) grow(cell);
      }
      if (lo[0] === Infinity) { lo = [0, 0, 0]; hi = [0, 0, 0]; }
      return {
        id: v.id, transform: v.transform || { m: [1, 0, 0, 0, 1, 0, 0, 0, 1], t: [0, 0, 0] },
        bounds: { min: lo.map((x) => (x - 0.5) * GRID), max: hi.map((x) => (x + 0.5) * GRID) },
      };
    });
    return JSON.stringify({ vehicles: { vehicles: vs } });
  }

  clone() {
    return Creation.fromJSON(this.toData());
  }
}
