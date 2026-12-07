// Anymaker Vehicle Builder: app state, history, tools and panels.
import * as THREE from './vendor/three.module.js';
import { api } from './api.js';
import { Catalog, placedGeometry, LINK_KINDS, LINK_SAVE_KEYS, kindOfNodeType, CATEGORY_LABELS } from './core/catalog.js';
import { Creation, emptyVehicle } from './core/creation.js';
import { runChecks, plateProblem } from './core/checks.js';
import { parsePalette } from './core/meshfile.js';
import { modNameForFolder } from './core/fsnames.js';
import { GRID, I3, ROT_X, ROT_Y, ROT_Z, rotMul, rotOf, add, sub, key, eq, rotApply, DIRS } from './core/geom.js';
import * as ops from './core/ops.js';
import * as G from './core/grids.js';
import { route } from './core/router.js';
import { Viewport, NODE_TYPE_COLORS } from './view/viewport.js';
import { MeshLib } from './view/meshlib.js';
import { h, $, $$, icon, modal, topModal, confirmBox, promptBox, toast, contextMenu } from './ui/dom.js';
import { openMcEditor } from './ui/mceditor.js';

const THEMES = {
  workshop: { name: 'Workshop', bg: '#1d2128', grid: '#333a44', gridMajor: '#4a5260' },
  blueprint: { name: 'Blueprint', bg: '#0e2843', grid: '#1d4a76', gridMajor: '#2f6aa3' },
  studio: { name: 'Studio (light)', bg: '#d9dee5', grid: '#bcc4ce', gridMajor: '#9aa4b1' },
};
const CAT_DOT = { engine: '#c0563a', torque: '#8f7a4a', wheel: '#59616b', mechanical: '#7a8a99', control: '#4f7bb5', interface: '#5f9ea0', electric: '#d9b23a', data: '#58b368', sensor: '#9d6fd1', liquid: '#3c86c8', gas: '#9aa3ad', connector: '#6d7f8f', hydraulic: '#b36b3c', light: '#f2e6a0', sound: '#8c6d9e', radio: '#6d8c9e', aircraft: '#a0a8b0', weapon: '#555b52', storage: '#8a6d4a', furniture: '#7c6a58', building: '#8c8c8c', miscellaneous: '#888' };

const S = {
  catalog: new Catalog(), meshes: null, palette: [], view: null,
  cr: null, vi: 0, sel: new Set(), selNodes: [], selLink: null, hoverComp: null,
  tool: 'select', workY: null, stamp: null, stampRot: I3, placeExt: [0, 0, 0],
  mirror: { on: false, axis: 0, plane2: 0 },
  history: [], hIndex: -1, dirty: false, docName: 'my_build', savedName: null,
  settings: {}, favorites: new Set(), recent: [], checks: [],
  paintColor: 21, strutColor: 79, plateColor: 79, plateType: 'basic', strutMode: 'line',
  linkKind: 'auto', linkColor: null, autoRoute: true, catFilter: 'all',
};
window.__S = S; // for debugging in devtools

// ================================================================ boot
async function boot() {
  S.settings = (await api.getSettings()) || {};
  setTheme(S.settings.theme || 'workshop', false);
  S.favorites = new Set(S.settings.favorites || []);
  S.recent = S.settings.recent || [];
  const det = await api.detect();
  if (!det.found) { loading(false); return showSetup(det); }
  loading(true, 'Reading parts from the game…');
  const stockText = await api.readRomText('data/vehicle_component_definitions.json');
  S.catalog.addAll(JSON.parse(stockText).definitions, 'Anymaker');
  let modCount = 0;
  S.items = new Map();
  const addItems = (list) => { for (const it of list || []) if (it && it.id && it.mesh_file) S.items.set(it.id, it); };
  try { addItems(JSON.parse(await api.readRomText('data/inventory_definitions.json')).definitions); } catch (e) { console.warn('items', e); }
  for (const m of await api.listModDefs()) {
    try {
      const d = JSON.parse(m.text);
      addItems(d.definitions);
      const list = (d.definitions || []).filter((x) => x && x.id && (x.zones || x.surfaces));
      modCount += S.catalog.addAll(list, modNameForFolder(m.folder));
    } catch (e) { console.warn('mod defs', m.file, e); }
  }
  const pal = await api.readRom('textures/color_palette.txtr');
  S.palette = pal ? parsePalette(new Uint8Array(pal)) : [];
  if (!S.palette.length) S.palette = Array.from({ length: 85 }, (_, i) => [i * 3, i * 3, i * 3]);
  S.meshes = new MeshLib(api);
  await S.meshes.init();
  S.view = new Viewport($('#view'), { catalog: S.catalog, items: S.items, meshes: S.meshes, palette: () => S.palette, theme: THEMES[S.settings.theme || 'workshop'] });
  bindView();
  bindUI();
  buildPartFilters();
  renderPartList();
  newDoc(true);
  loading(false);
  toast(`${S.catalog.all().length} parts loaded (${modCount} from mods).`, 'ok');
  const auto = localStorage.getItem('vb-autosave');
  if (auto) {
    try {
      const a = JSON.parse(auto);
      if (a.dirty && a.data) {
        if (await confirmBox('Restore unsaved build?', `"${a.name}" had unsaved changes when the builder closed. Bring it back?`, 'Restore')) loadDoc(a.data, a.name, null, true);
      }
    } catch { /* ignore */ }
  }
  setInterval(autosave, 60000);
  if (api.onCloseRequest) api.onCloseRequest(async () => {
    if (!S.dirty || await confirmBox('Unsaved changes', 'Close without saving?', 'Close', true)) { localStorage.removeItem('vb-autosave'); api.closeOk(); }
  });
}

function loading(on, text) { $('#loading').classList.toggle('hide', !on); if (text) $('#loadingText').textContent = text; }

function showSetup(det) {
  const body = h('div', { class: 'setup' },
    h('p', null, "Couldn't find Anymaker. The builder reads the game's part list and models from its install folder."),
    h('p', { style: { color: 'var(--dim)' } }, 'Usually: C:\\Program Files (x86)\\Steam\\steamapps\\common\\Anymaker'));
  modal({ title: 'Find Anymaker', body, buttons: [{ label: 'Pick the game folder', primary: true, onClick: async () => {
    const p = await api.pickFolder('Pick the Anymaker folder (the one with game.exe)');
    if (p) { await api.setSettings({ gameDir: p }); location.reload(); }
    return false;
  } }] });
}

function setTheme(name, save = true) {
  for (const t of Object.keys(THEMES)) document.body.classList.toggle('theme-' + t, t === name);
  if (S.view) S.view.setTheme(THEMES[name]);
  S.settings.theme = name;
  if (save) api.setSettings({ theme: name });
}

// ================================================================ document + history
function vehicle() { return S.cr.vehicles[S.vi]; }

function newDoc(silent) {
  S.cr = new Creation(null);
  S.vi = 0; S.sel.clear(); S.selLink = null; S.selNodes = [];
  S.docName = nextFreeName('my_build'); S.savedName = null;
  S.history = []; S.hIndex = -1;
  commit('New build', true);
  S.dirty = false;
  updateTitle();
  S.view.orbit = { yaw: -0.75, pitch: 0.45, dist: 5 }; S.view.target.set(0, 0.3, 0);
  if (!silent) toast('New build');
}

let creationNames = new Set();
function nextFreeName(base) {
  let n = base, i = 2;
  while (creationNames.has(n)) n = base + '_' + i++;
  return n;
}

function loadDoc(text, name, savedName, dirty) {
  try { S.cr = Creation.fromJSON(text); } catch (e) { toast('That file is not a creation: ' + e.message, 'err', 6000); return; }
  S.vi = biggestVehicle(); S.sel.clear(); S.selLink = null; S.selNodes = [];
  S.docName = name; S.savedName = savedName; liveStamp = null;
  S.history = []; S.hIndex = -1;
  commit('Open', true);
  S.dirty = !!dirty;
  updateTitle();
  frameAll();
}

// live link: when the open creation's file changes on disk (another program, or Claude editing it),
// reload it in place and keep the camera, so you can watch a build being made
let liveStamp = null;
async function noteSaved() { if (S.savedName) liveStamp = await api.statCreation(S.savedName).catch(() => null); }
async function livePoll() {
  if (!S.savedName || livePoll.busy) return;
  livePoll.busy = true;
  try {
    const st = await api.statCreation(S.savedName);
    if (!st) return;
    if (!liveStamp) { liveStamp = st; return; }
    if (st.mtime === liveStamp.mtime && st.size === liveStamp.size) return;
    liveStamp = st;
    if (S.dirty) { toast(`"${S.savedName}" changed on disk. Save or undo your edits to see the new version.`, 'warn', 5000); return; }
    const r = await api.readCreation(S.savedName, false);
    let cr; try { cr = Creation.fromJSON(r.data); } catch { return; } // half-written file: next poll
    const V = S.view, cam = { t: V.target.clone(), o: { ...V.orbit } };
    const vi = Math.min(S.vi, cr.vehicles.length - 1);
    S.cr = cr; S.vi = vi < 0 ? 0 : vi;
    S.sel = new Set([...S.sel].filter((id) => S.cr.allParts(vehicle()).some((c) => c.id === id))); S.selLink = null; S.selNodes = [];
    commit('Live update', true);
    S.dirty = false; updateTitle();
    V.target.copy(cam.t); Object.assign(V.orbit, cam.o); V.dirty = true;
    $('#stMsg').textContent = 'Live update ' + new Date().toLocaleTimeString();
  } catch { /* file busy */ } finally { livePoll.busy = false; }
}
setInterval(livePoll, 700);

function biggestVehicle() {
  let best = 0, bn = -1;
  S.cr.vehicles.forEach((v, i) => { const n = S.cr.allParts(v).length + v.edges.length; if (n > bn) { bn = n; best = i; } });
  return best;
}

// record the current state as one undo step and refresh everything
function commit(label, initial) {
  const snap = S.cr.toData();
  S.history = S.history.slice(0, S.hIndex + 1);
  S.history.push({ label, snap, vi: S.vi });
  if (S.history.length > 200) S.history.shift();
  S.hIndex = S.history.length - 1;
  if (!initial) { S.dirty = true; updateTitle(); }
  refreshAll();
}

function restore(i) {
  const st = S.history[i];
  S.cr = Creation.fromJSON(st.snap);
  S.vi = Math.min(st.vi, S.cr.vehicles.length - 1);
  S.hIndex = i;
  const ids = new Set(S.cr.allParts(vehicle()).map((c) => c.id));
  S.sel = new Set([...S.sel].filter((id) => ids.has(id)));
  S.selLink = null;
  S.dirty = true; updateTitle();
  refreshAll();
}
function undo() { if (S.hIndex > 0) { const l = S.history[S.hIndex].label; restore(S.hIndex - 1); status('Undid: ' + l); } }
function redo() { if (S.hIndex < S.history.length - 1) { restore(S.hIndex + 1); status('Redid: ' + S.history[S.hIndex].label); } }

function updateTitle() {
  $('#docName').value = S.docName;
  $('#dirtyDot').classList.toggle('on', S.dirty);
  document.title = (S.dirty ? '• ' : '') + S.docName + ' - Anymaker Vehicle Builder';
}

function autosave() {
  if (!S.cr || !S.dirty) return;
  try { localStorage.setItem('vb-autosave', JSON.stringify({ name: S.docName, data: S.cr.toData(), dirty: true, t: Date.now() })); } catch { /* full */ }
}

let refreshQueued = false;
function refreshAll() {
  if (refreshQueued) return;
  refreshQueued = true;
  requestAnimationFrame(() => {
    refreshQueued = false;
    const v = vehicle();
    S.view.syncParts(S.cr, S.vi);
    S.view.syncFrame(S.cr, S.vi, S.selNodes);
    S.view.syncLinks(S.cr, S.vi, S.selLink);
    S.view.showSelection(S.cr, S.vi, S.sel);
    S.view._hoverId = undefined; S.view.showHover(S.cr, S.vi, S.hoverComp && !S.sel.has(S.hoverComp) && (S.tool === "select" || S.tool === "paint") ? S.hoverComp : null);
    floorToBuild();
    runChecksSoon();
    renderInspector();
    renderOutline();
    renderStatus();
    if (S.tool === 'link') S.view.showNodeMarkers(S.cr, S.vi, S.linkKind === 'auto' ? (linkState.a ? kindOfNodeType(linkState.a.n.type) : null) : S.linkKind, linkState.a && linkState.a.c.id + ':' + linkState.a.n.idx);
    if (S.mirror.on) S.view.showMirrorPlane(S.mirror.axis, S.mirror.plane2 / 2, true);
  });
}

function floorToBuild() {
  // the floor sits under the lowest thing in the build (or row 0)
  const v = vehicle();
  let lo = Infinity, x0 = Infinity, x1 = -Infinity, z0 = Infinity, z1 = -Infinity;
  const grow = (p) => { lo = Math.min(lo, p[1]); x0 = Math.min(x0, p[0]); x1 = Math.max(x1, p[0]); z0 = Math.min(z0, p[2]); z1 = Math.max(z1, p[2]); };
  for (const n of v.nodes) grow(n.pos);
  for (const c of S.cr.parts(v)) { const p = c.pos || [0, 0, 0]; grow([p[0], p[1] - 3, p[2]]); }
  const cx = lo === Infinity ? 0 : (x0 + x1) / 2, cz = lo === Infinity ? 0 : (z0 + z1) / 2;
  if (S.workY != null && S.tool !== 'select') S.view.setFloor(S.workY, cx, cz);
  else if (lo === Infinity) S.view.setFloor(0);
  else S.view.setFloor(Math.min(0, Math.floor(lo)), cx, cz);
}

let checkTimer = 0;
function runChecksSoon() {
  clearTimeout(checkTimer);
  checkTimer = setTimeout(() => {
    try { S.checks = runChecks(S.cr, S.catalog, S.vi); } catch (e) { console.error(e); S.checks = []; }
    renderChecks();
  }, 120);
}

// ================================================================ parts list
function buildPartFilters() {
  const srcs = [...new Set(S.catalog.all().map((d) => d.source))].sort((a, b) => (a === 'Anymaker' ? -1 : b === 'Anymaker' ? 1 : a.localeCompare(b)));
  const sf = $('#sourceFilter');
  sf.innerHTML = '';
  sf.append(h('option', { value: '' }, 'All parts'), ...srcs.map((s) => h('option', { value: s }, s === 'Anymaker' ? 'Vanilla (Anymaker)' : s)), h('option', { value: '@mods' }, 'All modded parts'));
  const cats = [...new Set(S.catalog.all().map((d) => d.category))];
  const order = Object.keys(CATEGORY_LABELS);
  cats.sort((a, b) => order.indexOf(a) - order.indexOf(b));
  const chips = $('#catChips');
  chips.innerHTML = '';
  const mk = (k, label) => h('span', { class: 'chip' + (S.catFilter === k ? ' on' : ''), onclick: () => { S.catFilter = k; buildPartFilters(); renderPartList(); } }, label);
  const rest = [...cats.filter((c) => c !== 'building' && c !== 'furniture'), 'furniture'];
  // keep the list short: the first few categories, the rest behind "More"
  const SHOW = 6, open = S.chipsOpen || rest.indexOf(S.catFilter) >= SHOW;
  const shown = open ? rest : rest.slice(0, SHOW);
  chips.append(mk('all', 'All'), mk('fav', '★ Favourites'), mk('recent', 'Recent'), ...shown.map((c) => mk(c, CATEGORY_LABELS[c] || c)));
  if (rest.length > SHOW) chips.append(h('span', { class: 'chip more', onclick: () => { S.chipsOpen = !open; buildPartFilters(); } }, open ? 'Less ▴' : `More (${rest.length - SHOW}) ▾`));
}

function partMatches(d, q) {
  if (!q) return true;
  const t = d.searchText();
  return q.split(/\s+/).every((w) => t.includes(w));
}

function renderPartList() {
  const q = $('#partSearch').value.trim().toLowerCase();
  const src = $('#sourceFilter').value;
  const showB = $('#showBuilding').checked;
  let defs = S.catalog.all().filter((d) => !d.missing);
  if (src === '@mods') defs = defs.filter((d) => d.source !== 'Anymaker'); else if (src) defs = defs.filter((d) => d.source === src);
  if (!showB && !q) defs = defs.filter((d) => !d.isBuilding || d.category !== 'building');
  if (!showB && !q && S.catFilter !== 'furniture') defs = defs.filter((d) => !(d.cls === 'inventory' || (d.isBuilding && d.category === 'furniture')));
  if (S.catFilter === 'fav') defs = defs.filter((d) => S.favorites.has(d.id));
  else if (S.catFilter === 'recent') defs = S.recent.map((id) => S.catalog.get(id)).filter(Boolean);
  else if (S.catFilter !== 'all') defs = defs.filter((d) => d.category === S.catFilter);
  defs = defs.filter((d) => partMatches(d, q));
  const rank = (d) => { const n = d.name.toLowerCase(); return n === q ? 0 : n.startsWith(q) ? 1 : n.includes(q) ? 2 : d.id.includes(q) ? 3 : 4; };
  if (q) defs.sort((a, b) => rank(a) - rank(b) || a.name.localeCompare(b.name));
  const list = $('#partList');
  list.innerHTML = '';
  if (!defs.length) { list.append(h('div', { class: 'empty' }, S.catFilter === 'fav' ? 'Star parts to keep them here.' : 'No parts match.')); return; }
  const groups = new Map();
  for (const d of defs) { const k = S.catFilter === 'recent' ? 'Recent' : (CATEGORY_LABELS[d.category] || d.category); if (!groups.has(k)) groups.set(k, []); groups.get(k).push(d); }
  const frag = document.createDocumentFragment();
  if (q) { frag.append(h('div', { class: 'cat-title' }, defs.length + ' found')); for (const d of defs) frag.append(partRow(d)); list.append(frag); return; }
  for (const [g, arr] of groups) {
    if (S.catFilter === 'all' || S.catFilter === 'fav') frag.append(h('div', { class: 'cat-title' }, g + ' · ' + arr.length));
    if (S.catFilter !== 'recent') arr.sort((a, b) => a.name.localeCompare(b.name));
    for (const d of arr) frag.append(partRow(d));
  }
  list.append(frag);
}

function partRow(d) {
  const on = S.stamp && S.stamp.parts.length === 1 && S.stamp.parts[0].did === d.id && S.tool === 'place';
  const star = h('i', { class: 'ic ic-star star' + (S.favorites.has(d.id) ? ' on' : ''), title: 'Favourite', onclick: (e) => { e.stopPropagation(); toggleFav(d.id); } });
  const meta = [d.id];
  if (d.stretchable) meta.push('stretch');
  const row = h('div', { class: 'part-row' + (on ? ' on' : ''), title: d.name + (d.description ? '\n\n' + d.description : '') + '\n\nid: ' + d.id, onclick: () => pickPart(d.id) },
    h('span', { class: 'dot', style: { background: CAT_DOT[d.category] || '#888' } }),
    h('div', { class: 'nm' }, h('div', null, d.name), h('div', { class: 'meta' }, meta.join(' · '))),
    d.tier != null && d.tier >= 0 ? h('span', { class: 'badge tier', title: 'Tech tier (loot level)' }, 'T' + d.tier) : null,
    d.source !== 'Anymaker' ? h('span', { class: 'badge mod', title: 'From ' + d.source }, shortSrc(d.source)) : null,
    star);
  return row;
}
const shortSrc = (s) => ({ AnyVehicleOverhaul: 'AVO', AnyAeronautics: 'Aero' }[s] || s.replace(/^Any/, ''));

function toggleFav(id) {
  if (S.favorites.has(id)) S.favorites.delete(id); else S.favorites.add(id);
  api.setSettings({ favorites: [...S.favorites] });
  renderPartList();
}

function pickPart(id) {
  const d = S.catalog.get(id);
  if (!d) return;
  S.stamp = { parts: [{ did: id, pos: [0, 0, 0], rot: d.defaultRotation(), ext: [0, 0, 0] }], links: [] };
  S.stampRot = I3;
  S.recent = [id, ...S.recent.filter((x) => x !== id)].slice(0, 30);
  api.setSettings({ recent: S.recent });
  setTool('place');
  renderPartList();
}

// ================================================================ tools
const linkState = { a: null, points: [] };
const strutState = { start: null };
const plateState = { nodes: [] };
const boxState = { on: false };

function setTool(t) {
  if (S.tool === 'link' && t !== 'link') { linkState.a = null; linkState.points = []; S.view.clearOverlay('markers'); }
  strutState.start = null; plateState.nodes = [];
  S.tool = t;
  for (const b of $$('.tool')) b.classList.toggle('active', b.dataset.tool === t);
  S.view.setGhost(null);
  S.view.clearOverlay('preview');
  S.view.setLayer('nodes', t === 'strut' || t === 'plate' || !!S.settings.showNodes);
  renderToolOptions();
  updateHint();
  refreshAll();
}

function renderToolOptions() {
  const box = $('#toolOptions');
  box.innerHTML = '';
  const seg = (items, cur, set) => h('div', { class: 'seg' }, items.map(([k, label]) => h('button', { class: cur === k ? 'on' : '', onclick: () => { set(k); renderToolOptions(); updateHint(); } }, label)));
  const colorPick = (cur, set, label = 'Colour') => h('div', { class: 'opt' }, label, h('span', { class: 'swatch on', style: { background: palCss(cur) }, title: 'Pick colour', onclick: (e) => paletteMenu(e.clientX, e.clientY, (i) => { set(i); renderToolOptions(); }) }));
  const heightOpt = () => h('div', { class: 'opt', title: 'Height of the build grid (PgUp / PgDn, G = ground)' }, 'Build height',
    h('button', { class: 'btn', style: { height: '26px', padding: '0 8px' }, onclick: () => setWorkY((S.workY ?? Math.round(S.view.floorY + 0.5)) - 1) }, '−'),
    h('b', { style: { minWidth: '54px', textAlign: 'center', color: 'var(--text)' } }, S.workY == null ? 'ground' : (S.workY * GRID).toFixed(2) + ' m'),
    h('button', { class: 'btn', style: { height: '26px', padding: '0 8px' }, onclick: () => setWorkY((S.workY ?? Math.round(S.view.floorY + 0.5)) + 1) }, '+'),
    S.workY != null ? h('button', { class: 'btn', style: { height: '26px' }, onclick: () => setWorkY(null) }, 'Ground') : null);
  if (S.tool === 'strut' || S.tool === 'place') queueMicrotask(() => box.append(heightOpt()));
  if (S.tool === 'place' && S.stamp) {
    const p0 = S.stamp.parts[0]; const d = S.catalog.get(p0.did);
    box.append(h('div', { class: 'opt' }, h('b', { style: { color: 'var(--text)' } }, S.stamp.parts.length > 1 ? `${S.stamp.parts.length} parts` : d ? d.name : p0.did)));
    if (S.stamp.parts.length === 1 && d && d.stretchable) {
      const axes = [0, 1, 2].filter((a) => d.modes[a] === 'stretch' || d.modes[a] === 'tile');
      for (const a of axes) {
        const max = d.extMax ? d.extMax[a] : 40, step = d.modes[a] === 'tile' ? (d.interval[a] || 1) : 1;
        const r = h('input', { type: 'range', min: 0, max, step, value: p0.ext[a] || 0, style: { width: '110px' }, oninput: (e) => { p0.ext[a] = +e.target.value; val.textContent = p0.ext[a]; S.view._ghostSig = null; hoverAgain(); } });
        const val = h('span', null, p0.ext[a] || 0);
        box.append(h('div', { class: 'opt' }, 'Length ' + 'XYZ'[a], r, val));
      }
    }
  } else if (S.tool === 'strut') {
    box.append(h('div', { class: 'opt' }, 'Draw', seg([['line', 'Struts'], ['rect', 'Rectangle'], ['box', 'Box']], S.strutMode, (k) => { S.strutMode = k; strutState.start = null; })));
    box.append(colorPick(S.strutColor, (i) => { S.strutColor = i; }));
  } else if (S.tool === 'plate') {
    box.append(h('div', { class: 'opt' }, 'Type', seg([['basic', 'Plate'], ['window', 'Window'], ['hatch', 'Hatch'], ['opening', 'Opening']], S.plateType, (k) => { S.plateType = k; })));
    box.append(colorPick(S.plateColor, (i) => { S.plateColor = i; }));
    box.append(h('button', { class: 'btn', onclick: () => autoPlate() }, 'Fill selected corners'));
  } else if (S.tool === 'link') {
    box.append(h('div', { class: 'opt' }, 'Type', seg([['auto', 'Any'], ['mechanical', 'Mechanical'], ['electric', 'Electric'], ['data', 'Data'], ['liquid', 'Liquid'], ['gas', 'Gas'], ['belt', 'Belt']], S.linkKind, (k) => { S.linkKind = k; linkState.a = null; refreshAll(); })));
    box.append(colorPick(S.linkColor ?? -1, (i) => { S.linkColor = i; }, 'Colour'));
    box.append(h('button', { class: 'btn', style: { height: '26px' }, onclick: () => { S.linkColor = null; renderToolOptions(); } }, 'Colour by type'));
    box.append(h('label', { class: 'chk' }, h('input', { type: 'checkbox', checked: S.autoRoute, onchange: (e) => { S.autoRoute = e.target.checked; } }), 'Auto-route with square bends'));
  } else if (S.tool === 'paint') {
    box.append(h('div', { class: 'opt' }, 'Colour'), h('div', { class: 'palette', style: { width: '560px' } }, S.palette.map((p, i) => h('span', { class: 'swatch' + (i === S.paintColor ? ' on' : ''), title: 'Colour ' + i, style: { background: palCss(i) }, onclick: () => { S.paintColor = i; renderToolOptions(); } }))));
  } else if (S.tool === 'select' && S.sel.size) {
    box.append(h('div', { class: 'opt' }, `${S.sel.size} selected`), h('button', { class: 'btn', onclick: () => rotateSelection(ROT_Y) }, 'Turn'), h('button', { class: 'btn', onclick: () => mirrorSelection() }, 'Mirror copy'), h('button', { class: 'btn', onclick: () => copySel(true) }, 'Duplicate'), h('button', { class: 'btn danger', onclick: () => deleteSelection() }, 'Delete'));
  }
}

function palCss(i) { const p = S.palette[i]; return p ? `rgb(${p[0]},${p[1]},${p[2]})` : 'repeating-linear-gradient(45deg,#666 0 4px,#444 4px 8px)'; }

function paletteMenu(x, y, onPick) {
  const old = $('.menu'); if (old) old.remove();
  const m = h('div', { class: 'menu', style: { left: x + 'px', top: y + 'px', width: '330px' } }, h('div', { class: 'palette' }, S.palette.map((p, i) => h('span', { class: 'swatch', title: 'Colour ' + i, style: { background: palCss(i) }, onclick: () => { m.remove(); onPick(i); } }))));
  document.body.append(m);
  const r = m.getBoundingClientRect();
  if (r.right > innerWidth) m.style.left = (innerWidth - r.width - 8) + 'px';
  if (r.bottom > innerHeight) m.style.top = (innerHeight - r.height - 8) + 'px';
  setTimeout(() => document.addEventListener('mousedown', function off(e) { if (!m.contains(e.target)) { m.remove(); document.removeEventListener('mousedown', off); } }), 0);
}

const HINTS = {
  select: '<b>Click</b> select · <b>Shift</b> add · <b>Drag</b> box select · <kbd>←↑→↓</kbd><kbd>PgUp</kbd><kbd>PgDn</kbd> move · <kbd>Q</kbd><kbd>E</kbd> turn · <kbd>Del</kbd> delete · <kbd>Ctrl</kbd>+<kbd>D</kbd> duplicate',
  place: '<b>Click</b> place · <kbd>Q</kbd><kbd>E</kbd> turn · <kbd>R</kbd> tip · <kbd>T</kbd> roll · <kbd>[</kbd><kbd>]</kbd> length · <kbd>PgUp</kbd><kbd>PgDn</kbd> build height · <b>Right-click</b> part to delete',
  strut: '<b>Click</b> to start, <b>click</b> again to add a strut · hold <kbd>Shift</kbd> to go up / down · <kbd>PgUp</kbd><kbd>PgDn</kbd> build height (<kbd>G</kbd> ground) · <kbd>Esc</kbd> ends the chain · <kbd>Ctrl</kbd>+<b>click</b> deletes',
  plate: '<b>Click corners</b> in order, click the first again (or <kbd>Enter</kbd>) to close · missing struts are added · <b>Right-click</b> a plate to delete',
  link: '<b>Click</b> a connection dot, <b>click</b> empty spots for bends, then <b>click</b> the other end · <b>Click</b> a pipe/wire to select · <kbd>Del</kbd> delete',
  paint: '<b>Click</b> part, strut or plate to paint · <kbd>Shift</kbd>+<b>click</b> paints only that spot of a part · <kbd>Alt</kbd>+<b>click</b> picks a colour',
};
function updateHint() { $('#hint').innerHTML = HINTS[S.tool] || ''; }

// ---------------------------------------------------------------- pointer handling
let lastMove = null;
function bindView() {
  const V = S.view;
  V.onPointerMove = (e) => { lastMove = { clientX: e.clientX, clientY: e.clientY, shiftKey: e.shiftKey, ctrlKey: e.ctrlKey, altKey: e.altKey }; onHover(e); };
  V.onPointerDown = (e) => onDown(e);
  V.onPointerUp = (e) => onUp(e);
  V.onRightClick = (e) => onRight(e);
  V.renderer.domElement.addEventListener('pointerleave', () => { S.view.setGhost(null); });
}
function hoverAgain() { if (lastMove) onHover(lastMove); }

function placeAnchor(hit) {
  if (!hit) return null;
  return hit.floor ? add(hit.cell, [0, 1, 0]) : add(hit.cell, hit.normal);
}

// position stamp parts so they sit against the face that was hit
function stampPlacement(hit) {
  const anchor = placeAnchor(hit);
  if (!anchor) return null;
  return stampPlacementAt(anchor, hit.normal);
}

// where a placement lands when it targets an angled plate (or a part already on one):
// { grid, anchor, normal } in that grid's own cells, or null for the normal grid
function angledTarget(hit, e) {
  if (!hit || hit.floor) return null;
  const v = vehicle();
  const ray = S.view.ray(e.clientX, e.clientY).ray, rd = [ray.direction.x, ray.direction.y, ray.direction.z];
  if (hit.sub) {
    const c = ops.partById(S.cr, v, hit.compId);
    if (!c || !c._grid) return null;
    const g = c._grid;
    const inside = toLocalRound(g, [0, 1, 2].map((a) => hit.pointCells[a] + rd[a] * 0.05));
    const ln = G.dirToLocal(g, hit.normalF);
    const ax = [0, 1, 2].reduce((b, i) => (Math.abs(ln[i]) > Math.abs(ln[b]) ? i : b), 0);
    const n = [0, 0, 0]; n[ax] = Math.sign(ln[ax]);
    return { grid: g, anchor: add(inside, n), normal: n };
  }
  if (hit.frame && hit.frame.plate) {
    const plate = v.plates.find((p) => p.id === hit.frame.plate);
    const N = new Map(v.nodes.map((n) => [n.id, n.pos]));
    const pts = plate ? plate.nodes.map((id) => N.get(id)).filter(Boolean) : [];
    let dir = pts.length >= 3 && G.plateDir(pts);
    if (!dir || G.isAxisDir(dir)) return null;
    if (G.dot(dir, rd) > 0) dir = dir.map((x) => -x); // the side facing the camera
    let grid = G.consistentGrid(pts[0], dir);
    grid = v.grids.find((x) => G.sameGrid(x, grid)) || grid;
    // exact point where the ray meets the plate
    const o = [ray.origin.x / GRID, ray.origin.y / GRID, ray.origin.z / GRID];
    const tt = G.dot(dir, [0, 1, 2].map((a) => pts[0][a] - o[a])) / G.dot(dir, rd);
    const w = [0, 1, 2].map((a) => o[a] + rd[a] * tt);
    const l = G.toLocal(grid, w);
    return { grid, anchor: [Math.round(l[0]), 0, Math.round(l[2])], normal: [0, 1, 0] };
  }
  return null;
}
function toLocalRound(g, w) { return G.toLocal(g, w).map(Math.round); }

function stampPlacementAt(anchor, n) {
  const parts = S.stamp.parts.map((p) => ({ ...p, pos: rotApply(S.stampRot, p.pos), rot: rotMul(S.stampRot, p.rot || I3) }));
  const cells = [];
  for (const p of parts) { const d = S.catalog.get(p.did) || S.catalog.unknown(p.did); for (const c of placedGeometry(d, { pos: p.pos, rot: p.rot, ext: p.ext }).cells) cells.push(c); }
  const lo = [1e9, 1e9, 1e9], hi = [-1e9, -1e9, -1e9];
  for (const c of cells) for (let a = 0; a < 3; a++) { lo[a] = Math.min(lo[a], c[a]); hi[a] = Math.max(hi[a], c[a]); }
  const shift = [0, 0, 0];
  const single = parts.length === 1;
  for (let a = 0; a < 3; a++) {
    if (n[a] > 0) shift[a] = anchor[a] - lo[a];
    else if (n[a] < 0) shift[a] = anchor[a] - hi[a];
    else shift[a] = single ? anchor[a] : anchor[a] - Math.round((lo[a] + hi[a]) / 2);
  }
  return parts.map((p) => ({ ...p, pos: add(p.pos, shift) }));
}

function onHover(e) {
  const V = S.view;
  if (boxState.on) {
    const b = $('#boxSel'), r = $('#viewWrap').getBoundingClientRect();
    Object.assign(b.style, { display: 'block', left: Math.min(boxState.x, e.clientX) - r.left + 'px', top: Math.min(boxState.y, e.clientY) - r.top + 'px', width: Math.abs(e.clientX - boxState.x) + 'px', height: Math.abs(e.clientY - boxState.y) + 'px' });
    return;
  }
  const hit = V.pick(e.clientX, e.clientY);
  $('#stCell').textContent = hit ? 'Cell ' + (hit.floor ? add(hit.cell, [0, 1, 0]) : hit.cell).join(', ') : '';
  if (S.tool === 'place' && S.stamp) {
    const at = angledTarget(hit, e);
    const placed = at ? stampPlacementAt(at.anchor, at.normal) : stampPlacement(hit);
    if (!placed) { V.setGhost(null); return; }
    const occ = at ? ops.gridOccupancy(S.cr, vehicle(), S.catalog, at.grid) : ops.occupancy(S.cr, vehicle(), S.catalog);
    let ok = placed.every((p) => ops.fits(S.catalog, occ, S.catalog.get(p.did) || S.catalog.unknown(p.did), p));
    const grid = at ? at.grid : null;
    for (const p of placed) p.grid = grid;
    const p0 = placed[0];
    if (placed.length === 1) { V._groupSig = null; } else V._ghostSig = 'group';
    if (placed.length === 1) V.setGhost(S.catalog.get(p0.did), { _did: p0.did, _grid: grid, pos: p0.pos, rot: p0.rot, ext: p0.ext, colors: S.stamp.parts[0].extra && S.stamp.parts[0].extra.colors }, ok);
    else setGroupGhost(placed, ok);
    if (at) $('#stCell').textContent = 'On angled plate · ' + at.anchor.join(', ');
    S.pendingPlace = { placed, ok };
  } else if (S.tool === 'strut') {
    V.clearOverlay('preview');
    const p = strutPoint(hit, e);
    if (!p) return;
    V.addOverlayCells([p], 0xffd34d, 'preview', 0.5);
    // drop line to the floor so the height reads clearly in empty space
    const fy = Math.round(V.floorY + 0.5);
    if (p[1] > fy) { V.addOverlayLine([cellV(p), cellV([p[0], fy, p[2]])], 0x8899aa, 'preview', true); V.addOverlayCells([[p[0], fy, p[2]]], 0x8899aa, 'preview', 0.15); }
    $('#stCell').textContent = 'Corner ' + p.join(', ') + (strutState.start ? '  ·  length ' + (Math.hypot(...sub(p, strutState.start)) * GRID).toFixed(2) + ' m' : '');
    if (strutState.start) {
      if (S.strutMode === 'line') V.addOverlayLine([cellV(strutState.start), cellV(p)], 0xffd34d, 'preview');
      else for (const [a, b] of strutShapeEdges(strutState.start, p)) V.addOverlayLine([cellV(a), cellV(b)], 0xffd34d, 'preview');
    }
  } else if (S.tool === 'plate') {
    V.clearOverlay('preview');
    const v = vehicle();
    const nid = hit && hit.nodeId;
    const pts = plateState.nodes.map((id) => v.nodes.find((n) => n.id === id)).filter(Boolean).map((n) => cellV(n.pos));
    if (nid) { const n = v.nodes.find((x) => x.id === nid); V.addOverlayCells([n.pos], 0xffd34d, 'preview', 0.6); pts.push(cellV(n.pos)); }
    if (pts.length > 1) V.addOverlayLine(pts, 0x6dd3ff, 'preview');
  } else if (S.tool === 'link') {
    V.clearOverlay('preview');
    const m = V.pickMarker(e.clientX, e.clientY);
    $('#stMsg').textContent = m ? `${partLabel(m.c)} · ${m.n.id || m.n.type} (${m.kind})` : '';
    if (linkState.a) {
      const pts = [V.nodeWorld(S.cr, S.vi, linkState.a.c, linkState.a.n.idx), ...linkState.points.map(cellV)];
      if (m) pts.push(m.p); else if (hit) pts.push(cellV(placeAnchor(hit)));
      V.addOverlayLine(pts, NODE_TYPE_COLORS[linkState.a.n.type] || 0xffffff, 'preview', true);
    }
  } else if (S.tool === 'select' || S.tool === 'paint') {
    const id = hit && hit.compId;
    if (id !== S.hoverComp) { S.hoverComp = id; const c = id && ops.partById(S.cr, vehicle(), id); $('#stMsg').textContent = c ? partLabel(c) : ''; }
    V.showHover(S.cr, S.vi, id && !S.sel.has(id) ? id : null);
  }
  if (S.tool !== 'select' && S.tool !== 'paint') V.showHover(S.cr, S.vi, null);
}

function setGroupGhost(placed, ok) {
  const sig = JSON.stringify(placed.map((p) => [p.did, p.pos, p.rot, p.ext, p.grid && [p.grid.origin, p.grid.dir]])) + ok;
  if (S.view._groupSig === sig) return;
  S.view._groupSig = sig;
  S.view._ghostToken = (S.view._ghostToken || 0) + 1;
  const gg = S.view.groups.ghost;
  for (const ch of [...gg.children]) gg.remove(ch);
  S.view._ghostSig = 'group';
  for (const p of placed) S.view.addGhostCopy(S.catalog.get(p.did) || S.catalog.unknown(p.did), { _did: p.did, _grid: p.grid || null, pos: p.pos, rot: p.rot, ext: p.ext }, ok);
}

const cellV = (c) => new THREE.Vector3(c[0] * GRID, c[1] * GRID, c[2] * GRID);

function partLabel(c) { const d = S.catalog.get(c._did); return (c.user_defined_alias ? c.user_defined_alias + ' · ' : '') + (d ? d.name : c._did); }

function onDown(e) {
  if (e.button !== 0) return;
  const V = S.view;
  const hit = V.pick(e.clientX, e.clientY);
  if (S.tool === 'select') {
    const link = !hit || !hit.compId ? V.pickLink(e.clientX, e.clientY) : null;
    if (link) { S.selLink = link; S.sel.clear(); refreshAll(); switchTab('inspect'); return; }
    if (hit && hit.compId) {
      if (e.shiftKey) S.sel.add(hit.compId);
      else if (e.ctrlKey) { if (S.sel.has(hit.compId)) S.sel.delete(hit.compId); else S.sel.add(hit.compId); }
      else { S.sel = new Set([hit.compId]); }
      S.selLink = null; S.selNodes = [];
      refreshAll(); renderToolOptions(); switchTab('inspect');
    } else if (hit && hit.nodeId && S.settings.showNodes) {
      S.selNodes = [hit.nodeId]; S.sel.clear(); refreshAll();
    } else {
      boxState.on = true; boxState.x = e.clientX; boxState.y = e.clientY; boxState.add = e.shiftKey;
    }
  } else if (S.tool === 'place') {
    if (!S.pendingPlace) return;
    if (!S.pendingPlace.ok) { toast("Something's in the way there.", 'err', 1800); return; }
    placeStamp(S.pendingPlace.placed);
  } else if (S.tool === 'strut') {
    if (e.ctrlKey) return deleteFrameAt(hit);
    const p = strutPoint(hit, e);
    if (!p) return;
    if (!strutState.start) { strutState.start = p; return; }
    if (eq(p, strutState.start)) return;
    const v = vehicle();
    let n = 0;
    const edges = S.strutMode === 'line' ? [[strutState.start, p]] : strutShapeEdges(strutState.start, p);
    for (const [a, b] of edges) {
      if (ops.addEdge(S.cr, v, a, b, S.strutColor)) n++;
      if (S.mirror.on) { const ma = mirrorCell(a), mb = mirrorCell(b); if (!(eq(ma, a) && eq(mb, b))) if (ops.addEdge(S.cr, v, ma, mb, S.strutColor)) n++; }
    }
    if (S.strutMode === 'line') strutState.start = p; else strutState.start = null;
    if (n) commit(n === 1 ? 'Add strut' : `Add ${n} struts`);
  } else if (S.tool === 'plate') {
    const nid = hit && hit.nodeId;
    if (!nid) { toast('Click a strut corner (yellow dot).', '', 1800); return; }
    if (plateState.nodes.length >= 3 && nid === plateState.nodes[0]) return finishPlate();
    if (plateState.nodes.includes(nid)) return;
    plateState.nodes.push(nid);
    S.selNodes = [...plateState.nodes];
    S.view.syncFrame(S.cr, S.vi, S.selNodes);
  } else if (S.tool === 'link') {
    const m = V.pickMarker(e.clientX, e.clientY);
    if (m) {
      if (!linkState.a) { linkState.a = m; linkState.points = []; refreshAll(); return; }
      if (m.c.id === linkState.a.c.id && m.n.idx === linkState.a.n.idx) { linkState.a = null; refreshAll(); return; }
      return finishLink(m);
    }
    if (linkState.a && hit) { linkState.points.push(placeAnchor(hit)); onHover(e); return; }
    const link = V.pickLink(e.clientX, e.clientY);
    if (link) { S.selLink = link; S.sel.clear(); refreshAll(); switchTab('inspect'); }
  } else if (S.tool === 'paint') {
    paintAt(e, hit);
  }
}

function onUp(e) {
  if (boxState.on) {
    boxState.on = false;
    $('#boxSel').style.display = 'none';
    if (Math.abs(e.clientX - boxState.x) + Math.abs(e.clientY - boxState.y) < 5) { if (!boxState.add) { S.sel.clear(); S.selLink = null; S.selNodes = []; refreshAll(); renderToolOptions(); } return; }
    const ids = S.view.partsInRect(boxState.x, boxState.y, e.clientX, e.clientY);
    if (!boxState.add) S.sel.clear();
    for (const id of ids) S.sel.add(id);
    S.selLink = null;
    refreshAll(); renderToolOptions();
  }
}

function onRight(e) {
  const V = S.view;
  const hit = V.pick(e.clientX, e.clientY);
  if (S.tool === 'strut' && strutState.start) { strutState.start = null; V.clearOverlay('preview'); return; }
  if (S.tool === 'link' && linkState.a) { linkState.a = null; linkState.points = []; refreshAll(); return; }
  if (S.tool === 'plate' && plateState.nodes.length) { plateState.nodes = []; S.selNodes = []; refreshAll(); return; }
  if (S.tool === 'place' && hit && hit.compId) { deleteParts([hit.compId]); return; }
  if (S.tool === 'plate' && hit && hit.frame && hit.frame.plate) { ops.removePlate(vehicle(), hit.frame.plate); commit('Delete plate'); return; }
  // context menu
  const items = [];
  if (hit && hit.compId) {
    if (!S.sel.has(hit.compId)) { S.sel = new Set([hit.compId]); refreshAll(); }
    const c = ops.partById(S.cr, vehicle(), hit.compId);
    const d = S.catalog.get(c._did);
    items.push({ label: 'Pick this part', icon: 'place', run: () => pickPart(c._did) });
    if (d && d.cls === 'microcontroller') items.push({ label: 'Edit program…', icon: 'code', run: () => editMc(c) });
    items.push({ label: 'Duplicate', icon: 'copy', key: 'Ctrl+D', run: () => copySel(true) });
    items.push({ label: 'Mirror copy', icon: 'mirror', run: () => mirrorSelection() });
    items.push({ label: 'Select all like this', run: () => { S.sel = new Set(S.cr.allParts(vehicle()).filter((x) => x._did === c._did).map((x) => x.id)); refreshAll(); } });
    items.push('-');
    items.push({ label: 'Delete', icon: 'trash', key: 'Del', run: () => deleteSelection() });
  } else if (hit && hit.frame) {
    if (hit.frame.plate) items.push({ label: 'Delete plate', icon: 'trash', run: () => { ops.removePlate(vehicle(), hit.frame.plate); commit('Delete plate'); } });
    items.push({ label: 'Delete strut / corner here', icon: 'trash', run: () => deleteFrameAt(hit) });
  }
  const link = V.pickLink(e.clientX, e.clientY);
  if (link) items.push({ label: 'Delete this ' + LINK_KINDS[kindOfSave(link.save)].label.toLowerCase() + ' link', icon: 'trash', run: () => { ops.removeLink(vehicle(), link.save, link.index); S.selLink = null; commit('Delete link'); } });
  if (items.length) contextMenu(e.clientX, e.clientY, items);
}
const kindOfSave = (s) => Object.keys(LINK_KINDS).find((k) => LINK_KINDS[k].save === s);

// ---------------------------------------------------------------- place
function placeStamp(placed) {
  const v = vehicle();
  const occ = ops.occupancy(S.cr, v, S.catalog);
  const newIds = [];
  const idMap = [];
  placed.forEach((p, i) => {
    const extra = S.stamp.parts[i].extra || null;
    const c = ops.addPart(S.cr, v, p.did, p.pos, p.rot, p.ext, extra, p.grid);
    if (c.user_defined_alias) c.user_defined_alias = ops.uniqueAlias(S.cr, v, c.user_defined_alias, c.id);
    newIds.push(c.id); idMap[i] = c.id;
  });
  for (const l of S.stamp.links || []) {
    const nl = JSON.parse(JSON.stringify(l.link));
    nl.p0.comp = idMap[l.a]; nl.p1.comp = idMap[l.b];
    if (nl.points && placed[l.a].grid) nl.points = []; // bends are world cells; drop them on angled plates
    else if (nl.points) { const shift = sub(placed[l.a].pos, rotApply(S.stampRot, S.stamp.parts[l.a].pos)); nl.points = nl.points.map((pt) => add(rotApply(S.stampRot, pt), shift)); }
    v[l.save].push(nl);
  }
  let twins = 0;
  if (S.mirror.on) {
    for (const id of newIds) {
      const c = ops.partById(S.cr, v, id);
      const m = mirrorTarget(c);
      if (!m || m.same || !mirrorFits(m)) continue;
      addMirrorTwin(c, m);
      twins++;
    }
  }
  commit(placed.length === 1 ? 'Place ' + (S.catalog.get(placed[0].did) || { name: placed[0].did }).name : `Place ${placed.length} parts`);
  if (twins) status(`Placed with ${twins} mirrored`);
  void occ;
}
function mirrorAlias(a) { return a.replace(/Left/g, '\u0001').replace(/Right/g, 'Left').replace(/\u0001/g, 'Right').replace(/_L$/, '_R'); }

function mirrorCell(c) { const r = [...c]; r[S.mirror.axis] = S.mirror.plane2 - c[S.mirror.axis]; return r; }

// ---------------------------------------------------------------- struts
// where the next strut corner goes: snaps to corners, struts and part faces; in empty space it stays
// level with the chain's start (or the build height), and with Shift it goes up/down instead
function strutPoint(hit, e) {
  const start = strutState.start;
  const nodePos = hit && hit.nodeId && (vehicle().nodes.find((x) => x.id === hit.nodeId) || {}).pos;
  if (nodePos) return [...nodePos];
  if (start && e && e.shiftKey) { const c = planeCell(e, 'vertical', start); return c && [start[0], c[1], start[2]]; } // straight up / down
  if (hit && hit.frame) return hit.cell; // on a strut: put the corner there
  if (hit && !hit.floor) return placeAnchor(hit);
  const y = start ? start[1] : (S.workY ?? (hit ? hit.cell[1] + 1 : 0));
  return planeCell(e, 'level', [0, y, 0]) || (hit ? placeAnchor(hit) : null);
}
// grid cell where the mouse ray meets a level plane at through[1], or the upright plane through
// `through` that faces the camera most
function planeCell(e, kind, through) {
  if (!e) return null;
  const ray = S.view.ray(e.clientX, e.clientY).ray;
  let plane;
  if (kind === 'level') plane = new THREE.Plane(new THREE.Vector3(0, 1, 0), -through[1] * GRID);
  else {
    const d = ray.direction;
    const n = Math.abs(d.x) > Math.abs(d.z) ? new THREE.Vector3(1, 0, 0) : new THREE.Vector3(0, 0, 1);
    plane = new THREE.Plane().setFromNormalAndCoplanarPoint(n, cellV(through));
  }
  const hitP = ray.intersectPlane(plane, new THREE.Vector3());
  if (!hitP || hitP.distanceTo(ray.origin) > 60) return null;
  const c = [Math.round(hitP.x / GRID), Math.round(hitP.y / GRID), Math.round(hitP.z / GRID)];
  if (kind === 'level') c[1] = through[1];
  else if (Math.abs(ray.direction.x) > Math.abs(ray.direction.z)) c[0] = through[0]; else c[2] = through[2];
  return c;
}
function setWorkY(y) {
  S.workY = y;
  refreshAll();
  status(y == null ? 'Build height: ground' : 'Build height: ' + y + ' (' + (y * GRID).toFixed(2) + ' m)');
  renderToolOptions(); hoverAgain();
}
function strutShapeEdges(a, b) {
  const d = sub(b, a);
  const axes = [0, 1, 2].filter((i) => d[i] !== 0);
  if (S.strutMode === 'rect' || axes.length < 3) {
    if (axes.length < 2) return [[a, b]];
    const [i, j] = axes.length === 2 ? axes : [axes[0], axes[1]];
    const c1 = [...a]; c1[i] = b[i];
    const c2 = [...a]; c2[j] = b[j];
    if (axes.length === 3) { c1[axes[2]] = a[axes[2]]; c2[axes[2]] = a[axes[2]]; const bb = [...b]; bb[axes[2]] = a[axes[2]]; return [[a, c1], [c1, bb], [bb, c2], [c2, a]]; }
    return [[a, c1], [c1, b], [b, c2], [c2, a]];
  }
  // box: 12 edges
  const corners = [];
  for (const x of [a[0], b[0]]) for (const y of [a[1], b[1]]) for (const z of [a[2], b[2]]) corners.push([x, y, z]);
  const out = [];
  for (let i = 0; i < 8; i++) for (let j = i + 1; j < 8; j++) { const diff = [0, 1, 2].filter((k) => corners[i][k] !== corners[j][k]).length; if (diff === 1) out.push([corners[i], corners[j]]); }
  return out;
}
function deleteFrameAt(hit) {
  if (!hit || !hit.frame) return;
  const v = vehicle();
  if (hit.frame.node) { ops.removeNodes(v, [hit.frame.node]); if (S.mirror.on) { const n2 = ops.nodeAt(v, mirrorCell(hit.cell)); if (n2) ops.removeNodes(v, [n2.id]); } commit('Delete corner'); return; }
  if (hit.frame.edge !== undefined) {
    const N = new Map(v.nodes.map((n) => [n.id, n]));
    const edges = v.edges.filter((e) => N.has(e.n0) && N.has(e.n1));
    const e = edges[hit.frame.edge];
    if (e) {
      ops.removeEdge(v, e.n0, e.n1);
      if (S.mirror.on) { const a = ops.nodeAt(v, mirrorCell(N.get(e.n0).pos)), b = ops.nodeAt(v, mirrorCell(N.get(e.n1).pos)); if (a && b) ops.removeEdge(v, a.id, b.id); }
      commit('Delete strut');
    }
  } else if (hit.frame.plate) { ops.removePlate(v, hit.frame.plate); commit('Delete plate'); }
}

// ---------------------------------------------------------------- plates
function finishPlate() {
  const v = vehicle();
  const ids = [...plateState.nodes];
  plateState.nodes = []; S.selNodes = [];
  if (ids.length < 3) { refreshAll(); return; }
  const N = new Map(v.nodes.map((n) => [n.id, n.pos]));
  const fakeEdges = new Set(); for (let i = 0; i < ids.length; i++) { const a = ids[i], b = ids[(i + 1) % ids.length]; fakeEdges.add(a < b ? a + ':' + b : b + ':' + a); }
  const why = plateProblem(v, { nodes: ids }, fakeEdges, N);
  if (why && why !== 'BENT') { toast('That plate ' + why + '.', 'err', 3500); refreshAll(); return; }
  ops.addPlate(S.cr, v, ids, S.plateType, S.plateColor);
  if (S.mirror.on) {
    const mids = ids.map((id) => ops.nodeAt(v, mirrorCell(N.get(id))));
    if (mids.every(Boolean) && !mids.every((n, i) => n.id === ids[i])) ops.addPlate(S.cr, v, mids.map((n) => n.id).reverse(), S.plateType, S.plateColor);
  }
  commit(why === 'BENT' ? 'Add plate (bent)' : 'Add plate');
  if (why === 'BENT') toast('Added, but the corners are not on one flat plane.', '', 3000);
}
function autoPlate() {
  if (S.selNodes.length >= 3) { plateState.nodes = [...S.selNodes]; finishPlate(); } else toast('Click 3 or more corners first.');
}

// ---------------------------------------------------------------- links
function finishLink(b) {
  const a = linkState.a;
  const kind = ops.linkKindBetween(a.n, b.n);
  if (!kind) { toast(`Can't join ${a.n.type.replace('_', ' ')} to ${b.n.type.replace('_', ' ')}.`, 'err'); return; }
  const v = vehicle();
  let points = linkState.points;
  if (!points.length && S.autoRoute && kind !== 'belt') points = autoRoute(a, b) || [];
  ops.addLink(v, kind, { comp: a.c.id, idx: a.n.idx, type: a.n.type }, { comp: b.c.id, idx: b.n.idx, type: b.n.type }, points, S.linkColor ?? undefined);
  if (S.mirror.on) {
    const ma = mirrorPartOf(a.c), mb = mirrorPartOf(b.c);
    if (ma && mb && !(ma.id === a.c.id && mb.id === b.c.id)) ops.addLink(v, kind, { comp: ma.id, idx: a.n.idx, type: a.n.type }, { comp: mb.id, idx: b.n.idx, type: b.n.type }, points.map(mirrorCell), S.linkColor ?? undefined);
  }
  linkState.a = null; linkState.points = [];
  commit('Connect ' + LINK_KINDS[kind].label.toLowerCase());
}
// where the mirror copy of a part goes. Parts on angled plates mirror their whole plate grid:
// the grid's origin and direction reflect, and inside it the part flips across its local x
function mirrorTarget(c) {
  const ax = S.mirror.axis, p2 = S.mirror.plane2;
  if (!c._grid) return { ...ops.mirroredComponent(S.catalog, c, ax, p2), grid: null };
  if (ax === 1) return null; // a top/bottom mirror of an angled plate is not supported
  const g = c._grid;
  const o = [...g.origin], d = [...g.dir];
  o[ax] = p2 - o[ax]; d[ax] = -d[ax];
  let grid = { origin: o, dir: d, components: [] };
  const L = { pos: c.pos, rot: c.rot, ext: c.ext };
  Object.defineProperty(L, '_did', { value: c._did });
  const m = ops.mirroredComponent(S.catalog, L, 0, 0);
  const have = vehicle().grids.find((x) => G.sameGrid(x, grid));
  if (have) { m.pos = G.toLocal(have, G.toWorld(grid, m.pos)).map(Math.round); grid = have; }
  m.same = m.same && grid === g;
  return { ...m, grid };
}
function mirrorFits(m, skip) {
  const v = vehicle(), d = S.catalog.get(m.did) || S.catalog.unknown(m.did);
  const occ = m.grid ? ops.gridOccupancy(S.cr, v, S.catalog, m.grid, skip) : ops.occupancy(S.cr, v, S.catalog, skip);
  return ops.fits(S.catalog, occ, d, { pos: m.pos, rot: m.rot, ext: m.ext });
}
function addMirrorTwin(c, m) {
  const t = ops.addPart(S.cr, vehicle(), m.did, m.pos, m.rot, m.ext, ops.copyExtras(c), m.grid);
  if (t.user_defined_alias) t.user_defined_alias = ops.uniqueAlias(S.cr, vehicle(), mirrorAlias(t.user_defined_alias), t.id);
  return t;
}
function mirrorPartOf(c) {
  const m = mirrorTarget(c);
  if (!m) return null;
  return S.cr.allParts(vehicle()).find((x) => x._did === m.did && eq(x.pos || [0, 0, 0], m.pos) && (m.grid ? x._grid && G.sameGrid(x._grid, m.grid) : !x._grid));
}
function blockedCells(exceptIds) {
  const v = vehicle();
  const blocked = new Set();
  for (const c of S.cr.parts(v)) { if (exceptIds && exceptIds.has(c.id)) continue; const d = S.catalog.get(c._did); if (d) for (const cell of placedGeometry(d, c).cells) blocked.add(key(cell)); }
  for (const k of S.view.frameOcc.keys()) blocked.add(k);
  return blocked;
}
function autoRoute(a, b) {
  const ga = placedGeometry(S.catalog.get(a.c._did), a.c).logic[a.n.idx], gb = placedGeometry(S.catalog.get(b.c._did), b.c).logic[b.n.idx];
  if (!ga || !gb) return null;
  const pts = route(ga.posw, ga.dirw, gb.posw, gb.dirw, blockedCells());
  if (!pts) { toast('No clear path found; drawn straight. Click spots to add bends.', '', 3000); return null; }
  return pts;
}
function rerouteLink(sel) {
  const v = vehicle();
  const l = v[sel.save][sel.index];
  const byId = new Map(S.cr.allParts(v).map((c) => [c.id, c]));
  const ca = byId.get(l.p0.comp), cb = byId.get(l.p1.comp);
  if (!ca || !cb) return;
  const ga = placedGeometry(S.catalog.get(ca._did), ca).logic[l.p0.pos || 0], gb = placedGeometry(S.catalog.get(cb._did), cb).logic[l.p1.pos || 0];
  const pts = ga && gb && route(ga.posw, ga.dirw, gb.posw, gb.dirw, blockedCells());
  if (!pts) { toast('No clear path found.', 'err'); return; }
  l.points = pts;
  commit('Re-route link');
}

// ---------------------------------------------------------------- paint
function paintAt(e, hit) {
  const v = vehicle();
  const col = S.paintColor;
  if (hit && hit.compId) {
    const c = ops.partById(S.cr, v, hit.compId);
    if (e.altKey) { S.paintColor = (c.colors || [])[0] ?? col; renderToolOptions(); return; }
    let slot = -1;
    if (e.shiftKey) slot = slotUnder(e);
    const apply = (part) => { part.colors = part.colors || [79, 79, 79, 79, 79, 79, 79, 79, 79, 79]; if (slot >= 0) part.colors[slot] = col; else part.colors = part.colors.map(() => col); };
    apply(c);
    if (S.mirror.on) { const t = mirrorPartOf(c); if (t && t.id !== c.id) apply(t); }
    commit('Paint');
  } else if (hit && hit.frame) {
    const N = new Map(v.nodes.map((n) => [n.id, n]));
    if (hit.frame.plate) { const p = v.plates.find((x) => x.id === hit.frame.plate); if (e.altKey) { S.paintColor = p.col_front ?? col; renderToolOptions(); return; } p.col_front = col; p.col_back = col; }
    else if (hit.frame.edge !== undefined) { const e2 = v.edges.filter((x) => N.has(x.n0) && N.has(x.n1))[hit.frame.edge]; if (e2) { if (e.altKey) { S.paintColor = e2.col ?? col; renderToolOptions(); return; } e2.col = col; } }
    else if (hit.frame.node) { for (const e2 of v.edges) if (e2.n0 === hit.frame.node || e2.n1 === hit.frame.node) e2.col = col; }
    commit('Paint');
  } else {
    const link = S.view.pickLink(e.clientX, e.clientY);
    if (link) { v[link.save][link.index].color = col; commit('Paint link'); }
  }
}
function slotUnder(e) {
  const hit = S.view.pickMesh(e.clientX, e.clientY);
  if (!hit || !hit.face || !hit.object.userData.slots) return -1;
  return hit.object.userData.slots[hit.face.a] ?? -1;
}

// ---------------------------------------------------------------- selection actions
function selectedParts() { const v = vehicle(); return S.cr.allParts(v).filter((c) => S.sel.has(c.id)); }
function deleteParts(ids) {
  const v = vehicle();
  const all = new Set(ids);
  if (S.mirror.on) for (const id of ids) { const c = ops.partById(S.cr, v, id); const t = c && mirrorPartOf(c); if (t) all.add(t.id); }
  ops.removeParts(S.cr, v, [...all]);
  for (const id of all) S.sel.delete(id);
  commit(all.size === 1 ? 'Delete part' : `Delete ${all.size} parts`);
}
function deleteSelection() {
  if (S.selLink) { ops.removeLink(vehicle(), S.selLink.save, S.selLink.index); S.selLink = null; commit('Delete link'); return; }
  if (S.selNodes.length && !S.sel.size) { ops.removeNodes(vehicle(), S.selNodes); S.selNodes = []; commit('Delete corners'); return; }
  if (S.sel.size) deleteParts([...S.sel]);
}
function moveSelection(delta) {
  if (!S.sel.size) return;
  const v = vehicle();
  const all = selectedParts();
  const main = all.filter((c) => !c._grid), angled = all.filter((c) => c._grid);
  const occ = ops.occupancy(S.cr, v, S.catalog, S.sel);
  const blocked = main.some((c) => !ops.fits(S.catalog, occ, S.catalog.get(c._did) || S.catalog.unknown(c._did), { ...c, pos: add(c.pos || [0, 0, 0], delta), rot: c.rot, ext: c.ext }));
  if (blocked && !S.settings.allowOverlap) { status('Blocked'); return; }
  ops.moveParts(S.cr, v, main.map((c) => c.id), delta);
  // parts on angled plates move along their plate's own grid: pick the plate axis closest to the move
  for (const c of angled) {
    const l = G.dirToLocal(c._grid, delta);
    const a = [0, 1, 2].reduce((b, i) => (Math.abs(l[i]) > Math.abs(l[b]) ? i : b), 0);
    const d = [0, 0, 0]; d[a] = Math.sign(l[a]);
    c.pos = add(c.pos || [0, 0, 0], d);
  }
  commit('Move');
}
function rotateSelection(r) {
  if (!S.sel.size) return;
  const parts = selectedParts();
  const main = parts.filter((c) => !c._grid);
  if (main.length) {
    const pivot = main.length === 1 ? main[0].pos || [0, 0, 0] : ops.groupCenter(S.catalog, main);
    ops.rotateParts(S.cr, vehicle(), main.map((c) => c.id), r, pivot);
  }
  // parts on angled plates turn in place, around their plate's own axes (Q/E spins them on the plate)
  for (const c of parts.filter((x) => x._grid)) ops.rotateParts(S.cr, vehicle(), [c.id], r, c.pos || [0, 0, 0]);
  commit('Turn');
}
function cameraAxisDelta(dx, dz) {
  // arrow keys move along the grid axis closest to the camera's view
  const yaw = S.view.orbit.yaw;
  const f = [-Math.sin(yaw), -Math.cos(yaw)], r = [Math.cos(yaw), -Math.sin(yaw)];
  const vx = r[0] * dx + f[0] * dz, vz = r[1] * dx + f[1] * dz;
  return Math.abs(vx) > Math.abs(vz) ? [Math.sign(vx), 0, 0] : [0, 0, Math.sign(vz)];
}
let clipboard = null;
function copySel(andPaste) {
  const parts = selectedParts();
  if (!parts.length) return;
  const g0 = parts[0]._grid, onePlate = g0 && parts.every((c) => c._grid === g0);
  const posOf = (c) => (onePlate || !c._grid ? c.pos || [0, 0, 0] : G.toWorld(c._grid, c.pos || [0, 0, 0]).map(Math.round));
  const center = onePlate ? ops.groupCenter(S.catalog, parts.map((c) => { const L = { pos: c.pos, rot: c.rot, ext: c.ext }; Object.defineProperty(L, '_did', { value: c._did }); return L; })) : ops.groupCenter(S.catalog, parts);
  const idx = new Map(parts.map((c, i) => [c.id, i]));
  const v = vehicle();
  const links = [];
  for (const sk of LINK_SAVE_KEYS) for (const l of v[sk] || []) if (idx.has(l.p0.comp) && idx.has(l.p1.comp)) {
    const nl = JSON.parse(JSON.stringify(l)); if (nl.points) nl.points = nl.points.map((p) => sub(p, center));
    links.push({ save: sk, a: idx.get(l.p0.comp), b: idx.get(l.p1.comp), link: nl });
  }
  clipboard = { parts: parts.map((c) => ({ did: c._did, pos: sub(posOf(c), center), rot: rotOf(c), ext: c.ext ? [...c.ext] : [0, 0, 0], extra: ops.copyExtras(c) })), links };
  if (andPaste) paste(); else status(`Copied ${parts.length} part(s)`);
}
function paste() {
  if (!clipboard) return;
  S.stamp = JSON.parse(JSON.stringify(clipboard));
  S.stampRot = I3;
  setTool('place');
  status('Click to drop the copy');
}
function mirrorSelection() {
  const parts = selectedParts();
  if (!parts.length) return;
  const v = vehicle();
  const map = new Map();
  let skipped = 0;
  for (const c of parts) {
    const m = mirrorTarget(c);
    if (!m || m.same || !mirrorFits(m)) { skipped++; continue; }
    map.set(c.id, addMirrorTwin(c, m).id);
  }
  for (const sk of LINK_SAVE_KEYS) {
    const extra = [];
    for (const l of v[sk]) if (map.has(l.p0.comp) && map.has(l.p1.comp)) { const nl = JSON.parse(JSON.stringify(l)); nl.p0.comp = map.get(l.p0.comp); nl.p1.comp = map.get(l.p1.comp); if (nl.points) nl.points = nl.points.map(mirrorCell); extra.push(nl); }
    v[sk].push(...extra);
  }
  if (!map.size) { toast('Nothing to mirror (it sits on the mirror line, or the other side is taken).'); return; }
  S.sel = new Set(map.values());
  commit(`Mirror ${map.size} part(s)`);
  if (skipped) toast(`${skipped} part(s) skipped: on the mirror line or blocked.`);
}

function setMirror(on) {
  S.mirror.on = on;
  $('#mirrorBtn').classList.toggle('on', on);
  if (on) {
    // mirror line through the middle of the build on that axis
    const v = vehicle();
    const a = S.mirror.axis;
    let lo = Infinity, hi = -Infinity;
    for (const n of v.nodes) { lo = Math.min(lo, n.pos[a]); hi = Math.max(hi, n.pos[a]); }
    for (const c of S.cr.parts(v)) for (const cell of ops.cellsOf(S.catalog, c)) { lo = Math.min(lo, cell[a]); hi = Math.max(hi, cell[a]); }
    S.mirror.plane2 = lo === Infinity ? 0 : lo + hi;
    status(`Mirror across ${'XYZ'[a]} = ${S.mirror.plane2 / 2}`);
  }
  S.view.showMirrorPlane(S.mirror.axis, S.mirror.plane2 / 2, on);
}

// ================================================================ panels
function switchTab(name) {
  for (const t of $$('.tab')) t.classList.toggle('active', t.dataset.tab === name);
  for (const p of $$('.tabpage')) p.classList.toggle('active', p.id === 'tab-' + name);
}

function renderInspector() {
  const box = $('#tab-inspect');
  box.innerHTML = '';
  const v = vehicle();
  if (S.selLink) return box.append(linkInspector(S.selLink));
  const parts = selectedParts();
  if (!parts.length) {
    const st = buildStats();
    const kb = (k, what) => { const r = h('div', { class: 'krow' }); r.innerHTML = `<span>${k}</span><span>${what}</span>`; return r; };
    box.append(h('div', { class: 'empty' }, h('div', { style: { fontSize: '15px', color: 'var(--text)', marginBottom: '6px' } }, 'Nothing selected'),
      'Pick a part on the left to place it, or click one in the view to edit it.'));
    if (st.parts || st.struts) box.append(h('div', { class: 'sec' }, h('h4', null, 'This build'),
      h('div', { class: 'statgrid' }, ...[['Parts', st.parts], ['Struts', st.struts], ['Plates', st.plates], ['Links', st.links], ['Size', st.size.map((x) => x.toFixed(1)).join(' × ') + ' m'], ['Tier', st.tier]].map(([k, x]) => h('div', {}, h('span', {}, k), h('b', {}, String(x))))),
      h('div', { class: 'btnrow' }, h('button', { class: 'btn', onclick: () => frameAll() }, 'Frame build'), h('button', { class: 'btn', onclick: () => switchTab('checks') }, 'See checks'))));
    box.append(h('div', { class: 'sec kbox' }, h('h4', null, 'Keys'),
      kb('<kbd>Right</kbd> drag', 'orbit'), kb('<kbd>Middle</kbd> drag', 'pan'), kb('<kbd>Wheel</kbd>', 'zoom'), kb('<kbd>Home</kbd>', 'frame build'),
      kb('<kbd>Q</kbd><kbd>E</kbd>', 'turn'), kb('<kbd>Ctrl</kbd>+<kbd>D</kbd>', 'duplicate'), kb('<kbd>M</kbd>', 'mirror mode'), kb('<kbd>F1</kbd>', 'every key')));
    return;
  }
  if (parts.length > 1) {
    const counts = new Map();
    for (const c of parts) counts.set(c._did, (counts.get(c._did) || 0) + 1);
    box.append(h('div', { class: 'title-row' }, h('div', null, h('div', { class: 'big' }, `${parts.length} parts selected`))),
      h('div', { class: 'sec' }, [...counts].map(([did, n]) => h('div', { class: 'out-row', onclick: () => { S.sel = new Set(parts.filter((c) => c._did === did).map((c) => c.id)); refreshAll(); } }, (S.catalog.get(did) || { name: did }).name, h('span', { class: 'meta' }, '×' + n)))),
      h('div', { class: 'sec' }, h('h4', null, 'Paint all'), h('div', { class: 'palette' }, S.palette.map((p, i) => h('span', { class: 'swatch', style: { background: palCss(i) }, onclick: () => { for (const c of parts) c.colors = (c.colors || Array(10).fill(79)).map(() => i); commit('Paint'); } })))),
      h('div', { class: 'btnrow' }, h('button', { class: 'btn', onclick: () => rotateSelection(ROT_Y) }, 'Turn'), h('button', { class: 'btn', onclick: () => mirrorSelection() }, icon('mirror'), 'Mirror copy'), h('button', { class: 'btn', onclick: () => copySel(true) }, icon('copy'), 'Duplicate'), h('button', { class: 'btn danger', onclick: () => deleteSelection() }, icon('trash'), 'Delete')));
    return;
  }
  const c = parts[0];
  const d = S.catalog.get(c._did) || S.catalog.unknown(c._did);
  const title = h('div', { class: 'title-row' }, h('div', { style: { flex: 1 } }, h('div', { class: 'big' }, d.name), h('div', { style: { display: 'flex', gap: '6px', marginTop: '4px', flexWrap: 'wrap' } },
    h('span', { class: 'badge' + (d.source !== 'Anymaker' ? ' mod' : '') }, d.source), d.tier != null && d.tier >= 0 ? h('span', { class: 'badge tier' }, 'Tech tier ' + d.tier) : null, h('span', { class: 'badge' }, '#' + c.id))));
  box.append(title);
  if (d.description) box.append(h('div', { class: 'desc' }, d.description));
  const num = (label, val, set, attrs = {}) => h('div', { class: 'field' }, h('label', null, label), h('input', { type: 'number', value: val, ...attrs, onchange: (e) => set(+e.target.value) }));
  const sec = h('div', { class: 'sec' }, h('h4', null, 'Part'));
  const alias = h('input', { type: 'text', value: c.user_defined_alias || '', placeholder: 'Name for microcontrollers', onchange: (e) => { const val = e.target.value.trim().replace(/\s+/g, '_'); if (val) c.user_defined_alias = ops.uniqueAlias(S.cr, v, val, c.id); else delete c.user_defined_alias; commit('Rename'); } });
  sec.append(h('div', { class: 'field' }, h('label', null, 'Name'), alias));
  const pos = c.pos || [0, 0, 0];
  sec.append(h('div', { class: 'field' }, h('label', null, 'Position'), ...[0, 1, 2].map((a) => h('input', { type: 'number', value: pos[a], title: 'XYZ'[a], style: { width: '60px' }, onchange: (e) => { const np = [...pos]; np[a] = Math.round(+e.target.value); c.pos = np; commit('Move'); } }))));
  sec.append(h('div', { class: 'field' }, h('label', null, 'Turn'), h('div', { class: 'btnrow' },
    h('button', { class: 'btn', title: 'Around up (Q/E)', onclick: () => rotateSelection(ROT_Y) }, '↻ Y'), h('button', { class: 'btn', title: 'Tip (R)', onclick: () => rotateSelection(ROT_X) }, '↻ X'), h('button', { class: 'btn', title: 'Roll (T)', onclick: () => rotateSelection(ROT_Z) }, '↻ Z'))));
  box.append(sec);
  if (d.stretchable) {
    const ss = h('div', { class: 'sec' }, h('h4', null, 'Size'));
    for (const a of [0, 1, 2]) {
      if (d.modes[a] !== 'stretch' && d.modes[a] !== 'tile') continue;
      const max = d.extMax ? d.extMax[a] : 40, step = d.modes[a] === 'tile' ? (d.interval[a] || 1) : 1;
      const ext = c.ext || [0, 0, 0];
      const val = h('span', { class: 'val' }, ext[a] || 0);
      ss.append(h('div', { class: 'field' }, h('label', null, 'Length ' + 'XYZ'[a]), h('input', { type: 'range', min: 0, max, step, value: ext[a] || 0, oninput: (e) => { val.textContent = e.target.value; }, onchange: (e) => { const ne = [...ext]; ne[a] = +e.target.value; c.ext = ne; commit('Resize'); } }), val));
    }
    box.append(ss);
  }
  // colours: only the slots this part's model uses
  const usedSlots = slotsUsed(d);
  if (usedSlots.length) {
    const cs = h('div', { class: 'sec' }, h('h4', null, 'Colours'));
    const sw = h('div', { class: 'swatches' });
    for (const s of usedSlots) sw.append(h('span', { class: 'swatch', title: 'Paint slot ' + (s + 1), style: { background: palCss((c.colors || [])[s] ?? 79) }, onclick: (e) => paletteMenu(e.clientX, e.clientY, (i) => { c.colors = c.colors || Array(10).fill(79); c.colors[s] = i; commit('Paint'); }) }));
    cs.append(sw);
    box.append(cs);
  }
  // connections of this part
  if (d.logic.length) {
    const ls = h('div', { class: 'sec' }, h('h4', null, 'Connections'));
    for (const n of d.logic) {
      const links = ops.findLinks(v, c.id, n.idx);
      ls.append(h('div', { class: 'out-row', title: n.type }, h('span', { class: 'dot', style: { width: '9px', height: '9px', borderRadius: '50%', background: '#' + (NODE_TYPE_COLORS[n.type] || 0xffffff).toString(16).padStart(6, '0') } }), n.id || n.type.replace('_', ' '), h('span', { class: 'meta' }, links.length ? links.length + ' linked' : 'free')));
    }
    box.append(ls);
  }
  if (d.dataDescriptors.length) {
    const ds = h('div', { class: 'sec' }, h('h4', null, 'Microcontroller channels'));
    const nm = c.user_defined_alias || d.defaultAlias;
    for (const dd of d.dataDescriptors) ds.append(h('div', { class: 'out-row', style: { fontFamily: 'Consolas, monospace', fontSize: '12px' } }, nm + '.' + dd.name, h('span', { class: 'meta' }, /input/.test(dd.type) ? 'write' : 'read')));
    box.append(ds);
  }
  // other settings saved on the part
  const skip = new Set(['def', 'id', 'colors', 'pos', 'rot', 'ext', 'user_defined_alias', 'script', 'global_inputs', 'global_outputs', 'global_private']);
  const props = Object.entries(c).filter(([k, val]) => !skip.has(k) || (k === 'rot' && !Array.isArray(val)));
  const ps = h('div', { class: 'sec' }, h('h4', null, 'Settings'));
  for (const [k, val] of props) {
    const label = k.replace(/_/g, ' ');
    if (typeof val === 'number') ps.append(num(label, +val.toFixed(6), (x) => { c[k] = x; commit('Edit ' + label); }, { step: 'any' }));
    else if (typeof val === 'boolean') ps.append(h('div', { class: 'field' }, h('label', null, label), h('input', { type: 'checkbox', checked: val, onchange: (e) => { c[k] = e.target.checked; commit('Edit ' + label); } })));
    else if (typeof val === 'string') ps.append(h('div', { class: 'field' }, h('label', null, label), h('input', { type: 'text', value: val, onchange: (e) => { c[k] = e.target.value; commit('Edit ' + label); } })));
  }
  const objs = props.filter(([, val]) => val && typeof val === 'object');
  if (props.length) box.append(ps);
  const btns = h('div', { class: 'btnrow', style: { marginTop: '8px' } });
  if (d.cls === 'microcontroller') btns.append(h('button', { class: 'btn primary', onclick: () => editMc(c) }, icon('code'), 'Edit program'));
  btns.append(h('button', { class: 'btn', onclick: () => pickPart(c._did) }, icon('place'), 'Place more'), h('button', { class: 'btn', onclick: () => copySel(true) }, icon('copy'), 'Duplicate'), h('button', { class: 'btn', onclick: () => mirrorSelection() }, icon('mirror'), 'Mirror copy'), h('button', { class: 'btn', title: 'Edit everything saved on this part' + (objs.length ? ' (' + objs.map((o) => o[0]).join(', ') + ')' : ''), onclick: () => rawEdit(c) }, 'Advanced…'), h('button', { class: 'btn danger', onclick: () => deleteSelection() }, icon('trash'), 'Delete'));
  box.append(btns);
}

const slotCache = new Map();
function slotsUsed(d) {
  if (slotCache.has(d.id)) return slotCache.get(d.id);
  const path = d.raw.mesh_static && d.raw.mesh_static.mesh_path;
  const res = [];
  slotCache.set(d.id, res);
  Promise.all([path, ...(d.raw.meshes_dynamic || []).map((m) => m.path)].filter(Boolean).map((p) => S.meshes.get(p))).then((libs) => {
    const s = new Set();
    for (const lib of libs) if (lib) for (const e of lib.geos) for (const x of e.slots) if (x >= 0) s.add(x);
    res.push(...[...s].sort((a, b) => a - b));
    if (res.length) renderInspector();
  });
  return res;
}

function linkInspector(sel) {
  const v = vehicle();
  const l = v[sel.save][sel.index];
  const kind = kindOfSave(sel.save);
  const byId = new Map(S.cr.allParts(v).map((c) => [c.id, c]));
  const end = (p) => { const c = byId.get(p.comp); if (!c) return 'missing part'; const d = S.catalog.get(c._did); const n = d && d.logic[p.pos || 0]; return partLabel(c) + (n && n.id ? ' · ' + n.id : ''); };
  const box = h('div');
  box.append(h('div', { class: 'title-row' }, h('div', null, h('div', { class: 'big' }, LINK_KINDS[kind].label + ' link'), h('div', { class: 'desc' }, end(l.p0), ' → ', end(l.p1)))));
  if (kind !== 'belt') {
    box.append(h('div', { class: 'sec' }, h('h4', null, 'Colour'), h('div', { class: 'palette' }, S.palette.map((p, i) => h('span', { class: 'swatch' + (l.color === i ? ' on' : ''), style: { background: palCss(i) }, onclick: () => { l.color = i; commit('Paint link'); } })))));
    box.append(h('div', { class: 'sec' }, h('h4', null, 'Route'), h('div', { class: 'desc' }, (l.points || []).length + ' bend points'),
      h('div', { class: 'btnrow' }, h('button', { class: 'btn', onclick: () => rerouteLink(sel) }, icon('route'), 'Auto-route'), h('button', { class: 'btn', onclick: () => { l.points = []; commit('Straighten link'); } }, 'Straight'))));
  }
  box.append(h('div', { class: 'btnrow' }, h('button', { class: 'btn danger', onclick: () => deleteSelection() }, icon('trash'), 'Delete link')));
  return box;
}

function rawEdit(c) {
  const ta = h('textarea', { class: 'raw', spellcheck: 'false' });
  const copy = { ...c }; delete copy.def;
  ta.value = JSON.stringify(copy, null, 2);
  const err = h('div', { class: 'code-errors' });
  modal({ title: 'Advanced: everything saved on this part', body: h('div', null, h('div', { class: 'desc' }, 'This is exactly what goes into the creation file. Keep "id" the same.'), ta, err), buttons: [{ label: 'Cancel' }, { label: 'Apply', primary: true, onClick: () => {
    try {
      const o = JSON.parse(ta.value);
      if (o.id !== c.id) { err.textContent = 'Keep the same id.'; return false; }
      for (const k of Object.keys(c)) if (k !== 'def') delete c[k];
      Object.assign(c, o);
      commit('Edit part');
    } catch (e) { err.textContent = e.message; return false; }
  } }] });
}

function editMc(c) {
  openMcEditor({ comp: c, cr: S.cr, v: vehicle(), catalog: S.catalog, onSave: () => commit('Edit program') });
}

function renderChecks() {
  const box = $('#tab-checks');
  box.innerHTML = '';
  const n = { error: 0, warning: 0, info: 0 };
  for (const c of S.checks) n[c.level]++;
  const badge = $('#checkBadge');
  badge.className = n.error ? 'err' : n.warning ? 'warn' : 'ok';
  badge.textContent = n.error ? n.error : n.warning ? n.warning : '✓';
  box.append(h('div', { class: 'check-summary' }, h('div', { style: { color: 'var(--err)' } }, h('b', null, n.error), 'Problems'), h('div', { style: { color: 'var(--warn)' } }, h('b', null, n.warning), 'Warnings'), h('div', { style: { color: 'var(--info)' } }, h('b', null, n.info), 'Notes')));
  if (!S.checks.length) { box.append(h('div', { class: 'empty' }, 'No problems found.')); return; }
  const ICON = { error: 'err', warning: 'warn', info: 'info' };
  for (const c of S.checks.slice(0, 400)) {
    box.append(h('div', { class: 'check-row ' + c.level, onclick: () => focusCheck(c) }, icon(ICON[c.level]), h('div', null, c.msg)));
  }
}

function focusCheck(c) {
  const v = vehicle();
  if (c.comps.length) {
    S.sel = new Set(c.comps.filter((id) => ops.partById(S.cr, v, id)));
    S.selNodes = [];
    const cells = selectedParts().flatMap((p) => ops.cellsOf(S.catalog, p));
    S.view.focusCells(cells);
  } else if (c.nodes.length) {
    S.sel.clear();
    S.selNodes = c.nodes;
    const cells = v.nodes.filter((n) => c.nodes.includes(n.id)).map((n) => n.pos);
    S.view.focusCells(cells);
  }
  refreshAll();
}

function buildStats() {
  const v = vehicle();
  const parts = S.cr.allParts(v);
  let lo = [Infinity, Infinity, Infinity], hi = [-Infinity, -Infinity, -Infinity], tier = 0, tierPart = null;
  const grow = (p) => { for (let a = 0; a < 3; a++) { lo[a] = Math.min(lo[a], p[a]); hi[a] = Math.max(hi[a], p[a]); } };
  for (const n of v.nodes) grow(n.pos);
  for (const c of parts) { const d = S.catalog.get(c._did); if (!d) continue; for (const cell of ops.cellsOf(S.catalog, c)) grow(cell); if ((d.tier ?? 0) > tier) { tier = d.tier; tierPart = d.name; } }
  const size = lo[0] === Infinity ? [0, 0, 0] : hi.map((x, a) => ((x - lo[a] + 1) * GRID));
  const links = LINK_SAVE_KEYS.reduce((n, k) => n + (v[k] || []).length, 0);
  return { parts: parts.length, struts: v.edges.length, plates: v.plates.length, links, size, tier, tierPart };
}

function renderOutline() {
  const box = $('#tab-outline');
  box.innerHTML = '';
  const st = buildStats();
  box.append(h('div', { class: 'stats' },
    h('div', null, h('b', null, st.parts), h('span', null, 'parts')), h('div', null, h('b', null, st.struts), h('span', null, 'struts')),
    h('div', null, h('b', null, st.plates), h('span', null, 'plates')), h('div', null, h('b', null, st.links), h('span', null, 'pipes, wires and links')),
    h('div', null, h('b', null, st.size.map((x) => x.toFixed(2)).join(' × ')), h('span', null, 'size in metres (W × H × L)')),
    h('div', { title: st.tierPart ? 'Highest: ' + st.tierPart : '' }, h('b', null, st.tier ? 'T' + st.tier : '-'), h('span', null, 'highest tech tier (loot level)'))));
  if (S.cr.vehicles.length > 1) {
    const sel = h('select', { onchange: (e) => { S.vi = +e.target.value; S.sel.clear(); S.selLink = null; refreshAll(); frameAll(); } }, S.cr.vehicles.map((vv, i) => h('option', { value: i, selected: i === S.vi }, `Body ${i + 1} (${S.cr.allParts(vv).length} parts, ${vv.edges.length} struts)`)));
    box.append(h('div', { class: 'sec' }, h('h4', null, 'Bodies in this creation'), h('div', { class: 'field' }, sel), h('div', { class: 'desc' }, 'Separate bodies (wheels on hinges, trailers) are edited one at a time.')));
  }
  const counts = new Map();
  for (const c of S.cr.allParts(vehicle())) counts.set(c._did, (counts.get(c._did) || 0) + 1);
  const sec = h('div', { class: 'sec' }, h('h4', null, 'Parts in this build'));
  for (const [did, n] of [...counts].sort((a, b) => b[1] - a[1])) {
    const d = S.catalog.get(did);
    sec.append(h('div', { class: 'out-row', onclick: () => { S.sel = new Set(S.cr.allParts(vehicle()).filter((c) => c._did === did).map((c) => c.id)); refreshAll(); renderToolOptions(); } },
      h('span', { class: 'dot', style: { width: '9px', height: '9px', borderRadius: '3px', background: CAT_DOT[d ? d.category : ''] || '#888' } }), d ? d.name : did + ' (missing)', d && d.source !== 'Anymaker' ? h('span', { class: 'badge mod' }, shortSrc(d.source)) : null, h('span', { class: 'meta' }, '×' + n)));
  }
  box.append(sec);
}

function renderStatus() {
  const st = buildStats();
  $('#stCounts').textContent = `${st.parts} parts · ${st.struts} struts · ${st.plates} plates · ${st.links} links`;
  $('#stSize').textContent = st.size.map((x) => x.toFixed(2)).join(' × ') + ' m';
  $('#stTier').textContent = st.tier ? 'Tier ' + st.tier : '';
}

let statusTimer = 0;
function status(t) { $('#stMsg').textContent = t; clearTimeout(statusTimer); statusTimer = setTimeout(() => { $('#stMsg').textContent = ''; }, 3000); }

function frameAll() {
  const v = vehicle();
  const cells = [...v.nodes.map((n) => n.pos), ...S.cr.parts(v).map((c) => c.pos || [0, 0, 0])];
  if (cells.length) S.view.focusCells(cells);
}
function frameSel() {
  const parts = selectedParts();
  if (parts.length) S.view.focusCells(parts.flatMap((p) => ops.cellsOf(S.catalog, p))); else frameAll();
}

// ================================================================ file dialogs
async function openDialog() {
  const list = await api.listCreations();
  creationNames = new Set(list.map((x) => x.name));
  const search = h('input', { type: 'text', placeholder: 'Search creations', style: { width: '100%', height: '34px', padding: '0 10px', marginBottom: '12px', background: 'var(--panel2)', border: '1px solid var(--line)', borderRadius: 'var(--radius)', outline: 'none' } });
  const cards = h('div', { class: 'cards' });
  let m;
  const draw = () => {
    cards.innerHTML = '';
    const q = search.value.trim().toLowerCase();
    for (const it of list.filter((x) => !q || x.name.toLowerCase().includes(q))) {
      const thumb = h('div', { class: 'thumb' }, it.png ? '' : 'no picture');
      const card = h('div', { class: 'card', onclick: async () => {
        if (S.dirty && !(await confirmBox('Unsaved changes', `Open "${it.name}" and lose your changes to "${S.docName}"?`, 'Open', true))) return;
        const r = await api.readCreation(it.name, false);
        m.close();
        loadDoc(r.data, it.name, it.name);
        toast(`Opened ${it.name}`, 'ok');
      } }, thumb, h('div', { class: 'cap' }, h('div', null, it.name), h('div', null, new Date(it.mtime).toLocaleString() + ' · ' + Math.round(it.size / 1024) + ' KB')));
      if (it.png) api.readCreation(it.name, true).then((r) => { if (r.png) thumb.style.backgroundImage = `url(${r.png})`; });
      cards.append(card);
    }
    if (!cards.children.length) cards.append(h('div', { class: 'empty' }, list.length ? 'No match.' : 'No creations yet. Build something and save it!'));
  };
  search.addEventListener('input', draw);
  m = modal({ title: 'Open a creation', wide: true, body: h('div', null, search, cards) });
  draw();
  setTimeout(() => search.focus(), 20);
}

async function save(asNew) {
  let name = $('#docName').value.trim() || S.docName;
  if (asNew) { name = await promptBox('Save as', 'Name of the creation (it shows up under this name in game):', name, 'Save'); if (!name) return; }
  if (!/^[^\\/:*?"<>|.][^\\/:*?"<>|]{0,79}$/.test(name)) { toast('That name has characters Windows does not allow.', 'err'); return; }
  const errs = S.checks.filter((c) => c.level === 'error');
  if (errs.length && !(await confirmBox('Save with problems?', `The checks found ${errs.length} problem(s), for example: ${errs[0].msg} Save anyway?`, 'Save anyway'))) return;
  const data = S.cr.toData();
  const meta = S.cr.toMeta(S.catalog, placedGeometry);
  let r = await api.writeCreation(name, data, meta, name === S.savedName);
  if (r.exists) {
    if (!(await confirmBox('Replace?', `A creation called "${name}" already exists. Replace it? (The old one is kept in a backup folder.)`, 'Replace', true))) return;
    r = await api.writeCreation(name, data, meta, true);
  }
  if (!r.ok) { toast('Could not save: ' + (r.error || 'unknown error'), 'err', 6000); return; }
  S.docName = name; S.savedName = name; S.dirty = false;
  await noteSaved();
  creationNames.add(name);
  localStorage.removeItem('vb-autosave');
  updateTitle();
  toast(`Saved "${name}". Load it in game from your creations.`, 'ok', 4000);
}

function helpDialog() {
  const k = (keys, what) => [h('div', null, ...keys.map((x) => h('kbd', null, x))), h('div', null, what)];
  modal({ title: 'Keys and mouse', body: h('div', { class: 'keys' },
    h('h5', null, 'Camera'), k(['Right-drag'], 'Orbit (or Alt + left-drag)'), k(['Middle-drag'], 'Pan (or Shift + right-drag)'), k(['Wheel'], 'Zoom to the cursor'), k(['W', 'A', 'S', 'D'], 'Move the camera, Space / C up and down'), k(['1', '3', '7', '5'], 'Front, side, top, 3/4 view'), k(['Home'], 'Frame the whole build'), k(['F'], 'Frame the selection'),
    h('h5', null, 'Tools'), k(['V'], 'Select and move'), k(['B'], 'Place parts'), k(['N'], 'Struts (hold Shift to draw up / down)'), k(['P'], 'Plates'), k(['L'], 'Pipes, wires, belts, linkages'), k(['K'], 'Paint'), k(['M'], 'Mirror mode on / off'), k(['Ctrl', 'F'], 'Search parts'),
    h('h5', null, 'Placing'), k(['Q', 'E'], 'Turn left / right'), k(['R'], 'Tip forward'), k(['T'], 'Roll'), k(['[', ']'], 'Shorter / longer (stretchy parts)'), k(['Right-click'], 'Delete the part under the cursor'), k(['PgUp', 'PgDn'], 'Raise / lower the build height (Shift = 5 at a time), G = back to ground'), k(['Esc'], 'Back to select'),
    h('h5', null, 'Selection'), k(['Click'], 'Select, Shift adds, Ctrl toggles'), k(['Drag'], 'Box select'), k(['←', '↑', '→', '↓'], 'Move along the floor'), k(['PgUp', 'PgDn'], 'Move up / down'), k(['Q', 'E', 'R', 'T'], 'Turn'), k(['Del'], 'Delete'), k(['Ctrl', 'C'], 'Copy'), k(['Ctrl', 'V'], 'Paste (click to drop)'), k(['Ctrl', 'D'], 'Duplicate'), k(['Ctrl', 'A'], 'Select all parts'),
    h('h5', null, 'File'), k(['Ctrl', 'N'], 'New'), k(['Ctrl', 'O'], 'Open'), k(['Ctrl', 'S'], 'Save'), k(['Ctrl', 'Shift', 'S'], 'Save as'), k(['Ctrl', 'Z'], 'Undo'), k(['Ctrl', 'Y'], 'Redo')) });
}

async function settingsDialog() {
  const det = await api.detect();
  const themes = h('div', { class: 'theme-pick' }, Object.entries(THEMES).map(([k, t]) => h('div', { class: S.settings.theme === k ? 'on' : '', onclick: (e) => { setTheme(k); for (const x of themes.children) x.classList.remove('on'); e.currentTarget.classList.add('on'); } }, t.name)));
  const ver = await api.version().catch(() => '');
  modal({ title: 'Settings', body: h('div', null,
    h('div', { class: 'sec' }, h('h4', null, 'Look'), themes),
    h('div', { class: 'sec' }, h('h4', null, 'Game folder'), h('div', { class: 'desc' }, det.gameDir || 'not found'), h('button', { class: 'btn', onclick: async () => { const p = await api.pickFolder('Pick the Anymaker folder'); if (p) { await api.setSettings({ gameDir: p }); location.reload(); } } }, 'Change…')),
    h('div', { class: 'sec' }, h('h4', null, 'Creations folder'), h('div', { class: 'desc' }, det.creationsDir), h('button', { class: 'btn', onclick: async () => { const p = await api.pickFolder('Pick the creations folder'); if (p) { await api.setSettings({ creationsDir: p }); toast('Creations folder changed.'); } } }, 'Change…')),
    h('div', { class: 'sec' }, h('h4', null, 'Editing'),
      h('label', { class: 'chk' }, h('input', { type: 'checkbox', checked: !!S.settings.showNodes, onchange: (e) => { S.settings.showNodes = e.target.checked; api.setSettings({ showNodes: e.target.checked }); S.view.setLayer('nodes', e.target.checked); } }), 'Always show strut corners'),
      h('label', { class: 'chk', style: { marginTop: '6px' } }, h('input', { type: 'checkbox', checked: !!S.settings.allowOverlap, onchange: (e) => { S.settings.allowOverlap = e.target.checked; api.setSettings({ allowOverlap: e.target.checked }); } }), 'Let parts be moved into each other')),
    h('div', { class: 'desc' }, 'Anymaker Vehicle Builder ' + ver + ' · part models and list are read from your game install.')) });
}

function layersMenu(e) {
  const L = S.view.layers;
  const item = (k, label) => ({ label: (L[k] ? '✓ ' : '   ') + label, run: () => { S.view.setLayer(k, !L[k]); } });
  const r = e.currentTarget.getBoundingClientRect();
  contextMenu(r.left, r.bottom + 4, [item('parts', 'Parts'), item('frame', 'Struts'), item('plates', 'Plates'), item('links', 'Pipes, wires, links'), item('nodes', 'Strut corners')]);
}

// ================================================================ keyboard + buttons
function bindUI() {
  for (const b of $$('.tool')) b.addEventListener('click', () => setTool(b.dataset.tool));
  const cmds = {
    new: async () => { if (!S.dirty || await confirmBox('Unsaved changes', 'Start a new build and lose your changes?', 'New build', true)) newDoc(); },
    open: openDialog, save: () => save(false), undo, redo,
    mirror: () => setMirror(!S.mirror.on), help: helpDialog, settings: settingsDialog, focus: frameSel,
  };
  for (const b of $$('[data-cmd]')) b.addEventListener('click', (e) => { if (b.dataset.cmd === 'layers') return layersMenu(e); cmds[b.dataset.cmd] && cmds[b.dataset.cmd](); });
  for (const b of $$('[data-view]')) b.addEventListener('click', () => S.view.view(b.dataset.view));
  $('#mirrorAxis').addEventListener('change', (e) => { S.mirror.axis = +e.target.value; if (S.mirror.on) setMirror(true); });
  $('#docName').addEventListener('change', (e) => { S.docName = e.target.value.trim() || S.docName; updateTitle(); });
  $('#partSearch').addEventListener('input', renderPartList);
  $('#partSearch').addEventListener('keydown', (e) => { if (e.key === 'Enter') { const first = $('.part-row'); if (first) first.click(); } if (e.key === 'Escape') { e.target.value = ''; renderPartList(); e.target.blur(); } });
  $('#sourceFilter').addEventListener('change', renderPartList);
  $('#showBuilding').addEventListener('change', renderPartList);
  for (const t of $$('.tab')) t.addEventListener('click', () => switchTab(t.dataset.tab));
  api.listCreations().then((l) => { creationNames = new Set((l || []).map((x) => x.name)); });
  const held = new Set();
  window.addEventListener('keyup', (e) => { held.delete(e.code); if (e.key === 'Shift' && lastMove) { lastMove.shiftKey = false; hoverAgain(); } });
  window.addEventListener('keydown', (e) => { if (e.key === 'Shift' && lastMove && !e.repeat) { lastMove.shiftKey = true; hoverAgain(); } });
  window.addEventListener('keydown', (e) => {
    const typing = /INPUT|TEXTAREA|SELECT/.test(document.activeElement.tagName);
    if (e.key === 'Escape') {
      const m = topModal(); if (m) { m.close(null); return; }
      if (typing) { document.activeElement.blur(); return; }
      if (S.tool === 'link' && linkState.a) { linkState.a = null; linkState.points = []; refreshAll(); return; }
      if (S.tool === 'strut' && strutState.start) { strutState.start = null; S.view.clearOverlay('preview'); return; }
      if (S.tool === 'plate' && plateState.nodes.length) { plateState.nodes = []; S.selNodes = []; refreshAll(); return; }
      if (S.tool !== 'select') { setTool('select'); return; }
      S.sel.clear(); S.selLink = null; S.selNodes = []; refreshAll(); renderToolOptions(); return;
    }
    if (topModal() || typing) return;
    const ctrl = e.ctrlKey || e.metaKey;
    const k = e.key.toLowerCase();
    if (ctrl) {
      const map = { z: undo, y: redo, s: () => save(e.shiftKey), o: openDialog, n: cmds.new, c: () => copySel(false), v: paste, d: () => copySel(true), f: () => { $('#partSearch').focus(); $('#partSearch').select(); }, a: () => { S.sel = new Set(S.cr.allParts(vehicle()).map((c) => c.id)); refreshAll(); renderToolOptions(); } };
      if (k === 'z' && e.shiftKey) { e.preventDefault(); redo(); return; }
      if (map[k]) { e.preventDefault(); map[k](); }
      return;
    }
    if (e.key === 'F1') { e.preventDefault(); helpDialog(); return; }
    if (e.key === 'Delete' || e.key === 'Backspace') { deleteSelection(); return; }
    if (e.key === 'Enter' && S.tool === 'plate') { finishPlate(); return; }
    if (e.key === 'Home') { frameAll(); return; }
    const toolKeys = { v: 'select', b: 'place', n: 'strut', p: 'plate', l: 'link', k: 'paint' };
    if (toolKeys[k]) { if (k === 'b' && !S.stamp) { $('#partSearch').focus(); return; } setTool(toolKeys[k]); return; }
    if (k === 'm') { setMirror(!S.mirror.on); return; }
    if (k === 'f') { frameSel(); return; }
    if ({ 1: 'front', 3: 'left', 7: 'top', 5: 'iso' }[e.key]) { S.view.view({ 1: 'front', 3: 'left', 7: 'top', 5: 'iso' }[e.key]); return; }
    if (['w', 'a', 's', 'd', ' ', 'c'].includes(k)) {
      e.preventDefault();
      S.view.fly(k === 'w' ? 1 : k === 's' ? -1 : 0, k === 'd' ? 1 : k === 'a' ? -1 : 0, k === ' ' ? 1 : k === 'c' ? -1 : 0);
      return;
    }
    const rotKeys = { q: ROT_Y, e: inv(ROT_Y), r: ROT_X, t: ROT_Z };
    if (rotKeys[k]) {
      if (S.tool === 'place' && S.stamp) { S.stampRot = rotMul(rotKeys[k], S.stampRot); hoverAgain(); }
      else if (S.sel.size) rotateSelection(rotKeys[k]);
      return;
    }
    if ((k === '[' || k === ']') && S.tool === 'place' && S.stamp && S.stamp.parts.length === 1) {
      const p0 = S.stamp.parts[0]; const d = S.catalog.get(p0.did);
      const a = d && [2, 0, 1].find((x) => d.modes[x] === 'stretch' || d.modes[x] === 'tile');
      if (a !== undefined) { const step = d.modes[a] === 'tile' ? (d.interval[a] || 1) : 1; const max = d.extMax ? d.extMax[a] : 40; p0.ext[a] = Math.max(0, Math.min(max, (p0.ext[a] || 0) + (k === ']' ? step : -step))); renderToolOptions(); hoverAgain(); status('Length ' + p0.ext[a]); }
      return;
    }
    const arrows = { arrowup: [0, 1], arrowdown: [0, -1], arrowleft: [-1, 0], arrowright: [1, 0] };
    if (arrows[k] && S.sel.size) { e.preventDefault(); moveSelection(cameraAxisDelta(...arrows[k])); return; }
    if ((e.key === 'PageUp' || e.key === 'PageDown') && S.sel.size && S.tool === 'select') { e.preventDefault(); moveSelection([0, e.key === 'PageUp' ? 1 : -1, 0]); return; }
    if ((e.key === 'PageUp' || e.key === 'PageDown') && S.tool !== 'select') {
      e.preventDefault();
      const cur = S.workY ?? Math.round(S.view.floorY + 0.5);
      setWorkY(cur + (e.key === 'PageUp' ? 1 : -1) * (e.shiftKey ? 5 : 1));
      return;
    }
    if (k === 'g' && S.tool !== 'select') { setWorkY(null); return; }
  });
}
const inv = (m) => [m[0], m[3], m[6], m[1], m[4], m[7], m[2], m[5], m[8]];

window.addEventListener('error', (e) => { console.error(e.error || e.message); toast('Something went wrong: ' + (e.message || e), 'err', 6000); });
boot().catch((e) => { console.error(e); loading(true, 'Could not start: ' + e.message); });
window.__vb = { mirrorTarget, moveSelection, rotateSelection, deleteSelection, mirrorSelection, copySel, loadDoc, setTool, pickPart, setTheme, commit, setMirror, frameAll, openDialog, editMc, save, switchTab, undo, redo };
