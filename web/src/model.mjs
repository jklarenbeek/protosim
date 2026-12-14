export const repo = 'https://github.com/jklarenbeek/protosim';
export const protoduino = 'https://github.com/jklarenbeek/protoduino';
export const targets = {
  avr: { name: 'AVR', chip: 'ATmega328P', clock: '16 MHz', engine: 'simavr', file: '.elf / .hex', pin: 'PB5', note: 'ATmega & ATtiny · native on Linux, macOS and Windows' },
  rp2040: { name: 'RP2040', chip: 'RP2040', clock: '125 MHz', engine: 'Bramble', file: '.elf / .uf2', pin: 'GP25', note: 'Arm Cortex-M0+ · two cores · Linux, macOS and Windows' },
  rp2350: { name: 'RP2350', chip: 'RP2350', clock: '150 MHz', engine: 'Bramble', file: '.elf / .uf2', pin: 'GP25', note: 'Experimental Arm support · two cores · Linux, macOS and Windows' },
};
export const recipes = {
  profile: { label: 'Profile & cover', targets: ['avr'], description: 'Find hot functions, follow calls and inspect executed flash words. Use an ELF with symbols; the reports have documented limits around interrupts, resets and large flash.', flags: ['--profile', '--callgraph', '--coverage', '--profile-out report.txt'] },
  debug: { label: 'Inspect a function', targets: ['avr'], description: 'Log each visit to main and dump the AVR registers. The -b flag is an observation point; use -d with avr-gdb for interactive stopping and stepping.', flags: ['-b main', '--dump-regs'] },
  serial: { label: 'Capture serial', targets: ['avr', 'rp2040', 'rp2350'], description: 'Send a literal string to UART0 and save the firmware’s response. Configure your firmware to receive it; input is text, not a binary transfer.', flags: ['--uart0-in "hello"', '--uart0-out uart.txt'] },
  pins: { label: 'Watch a pin', targets: ['avr', 'rp2040', 'rp2350'], description: 'Observe an output pin and its duty cycle over simulated time. RP2 traces cover SIO and free-running PWM outputs. Use --warp to skip idle time on both Arm chips.', flags: [] },
  pwm: { label: 'Measure PWM', targets: ['rp2040', 'rp2350'], description: 'Use pwm_probe.elf to compare two outputs on slice 5. Expect a 1 ms period with GP10 high for 25% and GP11 high for 75%.', flags: ['--pin-log GP10', '--pin-log GP11', '--pin-duty GP10:2', '--pin-duty GP11:2', '--warp', '--run-ms 12', '--uart0-out pwm.txt'] },
  multicore: { label: 'Explore two cores', targets: ['rp2040', 'rp2350'], description: 'Give core 0 three steps for each step on core 1. Repeat with other ratios to explore interleavings. Simultaneous execution still needs a board test.', flags: ['--core-skew 3:1', '--warp', '--run-ms 1000', '--uart0-out uart.txt'] },
};
export const availableRecipes = target => Object.entries(recipes).filter(([, recipe]) => recipe.targets.includes(target));
export function selectTarget(state, target) {
  if (!targets[target]) return state;
  return { ...state, target, recipe: recipes[state.recipe]?.targets.includes(target) ? state.recipe : 'serial', copied: '' };
}
export function commandFor(target, recipe) {
  if (!targets[target] || !recipes[recipe]?.targets.includes(target)) throw new Error('Unsupported target and recipe combination');
  let flags = recipes[recipe].flags;
  let maxSteps = 1000000;
  if (recipe === 'pwm') maxSteps = 2000000;
  if (recipe === 'pins') {
    const pin = target === 'avr' ? 'B5' : 'GP25';
    const pico2 = target === 'rp2350';
    flags = [`--pin-log ${pin}`, `--pin-duty ${pin}:${pico2 ? 100 : 1000}`, '--warp', `--run-ms ${pico2 ? 125 : 3000}`];
  }
  return [`bin/protosim firmware.elf --target ${target}`, ...flags, `--max-steps ${maxSteps}`].join(' \\\n  ');
}
export const setups = {
  linux: { label: 'Linux', shell: 'BASH', note: 'Requires GCC, make, Git, Python 3 and the libelf and zlib development headers. Add avr-gcc and avr-libc to compile AVR firmware. The onboarding guide covers Ubuntu and Fedora.', command: 'git clone https://github.com/jklarenbeek/protosim.git\ncd protosim\ngit submodule update --init libraries/simavr libraries/bramble libraries/protoduino\nnpm run setup\nnpm run build', guide: 'onboarding.html' },
  macos: { label: 'macOS', shell: 'SHELL', note: 'Install the C build tools, make, Git, Python 3, libelf and the AVR toolchain. The build includes Bramble when its submodule is present.', command: 'git clone https://github.com/jklarenbeek/protosim.git\ncd protosim\ngit submodule update --init libraries/simavr libraries/bramble libraries/protoduino\nnpm run setup\nnpm run build', guide: 'guide.html' },
  windows: {
    label: 'Windows', shell: 'POWERSHELL', guide: 'windows.html',
    note: 'Use PowerShell 7 and Git. Install the MSYS2 packages in the guide for your PC, UCRT64 on x64 or CLANGARM64 on Arm64. Set MSYS2_ROOT if you installed elsewhere.',
    command: String.raw`git clone https://github.com/jklarenbeek/protosim.git
cd protosim
git submodule update --init libraries/simavr libraries/bramble
$env:MSYS2_ROOT ??= 'C:\Tools\msys64'
if ([Runtime.InteropServices.RuntimeInformation]::OSArchitecture -eq 'Arm64') {
  $tools, $cc = 'clangarm64', 'clang'
} else {
  $tools, $cc = 'ucrt64', 'gcc'
}
$env:Path = "$env:MSYS2_ROOT\$tools\bin;$env:Path"
.\scripts\build-simavr-win.bat $tools
if ($LASTEXITCODE) { throw 'simavr build failed' }
mingw32-make BRAMBLE=1 CC=$cc
if ($LASTEXITCODE) { throw 'Protosim build failed' }
.\bin\protosim.exe --version`,
  },
};
export const circuitReplays = {
  marquee: {
    label: 'RGBW strip', poster: 'marquee', lesson: './circuit-components.html#sd-cards-and-rgbw-strips',
    caption: 'An Uno reads a color palette from an SD card and lights 144 LEDs.',
  },
  cartographer: {
    label: 'Mapping car', poster: 'cartographer', lesson: './circuit-labs.html#start-with-the-missing-step',
    caption: 'The car corrects a missed wheel step as it draws a map on the OLED.',
  },
  replay: {
    label: 'Oscillator', poster: 'editor', lesson: './circuits.html#run-the-feedback-oscillator',
    caption: 'Current reverses as a capacitor charges and discharges.',
  },
};
export const initialState = { replay: 'marquee', target: 'avr', recipe: 'profile', os: 'linux', example: 'profile', query: '', category: 'All', menu: false, paused: false, copied: '' };
export const examples = {
  profile: { label: 'Profiling', title: 'Find the work behind the wait.', description: 'The demo spends most of its cycles in uart_tx. The report makes the cost of serial output visible alongside the compute function.', command: 'bin/protosim examples/demo/demo.elf --profile --max-steps 1000000', caption: 'Excerpt from the README’s recorded AVR demo. Sample results, not a live browser simulation.', lines: ['[PROF] Flat performance profile', 'Function       Self cycles    Calls', 'uart_tx          1,645,845       92', 'compute             16,330       71', 'main                 1,002        1', 'uart_send              248        1', 'uart_init               15        1', '', 'Simulated time: 103.987 ms @ 16 MHz'], bars: [['uart_tx', '98.92%', 98.92], ['compute', '0.98%', 0.98], ['main', '0.06%', 0.06]] },
  coverage: { label: 'Coverage', title: 'Know which code you reached.', description: 'A never-reached function is a useful question. Is it dead code, or does the scenario need more input or a larger step budget?', command: 'bin/protosim examples/demo/demo.elf --coverage --max-steps 1000000', caption: 'Per-function excerpt from the README’s AVR demo. Coverage is executed flash words, not source-line coverage.', lines: ['[COV] Code coverage report', 'Function             Words   Hit    Coverage', 'uart_init               12     8       66.7%', 'uart_tx                  7     5       71.4%', 'uart_send               12    11       91.7%', 'compute                 13    13      100.0%', 'unused_handler           4     0        0.0%', '', 'unused_handler: NEVER REACHED'], bars: [['compute', '100%', 100], ['uart_send', '91.7%', 91.7], ['unused_handler', '0%', 0]] },
  trace: { label: 'Trace', title: 'Put behavior on a timeline.', description: 'Inspect the program counter at a cycle interval, then add a named breakpoint or memory watch to investigate the part that interests you.', command: 'bin/protosim examples/demo/demo.elf -t 200000 --max-steps 700000', caption: 'Trace excerpt from the README. Intervals land at instruction boundaries; the reported cycle may pass the requested interval.', lines: ['[DBG] Periodic execution trace', '', 'TRACE PC=0x00b4  cycle=200000', 'TRACE PC=0x00ae  cycle=400001', 'TRACE PC=0x00b2  cycle=600002', 'TRACE PC=0x00b4  cycle=800002', '', 'Every observation has a cycle count.'], bars: null },
};
export const flags = [
  ['--version', '', 'Execution', 'Shared', 'Show the simulator version and backend revisions without loading firmware.'],
  ['--target', 'avr | rp2040 | rp2350', 'Execution', 'Shared', 'Choose the target explicitly. Otherwise the firmware format selects a backend.'],
  ['-m / -f', 'mcu / Hz', 'Execution', 'Shared', 'Select a chip and clock. Defaults: ATmega328P at 16 MHz; RP2040 at 125 MHz; RP2350 at 150 MHz.'],
  ['--max-steps', 'n', 'Execution', 'Shared', 'Bound the run by loop steps. Give unattended runs a finite budget.'],
  ['--run-ms', 'ms', 'Execution', 'Shared', 'Stop after the requested simulated time.'],
  ['--warp', '', 'Execution', 'Shared', 'Skip idle simulated time; also removes simavr’s polled-UART host sleep.'],
  ['--core-skew', 'n:m', 'Execution', 'RP', 'Give core 0 and core 1 different numbers of steps per turn on RP2040 or RP2350.'],
  ['-v', '', 'Execution', 'AVR', 'Show verbose simavr peripheral output.'],
  ['-b', 'symbol | 0xaddr', 'Debugging', 'AVR', 'Log each visit to a named function or address. Repeatable; supports wildcard symbol matching.'],
  ['-w', 'addr:size:name', 'Debugging', 'AVR', 'Read an SRAM watch at each observation point. Sizes: 1, 2 or 4 bytes.'],
  ['--dump-regs', '', 'Debugging', 'AVR', 'Dump registers, stack pointer and status at an observation point.'],
  ['--dump-sram', 'addr:len', 'Debugging', 'AVR', 'Print a hex and ASCII memory dump. Use a valid range for your MCU.'],
  ['-t / -s', 'cycles / no argument', 'Debugging', 'AVR', 'Print periodic cycle traces (-t), or the PC after every step (-s).'],
  ['-d', '', 'Debugging', 'AVR', 'Start the loopback GDB server on port 1234 for avr-gdb.'],
  ['--gdb-port', '0–65535', 'Debugging', 'AVR', 'Choose the loopback debugger port. Use 0 for an available port and connect to the printed address.'],
  ['--profile', '', 'Profiling', 'AVR · ELF', 'Report self cycles and call counts. Also enables call-graph tracking.'],
  ['--callgraph', '', 'Profiling', 'AVR · ELF', 'Show call edges, cycle costs and a hot path. Also enables profiling.'],
  ['--coverage', '', 'Profiling', 'AVR · ELF', 'Report executed flash words per function; requires symbols for names.'],
  ['--profile-out', 'file', 'Profiling', 'AVR · ELF', 'Write profiling reports to a file.'],
  ['--uart0-in', 'text', 'I/O', 'Shared', 'Replay literal text into UART0 RX.'],
  ['--uart0-in-file', 'file', 'I/O', 'Shared', 'Replay raw bytes, including zero bytes, from a file. Choose one input source.'],
  ['--uart0-baud', 'baud', 'I/O', 'Shared', 'Pace input as 8N1 frames. Defaults to one byte per millisecond.'],
  ['--uart0-out', 'file', 'I/O', 'Shared', 'Capture UART0 TX directly to a file.'],
  ['--exit-on-uart', 'text', 'I/O', 'Shared', 'Stop at the requested string. The run fails if the marker never arrives.'],
  ['--wait-tcp', '', 'I/O', 'Windows · AVR and RP2', 'Wait for a loopback TCP client before interactive execution starts.'],
  ['--pin-set', 'pin:0|1[@ms]', 'I/O', 'Shared', 'Set an input level immediately or at a simulated time.'],
  ['--pin-wave', 'pin:period[:from[:to]]', 'I/O', 'Shared', 'Schedule a square wave on an input pin. Times are milliseconds.'],
  ['--pin-pull', 'pin:0|1', 'I/O', 'Shared', 'Give an open-drain pin an external pull level.'],
  ['--pin-log / --pin-duty', 'pin / pin[:window]', 'I/O', 'Shared', 'Observe transitions or the share of time high. RP2 traces cover SIO and free-running PWM.'],
  ['--adc', 'channel|temp:mV[@ms]', 'I/O', 'Shared', 'Set analog inputs or the temperature-sensor voltage.'],
  ['--soft-uart', 'rx,tx[,baud[,gap]]', 'I/O', 'AVR', 'Bridge a bit-banged serial line on two pins to the PTY.'],
  ['--vcc', 'mV[@ms]', 'I/O', 'AVR', 'Set the supply voltage as seen by the ADC.'],
  ['--reset-cause', 'power | pin | brownout | watchdog', 'Reset & flash', 'AVR', 'Choose the reset cause recorded at startup.'],
  ['--reset-at', 'ms[:cause]', 'Reset & flash', 'AVR', 'Schedule a reset; defaults to a pin reset. Repeatable.'],
  ['--reset-vector', 'addr', 'Reset & flash', 'AVR', 'Choose where execution starts after reset.'],
  ['--bootloader', 'file.elf | file.hex', 'Reset & flash', 'AVR', 'Load a bootloader and start at its entry. See the report for loader limitations.'],
  ['--dump-eeprom', 'addr:len', 'Reset & flash', 'AVR', 'Print the requested EEPROM range at the end of the run.'],
];
export function filterFlags(query = '', category = 'All') {
  const term = query.toLowerCase().trim();
  return flags.filter(row => (category === 'All' || row[2] === category) && row.join(' ').toLowerCase().includes(term));
}
