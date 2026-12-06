// The file API: Electron's preload bridge, or the dev server over HTTP.
const BIN = new Set(['readRom']);
export const api = window.builderAPI || new Proxy({}, {
  get: (_t, name) => async (...args) => {
    if (name === 'onCloseRequest' || name === 'closeOk') return;
    const r = await fetch('/api/' + String(name), { method: 'POST', body: JSON.stringify(args) });
    if (!r.ok) throw new Error(await r.text());
    if (BIN.has(name)) { if ((r.headers.get('content-type') || '').includes('json')) return null; return r.arrayBuffer(); }
    return r.json();
  },
});
export const isElectron = !!window.builderAPI;
