// Files, links and browser saves carry the desktop document, never a
// firmware path, an executable, or a request to compile someone else's code.
const limit = 1048576;
const maxLink = 32768;
export function shareURL(page, raw) {
  const url = new URL(page);
  url.hash = 'c=' + encodeURIComponent(raw);
  if (url.href.length > maxLink)
    throw Error('This link would exceed 32 KiB. Download the circuit file instead.');
  return url.href;
}
export function fromLink(hash) {
  if (!hash.startsWith('#c=')) return null;
  if (hash.length > maxLink) throw Error('The circuit link is too large.');
  return decodeURIComponent(hash.slice(3));
}
export function forLesson(raw, original) {
  const doc = JSON.parse(raw);
  if (doc.lesson && doc.lesson.target !== original.lesson.target)
    throw Error('Open a lesson for ' + doc.lesson.target + ' to use this circuit.');
  doc.lesson ??= structuredClone(original.lesson);
  return doc;
}

export function download(name, data, type) {
  const anchor = document.createElement('a');
  const url = URL.createObjectURL(new Blob([data], { type }));
  anchor.download = name;
  anchor.href = url;
  anchor.click();
  setTimeout(() => URL.revokeObjectURL(url), 60000);
}

function check(directory, raw) {
  return new Promise((resolve, reject) => {
    if (!raw || new TextEncoder().encode(raw).length > limit)
      throw Error('Choose a circuit file of up to 1 MiB.');
    const worker = new Worker(directory + 'worker.mjs', { type: 'module' });
    const finish = (err) => {
      clearTimeout(timer);
      worker.terminate();
      if (err) reject(Error(err));
      else resolve();
    };
    const timer = setTimeout(() => finish('Circuit check timed out.'), 20000);
    worker.onerror = () => finish('Could not load the circuit checker.');
    worker.onmessage = ({ data }) => finish(data.error);
    worker.postMessage({ check: raw });
  });
}
export async function files({ item, original, directory, get, open }) {
  const $ = (id) => document.getElementById(id);
  const message = (text) => {
    $('fileStatus').textContent = text;
  };
  const key = 'protosim.circuit.0.1.' + item.id;
  const actions = $('fileActions');
  async function perform(task) {
    actions.disabled = true;
    $('link').hidden = true;
    message('Checking circuit…');
    try {
      await task();
      return true;
    } catch (e) {
      message(e.message);
      $('files').open = true;
      return false;
    } finally {
      actions.disabled = false;
    }
  }
  async function load(raw) {
    await check(directory, raw);
    open(forLesson(raw, original));
    message('Circuit loaded with this lesson’s firmware.');
  }
  $('open').onclick = () => $('file').click();
  $('file').onchange = () =>
    perform(async () => {
      const [file] = $('file').files;
      $('file').value = '';
      if (!file || file.size > limit) throw Error('Choose a circuit file of up to 1 MiB.');
      await load(new TextDecoder('utf-8', { fatal: true }).decode(await file.arrayBuffer()));
    });
  $('restore').onclick = () =>
    perform(async () => {
      const raw = localStorage.getItem(key);
      if (!raw) throw Error('No circuit saved for this lesson in this browser.');
      await load(raw);
    });
  for (const action of ['download', 'save', 'share'])
    $(action).onclick = () =>
      perform(async () => {
        const raw = JSON.stringify(get());
        await check(directory, raw);
        if (action === 'download') {
          download(item.id + '.circuit.json', raw, 'application/json');
          message('Circuit JSON ready for the desktop editor.');
        } else if (action === 'save') {
          localStorage.setItem(key, raw);
          message('Saved for this lesson in this browser.');
        } else {
          const url = shareURL(location.href, raw);
          $('link').hidden = false;
          $('link').value = url;
          try {
            await navigator.clipboard.writeText(url);
            message('Link copied. Anyone with the link can read the entire circuit.');
          } catch {
            $('link').select();
            message('Copy this link to share the entire circuit.');
          }
        }
      });
  window.addEventListener('hashchange', () => {
    if (location.hash.startsWith('#c=')) perform(() => load(fromLink(location.hash)));
  });
  if (location.hash.startsWith('#c=')) return perform(() => load(fromLink(location.hash)));
  return false;
}
