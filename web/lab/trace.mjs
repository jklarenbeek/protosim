export function decode(trace) {
  return new TextDecoder()
    .decode(trace)
    .trim()
    .split('\n')
    .map((line) => JSON.parse(line));
}

export function timeline() {
  const samples = [],
    events = [],
    bytes = [];
  let header;
  return {
    samples,
    events,
    bytes,
    get header() {
      return header;
    },
    append(batch) {
      for (const row of batch) {
        if (row.$trace) header = row;
        else if (Array.isArray(row)) samples.push(row);
        else if (row.$tx) bytes.push(row.$tx[1]);
        else events.push(row);
      }
      // The desktop worker and the browser share a bounded history.
      if (samples.length > 16384) samples.splice(0, samples.length - 16384);
      if (bytes.length > 16384) bytes.splice(0, bytes.length - 16384);
      if (events.length > 2048) events.splice(0, events.length - 2048);
    },
    at(fraction) {
      const cycle = samples[0][0] + fraction * (samples.at(-1)[0] - samples[0][0]);
      let i = 0,
        end = samples.length;
      while (i + 1 < end) {
        const mid = (i + end) >> 1;
        if (samples[mid][0] <= cycle) i = mid;
        else end = mid;
      }
      return samples[i];
    },
  };
}

export function levels(header, row) {
  return {
    voltage: (net) => (header.nets.includes(net) ? (row?.[1 + header.nets.indexOf(net)] ?? null) : null),
    current: (id) =>
      header.amps.includes(id) ? (row?.[1 + header.nets.length + header.amps.indexOf(id)] ?? null) : null,
  };
}

export function measure(data, net, vcc) {
  const i = data.header.nets.indexOf(net) + 1;
  let min = Infinity,
    max = -Infinity,
    rises = 0,
    was = null;
  for (const row of data.samples) {
    const v = row[i];
    if (v !== null) {
      min = Math.min(min, v);
      max = Math.max(max, v);
      if (was !== null && was < vcc / 2 && v >= vcc / 2) rises++;
    }
    was = v;
  }
  return { min, max, rises };
}

// Draw the expensive traces only on data, probe or size changes. The
// playhead is a separate absolutely positioned line.
export function scope(canvas, data, probes, vcc, digital = false) {
  const { samples, header } = data;
  const w = canvas.clientWidth,
    h = canvas.clientHeight;
  const ratio = Math.min(3, devicePixelRatio || 1);
  canvas.width = w * ratio;
  canvas.height = h * ratio;
  if (!samples.length || !w) return;
  const ctx = canvas.getContext('2d');
  ctx.scale(ratio, ratio);
  const first = samples[0][0],
    span = Math.max(1, samples.at(-1)[0] - first);
  const x = (t) => 37 + (w - 58) * ((t - first) / span);
  const y = (v) => 8 + (h - 33) * (1 - v / vcc);
  ctx.strokeStyle = '#283b40';
  ctx.font = '11px monospace';
  ctx.fillStyle = '#aec4c1';
  ctx.textAlign = 'right';
  ctx.beginPath();
  for (let i = 0; i <= 4; i++) {
    const v = (vcc * i) / 4;
    ctx.moveTo(37, y(v));
    ctx.lineTo(w - 21, y(v));
    if (!(i % 2) && !digital) ctx.fillText(+v.toFixed(2) + 'V', 32, y(v) + 4);
  }
  ctx.textAlign = 'center';
  for (let i = 0; i <= 4; i++) {
    const t = first + (span * i) / 4;
    ctx.moveTo(x(t), 8);
    ctx.lineTo(x(t), h - 25);
    ctx.fillText(+((t / header.hz) * 1000).toFixed(2) + (i === 4 ? 'ms' : ''), x(t), h - 6);
  }
  ctx.stroke();
  probes.forEach((net, k) => {
    const column = header.nets.indexOf(net) + 1;
    if (!column) return;
    ctx.beginPath();
    ctx.lineWidth = 1.8;
    ctx.strokeStyle = k ? '#85eac3' : '#ff996c';
    let prev;
    for (const row of samples) {
      if (row[column] === null) {
        prev = undefined;
        continue;
      }
      const top = digital
        ? y(vcc * ((k ? 0.06 : 0.57) + (row[column] >= vcc / 2 ? 0.34 : 0)))
        : y(row[column]);
      if (prev === undefined) ctx.moveTo(x(row[0]), top);
      else {
        if (digital) ctx.lineTo(x(row[0]), prev);
        ctx.lineTo(x(row[0]), top);
      }
      prev = top;
    }
    ctx.stroke();
  });
}
