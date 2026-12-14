import assert from 'node:assert/strict';
import { test } from 'node:test';
import { existsSync, readFileSync, mkdtempSync, symlinkSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join, resolve } from 'node:path';
import { pathToFileURL } from 'node:url';
import { build } from 'esbuild';
const apiPath = resolve('build/web/api.mjs');
const api = existsSync(apiPath) ? await import(pathToFileURL(apiPath)) : null;
const read = (path) => JSON.parse(readFileSync(path, 'utf8'));
const request = read('examples/circuits/edit-request.json');
const schema = read('schemas/protosim-edit.schema.json');
test('the hosted schema and the stable ES module follow the selected build', async () => {
  assert.deepEqual(read('dist/site/schemas/protosim-edit/0.1'), schema);
  const hosted = resolve('dist/site/circuit-api.mjs');
  const enabled = existsSync('dist/site/play.html');
  assert.equal(existsSync(hosted), enabled);
  if (!enabled) return;
  const { applyEdits } = await import(pathToFileURL(hosted));
  const result = await applyEdits(request);
  assert.equal(result.circuit.components.L1.value, 680);
  assert.equal(result.circuit.components.L1.a, 'drive');
  assert.equal(result.changes.length, 3);
  assert.equal(request.circuit.components.L1, undefined);
});
test('batches are bounded, isolated, cancellable and report the failed command', { skip: !api }, async () => {
  const task = await api.createEditTask();
  const run = (commands) => task.run({ input: { ...request, commands } });
  const good = request.commands;
  assert.throws(() => task.run({ input: { ...request, $edit: 'future' } }), /version/);
  assert.throws(() => task.run({ input: { ...request, path: 'test' } }), /version/);
  assert.throws(() => run([]), /128/);
  assert.throws(() => run(Array(129).fill(good[0])), /128/);
  assert.throws(() => run([good[0], { op: 'move', id: 'L1', x: 1, y: 0, extra: true }]), /commands\[1\]/);
  assert.throws(() => run([{ op: 'undo' }]), /commands\[0\]/);
  assert.throws(() => run(['{"op":"undo"}']), /object/);
  assert.throws(() => run([{ op: 'add', kind: 'Ω'.repeat(4096) }]), /too large/);
  assert.throws(() => run([{ op: 'set', scope: 'board', key: 'vcc', value: -1 }]), /commands\[0\]/);
  const controller = new AbortController();
  controller.abort();
  assert.throws(() => task.run({ input: request }, controller.signal), { name: 'AbortError' });
  const result = run([...good, { op: 'undo' }]);
  assert.equal(result.circuit.components.L1.value, 470);
  assert.deepEqual(task.run({ input: request }), await api.applyEdits(request));
});
test('pinned JarenJS validation and Flow execute the published edit task', { skip: !api }, async () => {
  // Follow the same pinned source resolution as tests/test_circuit_schema.mjs.
  const temp = mkdtempSync(join(tmpdir(), 'protosim-flow-'));
  try {
    symlinkSync(resolve('libraries/jarenjs/packages'), join(temp, '@jarenjs'), 'junction');
    const outfile = join(temp, 'flow.mjs');
    await build({
      stdin: {
        contents:
          "export { JarenValidator } from '@jarenjs/validate'; export { circuitEditor } from './examples/circuits/edit-flow.mjs';",
        resolveDir: process.cwd(),
      },
      nodePaths: [temp],
      platform: 'node',
      bundle: true,
      outfile,
      format: 'esm',
    });
    const { JarenValidator, circuitEditor } = await import(pathToFileURL(outfile));
    const valid = new JarenValidator().compile(schema);
    assert.ok(valid(request));
    assert.ok(!valid({ ...request, commands: [{ op: 'save', path: '/tmp' }] }));
    assert.ok(!valid({ ...request, commands: [{ op: 'set', key: 'value', value: 1 }] }));
    const task = await api.createEditor();
    const [part, device] = schema.$defs.command.oneOf;
    assert.deepEqual(Object.keys(task.catalog.components), part.properties.kind.enum);
    assert.deepEqual(task.catalog.devices, device.properties.kind.enum);
    const flow = await circuitEditor(api);
    const result = await flow.run(request);
    assert.deepEqual(result, await api.applyEdits(request));
    assert.ok(new JarenValidator().compile(read('schemas/protosim-circuit.schema.json'))(result.circuit));
    await assert.rejects(flow.run({ ...request, commands: [{ op: 'undo' }] }));
  } finally {
    rmSync(temp, { recursive: true, force: true });
  }
});
