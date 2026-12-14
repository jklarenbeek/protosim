# Circuit editing API

Use the editor in a browser, a Node.js program or an agent workflow.
The same C transactions drive [Learn and Workbench](circuit-lessons.md#learn-and-workbench).
Editing needs no graphics, firmware or hardware.

## Try a batch

Run this as an ES module in a browser. It wires a lamp to a simulated
output, sets its resistance and prints the new circuit. The original
object remains available for comparison.

```js
import { applyEdits } from 'https://jklarenbeek.github.io/protosim/circuit-api.mjs';

const request = {
  $edit: '0.1',
  circuit: {
    $circuit: '0.1', vcc: 5,
    components: { PB1: { kind: 'output', pin: 'B1', a: 'drive', x: 1, y: 2 } }
  },
  commands: [
    { op: 'add', kind: 'lamp', id: 'L1', x: 4, y: 2 },
    { op: 'wire', id: 'L1', port: 'a', from: 'PB1', terminal: 'a' },
    { op: 'set', id: 'L1', key: 'value', value: 680 }
  ]
};
const { circuit, changes } = await applyEdits(request);
console.log(circuit.components.L1, changes);
```

[Download the request](../examples/circuits/edit-request.json) or
[inspect the edit schema](https://jklarenbeek.github.io/protosim/schemas/protosim-edit/0.1).
The [circuit schema](https://jklarenbeek.github.io/protosim/schemas/protosim-circuit/0.1)
describes the nested circuit. The C parser checks the starting document
and every intermediate result. A failed operation rejects the whole batch
and reports its zero-based position, for example `commands[1]`.
A successful response contains the new circuit and an ordered array of
`{ id, effect }` records. The id can be empty for an operation without a
selected part. Effects are `layout`, `toggle` or `circuit`.

Each request carries 1 to 128 commands. Every circuit must fit in 1 MiB
and each command in 8,192 UTF-8 bytes. The engine checks these limits on
serialized data. Supply a signal as `applyEdits(request, { signal })` to
cancel before starting or at a command boundary. Use SI units.

| Operation | Required arguments | Result |
| --- | --- | --- |
| `add` | `kind`, `x`, `y` | Add a component at integer grid coordinates. An optional `id` fixes the name. |
| `addDevice` | `kind` | Add a peripheral with an optional `id`. |
| `wire` | `id`, `port`, `from`, `terminal` | Connect the destination port to the source terminal’s net. Other terminals keep their connections. |
| `move` | `id`, `x`, `y` | Move or exchange positions with the occupant. |
| `set` | `key`, `value`, plus `id` for a part or device | Use scope `component` (default), `device`, `board` or `lesson`. |
| `remove` | `id` | Remove a component. Use `scope: 'device'` to remove a peripheral. |
| `undo`, `redo` | None | Travel within the current editor or batch. |

## Keep an editor open

Use `await createEditor()` from the same module. Inspect
`editor.catalog.components` for terminal names and initial values, and
`editor.catalog.devices` for peripheral kinds. Call `editor.load(circuit)`,
then `editor.execute(command)`. Each success returns
`{ document, id, effect }`. Use `editor.document()` for a fresh object or
`editor.serialize()` for the C writer’s JSON. Pass raw JSON text to
`load` when duplicate-key detection matters. A successful load clears
history. A failed load or edit preserves both the document and its history.

`editor.canUndo` and `editor.canRedo` expose availability. The default
limit is 32 snapshots. Override `CS_HISTORY` at build time consistently
for each editor. The `$edit` version belongs on the batch. Individual
commands inherit version 0.1 and can also declare it explicitly.

## Node.js, JarenJS Flow and MCP

With Emscripten 7.0.5 on PATH, run the following in the repository root.
It builds just the headless editor and applies the example.

```sh
make -f web/engine/Makefile web-editor
node --input-type=module <<'JS'
import { readFileSync } from 'node:fs';
import { applyEdits } from './build/web/api.mjs';
const request = JSON.parse(readFileSync('examples/circuits/edit-request.json'));
console.log(JSON.stringify((await applyEdits(request)).circuit));
JS
```

For repeated batches, create one task with `await createEditTask()`.
The task implements `run({ input }, signal)`. It reuses its module and
starts each request with fresh history. The [JarenJS Flow example](../examples/circuits/edit-flow.mjs)
registers it as `protosim.edit` version `0.1` in a compiled DAG.
The [Forms and Contract example](../examples/circuits/jarenjs.mjs) can
check the resulting document against the native simulator.

To enable the **edit_circuit** tool, build the
[MCP server](../README.md#mcp-and-linux-packages) and point it to your
trusted local editor module. Leave the environment variable unset for
the default three-tool server.

```sh
PROTOSIM_CIRCUIT_API="$PWD/build/web/api.mjs" node mcp-server/build/index.js
```

Send the same request as the tool arguments. A caller such as TangleAI
can propose commands. The host chooses the module, validates the result
and decides whether to persist it or start a simulation. The editing tool
accepts circuit data only. It never writes a file or starts a worker.
Check MCU pin and controller support with the intended firmware before
using a result on hardware.
