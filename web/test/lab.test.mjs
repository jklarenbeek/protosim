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
