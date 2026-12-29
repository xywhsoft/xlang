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
  const mode = page.getByRole('combobox', { name: '运行方式' });
  const command = page.locator('#view pre').first();
  const copy = page.locator('#view .bar button').first();
  const search = page.locator('#q');
  const original = host === 'Win32' ? 'win_x64' : host === 'Linux x86_64' ? 'linux_x64' : index;
  const other = original === 'win_x64' ? 'linux_x64' : 'win_x64';
  async function verify(platform, path, build = false) {
    const win = platform === 'win_x64';
    const stem = path.replace(/^extlibs\//, '').replace('/examples/', '-').replaceAll('/', '-').replace(/\.xl$/, '');
    const image = win ? '.\\xrt-' + stem + '.exe' : './xrt-' + stem;
    const xl = win ? '.\\xl.exe' : './xl';
    const expected = build
      ? xl + ' build ' + path + ' -o ' + image + (win ? '; if ($?) { ' + image + ' }' : ' && ' + image)
      : xl + ' run ' + path;
    assert.equal(await target.inputValue(), platform);
    assert.equal(await mode.inputValue(), build ? 'build' : 'run');
    assert.equal(await command.textContent(), expected);
    assert.equal(await page.getByText(/独立程序写入当前目录/).isVisible(), build);
    assert.equal(await page.getByText(/请使用 PowerShell/).isVisible(), build && win);
    await copy.click();
    assert.equal(await page.evaluate(() => window.copied), expected);
    assert.ok(await page.locator('#view').evaluate(el => el.scrollWidth <= el.clientWidth));
    assert.ok((await page.locator('#version').textContent()).includes(index));
  }
  const starters = page.getByRole('button', { name: '每包一例' });
  await starters.click();
  assert.equal(await starters.getAttribute('aria-pressed'), 'true');
  assert.equal(await page.locator('#list button').count(), 25);
  const packages = await page.locator('#list small').allTextContents();
  assert.equal(new Set(packages.map(label => label.split('  ·  ')[0])).size, 25);
  await page.locator('#pkg').selectOption('xhttp');
  assert.equal(await page.locator('#list button').count(), 1);
  const starter = await page.locator('#view h1').textContent();
  if (starter === 'append_query_safely.xl') {
    await search.fill('accepted 13 20');
    await verify(original, 'extlibs/xhttp/examples/' + starter);
  }
  await search.fill('missing-quick-start-no-match');
  assert.equal(await page.locator('#list button').count(), 0);
  await page.locator('#reset').click();
  assert.equal(await page.locator('#list button').count(), 25);
  await page.locator('#api').click();
  assert.equal(await starters.getAttribute('aria-pressed'), 'false');
  await page.locator('#demos').click();
  assert.equal(await page.locator('#list button').count(), 50);

  const path = 'extlibs/xhttp/examples/query_buffer.xl';
  await search.fill(path);
  await verify(original, path);
  await target.selectOption(other);
  await verify(other, path);
  await mode.selectOption('build');
  await verify(other, path, true);
  await target.selectOption(original);
  await verify(original, path, true);
  await page.locator('#api').click();
  assert.equal(await mode.count(), 0);
  assert.equal(await target.count(), 0);
  await page.locator('#demos').click();
  const next = 'extlibs/xhttp/examples/repeated_query_params.xl';
  await search.fill(next);
  await verify(original, next, true);
  await target.selectOption(other);
  await verify(other, next, true);
  await mode.selectOption('run');
  await verify(other, next);
  await target.selectOption(original);
  await verify(original, next);
  await search.fill('extlibs/xacme/examples/read_account.xl');
  assert.ok(await page.getByText(/先按源码说明设置 XACME_STORE_ROOT/).isVisible());
  const helper = await page.evaluate(() =>
    JSON.parse(document.querySelector('#records').textContent).examples.find(row => row[4] === null)[1]);
  await search.fill(helper);
  await page.getByRole('button', { name: /辅助源码/ }).first().click();
  assert.equal(await target.count(), 0);
  assert.equal(await mode.count(), 0);
  assert.deepEqual(errors, []);
  await page.close();
  console.log(host, width, index, 'passed');
}

async function main() {
  const url = pathToFileURL(resolve(process.argv[2])).href;
  const browser = await chromium.launch({ executablePath: process.argv[3] });
  try {
    for (const [host, width] of [['Linux x86_64', 320], ['Linux x86_64', 390], ['Win32', 1280], ['unknown', 800]]) {
      await check(browser, url, host, width);
    }
  } finally {
    await browser.close();
  }
}

main().catch(error => { console.error(error); process.exitCode = 1; });
