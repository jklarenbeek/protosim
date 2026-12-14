import { h } from '@jarenjs/view';
import { repo, protoduino, circuitReplays, targets, recipes, availableRecipes, commandFor, setups, examples, flags, filterFlags } from './model.mjs';

const el = h;
const textLink = (href, text, props = {}) => el('a', { href, ...props }, text);
const tag = text => el('span', { class: 'tag' }, text);
const label = text => el('p', { class: 'eyebrow' }, text);
const button = (text, action, value, props = {}) => el('button', { type: 'button', on: { click: { action, value } }, ...props }, text);
const mono = text => el('code', {}, text);

export function logo(href = './') {
  return el('a', { href, class: 'brand', 'aria-label': 'Protosim home' },
    el('svg', { viewBox: '0 0 32 32', 'aria-hidden': 'true', width: '30', height: '30' },
      el('path', { d: 'M3 9h6V3M23 3v6h6M29 23h-6v6M9 29v-6H3M12 12h8v8h-8z', fill: 'none', stroke: 'currentColor', 'stroke-width': '2.5', 'stroke-linecap': 'square' })),
    el('span', {}, 'proto', el('span', { class: 'brand-accent' }, 'sim')));
}

export function header(state, docs = false) {
  const prefix = docs ? './index.html' : '';
  return el('header', { class: 'site-header' }, el('div', { class: 'header-inner wrap' }, logo(),
    button(state.menu ? 'Close' : 'Menu', 'menu', null, { class: 'menu-button', 'aria-expanded': state.menu, 'aria-controls': 'site-nav' }),
    el('nav', { id: 'site-nav', class: state.menu ? 'nav is-open' : 'nav', 'aria-label': 'Main navigation' },
      textLink(`${prefix}#explore`, 'Explore'), textLink('./circuits.html', 'Circuits'), textLink(`${prefix}#targets`, 'Targets'), textLink('./docs.html', 'Documentation'),
      textLink(repo, 'GitHub', { class: 'nav-github' }), textLink(`${prefix}#start`, 'Get started', { class: 'button button-small' }))));
}

function circuit(target) {
  const chip = targets[target];
  const traces = ['M210 155H158L124 121H38', 'M210 183H112L76 219H28', 'M210 211H146L104 253H44', 'M210 239H170L128 281H66', 'M350 155H402L436 121H542', 'M350 183H448L484 219H552', 'M350 211H414L456 253H536', 'M350 239H390L432 281H514', 'M250 127V96L220 66V40', 'M278 127V66L304 40', 'M306 127V90L356 40', 'M250 267V308L218 340', 'M278 267V335L306 362', 'M306 267V307L356 357'];
  return el('div', { class: 'circuit', 'data-target': target },
    el('div', { class: 'circuit-top' }, el('span', {}, 'VIRTUAL HARDWARE'), el('span', {}, chip.engine.toUpperCase())),
    el('svg', { viewBox: '0 0 580 390', role: 'img', 'aria-label': `Illustration of ${chip.chip} connecting firmware, serial output and signals` },
      el('defs', {},
        el('linearGradient', { id: 'chip-surface', x1: '0', y1: '0', x2: '1', y2: '1' }, el('stop', { offset: '0%', 'stop-color': '#303b3c' }), el('stop', { offset: '100%', 'stop-color': '#141a1b' })),
        el('radialGradient', { id: 'chip-glow' }, el('stop', { offset: '0%', 'stop-color': '#9ce8ca', 'stop-opacity': '.11' }), el('stop', { offset: '100%', 'stop-color': '#9ce8ca', 'stop-opacity': '0' }))),
      el('circle', { cx: '280', cy: '195', r: '190', fill: 'url(#chip-glow)' }),
      el('g', { fill: 'none', 'stroke-width': '1.4' }, traces.map((d, i) => el('path', { key: `trace${i}`, d, class: 'circuit-trace' })), traces.map((d, i) => el('path', { key: `flow${i}`, d, class: `circuit-flow flow-${i % 3}`, style: { 'animation-delay': `${-i * .43}s` } }))),
      [0, 1, 2, 3, 4, 5, 6].map(i => el('g', { key: `pin${i}`, fill: '#617171' },
        el('rect', { x: 201, y: 145 + i * 16, width: 14, height: 5, rx: 1 }),
        el('rect', { x: 345, y: 145 + i * 16, width: 14, height: 5, rx: 1 }),
        el('rect', { x: 229 + i * 16, y: 118, width: 5, height: 14, rx: 1 }),
        el('rect', { x: 229 + i * 16, y: 262, width: 5, height: 14, rx: 1 }))),
      el('rect', { x: '213', y: '130', width: '134', height: '134', rx: '9', fill: '#090c0c', transform: 'translate(0 6)' }),
      el('rect', { x: '210', y: '127', width: '140', height: '140', rx: '9', fill: 'url(#chip-surface)', stroke: '#778b83', 'stroke-width': '1' }),
      el('rect', { x: '218', y: '135', width: '124', height: '124', rx: '5', fill: 'none', stroke: '#40504c' }),
      el('circle', { cx: '231', cy: '148', r: '3', fill: '#ff9468' }),
      el('text', { x: '280', y: '184', 'text-anchor': 'middle', class: 'chip-brand' }, 'protosim'),
      el('text', { x: '280', y: '211', 'text-anchor': 'middle', class: 'chip-name' }, chip.chip),
      el('text', { x: '280', y: '235', 'text-anchor': 'middle', class: 'chip-clock' }, chip.clock),
      el('g', { class: 'circuit-callout' }, el('rect', { x: '17', y: '65', width: '149', height: '54', rx: '5' }), el('text', { x: '31', y: '86', class: 'circuit-label' }, 'FIRMWARE'), el('text', { x: '31', y: '106' }, chip.file)),
      el('g', { class: 'circuit-callout' }, el('rect', { x: '401', y: '66', width: '159', height: '54', rx: '5' }), el('text', { x: '415', y: '87', class: 'circuit-label' }, 'UART0'), el('text', { x: '415', y: '107', class: 'signal-text' }, 'hello, world.')),
      el('g', { class: 'circuit-callout' }, el('rect', { x: '368', y: '291', width: '192', height: '61', rx: '5' }), el('text', { x: '382', y: '313', class: 'circuit-label' }, target === 'rp2350' ? 'EXPERIMENTAL' : `${chip.pin} · SIGNAL`), el('path', { d: 'M382 336h18v-12h24v12h24v-12h24v12h24v-12h24v12h24', fill: 'none', stroke: '#9ce8ca', 'stroke-width': '1.7', class: 'waveform' })),
      el('text', { x: '24', y: '347', class: 'circuit-label' }, 'COMPILE. RUN. OBSERVE.')),
    el('div', { class: 'circuit-bottom' }, el('span', {}, 'Illustrated signal flow'), el('span', {}, 'No board required')));
}

function circuitShowcase(state) {
  const clip = circuitReplays[state.replay];
  const play = './play.html?lesson=' + (state.replay === 'replay' ? 'feedback' : state.replay);
  const src = `./assets/circuit-${state.replay}.mp4`;
  return el('figure', { id: 'protosim-circuit', class: 'hero-visual replay-panel', 'aria-label': 'protosim-circuit desktop editor' },
    el('div', { class: 'replay-heading' },
      textLink('./circuits.html', 'protosim-circuit'),
      el('span', {}, 'Recorded · 0:08')),
    el('video', {
      key: state.replay, src, poster: `./assets/repository/protosim/documents/circuit-${clip.poster}.png`,
      controls: true, playsinline: true, preload: 'none', width: 1250, height: 820,
      'aria-label': `${clip.label} in protosim-circuit`, 'aria-describedby': 'replay-summary',
    }, textLink(src, 'Open recording')),
    el('div', { class: 'replay-picker', role: 'group', 'aria-label': 'Circuit recording' },
      Object.entries(circuitReplays).map(([id, item]) =>
        button(item.label, 'replay', id, { key: id, 'aria-pressed': state.replay === id }))),
    el('figcaption', { 'aria-live': 'polite' },
      el('span', { id: 'replay-summary' }, clip.caption),
      state.play ? el('span', { class: 'replay-actions' },
          textLink(play, 'Play circuit →', { class: 'play-link' }),
          state.workbench ? textLink(play + '&mode=workbench', 'Open Workbench →', { class: 'workbench-link' }) : null)
        : textLink(clip.lesson, 'Try this circuit →')));
}

function hero(state) {
  return el('section', { class: 'hero wrap', 'aria-labelledby': 'hero-title' },
    el('div', { class: 'hero-copy' },
      label('THE FIRMWARE WORKBENCH'),
      el('h1', { id: 'hero-title' }, 'Small chips.', el('br'), el('span', {}, 'Big insight.')),
      el('p', { class: 'hero-description' }, 'Run AVR and RP2 firmware on your computer. Wire up a virtual board in ',
        textLink('./circuits.html', 'protosim-circuit'), ', watch current flow and probe voltages as your code runs.'),
      el('div', { class: 'hero-actions' }, state.play ? textLink('./play.html', 'Play all circuits', { class: 'button' }) : textLink('#start', 'Start simulating', { class: 'button' }),
        textLink('./circuits.html', 'Circuit editor guide', { class: 'button button-outline' })),
      el('p', { class: 'hero-footnote' }, 'Built for ', textLink(protoduino, 'Protoduino'), '. ', textLink(`${repo}/releases`, 'Download Linux packages'), '.')),
    circuitShowcase(state));
}

function circuitGuides() {
  const guides = [
    ['circuits.html#desktop-circuit-editor', 'Build the editor', 'Linux, macOS and Windows'],
    ['circuit-lessons.html', '106 circuit lessons', 'Run AVR and Pico examples'],
    ['circuit-components.html', 'Components & datasheets', 'Sensors, displays, LEDs and storage'],
    ['circuit-labs.html', '21 hands-on labs', 'Touch, robotics and machine learning'],
  ];
  return el('nav', { class: 'intro-strip', 'aria-label': 'Circuit guides' }, el('div', { class: 'wrap intro-inner' },
    guides.map(([url, name, summary]) => textLink(`./${url}`, [
      el('strong', {}, name, el('span', { 'aria-hidden': 'true' }, ' ↗')),
      el('span', {}, summary),
    ], { key: url }))));
}

function explorer(state) {
  const example = examples[state.example];
  return el('section', { id: 'explore', class: 'section wrap' },
    el('div', { class: 'section-heading' }, el('div', {}, label('A LOOK INSIDE'), el('h2', {}, 'Make the invisible', el('br'), 'inspectable.')), el('p', {}, 'From a single register to the path through your program. Ask a focused question, run a scenario, and read the evidence.')),
    el('div', { class: 'explorer' },
      el('div', { class: 'explorer-story' },
        el('div', { class: 'segment-control', role: 'group', 'aria-label': 'Recorded example' }, Object.entries(examples).map(([id, item]) => button(item.label, 'example', id, { key: id, 'aria-pressed': state.example === id }))),
        tag('AVR · RECORDED EXAMPLE'), el('h3', {}, example.title), el('p', {}, example.description),
        example.bars ? el('div', { class: 'profile-bars', 'aria-label': 'Example report values' }, example.bars.map(([name, value, width]) => el('div', { key: name, class: 'profile-row' }, el('div', {}, mono(name), el('span', {}, value)), el('div', { class: 'bar-track' }, el('span', { style: { width: `${width}%` } }))))) : el('div', { class: 'trace-legend' }, mono('200,000 cycles'), el('p', {}, 'An observation interval, with the actual cycle recorded.')),
        textLink('./guide.html#worked-examples', 'Read the worked examples', { class: 'underlined' })),
      el('div', { class: 'terminal-wrap' },
        el('div', { class: 'terminal' }, el('div', { class: 'terminal-header' }, el('span', { class: 'terminal-lights', 'aria-hidden': 'true' }, el('i'), el('i'), el('i')), el('span', {}, 'protosim / demo.elf'), tag('SAMPLE')),
          el('div', { class: 'terminal-command' }, el('span', { 'aria-hidden': 'true' }, '$ '), el('code', {}, example.command)),
          el('pre', { class: 'terminal-output', key: state.example }, el('code', {}, example.lines.map((line, i) => el('span', { class: 'output-line', key: i, style: { 'animation-delay': `${i * 65}ms` } }, line || ' '))))),
        el('p', { class: 'caption' }, example.caption))),
    el('div', { class: 'capability-notes' },
      el('article', {}, label('DEBUG'), el('h3', {}, 'Follow a function.'), el('p', {}, 'Named observation points, SRAM watches and register dumps keep batch runs useful. Connect avr-gdb for interactive AVR debugging.')),
      el('article', {}, label('STIMULATE'), el('h3', {}, 'Give it a world.'), el('p', {}, 'Send UART text, change an input pin or schedule an analog voltage. Capture output and stop when the expected text arrives.')),
      el('article', {}, label('FAST-FORWARD'), el('h3', {}, 'Skip the quiet parts.'), el('p', {}, 'Use --warp to jump over idle time, then inspect pin behavior and the reported sleep share. Simulated sleep time is not a power measurement.'))));
}

function targetMatrix(state) {
  const rows = [
    ['Emulator', 'simavr', 'Bramble', 'Bramble'],
    ['Firmware', '.elf · .hex', '.elf · .uf2', '.elf · .uf2'],
    ['Default clock', '16 MHz', '125 MHz', '150 MHz'],
    ['UART input & capture', 'Supported', 'Supported', 'Supported'],
    ['Pins, ADC & sleep', 'Supported¹', 'Supported¹', 'Limited²'],
    ['Debug, profile & cover', 'AVR tools³', 'Unavailable', 'Unavailable'],
    ['Two-core stepping', 'Not applicable', 'Supported', 'Experimental²'],
    ['Host builds', 'Linux · macOS · Windows', 'Linux · macOS · Windows⁴', 'Linux · macOS · Windows⁴'],
  ];
  return el('section', { id: 'targets', class: 'section targets-section' }, el('div', { class: 'wrap' },
    el('div', { class: 'target-intro' },
      el('div', {}, label('KNOW YOUR TARGET'), el('h2', {}, 'One workbench.', el('br'), 'Different silicon.'),
        el('p', {}, 'Protosim chooses an emulator from your firmware. Pick a chip to see its signals and update the ', textLink('#commands', 'command builder'), '.'),
        el('div', { class: 'target-switch', role: 'group', 'aria-label': 'Illustrated chip' }, Object.entries(targets).map(([id, target]) => button(target.name, 'target', id, { key: id, 'aria-pressed': state.target === id, class: state.target === id ? 'selected' : '' }))),
        el('p', { class: 'target-caption', 'aria-live': 'polite' }, targets[state.target].note)),
      circuit(state.target)),
    el('div', { class: 'table-scroll', tabindex: '0', role: 'region', 'aria-label': 'Target capabilities comparison' },
      el('table', { class: 'target-table' }, el('caption', { class: 'sr-only' }, 'Protosim support by target'),
        el('thead', {}, el('tr', {}, el('th', { scope: 'col' }, 'CAPABILITY'), el('th', { scope: 'col' }, el('strong', {}, 'AVR'), el('span', {}, 'ATmega / ATtiny')), el('th', { scope: 'col' }, el('strong', {}, 'RP2040'), el('span', {}, 'Cortex-M0+')), el('th', { scope: 'col' }, el('strong', {}, 'RP2350'), el('span', { class: 'experimental' }, 'Experimental · Arm')))),
        el('tbody', {}, rows.map(row => el('tr', { key: row[0] }, el('th', { scope: 'row' }, row[0]), row.slice(1).map((text, i) => el('td', { key: i, class: text === 'Supported' ? 'supported' : '' }, text))))))),
    el('div', { class: 'matrix-notes' },
      el('p', {}, '¹ Simavr groups some sleep modes together and cannot show ATtiny timer 1 PWM at the pin. RP2 traces cover SIO and free-running PWM. PIO pin routing remains unsupported.'),
      el('p', {}, '² RP2350 Arm tests cover SDK startup, TIMER0 and TIMER1 alarms, sleep with --warp, UART0 IRQ 33, SIO pin traces, core 0 edge interrupts and two cores sharing byte locks. RISC-V images remain unsupported.'),
      el('p', {}, '³ Named reports need ELF symbols. Interrupt attribution and symbol table limits can affect the results. ', textLink('./optimization.html', 'See measurements and limits.')),
      el('p', {}, '⁴ Native tests cover Windows 11 Arm64 and Windows Server 2025 x64. ', textLink('./windows.html', 'Build and test on Windows.')))));
}

function commandBuilder(state) {
  return el('section', { id: 'commands', class: 'section wrap command-section' },
    el('div', {}, label('YOUR NEXT COMMAND'), el('h2', {}, 'A question.', el('br'), 'A command.'), el('p', {}, 'Pick a target and a task. Take a starting point to your terminal.'),
      el('div', { class: 'builder-controls' }, el('label', { for: 'command-target' }, 'Target'),
        el('select', { id: 'command-target', value: state.target, on: { change: 'target-input' } }, Object.entries(targets).map(([id, target]) => el('option', { value: id, selected: state.target === id, key: id }, target.name + (id === 'rp2350' ? ' · experimental' : '')))),
        el('label', { for: 'command-task' }, 'Task'), el('select', { id: 'command-task', value: state.recipe, on: { change: 'recipe-input' } }, availableRecipes(state.target).map(([id, recipe]) => el('option', { value: id, selected: state.recipe === id, key: id }, recipe.label))))),
    el('div', { class: 'command-result' }, el('div', { class: 'code-top' }, tag(`${targets[state.target].name} · CLI`), button(state.copied === 'command' ? 'Copied' : 'Copy command', 'copy', 'command', { class: 'copy-button' })),
      el('pre', { id: 'generated-command', tabindex: '0' }, el('code', {}, commandFor(state.target, state.recipe))),
      el('p', { class: 'command-explanation', 'aria-live': 'polite' }, recipes[state.recipe].description),
      el('p', { class: 'caption' }, 'Replace firmware.elf with your build. Commands use a POSIX shell; on Windows, use bin\\protosim.exe and put the flags on one line. The first reached time or step limit ends the run.')));
}

function ecosystem() {
  return el('section', { class: 'ecosystem-section section' }, el('div', { class: 'wrap ecosystem-grid' },
    el('div', {}, label('THE REASON IT EXISTS'), el('h2', {}, 'Made for', el('br'), el('span', { class: 'mint' }, 'Protoduino.')), el('p', {}, 'Small systems can do surprisingly much. Protoduino brings cooperative processes, stackless protothreads, events and IPC to microcontrollers. Protosim gives those systems a place to run and be understood.'), textLink('./protoduino.html', 'Meet Protoduino', { class: 'button button-outline' })),
    el('div', { class: 'pipeline' },
      el('div', { class: 'pipeline-step' }, el('span', { class: 'pipeline-symbol', 'aria-hidden': 'true' }, '{ }'), el('div', {}, el('h3', {}, 'Build your system'), el('p', {}, 'Sketches, processes, pipes and messages.'), textLink('./protoduino-examples.html', 'Explore the example tracks'))),
      el('div', { class: 'pipeline-step' }, el('span', { class: 'pipeline-symbol', 'aria-hidden': 'true' }, '>_'), el('div', {}, el('h3', {}, 'Share a sensor reading'), el('p', {}, 'Connect a display and a logger to one producer. Pause the logger to see when the channel fills.'), textLink('./protoduino-messages.html', 'Try IPC subscriptions in the shell'))),
      el('div', { class: 'pipeline-step' }, el('span', { class: 'pipeline-symbol', 'aria-hidden': 'true' }, '≋'), el('div', {}, el('h3', {}, 'Replay a cooling loop'), el('p', {}, 'Run the fan example on a simulated AVR or Pico and follow all twelve commands over UART.'), textLink('./protoduino-pi.html', 'Explore fixed-point PI control')))),
    el('div', { class: 'agent-note' }, tag('AGENT TOOLING'), el('p', {}, 'Prefer working with a coding agent? The repository includes CLI instructions and an MCP server with project creation, compilation and batch simulation tools. Persistent debugger sessions and environment diagnosis are described in the design report as future work.'), textLink('./agents.html', 'Read the agent guide'))));
}

function quickstart(state) {
  const setup = setups[state.os];
  return el('section', { id: 'start', class: 'start-section section' }, el('div', { class: 'wrap start-grid' },
    el('div', {}, label('FROM SOURCE TO SIGNAL'), el('h2', {}, 'Your first run', el('br'), 'starts here.'), el('p', {}, 'Build Protosim for the terminal or ', textLink('./circuits.html#desktop-circuit-editor', 'add the protosim-circuit desktop editor', { class: 'underlined' }), '.'),
      el('ol', { class: 'start-steps' }, el('li', {}, el('strong', {}, 'Prepare your toolchain'), el('p', {}, 'A C toolchain builds the simulator. An AVR or Arm toolchain builds firmware.')), el('li', {}, el('strong', {}, 'Clone and build'), el('p', {}, 'The emulator sources are pinned as Git submodules.')), el('li', {}, el('strong', {}, 'Try the AVR demo'), el('p', {}, 'Build examples/demo, then run its ELF with a finite step budget.')))),
    el('div', {}, el('div', { class: 'segment-control os-tabs', role: 'group', 'aria-label': 'Installation platform' }, Object.entries(setups).map(([id, item]) => button(item.label, 'os', id, { key: id, 'aria-pressed': state.os === id }))),
      el('div', { class: 'install-code' }, el('div', { class: 'code-top' }, el('span', {}, setup.shell), button(state.copied === 'install' ? 'Copied' : 'Copy commands', 'copy', 'install', { class: 'copy-button' })), el('pre', { tabindex: '0' }, el('code', {}, setup.command))),
      el('p', { class: 'setup-note', 'aria-live': 'polite' }, setup.note), textLink(`./${setup.guide}`, 'Open the full setup guide', { class: 'underlined' }),
      el('div', { class: 'first-run' }, el('strong', {}, 'Then, with avr-gcc available'), el('pre', { tabindex: '0' }, el('code', {}, state.os === 'windows' ? 'avr-gcc -mmcu=atmega328p -DF_CPU=16000000UL -Os -g -o examples/demo/demo.elf examples/demo/demo.c\nbin\\protosim.exe examples/demo/demo.elf --coverage --max-steps 1000000' : 'make -C examples/demo\nbin/protosim examples/demo/demo.elf --coverage --max-steps 1000000'))))));
}

function reference(state) {
  const shown = filterFlags(state.query, state.category);
  return el('section', { id: 'reference', class: 'section wrap' },
    el('div', { class: 'section-heading' }, el('div', {}, label('KEEP IT HANDY'), el('h2', {}, 'The command reference.')), el('p', {}, 'Find the flag you need. Check the target label before adding it to your run.')),
    el('div', { class: 'reference-controls' }, el('label', { class: 'search-field' }, el('span', { class: 'sr-only' }, 'Search command flags'), el('input', { type: 'search', placeholder: 'Search flags, e.g. UART or reset', value: state.query, on: { input: 'search' }, 'aria-controls': 'flag-results' })),
      el('label', { class: 'category-field' }, el('span', { class: 'sr-only' }, 'Command category'), el('select', { value: state.category, on: { change: 'category' } }, ['All', 'Execution', 'Debugging', 'Profiling', 'I/O', 'Reset & flash'].map(item => el('option', { value: item, selected: state.category === item, key: item }, item))))),
    el('p', { class: 'results-count', role: 'status' }, `${shown.length} of ${flags.length} flag groups`),
    el('div', { id: 'flag-results', class: 'flag-results' }, shown.length ? shown.map(([flag, args, category, target, description]) => el('article', { key: flag, class: 'flag-row' }, el('div', {}, el('code', {}, flag), el('span', { class: 'flag-args' }, args)), el('p', {}, description), tag(target))) : el('div', { class: 'empty-state' }, el('h3', {}, 'No matching flags.'), el('p', {}, 'Try a different search or show all categories.'), button('Clear filters', 'clear', null, { class: 'button button-outline' }))),
    el('p', { class: 'reference-footnote' }, 'The ', textLink('./guide.html', 'full guide'), ' includes worked examples, reset scenarios and troubleshooting. Profiling and simulation limits are documented in the ', textLink('./report.html', 'technical report'), '.'));
}

function documents() {
  const docs = [['guide.html', 'The complete guide', 'CLI capabilities, real output, supported targets and troubleshooting.', 'REFERENCE'], ['onboarding.html', 'Start from the beginning', 'Toolchains, dependencies and a first firmware project.', 'ONBOARDING'], ['windows.html', 'Windows setup', 'Build Protosim on x64 or Arm64 with MSYS2 and connect over TCP.', 'PLATFORM'], ['report.html', 'Inside the engineering', 'The technical report: evidence, known limits and future design.', 'DEEP DIVE']];
  return el('section', { id: 'docs', class: 'section wrap docs-section' }, label('GO A LITTLE DEEPER'), el('h2', {}, 'Built to be understood.'),
    el('p', { class: 'doc-lede' }, 'Find the ', textLink('./circuits.html', 'protosim-circuit guide', { class: 'underlined' }), ' and all Protosim and Protoduino examples in the ', textLink('./docs.html', 'searchable documentation library', { class: 'underlined' }), '.'),
    el('div', { class: 'doc-links' }, docs.map(([href, title, description, kind]) => textLink(`./${href}`, [el('span', { class: 'eyebrow' }, kind), el('h3', {}, title), el('p', {}, description), el('span', { class: 'doc-link-label' }, 'Read the document')], { key: href, class: 'doc-link' }))),
    el('div', { class: 'closing' }, el('h2', {}, 'Curiosity is a good', el('br'), 'place to start.'), el('div', {}, el('p', {}, 'Bring a sketch. Follow a signal. Find out what happens.'), textLink(repo, 'Explore the source', { class: 'button' }))));
}

export function footer(state, docs = false) {
  return el('footer', { class: 'footer wrap' }, logo(), el('p', {}, 'Made by ', textLink('https://github.com/jklarenbeek', 'Johannes Klarenbeek'), '. Built with ', textLink('https://github.com/jklarenbeek/jarenjs', 'JarenJS'), '.'),
    el('div', { class: 'footer-links' }, textLink(`${repo}/blob/main/LICENSE`, 'License'), textLink(`${repo}/issues`, 'Issues'), !docs && button(state.paused ? 'Resume motion' : 'Pause motion', 'motion', null, { class: 'motion-toggle', 'aria-pressed': state.paused })));
}

export function siteView(state) {
  return el('div', { class: state.paused ? 'site motion-paused' : 'site' }, textLink('#main', 'Skip to content', { class: 'skip-link' }), header(state),
    el('main', { id: 'main' }, hero(state), circuitGuides(), explorer(state), targetMatrix(state), commandBuilder(state), ecosystem(), quickstart(state), reference(state), documents()),
    footer(state), el('div', { class: 'sr-only', role: 'status', id: 'copy-status' }, state.copied === 'failed' ? 'Copy unavailable. Select the command text to copy it.' : state.copied ? 'Copied to clipboard.' : ''));
}
