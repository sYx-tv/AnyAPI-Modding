// Loads part meshes from the game install and turns them into three.js geometry,
// with paint-marker slots so each placed part can be drawn in its own colours.
import * as THREE from '../vendor/three.module.js';
import { parseMesh, markerSlot } from '../core/meshfile.js';
import { GRID } from '../core/geom.js';

const lin = (c) => Math.pow(c, 2.2);

export class MeshLib {
  constructor(api) {
    this.api = api;
    this.cache = new Map(); // path -> Promise<{geos:[{geo, slots}], bounds}> | null
    this.available = null;  // Set of mesh file names in rom/meshes/components
  }

  async init() {
    const list = await this.api.romMeshList();
    this.available = new Set(list || []);
  }

  has(path) {
    if (!path) return false;
    const name = path.split('/').pop();
    if (path.startsWith('meshes/components/') && this.available && this.available.size) return this.available.has(name);
    return true;
  }

  get(path) {
    if (!path) return Promise.resolve(null);
    if (!this.cache.has(path)) this.cache.set(path, this._load(path));
    return this.cache.get(path);
  }

  async _load(path) {
    if (!this.has(path)) return null;
    let buf;
    try { buf = await this.api.readRom(path); } catch { return null; }
    if (!buf) return null;
    let mesh;
    try { mesh = parseMesh(new Uint8Array(buf)); } catch (e) { console.warn('mesh', path, e.message); return null; }
    const geos = [];
    for (const n of mesh.nodes) {
      if (!n.idx.length) continue;
      const g = new THREE.BufferGeometry();
      g.setAttribute('position', new THREE.BufferAttribute(n.pos, 3));
      const count = n.pos.length / 3;
      const base = new Float32Array(count * 3), slots = new Int8Array(count);
      for (let v = 0; v < count; v++) {
        const r = Math.round(n.col[v * 3] * 255), gg = Math.round(n.col[v * 3 + 1] * 255), b = Math.round(n.col[v * 3 + 2] * 255);
        slots[v] = markerSlot(r, gg, b);
        base[v * 3] = lin(n.col[v * 3]); base[v * 3 + 1] = lin(n.col[v * 3 + 1]); base[v * 3 + 2] = lin(n.col[v * 3 + 2]);
      }
      g.setAttribute('color', new THREE.BufferAttribute(base.slice(), 3));
      // game meshes wind triangles clockwise (D3D); three.js treats counter-clockwise as the front
      const idx = n.idx.slice();
      for (let t = 0; t + 2 < idx.length; t += 3) { const k = idx[t + 1]; idx[t + 1] = idx[t + 2]; idx[t + 2] = k; }
      g.setIndex(new THREE.BufferAttribute(idx, 1));
      if (n.nrm) g.setAttribute('normal', new THREE.BufferAttribute(n.nrm, 3)); else g.computeVertexNormals();
      g.computeBoundingBox(); g.computeBoundingSphere();
      geos.push({ geo: g, base, slots });
    }
    return geos.length ? { geos } : null;
  }

  // a copy of geometry painted with a part's 10 palette colours
  painted(entry, colors, palette, stretch) {
    const g = entry.geo.clone();
    const col = g.getAttribute('color').array;
    const { base, slots } = entry;
    for (let v = 0; v < slots.length; v++) {
      const s = slots[v];
      if (s >= 0 && colors && palette[colors[s]]) {
        const p = palette[colors[s]];
        col[v * 3] = lin(p[0] / 255); col[v * 3 + 1] = lin(p[1] / 255); col[v * 3 + 2] = lin(p[2] / 255);
      } else { col[v * 3] = base[v * 3]; col[v * 3 + 1] = base[v * 3 + 1]; col[v * 3 + 2] = base[v * 3 + 2]; }
    }
    if (stretch) {
      // move vertices beyond the stretch centre along each stretched axis
      const pos = g.getAttribute('position').array.slice();
      for (let v = 0; v < pos.length / 3; v++) for (let a = 0; a < 3; a++) {
        if (!stretch.ext[a]) continue;
        if (pos[v * 3 + a] > stretch.cs[a] * GRID + 1e-6) pos[v * 3 + a] += stretch.ext[a] * GRID;
      }
      g.setAttribute('position', new THREE.BufferAttribute(pos, 3));
      g.computeBoundingBox(); g.computeBoundingSphere();
    }
    return g;
  }
}

// mesh path for one piece of a tiled part: <name>_X_Y_Z.mesh, pieces 0 start, 1 middle, 2 end
export function tiledPath(path, ix, iy, iz) {
  return path.replace(/_0_0_0\.mesh$/, `_${ix}_${iy}_${iz}.mesh`);
}
