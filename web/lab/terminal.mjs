// Small UART screen. Decode incrementally so split UTF-8 and CSI sequences
// survive worker boundaries. The screen only emits text, never HTML.
export function terminal(width = 80, height = 24) {
  const decoder = new TextDecoder(),
    lines = [[]],
    saved = [];
  let x = 0,
    y = 0,
    seq = '',
    previous = [0, 0];
  const row = () => lines[y] ?? (lines[y] = []);
  const lf = () => {
    if (++y === height) {
      saved.push((lines.shift() || []).join(''));
      if (saved.length > 200) saved.shift();
      y--;
    }
    row();
  };
  function csi(command, raw) {
    if (raw.startsWith('?')) return;
    const [a = 0, b = 0] = raw.split(';').map(Number),
      n = a || 1;
    if (!Number.isInteger(a) || !Number.isInteger(b)) return;
    switch (command) {
      case 'H':
      case 'f':
        y = n - 1;
        x = (b || 1) - 1;
        break;
      case 'A':
        y -= n;
        break;
      case 'B':
        y += n;
        break;
      case 'C':
        x += n;
        break;
      case 'D':
        x -= n;
        break;
      case 'G':
        x = n - 1;
        break;
      case 'd':
        y = n - 1;
        break;
      case 'J':
        if (a === 2 || a === 3) {
          lines.length = 0;
          saved.length = 0;
        } else if (!a) {
          row().length = Math.min(row().length, x);
          lines.length = y + 1;
        }
        break;
      case 'K':
        if (!a) row().length = Math.min(row().length, x);
        else if (a === 2) lines[y] = [];
        else if (a === 1) row().fill(' ', 0, x + 1);
        break;
      case 's':
        previous = [x, y];
        break;
      case 'u':
        [x, y] = previous;
        break;
    }
    x = Math.min(width - 1, Math.max(0, x));
    y = Math.min(height - 1, Math.max(0, y));
  }
  return {
    write(bytes) {
      for (const ch of decoder.decode(Uint8Array.from(bytes), { stream: true })) {
        if (ch === '\x1b') {
          seq = ch;
          continue;
        }
        if (seq) {
          if (seq.length === 1) {
            seq = ch === '[' ? seq + ch : '';
            continue;
          }
          if (ch >= '@' && ch <= '~') {
            csi(ch, seq.slice(2));
            seq = '';
          } else seq = seq.length < 40 ? seq + ch : '';
          continue;
        }
        if (ch === '\r') x = 0;
        else if (ch === '\n') {
          lf();
          x = 0;
        } else if (ch === '\b') x = Math.max(0, x - 1);
        else if (ch === '\t') x = Math.min(width, 8 * (1 + Math.floor(x / 8)));
        else if (ch >= ' ' && ch !== '\x7f') {
          if (x === width) {
            lf();
            x = 0;
          }
          while (row().length < x) row().push(' ');
          row()[x++] = ch;
        }
      }
    },
    text: () => [...saved, ...lines.map((line) => line?.join('') || '')].join('\n'),
  };
}
export function keyboard(event) {
  if (event.metaKey || event.altKey || event.isComposing) return '';
  if (event.ctrlKey)
    return /^[a-z]$/i.test(event.key) ? String.fromCharCode(event.key.toUpperCase().charCodeAt(0) - 64) : '';
  if ([...event.key].length === 1) return event.key;
  return (
    {
      Enter: '\r',
      Backspace: '\x08',
      Escape: '\x1b',
      ArrowUp: '\x1b[A',
      ArrowDown: '\x1b[B',
      ArrowRight: '\x1b[C',
      ArrowLeft: '\x1b[D',
      Home: '\x1b[H',
      End: '\x1b[F',
      Delete: '\x1b[3~',
    }[event.key] || ''
  );
}
