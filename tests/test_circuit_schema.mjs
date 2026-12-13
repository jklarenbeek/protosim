// Exercise the pinned JarenJS packages without adding Node to the worker.
import { build } from 'esbuild';
import assert from 'node:assert/strict';
import { mkdtempSync, symlinkSync, readFileSync, readdirSync, rmSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { tmpdir } from 'node:os';

const tmp = mkdtempSync(join(tmpdir(), 'protosim-schema-'));
try {
  symlinkSync(resolve('libraries/jarenjs/packages'), join(tmp, '@jarenjs'), 'junction');
  const bundle = await build({
    stdin: {
      contents: "export {JarenValidator} from '@jarenjs/validate'; export {buildFormModel, setValueAtPointer} from '@jarenjs/forms'",
      resolveDir: process.cwd(),
    },
    nodePaths: [tmp], platform: 'node', bundle: true, write: false, format: 'esm'
  });
  const api = await import('data:text/javascript;base64,' + Buffer.from(bundle.outputFiles[0].contents).toString('base64'));
  const load = path => JSON.parse(readFileSync(path, 'utf8'));
  const schema = load('schemas/protosim-circuit.schema.json');
  const check = new api.JarenValidator().compile(schema);
  const fields = api.buildFormModel(schema).children;
  assert(fields.some(f => f.pointer === '/tickUs'));
  for (const file of readdirSync('examples/circuits').filter(name => name.endsWith('.circuit.json'))) {
    assert(check(load(join('examples/circuits', file))), file);
  }
  const doc = load('examples/circuits/feedback.circuit.json');
  assert(check(api.setValueAtPointer(doc, '/components/C1/value', 220e-9)));
  assert(!check(api.setValueAtPointer(doc, '/components/C1/value', -1)));
  assert(!check({ ...doc, $circuit: '9' }));
  console.log('PASS JarenJS schema, form controls and component JSON Pointer');
} finally {
  rmSync(tmp, {recursive: true, force: true});
}
