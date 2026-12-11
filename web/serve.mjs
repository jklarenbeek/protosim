import { createServer } from 'node:http';
import { readFile, stat } from 'node:fs/promises';
import { resolve, extname, sep } from 'node:path';
import { buildSite, output } from './build.mjs';

await buildSite();
const types = { '.html': 'text/html; charset=utf-8', '.js': 'text/javascript; charset=utf-8', '.css': 'text/css; charset=utf-8', '.svg': 'image/svg+xml', '.pdf': 'application/pdf', '.json': 'application/json', '.xml': 'application/xml' };
const port = Number(process.env.PORT || 4173);
const server = createServer(async (req, res) => {
  try {
    const url = new URL(req.url, 'http://localhost');
    // Both paths work so QA can verify the actual GitHub project subpath.
    const path = decodeURIComponent(url.pathname).replace(/^\/protosim(?:\/|$)/, '/');
    let file = resolve(output, '.' + path);
    if (file !== output && !file.startsWith(output + sep)) { res.writeHead(403).end(); return; }
    if ((await stat(file)).isDirectory()) file = resolve(file, 'index.html');
    res.writeHead(200, { 'Content-Type': types[extname(file)] || 'application/octet-stream', 'Cache-Control': 'no-store' });
    res.end(await readFile(file));
  } catch { res.writeHead(404, { 'Content-Type': 'text/plain' }).end('Not found'); }
});
server.listen(port, '127.0.0.1', () => console.log(`Local: http://127.0.0.1:${port}/protosim/`));
for (const signal of ['SIGINT', 'SIGTERM']) process.on(signal, () => server.close(() => process.exit(0)));
