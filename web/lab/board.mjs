export const terminals = (part) =>
  ['a', 'b', 'control', 'red', 'green', 'blue', 'white'].filter((k) => Object.hasOwn(part, k));
export const formatV = (value) => (value == null ? '—' : value.toFixed(2) + ' V');
export const formatI = (value) =>
  value == null
    ? '—'
    : Math.abs(value) >= 0.001
      ? +(value * 1000).toFixed(2) + ' mA'
      : Math.round(value * 1e6) + ' µA';
const symbols = {
  resistor: 'M-42 0h12l5-8 10 16 10-16 10 16 10-16 10 16 5-8h12',
  capacitor: 'M-42 0H-5M-5-13V13M5-13V13M5 0H42',
  inductor: 'M-42 0H-28a7 9 0 0 1 14 0a7 9 0 0 1 14 0a7 9 0 0 1 14 0a7 9 0 0 1 14 0H42',
  lamp: 'M-42 0H-12M-12 0a12 12 0 1 1 24 0a12 12 0 1 1-24 0M-8-8L8 8M-8 8L8-8M12 0H42',
  switch: 'M-42 0H-14L14-13M14 0H42',
  diode: 'M-42 0H-10V-11L10 0L-10 11V0M10-11V11M10 0H42',
  led: 'M-42 0H-10V-11L10 0L-10 11V0M10-11V11M10 0H42M2-9L9-16M-5-11L2-18',
};
const node = (parent, name, attrs = {}, text) => {
  const item = document.createElementNS('http://www.w3.org/2000/svg', name);
  for (const [k, v] of Object.entries(attrs)) item.setAttribute(k, v);
  if (text !== undefined) item.textContent = text;
  parent.append(item);
  return item;
};
const voltageColor = (v, vcc) =>
  v == null
    ? '#677579'
    : 'hsl(' +
      (195 - 42 * Math.min(1, Math.max(0, v / vcc))) +
      ' 68% ' +
      (37 + 34 * Math.min(1, Math.max(0, v / vcc))) +
      '%)';
export function diagram(svg, doc, select, grid) {
  svg.replaceChildren();
  const wires = node(svg, 'g', { fill: 'none', 'stroke-width': 2.3 });
  const nets = new Map(),
    displays = [],
    paths = [],
    streams = [];
  const parts = Object.entries(doc.components);
  const w = grid.xs.length * 176 + 12,
    h = grid.ys.length * 122 + 6;
  if (svg.classList.contains('editing')) {
    for (let i = 0; i < grid.xs.length; i++)
      for (let j = 0; j < grid.ys.length; j++) {
        node(wires, 'rect', {
          x: 29 + i * 176,
          y: 22 + j * 122,
          width: 130,
          height: 86,
          rx: 9,
          stroke: '#304246',
          'stroke-dasharray': '5 5',
        });
      }
  }
  parts.forEach(([id, p], i) => {
    const cx = 94 + grid.xs.indexOf(grid.coords[i].x) * 176;
    const cy = 65 + grid.ys.indexOf(grid.coords[i].y) * 122;
    const group = node(svg, 'g', {
      transform: 'translate(' + cx + ' ' + cy + ')',
      'data-part': id,
      tabindex: 0,
      role: 'button',
      'aria-label': id + ' ' + p.kind,
    });
    group.onclick = () => select(id);
    group.onkeydown = (e) => {
      if (e.key === 'Enter' || e.key === ' ') {
        e.preventDefault();
        select(id);
      }
    };
    node(group, 'rect', { x: -65, y: -43, width: 130, height: 86, rx: 9, class: 'part' });
    node(group, 'text', { y: -24, class: 'part-id' }, id);
    node(
      group,
      'title',
      {},
      id +
        ' · ' +
        p.kind +
        ' · ' +
        terminals(p)
          .map((k) => k + ' = ' + p[k])
          .join(', '),
    );
    const bulb = node(group, 'circle', { r: 14, fill: 'transparent' });
    const symbol = p.kind === 'switch' && p.value ? 'M-42 0H42' : symbols[p.kind];
    if (symbol) node(group, 'path', { d: symbol, stroke: '#e9eee6', fill: 'none', 'stroke-width': 2 });
    else
      node(
        group,
        'text',
        { y: 4, class: 'kind' },
        p.pin || (p.kind === 'adc' ? 'ADC' + p.channel : p.kind === 'tx-bit' ? 'TX ' + p.value : p.kind),
      );
    const readout = node(group, 'text', { y: 28, class: 'reading' }, p.kind);
    const flow = node(group, 'path', {
      d: 'M-54 15H54',
      stroke: '#ffb079',
      'stroke-width': 3.5,
      'stroke-linecap': 'round',
      'stroke-dasharray': '1 14',
      opacity: 0,
    });
    const pins = terminals(p);
    const right =
      pins.length === 1 && (['output', 'tx-bit', 'source', 'clock', 'drain'].includes(p.kind) || cx === 94);
    for (const [j, key] of pins.entries()) {
      const net = p[key],
        dx = j === 0 && !right ? -65 : 65,
        dy = j === 0 ? 0 : (j - pins.length / 2) * 19;
      const pin = node(group, 'circle', { cx: dx, cy: dy, r: 5, 'data-port': key, fill: '#98adb0' });
      node(pin, 'title', {}, key + ' · ' + net);
      const here = {
        x: cx + dx,
        y: cy + dy,
        id,
        sign: key === 'a' ? 1 : key === 'b' && pins.length === 2 ? -1 : 0,
      };
      if (!nets.has(net)) nets.set(net, []);
      nets.get(net).push(here);
      paths.push([pin, net, 'fill']);
      if (net === 'VCC' || net === 'GND') node(group, 'text', { x: dx, y: dy - 10, class: 'rail' }, net);
    }
    displays.push({ id, p, group, flow, readout, bulb, direction: right ? -1 : 1, phase: 0 });
  });
  // Nets are connected by name, just as in the document. Repeated rail
  // symbols stand for the same supply and ground across the whole board.
  for (const [net, points] of nets) {
    if (net === 'GND' || net === 'VCC') continue;
    for (let i = 1; i < points.length; i++) {
      const a = points[i - 1],
        b = points[i];
      const mid = a.x === b.x ? a.x + (a.x % 176 < 90 ? -13 : 13) : (a.x + b.x) / 2;
      const wire = node(wires, 'path', {
        d: 'M' + a.x + ' ' + a.y + 'H' + mid + 'V' + b.y + 'H' + b.x,
        stroke: '#53696c',
      });
      node(wire, 'title', {}, net);
      paths.push([wire, net, 'stroke']);
      // Only show flow where this segment serves a single measured
      // endpoint. A net's voltage alone cannot tell us branch currents.
      const source = i === 1 && a.sign ? a : null,
        sink = i === points.length - 1 && b.sign ? b : null;
      if (source || sink) {
        const dots = node(wires, 'path', {
          d: wire.getAttribute('d'),
          stroke: '#ffe2ae',
          'stroke-width': 3.4,
          'stroke-linecap': 'round',
          'stroke-dasharray': '1 14',
          opacity: 0,
        });
        streams.push({ source, sink, dots, phase: 0 });
      }
    }
  }
  svg.setAttribute('viewBox', '0 0 ' + Math.max(w, 240) + ' ' + Math.max(h, 120));
  svg.style.setProperty('--diagram-size', Math.min(w, 2400) + 'px');
  return {
    select(id) {
      for (const d of displays) d.group.classList.toggle('chosen', d.id === id);
    },
    paint({ voltage, current }, dt) {
      for (const [path, net, attr] of paths) path.setAttribute(attr, voltageColor(voltage(net), doc.vcc));
      for (const row of streams) {
        const { source, sink, dots } = row;
        const amps =
          source && current(source.id) != null
            ? -source.sign * current(source.id)
            : sink?.sign * current(sink?.id);
        dots.setAttribute('opacity', Math.abs(amps) > 1e-12 ? 1 : 0);
        if (amps) {
          row.phase =
            (row.phase + dt * Math.sign(amps) * Math.min(0.11, 0.022 + 0.8 * Math.sqrt(Math.abs(amps)))) % 15;
          dots.setAttribute('stroke-dashoffset', -row.phase);
        }
      }
      for (const d of displays) {
        const { id, p, bulb, flow, readout } = d;
        const amps = current(id),
          v = voltage(p.a);
        const direction = d.direction;
        readout.textContent = formatV(v) + ' · ' + formatI(amps);
        flow.setAttribute('opacity', Math.abs(amps) > 1e-12 ? 1 : 0);
        if (amps) {
          d.phase =
            (d.phase +
              dt * direction * Math.sign(amps) * Math.min(0.11, 0.022 + 0.8 * Math.sqrt(Math.abs(amps)))) %
            15;
          flow.setAttribute('stroke-dashoffset', -d.phase);
        }
        if (p.kind === 'lamp' || p.kind === 'led')
          bulb.setAttribute(
            'fill',
            Math.abs(amps) > 1e-6 || (p.kind === 'led' && v > doc.vcc / 2) ? '#f8ae43' : '#303738',
          );
        if (p.kind === 'rgb' || p.kind === 'rgbw') {
          const intensity = (key) =>
            Math.max(0, (((voltage(p[key]) ?? 0) - (v ?? 0)) * (p.anode ? -1 : 1)) / doc.vcc);
          const white = p.white ? intensity('white') : 0;
          bulb.setAttribute(
            'fill',
            'rgb(' +
              ['red', 'green', 'blue']
                .map((k) => Math.round(255 * Math.min(1, intensity(k) + white)))
                .join(',') +
              ')',
          );
        }
      }
    },
  };
}
