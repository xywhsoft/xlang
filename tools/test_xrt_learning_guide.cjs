// Run with Node, Playwright and a generated offline XRT lesson guide.
const assert = require('node:assert/strict');
const path = require('node:path');
const { pathToFileURL } = require('node:url');
const { chromium } = require('playwright');

async function check(browser, file, width) {
  const page = await browser.newPage({ offline: true, viewport: { width, height: 860 } });
  const failures = [];
  page.on('pageerror', error => failures.push(error.message));
  page.on('request', req => { if (!req.url().startsWith('file:')) failures.push(req.url()); });
  await page.addInitScript(() => {
    Object.defineProperty(navigator, 'clipboard', {
      value: { writeText: async value => { window.copied = value; } }
    });
  });
  await page.goto(pathToFileURL(path.resolve(file)).href);
  const entries = await page.locator('#courses').evaluate(el => JSON.parse(el.textContent).lessons);
  const packages = new Set(entries.map(row => row.package));
  const mobile = width <= 840;
  assert.equal(await page.locator('.item').count(), entries.length);
  assert.equal(await page.locator('#packages option').count(), packages.size + 1);
  assert(await page.locator('#prev').isDisabled());
  let companions = 0;
  for (const [i, row] of entries.entries()) {
    assert.equal(await page.locator('h1').textContent(), row.title);
    assert.equal(await page.locator('#command').textContent(), row.command);
    assert.equal(await page.locator('#output').textContent(), row.stdout);
    const files = Object.entries(row.files);
    assert.equal(await page.locator('#files button').count(), files.length);
    for (const [j, [name, code]] of files.entries()) {
      const tab = page.locator('#files button').nth(j);
      assert.equal(await tab.textContent(), name);
      if (j > 0) {
        companions++;
        await tab.click();
      }
      assert.equal(await page.locator('#code').textContent(), code);
      if (i === 0 || j > 0) {
        await page.locator('#copyCode').click();
        assert.equal(await page.evaluate(() => window.copied), code);
      }
    }
    assert(await page.evaluate(() => document.documentElement.scrollWidth <= innerWidth));
    if (mobile) {
      for (const selector of ['#code', '#files', '#command']) {
        assert(await page.locator(selector).evaluate(node => node.scrollWidth <= node.clientWidth + 1), selector);
      }
    }
    if (i + 1 < entries.length) await page.locator('#next').click();
  }
  assert(await page.locator('#next').isDisabled());
  if (mobile) await page.locator('#mobile').click();
  const query = page.getByRole('searchbox', { name: '搜索课程' });
  await query.fill('no-such-lesson-404');
  assert(await page.locator('#empty').isVisible());
  await page.locator('#reset').click();
  for (const name of packages) {
    await page.locator('#packages').selectOption(name);
    assert.equal(await page.locator('.item').count(), entries.filter(row => row.package === name).length);
  }
  await page.locator('#packages').selectOption('');
  await query.fill('withengine');
  assert.equal(await page.locator('.item').count(), 1);
  await page.locator('.item').first().click();
  assert.equal(await page.locator('#side').isVisible(), !mobile);
  await page.locator('#copy').click();
  assert.equal(await page.evaluate(() => window.copied), await page.locator('#command').textContent());
  await page.evaluate(() => { navigator.clipboard.writeText = async () => { throw Error('disabled'); }; });
  await page.locator('#copy').click();
  assert.equal(await page.evaluate(() => getSelection().toString()), await page.locator('#command').textContent());
  assert.deepEqual(failures, []);
  console.log(width, entries.length, 'lessons', companions, 'companions', packages.size, 'packages');
  await page.close();
}

(async () => {
  const browser = await chromium.launch({ executablePath: process.argv[3] || undefined });
  try {
    for (const width of [1300, 390]) await check(browser, process.argv[2], width);
  } finally {
    await browser.close();
  }
})().catch(error => { console.error(error); process.exitCode = 1; });
