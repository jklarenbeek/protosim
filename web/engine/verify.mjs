// Run the exact browser modules in Node before publishing the Pages artifact.
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { createHash } from 'node:crypto';
import { family, session } from './session.mjs';

const root = new URL('../../build/web/', import.meta.url);
const file = (path) => readFileSync(new URL(path, root));
const hash = (data) => createHash('sha256').update(data).digest('hex');
const refs = JSON.parse(file('reference.json'));
const entries = JSON.parse(file('catalog.json'));
assert.equal(entries.length, Object.keys(refs).length);
for (const { id, target, document, sha256 } of entries) {
  const factory = (await import(new URL(family(target) + '.mjs', root))).default;
  const raw = file('lessons/' + id + '.json');
  const firmware = file('lessons/' + id + '.elf');
  assert.equal(hash(raw), document);
  assert.equal(hash(firmware), sha256);
  const sim = await session(factory, JSON.parse(raw), firmware);
  let result;
  do {
    result = sim.advance();
  } while (!result.done);
  assert.equal(hash(result.uart), refs[id].uart, id + ' UART');
  assert.equal(hash(result.trace), refs[id].trace, id + ' trace');
  console.log('PASS', id, target);
}
console.log('Verified', entries.length, 'firmware, trace and UART pairs');
