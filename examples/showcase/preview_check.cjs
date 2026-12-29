// Exercise each app's compiled preview server against its own generated files.
const {spawn} = require("node:child_process")
const {once} = require("node:events")
const assert = require("node:assert/strict")
const fs = require("node:fs")
const path = require("node:path")

module.exports = async function preview(browser, exe, folder, photos) {
    const main = path.join(folder,"index.html")
    const bytes = fs.readFileSync(main)
    const child = spawn(exe,["serve",folder,"0"],{cwd:path.dirname(exe),windowsHide:true})
    const closed = once(child,"close").catch(()=>{})
    let page, log=""
    try {
        const url = await new Promise((resolve,reject)=>{
            const timer=setTimeout(()=>reject(Error("preview startup timeout")),90000)
            child.once("error",e=>{clearTimeout(timer);reject(e)})
            child.once("exit",()=>{clearTimeout(timer);reject(Error("preview exited"))})
            child.stderr.on("data",d=>log+=d)
            child.stdout.on("data",data=>{
                log+=data
                const match = log.match(/http:\/\/127\.0\.0\.1:\d+\//)
                if(match){clearTimeout(timer);resolve(match[0])}
            })
        })
        page = await browser.newPage()
        const http=page.request
        const index=await http.get(url)
        assert.equal(index.status(),200)
        assert.deepEqual(await index.body(),bytes)
        const tag=index.headers().etag
        assert.ok(tag)
        const head=await http.head(url+"index.html")
        assert.equal(head.status(),200)
        assert.equal(Number(head.headers()["content-length"]),bytes.length)
        assert.equal((await head.body()).length,0)
        const unchanged=await http.get(url,{headers:{"If-None-Match":'W/'+tag}})
        assert.equal(unchanged.status(),304)
        assert.equal((await unchanged.body()).length,0)
        assert.equal((await http.post(url)).status(),405)
        assert.equal((await http.get(url+"catalog.json")).status(),404)
        assert.equal((await http.get(url+"chapters/01.md")).status(),404)
        if(photos){
            const thumb=await http.get(url+"thumb-1.png")
            assert.equal(thumb.headers()["content-type"],"image/png")
            assert.deepEqual(await thumb.body(),fs.readFileSync(path.join(folder,"thumb-1.png")))
            assert.equal((await http.get(url+"originals/"+encodeURIComponent("01 日落.png"))).status(),404)
        }else{
            assert.equal((await http.get(url+"thumb-1.png")).status(),404)
        }
        // Only the test's disposable publication is changed.
        fs.writeFileSync(main,"newer")
        assert.deepEqual(await (await http.get(url+"?refresh=1")).body(),bytes)
        await page.goto(url)
        if(photos)await page.waitForFunction(()=>document.querySelector("article img")?.naturalWidth>0)
        else await page.waitForSelector("#toc a")
        console.log("HTTP preview OK")
    } catch(error) {
        console.error(log.slice(-1000))
        throw error
    } finally {
        fs.writeFileSync(main,bytes)
        if(page)await page.close().catch(()=>{})
        if(child.exitCode===null)child.kill()
        await closed
    }
}
