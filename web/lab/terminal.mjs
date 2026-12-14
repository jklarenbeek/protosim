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
