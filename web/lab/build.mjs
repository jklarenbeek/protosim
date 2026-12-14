import { createHash } from 'node:crypto';
import { readFile, mkdir, writeFile, copyFile } from 'node:fs/promises';
import { resolve } from 'node:path';
import { h, renderToString } from '@jarenjs/view';
import { logo } from '../src/view.mjs';

export async function publishLab(root, output, assets) {
  const built = resolve(root, 'build/web');
  const catalog = JSON.parse(await readFile(resolve(built, 'catalog.json')));
  const digest = createHash('sha256');
  const files = new Map();
  async function add(name, path, expected) {
    const data = await readFile(path);
    if (expected && createHash('sha256').update(data).digest('hex') !== expected)
      throw Error('Repackage ' + name);
    digest.update(name).update(data);
    files.set(name, path);
  }
  for (const core of ['avr', ...(catalog.some((c) => c.target.startsWith('rp')) ? ['rp2'] : [])]) {
    for (const ext of ['mjs', 'wasm']) await add(core + '.' + ext, resolve(built, core + '.' + ext));
  }
  for (const name of ['editor.mjs', 'editor.wasm']) await add(name, resolve(built, name));
  await add('api.mjs', resolve(root, 'web/engine/api.mjs'));
  const workbench = process.env.PROTOSIM_WORKBENCH === '1';
  if (workbench) {
    for (const name of ['workbench.mjs', 'workbench.wasm', 'workbench-sources.zip'])
      await add(name, resolve(built, name));
    await add('workbench-host.mjs', resolve(root, 'web/engine/workbench-host.mjs'));
  }
  const compiler = process.env.PROTOSIM_COMPILE === '1';
  if (compiler) await add('compiler.mjs', resolve(root, 'web/engine/compiler.mjs'));
  for (const file of ['session.mjs', 'worker.mjs']) await add(file, resolve(root, 'web/engine', file));
  for (const item of catalog) {
    if (!/^[\w-]+$/.test(item.id)) throw Error('Unexpected lesson name');
    for (const [ext, hash] of [
      ['elf', item.sha256],
      ['json', item.document],
    ]) {
      const file = item.id + '.' + ext;
      await add(file, resolve(built, 'lessons', file), hash);
    }
  }
  await add('sources.zip', resolve(built, 'sources.zip'));
  const directory = './assets/engine-' + digest.digest('hex').slice(0, 16) + '/';
  await mkdir(resolve(output, directory), { recursive: true });
  await Promise.all([...files].map(([file, source]) => copyFile(source, resolve(output, directory, file))));
  // The stable entry point always resolves its engine from the matching build.
  await writeFile(resolve(output, 'circuit-api.mjs'), "export * from '" + directory + "api.mjs';\n");
  const script = JSON.stringify(catalog).replace(/</g, '\\u003c');
  const html = h(
    'html',
    { lang: 'en' },
    h(
      'head',
      {},
      h('meta', { charset: 'utf-8' }),
      h('meta', { name: 'viewport', content: 'width=device-width, initial-scale=1' }),
      h('meta', { name: 'theme-color', content: '#101415' }),
      h('title', {}, 'Circuit lab · Protosim'),
      h('link', { rel: 'icon', href: './assets/favicon.svg' }),
      h('link', { rel: 'stylesheet', href: assets['lab.css'] }),
    ),
    h(
      'body',
      {
        'data-engine': directory,
        'data-workbench': workbench ? 'on' : 'off',
        'data-compiler': compiler ? 'uno' : 'off',
      },
      h(
        'header',
        { class: 'lab-top' },
        logo(),
        h(
          'nav',
          {},
          h('a', { href: './play.html' }, 'All circuits'),
          h('a', { href: './circuits.html' }, 'Guide'),
        ),
      ),
      h(
        'main',
        { id: 'workspace' },
        h(
          'div',
          { class: 'intro' },
          h('p', { class: 'kicker' }, 'PROTOSIM  /  PROTODUINO'),
          h('h1', {}, 'Circuit lab'),
          h('p', {}, 'Pick an experiment. Run the firmware, change a part and see what happens.'),
        ),
        h('noscript', {}, 'Enable JavaScript and WebAssembly to run the simulator.'),
        h(
          'div',
          { class: 'filters' },
          h('input', {
            id: 'query',
            type: 'search',
            placeholder: 'Search by sketch, chip or question',
            'aria-label': 'Search lessons',
          }),
          h(
            'select',
            { id: 'filter', 'aria-label': 'Filter by board' },
            ['All boards', ...new Set(catalog.map((x) => x.target))].map((t) => h('option', {}, t)),
          ),
          h('output', { id: 'count' }, catalog.length + ' lessons'),
        ),
        h(
          'div',
          { class: 'cards' },
          catalog.map((item) =>
            h(
              'article',
              { 'data-id': item.id },
              h('small', {}, item.project + ' · ' + item.target),
              h('h2', {}, item.title),
              h('small', { class: 'sketch-name' }, item.source.split('/').at(-1)),
              h('p', {}, item.question),
              h(
                'a',
                { href: './play.html?lesson=' + item.id, 'aria-label': 'Play circuit · ' + item.title },
                'Play circuit →',
              ),
            ),
          ),
        ),
      ),
      h(
        'footer',
        {},
        h('a', { href: './circuit-api.html' }, 'Circuit editing API'),
        ' · Protosim · simavr (GPLv3+) · Bramble · yyjson · Emscripten  /  ',
        h(
          'a',
          { href: directory + 'sources.zip', download: 'protosim-web-source.zip' },
          'Engine source, build scripts and licenses',
        ),
        workbench
          ? h(
              'span',
              {},
              ' · ',
              h(
                'a',
                { href: directory + 'workbench-sources.zip', download: 'protosim-workbench-source.zip' },
                'Workbench dependencies and licenses',
              ),
            )
          : null,
      ),
      h('script', { type: 'application/json', id: 'catalog' }, 'CATALOG_DATA'),
      h('script', { type: 'module', src: assets['lab.js'] }),
    ),
  );
  await writeFile(
    resolve(output, 'play.html'),
    '<!doctype html>\n' + renderToString(html).replace('CATALOG_DATA', () => script),
  );
  return catalog;
}
