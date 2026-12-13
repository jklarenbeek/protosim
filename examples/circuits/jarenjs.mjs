// Optional host-side example. Only the JSON crosses into Protosim.
import { compileContract } from '@jarenjs/contract';
import { compileWorkflow } from '@jarenjs/flow';
import { setValueAtPointer } from '@jarenjs/forms';

export function circuitExchange(schema, roundTrip) {
  // Jaren Contract resolves local references against the contract's $defs.
  const { $schema, $id, $defs, ...Circuit } = schema;
  const ref = { $ref: '#/$defs/Circuit' };
  const contract = compileContract({
    $contract: '0.1',
    id: 'protosim',
    $defs: { ...$defs, Circuit },
    operations: { 'circuit.check': { kind: 'read', input: ref, output: ref } },
  });
  const op = contract.operations['circuit.check'];
  const workflow = compileWorkflow({
    $workflow: '0.2', revision: 'circuit-check/1', initial: 'check',
    states: {
      check: { work: { task: 'check', version: '1' }, then: 'done' },
      done: { final: true },
    },
  }, {
    tasks: {
      check: {
        version: '1',
        async run({ input }) {
          if (!op.input.validate(input).valid) throw new Error('Invalid circuit input');
          const result = await roundTrip(input);
          if (!op.output.validate(result).valid) throw new Error('Invalid circuit output');
          return result;
        },
      },
    },
  });

  // Example editor operation. Keep model parameters separate from the task
  // registry, file paths and choice of worker, all owned by the caller.
  return async function changeCapacitance(doc, farads, runId) {
    const input = setValueAtPointer(doc, '/components/C1/value', farads);
    const run = await workflow.run(input, { runId });
    return run.result;
  };
}
