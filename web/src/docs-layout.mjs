import { h } from '@jarenjs/view';
import { initialState } from './model.mjs';
import { header, footer } from './view.mjs';
import { libraryState, libraryView } from './docs-library.mjs';

const link = (href, title, props = {}) => h('a', { href, ...props }, title);
export const libraryPage = { file: 'docs.html', title: 'The documentation library', summary: 'Explore the Protosim and Protoduino guides, APIs, examples and engineering notes. Search the Markdown from both repositories in one place.' };

export function docsHead(page, stylesheet) {
  return h('head', {}, h('meta', { charset: 'utf-8' }), h('meta', { name: 'viewport', content: 'width=device-width, initial-scale=1' }),
    h('meta', { name: 'theme-color', content: '#101415' }), h('meta', { name: 'description', content: page.summary }),
    h('title', {}, `${page.title} — Protosim`), h('link', { rel: 'canonical', href: `https://jklarenbeek.github.io/protosim/${page.file}` }),
    h('link', { rel: 'icon', href: './assets/favicon.svg', type: 'image/svg+xml' }), h('link', { rel: 'stylesheet', href: stylesheet }));
}

function navigation(page, pages) {
  return h('aside', { class: 'doc-sidebar' },
    link('./docs.html', '← All documentation', { class: 'library-back' }),
    h('details', { class: 'doc-navigation', open: true }, h('summary', {}, 'Browse the repositories'),
      h('nav', { 'aria-label': 'Documentation' }, ['Protosim', 'Protoduino'].map(project =>
        h('details', { class: 'doc-nav-project', open: page.project === project }, h('summary', {}, project),
          pages.filter(doc => doc.project === project).map(doc => link(`./${doc.file}`, doc.title, { 'aria-current': doc.file === page.file ? 'page' : null })))))));
}

export function documentLayout(page, pages, rendered, play = false) {
  const isReport = page.file === 'report.html';
  return h('div', {},
    h('a', { href: '#document', class: 'skip-link' }, 'Skip to document'),
    h('div', { id: 'doc-header' }, header(initialState, true)),
    h('main', { class: 'wrap doc-layout' }, navigation(page, pages),
      h('article', { id: 'document', class: `doc-content${isReport ? ' report-content' : ''}` },
        h('div', { class: 'doc-breadcrumb' }, link('./docs.html', 'Documentation'), h('span', { 'aria-hidden': 'true' }, '/'), h('span', {}, page.project), h('span', { 'aria-hidden': 'true' }, '/'), h('span', {}, page.topic)),
        page.status ? h('span', { class: 'tag doc-status' }, page.status) : null,
        h('h1', { id: rendered.titleId || 'document-title' }, page.title), h('p', { class: 'doc-lede' }, page.summary),
        play && /^(circuits?|circuit-.*|protoduino-examples)\.html$/.test(page.file)
          ? link('./play.html', 'Play circuits in your browser →', { class: 'button button-small' }) : null,
        h('div', { class: 'doc-toolbar' }, h('p', { class: 'doc-source' }, h('span', {}, page.project), h('code', {}, page.source)),
          h('div', {}, link(page.sourceUrl, 'View on GitHub ↗'), rendered.raw ? link(rendered.raw, 'Download Markdown', { download: page.source.split('/').at(-1) }) : link('./assets/technical-report.pdf', 'Download PDF'))),
        h('p', { class: 'doc-snapshot' }, page.project === 'Protoduino' ? 'From the Protoduino revision bundled with Protosim. Hardware support in this guide does not imply simulator support; see the ' : isReport ? 'Rendered from the report’s HTML source in this build.' : 'Rendered from the repository Markdown in this build. ',
          page.project === 'Protoduino' ? link('./index.html#targets', 'simulator target matrix') : null, page.project === 'Protoduino' ? '.' : null),
        isReport ? h('div', { class: 'doc-warning' }, 'Version 2.2, revision 11 · 25 November 2026. This is a technical review and design document, not a feature list or release certification. Findings cite particular revisions; several have since been fixed. Proposed doctor commands, persistent MCP sessions and expanded-memory profiles are future work.') : null,
        page.status === 'Roadmap' ? h('div', { class: 'doc-warning' }, 'This document describes proposed work. Read the terminal UI guide for the implemented behavior.') : null,
        page.status === 'Historical notes' ? h('div', { class: 'doc-warning' }, 'Notes from an earlier development session. Treat the described problems and fixes as historical context, not a current bug list.') : null,
        rendered.headings.length ? h('details', { class: 'doc-outline' }, h('summary', {}, `On this page · ${rendered.headings.length} sections`),
          h('nav', { 'aria-label': 'On this page' }, rendered.headings.map(heading => link(`#${heading.id}`, heading.title, { class: heading.level === 3 ? 'outline-subsection' : null })))) : null,
        'DOCUMENT_BODY_PLACEHOLDER',
        h('div', { class: 'doc-end' }, link('./docs.html', '← Back to the documentation library'), link('#document', 'Back to top ↑')))),
    footer(initialState, true));
}

export function libraryLayout(documents, versions) {
  return h('div', {}, h('a', { href: '#document-library', class: 'skip-link' }, 'Skip to documentation'),
    h('div', { id: 'doc-header' }, header(initialState, true)),
    h('main', { id: 'document-library', class: 'wrap library-page' },
      h('section', { class: 'library-intro' }, h('div', {}, h('p', { class: 'eyebrow' }, 'THE DOCUMENTATION / TWO REPOSITORIES'),
        h('h1', {}, 'Small systems.', h('br'), h('span', { class: 'mint' }, 'An open book.')),
        h('p', {}, 'From your first simulated sketch to the processes inside it. Read the guides, follow the examples and see how the pieces fit together.')),
        h('div', { class: 'library-source-note' }, h('span', { class: 'library-count' }, String(documents.length).padStart(2, '0')), h('span', {}, 'documents, straight from source'), h('p', {}, `Protosim v${versions.protosim}`, h('br'), `Protoduino v${versions.protoduino}`))),
      h('div', { class: 'library-starts' },
        link('./onboarding.html', [h('span', {}, '01 / START'), h('strong', {}, 'Run your first firmware'), h('span', { 'aria-hidden': 'true' }, '↗')]),
        link('./circuits.html', [h('span', {}, '02 / CIRCUITS'), h('strong', {}, 'protosim-circuit'), h('span', { 'aria-hidden': 'true' }, '↗')]),
        link('./protoduino-scheduler.html', [h('span', {}, '03 / UNDERSTAND'), h('strong', {}, 'Inside the scheduler'), h('span', { 'aria-hidden': 'true' }, '↗')]),
        link('./protoduino-examples.html', [h('span', {}, '04 / EXPERIMENT'), h('strong', {}, 'Learn through examples'), h('span', { 'aria-hidden': 'true' }, '↗')])),
      h('div', { id: 'docs-library' }, libraryView(documents, libraryState))), footer(initialState, true));
}
