import { execFile } from 'node:child_process';
import { readdir, readFile, mkdir, writeFile, cp } from 'node:fs/promises';
import { existsSync } from 'node:fs';
import { resolve, posix } from 'node:path';
import { promisify } from 'node:util';
import { h, renderToString } from '@jarenjs/view';
import { parseMarkdown, walkAst } from '@jarenjs/md';
import { createMdComponent } from '@jarenjs/md/component';
import { highlightPlugin } from '@jarenjs/md/plugins';
import { mermaidPlugin } from '@jarenjs/mermaid/plugin';

// Source links must match the files rendered here, even when the library's
// main branch is ahead of or behind the checked-out release.
const libraryRoot = new URL('../libraries/protoduino/', import.meta.url);
const libraryRef = existsSync(new URL('.git', libraryRoot))
  ? (await promisify(execFile)('git', ['rev-parse', '--verify', 'HEAD'], { cwd: libraryRoot })).stdout.trim()
  : 'main';

export const repositories = {
  Protosim: { directory: '', url: 'https://github.com/jklarenbeek/protosim', ref: 'main' },
  Protoduino: { directory: 'libraries/protoduino', url: 'https://github.com/jklarenbeek/protoduino', ref: libraryRef },
};

// Metadata supplies navigation, never a second copy of the documentation.
const descriptions = {
  'Protosim:README.md': ['guide.html', 'The complete Protosim guide', 'Guides', 'Build, run and inspect firmware. Targets, CLI flags, debugging, profiling and worked examples.'],
  'Protosim:documents/circuits.md': ['circuits.html', 'protosim-circuit', 'Guides', 'Build the desktop circuit simulator, wire components and inspect voltage, current and serial output. Run the same circuit on the command line.'],
  'Protosim:documents/circuit-components.md': ['circuit-components.html', 'Circuit components and datasheets', 'Reference', 'Load a palette from an SD card, animate 144 RGBW LEDs, wire transistors and drive an I²C OLED on AVR or RP2.'],
  'Protosim:documents/circuit-labs.md': ['circuit-labs.html', 'Touch, robotics and machine learning', 'Examples', 'Explore 21 simulations. Correct a slipped wheel step, measure a touch sensor and train a neural network on the Uno.'],
  'Protosim:documents/circuit-lessons.md': ['circuit-lessons.html', 'Circuit lessons', 'Examples', 'Explore 106 circuit experiments with the circuit editor, serial terminal and headless lesson runner.'],
  'Protosim:documents/circuit-api.md': ['circuit-api.html', 'Circuit editing API', 'Reference', 'Apply a batch of edits, inspect component defaults and connect the editor to JarenJS Flow or MCP.'],
  'Protosim:documents/circuit-campaign.md': ['circuit-campaign.html', 'Circuit campaign', 'Engineering', 'Check the circuit simulator milestones, measurements and remaining work.'],
  'Protosim:ONBOARD.md': ['onboarding.html', 'Your first simulation', 'Guides', 'From a fresh machine to the toolchain, a firmware project and its first run.'],
  'Protosim:WINDOWS.md': ['windows.html', 'Protosim on Windows', 'Guides', 'Build for x64 or Arm64 with MSYS2, connect over TCP and repeat the Windows 11 and Server tests.'],
  'Protosim:documents/optimization-campaign.md': ['optimization.html', 'Protosim optimization campaign', 'Engineering', 'Current measurements, test commands, Windows support and remaining work from the technical report.'],
  'Protosim:SKILL.md': ['agents.html', 'Working with a coding agent', 'Guides', 'Instructions for bounded CLI simulation, debugging, profiling and UART experiments.'],
  'Protosim:documents/checks/README.md': ['checks.html', 'Technical report checks', 'Engineering', 'Reproduce the evidence behind the technical report and inspect its recorded results.', 'Recorded evidence'],
  'Protosim:web/README.md': ['website.html', 'Building this website', 'Engineering', 'Source dependencies, Markdown publishing, local preview and GitHub Pages deployment.'],
  'Protoduino:README.md': ['protoduino.html', 'The Protoduino guide', 'Guides', 'A small cooperative system: processes, protothreads, messages, modules and the supported hardware.'],
  'Protoduino:examples/README.md': ['protoduino-examples.html', 'Learn through the examples', 'Examples', 'Eight tracks from a single protothread to processes, modules, terminal interfaces and small appliances.'],
  'Protoduino:docs/scheduler.md': [null, 'The process scheduler', 'Runtime', 'Process lifecycles, priority, events and the cooperative scheduling model.'],
  'Protoduino:docs/protothreads.md': [null, 'Protothreads', 'Runtime', 'Stackless tasks, yielding, error handling and state machines.'],
  'Protoduino:docs/power.md': [null, 'Power and sleep', 'Runtime', 'Sleeping while idle and how the power settings map to each supported platform.'],
  'Protoduino:docs/rp2.md': [null, 'RP2040 and RP2350', 'Runtime', 'The RP port, building with Pico SDK or arduino-pico, and a scheduler on each core.'],
  'Protoduino:docs/loader.md': [null, 'Modules, shell and loader', 'Runtime', 'Module lifecycles, flash slots, the bootloader, host tools and smaller AVR parts.'],
  'Protoduino:docs/shell-campaign.md': ['shell.html', 'The programmable shell', 'Runtime', 'Run named processes, connect pipelines, tune settings and recover presets. Try the interactive shell and automatic startup on AVR and RP2.'],
  'Protoduino:docs/ipc.md': [null, 'Messages and pipes', 'Interfaces', 'Structured messages, streaming pipes, fixed pools and process communication.'],
  'Protoduino:docs/messages.md': [null, 'IPC subscriptions, direct routes and topics', 'Interfaces', 'Share a reading with a display and a logger. Choose direct routes on ATtiny or a bounded topic broker for several publishers.'],
  'Protoduino:docs/i2c.md': [null, 'Shared I²C transactions', 'Interfaces', 'Queue sensor and display transfers, poll an SHT3x and update an SSD1306. Try an open-drain GPIO controller with optional bus recovery.'],
  'Protoduino:docs/spi.md': [null, 'Shared SPI bus', 'Interfaces', 'Share a controller across devices with different clock limits and bit orders. Choose software GPIO, classic AVR or RP2 hardware SPI.'],
  'Protoduino:docs/records.md': [null, 'Bounded UTF-8 records', 'Interfaces', 'Process split UTF-8 records, extract key-value, CSV and JSON fields and check NMEA sentences on a serial stream.'],
  'Protoduino:docs/pi.md': [null, 'Fixed-point PI control', 'Runtime', 'Replay a fan controller with irregular sample times. Set gains and output limits, prevent integral windup and handle a full pipe.'],
  'Protoduino:docs/library-campaign.md': [null, 'Protoduino library campaign', 'Engineering', 'Check flash, static RAM and scheduler timings for the standalone libraries and their process adapters.'],
  'Protoduino:docs/board-verification.md': ['boards.html', 'Board verification campaign', 'Guides', 'Build AVR and RP2 firmware, record UART timing and check logic analyzer traces for I²C recovery and SPI cancellation.'],
  'Protoduino:docs/optimization-campaign.md': [null, 'Protoduino optimization campaign', 'Engineering', 'Compare board and simulator UART captures at three baud rates. Inspect event latency, concurrent UTF-8 scans, memory costs and test commands.'],
  'Protoduino:docs/mcurses.md': [null, 'Terminal output with mcurses', 'Interfaces', 'Terminal instances, transport, cursor control, attributes and UTF-8 output.'],
  'Protoduino:docs/ansi.md': [null, 'ANSI and VT input', 'Interfaces', 'A byte-fed parser for terminal input, key decoding and escape sequences.'],
  'Protoduino:docs/tui.md': [null, 'Terminal user interfaces', 'Interfaces', 'Compare damage tracking with buffered rendering. Edit cells, choose a width profile and route terminal mouse events.'],
  'Protoduino:docs/unicode.md': [null, 'Unicode and UTF-8', 'Interfaces', 'Codec behavior, rune tables and configurable Unicode support.'],
  'Protoduino:docs/ontology.md': [null, 'Event and error ontology', 'Reference', 'The shared model and taxonomy behind events and errors.'],
  'Protoduino:docs/common-errors.md': [null, 'Common error codes', 'Reference', 'A cross-platform reference of software, protocol and hardware error codes.'],
  'Protoduino:docs/common-events.md': [null, 'Common event types', 'Reference', 'A cross-platform reference of signals, messages, interrupts and other events.'],
  'Protoduino:docs/tui-roadmap.md': [null, 'TUI roadmap', 'Engineering', 'Review the measured costs of screen updates, terminal width handling, editable cells and the outstanding physical UART tests.', 'Roadmap'],
  'Protoduino:docs/elfloader/prototype/README.md': [null, 'ELF loader test bench', 'Engineering', 'Build scripts, probes, fixtures and recorded loader scenarios.', 'Test bench'],
};

export const reportPage = { project: 'Protosim', file: 'report.html', source: 'documents/report', title: 'Inside the engineering', summary: 'The functional and technical report for Protosim and Protoduino: observed behavior, implementation limits and proposed next steps.', topic: 'Engineering', status: 'Technical review', text: '' };

export function plainText(node) {
  if (Array.isArray(node)) return node.map(plainText).join(' ');
  if (node == null) return '';
  if (typeof node !== 'object') return String(node);
  return typeof node.value === 'string' ? node.value : plainText(node.children ?? []);
}

async function markdownFiles(directory, prefix = '', recursive = true) {
  if (!existsSync(directory)) return [];
  const files = [];
  for (const entry of (await readdir(directory, { withFileTypes: true })).sort((a, b) => a.name.localeCompare(b.name))) {
    if (entry.isFile() && /\.md$/i.test(entry.name) && entry.name !== 'AGENTS.md') files.push(posix.join(prefix, entry.name));
    else if (recursive && entry.isDirectory() && !entry.name.startsWith('.') && entry.name !== 'node_modules') files.push(...await markdownFiles(resolve(directory, entry.name), posix.join(prefix, entry.name)));
  }
  return files;
}

export async function collectDocuments(root) {
  const documents = [];
  for (const [project, repository] of Object.entries(repositories)) {
    const directory = resolve(root, repository.directory);
    if (!existsSync(resolve(directory, 'README.md'))) throw new Error(`Missing ${project} documentation. Run git submodule update --init libraries/protoduino.`);
    const paths = [...await markdownFiles(directory, '', false)];
    for (const folder of ['docs', 'documents', 'examples']) paths.push(...await markdownFiles(resolve(directory, folder), folder));
    if (project === 'Protosim') paths.push('web/README.md');
    for (const source of [...new Set(paths)]) {
      const markdown = await readFile(resolve(directory, source), 'utf8');
      const doc = parseMarkdown(markdown);
      const heading = doc.ast.find(node => node.type === 'heading');
      const paragraph = doc.ast.find(node => node.type === 'paragraph');
      const [alias, title, topic, summary, status] = descriptions[`${project}:${source}`] ?? [];
      const stem = source.replace(/^docs\//, '').replace(/\.md$/i, '').toLowerCase().replace(/[^a-z0-9]+/g, '-');
      documents.push({ project, source, file: alias ?? `${project.toLowerCase()}-${stem}.html`, title: title ?? plainText(heading ?? source).trim(),
        topic: topic ?? (source.startsWith('examples/') ? 'Examples' : 'Reference'),
        summary: summary ?? plainText(paragraph ?? '').replace(/\s+/g, ' ').trim().slice(0, 190),
        status: status ?? (source.endsWith('LESSONS_LEARNED.md') ? 'Historical notes' : ''),
        text: plainText(doc.ast).replace(/\s+/g, ' ').trim(), markdown,
      });
    }
  }
  const rank = file => ['guide.html', 'circuits.html', 'onboarding.html', 'windows.html', 'protoduino.html', 'protoduino-examples.html'].indexOf(file);
  documents.sort((a, b) => (rank(a.file) < 0 ? 99 : rank(a.file)) - (rank(b.file) < 0 ? 99 : rank(b.file)) || a.project.localeCompare(b.project) || a.title.localeCompare(b.title) || a.source.localeCompare(b.source));
  if (new Set(documents.map(doc => doc.file)).size !== documents.length) throw new Error('Documentation URLs must be unique');
  return documents;
}

function escapePath(path) { return path.split('/').map(encodeURIComponent).join('/'); }

// The upstream contents link omits the underscore present in its heading.
// Repair navigation in the reader while retaining the verbatim source download.
function fragmentFor(project, source, fragment) {
  return project === 'Protoduino' && source === 'docs/common-events.md' && fragment === '#windows-event-types-wm-messages'
    ? '#windows-event-types-wm_-messages' : fragment;
}

// Resolve against the source repository, not the deployed /protosim/ URL.
export function resolveDocumentLink(url, page, documents) {
  if (!url || url.startsWith('#')) return { url: fragmentFor(page.project, page.source, url) };
  let project = page.project;
  let source = page.source;
  const github = /^https:\/\/github\.com\/jklarenbeek\/(protosim|protoduino)\/(?:blob|tree)\/main\/(.*)$/i.exec(url);
  if (github) {
    project = github[1].toLowerCase() === 'protosim' ? 'Protosim' : 'Protoduino';
    source = 'README.md';
    url = `/${github[2]}`;
  } else if (/^(?:[a-z][a-z\d+.-]*:|\/\/)/i.test(url)) return { url };
  const hashAt = url.indexOf('#');
  const fragment = hashAt < 0 ? '' : url.slice(hashAt);
  const withoutHash = hashAt < 0 ? url : url.slice(0, hashAt);
  const queryAt = withoutHash.indexOf('?');
  const query = queryAt < 0 ? '' : withoutHash.slice(queryAt);
  const rawPath = queryAt < 0 ? withoutHash : withoutHash.slice(0, queryAt);
  let path;
  try { path = decodeURIComponent(rawPath); } catch { return { url }; }
  let target = posix.normalize(path.startsWith('/') ? path.slice(1) : posix.join(posix.dirname(source), path));
  if (project === 'Protosim' && target.startsWith('libraries/protoduino/')) { project = 'Protoduino'; target = target.slice('libraries/protoduino/'.length); }
  // The mcurses and Unicode guides still link to the sketches before the examples were grouped by track.
  if (project === 'Protoduino' && /^examples\/(25-tui-robust|26-rune-conformance)\/\1\.ino$/.test(target)) {
    target = target.replace('examples/', 'examples/7-text-ui/');
  }
  const repo = repositories[project];
  if (target === '..' || target.startsWith('../')) return { url: `${repo.url}/tree/${repo.ref}` };
  const match = documents.find(doc => doc.project === project && (doc.source === target || doc.source === posix.join(target, 'README.md')));
  if (match) return { url: `./${match.file}${query}${fragmentFor(project, match.source, fragment)}`, project, target };
  return { url: `${repo.url}/blob/${repo.ref}/${escapePath(target)}${query}${fragment}`, project, target };
}

// C/C++ use the Markdown package's public grammar extension, not a second highlighter.
const cGrammar = {
  keywords: 'auto bool break case char const continue default do double else enum extern float for goto if inline int long register restrict return short signed sizeof static struct switch typedef union unsigned void volatile while class constexpr decltype delete namespace new nullptr operator private protected public template this throw try using virtual override include define ifdef ifndef endif'.split(' '),
  literals: ['true', 'false', 'NULL'], lineComments: ['//'], blockComment: ['/*', '*/'], strings: '\'"', numbers: true, extraId: '_',
};
const plugins = [
  highlightPlugin({ grammars: { c: cGrammar, cpp: cGrammar, 'c++': cGrammar } }),
  // Existing repository diagrams use literal backslash-n for label line breaks.
  mermaidPlugin({ theme: 'dark', legacyLineBreaks: true }),
];
const markdownComponent = createMdComponent({ plugins, headingIds: true, headingAnchors: true, keyed: false });

function vnodeText(node) {
  if (typeof node === 'string' || typeof node === 'number') return String(node);
  if (!Array.isArray(node)) return '';
  if (typeof node[0] !== 'string') return node.map(vnodeText).join('');
  if (node[1]?.class === 'md-anchor') return '';
  return node.slice(2).map(vnodeText).join('');
}

export async function renderDocument(page, documents, root, output, lessons = []) {
  const playable = new Map();
  const doc = parseMarkdown(page.markdown, { plugins });
  const assets = [];
  walkAst(doc.ast, node => {
    if (node.type !== 'link' && node.type !== 'image') return;
    const resolved = resolveDocumentLink(node.url, page, documents);
    if (node.type === 'link' && resolved.target?.endsWith('.circuit.json')) {
      const match = lessons.find(entry => entry.project === resolved.project && entry.circuit === resolved.target);
      if (match) playable.set(resolved.url, match);
    }
    if (node.type === 'image' && resolved.target && existsSync(resolve(root, repositories[resolved.project].directory, resolved.target))) {
      const asset = `assets/repository/${resolved.project.toLowerCase()}/${resolved.target}`;
      assets.push([resolve(root, repositories[resolved.project].directory, resolved.target), resolve(output, asset)]);
      node.url = `./${escapePath(asset)}`;
    } else node.url = resolved.url;
  });
  for (const [from, to] of assets) { await mkdir(resolve(to, '..'), { recursive: true }); await cp(from, to); }
  const headings = [];
  let titleId = '';
  const removeTitle = doc.ast[0]?.type === 'heading' && doc.ast[0].depth === 1;
  function prepare(node) {
    if (!Array.isArray(node)) return node;
    if (typeof node[0] !== 'string') return node.map(prepare);
    const [tag, props, ...children] = node;
    if (/^h[1-6]$/.test(tag)) {
      if (removeTitle && !titleId && tag === 'h1') { titleId = props.id; return null; }
      const level = Math.max(2, Number(tag[1]));
      if (level <= 3) headings.push({ id: props.id, title: vnodeText(node), level });
      return [`h${level}`, props, ...children];
    }
    const lesson = tag === 'a' && playable.get(props.href);
    if (lesson) {
      return h('span', {}, [tag, props, ...children.map(prepare)], ' ',
        h('a', { class: 'doc-play', href: './play.html?lesson=' + lesson.id, 'aria-label': 'Play circuit · ' + lesson.title }, 'Play circuit →'));
    }
    return [tag, props, ...children.map(prepare)];
  }
  let html = renderToString(prepare(markdownComponent.view(doc)));
  if (page.file === 'checks.html') html += renderToString(h('details', {}, h('summary', {}, 'Recorded results at 6fadc6f'), h('pre', {}, h('code', {}, await readFile(resolve(root, 'documents/checks/results.txt'), 'utf8')))));
  const raw = `assets/markdown/${page.project.toLowerCase()}/${page.source}`;
  await mkdir(resolve(output, raw, '..'), { recursive: true });
  await writeFile(resolve(output, raw), page.markdown);
  return { html, headings, titleId, raw: `./${escapePath(raw)}` };
}
