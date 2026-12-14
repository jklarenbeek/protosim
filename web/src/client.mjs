import { createDomRenderer } from '@jarenjs/view';
import { initialState, selectTarget, commandFor, setups, examples, circuitReplays, availableRecipes } from './model.mjs';
import { siteView } from './view.mjs';

let state = { ...initialState, play: !!document.querySelector('.play-link'), workbench: !!document.querySelector('.workbench-link'), paused: matchMedia('(prefers-reduced-motion: reduce)').matches };
let copyTimer;
const render = createDomRenderer(document.getElementById('app'), { hydrate: true, onEvent: dispatch });

async function dispatch(binding, event) {
  const action = typeof binding === 'string' ? binding : binding.action;
  const value = typeof binding === 'string' ? event.target.value : binding.value;
  switch (action) {
    case 'target': state = selectTarget(state, value); break;
    case 'target-input': state = selectTarget(state, value); break;
    case 'recipe-input':
      if (availableRecipes(state.target).some(([id]) => id === value)) state = { ...state, recipe: value, copied: '' };
      break;
    case 'replay': if (Object.hasOwn(circuitReplays, value)) state = { ...state, replay: value }; break;
    case 'example': if (examples[value]) state = { ...state, example: value }; break;
    case 'os': if (setups[value]) state = { ...state, os: value, copied: '' }; break;
    case 'search': state = { ...state, query: value }; break;
    case 'category': state = { ...state, category: value }; break;
    case 'clear': state = { ...state, query: '', category: 'All' }; break;
    case 'menu': state = { ...state, menu: !state.menu }; break;
    case 'motion':
      if (!state.paused) document.querySelector('.replay-panel video').pause();
      state = { ...state, paused: !state.paused };
      break;
    case 'copy': {
      const text = value === 'command' ? commandFor(state.target, state.recipe) : setups[state.os].command;
      try {
        await navigator.clipboard.writeText(text);
        state = { ...state, copied: value };
      } catch {
        state = { ...state, copied: 'failed' };
        const pre = value === 'command' ? document.getElementById('generated-command') : document.querySelector('.install-code pre');
        const selection = window.getSelection();
        const range = document.createRange();
        range.selectNodeContents(pre);
        selection.removeAllRanges();
        selection.addRange(range);
        pre.focus();
      }
      clearTimeout(copyTimer);
      copyTimer = setTimeout(() => { state = { ...state, copied: '' }; render(siteView(state)); }, 2500);
      break;
    }
  }
  render(siteView(state));
}

render(siteView(state));
document.documentElement.classList.add('js');
document.getElementById('site-nav').addEventListener('click', event => {
  if (event.target.closest('a') && state.menu) { state = { ...state, menu: false }; render(siteView(state)); }
});
document.addEventListener('keydown', event => {
  if (event.key === 'Escape' && state.menu) { state = { ...state, menu: false }; render(siteView(state)); document.querySelector('.menu-button').focus(); }
});
