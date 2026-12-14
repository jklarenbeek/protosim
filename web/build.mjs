import { publishLab } from './lab/build.mjs';
import { build } from 'esbuild';
import { readFile, writeFile, mkdir, cp, rm } from 'node:fs/promises';
import { realpathSync, existsSync } from 'node:fs';
import { createRequire } from 'node:module';
import { fileURLToPath } from 'node:url';
import { resolve, relative, isAbsolute, sep } from 'node:path';
import { h, renderToString } from '@jarenjs/view';
import { initialState } from './src/model.mjs';
import { siteView } from './src/view.mjs';
import { collectDocuments, renderDocument, reportPage, repositories } from './docs.mjs';
import { libraryPage, docsHead, documentLayout, libraryLayout } from './src/docs-layout.mjs';

export const root = realpathSync(fileURLToPath(new URL('../', import.meta.url)));
export const output = resolve(root, 'dist/site');

// The build must consume every Jaren edge from the gitlink, never npm.
export function verifyJarenSources() {
  const vendor = realpathSync(resolve(root, 'libraries/jarenjs'));
  const queue = [['@jarenjs/view', import.meta.url], ['@jarenjs/md', import.meta.url], ['@jarenjs/mermaid', import.meta.url]];
  const seen = new Set();
  while (queue.length) {
    const [name, from] = queue.pop();
    if (seen.has(name)) continue;
    seen.add(name);
    const require = createRequire(from);
    const manifest = realpathSync(require.resolve(`${name}/package.json`));
    const rel = relative(vendor, manifest);
    if (isAbsolute(rel) || rel === '..' || rel.startsWith(`..${sep}`)) throw new Error(`${name} is not resolved from the JarenJS submodule`);
    const pkg = require(manifest);
    for (const [dep, version] of Object.entries(pkg.dependencies ?? {})) {
      if (dep.startsWith('@jarenjs/')) {
        const installed = createRequire(manifest)(createRequire(manifest).resolve(`${dep}/package.json`));
        if (installed.version !== version) throw new Error(`JarenJS version mismatch: ${name} needs ${dep}@${version}`);
        queue.push([dep, manifest]);
      }
    }
  }
  return [...seen].sort();
}

function shell(assets, page, content, catalog = null) {
  const html = '<!doctype html>\n' + renderToString(h('html', { lang: 'en', 'data-theme': 'dark' }, docsHead(page, assets['docs.css']),
    h('body', {}, content, catalog ? h('script', { type: 'application/json', id: 'document-catalog' }, 'DOCUMENT_CATALOG_PLACEHOLDER') : null,
      h('script', { type: 'module', src: assets['docs.js'] }))));
  return catalog ? html.replace('DOCUMENT_CATALOG_PLACEHOLDER', () => JSON.stringify(catalog).replace(/</g, '\\u003c')) : html;
}

export async function buildSite() {
  const sources = verifyJarenSources();
  // Only clear our generated directory, after validating its actual location.
  if (existsSync(output)) {
    if (relative(root, realpathSync(output)) !== ['dist', 'site'].join(sep)) throw new Error('Unexpected site output path');
    await rm(output, { recursive: true });
  }
  await mkdir(resolve(output, 'assets'), { recursive: true });
  // The client hydrates the whole page. An older client can overwrite newer HTML.
  const play = process.env.PROTOSIM_PLAY === '1';
  const assets = {};
  const inputs = new Set();
  for (const [ext, entries] of Object.entries({
    js: { site: 'client.mjs', docs: 'docs-client.mjs', ...(play && {lab: '../lab/client.mjs'}) },
    css: { site: 'styles.css', docs: 'docs.css', ...(play && {lab: '../lab/lab.css'}) },
  })) {
    const result = await build({
      entryPoints: Object.entries(entries).map(([out, file]) => ({ out, in: resolve(root, 'web/src', file) })),
      outdir: resolve(output, 'assets'), entryNames: '[name]-[hash]', bundle: true,
      minify: true, format: 'esm', platform: 'browser', target: ['es2022'], metafile: true,
    });
    for (const input of Object.keys(result.metafile.inputs)) inputs.add(input);
    for (const [file, info] of Object.entries(result.metafile.outputs)) {
      const name = Object.keys(entries).find(key => resolve(info.entryPoint) === resolve(root, 'web/src', entries[key]));
      if (!name) throw new Error('Unmapped entry point ' + file);
      assets[name + '.' + ext] = './' + relative(output, file).split(sep).join('/');
    }
  }
  await writeFile(resolve(output, 'build-manifest.json'), JSON.stringify({
    framework: 'JarenJS', sources, assets, inputs: [...inputs].sort(),
  }, null, 2));
  const template = await readFile(resolve(root, 'web/index.html'), 'utf8');
  await writeFile(resolve(output, 'index.html'), template
    .replace('./assets/site.css', assets['site.css']).replace('./assets/site.js', assets['site.js'])
    .replace('<!--APP-->', () => renderToString(siteView({ ...initialState, play, workbench: play && process.env.PROTOSIM_WORKBENCH === '1' }))));
  await cp(resolve(root, 'web/public'), resolve(output, 'assets'), { recursive: true });
  for (const name of ['protosim-circuit', 'protosim-edit']) {
    await mkdir(resolve(output, 'schemas', name), { recursive: true });
    await cp(resolve(root, 'schemas', name + '.schema.json'), resolve(output, 'schemas', name, '0.1'));
  }
  await cp(resolve(root, 'documents/Protosim_Protoduino_Functional_Technical_Report.pdf'), resolve(output, 'assets/technical-report.pdf'));
  const lessons = play ? await publishLab(root, output, assets) : [];
  const documents = await collectDocuments(root);
  const pages = [...documents, reportPage];
  const catalog = pages.map(({ markdown, ...page }) => page);
  const properties = await readFile(resolve(root, repositories.Protoduino.directory, 'library.properties'), 'utf8');
  const versions = {
    protosim: JSON.parse(await readFile(resolve(root, 'package.json'), 'utf8')).version,
    protoduino: /^version=(\S+)/m.exec(properties)?.[1],
  };
  if (!versions.protosim || !versions.protoduino) throw new Error('Missing documentation source version');
  await writeFile(resolve(output, 'docs.html'), shell(assets, libraryPage, libraryLayout(catalog, versions), catalog));
  await writeFile(resolve(output, 'docs-manifest.json'), JSON.stringify(catalog.map(({ text, ...page }) => page), null, 2));
  for (const page of pages) {
    const repo = repositories[page.project];
    page.sourceUrl = `${repo.url}/blob/${repo.ref}/${page.source}`;
    const rendered = page.file === 'report.html'
      ? { html: (await Promise.all([1, 2, 3, 4].map(n => readFile(resolve(root, `documents/report/part${n}.html`), 'utf8')))).join('\n').replace(/<(\/?)h1>/g, '<$1h2>'), headings: [] }
      : await renderDocument(page, pages, root, output, lessons);
    rendered.html = rendered.html.replace(/<table\b/g, '<div class="doc-table-wrap" tabindex="0" role="region" aria-label="Documentation table"><table').replace(/<\/table>/g, '</table></div>');
    await writeFile(resolve(output, page.file), shell(assets, page, documentLayout(page, pages, rendered, play)).replace('DOCUMENT_BODY_PLACEHOLDER', () => rendered.html));
  }
  await writeFile(resolve(output, '.nojekyll'), '');
  await writeFile(resolve(output, 'sitemap.xml'), `<?xml version="1.0" encoding="UTF-8"?><urlset xmlns="http://www.sitemaps.org/schemas/sitemap/0.9">${['', 'docs.html', ...(play ? ['play.html'] : []), ...pages.map(p => p.file)].map(file => `<url><loc>https://jklarenbeek.github.io/protosim/${file}</loc></url>`).join('')}</urlset>`);
  console.log(`Built ${pages.length + 2 + Number(play)} pages in dist/site using ${sources.join(', ')} from the JarenJS submodule.`);
}

if (process.argv[1] && resolve(process.argv[1]) === fileURLToPath(import.meta.url)) await buildSite();
