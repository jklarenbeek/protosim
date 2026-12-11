import test from 'node:test';
import assert from 'node:assert/strict';
import { readdir, readFile, stat } from 'node:fs/promises';
import { resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { availableRecipes, commandFor, filterFlags, flags, initialState, selectTarget, targets } from '../src/model.mjs';
import { verifyJarenSources } from '../build.mjs';
import { collectDocuments, resolveDocumentLink, reportPage } from '../docs.mjs';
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
      if (target === 'rp2350') assert.doesNotMatch(command, /--pin-|--core-skew/);
      if (recipe === 'pins') assert.match(command, target === 'avr' ? /--pin-log B5/ : /--pin-log GP25/);
    }
  }
  assert.throws(() => commandFor('rp2040', 'profile'), /Unsupported/);
  assert.throws(() => commandFor('rp2350', 'pins'), /Unsupported/);
});

test('changing targets replaces an incompatible task, and preserves compatible tasks', () => {
  assert.equal(selectTarget(initialState, 'rp2040').recipe, 'serial');
  assert.equal(selectTarget({ ...initialState, recipe: 'pins' }, 'rp2040').recipe, 'pins');
  assert.equal(selectTarget({ ...initialState, target: 'rp2040', recipe: 'multicore' }, 'rp2350').recipe, 'serial');
  assert.deepEqual(selectTarget(initialState, 'unknown'), initialState);
});

test('reference search combines text and category and supports empty results', () => {
  assert.equal(filterFlags().length, flags.length);
  assert.ok(filterFlags(' UART ').every(row => row.join(' ').toLowerCase().includes('uart')));
  assert.ok(filterFlags('', 'Profiling').every(row => row[2] === 'Profiling'));
  assert.equal(filterFlags('no-such-flag').length, 0);
  assert.equal(filterFlags('UART', 'Reset & flash').length, 0);
});

test('all generated internal links, assets and fragment identifiers exist under the project subpath', async () => {
  const files = (await readdir(output)).filter(name => name.endsWith('.html'));
  const manifest = JSON.parse(await readFile(resolve(output, 'docs-manifest.json'), 'utf8'));
  assert.equal(files.length, manifest.length + 2);
  const cache = new Map(await Promise.all(files.map(async file => [resolve(output, file), await readFile(resolve(output, file), 'utf8')])));
  const failures = [];
  for (const [file, html] of cache) {
    assert.match(html, /<html lang="en"/);
    assert.equal([...html.matchAll(/<h1(?:\s|>)/g)].length, 1, `${file} must have one primary heading`);
    const ids = [...html.matchAll(/\sid="([^"]+)"/g)].map(match => match[1]);
    if (new Set(ids).size !== ids.length) failures.push(`${file} has duplicate IDs: ${ids.filter((id, index) => ids.indexOf(id) !== index).join(', ')}`);
    for (const [, url] of html.matchAll(/(?:href|src)="([^"]+)"/g)) {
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
  assert.equal(resolveDocumentLink('./ipc.md#introduction', scheduler, pages).url, './protoduino-ipc.html#introduction');
  assert.equal(resolveDocumentLink('../examples/', scheduler, pages).url, './protoduino-examples.html');
  assert.equal(resolveDocumentLink('https://github.com/jklarenbeek/protosim/blob/main/README.md#usage', scheduler, pages).url, './guide.html#usage');
  assert.equal(resolveDocumentLink('https://example.org/doc.md', scheduler, pages).url, 'https://example.org/doc.md');
  assert.equal(resolveDocumentLink('../src/sys/process.h', scheduler, pages).url, 'https://github.com/jklarenbeek/protoduino/blob/main/src/sys/process.h');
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

test('the reader renders syntax colors, Mermaid SVG and section navigation in static HTML', async () => {
  const scheduler = await readFile(resolve(output, 'protoduino-scheduler.html'), 'utf8');
  assert.ok(scheduler.includes('class="tok-kw"'), 'C code should have syntax highlighting');
  assert.match(scheduler, /<svg/);
  assert.match(scheduler, /aria-label="On this page"/);
  assert.match(scheduler, /class="md-anchor"/);
  assert.match(scheduler, /Download Markdown/);
  assert.doesNotMatch(scheduler, /class="language-mermaid"/);
  assert.ok(scheduler.includes('class="diagram-source"') && scheduler.includes('block-beta'), 'Unsupported diagram syntax must keep its readable source');
  assert.ok(!scheduler.includes('mm-error'), 'The reader should not replace a diagram with an opaque error image');
  const library = await readFile(resolve(output, 'docs.html'), 'utf8');
  assert.match(library, /href="\.\/protoduino-scheduler.html"/);
  assert.match(library, /id="document-catalog"/);
  const styles = await readFile(resolve(output, 'assets/docs.css'), 'utf8');
  assert.ok(styles.includes('.site-header') && styles.includes('.md-anchor') && styles.includes('.tok-kw'), 'The reader must include the site and Markdown component styles');
  assert.doesNotMatch(styles, /@import/, 'Package styles must be bundled into the deployed stylesheet');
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
