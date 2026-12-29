const {chromium}=require(process.env.SHOWCASE_PLAYWRIGHT||'playwright')
const assert=require('node:assert/strict')
const {execFileSync}=require('node:child_process')
async function test(){
    const [port,exe]=process.argv.slice(2)
    const browser=await chromium.launch({headless:true,executablePath:process.env.XCDP_BROWSER})
    try{
        const errors=[]
        const a=await browser.newPage({viewport:{width:390,height:810}}), b=await browser.newPage()
        const url='http://127.0.0.1:'+port
        for(const page of [a,b]){
            page.on('pageerror',e=>errors.push(e.message))
            await page.goto(url)
            await page.waitForSelector('tr.leader')
            assert.equal(await page.locator('tr.leader').count(),2)
            assert.ok(await page.evaluate(()=>document.documentElement.scrollWidth<=innerWidth))
        }
        await a.fill('#bib','301')
        assert.match(await a.innerText('#detail'),/1 轮 13\.000 · 2 轮 — .*落后 2\.800 秒/)
        await a.click('#pause')
        const text=execFileSync(exe,['finish',port,'301','2','9801'],{encoding:'utf8',windowsHide:true,timeout:20000})
        assert.equal(JSON.parse(text).status,'stored')
        await b.waitForFunction(()=>document.querySelector('#fast').textContent==='9.801')
        assert.equal(await a.innerText('#fast'),'10.200')
        await a.click('#pause')
        await a.waitForFunction(()=>document.querySelector('#fast').textContent==='9.801')
        assert.equal(await a.locator('tr.leader td').nth(1).innerText(),'#301')
        assert.match(await a.innerText('#detail'),/2 轮 9\.801 .*领先/)
        assert.deepEqual(errors,[])
        console.log('finishline browser OK')
    }finally{await browser.close()}
}
test().catch(e=>{console.error(e);process.exitCode=1})
