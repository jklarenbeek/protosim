import { h } from '@jarenjs/view';

export const libraryState = { query: '', project: 'All', topic: 'All' };

export function filterDocuments(documents, state = libraryState) {
  const words = state.query.trim().toLowerCase().split(/\s+/).filter(Boolean);
  return documents.filter(doc =>
    (state.project === 'All' || doc.project === state.project) &&
    (state.topic === 'All' || doc.topic === state.topic) &&
    words.every(word => `${doc.title} ${doc.source} ${doc.summary} ${doc.text}`.toLowerCase().includes(word))
  ).sort((a, b) => {
    const rank = doc => words.reduce((score, word) => score + (doc.title.toLowerCase().includes(word) ? 3 : 0) + (doc.source.toLowerCase().includes(word) ? 1 : 0), 0);
    return rank(b) - rank(a);
  });
}

export function searchExcerpt(doc, query) {
  const word = query.trim().toLowerCase().split(/\s+/)[0];
  const at = word ? doc.text.toLowerCase().indexOf(word) : -1;
  if (at < 0) return doc.summary;
  const start = Math.max(0, at - 55);
  return `${start ? '…' : ''}${doc.text.slice(start, start + 210)}${doc.text.length > start + 210 ? '…' : ''}`;
}

export function libraryView(documents, state = libraryState) {
  const shown = filterDocuments(documents, state);
  const topics = [...new Set(documents.map(doc => doc.topic))];
  return h('section', { class: 'library-browser', 'aria-label': 'Document library' },
    h('div', { class: 'library-controls js-controls' },
      h('label', { class: 'library-search' }, h('span', {}, 'Find something in the docs'),
        h('input', { id: 'docs-search', type: 'search', placeholder: 'Try “protosim-circuit”, “UART” or “process_post”…', value: state.query, on: { input: 'docs-search' }, 'aria-controls': 'document-results' })),
      h('label', { class: 'library-topic' }, h('span', {}, 'Topic'),
        h('select', { 'aria-label': 'Topic', value: state.topic, on: { change: 'docs-topic' } }, ['All', ...topics].map(topic => h('option', { key: topic, value: topic, selected: state.topic === topic }, topic === 'All' ? 'All topics' : topic)))),
      h('div', { class: 'library-projects', role: 'group', 'aria-label': 'Repository' }, ['All', 'Protosim', 'Protoduino'].map(project => h('button', { type: 'button', key: project, 'aria-pressed': state.project === project, on: { click: { action: 'docs-project', value: project } } }, project === 'All' ? 'Both repositories' : project)))),
    h('div', { class: 'library-results-top' }, h('p', { role: 'status', 'aria-live': 'polite' }, `${shown.length} of ${documents.length} documents`), h('span', {}, 'Guides / APIs / Examples / Engineering')),
    h('div', { id: 'document-results', class: 'library-results' }, shown.length ? shown.map(doc =>
      h('a', { key: doc.file, href: `./${doc.file}`, class: 'library-document' },
        h('span', { class: 'library-document-project' }, doc.project, h('span', {}, doc.topic)),
        h('div', {}, h('h2', {}, doc.title), h('p', {}, searchExcerpt(doc, state.query)), h('code', {}, doc.source)),
        h('span', { class: 'library-document-end' }, doc.status ? h('span', { class: 'tag' }, doc.status) : null, h('span', { 'aria-hidden': 'true' }, '↗')))) :
      h('div', { class: 'empty-state' }, h('h2', {}, 'No matching documents.'), h('p', {}, 'Try a shorter search or browse both repositories.'),
        h('button', { type: 'button', class: 'button button-outline', on: { click: 'docs-clear' } }, 'Clear filters'))));
}
