// Loads the part catalog and creations, round-trips them and runs the checks.
// usage: node tools/selftest.mjs <rom dir> <creation.data>...
import fs from 'node:fs';
import { Catalog } from '../src/core/catalog.js';
import { Creation } from '../src/core/creation.js';
import { runChecks } from '../src/core/checks.js';
import { placedGeometry } from '../src/core/catalog.js';
import { parseMesh } from '../src/core/meshfile.js';

const [rom, ...files] = process.argv.slice(2);
const cat = new Catalog();
cat.addAll(JSON.parse(fs.readFileSync(rom + '/data/vehicle_component_definitions.json', 'utf8')).definitions, 'Anymaker');
const modDir = process.env.MODS;
if (modDir) for (const f of fs.readdirSync(modDir, { recursive: true })) {
  if (!String(f).endsWith('.json') || String(f).startsWith('.manager')) continue;
  try { const d = JSON.parse(fs.readFileSync(modDir + '/' + f, 'utf8')); const L = (d.definitions || []).filter((x) => x.zones || x.surfaces); if (L.length) cat.addAll(L, String(f).split(/[\\/]/)[0]); } catch {}
}
let fail = 0;
for (const f of files) {
  const text = fs.readFileSync(f, 'utf8');
  const cr = Creation.fromJSON(text);
  const back = JSON.parse(cr.toData()), orig = JSON.parse(text);
  // round trip: same components by name
  const names = (d) => d.vehicles.vehicles.flatMap((v) => v.grids.flatMap((g) => g.components.map((c) => d.definitions.components[c.def]))).join();
  if (names(back) !== names(orig)) { console.log('ROUNDTRIP MISMATCH', f); fail++; }
  const counts = {};
  cr.vehicles.forEach((v, vi) => { for (const w of runChecks(cr, cat, vi)) { const k = w.level + ' ' + w.code; counts[k] = (counts[k] || 0) + 1; } });
  console.log(f.split('/').pop(), JSON.stringify(counts));
  if (process.env.SHOW) cr.vehicles.forEach((v, vi) => runChecks(cr, cat, vi).filter((w) => w.code === process.env.SHOW && (!process.env.LEVEL || w.level === process.env.LEVEL)).slice(0, 8).forEach((w) => console.log('   ', w.msg, w.comps.join(' '))));
}
const meshDir = rom + '/meshes/components';
if (fs.existsSync(meshDir)) {
  let n = 0;
  for (const m of fs.readdirSync(meshDir)) { try { const r = parseMesh(fs.readFileSync(meshDir + '/' + m)); n++; if (!r.nodes.length) throw new Error('no nodes'); } catch (e) { console.log('MESH FAIL', m, e.message); fail++; } }
  console.log('meshes ok', n);
}
process.exit(fail ? 1 : 0);
