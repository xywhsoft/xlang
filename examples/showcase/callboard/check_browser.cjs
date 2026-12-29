const {chromium}=require(process.env.SHOWCASE_PLAYWRIGHT || 'playwright')
const assert=require('node:assert/strict')
async function test(){
    const browser=await chromium.launch({executablePath:process.env.XCDP_BROWSER,headless:true})
    try {
        const desk=await browser.newPage({viewport:{width:390,height:800}})
        const screen=await browser.newPage()
        const url='http://127.0.0.1:'+process.argv[2]
        await Promise.all([desk.goto(url),screen.goto(url)])
        await desk.click('#issue')
        await screen.waitForFunction(()=>document.querySelector('#waiting').textContent==='1')
        await desk.fill('#ticket','003')
        assert.equal(await desk.innerText('#position'),'前面等候 0 人')
        await screen.click('#next')
        await desk.waitForFunction(()=>document.querySelector('#waiting').textContent==='0')
        assert.equal(await desk.innerText('#position'),'请到服务台')
        assert.equal(await desk.innerText('#recent'),'003 · 002 · 001')
        await desk.reload()
        await desk.getByText('请到服务台',{exact:true}).waitFor()
        assert.equal(await desk.inputValue('#ticket'),'003')
        assert.equal(await screen.inputValue('#ticket'),'')
        assert.ok(await desk.isDisabled('#next'))
        assert.ok(await desk.evaluate(()=>document.documentElement.scrollWidth<=innerWidth))
        console.log('callboard browser OK')
    } finally { await browser.close() }
}
test().catch(e=>{console.error(e);process.exitCode=1})
