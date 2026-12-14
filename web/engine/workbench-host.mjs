// Lazy host for the unmodified desktop interactions. The page supplies
// the same editor instance and firmware that Learn uses.
import factory from './workbench.mjs';

// Bit values returned by flags() in workbench.c.
const PAUSED = 1,
  CONSOLE = 2,
  LIVE = 4,
  EDITING = 8,
  FROZEN = 16,
  RUNNING = 32,
  REPLAY = 64;

export async function createWorkbench({ editor, read, changed, save, report }) {
  const $ = (id) => document.getElementById(id);
  const canvas = $('desktop');
  const { width, height } = canvas;
  const context = canvas.getContext('2d', { alpha: false });
  const image = context.createImageData(width, height);
  const encode = new TextEncoder();
  const reduced = matchMedia('(prefers-reduced-motion: reduce)').matches;
  let active = false,
    job,
    timer,
    drawId,
    next,
    paused = false,
    pending = [],
    last = 0;
  let core,
    lastControls,
    progressError = false,
    acknowledged = false;
  const post = (msg) => {
    if (acknowledged) job?.postMessage(msg);
    else pending.push(msg);
  };
  function bytes(data, fn) {
    const p = core._malloc(data.length + 1);
    if (!p) throw Error('Workbench memory limit reached.');
    try {
      core.HEAPU8.set(data, p);
      core.HEAPU8[p + data.length] = 0;
      return fn(p, data.length);
    } finally {
      core._free(p);
    }
  }
  const string = (text, fn) => bytes(encode.encode(text), fn);
  function transaction(command) {
    try {
      const result = editor.execute(command);
      changed(result.document);
      if (!string(JSON.stringify(result.document), (p) => core._update_board(p, editor.canUndo)))
        throw Error('Could not refresh Workbench. Switch to Learn to continue.');
      if (result.effect === 'toggle' && job && core._flags() & LIVE)
        post({ switch: result.id, value: !!result.document.components[result.id].value });
      return ['layout', 'toggle', 'circuit'].indexOf(result.effect);
    } catch (error) {
      string(error.message, (p) => core._notice(p));
      return -1;
    }
  }
  function stopWorker() {
    clearTimeout(timer);
    cancelAnimationFrame(next);
    job?.terminate();
    job = null;
    pending = [];
    paused = false;
  }
  function failed(error) {
    core._finish(1);
    string(error.message, (p) => core._notice(p));
    progressError = true;
    report(error.message, true);
    wake();
  }
  function ingest(data) {
    wake();
    if (!bytes(data, core._receive)) throw Error('Unexpected circuit trace.');
  }
  // Slice long recordings on whole record boundaries. Live batches use
  // a single outstanding acknowledgement for background-tab backpressure.
  function replay(worker, data, offset = 0) {
    if (job !== worker) return;
    try {
      if (!paused) {
        let end = Math.min(data.length, offset + 262144);
        while (end < data.length && data[end - 1] !== 10) end++;
        ingest(data.subarray(offset, end));
        offset = end;
      }
      if (offset < data.length) next = requestAnimationFrame(() => replay(worker, data, offset));
      else core._finish(0);
    } catch (error) {
      failed(error);
    }
  }
  function launch(live) {
    stopWorker();
    acknowledged = false;
    progressError = false;
    report(live ? 'Connecting…' : 'Running…');
    canvas.dataset.state = 'running';
    canvas.dataset.samples = canvas.dataset.bytes = '0';
    $('wbScreen').textContent = '';
    wake();
    const { firmware, doc } = read();
    const worker = (job = new Worker(new URL('./worker.mjs', import.meta.url), { type: 'module' }));
    worker.onerror = (e) => {
      if (job === worker) failed(Error(e.message || 'Worker failed to load.'));
    };

    worker.onmessage = ({ data }) => {
      if (job !== worker) return;
      try {
        if (data.error) throw Error(data.error);
        if (data.batch) {
          if (!acknowledged) {
            acknowledged = true;
            for (const msg of pending) worker.postMessage(msg);
            pending = [];
          }
          if (data.batch.length)
            ingest(encode.encode(data.batch.map((row) => JSON.stringify(row)).join('\n')));
          if (data.done) {
            core._finish(0);
            wake();
          } else
            next = requestAnimationFrame(() => {
              if (worker === job && !paused) worker.postMessage({ next: true });
            });
        } else if (data.done) {
          clearTimeout(timer);
          replay(worker, data.trace);
        } else report('Running ' + doc.lesson.target + ' · ' + Math.floor(data.elapsed) + ' ms');
      } catch (error) {
        failed(error);
      }
    };
    worker.postMessage({ doc, firmware, live });
    if (!live) timer = setTimeout(() => failed(Error('Time limit reached. Try a shorter run.')), 90000);
    // Buffer keystrokes while the worker is still instantiating the MCU.
    core.sendKeys = (bytes) => {
      if (acknowledged) worker.postMessage({ bytes });
      else if (pending.reduce((n, msg) => n + (msg.bytes?.length || 0), 0) + bytes.length <= 4096)
        pending.push({ bytes });
      else string('Serial input queue full', (p) => core._notice(p));
    };
  }
  core = await factory({ launch, stopWorker, transaction, saveFile: save });
  const error = core._boot(width, height, reduced);
  if (error) throw Error(core.UTF8ToString(error));

  function controls() {
    const flags = core._flags();
    if (job && paused !== !!(flags & PAUSED)) {
      paused = !!(flags & PAUSED);
      if (flags & LIVE) cancelAnimationFrame(next);
      job.postMessage({ pause: paused });
    }
    const signature = [flags, editor.canUndo, editor.canRedo, core._scale(), core.HEAPU8.length].join();
    if (signature === lastControls) return;
    lastControls = signature;
    canvas.dataset.memory = String(core.HEAPU8.length);
    const consoleOpen = !!(flags & CONSOLE);
    $('wbTerminal').setAttribute('aria-pressed', String(consoleOpen));
    $('wbLink').hidden = !consoleOpen;
    $('wbLink').textContent = flags & LIVE ? 'Disconnect' : 'Connect';
    $('wbInput').hidden = !(flags & EDITING) && !(consoleOpen && flags & LIVE);
    $('wbText').placeholder = consoleOpen ? 'Send to UART' : 'Enter a value';
    $('wbText').setAttribute('aria-label', $('wbText').placeholder);
    $('wbUndo').disabled = !editor.canUndo || consoleOpen;
    $('wbRedo').disabled = !editor.canRedo || consoleOpen;
    canvas.dataset.zoom = String(core._scale());
    canvas.dataset.state =
      flags & RUNNING
        ? flags & PAUSED
          ? 'paused'
          : flags & LIVE
            ? 'live'
            : 'running'
        : flags & REPLAY
          ? 'complete'
          : 'idle';
  }
  // A paused or static view uses no animation loop. Input and worker
  // callbacks coalesce into the next frame, including after a hidden tab.
  function wake() {
    if (active && !drawId) drawId = requestAnimationFrame(paint);
  }
  function paint(time) {
    drawId = 0;
    if (!active) return;
    if (time - last >= 1000 / 40 || !last) {
      last = time;
      const p = core._paint();
      if (p === -1) {
        active = false;
        failed(Error('Workbench paint failed.'));
        return;
      }
      if (p) {
        image.data.set(core.HEAPU8.subarray(p, p + image.data.length));
        context.putImageData(image, 0, 0);
        const status = core.UTF8ToString(core._status_text());
        const count = core._retained(),
          serial = core._serial_bytes();
        canvas.dataset.samples = String(count);
        canvas.dataset.bytes = String(serial);
        if (core._flags() & CONSOLE) {
          const lines = core.UTF8ToString(core._console_text()).trimEnd();
          if ($('wbScreen').textContent !== lines) $('wbScreen').textContent = lines;
        }
        const text =
          status + ' · ' + count.toLocaleString() + ' samples · ' + serial.toLocaleString() + ' UART bytes';
        if ($('state').textContent !== text) report(text, progressError);
        controls();
      }
      const flags = core._flags();
      if (flags & REPLAY && !(flags & (CONSOLE | FROZEN))) wake();
    } else wake();
  }
  const key = (name, ctrl = false, shift = false) => string(name, (p) => core._key(p, ctrl, shift));
  const input = (text) => {
    if (text && !text.includes('\0')) string(text, (p) => core._input_text(p));
  };
  const aliases = {
    Enter: 'Return',
    ArrowUp: 'Up',
    ArrowDown: 'Down',
    ArrowLeft: 'Left',
    ArrowRight: 'Right',
    ' ': 'Space',
  };
  canvas.onkeydown = (e) => {
    if (e.isComposing || e.altKey || e.key === 'Tab') return;
    const ctrl = e.ctrlKey || e.metaKey;
    if (ctrl && e.key.toLowerCase() === 'v') return;
    if (
      e.key.length > 1 &&
      !aliases[e.key] &&
      !/^(Escape|Delete|Home|End|Backspace|PageUp|PageDown|F[23])$/.test(e.key)
    ) {
      if ([...e.key].length !== 1) return;
    }
    e.preventDefault();
    if (!ctrl && core._flags() & (CONSOLE | EDITING) && [...e.key].length === 1) input(e.key);
    else key(aliases[e.key] || e.key, ctrl, e.shiftKey);
    controls();
  };
  canvas.onpaste = (e) => {
    if (core._flags() & (CONSOLE | EDITING)) {
      e.preventDefault();
      input(e.clipboardData.getData('text/plain'));
    }
  };
  const position = (e) => {
    const rect = canvas.getBoundingClientRect();
    return {
      x: ((e.clientX - rect.left) * width) / rect.width,
      y: ((e.clientY - rect.top) * height) / rect.height,
    };
  };
  let drag,
    pan = false;
  for (const name of [
    'keydown',
    'paste',
    'pointerdown',
    'pointermove',
    'pointerup',
    'pointercancel',
    'lostpointercapture',
    'wheel',
  ]) {
    canvas.addEventListener(name, () => {
      if (name !== 'pointermove' || drag) wake();
    });
  }
  canvas.oncontextmenu = (e) => e.preventDefault();
  canvas.onpointerdown = (e) => {
    if (drag || !e.isPrimary) return;
    e.preventDefault();
    canvas.focus({ preventScroll: true });
    canvas.setPointerCapture(e.pointerId);
    drag = { ...position(e), id: e.pointerId };
    core._pointer(0, drag.x, drag.y, 0, 0, pan || e.button !== 0);
    controls();
  };
  canvas.onpointermove = (e) => {
    if (drag?.id !== e.pointerId) return;
    const p = position(e);
    core._pointer(2, p.x, p.y, p.x - drag.x, p.y - drag.y, 0);
    Object.assign(drag, p);
  };
  canvas.onpointerup =
    canvas.onpointercancel =
    canvas.onlostpointercapture =
      (e) => {
        if (drag?.id !== e.pointerId) return;
        core._pointer(e.type === 'pointerup' ? 1 : 4, drag.x, drag.y, 0, 0, 0);
        drag = null;
        controls();
      };
  canvas.addEventListener(
    'wheel',
    (e) => {
      if (e.ctrlKey || e.metaKey) return;
      e.preventDefault();
      const { x, y } = position(e);
      core._pointer(3, x, y, 0, -Math.sign(e.deltaY), 0);
      controls();
    },
    { passive: false },
  );
  const action = (id, fn) => {
    $(id).onclick = () => {
      fn();
      controls();
      wake();
      canvas.focus({ preventScroll: true });
    };
  };
  action('wbUndo', () => key('Z', true));
  action('wbRedo', () => key('Z', true, true));
  action('wbTerminal', () => key('F2'));
  action('wbLink', () => key('F3'));
  action('wbPan', () => $('wbPan').setAttribute('aria-pressed', String((pan = !pan))));
  action('wbPlus', () => core._pointer(3, width / 2, height / 2, 0, 1, 0));
  action('wbMinus', () => core._pointer(3, width / 2, height / 2, 0, -1, 0));
  action('wbFit', () => {
    const large = canvas.classList.toggle('large');
    $('wbFit').textContent = large ? 'Fit' : 'Actual size';
    canvas.style.touchAction = large ? 'pan-x pan-y' : 'none';
  });
  $('wbInput').onsubmit = (e) => {
    e.preventDefault();
    input($('wbText').value);
    key('Return');
    $('wbText').value = '';
    controls();
    wake();
  };
  function close() {
    active = false;
    cancelAnimationFrame(drawId);
    drawId = 0;
    stopWorker();
    core._unload();
    drag = null;
    $('wbText').value = '';
    $('wbScreen').textContent = '';
    lastControls = null;
  }
  return {
    close,
    open() {
      close();
      report('Starting Workbench…');
      canvas.dataset.state = 'starting';
      const error = string(JSON.stringify(read().doc), (p) => core._open_board(p, editor.canUndo));
      if (error) throw Error(core.UTF8ToString(error));
      active = true;
      last = 0;
      paint(performance.now());
    },
  };
}
