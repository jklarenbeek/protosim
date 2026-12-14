// Optional acceptance test. Serve the full Pages profile first.
import assert from 'node:assert/strict';
const name = process.env.PROTOSIM_BROWSER || 'chromium';
const browsers = await import(process.env.PLAYWRIGHT_MODULE || 'playwright-core');
const root = new URL(process.env.PROTOSIM_SITE || 'http://127.0.0.1:4173/protosim/');
const browser = await browsers[name].launch({
  ...(name === 'chromium' ? { channel: 'chrome', chromiumSandbox: true } : {}),
  executablePath: process.env.PROTOSIM_BROWSER_PATH,
});
const errors = [];
const devices = { reducedMotion: 'reduce', deviceScaleFactor: 1 };
const make = async (options) => {
  const page = await browser.newPage({ ...devices, ...options });
  page.on('pageerror', (err) => errors.push(err.message));
  return page;
};
const url = (lesson, mode = true) =>
  new URL('play.html?lesson=' + lesson + (mode ? '&mode=workbench' : ''), root).href;
async function wait(page, match = 'Complete') {
  await page.waitForFunction(
    (word) =>
      document.querySelector('#state.error') ||
      document.getElementById('state')?.textContent.includes(word) ||
      document.getElementById('fileStatus')?.textContent.includes('unavailable'),
    match,
    { timeout: 95000 },
  );
  assert.equal(await page.locator('#state.error').count(), 0, await page.locator('#state').textContent());
  assert.ok(
    (await page.locator('#state').textContent()).includes(match),
    await page.locator('#fileStatus').textContent(),
  );
}
try {
  const page = await make({ viewport: { width: 1376, height: 990 } });
  let downloads = 0;
  page.on('request', (req) => {
    if (req.url().endsWith('/workbench.wasm')) downloads++;
  });
  const id = (name) => page.locator('#' + name);
  const surface = id('desktop');
  const get = async (name) => +(await surface.getAttribute('data-' + name));
  await page.goto(url('feedback', false));
  await wait(page, 'simulated');
  assert.equal(downloads, 0, 'Learn must stay lightweight');
  const full = (await id('catalog').evaluate((el) => JSON.parse(el.textContent))).length === 106;
  await page.locator('#settings input').first().fill('220');
  await page.getByRole('button', { name: 'Run with changes' }).click();
  await wait(page, 'simulated');
  assert.match(await id('stats').textContent(), /3 ↑/);
  const start = performance.now();
  await id('workbench').click();
  await wait(page);
  assert.equal(await get('samples'), 806);
  // Reduced motion holds a still image, with no background repaints.
  assert.ok((await get('memory')) <= 64 * 1024 * 1024);
  assert.equal(
    await page.evaluate(async () => {
      const target = document.getElementById('desktop').getContext('2d');
      const original = target.putImageData;
      let frames = 0;
      target.putImageData = function (...args) {
        frames++;
        return original.apply(this, args);
      };
      try {
        for (let i = 0; i < 6; i++) await new Promise(requestAnimationFrame);
        return frames;
      } finally {
        target.putImageData = original;
      }
    }),
    0,
  );
  console.log(
    'Workbench first run',
    Math.round(performance.now() - start),
    'ms, renderer heap',
    await get('memory'),
  );
  await id('wbUndo').click();
  await wait(page);
  assert.equal(await get('samples'), 812);
  await id('wbRedo').click();
  await wait(page);
  assert.equal(await get('samples'), 806);
  const at = (x, y) => surface.click({ position: { x: x * 0.96, y: y * 0.96 } });
  // C1 on the desktop grid and the value field in the inspector.
  await at(777, 424);
  await at(1120, 255);
  await id('wbText').waitFor();
  await page.keyboard.type('1e-7');
  await page.keyboard.press('Enter');
  await wait(page);
  assert.equal(await get('samples'), 812);
  await id('learn').click();
  await wait(page, 'simulated');
  assert.match(await id('stats').textContent(), /6 ↑/);
  await id('workbench').click();
  await wait(page);
  assert.equal(downloads, 1);
  // Drag one grid square. A layout edit must retain all samples.
  await surface.scrollIntoViewIfNeeded();
  const box = await surface.boundingBox();
  await page.mouse.move(box.x + 274 * 0.96, box.y + 256 * 0.96);
  await page.mouse.down();
  await page.mouse.move(box.x + 358 * 0.96, box.y + 256 * 0.96, { steps: 4 });
  await page.mouse.up();
  await wait(page, 'Edited');
  assert.equal(await get('samples'), 812);
  await page.locator('#files summary').click();
  await id('share').click();
  await id('link').waitFor();
  const shared = new URL(await id('link').inputValue());
  assert.equal(shared.searchParams.get('mode'), 'workbench');
  assert.equal(JSON.parse(decodeURIComponent(shared.hash.slice(3))).components.PB1.x, 2);
  await page.locator('#files summary').click();
  await surface.hover();
  await page.mouse.wheel(0, -100);
  await page.waitForFunction(() => +document.getElementById('desktop').dataset.zoom > 1);
  await surface.press('Control+z');
  await surface.press('Control+z');
  await wait(page);
  assert.equal(await get('samples'), 806);
  await id('learn').click();
  await wait(page, 'simulated');
  assert.match(await id('stats').textContent(), /3 ↑/);
  for (const lesson of ['uart_echo', ...(full ? ['rp-uart_echo'] : [])]) {
    await page.goto(url(lesson));
    await wait(page);
    await surface.press('F2');
    await surface.press('F3');
    if (lesson === 'uart_echo') await surface.press('!');
    const screen = (word) =>
      page.waitForFunction(
        (text) => document.getElementById('wbScreen').textContent.toLowerCase().includes(text),
        word,
      );
    await screen('ready');
    await surface.evaluate((element) => {
      const event = new Event('paste', { cancelable: true });
      Object.defineProperty(event, 'clipboardData', { value: { getData: () => 'Blue!' } });
      element.dispatchEvent(event);
    });
    await surface.press('Enter');
    await screen('blue!');
    await id('wbLink').click();
    assert.equal(await id('wbLink').textContent(), 'Connect');
    console.log(lesson, 'terminal OK');
  }
  if (name === 'chromium') {
    const phone = await make({ viewport: { width: 390, height: 700 }, isMobile: true, hasTouch: true });
    await phone.goto(url('feedback'));
    await wait(phone);
    const canvas = phone.locator('#desktop');
    const size = await canvas.boundingBox();
    assert.ok(size.width <= 390);
    const touch = (x, y) =>
      canvas.tap({ position: { x: (x * size.width) / 1250, y: (y * size.height) / 820 } });
    await touch(777, 424);
    await touch(1120, 255);
    await phone.locator('#wbText').fill('2.2e-7');
    await phone.locator('#wbInput button').tap();
    await wait(phone);
    assert.equal(await canvas.getAttribute('data-samples'), '806');
    await phone.locator('#wbFit').tap();
    assert.ok(await phone.evaluate(() => document.documentElement.scrollWidth <= innerWidth));
    await phone.close();
  }
  if (process.argv.includes('--all')) {
    const rows = await id('catalog').evaluate((el) => JSON.parse(el.textContent));
    let peak = 0;
    for (const entry of rows) {
      await page.goto(url(entry.id));
      await wait(page);
      assert.ok((await get('samples')) > 0, entry.id);
      peak = Math.max(peak, await get('memory'));
    }
    console.log('Ran', rows.length, 'lessons, peak renderer heap', peak);
  }
  assert.deepEqual(errors, []);
  console.log(name, 'Workbench checks passed');
} finally {
  await browser.close();
}
