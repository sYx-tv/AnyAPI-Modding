// File access shared by the Electron app and the dev server (tools/devserver.mjs).
const fs = require('fs');
const path = require('path');
const os = require('os');

let cfg = { settingsFile: () => path.join(os.homedir(), '.anymaker-vehicle-builder.json'), appData: () => process.env.APPDATA || path.join(os.homedir(), 'AppData', 'Roaming') };
function configure(c) { cfg = { ...cfg, ...c }; }

function readSettings() { try { return JSON.parse(fs.readFileSync(cfg.settingsFile(), 'utf8')); } catch { return {}; } }
function writeSettings(s) { fs.mkdirSync(path.dirname(cfg.settingsFile()), { recursive: true }); fs.writeFileSync(cfg.settingsFile(), JSON.stringify(s, null, 2)); }

const isGameDir = (d) => d && fs.existsSync(path.join(d, 'rom', 'data', 'vehicle_component_definitions.json'));

function steamLibraries() {
  const roots = ['C:\\Program Files (x86)\\Steam', 'C:\\Program Files\\Steam', path.join(os.homedir(), '.steam', 'steam'), path.join(os.homedir(), '.local', 'share', 'Steam')];
  const libs = new Set(roots);
  for (const r of roots) {
    try {
      const vdf = fs.readFileSync(path.join(r, 'steamapps', 'libraryfolders.vdf'), 'utf8');
      for (const m of vdf.matchAll(/"path"\s+"([^"]+)"/g)) libs.add(m[1].replace(/\\\\/g, '\\'));
    } catch { /* not here */ }
  }
  return [...libs];
}

function detect() {
  const s = readSettings();
  let gameDir = isGameDir(s.gameDir) ? s.gameDir : null;
  if (!gameDir) for (const lib of steamLibraries()) { const d = path.join(lib, 'steamapps', 'common', 'Anymaker'); if (isGameDir(d)) { gameDir = d; break; } }
  if (!gameDir && isGameDir(process.env.ANYMAKER_DIR)) gameDir = process.env.ANYMAKER_DIR;
  // installed inside the game folder (<game>\Vehicle Builder\...)
  if (!gameDir && process.resourcesPath) for (const up of ['..', '../..', '../../..']) { const d = path.resolve(process.resourcesPath, up); if (isGameDir(d)) { gameDir = d; break; } }
  let creationsDir = s.creationsDir && fs.existsSync(s.creationsDir) ? s.creationsDir : path.join(cfg.appData(), 'Anymaker', 'creations');
  if (process.env.ANYMAKER_CREATIONS) creationsDir = process.env.ANYMAKER_CREATIONS;
  return { gameDir, creationsDir, found: !!gameDir, creationsExists: fs.existsSync(creationsDir) };
}

function safeJoin(base, rel) {
  const p = path.resolve(base, rel);
  if (!p.startsWith(path.resolve(base))) throw new Error('path outside folder');
  return p;
}
const validName = (n) => typeof n === 'string' && /^[^\\/:*?"<>|]{1,80}$/.test(n) && !n.startsWith('.');

const api = {
  getSettings: () => readSettings(),
  setSettings: (patch) => { const s = { ...readSettings(), ...patch }; writeSettings(s); return s; },
  detect: () => detect(),
  readRom: (rel) => {
    const { gameDir } = detect(); if (!gameDir) return null;
    try { const b = fs.readFileSync(safeJoin(path.join(gameDir, 'rom'), rel)); return b.buffer.slice(b.byteOffset, b.byteOffset + b.byteLength); } catch { return null; }
  },
  readRomText: (rel) => {
    const { gameDir } = detect(); if (!gameDir) return null;
    try { return fs.readFileSync(safeJoin(path.join(gameDir, 'rom'), rel), 'utf8'); } catch { return null; }
  },
  romMeshList: () => {
    const { gameDir } = detect(); if (!gameDir) return [];
    try { return fs.readdirSync(path.join(gameDir, 'rom', 'meshes', 'components')); } catch { return []; }
  },
  // every part-definition JSON a mod wrote under "AnyAPI and Modding"
  listModDefs: () => {
    const { gameDir } = detect(); if (!gameDir) return [];
    const root = path.join(gameDir, 'AnyAPI and Modding');
    const out = [];
    const walk = (dir, depth) => {
      let ents = [];
      try { ents = fs.readdirSync(dir, { withFileTypes: true }); } catch { return; }
      for (const e of ents) {
        if (e.name.startsWith('.') || e.name === 'backups') continue;
        const p = path.join(dir, e.name);
        if (e.isDirectory() && depth < 3) walk(p, depth + 1);
        else if (e.isFile() && e.name.endsWith('.json') && fs.statSync(p).size < 8e6) {
          try {
            const text = fs.readFileSync(p, 'utf8');
            if (!text.includes('"definitions"') || !(text.includes('"surfaces"') || text.includes('"mesh_file"'))) continue;
            const rel = path.relative(root, p).split(path.sep);
            out.push({ folder: rel[0] === 'mods' ? rel[1] : rel[0], file: rel.join('/'), text });
          } catch { /* unreadable */ }
        }
      }
    };
    walk(root, 0);
    return out;
  },
  listCreations: () => {
    const { creationsDir } = detect();
    let names = [];
    try { names = fs.readdirSync(creationsDir); } catch { return []; }
    return names.filter((n) => n.endsWith('.data')).map((n) => {
      const base = n.slice(0, -5), st = fs.statSync(path.join(creationsDir, n));
      return { name: base, mtime: st.mtimeMs, size: st.size, png: names.includes(base + '.png') };
    }).sort((a, b) => b.mtime - a.mtime);
  },
  readCreation: (name, withPng) => {
    const { creationsDir } = detect();
    if (!validName(name)) throw new Error('bad name');
    const p = (ext) => path.join(creationsDir, name + ext);
    const data = fs.readFileSync(p('.data'), 'utf8');
    let meta = null, png = null;
    try { meta = fs.readFileSync(p('.meta'), 'utf8'); } catch { /* none */ }
    if (withPng) try { png = 'data:image/png;base64,' + fs.readFileSync(p('.png')).toString('base64'); } catch { /* none */ }
    return { data, meta, png };
  },
  writeCreation: (name, data, meta, overwrite) => {
    const { creationsDir } = detect();
    if (!validName(name)) return { ok: false, error: 'That name has characters Windows does not allow.' };
    fs.mkdirSync(creationsDir, { recursive: true });
    const p = (ext) => path.join(creationsDir, name + ext);
    let backup = null;
    if (fs.existsSync(p('.data'))) {
      if (!overwrite) return { ok: false, exists: true };
      const bdir = path.join(creationsDir, '.vehicle-builder-backups');
      fs.mkdirSync(bdir, { recursive: true });
      const stamp = new Date().toISOString().replace(/[:.]/g, '-');
      for (const ext of ['.data', '.meta']) if (fs.existsSync(p(ext))) fs.copyFileSync(p(ext), path.join(bdir, name + '-' + stamp + ext));
      backup = bdir;
      // keep the newest 20 backups per name
      const mine = fs.readdirSync(bdir).filter((f) => f.startsWith(name + '-') && f.endsWith('.data')).sort();
      for (const f of mine.slice(0, Math.max(0, mine.length - 20))) for (const ext of ['.data', '.meta']) { try { fs.unlinkSync(path.join(bdir, f.slice(0, -5) + ext)); } catch { /* gone */ } }
    }
    fs.writeFileSync(p('.data.tmp'), data); fs.renameSync(p('.data.tmp'), p('.data'));
    fs.writeFileSync(p('.meta'), meta);
    return { ok: true, path: p('.data'), backup };
  },
  statCreation: (name) => {
    const { creationsDir } = detect();
    if (!validName(name)) return null;
    try { const st = fs.statSync(path.join(creationsDir, name + '.data')); return { mtime: st.mtimeMs, size: st.size }; } catch { return null; }
  },
  deleteCreation: () => ({ ok: false, error: 'not supported' }),
};

module.exports = { api, configure, detect };
