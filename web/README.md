# Protosim GitHub Pages

The website lives in `web/`. GitHub Actions builds it into `dist/site/` and
publishes that directory through the repository's existing Pages deployment.
It uses **JarenJS from `libraries/jarenjs`**, pinned by the Git submodule.
No JarenJS package is downloaded from npm.

Each HTML page references the content-hashed bundles listed in
`build-manifest.json`. Check a release with a previous page in the browser
cache. On phones the recording follows the headline.

## Develop

Use Node.js 24 or newer. From the repository root:

```sh
git submodule update --init --depth 1 libraries/jarenjs libraries/protoduino
npm ci --ignore-scripts
npm run site:dev
```

Open `http://127.0.0.1:4173/protosim/`. The preview also serves `/` for local
convenience; the `/protosim/` path checks GitHub project Pages URL behavior.
The server builds on startup. After changing source, run `npm run site:build`
in another terminal and refresh. Set `PORT` to use a different local port.
Stop the preview before running `npm ci` on Windows: its running esbuild
process can otherwise lock the executable that npm needs to replace.

```sh
npm run site:build
npm run site:check
```

The default documentation build does not compile firmware or require the emulator submodules.
The root `npm run build` remains the native simulator build.

## Source and rendering

- `src/view.mjs` renders the site as Jaren vnodes, including the circuit editor recordings and SVG chip illustration.
- `src/model.mjs`: target capabilities, command recipes, recorded examples,
  install commands and searchable CLI reference.
- `src/client.mjs`: interactions using Jaren's keyed DOM renderer and hydration.
- `src/styles.css`: responsive layout and motion, with reduced-motion support.
- `build.mjs`: static rendering using `@jarenjs/view` and build provenance.
- `docs.mjs`: repository discovery, Markdown component rendering, code/diagram
  plugins, source downloads and source-relative link rewriting.
- `src/docs-layout.mjs` and `src/docs.css`: the library and document reader.
- `src/docs-library.mjs`: full-text search and repository/topic filtering.
- `src/docs-client.mjs`: hydration, shareable search URLs and mobile navigation.

The library at `docs.html` discovers root Markdown plus Markdown under `docs/`,
`documents/` and `examples/` in Protosim and its pinned Protoduino submodule. It
also includes this website guide. `AGENTS.md`, dependency checkouts and hidden
directories are excluded. The library displays the versions from the root
`package.json` and the pinned Protoduino `library.properties`.
Adding a document within those locations automatically adds it on the next
build. Optional titles, summaries and stable route aliases live in `docs.mjs`.

Like JarenJS's own website, the reader uses `createMdComponent()` from
`@jarenjs/md/component`, with heading IDs, permalinks and syntax highlighting.
The public highlighter grammar extension adds C/C++ keywords. Mermaid fences
render to SVG through `@jarenjs/mermaid/plugin`, with `legacyLineBreaks: true`
for the literal `\n` label breaks used in the existing documents. All 13
scheduler diagrams render, including its nested `block-beta` diagram. Source
files are never modified.

Diagram text uses the renderer's default proportional font and matching layout
metrics. Do not override SVG text fonts, sizes, weights or letter spacing with
descendant CSS: that invalidates the precomputed label bounds. For a different
font, configure the plugin's documented `font` option and check the rendered
bounds in a browser. Wide diagrams scroll locally instead of shrinking to phone
width. The upstream [Protosim adoption guide](https://github.com/jklarenbeek/jarenjs/blob/52f16639004b1601407faef87aa5ef391f804662/components/mermaid/docs/PROTOSIM-ADOPTION.md)
documents the font contract and compatibility behavior.

Rendering happens at build time, so articles, diagrams, tables, section links
and repository navigation also work without JavaScript. The browser only
hydrates navigation and the searchable catalog. Search indexes Markdown body
text as well as titles, paths and summaries; its URL preserves the query and
filters. The report is indexed by title/summary. Relative Markdown and directory
README links stay in the reader, including links across the two repositories;
code links point to GitHub. Protoduino source links use the checked-out
library commit so the code matches the guide. Source archives without
Git metadata fall back to `main`. Images are copied locally when present. Each article
offers its verbatim Markdown download and a link to the source repository.

The technical report uses its four HTML source parts and offers the original
PDF. It is identified as a revision-specific review and proposal, not a feature
list. Roadmaps and historical session notes are also labeled separately.

The homepage features [protosim-circuit](../documents/circuits.md).
Define each recording in `circuitReplays` in `src/model.mjs`. Its key
selects a silent MP4 from `web/public/circuit-<key>.mp4`. Its poster
uses a screenshot published by the Markdown reader. Link each clip to
the steps for reproducing it. Native video controls keep playback
user-initiated. The first recording and all four guide links work with
JavaScript disabled.

The optional browser lab executes the simulator in WebAssembly. Homepage videos and command outputs are labeled
as examples; the command builder prepares commands to run locally. Target
selection prevents incompatible recipes, including AVR profiling on RP targets.
The default landing-page content and the documentation work without JavaScript; interactive
selectors, filters, copy buttons and the mobile menu require it.

## JarenJS source dependency

Only `@jarenjs/core`, `@jarenjs/view`, `@jarenjs/md` and `@jarenjs/mermaid` are linked as root npm
workspaces. These are the complete runtime dependency closure for this site.
All imports use their public package exports. `verifyJarenSources()` checks
every resolved dependency's real path and version before building, so a
registry fallback cannot silently replace the source checkout.

The root dependencies use `file:` paths into those workspaces. The Mermaid
integration uses JarenJS v0.275.1 at
`52f16639004b1601407faef87aa5ef391f804662` from upstream `main`.

JarenJS is shallow by default. Do not initialize its nested submodules: they
are upstream conformance corpora, not website dependencies. The site workflow
checks out `libraries/jarenjs` and `libraries/protoduino`, without the emulator
sources or nested JarenJS corpora.

To update JarenJS intentionally, fetch the desired commit in the submodule,
check it out, retain the root `file:` dependencies, run
`npm install --ignore-scripts`, and repeat the build and checks. Record the
gitlink together with both root package files. Never edit the submodule's source
for a website change.

## Verification and publishing

The tests cover recipe compatibility and finite budgets, switching targets,
search filtering, source-only Jaren resolution, verbatim Markdown downloads,
diagram/code rendering, bundled styles and every local asset, link and fragment.
The [IPC subscriptions](../libraries/protoduino/docs/messages.md) and
[PI control](../libraries/protoduino/docs/pi.md) guides have direct links on
the home page and search checks by API name. Browser review should also
cover mobile navigation, copy, target/task/platform changes, filtering, keyboard
focus, reduced motion and documentation tables.

The initial redesign was reviewed in the browser at 390 px, 768 px and the
desktop viewport. Target/task switching, example tabs, platform tabs, search
and empty results, mobile navigation, Escape handling and pause/resume were
exercised with no browser console errors. The copy action reported success;
the review browser's separate virtual clipboard could not verify a paste.
The expanded documentation library was reviewed at the same three widths:
full-text and combined filters, empty results and reset, bookmarked search,
Markdown links between guides, section anchors, diagram overflow and mobile
menu/Escape handling passed with no console errors or page-width overflow.

For the v0.275.1 Mermaid adoption, the scheduler was checked at 390, 768 and
1440 px. All 13 diagrams rendered, the ISR label used two lines, and 158 boxed
labels fit their shapes at each width (including diamond interiors). Text also
stayed within the SVG bounds, nested block containers rendered, and wide
diagrams scrolled locally without page-width overflow or console errors. The
upstream scheduler regression suite passed all seven tests; the consumer suite
also checks all 13 fences, line breaks and the three nested block containers.

The `.github/workflows/pages.yml` workflow builds, checks and publishes on a push
to `main`, or a manual dispatch. The repository must use GitHub Actions as its
Pages source. A local successful build does not itself publish the site.

Content sources: the root guides, `documents/report/part1.html` through
`part4.html`, `documents/checks/`, the current CLI in `src/protosim.c`, and the
pinned Protoduino README, all its Markdown documentation and example notes.

## Browser circuit campaign

CS31 and CS32 keep the desktop models, firmware and JSONL protocol.
The default documentation build still works without simulator toolchains.

For the full course, initialize all four pinned submodules. Use Linux with
the native simulator build dependencies, AVR GCC and binutils, the Pico
SDK 2.2.0 at `PICO_SDK_PATH`, Arm GNU 14.2, Arduino CLI 1.4.1 with the
arduino:avr 1.8.6 core, Node 24, Python 3 and Emscripten 7.0.5. Put
`upstream/emscripten` and `upstream/bin` from the SDK on PATH.

```sh
npm ci --ignore-scripts
bash web/engine/firmware.sh
make -C libraries/simavr/simavr -j4
make -j4 CC='gcc -ffp-contract=off' CIRCUIT=1 BRAMBLE=1
npm run lab:engine
python3 web/engine/pack.py --verify
node web/engine/verify.mjs
npm run lab:workbench
python3 web/engine/sources.py --workbench
PROTOSIM_PLAY=1 PROTOSIM_WORKBENCH=1 PROTOSIM_COMPILE=1 npm run site:build
npm run site:check
```

To rebuild a module from the accompanying source ZIP, run
`make -f web/engine/Makefile BRAMBLE=0` for AVR or use `BRAMBLE=1` for
the RP2-capable module. ANALOG, BUS, PIXELS and SD default to 1. A reduced
AVR course uses the AVR engine and `pack.py --avr-only`. The loader accepts
the lesson ELF program segments including EEPROM and fuses. It omits DWARF,
the debugger and native terminal endpoints. Do not mix prebuilt sketches
from a different revision. The compiler inputs are pinned by the Pages job.

Build the reference worker in a fresh checkout. Disabling fused multiply-add
keeps the reference solver's rounding identical to WebAssembly on x86-64-v3.

CS34–CS37 separate the JarenJS interface from the engine. The SVG board
and Canvas instruments consume the same version 0.1 documents and 0.2
traces as the desktop. A future Clay front end can call the same session
adapter or implement its message protocol. A live worker advances one
batch per acknowledgement. A paused or hidden tab cannot queue an
unbounded stream of samples. The browser keeps 16,384 samples, 2,048
peripheral events and the most recent 16,384 UART bytes. The text view
has a 24-line screen with 200 lines of scrollback. For device histories
longer than the buffer, restart with a shorter run.

CS38 is opt-in. Omit `PROTOSIM_COMPILE` for prebuilt firmware only.
The optional compiler worker downloads
[@horang-corp/avr-gcc-wasm 0.2.0](https://github.com/horang-corp/avr-gcc-wasm)
from npm on request. The browser checks the compressed archive's SHA-512
before opening it. Tool binaries stay out of Pages. See the upstream
[component notices](https://github.com/horang-corp/avr-gcc-wasm/blob/main/THIRD_PARTY_NOTICES.md).
A separate worker runs the C++ compiler, assembler and linker with
an in-memory filesystem and a 90-second limit. Each simulation consumes
the resulting ELF through the same session API. Links cannot trigger a
build or supply code.

For browser acceptance, start `PROTOSIM_PLAY=1 PROTOSIM_COMPILE=1 npm run site:dev`
in one terminal. With Chrome and playwright-core available, run
`node web/test/browser.mjs --all --compile` in another. Set
`PLAYWRIGHT_MODULE` to an external installation's absolute index.mjs path
if needed. Set `PROTOSIM_SITE` to a different base URL with a trailing
slash to test a deployment. Omit `--all` for a short run or `--compile`
to skip the external download. The tests cover phone layout, editing,
sharing, UART input and the effect of changing the capacitor.

### Shared editing engine

`npm run lab:engine` also builds `editor.mjs` and `editor.wasm`.
For a faster editor-only rebuild use
`make -f web/engine/Makefile web-editor`. Run
`node web/test/lab.test.mjs` after building it. The tests that exercise
WebAssembly skip in a documentation-only checkout. The editor uses the
same circuit parser, edit commands, defaults, terminal and measurements
as the desktop application. It runs independently of the simulation worker.

### Optional Workbench profile

CS44–CS47 add a lazy desktop view. Install Meson 1.9.1, Ninja, pkg-config,
curl and GNU tar before the full build above. For Learn alone, skip
`lab:workbench`, omit `--workbench` and leave `PROTOSIM_WORKBENCH` unset.
Both interfaces use the same worker. Workbench creates an SDL3 offscreen
window, feeds DOM input to the native SDL handlers, and blits the Cairo
surface to a canvas. A single WebAssembly editor owns both undo stacks.
Only the view and its bounded recording are released on a mode change.
The graphics module stays available for reuse during the page lifetime.

The page footer links the engine and optional graphics source archives.
Extract both at the project root. `npm run lab:workbench` builds and
relinks with static Pixman and Cairo from `build/workbench`, or a directory
selected by `WORKBENCH_DEPS`. For a modified Cairo build, unpack its tarball
there, edit the source tree and rerun the target. Emscripten 7.0.5 supplies
the SDL3, FreeType and zlib ports. Their source archives are included
alongside the notices. The build embeds DejaVu Sans, Bold and Mono.
Portions of the software are copyright © The FreeType Project
(https://www.freetype.org/). All rights reserved.

Run `node web/test/workbench.mjs` with the same Playwright configuration
as the Learn test. Add `--all` for every lesson. The default is Chrome.
Set `PROTOSIM_BROWSER=firefox` or `webkit` and, if needed, set
`PROTOSIM_BROWSER_PATH` to an installed Playwright executable.

### Native parity and agent integrations

CS48 compares command outcomes and serialized circuit bytes with the
native C implementation. After packaging the lessons, run
`make -f web/engine/Makefile check-web-edits`. This also checks the
compressed module sizes. Run `node web/engine/verify.mjs` separately to
compare UART and circuit traces against the native reference recordings.

CS49 publishes [the editing API](../documents/circuit-api.md) in both lab
profiles. `web-editor` creates `build/web/api.mjs` for local tools.
`npm run site:check` exercises the stable entry point in a built lab and
uses the pinned Flow and validation sources. With MCP dependencies installed,
`npm --prefix mcp-server test` exercises the optional editing tool when
the local module exists and checks default behavior separately.
