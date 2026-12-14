// The host supplies the trusted editor module. Flow receives only JSON.
import { compileDag } from '@jarenjs/flow';

export async function circuitEditor(api) {
  const edit = await api.createEditTask();
  return compileDag(
    {
      $dag: '0.1',
      nodes: {
        request: { kind: 'input' },
        apply: { kind: 'task', run: 'protosim.edit', version: '0.1' },
        result: { kind: 'output' },
      },
      edges: [
        { from: 'request', to: 'apply' },
        { from: 'apply', to: 'result' },
      ],
    },
    { tasks: { 'protosim.edit': edit } },
  );
}
