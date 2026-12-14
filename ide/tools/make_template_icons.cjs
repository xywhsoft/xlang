// Developer tool only. Requires Playwright with Chromium or a local Chrome.
const { chromium } = require('playwright');
const fs = require('node:fs');
const path = require('node:path');
const directory = process.argv[2];

(async () => {
    const browser = await chromium.launch(process.env.CHROME_BIN ?
        { executablePath: process.env.CHROME_BIN } : {});
    try {
        const page = await browser.newPage({ viewport: { width: 384, height: 288 } });
        await page.setContent('<style>body{margin:0}img{width:384px;height:288px}</style><img>');
        for (const name of fs.readdirSync(directory).sort()) {
            if (!name.endsWith('.svg') || name.startsWith('tree-')) continue;
            const svg = fs.readFileSync(path.join(directory, name));
            await page.locator('img').evaluate(async (image, url) => {
                image.src = url;
                await image.decode();
            }, 'data:image/svg+xml;base64,' + svg.toString('base64'));
            const png = path.join(directory, name.replace(/\.svg$/, '.png'));
            await page.screenshot({ path: png, omitBackground: true });
            console.log(png);
        }
    } finally {
        await browser.close();
    }
})().catch(error => { console.error(error); process.exitCode = 1; });
