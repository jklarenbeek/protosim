import test from 'node:test';
import { existsSync } from 'node:fs';
import assert from 'node:assert/strict';
import { readdir, readFile, stat } from 'node:fs/promises';
import { resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { renderToString } from '@jarenjs/view';
import { siteView } from '../src/view.mjs';
import { availableRecipes, circuitReplays, commandFor, filterFlags, flags, initialState, selectTarget, setups, targets } from '../src/model.mjs';
import { verifyJarenSources } from '../build.mjs';
import { collectDocuments, resolveDocumentLink, reportPage, repositories } from '../docs.mjs';
import { filterDocuments, libraryState } from '../src/docs-library.mjs';

const output = fileURLToPath(new URL('../../dist/site/', import.meta.url));

test('JarenJS and all of its runtime dependencies resolve to the pinned source checkout', () => {
  assert.deepEqual(verifyJarenSources(), ['@jarenjs/core', '@jarenjs/md', '@jarenjs/mermaid', '@jarenjs/view']);
});

test('every selectable command is bounded and keeps AVR-only flags off RP targets', () => {
  for (const target of Object.keys(targets)) {
    for (const [recipe] of availableRecipes(target)) {
      const command = commandFor(target, recipe);
      assert.match(command, /--max-steps [1-9]\d*/);
      assert.match(command, new RegExp(`--target ${target}`));
      if (target !== 'avr') assert.doesNotMatch(command, /--profile|--callgraph|--coverage|--dump-regs|-b main/);
      if (recipe === 'multicore') assert.match(command, /--core-skew 3:1/);
      if (recipe === 'pins') assert.match(command, target === 'avr' ? /--pin-log B5/ : /--pin-log GP25/);
    }
  }
  assert.throws(() => commandFor('rp2040', 'profile'), /Unsupported/);
  const blink = commandFor('rp2350', 'pins');
  assert.match(blink, /--pin-duty GP25:100\b/);
  assert.match(blink, /--run-ms 125\b/);
  assert.match(blink, /--warp\b/);
  assert.match(blink, /--max-steps 1000000\b/);
});

test('PWM measures both channels for twelve periods on either Arm target', () => {
  assert.throws(() => commandFor('avr', 'pwm'), /Unsupported/);
  for (const target of ['rp2040', 'rp2350']) {
    const command = commandFor(target, 'pwm');
    for (const pin of ['GP10', 'GP11']) {
      assert.ok(command.includes(`--pin-log ${pin}`));
      assert.ok(command.includes(`--pin-duty ${pin}:2`));
    }
    assert.match(command, /--run-ms 12\b/);
    assert.ok(Number(command.match(/--max-steps (\d+)/)[1]) >= 150000 * 12);
  }
});

test('changing targets replaces an incompatible task, and preserves compatible tasks', () => {
  assert.equal(selectTarget(initialState, 'rp2040').recipe, 'serial');
  assert.equal(selectTarget({ ...initialState, recipe: 'pins' }, 'rp2040').recipe, 'pins');
  assert.equal(selectTarget({ ...initialState, target: 'rp2040', recipe: 'multicore' }, 'rp2350').recipe, 'multicore');
  assert.equal(selectTarget({ ...initialState, target: 'rp2040', recipe: 'pins' }, 'rp2350').recipe, 'pins');
  assert.deepEqual(selectTarget(initialState, 'unknown'), initialState);
});

test('Windows setup selects the host compiler and builds both backends', () => {
  assert.match(setups.windows.command, /libraries\/simavr libraries\/bramble/);
  assert.match(setups.windows.command, /OSArchitecture -eq 'Arm64'/);
  assert.match(setups.windows.command, /'clangarm64', 'clang'/);
  assert.match(setups.windows.command, /'ucrt64', 'gcc'/);
  assert.match(setups.windows.command, /build-simavr-win\.bat \$tools/);
  assert.match(setups.windows.command, /mingw32-make BRAMBLE=1 CC=\$cc/);
});

test('Windows target notes and flag filters cover UART replay and TCP', () => {
  for (const target of ['rp2040', 'rp2350']) assert.match(targets[target].note, /Windows/);
  for (const flag of ['--uart0-in-file', '--uart0-baud']) assert.equal(filterFlags(flag, 'I/O')[0][3], 'Shared');
  assert.match(filterFlags('--wait-tcp', 'I/O')[0][3], /RP2/);
});

test('reference search combines text and category and supports empty results', () => {
  assert.equal(filterFlags().length, flags.length);
  assert.equal(filterFlags('--version', 'Execution')[0][3], 'Shared');
  assert.equal(filterFlags('--gdb-port', 'Debugging')[0][3], 'AVR');
  assert.ok(filterFlags(' UART ').every(row => row.join(' ').toLowerCase().includes('uart')));
  assert.ok(filterFlags('', 'Profiling').every(row => row[2] === 'Profiling'));
  assert.equal(filterFlags('no-such-flag').length, 0);
  assert.equal(filterFlags('UART', 'Reset & flash').length, 0);
});

test('all generated links to Protoduino source match files in the pinned checkout', async () => {
  const { url, ref, directory } = repositories.Protoduino;
  const prefix = `${url}/blob/`;
  const root = fileURLToPath(new URL('../../', import.meta.url));
  const paths = new Set();
  for (const file of (await readdir(output)).filter(name => name.endsWith('.html'))) {
    const html = await readFile(resolve(output, file), 'utf8');
    for (const [, href] of html.matchAll(/href="([^"#?]+)/g)) {
      if (!href.startsWith(prefix)) continue;
      assert.ok(href.startsWith(`${prefix}${ref}/`), `${file} links to the wrong revision: ${href}`);
      paths.add(decodeURIComponent(href.slice(prefix.length + ref.length + 1)));
    }
  }
  assert.ok(paths.size > 0);
  for (const path of paths) await stat(resolve(root, directory, path));
});

test('all generated internal links, assets and fragment identifiers exist under the project subpath', async () => {
  const files = (await readdir(output)).filter(name => name.endsWith('.html'));
  const manifest = JSON.parse(await readFile(resolve(output, 'docs-manifest.json'), 'utf8'));
  assert.equal(files.length, manifest.length + (files.includes('play.html') ? 3 : 2));
  const cache = new Map(await Promise.all(files.map(async file => [resolve(output, file), await readFile(resolve(output, file), 'utf8')])));
  const failures = [];
  for (const [file, html] of cache) {
    assert.match(html, /<html lang="en"/);
    assert.equal([...html.matchAll(/<h1(?:\s|>)/g)].length, 1, `${file} must have one primary heading`);
    const ids = [...html.matchAll(/\sid="([^"]+)"/g)].map(match => match[1]);
    if (new Set(ids).size !== ids.length) failures.push(`${file} has duplicate IDs: ${ids.filter((id, index) => ids.indexOf(id) !== index).join(', ')}`);
    for (const [, url] of html.matchAll(/(?:href|src|poster)="([^"]+)"/g)) {
      if (/^(?:[a-z][a-z\d+.-]*:|\/\/)/i.test(url)) continue;
      assert.ok(!url.startsWith('/'), `Root-absolute URL breaks project Pages: ${url}`);
      const parsed = new URL(url, 'https://example.test/protosim/' + file.split(/[\\/]/).at(-1));
      const fragment = parsed.hash.slice(1);
      let destination = resolve(output, decodeURIComponent(parsed.pathname.replace(/^\/protosim\//, '')));
      if ((await stat(destination)).isDirectory()) destination = resolve(destination, 'index.html');
      assert.ok((await stat(destination)).isFile(), `${url} from ${file} is missing`);
      if (fragment && destination.endsWith('.html')) {
        const target = cache.get(destination) ?? await readFile(destination, 'utf8');
        if (!target.includes(`id="${decodeURIComponent(fragment)}"`)) failures.push(`Missing #${fragment} in ${destination.split(/[\\/]/).at(-1)}, linked from ${file.split(/[\\/]/).at(-1)}`);
      }
    }
  }
  assert.deepEqual(failures, []);
});

test('all repository Markdown is published verbatim with local reader navigation', async () => {
  const root = fileURLToPath(new URL('../../', import.meta.url));
  const documents = await collectDocuments(root);
  const manifest = JSON.parse(await readFile(resolve(output, 'docs-manifest.json'), 'utf8'));
  assert.equal(manifest.length, documents.length + 1);
  assert.ok(documents.filter(doc => doc.project === 'Protoduino').length >= 21);
  for (const doc of documents) {
    assert.ok(manifest.some(entry => entry.file === doc.file && entry.source === doc.source));
    assert.equal(await readFile(resolve(output, 'assets/markdown', doc.project.toLowerCase(), doc.source), 'utf8'), doc.markdown);
  }
  const pages = [...documents, reportPage];
  const scheduler = documents.find(doc => doc.source === 'docs/scheduler.md');
  assert.equal(resolveDocumentLink('./ipc.md#1-message-ipc', scheduler, pages).url, './protoduino-ipc.html#1-message-ipc');
  assert.equal(resolveDocumentLink('../examples/', scheduler, pages).url, './protoduino-examples.html');
  assert.equal(resolveDocumentLink('https://github.com/jklarenbeek/protosim/blob/main/README.md#usage', scheduler, pages).url, './guide.html#usage');
  assert.equal(resolveDocumentLink('https://example.org/doc.md', scheduler, pages).url, 'https://example.org/doc.md');
  assert.equal(resolveDocumentLink('../src/sys/process.h', scheduler, pages).url,
    `https://github.com/jklarenbeek/protoduino/blob/${repositories.Protoduino.ref}/src/sys/process.h`);
  const guide = documents.find(doc => doc.file === 'guide.html');
  assert.equal(resolveDocumentLink('libraries/protoduino/docs/power.md', guide, pages).url, './protoduino-power.html');
});

test('documentation search finds body text and combines repository and topic filters', async () => {
  const documents = await collectDocuments(fileURLToPath(new URL('../../', import.meta.url)));
  const state = { ...libraryState, query: 'PROCESS_CONF_SLEEP', project: 'Protoduino', topic: 'Runtime' };
  const found = filterDocuments(documents, state);
  assert.ok(found.some(doc => doc.file === 'protoduino-power.html'));
  assert.ok(found.every(doc => doc.project === 'Protoduino' && doc.topic === 'Runtime'));
  assert.equal(filterDocuments(documents, { ...state, query: 'no-such-doc-8675309' }).length, 0);
  assert.equal(filterDocuments(documents, libraryState).length, documents.length);
});

test('the editor guide is visible on the homepage, in the library and in reader navigation', async () => {
  const page = name => readFile(resolve(output, name), 'utf8');
  const home = await page('index.html');
  for (const html of [home, await page('docs.html'), await page('guide.html')]) {
    const menu = html.match(/<nav [^>]*id="site-nav"[^>]*>(.*?)<\/nav>/s)?.[1];
    assert.match(menu, /href="\.\/circuits\.html">Circuits<\/a>/);
  }
  assert.match(home, /href="\.\/circuits\.html"[^>]*>Circuit editor guide<\/a>/);
  for (const url of ['circuits.html#desktop-circuit-editor', 'circuit-lessons.html', 'circuit-components.html', 'circuit-labs.html']) {
    assert.ok(home.includes(`href="./${url}"`), url);
  }
  assert.match(await page('docs.html'), /class="library-starts".*?href="\.\/circuits\.html".*?<strong>protosim-circuit<\/strong>/s);
  const documents = await collectDocuments(fileURLToPath(new URL('../../', import.meta.url)));
  for (const query of ['protosim-circuit', 'protosim circuit', 'circuit', 'circuit editor', 'circuit simulator']) {
    assert.equal(filterDocuments(documents, { ...libraryState, query })[0]?.file, 'circuits.html', query);
  }
});

test('each recording has a poster, native playback controls and a working lesson link', async () => {
  const home = await readFile(resolve(output, 'index.html'), 'utf8');
  assert.ok(home.includes(`src="./assets/circuit-${initialState.replay}.mp4"`));
  assert.deepEqual(Object.keys(circuitReplays).sort(), ['cartographer', 'marquee', 'replay']);
  for (const [id, clip] of Object.entries(circuitReplays)) {
    const html = renderToString(siteView({ ...initialState, replay: id }));
    const video = html.match(/<video [^>]+>/)?.[0];
    assert.match(video, /\bcontrols\b/);
    assert.doesNotMatch(video, /\bautoplay\b/);
    assert.ok(video.includes(`src="./assets/circuit-${id}.mp4"`));
    const poster = video.match(/poster="([^"]+)"/)[1];
    assert.ok((await stat(resolve(output, poster))).size > 0);
    assert.ok((await stat(resolve(output, 'assets', `circuit-${id}.mp4`))).size > 0);
    const [file, fragment] = clip.lesson.split('#');
    assert.ok(html.includes(`href="${clip.lesson}"`));
    assert.ok((await readFile(resolve(output, file), 'utf8')).includes(`id="${fragment}"`));
  }
});

test('Protoduino release guides are accessible from the home page and by API name', async () => {
  const home = await readFile(resolve(output, 'index.html'), 'utf8');
  const library = await readFile(resolve(output, 'docs.html'), 'utf8');
  const pkg = JSON.parse(await readFile(new URL('../../package.json', import.meta.url), 'utf8'));
  const props = await readFile(new URL('../../libraries/protoduino/library.properties', import.meta.url), 'utf8');
  assert.ok(library.includes(`Protosim v${pkg.version}`));
  assert.ok(library.includes(`Protoduino v${props.match(/^version=(\S+)/m)[1]}`));
  const documents = await collectDocuments(fileURLToPath(new URL('../../', import.meta.url)));
  for (const [file, topic, query] of [
    ['protoduino-messages.html', 'Interfaces', 'IPC_CONF_ROUTES'],
    ['protoduino-pi.html', 'Runtime', 'pi_step'],
  ]) {
    assert.ok(home.includes(`href="./${file}"`), file);
    const results = filterDocuments(documents, { project: 'Protoduino', topic, query });
    assert.ok(results.some(doc => doc.file === file), query);
  }
});

test('board probes are discoverable from the simulator and library guides', async () => {
  const documents = await collectDocuments(fileURLToPath(new URL('../../', import.meta.url)));
  const matches = filterDocuments(documents, { project: 'Protoduino', topic: 'Guides', query: 'board_trace.py' });
  assert.ok(matches.some(doc => doc.file === 'boards.html'));
  const boardGuide = await readFile(resolve(output, 'boards.html'), 'utf8');
  const pin = repositories.Protoduino.ref;
  assert.ok(boardGuide.includes(`github.com/jklarenbeek/protoduino/blob/${pin}/docs/board-verification.md`));
  const campaign = await readFile(resolve(output, 'protoduino-library-campaign.html'), 'utf8');
  assert.ok(campaign.includes(`github.com/jklarenbeek/protoduino/blob/${pin}/tools/tests/board_bus.ino`));
  for (const file of ['guide.html', 'optimization.html', 'protoduino-i2c.html', 'protoduino-spi.html']) {
    const html = await readFile(resolve(output, file), 'utf8');
    assert.ok(html.includes('href="./boards.html'), file);
  }
});

test('the reader renders syntax colors, Mermaid SVG and section navigation in static HTML', async () => {
  const scheduler = await readFile(resolve(output, 'protoduino-scheduler.html'), 'utf8');
  assert.ok(scheduler.includes('class="tok-kw"'), 'C code should have syntax highlighting');
  assert.match(scheduler, /<svg/);
  assert.match(scheduler, /aria-label="On this page"/);
  assert.match(scheduler, /class="md-anchor"/);
  assert.match(scheduler, /Download Markdown/);
  assert.doesNotMatch(scheduler, /class="language-mermaid"/);
  assert.doesNotMatch(scheduler, /class="diagram-source"/, 'The nested block diagram should render through JarenJS');
  assert.ok(!scheduler.includes('mm-error'), 'The reader should not replace a diagram with an opaque error image');
  const library = await readFile(resolve(output, 'docs.html'), 'utf8');
  assert.match(library, /href="\.\/protoduino-scheduler.html"/);
  assert.match(library, /id="document-catalog"/);
  const styles = await readFile(resolve(output, library.match(/rel="stylesheet" href="([^"]+)"/)[1]), 'utf8');
  assert.ok(styles.includes('.site-header') && styles.includes('.md-anchor') && styles.includes('.tok-kw'), 'The reader must include the site and Markdown component styles');
  assert.doesNotMatch(styles, /@import/, 'Package styles must be bundled into the deployed stylesheet');
});

test('all scheduler diagrams render with multiline labels and nested block containers', async () => {
  const markdown = await readFile(new URL('../../libraries/protoduino/docs/scheduler.md', import.meta.url), 'utf8');
  const scheduler = await readFile(resolve(output, 'protoduino-scheduler.html'), 'utf8');
  const fences = [...markdown.matchAll(/```mermaid\s*\n([\s\S]*?)```/g)];
  const diagrams = [...scheduler.matchAll(/<svg\b[^>]*class="mermaid [^>]*>[\s\S]*?<\/svg>/g)].map(match => match[0]);
  assert.equal(fences.length, 13, 'Keep the full scheduler corpus covered');
  assert.equal(diagrams.length, fences.length, 'Every fence must produce a static SVG');
  for (const diagram of diagrams) {
    assert.doesNotMatch(diagram, /\bmm-error\b/);
    for (const [label] of diagram.matchAll(/<text\b[\s\S]*?<\/text>/g)) {
      assert.ok(!label.includes(String.raw`\n`), 'Existing label line breaks must not appear as literal backslash-n');
    }
  }
  const pollNode = diagrams[1].match(/<g\b[^>]*data-id="ISR"[^>]*>[\s\S]*?<\/g>/)?.[0] ?? '';
  const pollLines = [...pollNode.matchAll(/<tspan\b[^>]*>(.*?)<\/tspan>/g)].map(match => match[1]);
  assert.deepEqual(pollLines, ['Hardware ISR', '(e.g. UART RX byte)']);
  assert.match(diagrams[2], /class="mermaid mm-svg mm-block"/);
  assert.equal((diagrams[2].match(/class="mm-cluster"/g) ?? []).length, 3, 'The process, base and protothread containers must all render');
  assert.match(diagrams[2], /process_shell_t \(concrete\)/);
});

test('the first render contains real content without requiring JavaScript', async () => {
  const html = await readFile(resolve(output, 'index.html'), 'utf8');
  assert.match(html, /Small chips\./);
  assert.match(html, /The command reference\./);
  assert.match(html, /Experimental/);
  assert.match(html, /not a live browser simulation/);
  assert.doesNotMatch(html, /<!--APP-->|DOCUMENT_BODY_PLACEHOLDER/);
  const manifest = JSON.parse(await readFile(resolve(output, 'build-manifest.json'), 'utf8'));
  assert.ok(manifest.inputs.some(path => path.includes('libraries/jarenjs/packages/view/')));
  assert.ok(manifest.inputs.every(path => !path.includes('node_modules/@jarenjs/')));
});

test('every page uses its matching content-addressed client and stylesheet', async () => {
  const { assets } = JSON.parse(await readFile(resolve(output, 'build-manifest.json')));
  for (const name of (await readdir(output)).filter(name => name.endsWith('.html'))) {
    const group = name === 'index.html' ? 'site' : name === 'play.html' ? 'lab' : 'docs';
    const html = await readFile(resolve(output, name), 'utf8');
    for (const ext of ['css', 'js']) {
      const url = assets[group + '.' + ext];
      assert.match(url, /^\.\/assets\/(site|docs|lab)-[A-Z0-9]+\.(css|js)$/);
      assert.ok(html.includes('="' + url + '"'), name);
    }
    if (group !== 'lab') assert.match(html, /id="site-nav".*?href="\.\/circuits.html">Circuits<\/a>/s);
  }
});

test('the lab serves every packaged example with its worker, source and firmware', async () => {
  const { assets } = JSON.parse(await readFile(resolve(output, 'build-manifest.json')));
  const home = await readFile(resolve(output, 'index.html'), 'utf8');
  if (!assets['lab.js']) {
    assert.ok(!home.includes('play.html'));
    return;
  }
  assert.match(home, /play.html\?lesson=marquee/);
  const html = await readFile(resolve(output, 'play.html'), 'utf8');
  const guide = await readFile(resolve(output, 'circuit-lessons.html'), 'utf8');
  const root = resolve(output, html.match(/data-engine="([^"]+)"/)[1]);
  const entries = JSON.parse(html.match(/id="catalog">(.+?)<\/script>/s)[1]);
  assert.equal(new Set(entries.map(entry => entry.id)).size, entries.length);
  assert.equal(entries.length, entries.some(e => e.target.startsWith('rp')) ? 106 : 84);
  for (const name of ['avr.wasm','session.mjs','worker.mjs','sources.zip','editor.mjs','editor.wasm','api.mjs']) assert.ok((await stat(resolve(root,name))).size);
  const workbench = html.includes('data-workbench="on"');
  assert.equal(home.includes('class="workbench-link"'),workbench);
  if(workbench) assert.match(home,/lesson=marquee&amp;mode=workbench/);
  for (const name of ['workbench.mjs','workbench.wasm','workbench-host.mjs','workbench-sources.zip'])
    assert.equal(existsSync(resolve(root,name)),workbench, name);
  const compiler = html.includes('data-compiler="uno"');
  assert.equal(existsSync(resolve(root, 'compiler.mjs')),compiler);
  for (const entry of entries) {
    assert.ok(guide.includes('href="./play.html?lesson=' + entry.id + '"'),entry.id);
    assert.ok(html.includes('href="./play.html?lesson=' + entry.id + '"'));
    const doc = JSON.parse(await readFile(resolve(root,entry.id+'.json')));
    assert.equal(doc.lesson.target,entry.target);
    assert.ok((await stat(resolve(root,entry.id+'.elf'))).size);
  }
});
