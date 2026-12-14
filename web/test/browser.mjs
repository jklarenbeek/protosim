// Optional browser acceptance test. Serve the full lab in another process.
// Only --compile opts in to the external compiler package download.
import assert from 'node:assert/strict';
const { chromium } = await import(process.env.PLAYWRIGHT_MODULE || 'playwright-core');
const root = new URL(process.env.PROTOSIM_SITE || 'http://127.0.0.1:4173/protosim/');
const flags = new Set(process.argv.slice(2));
const browser = await chromium.launch({ channel: 'chrome', chromiumSandbox: true });
try {
  const page = await browser.newPage({
    viewport: { width: 390, height: 690 },
    isMobile: true,
    hasTouch: true,
    reducedMotion: 'reduce',
  });
  const errors = [],
    downloads = [];
  page.on('pageerror', (err) => errors.push(err.message));
  page.context().on('request', (req) => {
    if (new URL(req.url()).hostname === 'registry.npmjs.org') downloads.push(req.method());
  });
  const id = (name) => page.locator('#' + name);
  const wait = async () => {
    await page.waitForFunction(
      () =>
        document.querySelector('#state.error') ||
        document.getElementById('state')?.textContent.includes('simulated'),
      null,
      { timeout: 95000 },
    );
    assert.equal(await page.locator('#state.error').count(), 0, await id('state').textContent());
    assert.ok(
      await page.evaluate(() => document.documentElement.scrollWidth <= innerWidth),
      'Horizontal overflow at ' + page.url(),
    );
  };
  const open = async (lesson) => {
    await page.goto(new URL('play.html?lesson=' + lesson, root).href);
    await wait();
  };
  await page.goto(new URL('circuit-lessons.html', root).href);
  const urls = await page
    .locator('a.doc-play')
    .evaluateAll((nodes) => [...new Set(nodes.map((a) => a.href))]);
  assert.ok([84, 106].includes(urls.length), 'Incomplete guide');
  if (flags.has('--all')) {
    for (const url of urls) {
      await page.goto(url);
      await wait();
    }
    console.log('Played', urls.length, 'lessons');
  }
  await open('feedback');
  assert.match(await id('stats').textContent(), /6 ↑/);
  await page.locator('#settings input').first().fill('220');
  await page.getByRole('button', { name: 'Run with changes' }).tap();
  await wait();
  assert.match(await id('stats').textContent(), /3 ↑/);
  await id('edit').tap();
  await id('kind').selectOption('lamp');
  await id('add').tap();
  for (const part of ['PB1', 'lamp1'])
    await page.getByRole('button', { name: part + ' terminal a', exact: true }).tap();
  assert.equal(await page.getByLabel('Net · a').inputValue(), 'drive');
  await id('undo').tap();
  assert.equal(await page.getByLabel('Net · a').inputValue(), 'net1');
  await id('redo').tap();
  await page.locator('#files summary').tap();
  await id('share').tap();
  await id('link').waitFor();
  const shared = await id('link').inputValue();
  await page.goto('about:blank');
  await page.goto(shared);
  await wait();
  assert.equal(await page.locator('[data-part="lamp1"]').count(), 1);
  assert.deepEqual(downloads, []);
  if (flags.has('--compile')) {
    await open('feedback');
    await page.locator('#compiler summary').tap();
    await id('code').fill(
      '#include <Arduino.h>\nvoid setup(){Serial.begin(115200);Serial.println("Hola");}\nvoid loop(){}',
    );
    await id('compile').tap();
    await page.waitForFunction(() => !document.getElementById('code').readOnly, null, { timeout: 95000 });
    assert.match(await id('compilerLog').textContent(), /Compiled/);
    await wait();
    assert.match(await id('uart').textContent(), /Hola/);
    await id('bundled').tap();
    await wait();
    assert.match(await id('stats').textContent(), /6 ↑/);
  }
  for (const lesson of ['uart_echo', ...(urls.length === 106 ? ['rp-uart_echo'] : [])]) {
    await open(lesson);
    await id('connect').tap();
    await page.waitForFunction(() => !document.getElementById('send').disabled);
    // The AVR sketch consumes the first character before printing Ready.
    if (lesson === 'uart_echo') await id('uart').press('!');
    await page.waitForFunction(() =>
      document.getElementById('uart').textContent.toLowerCase().includes('ready'),
    );
    await id('serial').fill('!Blue!');
    await id('send').tap();
    await page.waitForFunction(() =>
      document.getElementById('uart').textContent.toLowerCase().includes('blue!'),
    );
    await id('pause').tap();
    assert.equal(await id('pause').innerText(), 'Resume');
    await id('connect').tap();
  }
  assert.deepEqual(errors, []);
  console.log('Browser checks passed');
} finally {
  await browser.close();
}
