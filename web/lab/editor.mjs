import { terminals } from './board.mjs';

// Defaults are expressed in the desktop file's SI units.
export const palette = {
  resistor: { value: 1000 },
  capacitor: { value: 1e-7 },
  inductor: { value: 0.01 },
  lamp: { value: 680 },
  led: {},
  switch: { value: 0 },
  source: { value: 1 },
  clock: { value: 100 },
  pullup: {},
  pulldown: {},
  output: {},
  input: {},
  adc: {},
  drain: {},
  'tx-bit': { value: 0 },
  ntc: { value: 25 },
  diode: { value: 0.62 },
  schottky: { value: 0.25 },
  zener: { value: 3.3 },
  npn: { value: 100 },
  pnp: { value: 100 },
  nmos: { value: 1.75 },
  pmos: { value: 0.7 },
  schmitt: { value: 2.4 },
  rgb: { value: 220 },
  rgbw: { value: 220 },
  ws2812b: { count: 1 },
  'sk6812-rgbw': { count: 1, order: 'grbw' },
};
export const accessories = {
  tmp102: { address: 72, temperature: 25 },
  ssd1306: { address: 60 },
  'i2c-memory': { address: 80 },
  'sd-spi': { cs: 'D4', inserted: true, readOnly: false, text: 'Hello from Protosim!\r\n' },
  'spi-loopback': { xor: 0 },
  'uart-echo': {},
};
export function addDevice(doc, kind) {
  if (!Object.hasOwn(accessories, kind)) throw Error('Choose a peripheral.');
  doc.devices ??= {};
  if (Object.keys(doc.devices).length >= 8) throw Error('The board already has 8 peripherals.');
  const id = unique([...Object.keys(doc.devices), ...Object.keys(doc.components)], 'Device');
  doc.devices[id] = { kind, port: 0, ...accessories[kind] };
  if (kind === 'sd-spi' && doc.lesson.target.startsWith('rp')) doc.devices[id].cs = 'GP17';
}
const pair = new Set(
  'resistor capacitor inductor lamp switch ntc diode schottky zener npn pnp nmos pmos schmitt'.split(' '),
);
const triple = new Set(['npn', 'pnp', 'nmos', 'pmos', 'schmitt']);
const pin = new Set(['output', 'input', 'drain']);
export const identifier = (name) => typeof name === 'string' && /^[a-zA-Z0-9_-]{1,31}$/.test(name);
export function nets(doc) {
  return [
    ...new Set([
      'GND',
      'VCC',
      ...Object.values(doc.components).flatMap((p) => terminals(p).map((k) => p[k])),
    ]),
  ];
}
function unique(names, prefix) {
  let n = 1;
  while (names.includes(prefix + n)) n++;
  return prefix + n;
}
export function attach(doc, id, key, net) {
  const part = doc.components[id];
  if (!Object.hasOwn(doc.components, id) || !terminals(part).includes(key) || !identifier(net))
    throw Error('Use 1–31 letters, digits, underscores or hyphens for a net.');
  if ((key === 'b' && net === part.a) || (key === 'a' && net === part.b))
    throw Error('Choose different nets for A and B.');
  if (nets(doc).length >= 64 && !nets(doc).includes(net)) throw Error('The board already has 64 nets.');
  part[key] = net;
}

export function coordinates(doc, editing = false) {
  const coords = Object.entries(doc.components).map(([id, p], i) => ({
    id,
    x: p.x ?? 1 + 3 * (i % 4),
    y: p.y ?? 1 + 2 * Math.floor(i / 4),
  }));
  const axis = (k) => {
    const v = [...new Set(coords.map((p) => p[k]))].sort((a, b) => a - b);
    if (editing || !v.length) v.push((v.at(-1) ?? 0) + (k === 'x' ? 3 : 2));
    return v;
  };
  return { coords, xs: axis('x'), ys: axis('y') };
}
export function move(doc, id, x, y) {
  if (!Number.isInteger(x) || !Number.isInteger(y) || Math.abs(x) > 10000 || Math.abs(y) > 10000)
    throw Error('Pick a free grid position.');
  const { coords } = coordinates(doc),
    source = coords.find((c) => c.id === id);
  if (!source) throw Error('Select a part to move.');
  const other = coords.find((c) => c.x === x && c.y === y);
  if (other) Object.assign(doc.components[other.id], { x: source.x, y: source.y });
  Object.assign(doc.components[id], { x, y });
}
export function addPart(doc, kind) {
  if (!Object.hasOwn(palette, kind)) throw Error('Choose a component.');
  const all = Object.values(doc.components);
  if (all.length >= 96) throw Error('The board already has 96 parts.');
  const id = unique(
    [...Object.keys(doc.components), ...Object.keys(doc.devices ?? {})],
    kind.replaceAll('-', ''),
  );
  const { coords, xs, ys } = coordinates(doc, true);
  const cells = ys.flatMap((y) => xs.slice(0, 5).map((x) => ({ x, y })));
  const free = cells.find((c) => !coords.some((t) => t.x === c.x && t.y === c.y));
  const part = { kind, ...palette[kind], ...free, a: unique(nets(doc), 'net') };
  if (pair.has(kind)) part.b = 'GND';
  if (triple.has(kind)) part.control = 'VCC';
  if (kind === 'rgb' || kind === 'rgbw') {
    part.a = 'GND';
    for (const k of ['red', 'green', 'blue', ...(kind === 'rgbw' ? ['white'] : [])])
      part[k] = unique(nets(doc), k);
  }
  if (kind === 'adc')
    part.channel = Array.from({ length: 16 }, (_, i) => i).find((i) => !all.some((p) => p.channel === i));
  if (pin.has(kind)) {
    const prefix = doc.lesson.target.startsWith('rp') ? 'GP' : 'B';
    part.pin = Array.from({ length: prefix === 'GP' ? 30 : 8 }, (_, i) => prefix + i).find(
      (name) => !all.some((p) => p.pin === name),
    );
    if (!part.pin) throw Error('Free a GPIO pin first.');
  }
  if (!free || free.x > 10000 || free.y > 10000 || (kind === 'adc' && part.channel === undefined))
    throw Error('No free position or channel.');
  if (new Set([...nets(doc), ...terminals(part).map((k) => part[k])]).size > 64)
    throw Error('The board has too many nets.');
  doc.components[id] = part;
  return id;
}

export function historyStack() {
  const undo = [],
    redo = [];
  const push = (stack, document) => {
    stack.push(JSON.stringify(document));
    if (stack.length > 32) stack.shift();
  };
  return {
    remember(doc) {
      push(undo, doc);
      redo.length = 0;
    },
    restore(doc, forward = false) {
      const [from, to] = forward ? [redo, undo] : [undo, redo];
      if (!from.length) return doc;
      push(to, doc);
      return JSON.parse(from.pop());
    },
    get canUndo() {
      return !!undo.length;
    },
    get canRedo() {
      return !!redo.length;
    },
    clear() {
      undo.length = redo.length = 0;
    },
  };
}

// A port click copies the first net to the second terminal. The rest of
// the second net stays connected. This also works with keyboard activation.
export function gestures(svg, grid, actions) {
  let drag, wire;
  const local = (e) => new DOMPoint(e.clientX, e.clientY).matrixTransform(svg.getScreenCTM().inverse());
  svg.onpointerdown = (e) => {
    const group = e.target.closest('g[data-part]');
    if (!group || e.target.closest('[data-port]') || e.button !== 0) return;
    const origin = local(e);
    drag = { origin, group, transform: group.getAttribute('transform'), id: group.dataset.part };
    group.setPointerCapture(e.pointerId);
  };
  svg.onpointermove = (e) => {
    if (!drag) return;
    const p = local(e);
    drag.group.setAttribute(
      'transform',
      drag.transform + ' translate(' + (p.x - drag.origin.x) + ' ' + (p.y - drag.origin.y) + ')',
    );
  };
  svg.onpointercancel = () => {
    if (drag) drag.group.setAttribute('transform', drag.transform);
    drag = null;
  };
  svg.onpointerup = (e) => {
    if (!drag) return;
    const p = local(e),
      { origin, id } = drag;
    svg.onpointercancel();
    if (Math.hypot(p.x - origin.x, p.y - origin.y) < 9) return;
    const x = grid.xs[Math.round((p.x - 94) / 176)],
      y = grid.ys[Math.round((p.y - 65) / 122)];
    if (x !== undefined && y !== undefined) actions.move(id, x, y);
  };
  const cancel = () => {
    wire?.removeAttribute('data-wiring');
    wire = null;
    actions.hint('');
  };
  for (const port of svg.querySelectorAll('[data-port]')) {
    port.setAttribute('r', '8');
    port.setAttribute('tabindex', '0');
    port.setAttribute('role', 'button');
    const id = port.closest('[data-part]').dataset.part,
      key = port.dataset.port;
    port.setAttribute('aria-label', id + ' terminal ' + key);
    const activate = (e) => {
      e.stopPropagation();
      if (wire) {
        const first = wire;
        cancel();
        if (port !== first)
          actions.connect(id, key, first.closest('[data-part]').dataset.part, first.dataset.port);
      } else {
        wire = port;
        port.setAttribute('data-wiring', '');
        actions.hint(id + ' · ' + key + ' selected. Choose the destination terminal.');
      }
    };
    port.onclick = activate;
    port.onkeydown = (e) => {
      if (e.key === 'Enter' || e.key === ' ') {
        e.preventDefault();
        activate(e);
      }
    };
  }
  svg.onkeydown = (e) => {
    if (e.key === 'Escape') cancel();
  };
  return () => {
    svg.onpointerdown = svg.onpointermove = svg.onpointerup = svg.onpointercancel = svg.onkeydown = null;
  };
}
