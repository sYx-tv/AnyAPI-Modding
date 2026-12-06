// The 3D view: part models, struts, plates, links, ghost previews, picking and camera.
import * as THREE from '../vendor/three.module.js';
import { GRID, key, add, rotOf, DIRS } from '../core/geom.js';
import { placedGeometry, LINK_KINDS, kindOfNodeType } from '../core/catalog.js';
import { rasterLine } from '../core/checks.js';
import { tiledPath } from './meshlib.js';
import { worldXf, gridFrame, toWorld, dirToWorld } from '../core/grids.js';

const CAT_COLORS = {
  engine: 0xc0563a, torque: 0x8f7a4a, wheel: 0x3a3f46, mechanical: 0x7a8a99, control: 0x4f7bb5, interface: 0x5f9ea0,
  electric: 0xd9b23a, data: 0x58b368, sensor: 0x9d6fd1, liquid: 0x3c86c8, gas: 0x9aa3ad, connector: 0x6d7f8f,
  hydraulic: 0xb36b3c, light: 0xf2e6a0, sound: 0x8c6d9e, radio: 0x6d8c9e, aircraft: 0xa0a8b0, weapon: 0x555b52,
  storage: 0x8a6d4a, furniture: 0x7c6a58, building: 0x8c8c8c, miscellaneous: 0x888888,
};
// colours the game uses when a strut or link has none saved (matched to the game's own creation thumbnails)
const STRUT_DEFAULT_COLOR = 77;
const LINK_DEFAULT_COLOR = 0;
export const NODE_TYPE_COLORS = {
  mechanical_out: 0xff8a3d, mechanical_in: 0xffc23d, electric: 0xff4b4b, data: 0x3ddc84, liquid: 0x3da5ff, gas: 0xd0d6dc,
  belt: 0xb07cff, belt_track: 0xb07cff, belt_track_narrow: 0xb07cff, belt_track_wide: 0xb07cff, hydraulic: 0xff7ad9, hydraulic_base: 0xff7ad9,
};
const lin = (c) => Math.pow(c / 255, 2.2);
const toV = (c) => new THREE.Vector3(c[0] * GRID, c[1] * GRID, c[2] * GRID);

export class Viewport {
  constructor(container, ctx) {
    this.ctx = ctx; // { catalog, meshes, palette(), theme }
    this.container = container;
    this.renderer = new THREE.WebGLRenderer({ antialias: true, preserveDrawingBuffer: true });
    this.renderer.setPixelRatio(Math.min(window.devicePixelRatio, 2));
    this.renderer.outputColorSpace = THREE.SRGBColorSpace;
    this.renderer.toneMapping = THREE.NeutralToneMapping;
    this.renderer.toneMappingExposure = 1.0;
    container.appendChild(this.renderer.domElement);
    this.scene = new THREE.Scene();
    this.camera = new THREE.PerspectiveCamera(50, 1, 0.02, 2000);
    this.target = new THREE.Vector3(0, 0.5, 0);
    this.orbit = { yaw: -0.75, pitch: 0.45, dist: 6 };

    const hemi = new THREE.HemisphereLight(0xdfe8ff, 0x3a3328, 1.25);
    this.scene.add(hemi);
    this.sun = new THREE.DirectionalLight(0xffffff, 2.0);
    this.sun.position.set(4, 8, 3);
    this.scene.add(this.sun);
    const fill = new THREE.DirectionalLight(0xbcd0ff, 0.6);
    fill.position.set(-5, 3, -4);
    this.scene.add(fill);

    this.partMat = new THREE.MeshStandardMaterial({ vertexColors: true, roughness: 0.72, metalness: 0.12 });
    this.boxMatCache = new Map();
    this.groups = {};
    for (const k of ['parts', 'frame', 'plates', 'links', 'overlay', 'ghost', 'select', 'hover', 'grid']) { this.groups[k] = new THREE.Group(); this.scene.add(this.groups[k]); }
    this.partObjs = new Map(); // comp id -> { obj, sig }
    this.occ = new Map();      // cell key -> comp id
    this.frameOcc = new Map(); // cell key -> { node?: id, edge?: index }
    this.layers = { parts: true, frame: true, plates: true, links: true, nodes: false };
    this._makeGrid();
    this.setTheme(ctx.theme || {});
    this._bindControls();
    this._resize();
    new ResizeObserver(() => this._resize()).observe(container);
    this.dirty = true;
    const loop = () => { requestAnimationFrame(loop); if (this.dirty) { this.dirty = false; this._render(); } };
    loop();
  }

  setTheme(t) {
    this.theme = t;
    this.scene.background = new THREE.Color(t.bg || '#1b1f26');
    this.scene.fog = new THREE.Fog(this.scene.background, 30, 120);
    if (this.gridMat) { this.gridMat.color.set(t.grid || '#3a414c'); this.gridMajorMat.color.set(t.gridMajor || '#4d5663'); }
    this.dirty = true;
  }

  _makeGrid() {
    const g = this.groups.grid;
    g.clear();
    const N = 200, minor = [], major = [];
    for (let i = -N; i <= N; i++) {
      const arr = i % 10 === 0 ? major : minor, x = (i + 0.5) * GRID, e = (N + 0.5) * GRID;
      arr.push(x, 0, -e, x, 0, e, -e, 0, x, e, 0, x);
    }
    this.gridMat = new THREE.LineBasicMaterial({ color: 0x3a414c, transparent: true, opacity: 0.55 });
    this.gridMajorMat = new THREE.LineBasicMaterial({ color: 0x4d5663, transparent: true, opacity: 0.8 });
    for (const [arr, mat] of [[minor, this.gridMat], [major, this.gridMajorMat]]) {
      const geo = new THREE.BufferGeometry(); geo.setAttribute('position', new THREE.Float32BufferAttribute(arr, 3));
      g.add(new THREE.LineSegments(geo, mat));
    }
    this.floorY = -0.5; // the floor is the bottom face of grid row 0
    g.position.y = this.floorY * GRID;
  }

  setFloor(y, cx = 0, cz = 0) {
    this.floorY = y - 0.5;
    const g = this.groups.grid;
    g.position.set(Math.round(cx / 10) * 10 * GRID, this.floorY * GRID, Math.round(cz / 10) * 10 * GRID);
    this.dirty = true;
  }

  _resize() {
    const w = this.container.clientWidth || 800, h = this.container.clientHeight || 600;
    this.renderer.setSize(w, h, false);
    this.renderer.domElement.style.width = w + 'px'; this.renderer.domElement.style.height = h + 'px';
    this.camera.aspect = w / h; this.camera.updateProjectionMatrix();
    this.dirty = true;
  }

  _render() {
    const o = this.orbit;
    const cp = Math.cos(o.pitch);
    this.camera.position.set(this.target.x + o.dist * cp * Math.sin(o.yaw), this.target.y + o.dist * Math.sin(o.pitch), this.target.z + o.dist * cp * Math.cos(o.yaw));
    this.camera.lookAt(this.target);
    this.sun.position.copy(this.camera.position).add(new THREE.Vector3(3, 6, 2));
    this.renderer.render(this.scene, this.camera);
    if (this.onRender) this.onRender();
  }

  // ---------- camera
  _bindControls() {
    const el = this.renderer.domElement;
    el.tabIndex = 0;
    let drag = null;
    el.addEventListener('contextmenu', (e) => e.preventDefault());
    el.addEventListener('pointerdown', (e) => {
      el.focus();
      const orbit = e.button === 2 || (e.button === 0 && e.altKey);
      const pan = e.button === 1 || (e.button === 2 && e.shiftKey);
      if (orbit || pan) { drag = { x: e.clientX, y: e.clientY, mode: pan ? 'pan' : 'orbit', moved: 0 }; el.setPointerCapture(e.pointerId); e.preventDefault(); return; }
      if (this.onPointerDown) this.onPointerDown(e);
    });
    el.addEventListener('pointermove', (e) => {
      if (drag) {
        const dx = e.clientX - drag.x, dy = e.clientY - drag.y; drag.x = e.clientX; drag.y = e.clientY; drag.moved += Math.abs(dx) + Math.abs(dy);
        if (drag.mode === 'orbit') {
          this.orbit.yaw -= dx * 0.006; this.orbit.pitch = Math.max(-1.55, Math.min(1.55, this.orbit.pitch + dy * 0.006));
        } else this.pan(dx, dy);
        this.dirty = true;
        return;
      }
      if (this.onPointerMove) this.onPointerMove(e);
    });
    el.addEventListener('pointerup', (e) => {
      if (drag) { const wasClick = drag.moved < 4 && drag.mode === 'orbit' && e.button === 2; drag = null; el.releasePointerCapture(e.pointerId); if (wasClick && this.onRightClick) this.onRightClick(e); return; }
      if (this.onPointerUp) this.onPointerUp(e);
    });
    el.addEventListener('wheel', (e) => {
      e.preventDefault();
      const f = Math.exp(Math.sign(e.deltaY) * 0.12);
      // zoom towards the point under the cursor
      const hit = this.pick(e.clientX, e.clientY);
      if (hit && hit.point) {
        const p = hit.point;
        this.target.lerp(p, 1 - f > 0 ? (1 - f) : 0);
      }
      this.orbit.dist = Math.max(0.3, Math.min(400, this.orbit.dist * f));
      this.dirty = true;
    }, { passive: false });
  }

  pan(dx, dy) {
    const s = this.orbit.dist * 0.0016;
    const right = new THREE.Vector3(), up = new THREE.Vector3();
    this.camera.matrixWorld.extractBasis(right, up, new THREE.Vector3());
    this.target.addScaledVector(right, -dx * s).addScaledVector(up, dy * s);
    this.dirty = true;
  }

  // move the camera target along the ground (WASD)
  fly(fwd, side, upDown) {
    const s = Math.max(0.05, this.orbit.dist * 0.04);
    const f = new THREE.Vector3(-Math.sin(this.orbit.yaw), 0, -Math.cos(this.orbit.yaw));
    const r = new THREE.Vector3(Math.cos(this.orbit.yaw), 0, -Math.sin(this.orbit.yaw));
    this.target.addScaledVector(f, fwd * s).addScaledVector(r, side * s);
    this.target.y += upDown * s;
    this.dirty = true;
  }

  view(name) {
    const v = { front: [0, 0], back: [Math.PI, 0], left: [-Math.PI / 2, 0], right: [Math.PI / 2, 0], top: [0, 1.55], iso: [-0.75, 0.45] }[name];
    if (v) { this.orbit.yaw = v[0]; this.orbit.pitch = v[1]; this.dirty = true; }
  }

  focusCells(cells) {
    if (!cells.length) return;
    const lo = [1e9, 1e9, 1e9], hi = [-1e9, -1e9, -1e9];
    for (const c of cells) for (let a = 0; a < 3; a++) { lo[a] = Math.min(lo[a], c[a]); hi[a] = Math.max(hi[a], c[a]); }
    this.target.set((lo[0] + hi[0]) / 2 * GRID, (lo[1] + hi[1]) / 2 * GRID, (lo[2] + hi[2]) / 2 * GRID);
    // fit the bounding sphere in the narrower of the two view angles
    const r = 0.5 * Math.hypot(hi[0] - lo[0] + 1, hi[1] - lo[1] + 1, hi[2] - lo[2] + 1) * GRID + 0.1;
    const vf = this.camera.fov * Math.PI / 360, hf = Math.atan(Math.tan(vf) * (this.camera.aspect || 1));
    this.orbit.dist = Math.max(0.8, r / Math.sin(Math.min(vf, hf)) * 1.05);
    this.dirty = true;
  }

  // ---------- scene sync
  _sig(c) { return [c._did, c._grid ? c._grid.origin.join() + '/' + c._grid.dir.join() : '', (c.pos || []).join(), rotOf(c).join(), (c.ext || []).join(), (c.colors || []).join(), JSON.stringify(c.element && c.element.acc || '')].join('|'); }

  async syncParts(creation, vi, hiddenIds) {
    const v = creation.vehicles[vi];
    const parts = creation.allParts(v);
    const seen = new Set();
    this.occ.clear();
    this.subObjs = [];
    const { catalog } = this.ctx;
    const jobs = [];
    for (const c of parts) {
      seen.add(c.id);
      const def = catalog.get(c._did) || catalog.unknown(c._did);
      if (!c._grid) { const g = placedGeometry(def, c); for (const cell of g.cells) this.occ.set(key(cell), c.id); }
      const sig = this._sig(c);
      const cur = this.partObjs.get(c.id);
      if (cur && cur.sig === sig) { cur.obj.visible = !(hiddenIds && hiddenIds.has(c.id)); if (c._grid) this.subObjs.push(cur.obj); continue; }
      if (cur) { this.groups.parts.remove(cur.obj); disposeTree(cur.obj); }
      const holder = new THREE.Group();
      holder.userData.compId = c.id;
      this.groups.parts.add(holder);
      this.partObjs.set(c.id, { obj: holder, sig });
      if (c._grid) this.subObjs.push(holder);
      jobs.push(this.buildPart(def, c, holder));
    }
    for (const [id, cur] of this.partObjs) if (!seen.has(id)) { this.groups.parts.remove(cur.obj); disposeTree(cur.obj); this.partObjs.delete(id); }
    this.dirty = true;
    await Promise.all(jobs);
    this.dirty = true;
  }

  // build the model of one part into holder (also used for the ghost)
  async buildPart(def, c, holder, ghostMat) {
    const { meshes } = this.ctx;
    const palette = this.ctx.palette();
    const xf = worldXf(c), rot = xf.R, pos = xf.t, ext = c.ext || [0, 0, 0];
    holder.position.set(pos[0] * GRID, pos[1] * GRID, pos[2] * GRID);
    const m = new THREE.Matrix4().set(rot[0], rot[3], rot[6], 0, rot[1], rot[4], rot[7], 0, rot[2], rot[5], rot[8], 0, 0, 0, 0, 1);
    holder.quaternion.setFromRotationMatrix(m);
    const raw = def.raw;
    const path = raw.mesh_static && raw.mesh_static.mesh_path;
    let drew = false;
    const addGeo = (entry, offset, rotm, stretch) => {
      const geo = meshes.painted(entry, c.colors, palette, stretch);
      const mesh = new THREE.Mesh(geo, ghostMat || this.partMat);
      if (offset) mesh.position.copy(offset);
      if (rotm) mesh.quaternion.setFromRotationMatrix(rotm);
      mesh.userData.compId = c.id;
      mesh.userData.slots = entry.slots;
      holder.add(mesh);
      drew = true;
    };
    const tileAxes = [0, 1, 2].filter((a) => def.modes[a] === 'tile' && ext[a]);
    if (path && tileAxes.length && /_0_0_0\.mesh$/.test(path)) {
      // tiled: start piece, repeated middle pieces, end piece per axis
      const counts = [0, 1, 2].map((a) => (def.modes[a] === 'tile' && ext[a]) ? Math.floor(ext[a] / (def.interval[a] || 1)) + 1 : 1);
      for (let i = 0; i < counts[0]; i++) for (let j = 0; j < counts[1]; j++) for (let k = 0; k < counts[2]; k++) {
        const pick = (n, cnt) => (cnt === 1 ? 0 : n === 0 ? 0 : n === cnt - 1 ? 2 : 1);
        const idx = [pick(i, counts[0]), pick(j, counts[1]), pick(k, counts[2])];
        let lib = await meshes.get(tiledPath(path, ...idx));
        if (!lib) lib = await meshes.get(path);
        if (!lib) continue;
        const off = new THREE.Vector3(i * (def.interval[0] || 1) * GRID, j * (def.interval[1] || 1) * GRID, k * (def.interval[2] || 1) * GRID);
        for (const e of lib.geos) addGeo(e, off);
      }
    } else if (path) {
      const lib = await meshes.get(path);
      const stretchAxes = [0, 1, 2].some((a) => def.modes[a] === 'stretch' && ext[a]);
      if (lib) for (const e of lib.geos) addGeo(e, null, null, stretchAxes ? { ext: ext.map((x, a) => (def.modes[a] === 'stretch' ? x : 0)), cs: def.cs } : null);
    }
    for (const dm of (raw.meshes_dynamic || []).slice(0, 14)) {
      if (dm.is_render_add_component_tool === false) continue;
      const lib = await meshes.get(dm.path);
      if (!lib) continue;
      const p = dm.pos ? new THREE.Vector3(...dm.pos) : null;
      let rm = null;
      if (dm.preview_rot) { const r = dm.preview_rot; rm = new THREE.Matrix4().set(r[0], r[3], r[6], 0, r[1], r[4], r[7], 0, r[2], r[5], r[8], 0, 0, 0, 0, 1); }
      for (const e of lib.geos) addGeo(e, p, rm);
    }
    // a fitted wheel / tyre item (an inventory item) drawn on the hub
    const itemId = c.element && c.element.acc && c.element.acc.item && c.element.acc.item._type;
    const item = itemId && this.ctx.items && this.ctx.items.get(itemId);
    if (item) {
      const lib = await meshes.get(item.mesh_file);
      if (lib) {
        const hub = (raw.meshes_dynamic || []).find((d) => /_hub(_b)?\.mesh$/.test(d.path) && d.pos);
        const hp = hub ? hub.pos : [0, 0, 0];
        // item models lie flat (wheel axis = up, rim face up); the hub faces +z, so turn up into +z
        const rm = new THREE.Matrix4().makeRotationX(Math.PI / 2);
        const off = new THREE.Vector3(hp[0], hp[1], hp[2] + 0.066);
        for (const e of lib.geos) {
          const geo = meshes.painted(e, null, palette, null);
          const mesh = new THREE.Mesh(geo, ghostMat || this.partMat);
          mesh.position.copy(off); mesh.quaternion.setFromRotationMatrix(rm);
          mesh.userData.compId = c.id;
          holder.add(mesh);
        }
      }
    }
    if (!drew) {
      // no model: draw the part's cells as a tinted block
      const g = def.geometry(c.ext);
      const mat = ghostMat || this._boxMat(def);
      const box = new THREE.BoxGeometry(GRID * 0.94, GRID * 0.94, GRID * 0.94);
      const inst = new THREE.InstancedMesh(box, mat, g.cells.length);
      const mm = new THREE.Matrix4();
      g.cells.forEach((cell, i) => { mm.makeTranslation(cell[0] * GRID, cell[1] * GRID, cell[2] * GRID); inst.setMatrixAt(i, mm); });
      inst.userData.compId = c.id;
      holder.add(inst);
    }
    this.dirty = true;
  }

  _boxMat(def) {
    const k = def.missing ? 'missing' : def.category;
    if (!this.boxMatCache.has(k)) this.boxMatCache.set(k, new THREE.MeshStandardMaterial({ color: def.missing ? 0xff3b6b : (CAT_COLORS[def.category] || 0x888888), roughness: 0.8, transparent: !!def.missing, opacity: def.missing ? 0.6 : 1 }));
    return this.boxMatCache.get(k);
  }

  syncFrame(creation, vi, highlightNodes) {
    const v = creation.vehicles[vi];
    const palette = this.ctx.palette();
    const fg = this.groups.frame, pg = this.groups.plates;
    for (const g of [fg, pg]) { for (const ch of [...g.children]) { g.remove(ch); disposeTree(ch); } }
    this.frameOcc.clear();
    const N = new Map(v.nodes.map((n) => [n.id, n.pos]));
    for (const n of v.nodes) this.frameOcc.set(key(n.pos), { node: n.id });
    const colOf = (i, dflt) => { const p = palette[i]; return p ? new THREE.Color(lin(p[0]), lin(p[1]), lin(p[2])) : new THREE.Color(dflt); };
    // struts
    const edges = v.edges.filter((e) => N.has(e.n0) && N.has(e.n1));
    if (edges.length) {
      // struts are square beams about one grid cell thick, like in game
      const cyl = new THREE.CylinderGeometry(Math.SQRT1_2, Math.SQRT1_2, 1, 4, 1); cyl.rotateY(Math.PI / 4);
      const inst = new THREE.InstancedMesh(cyl, new THREE.MeshStandardMaterial({ roughness: 0.55, metalness: 0.15 }), edges.length);
      const up = new THREE.Vector3(0, 1, 0), m = new THREE.Matrix4(), q = new THREE.Quaternion();
      edges.forEach((e, i) => {
        const a = toV(N.get(e.n0)), b = toV(N.get(e.n1));
        const d = b.clone().sub(a), len = d.length();
        q.setFromUnitVectors(up, d.clone().normalize());
        const r = GRID * 0.85;
        m.compose(a.clone().add(b).multiplyScalar(0.5), q, new THREE.Vector3(r, len + r, r));
        inst.setMatrixAt(i, m);
        inst.setColorAt(i, colOf(e.col ?? STRUT_DEFAULT_COLOR, 0x8c979c));
        for (const c of rasterLine(N.get(e.n0), N.get(e.n1))) { const k = key(c); if (!this.frameOcc.has(k)) this.frameOcc.set(k, { edge: i }); }
      });
      inst.userData.kind = 'edges';
      fg.add(inst);
    }
    // nodes
    if (v.nodes.length) {
      const sph = new THREE.SphereGeometry(GRID * 0.24, 10, 8);
      const inst = new THREE.InstancedMesh(sph, new THREE.MeshStandardMaterial({ roughness: 0.5, metalness: 0.3 }), v.nodes.length);
      const m = new THREE.Matrix4();
      const hl = new Set(highlightNodes || []);
      v.nodes.forEach((n, i) => {
        m.makeTranslation(n.pos[0] * GRID, n.pos[1] * GRID, n.pos[2] * GRID);
        inst.setMatrixAt(i, m);
        inst.setColorAt(i, new THREE.Color(hl.has(n.id) ? 0xffd34d : 0x9aa4b0));
      });
      inst.visible = this.layers.nodes || hl.size > 0;
      inst.userData.kind = 'nodes';
      this.nodeMesh = inst;
      fg.add(inst);
    }
    // plates
    const solid = [], solidCol = [], glass = [];
    for (const p of v.plates) {
      const pts = p.nodes.map((id) => N.get(id)).filter(Boolean);
      if (pts.length < 3) continue;
      const isGlass = p.type === 'window' || p.type === 1;
      const isOpen = p.type === 'opening' || p.type === 2;
      if (isOpen) continue;
      const c = colOf(p.col_front ?? 79, 0x7a828c);
      for (let i = 1; i + 1 < pts.length; i++) {
        for (const q of [pts[0], pts[i], pts[i + 1]]) {
          (isGlass ? glass : solid).push(q[0] * GRID, q[1] * GRID, q[2] * GRID);
          if (!isGlass) solidCol.push(c.r, c.g, c.b);
        }
      }
      for (let i = 1; i + 1 < pts.length; i++) {
        // plates count as frame for picking: sample the triangle
        const A = pts[0], B = pts[i], C = pts[i + 1];
        const n = Math.max(1, Math.ceil(Math.max(...[0, 1, 2].map((k) => Math.max(Math.abs(B[k] - A[k]), Math.abs(C[k] - A[k])))) * 1.5));
        for (let u = 0; u <= n; u++) for (let w = 0; w <= n - u; w++) {
          const cc = [0, 1, 2].map((k) => Math.round(A[k] + (B[k] - A[k]) * u / n + (C[k] - A[k]) * w / n));
          const k = key(cc); if (!this.frameOcc.has(k)) this.frameOcc.set(k, { plate: p.id });
        }
      }
    }
    if (solid.length) {
      const g = new THREE.BufferGeometry();
      g.setAttribute('position', new THREE.Float32BufferAttribute(solid, 3));
      g.setAttribute('color', new THREE.Float32BufferAttribute(solidCol, 3));
      g.computeVertexNormals();
      pg.add(new THREE.Mesh(g, new THREE.MeshStandardMaterial({ vertexColors: true, side: THREE.DoubleSide, roughness: 0.65, metalness: 0.15, polygonOffset: true, polygonOffsetFactor: 1, polygonOffsetUnits: 1 })));
    }
    if (glass.length) {
      const g = new THREE.BufferGeometry();
      g.setAttribute('position', new THREE.Float32BufferAttribute(glass, 3));
      g.computeVertexNormals();
      pg.add(new THREE.Mesh(g, new THREE.MeshStandardMaterial({ color: 0x9fd4ff, transparent: true, opacity: 0.28, side: THREE.DoubleSide, roughness: 0.1, depthWrite: false })));
    }
    fg.visible = this.layers.frame; pg.visible = this.layers.plates;
    this.dirty = true;
  }

  // world position of a part's connection node
  nodeWorld(creation, vi, comp, idx) {
    const def = this.ctx.catalog.get(comp._did);
    const base = toV(worldXf(comp).t);
    if (!def) return base;
    const g = placedGeometry(def, comp);
    const n = g.logic[idx || 0];
    if (!n) return base;
    let p = n.posw, d = DIRS[n.dirw] || [0, 0, 0];
    if (comp._grid) { p = toWorld(comp._grid, p); d = dirToWorld(comp._grid, d); }
    return toV(p).add(new THREE.Vector3(d[0], d[1], d[2]).multiplyScalar(GRID * 0.3));
  }

  syncLinks(creation, vi, selectedLink) {
    const v = creation.vehicles[vi];
    const lg = this.groups.links;
    for (const ch of [...lg.children]) { lg.remove(ch); disposeTree(ch); }
    const palette = this.ctx.palette();
    const byId = new Map(creation.allParts(v).map((c) => [c.id, c]));
    const segs = [];
    for (const [kind, info] of Object.entries(LINK_KINDS)) {
      (v[info.save] || []).forEach((l, li) => {
        const a = byId.get(l.p0 && l.p0.comp), b = byId.get(l.p1 && l.p1.comp);
        if (!a || !b) return;
        const pts = [this.nodeWorld(creation, vi, a, l.p0.pos), ...(l.points || []).map(toV), this.nodeWorld(creation, vi, b, l.p1.pos)];
        const p = palette[l.color ?? LINK_DEFAULT_COLOR];
        let col = p ? new THREE.Color(lin(p[0]), lin(p[1]), lin(p[2])) : new THREE.Color(kind === 'belt' ? 0x222222 : 0x888888);
        const sel = selectedLink && selectedLink.save === info.save && selectedLink.index === li;
        if (sel) col = new THREE.Color(0xffe066);
        const r = { mechanical: 0.22, electric: 0.14, data: 0.12, liquid: 0.3, gas: 0.34, belt: 0.25 }[kind] * GRID * (sel ? 1.4 : 1);
        for (let i = 0; i + 1 < pts.length; i++) segs.push({ a: pts[i], b: pts[i + 1], r, col, link: { save: info.save, index: li } });
      });
    }
    if (segs.length) {
      const cyl = new THREE.CylinderGeometry(1, 1, 1, 8, 1);
      const inst = new THREE.InstancedMesh(cyl, new THREE.MeshStandardMaterial({ roughness: 0.45, metalness: 0.2 }), segs.length);
      const up = new THREE.Vector3(0, 1, 0), m = new THREE.Matrix4(), q = new THREE.Quaternion();
      segs.forEach((s, i) => {
        const d = s.b.clone().sub(s.a), len = d.length() || 1e-4;
        q.setFromUnitVectors(up, d.clone().normalize());
        m.compose(s.a.clone().add(s.b).multiplyScalar(0.5), q, new THREE.Vector3(s.r, len + s.r, s.r));
        inst.setMatrixAt(i, m); inst.setColorAt(i, s.col);
      });
      inst.userData.segs = segs;
      inst.userData.kind = 'links';
      lg.add(inst);
    }
    lg.visible = this.layers.links;
    this.dirty = true;
  }

  // connection markers for the link tool
  showNodeMarkers(creation, vi, filterKind, activeKey) {
    this.clearOverlay('markers');
    const v = creation.vehicles[vi];
    const list = [];
    for (const c of creation.allParts(v)) {
      const def = this.ctx.catalog.get(c._did);
      if (!def || !def.logic.length) continue;
      for (const n of def.logic) {
        const kind = kindOfNodeType(n.type);
        if (!kind || (filterKind && kind !== filterKind)) continue;
        list.push({ c, n, kind, p: this.nodeWorld(creation, vi, c, n.idx) });
      }
    }
    if (!list.length) return [];
    const sph = new THREE.SphereGeometry(GRID * 0.22, 12, 10);
    const inst = new THREE.InstancedMesh(sph, new THREE.MeshBasicMaterial({ depthTest: false, transparent: true, opacity: 0.95 }), list.length);
    inst.renderOrder = 10;
    const m = new THREE.Matrix4();
    list.forEach((x, i) => {
      const s = activeKey === x.c.id + ':' + x.n.idx ? 1.8 : 1;
      m.compose(x.p, new THREE.Quaternion(), new THREE.Vector3(s, s, s));
      inst.setMatrixAt(i, m);
      inst.setColorAt(i, new THREE.Color(NODE_TYPE_COLORS[x.n.type] || 0xffffff));
    });
    inst.userData.overlay = 'markers';
    inst.userData.markers = list;
    this.groups.overlay.add(inst);
    this.markerList = list;
    this.dirty = true;
    return list;
  }

  clearOverlay(tag) {
    for (const ch of [...this.groups.overlay.children]) if (!tag || ch.userData.overlay === tag) { this.groups.overlay.remove(ch); disposeTree(ch); }
    if (!tag || tag === 'markers') this.markerList = null;
    this.dirty = true;
  }

  addOverlayLine(points, color, tag, dashed) {
    const g = new THREE.BufferGeometry().setFromPoints(points);
    const mat = dashed ? new THREE.LineDashedMaterial({ color, dashSize: 0.04, gapSize: 0.03, depthTest: false, transparent: true }) : new THREE.LineBasicMaterial({ color, depthTest: false, transparent: true });
    const l = new THREE.Line(g, mat);
    if (dashed) l.computeLineDistances();
    l.renderOrder = 11;
    l.userData.overlay = tag;
    this.groups.overlay.add(l);
    this.dirty = true;
    return l;
  }

  addOverlayCells(cells, color, tag, opacity = 0.35) {
    if (!cells.length) return;
    const box = new THREE.BoxGeometry(GRID * 1.02, GRID * 1.02, GRID * 1.02);
    const inst = new THREE.InstancedMesh(box, new THREE.MeshBasicMaterial({ color, transparent: true, opacity, depthWrite: false }), cells.length);
    const m = new THREE.Matrix4();
    cells.forEach((c, i) => { m.makeTranslation(c[0] * GRID, c[1] * GRID, c[2] * GRID); inst.setMatrixAt(i, m); });
    inst.userData.overlay = tag;
    inst.renderOrder = 5;
    this.groups.overlay.add(inst);
    this.dirty = true;
  }

  // mirror plane indicator: axis 0..2, plane at grid coordinate c (may be .5)
  showMirrorPlane(axis, c, on) {
    this.clearOverlay('mirror');
    if (!on) return;
    const size = 12;
    const g = new THREE.PlaneGeometry(size, size);
    const mesh = new THREE.Mesh(g, new THREE.MeshBasicMaterial({ color: 0x4da3ff, transparent: true, opacity: 0.08, side: THREE.DoubleSide, depthWrite: false }));
    if (axis === 0) mesh.rotation.y = Math.PI / 2;
    if (axis === 1) mesh.rotation.x = Math.PI / 2;
    const p = this.target.clone();
    p.setComponent(axis, c * GRID);
    mesh.position.copy(p);
    mesh.userData.overlay = 'mirror';
    const edge = new THREE.LineSegments(new THREE.EdgesGeometry(g), new THREE.LineBasicMaterial({ color: 0x4da3ff, transparent: true, opacity: 0.5 }));
    mesh.add(edge);
    this.groups.overlay.add(mesh);
    this.dirty = true;
  }

  // ---------- selection box
  // outline box of one part (turned with its plate for parts on angled plates)
  _partBox(c, color, fill) {
    const def = this.ctx.catalog.get(c._did) || this.ctx.catalog.unknown(c._did);
    const lo = [1e9, 1e9, 1e9], hi = [-1e9, -1e9, -1e9];
    for (const cc of placedGeometry(def, c).cells) for (let a = 0; a < 3; a++) { lo[a] = Math.min(lo[a], cc[a]); hi[a] = Math.max(hi[a], cc[a]); }
    const holder = new THREE.Group();
    if (c._grid) {
      const o0 = toWorld(c._grid, [0, 0, 0]), ax = [[1, 0, 0], [0, 1, 0], [0, 0, 1]].map((e) => toWorld(c._grid, e).map((x, i) => x - o0[i]));
      holder.matrixAutoUpdate = false;
      holder.matrix.set(ax[0][0], ax[1][0], ax[2][0], o0[0] * GRID, ax[0][1], ax[1][1], ax[2][1], o0[1] * GRID, ax[0][2], ax[1][2], ax[2][2], o0[2] * GRID, 0, 0, 0, 1);
    }
    const b3 = new THREE.Box3(new THREE.Vector3(lo[0] - 0.5, lo[1] - 0.5, lo[2] - 0.5).multiplyScalar(GRID), new THREE.Vector3(hi[0] + 0.5, hi[1] + 0.5, hi[2] + 0.5).multiplyScalar(GRID));
    const bh = new THREE.Box3Helper(b3, color); bh.material.depthTest = false; bh.material.transparent = true; bh.material.opacity = fill > 0.05 ? 1 : 0.6; bh.renderOrder = 12;
    holder.add(bh);
    if (fill) {
      const sz = b3.getSize(new THREE.Vector3());
      const fm = new THREE.Mesh(new THREE.BoxGeometry(sz.x, sz.y, sz.z), new THREE.MeshBasicMaterial({ color, transparent: true, opacity: fill, depthWrite: false }));
      fm.position.copy(b3.getCenter(new THREE.Vector3()));
      holder.add(fm);
    }
    return holder;
  }

  showSelection(creation, vi, ids, color = 0xffc83d) {
    const sg = this.groups.select;
    for (const ch of [...sg.children]) { sg.remove(ch); disposeTree(ch); }
    const v = creation.vehicles[vi];
    const byId = new Map(creation.allParts(v).map((c) => [c.id, c]));
    for (const id of ids) { const c = byId.get(id); if (c) sg.add(this._partBox(c, color, 0.08)); }
    this.dirty = true;
  }

  // faint outline on the part under the mouse
  showHover(creation, vi, id) {
    if (this._hoverId === id) return;
    this._hoverId = id;
    const hg = this.groups.hover;
    for (const ch of [...hg.children]) { hg.remove(ch); disposeTree(ch); }
    const c = id != null && creation.allParts(creation.vehicles[vi]).find((x) => x.id === id);
    if (c) hg.add(this._partBox(c, 0xffffff, 0.04));
    this.dirty = true;
  }

  // ---------- ghost (placement preview)
  async setGhost(def, comp, ok) {
    const gg = this.groups.ghost;
    const sig = def ? def.id + '|' + JSON.stringify([comp.pos, comp.rot, comp.ext, comp.colors, comp._grid && [comp._grid.origin, comp._grid.dir]]) + ok : '';
    if (sig === this._ghostSig) return;
    this._ghostSig = sig;
    const token = (this._ghostToken = (this._ghostToken || 0) + 1);
    if (!def) { for (const ch of [...gg.children]) { gg.remove(ch); disposeTree(ch); } this.dirty = true; return; }
    const holder = new THREE.Group();
    const mat = new THREE.MeshStandardMaterial({ color: ok ? 0x6dff9c : 0xff5a6a, transparent: true, opacity: 0.55, roughness: 0.6, depthWrite: false, emissive: ok ? 0x1a5a2a : 0x5a1a1a });
    await this.buildPart(def, comp, holder, mat);
    if (token !== this._ghostToken) { disposeTree(holder); return; }
    for (const ch of [...gg.children]) { gg.remove(ch); disposeTree(ch); }
    gg.add(holder);
    this.dirty = true;
  }

  addGhostCopy(def, comp, ok) {
    // extra ghost (mirror twin) drawn next to the main one
    const holder = new THREE.Group();
    const mat = new THREE.MeshStandardMaterial({ color: ok ? 0x6dc8ff : 0xff5a6a, transparent: true, opacity: 0.4, depthWrite: false });
    this.buildPart(def, comp, holder, mat).then(() => { this.dirty = true; });
    this.groups.ghost.add(holder);
  }

  // ---------- picking
  ray(clientX, clientY) {
    const r = this.renderer.domElement.getBoundingClientRect();
    const ndc = new THREE.Vector2(((clientX - r.left) / r.width) * 2 - 1, -((clientY - r.top) / r.height) * 2 + 1);
    const rc = new THREE.Raycaster();
    rc.setFromCamera(ndc, this.camera);
    return rc;
  }

  // grid ray march: first occupied cell (part or frame), with the face normal; else the floor
  pick(clientX, clientY, opts = {}) {
    const r = this._pickGrid(clientX, clientY, opts);
    if (opts.ignoreParts || !this.layers.parts || !this.subObjs || !this.subObjs.length) return r;
    const rc = this.ray(clientX, clientY);
    const hits = rc.intersectObjects(this.subObjs, true).filter((x) => !(opts.skip && opts.skip.has(x.object.userData.compId)));
    if (!hits.length) return r;
    const hh = hits[0], tCells = hh.distance / GRID;
    if (r && r.t < tCells - 0.3) return r;
    const n = hh.face ? hh.face.normal.clone().transformDirection(hh.object.matrixWorld) : new THREE.Vector3(0, 1, 0);
    const p = hh.point.clone().divideScalar(GRID);
    return { cell: [Math.round(p.x), Math.round(p.y), Math.round(p.z)], normal: [Math.round(n.x), Math.round(n.y), Math.round(n.z)], normalF: [n.x, n.y, n.z], compId: hh.object.userData.compId, sub: true, point: hh.point, pointCells: [p.x, p.y, p.z], t: tCells };
  }

  _pickGrid(clientX, clientY, opts = {}) {
    const rc = this.ray(clientX, clientY);
    const o = rc.ray.origin.clone().divideScalar(GRID), d = rc.ray.direction.clone();
    let x = Math.floor(o.x + 0.5), y = Math.floor(o.y + 0.5), z = Math.floor(o.z + 0.5);
    const step = [Math.sign(d.x), Math.sign(d.y), Math.sign(d.z)];
    const next = (p, s, dd) => (dd === 0 ? Infinity : ((s > 0 ? Math.floor(p + 0.5) + 0.5 : Math.ceil(p - 0.5) - 0.5) - p) / dd);
    let tMax = [next(o.x, step[0], d.x), next(o.y, step[1], d.y), next(o.z, step[2], d.z)];
    const tDelta = [Math.abs(1 / d.x), Math.abs(1 / d.y), Math.abs(1 / d.z)];
    let normal = [0, 0, 0], t = 0;
    const floorT = d.y < 0 ? (this.floorY - o.y) / d.y : Infinity;
    for (let i = 0; i < 4000; i++) {
      const k = x + ',' + y + ',' + z;
      if (!opts.ignoreParts && this.layers.parts) {
        const id = this.occ.get(k);
        if (id !== undefined && !(opts.skip && opts.skip.has(id))) return { cell: [x, y, z], normal, compId: id, point: o.clone().addScaledVector(d, t).multiplyScalar(GRID), t };
      }
      if (!opts.ignoreFrame && this.layers.frame) {
        const f = this.frameOcc.get(k);
        if (f) return { cell: [x, y, z], normal, frame: f, nodeId: f.node, point: o.clone().addScaledVector(d, t).multiplyScalar(GRID), t };
      }
      if (t > floorT) {
        const p = o.clone().addScaledVector(d, floorT);
        return { cell: [Math.floor(p.x + 0.5), Math.round(this.floorY - 0.5), Math.floor(p.z + 0.5)], normal: [0, 1, 0], floor: true, point: p.multiplyScalar(GRID), t: floorT };
      }
      const a = tMax[0] < tMax[1] ? (tMax[0] < tMax[2] ? 0 : 2) : (tMax[1] < tMax[2] ? 1 : 2);
      t = tMax[a];
      if (a === 0) x += step[0]; else if (a === 1) y += step[1]; else z += step[2];
      tMax[a] += tDelta[a];
      normal = [0, 0, 0]; normal[a] = -step[a];
      if (t > 5000) break;
    }
    return null;
  }

  // precise hit on part models (for paint slots) and link segments
  pickMesh(clientX, clientY, groups = ['parts']) {
    const rc = this.ray(clientX, clientY);
    const objs = groups.map((g) => this.groups[g]);
    const hits = rc.intersectObjects(objs, true);
    return hits[0] || null;
  }

  pickMarker(clientX, clientY, px = 14) {
    if (!this.markerList) return null;
    const r = this.renderer.domElement.getBoundingClientRect();
    let best = null, bd = px * px;
    for (const m of this.markerList) {
      const p = m.p.clone().project(this.camera);
      if (p.z > 1) continue;
      const sx = (p.x + 1) / 2 * r.width + r.left, sy = (1 - p.y) / 2 * r.height + r.top;
      const dd = (sx - clientX) ** 2 + (sy - clientY) ** 2;
      if (dd < bd) { bd = dd; best = m; }
    }
    return best;
  }

  pickLink(clientX, clientY, px = 8) {
    const inst = this.groups.links.children[0];
    if (!inst || !this.groups.links.visible) return null;
    const r = this.renderer.domElement.getBoundingClientRect();
    const proj = (v) => { const p = v.clone().project(this.camera); return [(p.x + 1) / 2 * r.width + r.left, (1 - p.y) / 2 * r.height + r.top, p.z]; };
    let best = null, bd = px;
    for (const s of inst.userData.segs) {
      const a = proj(s.a), b = proj(s.b);
      if (a[2] > 1 || b[2] > 1) continue;
      const dx = b[0] - a[0], dy = b[1] - a[1], L = dx * dx + dy * dy || 1;
      const t = Math.max(0, Math.min(1, ((clientX - a[0]) * dx + (clientY - a[1]) * dy) / L));
      const dd = Math.hypot(a[0] + dx * t - clientX, a[1] + dy * t - clientY);
      if (dd < bd) { bd = dd; best = s.link; }
    }
    return best;
  }

  // parts whose centre falls in a screen rectangle
  partsInRect(x0, y0, x1, y1) {
    const r = this.renderer.domElement.getBoundingClientRect();
    const out = [];
    for (const [id, { obj }] of this.partObjs) {
      if (!obj.visible) continue;
      const box = new THREE.Box3().setFromObject(obj);
      if (box.isEmpty()) continue;
      const p = box.getCenter(new THREE.Vector3()).project(this.camera);
      if (p.z > 1) continue;
      const sx = (p.x + 1) / 2 * r.width + r.left, sy = (1 - p.y) / 2 * r.height + r.top;
      if (sx >= Math.min(x0, x1) && sx <= Math.max(x0, x1) && sy >= Math.min(y0, y1) && sy <= Math.max(y0, y1)) out.push(id);
    }
    return out;
  }

  screenshot() { this._render(); return this.renderer.domElement.toDataURL('image/png'); }

  setLayer(name, on) {
    this.layers[name] = on;
    if (name === 'parts') this.groups.parts.visible = on;
    if (name === 'frame') this.groups.frame.visible = on;
    if (name === 'plates') this.groups.plates.visible = on;
    if (name === 'links') this.groups.links.visible = on;
    if (name === 'nodes' && this.nodeMesh) this.nodeMesh.visible = on;
    this.dirty = true;
  }
}

export function disposeTree(o) {
  o.traverse((x) => {
    if (x.geometry) x.geometry.dispose();
    if (x.material && x.material.userData && x.material.userData.shared) return;
  });
}
