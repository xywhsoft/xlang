// Development-only reference. Neither xlang package loads Node or Playwright.
const { chromium } = require('playwright');
const fs = require('node:fs');

async function main() {
  const browser = await chromium.connectOverCDP('http://127.0.0.1:' + process.env.XCDP_TEST_PORT);
  try {
    const context = await browser.newContext({viewport: {width: 800, height: 600}, deviceScaleFactor: 1});
    const page = await context.newPage();
    await page.goto(process.env.XBOT_WEB_ORIGIN + '/cart');
    const save = page.waitForResponse(r => r.request().method() === 'POST' && new URL(r.url()).pathname === '/api/save');
    await page.getByRole('button', {name: '加入购物车'}).click();
    const status = (await save).status();
    const counter = page.getByTestId('cart-count');
    await page.waitForFunction(() => document.querySelector('output')?.textContent === '1');
    const count = await counter.textContent();

    const html = fs.readFileSync('lib/bindings/xbot.web/test/cart.html');
    await page.goto('data:text/html;base64,' + html.toString('base64'));
    await page.evaluate(() => {
      prepareCart();
      globalThis.edits = 0;
      document.querySelector('#user').oninput = () => edits++;
    });
    const button = page.getByRole('button', {name: '加入购物车'});
    await button.click();
    await page.waitForFunction(() => document.querySelector('output')?.textContent === '1');
    await page.getByLabel('姓名').fill('中文 xbot');
    await page.getByRole('checkbox', {name: '确认'}).check();
    let strict = '', mask = '', missing = '';
    try {
      await page.locator('input').click();
    } catch (e) {
      if (/strict mode violation/i.test(e.message)) strict = 'strict';
    }
    await page.evaluate(() => {document.querySelector('.loading-mask').hidden = false});
    try {
      await button.click({timeout: 1800});
    } catch (e) {
      if (e.name === 'TimeoutError' && /intercepts pointer events/.test(e.message)) mask = 'obscured';
    }
    try {
      await page.locator('.absent').click({timeout: 1200});
    } catch (e) {
      if (e.name === 'TimeoutError' && /waiting for locator/.test(e.message)) missing = 'absent';
    }
    const result = await page.evaluate(() => ({
      title: document.title, clicks: changes, edits, value: document.querySelector('#user').value,
      checked: document.querySelector('[type=checkbox]').checked, width: innerWidth, height: innerHeight,
    }));
    Object.assign(result, {shadow: await page.getByTestId('shadow').textContent(),
      strict, mask, missing, count, status, browser: browser.version()});
    fs.writeFileSync(process.env.XBOT_WEB_RESULT, JSON.stringify(result));
    console.log('Playwright', require('playwright/package.json').version);
    await context.close();
  } finally {
    await browser.close();
  }
}

main().catch(error => {console.error(error); process.exitCode = 1;});
