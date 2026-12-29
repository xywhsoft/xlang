// A fresh loopback server and two independent Chromium contexts.
const fs = require("node:fs")
const path = require("node:path")
const os = require("node:os")
const {spawn} = require("node:child_process")
const {once} = require("node:events")
const assert = require("node:assert/strict")
const {chromium} = require(process.argv[4] || "playwright")

async function test() {
    const folder = fs.mkdtempSync(path.join(os.tmpdir(),"showcase-board-"))
    const filename = path.join(folder,"看板 1.json")
    const target = path.resolve(process.argv[2])
    const args = ["--port=0","--file="+filename]
    if (path.basename(target).toLowerCase()==="xl.exe") args.unshift("run",path.join(__dirname,"board.xlp"),"--")
    const child = spawn(target,args,{cwd:folder,windowsHide:true})
    let browser
    const closed = once(child,"close").catch(()=>{})
    let log = ""
    try {
        const url = await new Promise((resolve,reject)=>{
            const timer = setTimeout(()=>reject(Error("startup timeout")),240000)
            child.once("error", e=>{clearTimeout(timer);reject(e)})
            child.once("exit",()=>{clearTimeout(timer);reject(Error("server exited"))})
            child.stderr.on("data", data=>log+=data)
            child.stdout.on("data",data=>{
                log+=data
                const address = log.match(/http:\/\/127\.0\.0\.1:\d+\//)
                if (address) {clearTimeout(timer);resolve(address[0])}
            })
        })
        console.log("listening",url)
        browser = await chromium.launch({headless:true,executablePath:process.argv[3] || undefined})
        const errors = []
        async function open(width) {
            const page = await browser.newPage({viewport:{width,height:840}})
            page.setDefaultTimeout(18000)
            page.on("pageerror",e=>errors.push(e.message))
            const response = await page.goto(url)
            assert.equal(response.status(),200)
            return page
        }
        const left = await open(1260)
        const right = await open(390)
        // Test a malformed message and an actual out-of-date edit, not just DOM actions.
        const result = await left.evaluate(async()=>{
            const peer = new WebSocket(location.origin.replace("http","ws")+"/live")
            const opened = new Promise((ok,bad)=>{peer.onopen=ok;peer.onerror=()=>bad(Error("open"))})
            const send = data=>new Promise((ok,bad)=>{
                const timer=setTimeout(()=>bad(Error("timeout: "+data)),7000)
                peer.onmessage=e=>{clearTimeout(timer);ok(JSON.parse(e.data))}
                peer.send(data)
            })
            await opened
            const first=await send('{"op":"join"}')
            const bad=await send('{')
            const gone=await send('{"op":"delete","id":1000,"version":1}')
            peer.close()
            return [first.cards.length,bad.error,gone.error]
        })
        assert.equal(result[0],0)
        assert.ok(result[1] && result[2])
        console.log("board protocol OK")
        await left.locator("#create").click()
        await left.locator("#title").fill("沿河布展 <A&B>")
        await left.locator("#owner").fill("叶子")
        await left.locator("#save").click()
        await right.locator("#todo article").getByText("沿河布展 <A&B>").waitFor()
        await left.locator("#todo .edit").click()
        await left.locator("#title").fill("过期版本")
        await right.locator("#todo .next").click()
        await left.locator("#doing article").waitFor()
        await left.locator("#save").click()
        await left.locator("#error").getByText(/卡片已更新/).waitFor()
        assert.equal(await left.locator("#title").inputValue(),"过期版本")
        await left.locator("#cancel").click()
        await left.locator("#doing .next").click()
        await right.locator("#done article").waitFor()
        await right.reload()
        await right.locator("#done article").getByText("叶子",{exact:false}).waitFor()
        assert.equal(JSON.parse(fs.readFileSync(filename,"utf8")).cards[0].lane,"done")
        for (const page of [left,right]) {
            assert(await page.evaluate(()=>document.documentElement.scrollWidth<=innerWidth))
        }
        await left.locator("#done .edit").click()
        left.once("dialog", dialog=>dialog.accept())
        await left.locator("#remove").click()
        await right.locator("article").waitFor({state:"detached"})
        await left.click("#create")
        await left.fill("#title","认领布展任务")
        await left.click("#save")
        await right.click("#todo .claim")
        await right.getByText("先填写领取人").waitFor()
        await right.fill("#claimant","云")
        await right.click("#todo .claim")
        await left.locator("#doing .owner").filter({hasText:"云"}).waitFor()
        await right.locator("#doing article").waitFor()
        assert.equal(JSON.parse(fs.readFileSync(filename,"utf8")).cards[0].version,2)
        assert.deepEqual(errors,[])
        await left.click("#doing .release")
        await right.locator("#todo .claim").waitFor()
        await left.locator("#todo .owner").filter({hasText:"未分配"}).waitFor()
        assert.equal(JSON.parse(fs.readFileSync(filename,"utf8")).cards[0].version,3)
        assert.deepEqual(errors,[])
        await right.click("#todo .claim")
        await left.locator("#doing .owner").filter({hasText:"云"}).waitFor()
        await left.fill("#claimant","小雨")
        await right.fill("#filter","云")
        assert.equal(await right.locator("#doing article").count(),1)
        await left.click("#doing .handoff")
        await right.locator("#doing article").waitFor({state:"detached"})
        assert.equal(await right.inputValue("#filter"),"云")
        assert.equal(await right.innerText("#progress"),"匹配 0 · 已完成 0 / 0")
        assert.equal(await left.inputValue("#filter"),"")
        await right.fill("#filter","布展")
        await right.locator("#doing .owner").filter({hasText:"小雨"}).waitFor()
        const moved = JSON.parse(fs.readFileSync(filename,"utf8")).cards[0]
        assert.equal(moved.version,5)
        assert.equal(moved.title,"认领布展任务")
        assert.deepEqual(errors,[])
        console.log("board browser OK")
    } catch(e) {
        console.error(log.slice(-900))
        throw e
    } finally {
        if (browser) await browser.close().catch(()=>{})
        if (child.exitCode===null) child.kill()
        await closed
        fs.rmSync(folder,{recursive:true,force:true})
    }
}
test().catch(e=>{console.error(e);process.exitCode=1})
