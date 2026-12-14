// Compare the bytes emitted by yyjson on both hosts after every edit.
// Include failures, undo depth pressure and a branch after undo.
import { createEditor } from './api.mjs';
import assert from 'node:assert/strict';
import { execFile } from 'node:child_process';
import { readFileSync, existsSync } from 'node:fs';
import { gzipSync } from 'node:zlib';
import { fileURLToPath } from 'node:url';
const root = new URL('../../build/web/', import.meta.url);
const file = (name) => fileURLToPath(new URL(name, root));
const editor = await createEditor((await import(new URL('editor.mjs', root))).default);
let count = 0;
async function replay(path, commands) {
  editor.load(readFileSync(path, 'utf8'));
  const input = commands.map((command) =>
    typeof command === 'string' ? command : JSON.stringify({ $edit: '0.1', ...command }),
  );
  const output = await new Promise((resolve, reject) => {
    const child = execFile(
      file('test-edits'),
      [path],
      { encoding: 'utf8', timeout: 8000, maxBuffer: 16777216 },
      (error, stdout) => (error ? reject(error) : resolve(stdout)),
    );
    child.stdin.end(input.join('\n') + '\n');
  });
  const lines = output.trimEnd().split(/\r?\n/);
  assert.equal(lines.length, input.length);
  for (const [i, command] of input.entries()) {
    let effect = -1;
    try {
      effect = ['layout', 'toggle', 'circuit'].indexOf(editor.execute(command).effect);
    } catch (err) {
      if (!(err instanceof Error) || err instanceof WebAssembly.RuntimeError) throw err;
    }
    const result = [+(effect !== -1), +editor.canUndo, +editor.canRedo, effect, editor.serialize()].join(' ');
    assert.equal(result, lines[i], path + ' step ' + (i + 1) + ' ' + command);
    count++;
  }
}
const entries = JSON.parse(readFileSync(file('catalog.json')));
for (const entry of entries) {
  const path = file('lessons/' + entry.id + '.json');
  const id = Object.keys(JSON.parse(readFileSync(path)).components)[0];
  await replay(path, [
    { op: 'set', scope: 'board', key: 'tickUs', value: 8 },
    { op: 'move', id, x: 27, y: 28 },
    { op: 'undo' },
    { op: 'set', scope: 'board', key: 'vcc', value: -1 },
    { op: 'redo' },
    { op: 'undo' },
    { op: 'set', scope: 'lesson', key: 'ms', value: 16 },
    { op: 'redo' },
    { op: 'remove', id: 'missing' },
  ]);
}
const feedback = file('lessons/feedback.json');
await replay(feedback, [
  { op: 'add', kind: 'lamp', id: 'L1', x: 10, y: 2 },
  { op: 'wire', id: 'L1', port: 'a', from: 'PB1', terminal: 'a' },
  { op: 'wire', id: 'L1', port: 'b', from: 'L1', terminal: 'a' },
  { op: 'addDevice', kind: 'sd-spi', id: 'card' },
  { op: 'set', scope: 'device', id: 'card', key: 'text', value: '温度 21 °C\n' },
  { op: 'remove', scope: 'device', id: 'card' },
  { op: 'undo' },
  { op: 'redo' },
  '{"op":"move","id":"C1","x":1,"x":3,"y":1}',
  ...Array.from({ length: editor.catalog.history + 3 }, (_, x) => ({ op: 'move', x, id: 'L1', y: 42 })),
  ...Array.from({ length: editor.catalog.history + 1 }, () => ({ op: 'undo' })),
  { op: 'redo' },
  { op: 'remove', id: 'L1' },
  { op: 'redo' },
]);
console.log(count, 'matching native and WebAssembly command results on', entries.length, 'lessons');
for (const [name, max] of Object.entries({ editor: 100000, workbench: 2100000 })) {
  const path = file(name + '.wasm');
  if (name === 'workbench' && !existsSync(path)) continue;
  const bytes = readFileSync(path);
  const zipped = gzipSync(bytes, { level: 9 }).length;
  console.log(name, bytes.length, 'bytes,', zipped, 'gzip');
  assert.ok(zipped <= max, name + ' exceeded compressed size budget ' + max);
}
