// Public, DOM-free bindings. Each instance has its own document, history,
// instruments and memory. The command surface never starts firmware.
export async function createEditor(factory) {
  factory ??= (await import('./editor.mjs')).default;
  const core = await factory();
  const text = (ptr) => core.UTF8ToString(ptr);
  const bytes = new TextEncoder();
  function send(data, call) {
    const ptr = core._malloc(data.length + 1);
    if (!ptr) throw Error('Editor memory limit reached.');
    try {
      core.HEAPU8.set(data, ptr);
      core.HEAPU8[ptr + data.length] = 0;
      return call(ptr);
    } finally {
      core._free(ptr);
    }
  }
  function apply(value, call, limit) {
    const json = typeof value === 'string' ? value : JSON.stringify(value);
    if (!json || json.includes('\0') || json.length > limit) throw Error('Invalid editor input.');
    const data = bytes.encode(json);
    if (data.length > limit) throw Error('Editor input is too large.');
    const failure = send(data, call);
    if (failure) throw Error(text(failure));
  }
  const catalog = JSON.parse(text(core._description()));
  const capacity = core._capacity();
  let active = false;
  function document() {
    if (!active) throw Error('Load a circuit first.');
    const raw = core._document_json();
    if (!raw) throw Error('Could not serialize circuit.');
    return JSON.parse(text(raw));
  }
  function copy(samples, index, ptr) {
    if (samples.length > capacity) throw Error('Sample limit exceeded.');
    const values = core.HEAPF64,
      start = ptr / 8;
    for (let i = 0; i < samples.length; i++) values[start + i] = samples[i][index] ?? NaN;
  }
  let previous, revision;
  return {
    catalog,
    capacity,
    document,
    load(doc) {
      apply(doc, core._load_document, 1048576);
      active = true;
      return document();
    },
    execute(command) {
      apply(command, core._apply_command, 8192);
      return {
        document: document(),
        id: text(core._changed_id()),
        effect: ['layout', 'toggle', 'circuit'][core._effect()],
      };
    },
    get canUndo() {
      return !!core._undo_size();
    },
    get canRedo() {
      return !!core._redo_size();
    },
    cursor(samples, t, version) {
      if (samples !== previous || version === undefined || revision !== version) {
        copy(samples, 0, core._clocks());
        previous = samples;
        revision = version;
      }
      return samples[core._seek_cycle(samples.length, t)];
    },
    advance: core._advance_time,
    measure(samples, index, vcc) {
      copy(samples, index, core._samples());
      const rises = core._measure(samples.length, vcc);
      return { min: core._low(), max: core._high(), rises };
    },
    terminal() {
      core._reset_terminal();
      return {
        write(input) {
          if (input.length > 65536) throw Error('Serial input exceeds 64 KiB.');
          send(input, (p) => core._receive_bytes(p, input.length));
        },
        text: () => text(core._screen_text()),
      };
    },
  };
}
