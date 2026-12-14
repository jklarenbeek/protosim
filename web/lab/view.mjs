import { h } from '@jarenjs/view';

const button = (id, label, props = {}) => h('button', { id, type: 'button', ...props }, label);
const choose = (id) => h('select', { id, 'aria-label': 'Probe ' + id });
const block = (title, ...content) => h('section', { class: 'panel' }, h('h2', {}, title), ...content);
export function experiment(item) {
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
        button('reset', 'Reset'),
        button('run', 'Run firmware', { class: 'primary' }),
      ),
    ),
    h('p', { id: 'question' }, item.question),
    h(
      'div',
      { class: 'progress' },
      h('output', { id: 'state', role: 'status' }, 'Loading firmware…'),
      h('progress', { id: 'progress', max: 100, value: 0 }),
    ),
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
        h('div', { id: 'stats' }),
      ),
      block('Serial output', h('pre', { id: 'uart', tabindex: 0 }), h('small', { id: 'byteCount' })),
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
