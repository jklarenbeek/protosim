import { createServer } from 'node:http';
import { readFile, stat } from 'node:fs/promises';
import { resolve, extname, sep } from 'node:path';
import { buildSite, output } from './build.mjs';

await buildSite();
const types = { '.wasm': 'application/wasm', '.mjs': 'text/javascript; charset=utf-8', '.html': 'text/html; charset=utf-8', '.js': 'text/javascript; charset=utf-8', '.css': 'text/css; charset=utf-8', '.svg': 'image/svg+xml', '.png': 'image/png', '.mp4': 'video/mp4', '.pdf': 'application/pdf', '.json': 'application/json', '.xml': 'application/xml' };
const port = Number(process.env.PORT || 4173);
const server = createServer(async (req, res) => {
  try {
    const url = new URL(req.url, 'http://localhost');
    // Both paths work so QA can verify the actual GitHub project subpath.
    const path = decodeURIComponent(url.pathname).replace(/^\/protosim(?:\/|$)/, '/');
    let file = resolve(output, '.' + path);
    if (file !== output && !file.startsWith(output + sep)) { res.writeHead(403).end(); return; }
    if ((await stat(file)).isDirectory()) file = resolve(file, 'index.html');
    const ext = extname(file);
    const data = await readFile(file);
    const headers = { 'Content-Type': types[ext] || 'application/octet-stream', 'Cache-Control': 'no-store' };
    // Desktop and mobile video players use a single byte range to seek.
    if (ext === '.mp4') {
      headers['Accept-Ranges'] = 'bytes';
      const range = /^bytes=(\d*)-(\d*)$/.exec(req.headers.range ?? '');
      if (req.method === 'GET' && range && (range[1] || range[2])) {
        const start = range[1] ? Number(range[1]) : Math.max(0, data.length - Number(range[2]));
        const end = range[1] && range[2] ? Math.min(Number(range[2]), data.length - 1) : data.length - 1;
        if (start > end) {
          res.writeHead(416, { ...headers, 'Content-Range': `bytes */${data.length}` }).end();
          return;
        }
        headers['Content-Range'] = `bytes ${start}-${end}/${data.length}`;
        res.writeHead(206, { ...headers, 'Content-Length': end - start + 1 }).end(data.subarray(start, end + 1));
        return;
      }
    }
    res.writeHead(200, { ...headers, 'Content-Length': data.length }).end(data);
  } catch { res.writeHead(404, { 'Content-Type': 'text/plain' }).end('Not found'); }
});
server.listen(port, '127.0.0.1', () => console.log(`Local: http://127.0.0.1:${port}/protosim/`));
for (const signal of ['SIGINT', 'SIGTERM']) process.on(signal, () => server.close(() => process.exit(0)));
