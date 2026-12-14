import { test } from 'node:test';
import assert from 'node:assert/strict';
import { decode, timeline, levels, measure } from '../lab/trace.mjs';
import { family } from '../engine/session.mjs';

import { createEditor } from '../engine/api.mjs';
import { readFileSync, existsSync } from 'node:fs';
const path = new URL('../../build/web/editor.mjs', import.meta.url);
const editor = existsSync(path) ? await createEditor((await import(path)).default) : null;
const engineTest = (name, fn) => test(name, { skip: !editor }, fn);
engineTest('probes use cycle time, handle floating signals and preserve signed current', () => {
  const d = timeline(editor);
  d.append(
    decode(
      new TextEncoder().encode(
        '{"$trace":"0.2","hz":1000,"nets":["GND","out"],"amps":["R"]}\n[0,0,0,0]\n[2,0,5,-0.002]\n[90,0,null,null]\n[100,0,5,0.001]\n',
      ),
    ),
  );
  assert.equal(d.at(0.5)[0], 2);
  assert.equal(levels(d.header, d.at(0.5)).current('R'), -0.002);
  assert.equal(levels(d.header, d.at(0.9)).voltage('out'), null);
  assert.deepEqual(measure(d, 'out', 5), { min: 0, max: 5, rises: 1 });
});
engineTest('bounded history keeps raw UTF-8 bytes and the latest samples', () => {
  const d = timeline(editor);
  d.append(Array.from({ length: 17000 }, (_, i) => [i]));
  d.append([{ $tx: [1, 207] }, { $tx: [2, 128] }]);
  assert.equal(d.samples.length, 16384);
  assert.equal(d.at(1)[0], 16999);
  assert.equal(new TextDecoder().decode(Uint8Array.from(d.bytes)), 'π');
});
test('only known targets select execution modules', () => {
  assert.equal(family('attiny85'), 'avr');
  assert.equal(family('rp2350'), 'rp2');
  assert.throws(() => family('unknown'));
});

import { keyboard } from '../lab/terminal.mjs';
import { shareURL, fromLink, forLesson } from '../lab/files.mjs';
const feedback = () =>
  JSON.parse(readFileSync(new URL('../../examples/circuits/feedback.circuit.json', import.meta.url)));
engineTest('wire a lamp, reject a short, swap positions and travel through history', () => {
  const original = feedback();
  original.extensions = { kept: '温度' };
  editor.load(original);
  assert.equal(editor.catalog.$edit, '0.1');
  assert.throws(() => editor.execute({ $edit: '0.2', op: 'add', kind: 'lamp', x: 200, y: 200 }));
  assert.throws(() => editor.execute('{"op":"undo","op":"redo"}'));
  assert.equal(editor.canUndo, false);
  const { id, document: added } = editor.execute({ op: 'add', kind: 'lamp', x: 7, y: 2 });
  assert.equal(added.components[id].value, 470);
  const wired = editor.execute({ op: 'wire', id, port: 'a', from: 'PB1', terminal: 'a' }).document;
  assert.equal(wired.components[id].a, 'drive');
  for (const command of [
    { op: 'wire', id, port: 'b', from: 'PB1', terminal: 'a' },
    { op: 'set', id, key: 'a', value: 'bad net' },
    { op: 'set', scope: 'lesson', key: 'target', value: 'attiny85' },
    { op: 'remove', id: '__proto__' },
    { op: 'undo', extra: true },
    { op: 'move', id, x: 0.25, y: 2 },
    '{"op":"undo","op":"redo"}',
  ])
    assert.throws(() => editor.execute(command));
  assert.deepEqual(editor.document(), wired);
  const moved = editor.execute({ op: 'move', id, x: 1, y: 2 });
  assert.equal(moved.effect, 'layout');
  assert.equal(moved.document.components.PB1.x, 7);
  assert.deepEqual(editor.execute({ op: 'undo' }).document, wired);
  assert.deepEqual(editor.execute({ op: 'undo' }).document, added);
  assert.deepEqual(editor.execute({ op: 'redo' }).document, wired);
  assert.deepEqual(editor.execute({ op: 'redo' }).document, moved.document);
  editor.execute({ op: 'undo' });
  editor.execute({ op: 'remove', id });
  assert.equal(editor.canRedo, false);
  assert.deepEqual(editor.document(), original);
});
engineTest('bounded history evicts the oldest entry and preserves the document on failed load', () => {
  editor.load(feedback());
  for (let i = 0; i < editor.catalog.history + 3; ++i)
    editor.execute({ op: 'move', id: 'PB1', x: i + 10, y: 2 });
  assert.throws(() => editor.load('{}'));
  let n = 0;
  while (editor.canUndo) {
    editor.execute({ op: 'undo' });
    n++;
  }
  assert.equal(n, editor.catalog.history);
  assert.equal(editor.document().components.PB1.x, 12);
});
engineTest('incremental terminal decodes split UTF-8 and CSI without interpreting markup', () => {
  const s = editor.terminal(),
    bytes = new TextEncoder().encode('π\x1b[2;4H<x>');
  for (const byte of bytes) s.write([byte]);
  assert.equal(s.text(), 'π\n   <x>');
  s.write(new TextEncoder().encode('\x1b[2J\x1b[HReady\rGo\x1b[K'));
  assert.equal(s.text(), 'Go');
  assert.equal(keyboard({ key: 'ArrowUp' }), '\x1b[A');
  assert.equal(keyboard({ key: 'c', ctrlKey: true }), '\x03');
  assert.equal(keyboard({ key: 'Tab' }), '');
});
test('links preserve UTF-8 extensions, require the right chip and keep circuit data in the fragment', () => {
  const doc = feedback();
  doc.extensions = { extra: 'Δ #&<%>' };
  const url = new URL(shareURL('https://example.test/play.html?lesson=feedback#old', JSON.stringify(doc)));
  assert.equal(url.search, '?lesson=feedback');
  assert.deepEqual(forLesson(fromLink(url.hash), feedback()), doc);
  assert.throws(() => shareURL(url, 'a'.repeat(32768)));
  doc.lesson.target = 'rp2040';
  assert.throws(() => forLesson(JSON.stringify(doc), feedback()), /rp2040/);
  delete doc.lesson;
  assert.equal(forLesson(JSON.stringify(doc), feedback()).lesson.target, 'atmega328p');
});
const wasm = new URL('../../build/web/avr.mjs', import.meta.url);
test(
  'the desktop parser accepts each browser component and peripheral',
  { skip: !editor || !existsSync(wasm) },
  async () => {
    const factory = (await import(wasm)).default;
    const kinds = Object.keys(editor.catalog.components),
      devices = editor.catalog.devices;
    assert.equal(kinds.length, 28);
    assert.equal(devices.length, 6);
    for (const kind of [...kinds, ...devices]) {
      editor.load(feedback());
      const { document: doc } = editor.execute(
        kinds.includes(kind) ? { op: 'add', kind, x: 2, y: 3 } : { op: 'addDevice', kind },
      );
      const sim = await factory({ print() {} });
      sim.FS.writeFile('file.json', JSON.stringify(doc));
      assert.equal(sim.callMain(['--circuit-check', 'file.json']), 0, kind);
    }
  },
);
