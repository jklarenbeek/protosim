import { terminals } from './board.mjs';

export function nets(doc) {
  return [
    ...new Set([
      'GND',
      'VCC',
      ...Object.values(doc.components).flatMap((p) => terminals(p).map((k) => p[k])),
    ]),
  ];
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
export function freePosition(doc) {
  const { coords, xs, ys } = coordinates(doc, true);
  const cells = ys.flatMap((y) => xs.slice(0, 5).map((x) => ({ x, y })));
  const free = cells.find((c) => !coords.some((t) => t.x === c.x && t.y === c.y));
  if (!free) throw Error('No free grid position.');
  return free;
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
