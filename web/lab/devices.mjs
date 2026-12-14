// Replay peripheral events on the MCU clock. A backward seek must replay
// the differential OLED writes from the beginning of the recording.
function color(canvas, index, rgba, columns) {
  const [r, g, b, w] = rgba;
  const ctx = canvas.getContext('2d');
  ctx.fillStyle = 'rgb(' + [r, g, b].map((n) => Math.min(255, n + w)).join(',') + ')';
  ctx.beginPath();
  ctx.arc((index % columns) * 16 + 8, Math.floor(index / columns) * 16 + 8, 6, 0, Math.PI * 2);
  ctx.fill();
}
function unpack(hex) {
  const bytes = new Uint8Array(hex.length / 2);
  for (let i = 0; i < bytes.length; i++) bytes[i] = parseInt(hex.slice(i * 2, i * 2 + 2), 16);
  return bytes;
}
export function instruments(root, doc) {
  root.replaceChildren();
  const panels = new Map();
  for (const [id, p] of [...Object.entries(doc.components), ...Object.entries(doc.devices || {})]) {
    const oled = p.kind === 'ssd1306',
      sd = p.kind === 'sd-spi';
    if (!oled && !sd && !['sk6812-rgbw', 'ws2812b'].includes(p.kind)) continue;
    const card = document.createElement('div'),
      label = document.createElement('small');
    label.textContent = id + ' · ' + p.kind;
    const display = document.createElement(sd ? 'output' : 'canvas');
    const count = Math.max(1, Math.min(288, p.count || 1)),
      columns = Math.min(24, count);
    if (!sd) {
      display.width = oled ? 128 : columns * 16;
      display.height = oled ? 64 : Math.ceil(count / columns) * 16;
      display.className = oled ? 'oled' : count === 1 ? 'pixel' : 'strip';
      display.setAttribute('aria-label', label.textContent);
    }
    card.append(label, display);
    root.append(card);
    panels.set(id, { display, columns, sd });
  }
  let pos = 0,
    last = -1,
    first;
  return (events, cycle) => {
    if (cycle < last || first !== events[0]) {
      pos = 0;
      for (const { display, sd } of panels.values()) {
        if (sd) display.textContent = '';
        else display.getContext('2d').clearRect(0, 0, display.width, display.height);
      }
    }
    last = cycle;
    first = events[0];
    while (pos < events.length) {
      const event = events[pos],
        [time, id, ...payload] = Object.values(event)[0];
      if (time > cycle) break;
      pos++;
      const panel = panels.get(id);
      if (!panel) continue;
      const { display, columns } = panel;
      if (event.$oled) {
        const [start, hex] = payload,
          ctx = display.getContext('2d');
        unpack(hex).forEach((value, i) => {
          for (let bit = 0; bit < 8; bit++) {
            ctx.fillStyle = value & (1 << bit) ? '#b4f7ff' : '#09141a';
            ctx.fillRect((start + i) % 128, Math.floor((start + i) / 128) * 8 + bit, 1, 1);
          }
        });
      } else if (event.$strip) {
        const rgba = unpack(payload[0]);
        for (let i = 0; i < rgba.length; i += 4) color(display, i / 4, rgba.subarray(i, i + 4), columns);
      } else if (event.$pixel) color(display, 0, payload, columns);
      else if (event.$sd) display.textContent = payload[0] + ' · sector ' + payload[1] + ' · 512 B';
    }
  };
}
