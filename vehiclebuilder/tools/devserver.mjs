// Runs the builder page in a normal browser for development and screenshots.
// ANYMAKER_DIR=<game folder> ANYMAKER_CREATIONS=<creations folder> node tools/devserver.mjs [port]
import http from 'node:http';
import fs from 'node:fs';
import path from 'node:path';
import { createRequire } from 'node:module';
const require = createRequire(import.meta.url);
const backend = require('../backend.cjs');
const root = path.resolve(path.dirname(new URL(import.meta.url).pathname), '..', 'src');
const types = { '.html': 'text/html', '.js': 'text/javascript', '.css': 'text/css', '.png': 'image/png', '.svg': 'image/svg+xml', '.woff2': 'font/woff2' };
const port = +process.argv[2] || 5177;
http.createServer(async (req, res) => {
  try {
    if (req.url.startsWith('/api/')) {
      const name = req.url.slice(5);
      let body = '';
      for await (const ch of req) body += ch;
      const args = body ? JSON.parse(body) : [];
      let r = await backend.api[name](...args);
      if (r instanceof ArrayBuffer) { res.writeHead(200, { 'content-type': 'application/octet-stream' }); return res.end(Buffer.from(r)); }
      res.writeHead(200, { 'content-type': 'application/json' });
      return res.end(JSON.stringify(r === undefined ? null : r));
    }
    let p = decodeURIComponent(req.url.split('?')[0]);
    if (p === '/') p = '/index.html';
    const f = path.join(root, p);
    if (!f.startsWith(root) || !fs.existsSync(f)) { res.writeHead(404); return res.end(); }
    res.writeHead(200, { 'content-type': types[path.extname(f)] || 'application/octet-stream' });
    fs.createReadStream(f).pipe(res);
  } catch (e) { res.writeHead(500); res.end(String(e && e.stack || e)); }
}).listen(port, () => console.log('http://localhost:' + port));
