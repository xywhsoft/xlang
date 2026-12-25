// Run with Node and Playwright, passing a generated full XRT manual and optionally a Chromium executable.
const assert = require('node:assert/strict');
const { resolve } = require('node:path');
const { pathToFileURL } = require('node:url');
const { chromium } = require('playwright');

async function check(browser, url, host, width) {
  const page = await browser.newPage({ viewport: { width, height: 820 }, offline: true });
  const errors = [];
  page.on('pageerror', error => errors.push(error.message));
  await page.addInitScript(platform => {
    Object.defineProperties(navigator, {
      userAgentData: { value: undefined },
      platform: { value: platform },
      clipboard: { value: { writeText: async text => { window.copied = text; } } }
    });
  }, host);
  await page.goto(url);
  const index = await page.evaluate(() => JSON.parse(document.querySelector('#records').textContent).platform);
  const target = page.getByRole('combobox', { name: '命令运行平台' });
  const command = page.locator('#view pre').first();
  const copy = page.locator('#view .bar button').first();
  const search = page.locator('#q');
  const original = host === 'Win32' ? 'win_x64' : host === 'Linux x86_64' ? 'linux_x64' : index;
  const other = original === 'win_x64' ? 'linux_x64' : 'win_x64';
  async function verify(platform, path) {
    const expected = (platform === 'win_x64' ? '.\\xl.exe run ' : './xl run ') + path;
    assert.equal(await target.inputValue(), platform);
    assert.equal(await command.textContent(), expected);
    await copy.click();
    assert.equal(await page.evaluate(() => window.copied), expected);
    assert.ok(await page.locator('#view').evaluate(el => el.scrollWidth <= el.clientWidth));
    assert.ok((await page.locator('#version').textContent()).includes(index));
  }
  const path = 'extlibs/xhttp/examples/query_buffer.xl';
  await search.fill(path);
  await verify(original, path);
  await target.selectOption(other);
  await verify(other, path);
  await page.locator('#api').click();
  assert.equal(await target.count(), 0);
  await page.locator('#demos').click();
  const next = 'extlibs/xhttp/examples/repeated_query_params.xl';
  await search.fill(next);
  await verify(other, next);
  await target.selectOption(original);
  await verify(original, next);
  const helper = await page.evaluate(() =>
    JSON.parse(document.querySelector('#records').textContent).examples.find(row => row[4] === null)[1]);
  await search.fill(helper);
  await page.getByRole('button', { name: /辅助源码/ }).first().click();
  assert.equal(await target.count(), 0);
  assert.deepEqual(errors, []);
  await page.close();
  console.log(host, width, index, 'passed');
}

async function main() {
  const url = pathToFileURL(resolve(process.argv[2])).href;
  const browser = await chromium.launch({ executablePath: process.argv[3] });
  try {
    for (const [host, width] of [['Linux x86_64', 390], ['Win32', 1280], ['unknown', 800]]) {
      await check(browser, url, host, width);
    }
  } finally {
    await browser.close();
  }
}

main().catch(error => { console.error(error); process.exitCode = 1; });
