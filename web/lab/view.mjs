import { h } from '@jarenjs/view';

const button = (id, label, props = {}) => h('button', { id, type: 'button', ...props }, label);
const choose = (id) => h('select', { id, 'aria-label': 'Probe ' + id });
const block = (title, ...content) => h('section', { class: 'panel' }, h('h2', {}, title), ...content);
export function experiment(item, compiler = false, workbench = false) {
  return h(
    'div',
    { class: 'experiment' },
    h(
      'div',
      { class: 'heading' },
      h(
        'div',
        {},
        h('p', { class: 'kicker' }, item.project + '  /  ' + item.target),
        h('h1', { id: 'title' }, item.title),
      ),
      h(
        'div',
        { class: 'actions' },
        workbench
          ? h(
              'div',
              { class: 'modes', role: 'group', 'aria-label': 'Circuit editor' },
              button('learn', 'Learn', { 'aria-pressed': true }),
              button('workbench', 'Workbench', { 'aria-pressed': false, disabled: true }),
            )
          : null,
        button('edit', 'Edit circuit', { 'aria-pressed': false }),
        button('connect', 'Connect', { 'aria-pressed': false }),
        button('reset', 'Reset'),
        button('run', 'Run firmware', { class: 'primary' }),
      ),
    ),
    h('p', { id: 'question' }, item.question),
    compiler
      ? h(
          'details',
          { id: 'compiler', class: 'notes' },
          h('summary', {}, 'Write Uno firmware · C++'),
          h(
            'p',
            {},
            'Start from a small example or paste one C++ file. Include Arduino.h and declare functions before use. The sketch runs at 16 MHz.',
          ),
          h('textarea', {
            id: 'code',
            rows: 10,
            'aria-label': 'Source code',
            maxlength: 65536,
            spellcheck: false,
            autocorrect: 'off',
            autocapitalize: 'off',
          }),
          h(
            'div',
            { class: 'line' },
            h(
              'select',
              { id: 'core', 'aria-label': 'Program entry point' },
              h('option', { value: 'arduino' }, 'Arduino setup / loop'),
              h('option', { value: 'avr' }, 'Bare AVR main'),
            ),
            button('compile', 'Compile & run', { class: 'primary' }),
            button('bundled', 'Use bundled firmware'),
            button('saveCode', 'Save C++'),
            button('saveElf', 'Save ELF'),
          ),
          h('pre', { id: 'compilerLog', role: 'status' }),
          h(
            'small',
            {},
            'Compile downloads the ',
            h('a', { href: 'https://github.com/horang-corp/avr-gcc-wasm' }, 'Uno toolchain'),
            ' (about 11 MB from npm). Your code stays in this tab. Save it before leaving. Reset and opening a file restore bundled firmware.',
          ),
        )
      : null,
    h(
      'small',
      { id: 'custom', hidden: true },
      'Running your compiled firmware · links and JSON use the bundled firmware',
    ),
    h(
      'details',
      { id: 'files', class: 'notes' },
      h('summary', {}, 'Circuit files & sharing'),
      h(
        'p',
        {},
        'Import JSON for this target. Files and links include the circuit and serial input. They use the bundled lesson firmware when reopened.',
      ),
      h(
        'fieldset',
        { id: 'fileActions', class: 'line' },
        h('input', { id: 'file', type: 'file', accept: '.json,application/json', hidden: true }),
        button('open', 'Open file'),
        button('download', 'Download JSON'),
        button('save', 'Save locally'),
        button('restore', 'Restore'),
        button('share', 'Copy link'),
      ),
      h('input', { id: 'link', readonly: true, hidden: true, 'aria-label': 'Circuit URL' }),
      h('small', { id: 'fileStatus', role: 'status' }),
    ),
    h(
      'div',
      { id: 'tools', hidden: true },
      h(
        'div',
        { class: 'line' },
        h('select', { id: 'kind', 'aria-label': 'New component' }),
        button('add', 'Add part'),
        button('remove', 'Remove'),
        h('select', { id: 'accessory', 'aria-label': 'New peripheral' }),
        button('plug', 'Add device'),
        button('undo', 'Undo'),
        button('redo', 'Redo'),
      ),
      h('p', { id: 'hint', role: 'status' }),
    ),

    h(
      'div',
      { class: 'progress' },
      h('output', { id: 'state', role: 'status' }, 'Loading firmware…'),
      h('progress', { id: 'progress', max: 100, value: 0 }),
    ),
    workbench
      ? h(
          'section',
          { id: 'wb', hidden: true, 'aria-label': 'Desktop Workbench' },
          h(
            'div',
            { class: 'line wb-tools' },
            button('wbTerminal', 'Terminal', { 'aria-pressed': false }),
            button('wbLink', 'Connect', { hidden: true }),
            button('wbUndo', 'Undo'),
            button('wbRedo', 'Redo'),
            button('wbPan', 'Pan', { 'aria-pressed': false }),
            button('wbMinus', '−', { 'aria-label': 'Zoom out' }),
            button('wbPlus', '+', { 'aria-label': 'Zoom in' }),
            button('wbFit', 'Actual size'),
          ),
          h(
            'form',
            { id: 'wbInput', class: 'line', hidden: true },
            h('input', {
              id: 'wbText',
              type: 'text',
              maxlength: 512,
              autocomplete: 'off',
              autocapitalize: 'off',
              spellcheck: false,
            }),
            h('button', { type: 'submit' }, 'Enter'),
          ),
          h(
            'div',
            { class: 'desktop-frame' },
            h('canvas', {
              id: 'desktop',
              width: 1250,
              height: 820,
              tabindex: 0,
              'aria-label': 'Circuit Workbench. Use Learn for keyboard controls.',
              'aria-describedby': 'wbHelp',
            }),
          ),
          h('pre', { id: 'wbScreen', class: 'wb-reader', 'aria-label': 'Terminal output' }),
          h(
            'small',
            { id: 'wbHelp' },
            'Select a part to inspect it. Drag to move. Tap two terminals to wire. F2 opens the terminal, F3 connects. Use Learn for accessible controls.',
          ),
        )
      : null,
    h(
      'div',
      { class: 'columns' },
      h(
        'div',
        { class: 'panel bench' },
        h(
          'div',
          { class: 'line' },
          h('h2', {}, 'Circuit'),
          h('span', { id: 'reading' }),
          button('zoom', 'Zoom', { 'aria-pressed': false }),
        ),
        h(
          'div',
          { class: 'paper' },
          h('svg', { id: 'board', role: 'group', 'aria-label': 'Circuit diagram' }),
        ),
        h('div', { id: 'devices' }),
        h(
          'p',
          { class: 'legend' },
          'Brighter wires carry higher voltage. Dots show conventional current. Positive current enters a part at terminal A. A dash means unknown.',
        ),
      ),
      block('Experiment', h('div', { id: 'settings' }), h('p', { id: 'tip' })),
    ),
    h(
      'div',
      { class: 'line transport' },
      button('pause', 'Play'),
      button('rewind', 'Replay'),
      h('input', { id: 'clock', type: 'range', min: 0, max: 10000, value: 0, 'aria-label': 'Playhead' }),
      h('span', { id: 'time' }, '0 ms'),
    ),
    h(
      'div',
      { class: 'columns measurements' },
      block(
        'Oscilloscope',
        h(
          'div',
          { class: 'line probes' },
          choose('A'),
          choose('B'),
          button('logic', 'Logic', { 'aria-pressed': false }),
        ),
        h(
          'div',
          { class: 'plot' },
          h('canvas', { id: 'scope', 'aria-label': 'Two signal traces' }),
          h('i', { id: 'cursor' }),
        ),
        h('small', { id: 'snapshot' }),
        h('div', { id: 'stats' }),
      ),
      block(
        'Serial terminal',
        h('pre', { id: 'uart', tabindex: 0, 'aria-label': 'UART output and live keyboard' }),
        h(
          'div',
          { class: 'line' },
          h('small', { id: 'byteCount' }),
          button('hex', 'Hex', { 'aria-pressed': false }),
        ),
        h(
          'form',
          { id: 'sendForm', class: 'line' },
          h('input', {
            id: 'serial',
            type: 'text',
            placeholder: 'Send a line…',
            maxlength: 512,
            'aria-label': 'Send serial text',
            autocomplete: 'off',
          }),
          h(
            'select',
            { id: 'ending', 'aria-label': 'Line ending' },
            ['CR', 'LF', 'CRLF', 'None'].map((name) => h('option', {}, name)),
          ),
          h('button', { id: 'send', type: 'submit' }, 'Send'),
        ),
        h('small', { id: 'serialHint' }, 'Connect starts the firmware with a live keyboard.'),
      ),
    ),
    h('details', { class: 'notes' }, h('summary', {}, 'What to look for'), h('p', { id: 'observe' })),
    h(
      'div',
      { class: 'line resources' },
      h('a', { id: 'source' }, 'Firmware source ↗'),
      h('a', { id: 'original', download: item.id + '.circuit.json' }, 'Original circuit JSON'),
      h('a', { href: './circuit-lessons.html' }, 'Lesson guide'),
    ),
  );
}
