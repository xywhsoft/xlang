const fs = require("node:fs")
const path = require("node:path")
const os = require("node:os")
const {pathToFileURL} = require("node:url")
const {spawnSync} = require("node:child_process")
const assert = require("node:assert/strict")
const {chromium} = require(process.argv[4] || "playwright")

async function test() {
    const folder = fs.mkdtempSync(path.join(os.tmpdir(),"showcase-press-"))
    const local = (...args)=>path.join(folder,...args)
    const exe = local("press.exe")
    function command(program,args,expected=0){
        const result = spawnSync(program,args,{cwd:folder,windowsHide:true,encoding:"utf8",timeout:360000})
        if(result.error)throw result.error
        const log = result.stdout + result.stderr
        assert.equal(result.status,expected,log.slice(-2000))
        return log
    }
    const run = (...args)=>command(exe,args)
    const reject = (...args)=>command(exe,args,1)
    const demo = local("演示 1")
    let browser
    try {
        command(path.resolve(process.argv[2]),["build",path.join(__dirname,"press.xlp"),"-o",exe])
        run("demo",demo)
        const chapters = path.join(demo,"chapters")
        const output = local("发布")
        run("check",chapters)
        run("build",chapters,output)
        assert.deepEqual(fs.readdirSync(output),["index.html"])
        const manual = path.join(output,"index.html")
        const bytes = fs.readFileSync(manual)
        assert.deepEqual(bytes,fs.readFileSync(path.join(demo,"index.html")))
        assert.match(reject("build",chapters,output),/输出目录/)
        fs.writeFileSync(path.join(chapters,"04.md"),"# 附录\n\n[新章节](gone.md)")
        const failed = local("未完成")
        assert.match(reject("check",chapters),/04\.md.*gone\.md/)
        assert.match(reject("build",chapters,failed),/gone\.md/)
        assert.ok(!fs.existsSync(failed))
        assert.ok(!fs.readdirSync(folder).some(name=>name.startsWith("press-stage-")))
        assert.deepEqual(bytes,fs.readFileSync(manual))
        const copy = local("随身手册.html")
        fs.copyFileSync(manual,copy)
        const url = pathToFileURL(copy).href
        browser = await chromium.launch({headless:true,executablePath:process.argv[3]})
        // Force several 64 KiB writes while keeping the demo readable.
        fs.appendFileSync(path.join(demo,"index.html")," ".repeat(170000))
        await require("../preview_check.cjs")(browser,exe,demo,false)
        for(const width of [1200,390]){
            const page = await browser.newPage({viewport:{width,height:820},offline:true})
            page.setDefaultTimeout(15000)
            const errors = []
            page.on("pageerror",e=>errors.push(e.message))
            page.on("request",request=>{if(!request.url().startsWith(url))errors.push(request.url())})
            await page.goto(url)
            assert.deepEqual(errors,[])
            assert.equal(await page.locator("#toc a").count(),3)
            assert.equal(await page.locator("article:visible h1").innerText(),"河口观察手册")
            await page.click("#p1 a[href='#p2']")
            await page.waitForSelector("#p2 table")
            assert.ok(await page.evaluate(()=>document.documentElement.scrollWidth<=innerWidth))
            await page.click("#next")
            await page.waitForSelector("#p3 pre")
            await page.goBack()
            await page.waitForSelector("#p2 table")
            await page.click("#previous")
            await page.waitForSelector("#p1 h1")
            await page.fill("#search","不在书里")
            assert.equal(await page.locator("#toc a").count(),0)
            await page.fill("#search","退潮")
            assert.equal(await page.locator("mark").innerText(),"退潮")
            await page.press("#search","Enter")
            await page.waitForSelector("#p3 pre")
            await page.reload()
            await page.waitForSelector("#p3 pre")
            assert.equal(await page.locator("article:visible").count(),1)
            await page.emulateMedia({media:"print"})
            assert.equal(await page.locator("article:visible").count(),3)
            assert.equal(await page.locator("aside:visible").count(),0)
            if(width===1200)assert.equal((await page.pdf({format:"A4"})).subarray(0,4).toString(),"%PDF")
            await page.close()
            assert.deepEqual(errors,[])
        }
        console.log("press browser OK")
    } finally {
        try { if(browser)await browser.close() }
        finally { fs.rmSync(folder,{recursive:true,force:true,maxRetries:5}) }
    }
}
test().catch(error=>{console.error(error);process.exitCode=1})
