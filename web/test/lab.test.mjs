import { test } from 'node:test';
import assert from 'node:assert/strict';
import { decode, timeline, levels, measure } from '../lab/trace.mjs';
import { family } from '../engine/session.mjs';

test('probes use cycle time, handle floating signals and preserve signed current', () => {
  const d = timeline();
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
test('bounded history keeps raw UTF-8 bytes and the latest samples', () => {
  const d = timeline();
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

import { addDevice, accessories, addPart, palette, attach, historyStack, move } from '../lab/editor.mjs';
import { terminal, keyboard } from '../lab/terminal.mjs';
import { shareURL, fromLink, forLesson } from '../lab/files.mjs';
import { readFileSync, existsSync } from 'node:fs';
const feedback = () =>
  JSON.parse(readFileSync(new URL('../../examples/circuits/feedback.circuit.json', import.meta.url)));
test('wire a lamp, swap its position and undo without changing the saved document', () => {
  const doc = feedback(),
    history = historyStack();
  const id = addPart(doc, 'lamp');
  history.remember(doc);
  attach(doc, id, 'a', 'drive');
  assert.throws(() => attach(doc, id, 'b', 'drive'));
  assert.throws(() => attach(doc, id, 'a', 'bad net'));
  const { x, y } = doc.components[id];
  move(doc, id, 1, 2);
  assert.equal(doc.components.PB1.x, x);
  assert.equal(doc.components.PB1.y, y);
  const undone = history.restore(doc);
  assert.equal(undone.components[id].a, 'net1');
  assert.equal(history.restore(undone, true).components[id].a, 'drive');
});
test('incremental terminal decodes split UTF-8 and CSI without interpreting markup', () => {
  const s = terminal(),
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
  { skip: !existsSync(wasm) },
  async () => {
    const factory = (await import(wasm)).default;
    const kinds = Object.keys(palette),
      devices = Object.keys(accessories);
    assert.equal(kinds.length, 28);
    assert.equal(devices.length, 6);
    for (const kind of [...kinds, ...devices]) {
      const doc = feedback();
      if (kinds.includes(kind)) addPart(doc, kind);
      else addDevice(doc, kind);
      const sim = await factory({ print() {} });
      sim.FS.writeFile('file.json', JSON.stringify(doc));
      assert.equal(sim.callMain(['--circuit-check', 'file.json']), 0, kind);
    }
  },
);
