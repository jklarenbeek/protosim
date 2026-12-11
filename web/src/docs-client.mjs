import { createDomRenderer } from '@jarenjs/view';
import { initialState } from './model.mjs';
import { header } from './view.mjs';
import { libraryState, libraryView } from './docs-library.mjs';

let state = { ...initialState };
const render = createDomRenderer(document.getElementById('doc-header'), {
  hydrate: true,
  onEvent(binding) {
    if (binding.action === 'menu') { state = { ...state, menu: !state.menu }; render(header(state, true)); }
  },
});
render(header(state, true));
document.documentElement.classList.add('js');
const navigation = document.querySelector('.doc-navigation');
if (navigation && matchMedia('(max-width: 800px)').matches) navigation.open = false;

const catalog = document.getElementById('document-catalog');
if (catalog) {
  const documents = JSON.parse(catalog.textContent);
  const params = new URLSearchParams(location.search);
  const topics = new Set(documents.map(doc => doc.topic));
  let filters = { ...libraryState, query: params.get('q') ?? '',
    project: ['Protosim', 'Protoduino'].includes(params.get('project')) ? params.get('project') : 'All',
    topic: topics.has(params.get('topic')) ? params.get('topic') : 'All' };
  const renderLibrary = createDomRenderer(document.getElementById('docs-library'), {
    hydrate: true,
    onEvent(binding, event) {
      const action = typeof binding === 'string' ? binding : binding.action;
      const value = typeof binding === 'string' ? event.target.value : binding.value;
      if (action === 'docs-search') filters = { ...filters, query: value };
      if (action === 'docs-project') filters = { ...filters, project: value };
      if (action === 'docs-topic') filters = { ...filters, topic: value };
      if (action === 'docs-clear') filters = { ...libraryState };
      const url = new URL(location.href);
      for (const [param, value] of [['q', filters.query], ['project', filters.project], ['topic', filters.topic]]) {
        if (value && value !== 'All') url.searchParams.set(param, value);
        else url.searchParams.delete(param);
      }
      history.replaceState(null, '', url);
      renderLibrary(libraryView(documents, filters));
      if (action === 'docs-clear') document.getElementById('docs-search').focus();
    },
  });
  // Hydrate the server's default view before applying a bookmarked search.
  renderLibrary(libraryView(documents, libraryState));
  renderLibrary(libraryView(documents, filters));
}

document.addEventListener('keydown', event => {
  if (event.key === 'Escape' && state.menu) { state = { ...state, menu: false }; render(header(state, true)); document.querySelector('.menu-button').focus(); }
});
