import { family, session } from './session.mjs';

let engine, live, paused, pending;
function fail(error) {
  postMessage({ error: error.message || String(error) });
  self.close();
}
function advance() {
  pending = false;
  if (!engine || paused) return;
  try {
    const start = performance.now();
    let result;
    do {
      result = engine.advance();
    } while (!result.done && !live && performance.now() - start < 35);
    const transfer = result.trace ? [result.trace.buffer, result.uart.buffer] : [];
    postMessage(result, transfer);
    if (result.done) self.close();
    else if (!live) schedule();
    // Live batches wait for acknowledgement. Background tabs cannot
    // accumulate trace data while painting is suspended.
  } catch (error) {
    fail(error);
  }
}
function schedule() {
  if (!pending) {
    pending = true;
    setTimeout(advance, 0);
  }
}
self.onmessage = async ({ data }) => {
  try {
    if (data.doc) {
      live = !!data.live;
      const core = family(data.doc.lesson.target);
      const factory = (await import('./' + core + '.mjs')).default;
      engine = await session(factory, data.doc, data.firmware, live);
      schedule();
    } else if (data.bytes) engine.input(data.bytes);
    else if (data.switch) engine.toggle(data.switch, data.value);
    else if (data.pause !== undefined) {
      paused = data.pause;
      if (!paused) schedule();
    } else if (data.next) schedule();
  } catch (error) {
    fail(error);
  }
};
