// Exercise the pinned JarenJS packages without adding Node to the worker.
import { build } from 'esbuild';
import assert from 'node:assert/strict';
import { mkdtempSync, symlinkSync, readFileSync, writeFileSync, readdirSync, rmSync } from 'node:fs';
import { execFile } from 'node:child_process';
import { promisify } from 'node:util';
import { pathToFileURL } from 'node:url';
import { join, resolve } from 'node:path';
import { tmpdir } from 'node:os';

const tmp = mkdtempSync(join(tmpdir(), 'protosim-schema-'));
try {
  symlinkSync(resolve('libraries/jarenjs/packages'), join(tmp, '@jarenjs'), 'junction');
  const outfile = join(tmp, 'integration.mjs');
  await build({
    stdin: {
      contents: `
        export {JarenValidator} from '@jarenjs/validate';
        export {buildFormModel, setValueAtPointer} from '@jarenjs/forms';
        export {circuitExchange} from './examples/circuits/jarenjs.mjs';
      `,
      resolveDir: process.cwd(),
    },
    nodePaths: [tmp], platform: 'node', bundle: true, outfile, format: 'esm'
  });
  const api = await import(pathToFileURL(outfile));
  const load = path => JSON.parse(readFileSync(path, 'utf8'));
  const schema = load('schemas/protosim-circuit.schema.json');
  const check = new api.JarenValidator().compile(schema);
  const fields = api.buildFormModel(schema).children;
  assert(fields.some(f => f.pointer === '/tickUs'));
  let count = 0;
  function verifyLessons(dir) {
    for (const entry of readdirSync(dir, {withFileTypes: true})) {
      const file = join(dir, entry.name);
      if (entry.isDirectory() && entry.name !== 'out') verifyLessons(file);
      if (entry.name.endsWith('.circuit.json')) {
        assert(check(load(file)), file);
        count++;
      }
    }
  }
  verifyLessons('examples');
  verifyLessons('libraries/protoduino/examples');
  console.log('PASS', count, 'circuit documents from both repositories');
  const doc = load('examples/circuits/feedback.circuit.json');
  for (const component of [
    {kind:"rgbw", a:"GND", red:"A", green:"B", blue:"C"},
    {kind:"npn", a:"A", b:"B"},
    {kind:"schmitt", a:"A", b:"B"},
    {kind:"schmitt", a:"A", b:"B", control:"C", value:0},
    {kind:"led", a:"A", control:"B"},
    {kind:"diode", a:"A", b:"B", red:"C"},
    {kind:"ws2812b", a:"A", order:"grbw"},
    {kind:"sk6812-rgbw",a:"A",count:0},
    {kind:"ws2812b",a:"A",count:289},
    {kind:"ws2812b",a:"A",timing:"neopixel"},
    {kind:"sk6812-rgbw",a:"A",timing:"invalid"},
    {kind:"led",a:"A",count:1},
  ]) assert(!check({...doc,components:{Test: component}}), component.kind);
  assert(!check({...doc,devices:{Sky:{kind:"ssd1306",address:72,port:0}}}));
  for (const Card of [
    {kind:"sd-spi",port:0},
    {kind:"sd-spi",port:1,cs:"GP28",inserted:1},
    {kind:"sd-spi",port:0,cs:"D4",text:"x".repeat(129)},
    {kind:"spi-loopback",port:0,readOnly:true},
  ]) assert(!check({...doc,devices:{Card}}));
  const adjusted = api.setValueAtPointer(doc, '/components/C1/value', 220e-9);
  assert(check(adjusted));
  assert.deepEqual(adjusted.components, load('examples/circuits/jarenjs.circuit.json').components);
  assert(!check(api.setValueAtPointer(doc, '/components/C1/value', -1)));
  assert(!check({ ...doc, $circuit: '9' }));
  console.log('PASS JarenJS schema, form controls and component JSON Pointer');
  if (process.argv[2]) {
    const file = join(tmp, 'form input.json');
    let calls = 0;
    const execute = promisify(execFile);
    const adjust = api.circuitExchange(schema, async input => {
      calls++;
      writeFileSync(file, JSON.stringify(input));
      await execute(process.argv[2], ['--circuit-check', file, '--save', file]);
      return load(file);
    });
    doc.extensions = { 'example.integration': { label: '回路', revision: 1 } };
    const saved = await adjust(doc, 220e-9, 'edit-1');
    assert.deepEqual(JSON.parse(JSON.stringify(saved)), api.setValueAtPointer(doc, '/components/C1/value', 220e-9));
    assert.equal(doc.components.C1.value, 100e-9);
    await assert.rejects(adjust(doc, -1, 'reject'), /Invalid circuit input/);
    assert.equal(calls, 1);
    const corrupt = api.circuitExchange(schema, () => ({}));
    await assert.rejects(corrupt(doc, 220e-9, 'invalid-result'), /Invalid circuit output/);
    console.log('PASS JarenJS Forms, Flow, Contract and native circuit round trip');
  }
} finally {
  rmSync(tmp, {recursive: true, force: true});
}
