const fs = require("node:fs")
const path = require("node:path")
const os = require("node:os")
const {pathToFileURL} = require("node:url")
const {spawnSync} = require("node:child_process")
const assert = require("node:assert/strict")
const {chromium} = require(process.argv[4] || "playwright")

async function test() {
    const folder = fs.mkdtempSync(path.join(os.tmpdir(),"showcase-photodesk-"))
    const local = (...args)=>path.join(folder,...args)
    const exe = local("photodesk.exe")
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
        command(path.resolve(process.argv[2]),["build",path.join(__dirname,"photodesk.xlp"),"-o",exe])
        run("demo",demo)
        const source = path.join(demo,"originals")
        const view = local("选片")
        run("scan",source,view)
        assert.match(reject("demo",demo),/新目录/)
        const index = pathToFileURL(path.join(view,"index.html")).href
        const selected = local("picked.json")
        browser = await chromium.launch({headless:true,executablePath:process.argv[3]})
        await require("../preview_check.cjs")(browser,exe,demo,true)
        for(const width of [1220,390]) {
            const page = await browser.newPage({viewport:{width,height:850},offline:true})
            const errors = []
            page.on("pageerror",e=>errors.push(e.message))
            await page.goto(index)
            assert.deepEqual(errors,[])
            assert.equal(await page.locator("#tiles article").count(),3)
            assert.equal(await page.locator("#issues li").count(),1)
            assert.equal(await page.locator(":checked[type=checkbox]").count(),2)
            assert.ok(await page.evaluate(()=>document.documentElement.scrollWidth<=innerWidth))
            await page.waitForFunction(()=>document.querySelector("article img").naturalWidth===128)
            await page.selectOption("#type","copy")
            assert.equal(await page.locator("article").count(),1)
            await page.click("#select")
            assert.equal(await page.locator("article input:checked").count(),1)
            await page.click("#invert")
            assert.equal(await page.locator("article input:checked").count(),0)
            await page.check("article input")
            await page.selectOption("#type","near")
            await page.click(".compare")
            assert.equal(await page.locator("dialog[open] #pair figure").count(),2)
            await page.click("#close")
            await page.selectOption("#type","pick")
            assert.equal(await page.locator("article").count(),3)
            await page.fill("#query","日落")
            assert.equal(await page.locator("article").count(),1)
            await page.click("#deselect")
            assert.equal(await page.locator("article").count(),0)
            assert.ok(await page.isDisabled("#select"))
            await page.selectOption("#type","all")
            await page.click("#invert")
            await page.selectOption("#type","pick")
            // In the selected-only view this click removes its own row.
            await page.click("article input")
            assert.equal(await page.locator("article").count(),0)
            const [download] = await Promise.all([page.waitForEvent("download"),page.click("#pick")])
            await download.saveAs(selected)
            await page.close()
            assert.deepEqual(errors,[])
        }
        const manifest = JSON.parse(fs.readFileSync(selected,"utf8"))
        const names = manifest.files.map(p=>p.name).sort()
        assert.deepEqual(names,["02 副本.png","03 原画.bmp"])
        const output = local("精选")
        run("collect",source,selected,output)
        assert.deepEqual(fs.readdirSync(output).sort(),names)
        for(const name of names) assert.deepEqual(fs.readFileSync(path.join(output,name)),fs.readFileSync(path.join(source,name)))
        assert.match(reject("collect",source,selected,output),/新目录/)
        const failed = local("作废")
        fs.appendFileSync(path.join(source,names[0]),"change")
        assert.match(reject("collect",source,selected,failed),/已变化/)
        assert.ok(!fs.existsSync(failed))
        manifest.files[0].name = "../test.jpg"
        fs.writeFileSync(selected,JSON.stringify(manifest))
        assert.match(reject("collect",source,selected,failed),/文件名无效/)
        fs.writeFileSync(selected,"[]")
        assert.match(reject("collect",source,selected,failed),/格式无效/)
        assert.ok(!fs.existsSync(failed))
        assert.ok(!fs.readdirSync(folder).some(name=>name.startsWith("photo-stage-")))
        console.log("photo selection OK")
        console.log("photo browser OK")
    } finally {
        try { if(browser)await browser.close() }
        finally { fs.rmSync(folder,{recursive:true,force:true,maxRetries:5}) }
    }
}
test().catch(error=>{console.error(error);process.exitCode=1})
