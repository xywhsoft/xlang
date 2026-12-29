// Exercise the live xs instance, including contention for the same SQLite row.
const assert = require("node:assert/strict")
const fs = require("node:fs")
const os = require("node:os")
const path = require("node:path")
const {spawn} = require("node:child_process")
const {once} = require("node:events")
const {chromium} = require(process.argv[4] || "playwright")

async function test() {
    const xl = path.resolve(process.argv[2])
    const packages = path.join(path.dirname(xl),"examples/network/.xlang/pm/blog.xlp/win_x64")
    const work = fs.mkdtempSync(path.join(os.tmpdir(),"showcase-seat-"))
    const child = spawn(xl,["run",path.join(__dirname,"seat.xlp"),"--extlibs",packages,"--","0","预约.sqlite"],
        {cwd:work,windowsHide:true})
    const closed = once(child,"close").catch(()=>{})
    let browser, log=""
    try {
        const url = await new Promise((resolve,reject)=>{
            const timer=setTimeout(()=>reject(Error("seat startup timeout")),360000)
            child.once("error",e=>{clearTimeout(timer);reject(e)})
            child.once("exit",()=>{clearTimeout(timer);reject(Error("seat exited"))})
            child.stderr.on("data",d=>log+=d)
            child.stdout.on("data",d=>{
                log+=d
                const match=log.match(/http:\/\/127\.0\.0\.1:\d+\//)
                if(match){clearTimeout(timer);resolve(match[0])}
            })
        })
        browser = await chromium.launch({headless:true,executablePath:process.argv[3]})
        const a = await browser.newPage({viewport:{width:1200,height:800}})
        const b = await browser.newPage({viewport:{width:390,height:850}})
        const errors=[]
        for (const page of [a,b]) {
            page.on("pageerror",e=>errors.push(e.message))
            await page.goto(url)
            await page.waitForSelector("#A1 button.free")
            assert(await page.evaluate(()=>document.documentElement.scrollWidth<=innerWidth))
        }
        const data={desk:"A2",day:"2028-02-29",slot:"am",guest:"读者"}
        const post=(page,ref,extra={})=>page.request.post(url+"api/reserve",{data:{...data,ref,...extra}})
        const pair=await Promise.all([post(a,"r1"),post(b,"r2")])
        assert.deepEqual(pair.map(r=>r.status()).sort(),[201,409])
        const winner=(await pair.find(p=>p.status()===201).json()).ref
        assert.equal((await post(a,winner)).status(),200)
        assert.equal((await post(b,winner,{desk:"B1"})).status(),409)
        assert.equal((await post(b,"x",{day:"2027-02-29"})).status(),400)
        assert.equal((await b.request.post(url+"api/reserve",{data:"bad"})).status(),415)
        assert.equal((await a.request.get(url+"api/day?date=bad")).status(),400)
        assert.equal((await a.request.post(url+"api/cancel",{data:{ref:winner}})).status(),200)
        assert.equal((await post(b,winner)).status(),410)
        assert.equal((await post(b,"r3")).status(),201)
        const move = {ref:"r4",from:"r3",desk:"B2"}
        assert.equal((await b.request.post(url+"api/move",{data:move})).status(),201)
        assert.equal((await a.request.post(url+"api/move",{data:move})).status(),200)
        assert.equal((await post(b,"r3")).status(),410)
        const free = async()=> (await (await a.request.get(url+"api/day?date="+data.day)).json()).freeBoth
        assert.deepEqual(await free(),["A1","A2","A3","B1","B3"])
        assert.equal((await post(b,"afternoon",{slot:"pm",desk:"A1"})).status(),201)
        assert.deepEqual(await free(),["A2","A3","B1","B3"])
        console.log("seat contention OK")
        await a.fill("#name","晴 <北>")
        await a.click("#A1 button")
        await a.waitForSelector("#A1.busy")
        await b.click("#reload")
        await b.locator("#A1.busy").getByText("晴 <北>").waitFor()
        await b.selectOption("#slot","pm")
        await b.waitForSelector("#A1 button.free")
        assert.doesNotMatch(await b.innerText("#both"),/A1/)
        await b.selectOption("#slot","am")
        await b.waitForSelector("#A1.busy")
        await b.click("#A1 .move")
        await b.getByText("退出换座").waitFor()
        await b.click("#A3 button.free")
        await b.waitForSelector("#A3.busy")
        assert.match(await b.innerText("#both"),/A1/)
        assert.doesNotMatch(await b.innerText("#both"),/A3/)
        await b.locator("#A3 p").getByText("晴 <北>").waitFor()
        await b.waitForSelector("#A1 button.free")
        await b.click("#A3 .shift")
        await b.waitForFunction(()=>document.querySelector("#slot").value==="pm")
        await b.locator("#A3.busy").getByText("晴 <北>").waitFor()
        await a.click("#reload")
        await a.waitForSelector("#A3 button.free")
        b.once("dialog",d=>d.accept())
        await b.click("#A3 button:not(.move):not(.shift)")
        await b.waitForSelector("#A3 button.free")
        await a.reload()
        await a.waitForSelector("#A1 button.free")
        assert.deepEqual(errors,[])
        console.log("seat browser OK")
    } catch(e) {
        console.error(log.slice(-1300))
        throw e
    } finally {
        if(browser)await browser.close().catch(()=>{})
        if(child.exitCode===null)child.kill()
        await closed
        fs.rmSync(work,{recursive:true,force:true,maxRetries:6})
    }
}
test().catch(e=>{console.error(e);process.exitCode=1})
