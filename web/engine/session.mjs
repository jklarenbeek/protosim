// Host-neutral adapter. One Wasm instance has the same lifetime as one
// desktop worker. Keep the public circuit document and trace protocol intact.
const avr = new Set(['atmega328p', 'atmega2560', 'attiny85']);
export function family(target) {
  if (avr.has(target)) return 'avr';
  if (target === 'rp2040' || target === 'rp2350') return 'rp2';
  throw Error('Choose a supported AVR or RP2 target.');
}

export async function session(factory, doc, firmware, live = false) {
  const { target, hz, baud = 9600, ms = 16, soft, send } = doc.lesson;
  const core = family(target);
  const json = JSON.stringify(doc);
  if (json.length > 1048576 || !firmware.length || firmware.length > 4194304)
    throw Error('Check the circuit or firmware size.');
  if (!Number.isInteger(ms) || ms < 1 || ms > 60000) throw Error('Choose 1 to 60000 ms.');
  let events = [],
    room = 0;
  const queue = [],
    switches = new Map(),
    errors = [];
  const report = (line) => {
    if (errors.length < 8) errors.push(line.slice(0, 256));
  };
  const sim = await factory({
    printErr: report,
    print(line) {
      if (!line.startsWith('@')) return;
      const event = JSON.parse(line.slice(1));
      if (event.$sync) room = event.room || 0;
      else events.push(event);
      if (events.length > 32768) throw Error('Too many transitions. Increase tickUs.');
    },
    reply() {
      if (switches.size) {
        const [id, value] = switches.entries().next().value;
        switches.delete(id);
        return JSON.stringify({ switch: id, value });
      }
      return room && queue.length ? JSON.stringify({ rx: queue.splice(0, Math.min(48, room)) }) : '{}';
    },
  });
  const fs = sim.FS;
  fs.writeFile('lesson.elf', firmware);
  fs.writeFile('board.json', json);
  const args = [
    'lesson.elf',
    '--warp',
    '--circuit',
    'board.json',
    '--circuit-flow',
    '--circuit-trace',
    live ? '-' : 'trace',
  ];
  if (core === 'avr') args.push('-m', target, '-f', String(hz || 16000000));
  if (soft) args.push('--soft-uart', 'B0,B1,' + baud);
  if (live) args.push('--uart0-baud', String(baud), '--circuit-console');
  else {
    args.push('--uart0-out', 'uart', '--run-ms', String(ms));
    if (send) args.push('--circuit-replay');
  }
  const failure = () => Error(errors.join(' ') || 'Simulation failed. Check the wiring and target.');
  if (sim.callMain(args)) throw failure();
  return {
    input(bytes) {
      if (!live || queue.length + bytes.length > 4096) throw Error('Wait for the serial queue to drain.');
      queue.push(...bytes);
    },
    toggle(id, value) {
      if (live && Object.hasOwn(doc.components, id) && doc.components[id].kind === 'switch')
        switches.set(id, !!value);
    },
    // Negative means yield, zero means a clean stop. Native steps are never split.
    advance() {
      const code = sim._protosim_advance();
      if (code > 0) throw failure();
      const elapsed = sim._protosim_ms();
      if (live) {
        const batch = events;
        events = [];
        return { done: !code, elapsed, batch };
      }
      if (fs.stat('trace').size > 16777216)
        throw Error('Trace exceeds 16 MiB. Shorten the run or increase tickUs.');
      return code
        ? { elapsed }
        : { done: true, elapsed, trace: fs.readFile('trace'), uart: fs.readFile('uart') };
    },
  };
}
