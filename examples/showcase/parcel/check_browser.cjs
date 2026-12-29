const {chromium}=require(process.env.SHOWCASE_PLAYWRIGHT || 'playwright')
const assert=require('node:assert/strict')
const fs=require('node:fs')
async function test(){
    const browser=await chromium.launch({headless:true,executablePath:process.env.XCDP_BROWSER})
    try {
        const page=await browser.newPage({viewport:{width:390,height:830}})
        await page.goto('http://127.0.0.1:'+process.argv[2])
        const sample={name:'样本.bin',mimeType:'application/octet-stream',buffer:Buffer.alloc(145001,79)}
        await page.setInputFiles('#file',{...sample,buffer:Buffer.alloc(0)})
        assert.ok(await page.isDisabled('#start'))
        await page.setInputFiles('#file',sample)
        let puts=0
        await page.route('**/files/**',async route=>{
            if(route.request().method()==='PUT'&&++puts===1)await page.click('#pause')
            await route.continue()
        })
        await page.click('#start')
        await page.getByText(/已暂停.*65536/).waitFor()
        await page.reload()
        await page.setInputFiles('#file',sample)
        await page.click('#start')
        await page.waitForSelector('#get')
        assert.equal(puts,3)
        assert.ok(await page.isDisabled('#start'))
        const [download]=await Promise.all([page.waitForEvent('download'),page.click('#get')])
        assert.deepEqual(fs.readFileSync(await download.path()),sample.buffer)
        assert.ok(await page.evaluate(()=>document.documentElement.scrollWidth<=innerWidth))
        console.log('parcel browser OK')
    } finally {await browser.close()}
}
test().catch(e=>{console.error(e);process.exitCode=1})
