import { sketch } from './sketch.mjs';
import { files, download } from './files.mjs';
import { keyboard } from './terminal.mjs';
import { createDomRenderer } from '@jarenjs/view';
import { experiment } from './view.mjs';
import { freePosition, coordinates, gestures, nets } from './editor.mjs';
import { diagram, formatV, formatI, terminals } from './board.mjs';
import { timeline, decode, levels, scope, measure } from './trace.mjs';
import { instruments } from './devices.mjs';

const $ = (id) => document.getElementById(id);
const catalog = JSON.parse($('catalog').textContent);
const params = new URLSearchParams(location.search);
const hasWorkbench = document.body.dataset.workbench === 'on';
let desktop,
  usingDesktop = false,
  openingWorkbench = hasWorkbench && params.get('mode') === 'workbench';
const directory = document.body.dataset.engine;
const item = catalog.find((entry) => entry.id === params.get('lesson'));
let doc, firmware, bundled, resetSketch, original, job, timer, display, devices, selected;
let editor,
  data,
  fraction = 0,
  frame,
  last = 0,
  playing = false,
  digital = false;
let live = false,
  frozen = false,
  connected = false,
  streamFrame,
  screen,
  total = 0,
  lastPaint = 0;
function link(open) {
  connected = open;
  $('connect').textContent = live ? 'Disconnect' : 'Connect';
  $('connect').setAttribute('aria-pressed', live);
  $('rewind').disabled = live;
  $('serial').disabled = $('send').disabled = !open;
  $('serialHint').textContent = open
    ? 'Type here or focus the terminal for individual keystrokes.'
    : 'Connect starts the firmware with a live keyboard.';
}
function serial(bytes) {
  total += bytes.length;
  screen.write(bytes);
  const hex = $('hex').getAttribute('aria-pressed') === 'true';
  $('uart').classList.toggle('hex', hex);
  $('uart').textContent =
    (hex ? data.bytes.map((n) => n.toString(16).padStart(2, '0')).join(' ') : screen.text()) ||
    'No bytes sent';
  $('byteCount').textContent = total + ' bytes · UART0';
  $('uart').scrollTop = $('uart').scrollHeight;
}
function freeze(value) {
  if (!live || !connected) return;
  frozen = value;
  job.postMessage({ pause: frozen });
  $('pause').textContent = frozen ? 'Resume' : 'Pause';
  status(frozen ? 'Paused · drag the playhead to inspect samples' : 'Live · UART0');
  if (frozen) probes();
}
function receive(worker, r) {
  const first = !data.header;
  data.append(r.batch);
  if (first && data.header) chooseProbes();
  if (!connected) {
    clearTimeout(timer);
    $('progress').hidden = true;
    status('Live · UART0');
    link(true);
    $('pause').textContent = 'Pause';
  }
  const bytes = r.batch.filter((e) => e.$tx).map((e) => e.$tx[1]);
  if (bytes.length || first) serial(bytes);
  if (r.done) {
    stop();
    seek(1);
    probes();
    status('Firmware stopped.');
    return;
  }
  streamFrame = requestAnimationFrame((time) => {
    if (worker !== job || frozen) return;
    if (time - lastPaint >= 90 || first) {
      probes();
      lastPaint = time;
    }
    seek(1, last ? Math.min(time - last, 80) : 0);
    last = time;
    worker.postMessage({ next: true });
  });
}
function bindSerial() {
  link(false);
  $('connect').onclick = () => {
    if (!live) run(true);
    else {
      stop();
      probes();
      status('Disconnected. Replay the latest samples.');
    }
  };
  const send = (text) => {
    if (connected && text) job.postMessage({ bytes: new TextEncoder().encode(text) });
  };
  $('sendForm').onsubmit = (e) => {
    e.preventDefault();
    send($('serial').value + ['\r', '\n', '\r\n', ''][$('ending').selectedIndex]);
    $('serial').value = '';
  };
  $('uart').onkeydown = (event) => {
    if (!connected || (event.ctrlKey && window.getSelection()?.toString())) return;
    const key = keyboard(event);
    if (key) {
      event.preventDefault();
      send(key);
    }
  };
  $('hex').onclick = () => {
    $('hex').setAttribute('aria-pressed', $('hex').getAttribute('aria-pressed') !== 'true');
    serial([]);
  };
}

let editing = false,
  unbind;
function hint(msg) {
  $('hint').textContent =
    msg ||
    'Drag parts to grid spaces. Tap a terminal, then the terminal to attach to its net. Use Escape to cancel.';
}
function edit(command, refresh = true) {
  try {
    const result = editor.execute(command);
    doc = result.document;
    if (command.op === 'add') selected = result.id;
    if (result.effect === 'layout' || (connected && result.effect === 'toggle')) {
      if (result.effect === 'toggle')
        job.postMessage({ switch: result.id, value: !!doc.components[result.id].value });
      draw(refresh);
      seek(fraction);
    } else change(refresh);
    return result;
  } catch (e) {
    if (editing) hint(e.message);
    status(e.message, true);
    settings();
  }
}
function setting(obj, key) {
  if (obj === doc) return { op: 'set', scope: 'board', key };
  if (obj === doc.lesson) return { op: 'set', scope: 'lesson', key };
  const device = Object.keys(doc.devices || {}).find((id) => doc.devices[id] === obj);
  return device ? { op: 'set', scope: 'device', id: device, key } : { op: 'set', id: selected, key };
}
function updateButtons() {
  $('undo').disabled = !editor.canUndo;
  $('redo').disabled = !editor.canRedo;
  $('remove').disabled = !Object.keys(doc.components).length;
}
function startEditor() {
  for (const name of Object.keys(editor.catalog.components)) $('kind').add(new Option(name, name));
  for (const name of editor.catalog.devices) $('accessory').add(new Option(name, name));
  $('plug').onclick = () => edit({ op: 'addDevice', kind: $('accessory').value });
  $('edit').onclick = () => {
    if (!doc) return;
    editing = !editing;
    $('edit').textContent = editing ? 'Finish editing' : 'Edit circuit';
    $('board').classList.toggle('editing', editing);
    $('edit').setAttribute('aria-pressed', editing);
    $('tools').hidden = !editing;
    if (editing && !live) pause();
    draw();
    seek(fraction);
  };
  $('add').onclick = () => edit({ op: 'add', kind: $('kind').value, ...freePosition(doc) });
  $('remove').onclick = () => edit({ op: 'remove', id: selected });
  for (const op of ['undo', 'redo']) $(op).onclick = () => edit({ op });
}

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
  cancelAnimationFrame(streamFrame);
  if (live) {
    live = false;
    link(false);
    pause();
  }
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
  const value = (name) => {
    const v = signals.voltage($(name).value);
    return name + ' ' + (digital && v != null ? (v >= doc.vcc / 2 ? 'HIGH' : 'LOW') : formatV(v));
  };
  $('snapshot').textContent = 'Cycle ' + row[0] + ' · ' + value('A') + ' · ' + value('B');
  $('clock').value = Math.round(t * 10000);
  $('cursor').style.left = 'calc(' + t * 100 + '% + ' + (37 - t * 58) + 'px)';
}
function tick(time) {
  const dt = last ? Math.min(80, time - last) : 0;
  last = time;
  seek(Math.min(1, fraction + editor.advance(dt / 1000, 1)), dt);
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
function chooseProbes() {
  for (const id of ['A', 'B']) {
    const old = $(id).value;
    const nets = data.header.nets;
    $(id).replaceChildren(...nets.map((net) => new Option(net, net)));
    $(id).value = nets.includes(old) ? old : (nets[id === 'A' ? 2 : 3] ?? nets[id === 'A' ? 0 : 1]);
  }
}
function show() {
  if (!data.samples.length) throw Error('No samples. Try a longer run.');
  chooseProbes();
  serial(data.bytes);
  probes();
  seek(0);
  status(data.samples.length.toLocaleString() + ' samples · ' + doc.lesson.ms + ' ms simulated');
  if (matchMedia('(prefers-reduced-motion: reduce)').matches) seek(1);
  else play();
}

function run(continuous = false) {
  if (!firmware) return;
  if (usingDesktop) return desktop.open();
  pause();
  stop();
  data = timeline(editor);
  live = continuous === true;
  last = lastPaint = total = 0;
  screen = editor.terminal();
  frozen = false;
  link(false);
  serial([]);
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
      if (r.batch) return receive(worker, r);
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
  worker.postMessage({ doc, firmware, live });
}
function change(refresh = true) {
  stop();
  pause();
  data = timeline(editor);
  $('time').textContent = '0 ms';
  $('reading').textContent = '';
  $('stats').textContent = $('snapshot').textContent = '';
  $('uart').textContent = '';
  $('byteCount').textContent = '';
  $('clock').value = 0;
  $('scope').width = $('scope').width;
  status('Circuit changed. Run firmware to measure it.');
  draw(refresh);
}
function draw(refresh = true) {
  unbind?.();
  const grid = coordinates(doc, editing);
  display = diagram(
    $('board'),
    doc,
    (id) => {
      selected = id;
      settings();
      seek(fraction);
    },
    grid,
  );
  if (editing) {
    hint();
    unbind = gestures($('board'), grid, {
      hint,
      move: (id, x, y) => edit({ op: 'move', id, x, y }),
      connect: (id, key, from, pin) => edit({ op: 'wire', id, port: key, from, terminal: pin }),
    });
  }
  updateButtons();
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
function field(name, obj, key, scale = 1, type = 'number', fallback) {
  const label = document.createElement('label'),
    input = document.createElement(type === 'multiline' ? 'textarea' : 'input');
  const current = obj[key] ?? fallback;
  label.textContent = name;
  if (type !== 'multiline') input.type = type;
  if (type === 'checkbox') input.checked = !!current;
  else if (type === 'number') {
    input.step = 'any';
    input.value = Number((current * scale).toPrecision(10));
  } else input.value = current ?? '';
  const cmd = setting(obj, key);
  input.onchange = () => {
    if (type === 'number' && !Number.isFinite(input.valueAsNumber)) return;
    const value =
      type === 'number'
        ? input.valueAsNumber / scale
        : type === 'checkbox'
          ? obj.kind === 'switch'
            ? Number(input.checked)
            : input.checked
          : input.value;
    edit({ ...cmd, value }, false);
  };
  label.append(input);
  $('settings').append(label);
}
function optionsFor(name, p, key, values) {
  const label = document.createElement('label'),
    select = document.createElement('select');
  label.textContent = name;
  for (const v of values) select.add(new Option(v, v));
  select.value = p[key] ?? values[0];
  const cmd = setting(p, key);
  select.onchange = () => edit({ ...cmd, value: select.value }, false);
  label.append(select);
  $('settings').append(label);
}
function settings() {
  const controls = $('settings');
  controls.replaceChildren();
  const select = document.createElement('select');
  select.id = 'part';
  select.setAttribute('aria-label', 'Component');
  for (const [id, p] of Object.entries(doc.components)) select.add(new Option(id + ' · ' + p.kind, id));
  if (!Object.hasOwn(doc.components, selected)) selected = select.value;
  select.value = selected;
  select.onchange = () => {
    selected = select.value;
    settings();
    seek(fraction);
  };
  controls.append(select);
  display.select(selected);
  const p = Object.hasOwn(doc.components, selected) ? doc.components[selected] : null;
  if (p) {
    if (editing) {
      const netlist = document.createElement('datalist');
      netlist.id = 'nets';
      for (const name of nets(doc)) netlist.append(new Option(name, name));
      controls.append(netlist);
      for (const key of terminals(p)) {
        const label = document.createElement('label'),
          input = document.createElement('input');
        label.textContent = 'Net · ' + key;
        input.value = p[key];
        input.maxLength = 31;
        input.setAttribute('list', 'nets');
        input.onchange = () => edit({ op: 'set', id: selected, key, value: input.value });
        label.append(input);
        controls.append(label);
      }
      if (p.pin) field('GPIO pin', p, 'pin', 1, 'text');
      if ('channel' in p) field('ADC channel', p, 'channel');
      if (['sk6812-rgbw', 'ws2812b'].includes(p.kind)) field('Pixel count', p, 'count', 1, 'number', 1);
      if (p.kind === 'sk6812-rgbw') {
        optionsFor('Color order', p, 'order', ['rgbw', 'grbw']);
        optionsFor('Timing', p, 'timing', ['strict', 'neopixel']);
      }
      if (p.kind === 'rgb' || p.kind === 'rgbw') field('Common anode', p, 'anode', 1, 'checkbox', false);
    }
    if (p.kind === 'switch') field('Closed', p, 'value', 1, 'checkbox');
    else if ('value' in p) field(selected + ' · ' + (units[p.kind] || 'value'), p, 'value', factor(p));
    else {
      const info = document.createElement('small');
      info.textContent = 'Connected to ' + p.a + (p.pin ? ' on ' + p.pin : '');
      controls.append(info);
    }
  }
  for (const [id, d] of Object.entries(doc.devices ?? {})) {
    if (editing) {
      const remove = document.createElement('button');
      remove.textContent = 'Remove ' + id + ' · ' + d.kind;
      remove.onclick = () => edit({ op: 'remove', scope: 'device', id });
      controls.append(remove);
      field(id + ' · port', d, 'port');
      if ('address' in d) field(id + ' · address', d, 'address');
      if (d.kind === 'sd-spi') field(id + ' · chip select pin', d, 'cs', 1, 'text');
      if (d.kind === 'spi-loopback') field(id + ' · XOR byte', d, 'xor', 1, 'number', 0);
    }
    if (d.kind === 'tmp102') field(id + ' · °C', d, 'temperature', 1, 'number', 25);
    if (d.kind === 'sd-spi') {
      field(id + ' · inserted', d, 'inserted', 1, 'checkbox', true);
      field(id + ' · read only', d, 'readOnly', 1, 'checkbox', false);
      field(id + ' · SD text', d, 'text', 1, 'multiline', editor.catalog.cardText);
    }
  }
  if (editing) {
    field('Supply · V', doc, 'vcc');
    field('Sample interval · µs', doc, 'tickUs', 1, 'number', 10);
    field('Trace edges', doc, 'traceEdges', 1, 'checkbox', true);
    field('UART baud', doc.lesson, 'baud', 1, 'number', 9600);
  }
  field('Duration · ms', doc.lesson, 'ms');
  if (editing || 'send' in doc.lesson) field('Serial input', doc.lesson, 'send', 1, 'multiline');
  const apply = document.createElement('button');
  apply.textContent = 'Run with changes';
  apply.onclick = run;
  controls.append(apply);
}
function openDocument(value) {
  resetSketch();
  firmware = bundled;
  if ($('compiler')) $('compiler').hidden = (value.lesson.hz || 16000000) !== 16000000;
  doc = editor.load(value);
  $('title').textContent = doc.title || item.title;
  $('question').textContent = doc.lesson.question;
  $('observe').textContent = doc.lesson.observe.replaceAll('F2', 'the serial panel');
  selected =
    Object.keys(doc.components).find((id) => doc.components[id].kind === 'capacitor') ||
    Object.keys(doc.components).find((id) => 'value' in doc.components[id]);
  if (openingWorkbench) return;
  if (!usingDesktop) draw();
  run();
}
async function mode(useDesktop) {
  if (!hasWorkbench || useDesktop === usingDesktop) return;
  stop();
  pause();
  $('workbench').disabled = $('learn').disabled = true;
  try {
    if (useDesktop) {
      status('Loading Workbench…');
      const host = await import(new URL(directory + 'workbench-host.mjs', document.baseURI).href);
      desktop ??= await host.createWorkbench({
        editor,
        read: () => ({ firmware, doc }),
        changed: (value) => {
          doc = value;
        },
        report: status,
        save: () =>
          download(item.id + '.circuit.json', JSON.stringify(doc, null, 2) + '\n', 'application/json'),
      });
      stop();
      pause();
      unbind?.();
      desktop.open();
    } else {
      desktop.close();
    }
    usingDesktop = useDesktop;
    $('wb').hidden = !useDesktop;
    $('wb').parentElement.classList.toggle('using-desktop', useDesktop);
    $('workbench').setAttribute('aria-pressed', String(useDesktop));
    $('learn').setAttribute('aria-pressed', String(!useDesktop));
    const url = new URL(location.href);
    if (useDesktop) url.searchParams.set('mode', 'workbench');
    else url.searchParams.delete('mode');
    history.replaceState(null, '', url);
    if (!useDesktop) {
      if (!Object.hasOwn(doc.components, selected)) selected = Object.keys(doc.components)[0];
      draw();
      run();
    }
  } catch (error) {
    desktop?.close();
    draw();
    run();
    $('fileStatus').textContent = 'Workbench unavailable. ' + error.message + ' Continue in Learn.';
    $('files').open = true;
  } finally {
    $('workbench').disabled = $('learn').disabled = false;
  }
}
function reset() {
  window.history.replaceState(null, '', location.pathname + location.search);
  $('fileStatus').textContent = '';
  $('link').hidden = true;
  openDocument(structuredClone(original));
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
  render(
    experiment(item, document.body.dataset.compiler === 'uno' && item.target === 'atmega328p', hasWorkbench),
  );
  editor = await (await import(new URL(directory + 'api.mjs', document.baseURI).href)).createEditor();
  data = timeline(editor);
  screen = editor.terminal();
  startEditor();
  bindSerial();
  document.title = item.title + ' · Protosim';
  $('run').onclick = () => {
    if (job) {
      stop();
      status('Stopped.');
    } else run();
  };
  $('pause').onclick = () => (live ? freeze(!frozen) : playing ? pause() : play());
  $('rewind').onclick = () => {
    seek(0);
    play();
  };
  $('reset').onclick = () => {
    if (original) reset();
  };
  $('clock').oninput = (e) => {
    if (live) freeze(true);
    else pause();
    seek(+e.target.value / 10000);
  };
  $('zoom').onclick = () => $('zoom').setAttribute('aria-pressed', $('board').classList.toggle('zoom'));
  $('logic').onclick = () => {
    digital = !digital;
    $('logic').setAttribute('aria-pressed', digital);
    probes();
    seek(fraction);
  };
  $('A').onchange = $('B').onchange = () => {
    probes();
    seek(fraction);
  };
  $('scope').onclick = (e) => {
    if (!data.samples.length) return;
    const rect = $('scope').getBoundingClientRect();
    if (live) freeze(true);
    else pause();
    seek(Math.max(0, Math.min(1, (e.clientX - rect.x - 37) / (rect.width - 58))));
  };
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
  bundled = elf;
  resetSketch = sketch({
    item,
    directory,
    apply: (elf) => {
      firmware = elf ?? bundled;
      run();
    },
  });
  $('tip').textContent =
    item.id === 'feedback'
      ? 'Try 220 nF. Compare the number of rising edges on drive.'
      : 'Select a component on the diagram or in the list. Change a value and run again.';
  const opened = await files({ item, original, directory, get: () => doc, open: openDocument });
  if (!opened) openDocument(structuredClone(original));
  if (hasWorkbench) {
    $('workbench').disabled = false;
    $('learn').onclick = () => mode(false);
    $('workbench').onclick = () => mode(true);
    if (openingWorkbench) {
      openingWorkbench = false;
      await mode(true);
    }
  }
}
if (item) start().catch(fail);
else {
  $('query').oninput = filter;
  $('filter').onchange = filter;
  if (params.has('lesson')) $('count').textContent = 'Unknown lesson. Choose another.';
}
