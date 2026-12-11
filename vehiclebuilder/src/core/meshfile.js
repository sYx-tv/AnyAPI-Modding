// Reader for the game's .mesh (v5) files and the colour palette texture.
// Format notes: docs/vehicle-builder.md. Returns plain arrays so it works in
// Node (tests) and the browser.

export function parseMesh(buf) {
  const dv = new DataView(buf.buffer || buf, buf.byteOffset || 0, buf.byteLength);
  let o = 0;
  const u32 = () => { const v = dv.getUint32(o, true); o += 4; return v; };
  const f64 = () => { const v = dv.getFloat64(o, true); o += 8; return v; };
  const str = () => { const n = u32(); const s = new TextDecoder().decode(new Uint8Array(dv.buffer, dv.byteOffset + o, n)); o += n; return s; };
  const magic = String.fromCharCode(dv.getUint8(0), dv.getUint8(1), dv.getUint8(2), dv.getUint8(3));
  if (magic !== 'mesh') throw new Error('not a mesh file');
  o = 4;
  const version = u32();
  if (version !== 5) throw new Error('mesh version ' + version);
  const nodeCount = u32();
  const SIZES = { 0: 0, 1: 4, 2: 8, 3: 12, 4: 16, 5: 4, 6: 4 };
  const nodes = [];
  for (let n = 0; n < nodeCount; n++) {
    const name = str();
    const fmt = [];
    for (let i = 0; i < 8; i++) { const t = u32(), s = u32(); if (t) fmt.push({ t, s }); }
    u32(); // material
    for (let i = 0; i < 5; i++) str(); // textures
    const bounds = [f64(), f64(), f64(), f64(), f64(), f64()];
    let stride = 0; const offs = {};
    for (const f of fmt) { offs[f.s] = { off: stride, t: f.t }; stride += SIZES[f.t]; }
    const vbytes = u32();
    const vstart = o; o += vbytes;
    const ibytes = u32();
    const istart = o; o += ibytes;
    const count = stride ? vbytes / stride : 0;
    const pos = new Float32Array(count * 3), col = new Float32Array(count * 3), nrm = offs[4] ? new Float32Array(count * 3) : null;
    for (let v = 0; v < count; v++) {
      const b = vstart + v * stride;
      const p = offs[1];
      pos[v * 3] = dv.getFloat32(b + p.off, true); pos[v * 3 + 1] = dv.getFloat32(b + p.off + 4, true); pos[v * 3 + 2] = dv.getFloat32(b + p.off + 8, true);
      if (offs[2]) { const c = b + offs[2].off; col[v * 3] = dv.getUint8(c) / 255; col[v * 3 + 1] = dv.getUint8(c + 1) / 255; col[v * 3 + 2] = dv.getUint8(c + 2) / 255; }
      else { col[v * 3] = col[v * 3 + 1] = col[v * 3 + 2] = 0.5; }
      if (nrm) { const c = b + offs[4].off; nrm[v * 3] = dv.getFloat32(c, true); nrm[v * 3 + 1] = dv.getFloat32(c + 4, true); nrm[v * 3 + 2] = dv.getFloat32(c + 8, true); }
    }
    const idx = new Uint32Array(ibytes / 4);
    for (let i = 0; i < idx.length; i++) idx[i] = dv.getUint32(istart + i * 4, true);
    nodes.push({ name, pos, col, nrm, idx, bounds });
  }
  return { nodes };
}

// rom/textures/color_palette.txtr: 16-byte header, RGBA8 pixels; every fully
// opaque pixel is one palette entry, in order.
export function parsePalette(buf) {
  const u8 = new Uint8Array(buf.buffer || buf, buf.byteOffset || 0, buf.byteLength);
  const out = [];
  for (let o = 16; o + 4 <= u8.length; o += 4) if (u8[o + 3] === 255) out.push([u8[o], u8[o + 1], u8[o + 2]]);
  return out;
}

// The 10 paint marker colours (vehicle_component_mesh_builder.G_COLOR_REPLACEMENTS):
// a mesh vertex within distance 2 of marker k is drawn in the part's paint slot k.
export const PAINT_MARKERS = [
  [153, 0, 0], [153, 38, 0], [153, 76, 0], [153, 114, 0], [153, 153, 0],
  [76, 153, 0], [0, 153, 0], [0, 153, 153], [0, 0, 153], [76, 0, 153],
];
export function markerSlot(r, g, b) {
  for (let k = 0; k < 10; k++) { const m = PAINT_MARKERS[k]; if (Math.abs(m[0] - r) + Math.abs(m[1] - g) + Math.abs(m[2] - b) <= 2) return k; }
  return -1;
}
