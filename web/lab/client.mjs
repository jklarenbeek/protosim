import { createDomRenderer } from '@jarenjs/view';
import { experiment } from './view.mjs';
import { diagram, formatV, formatI } from './board.mjs';
import { timeline, decode, levels, scope, measure } from './trace.mjs';
import { instruments } from './devices.mjs';

const $ = (id) => document.getElementById(id);
const catalog = JSON.parse($('catalog').textContent);
const directory = document.body.dataset.engine;
const params = new URLSearchParams(location.search);
const item = catalog.find((entry) => entry.id === params.get('lesson'));
let doc, firmware, original, job, timer, display, devices, selected;
let data = timeline(),
  fraction = 0,
  frame,
  last = 0,
  playing = false,
  digital = false;
const render = createDomRenderer($('workspace'));
function filter() {
  const q = $('query').value.toLowerCase().trim();
  let count = 0;
  for (const entry of catalog) {
    const show =
      (!$('filter').selectedIndex || entry.target === $('filter').value) &&
      [entry.title, entry.id, entry.source, entry.question, entry.project, entry.target]
        .join(' ')
        .toLowerCase()
        .includes(q);
    document.querySelector('[data-id="' + entry.id + '"]').hidden = !show;
    if (show) count++;
  }
  $('count').textContent = count + ' lessons';
}
function status(text, fail = false) {
  $('state').textContent = text;
  $('state').classList.toggle('error', fail);
}
function stop() {
  clearTimeout(timer);
  job?.terminate();
  job = null;
  $('progress').hidden = true;
  $('run').textContent = 'Run firmware';
}
function pause() {
  cancelAnimationFrame(frame);
  playing = false;
  $('pause').textContent = 'Play';
}
function fail(err) {
  stop();
  pause();
  status(err.message || String(err), true);
}
function seek(t, dt = 0) {
  if (!data.samples.length) return;
  fraction = t;
  const row = data.at(t),
    signals = levels(data.header, row);
  display.paint(signals, dt);
  devices(data.events, row[0]);
  $('reading').textContent =
    selected +
    ' · ' +
    formatV(signals.voltage(doc.components[selected]?.a)) +
    ' · ' +
    formatI(signals.current(selected));
  $('time').textContent = +((row[0] * 1000) / data.header.hz).toFixed(3) + ' ms';
  $('clock').value = Math.round(t * 10000);
  $('cursor').style.left = 'calc(' + t * 100 + '% + ' + (37 - t * 58) + 'px)';
}
function tick(time) {
  const dt = last ? Math.min(80, time - last) : 0;
  last = time;
  seek(Math.min(1, fraction + dt / 9500), dt);
  if (fraction < 1) frame = requestAnimationFrame(tick);
  else pause();
}
function play() {
  if (!data.samples.length) return;
  pause();
  if (fraction >= 1) fraction = 0;
  last = 0;
  playing = true;
  $('pause').textContent = 'Pause';
  frame = requestAnimationFrame(tick);
}
function probes() {
  if (!data.samples.length) return;
  const nets = [$('A').value, $('B').value].filter(Boolean);
  scope($('scope'), data, nets, doc.vcc, digital);
  $('stats').textContent = nets
    .map((net) => {
      const { min, max, rises } = measure(data, net, doc.vcc);
      return (
        net +
        '  ' +
        (Number.isFinite(min) ? formatV(min) + ' – ' + formatV(max) + ' · ' + rises + ' ↑' : 'floating')
      );
    })
    .join('   /   ');
}
function show() {
  if (!data.samples.length) throw Error('No samples. Try a longer run.');
  for (const id of ['A', 'B']) {
    const old = $(id).value;
    const nets = data.header.nets;
    $(id).replaceChildren(...nets.map((net) => new Option(net, net)));
    $(id).value = nets.includes(old) ? old : (nets[id === 'A' ? 2 : 3] ?? nets[id === 'A' ? 0 : 1]);
  }
  $('uart').textContent = new TextDecoder().decode(Uint8Array.from(data.bytes)) || 'No bytes sent';
  $('byteCount').textContent = data.bytes.length + ' bytes · UART0';
  $('uart').scrollTop = $('uart').scrollHeight;
  probes();
  seek(0);
  status(data.samples.length.toLocaleString() + ' samples · ' + doc.lesson.ms + ' ms simulated');
  if (matchMedia('(prefers-reduced-motion: reduce)').matches) seek(1);
  else play();
}

function run() {
  if (!firmware) return;
  pause();
  stop();
  data = timeline();
  $('progress').hidden = false;
  $('progress').value = 0;
  $('run').textContent = 'Stop';
  status('Running ' + doc.lesson.target + '…');
  const worker = (job = new Worker(directory + 'worker.mjs', { type: 'module' }));
  timer = setTimeout(() => fail(Error('Time limit reached. Try a shorter run.')), 90000);
  worker.onerror = (e) => {
    if (worker === job) fail(Error(e.message || 'Worker failed to load. Reload the page.'));
  };
  worker.onmessage = ({ data: r }) => {
    if (worker !== job) return;
    try {
      if (r.error) throw Error(r.error);
      $('progress').value = (r.elapsed / doc.lesson.ms) * 100;
      if (r.done) {
        stop();
        data.append(decode(r.trace));
        show();
      }
    } catch (e) {
      fail(e);
    }
  };
  worker.postMessage({ doc, firmware });
}
function change(refresh = true) {
  stop();
  pause();
  data = timeline();
  $('time').textContent = '0 ms';
  $('reading').textContent = '';
  $('stats').textContent = '';
  $('uart').textContent = '';
  $('byteCount').textContent = '';
  $('clock').value = 0;
  $('scope').width = $('scope').width;
  status('Circuit changed. Run firmware to measure it.');
  draw(refresh);
}
function draw(refresh = true) {
  display = diagram($('board'), doc, (id) => {
    selected = id;
    settings();
    seek(fraction);
  });
  devices = instruments($('devices'), doc);
  if (refresh) settings();
  else display.select(selected);
}
const units = {
  resistor: 'Ω',
  capacitor: 'nF',
  inductor: 'mH',
  lamp: 'Ω',
  source: 'V',
  ntc: '°C',
  clock: 'Hz',
  'tx-bit': 'bit',
};
const factor = (p) => (p.kind === 'capacitor' ? 1e9 : p.kind === 'inductor' ? 1e3 : 1);
function field(name, obj, key, scale = 1, type = 'number') {
  const label = document.createElement('label'),
    input = document.createElement('input');
  label.textContent = name;
  input.type = type;
  if (type === 'checkbox') input.checked = !!obj[key];
  else if (type === 'number') {
    input.step = 'any';
    input.value = Number((obj[key] * scale).toPrecision(10));
  } else input.value = obj[key] ?? '';
  input.onchange = () => {
    if (type === 'number' && !Number.isFinite(input.valueAsNumber)) return;
    obj[key] =
      type === 'number'
        ? input.valueAsNumber / scale
        : type === 'checkbox'
          ? Number(input.checked)
          : input.value;
    if (key === 'send' && !obj.send) delete obj.sendAfterMs;
    change(false);
  };
  label.append(input);
  $('settings').append(label);
}
function settings() {
  const controls = $('settings');
  controls.replaceChildren();
  const select = document.createElement('select');
  select.id = 'part';
  select.setAttribute('aria-label', 'Component');
  for (const [id, p] of Object.entries(doc.components)) select.add(new Option(id + ' · ' + p.kind, id));
  if (!doc.components[selected]) selected = select.value;
  select.value = selected;
  select.onchange = () => {
    selected = select.value;
    settings();
    seek(fraction);
  };
  controls.append(select);
  display.select(selected);
  const p = doc.components[selected];
  if (p) {
    if (p.kind === 'switch') field('Closed', p, 'value', 1, 'checkbox');
    else if ('value' in p) field(selected + ' · ' + (units[p.kind] || 'value'), p, 'value', factor(p));
    else {
      const info = document.createElement('small');
      info.textContent = 'Connected to ' + p.a + (p.pin ? ' on ' + p.pin : '');
      controls.append(info);
    }
  }
  for (const [id, d] of Object.entries(doc.devices ?? {})) {
    if ('temperature' in d) field(id + ' · °C', d, 'temperature');
    if ('text' in d) field(id + ' · SD text', d, 'text', 1, 'text');
  }
  field('Duration · ms', doc.lesson, 'ms');
  if ('send' in doc.lesson) field('Serial input', doc.lesson, 'send', 1, 'text');
  const apply = document.createElement('button');
  apply.textContent = 'Run with changes';
  apply.onclick = run;
  controls.append(apply);
}
function reset() {
  doc = structuredClone(original);
  selected =
    Object.keys(doc.components).find((id) => doc.components[id].kind === 'capacitor') ||
    Object.keys(doc.components).find((id) => 'value' in doc.components[id]);
  draw();
  run();
}
async function load(url, expected) {
  const res = await fetch(url);
  if (!res.ok) throw Error('Could not load ' + url);
  const bytes = new Uint8Array(await res.arrayBuffer());
  const digest = await crypto.subtle.digest('SHA-256', bytes);
  if (Array.from(new Uint8Array(digest), (n) => n.toString(16).padStart(2, '0')).join('') !== expected)
    throw Error('Lesson changed. Reload the catalog.');
  return bytes;
}
async function start() {
  $('workspace').replaceChildren();
  render(experiment(item));
  document.title = item.title + ' · Protosim';
  $('run').onclick = () => {
    if (job) {
      stop();
      status('Stopped.');
    } else run();
  };
  $('pause').onclick = () => (playing ? pause() : play());
  $('rewind').onclick = () => {
    seek(0);
    play();
  };
  $('reset').onclick = () => {
    if (original) reset();
  };
  $('clock').oninput = (e) => {
    pause();
    seek(+e.target.value / 10000);
  };
  $('zoom').onclick = () => $('zoom').setAttribute('aria-pressed', $('board').classList.toggle('zoom'));
  $('logic').onclick = () => {
    digital = !digital;
    $('logic').setAttribute('aria-pressed', digital);
    probes();
  };
  $('A').onchange = $('B').onchange = probes;
  new ResizeObserver(probes).observe($('scope'));
  const base = directory + item.id;
  $('source').href =
    'https://github.com/jklarenbeek/' + item.project.toLowerCase() + '/blob/main/' + item.source;
  $('original').href = base + '.json';
  const [json, elf] = await Promise.all([
    load(base + '.json', item.document),
    load(base + '.elf', item.sha256),
  ]);
  original = JSON.parse(new TextDecoder().decode(json));
  firmware = elf;
  $('observe').textContent = original.lesson.observe.replaceAll('F2', 'the serial panel');
  $('tip').textContent =
    item.id === 'feedback'
      ? 'Try 220 nF. Compare the number of rising edges on drive.'
      : 'Select a component on the diagram or in the list. Change a value and run again.';
  reset();
}
if (item) start().catch(fail);
else {
  $('query').oninput = filter;
  $('filter').onchange = filter;
  if (params.has('lesson')) $('count').textContent = 'Unknown lesson. Choose another.';
}
