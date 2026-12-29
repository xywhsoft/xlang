// Optional end-to-end test. Run only against the executable started here.
const {chromium} = require(process.argv[4] || "playwright")
const {spawn} = require("node:child_process")
const {once} = require("node:events")
const fs = require("node:fs")
const os = require("node:os")
const path = require("node:path")
const assert = require("node:assert/strict")

async function test() {
    const temp = fs.mkdtempSync(path.join(os.tmpdir(), "journal-ui-"))
    const input = path.resolve(process.argv[2])
    const sdk = path.resolve(__dirname,"../../../release/win_x64")
    const packages = path.join(sdk,"examples/network/.xlang/pm/blog.xlp/win_x64")
    const source = input.endsWith(".xlp")
    const program = source ? path.join(sdk,"xl.exe") : input
    const args = source ? ["run",input,"--extlibs",packages,"--","0"] : ["0"]
    const server = spawn(program,args,{cwd:temp,windowsHide:true})
    let browser
    const closed = once(server, "close").catch(()=>{})
    try {
        const site = await new Promise((resolve,reject)=>{
            const timer = setTimeout(()=>reject(Error("Journal startup timeout")),240000)
            let output = ""
            server.once("error",reject)
            server.once("exit",()=>{clearTimeout(timer);reject(Error("Journal exited"))})
            server.stdout.on("data", chunk=>{
                output += chunk
                const url = output.match(/http:\/\/127\.0\.0\.1:\d+/)?.[0]
                const admin = output.match(/admin\s+([0-9a-f]{64})/i)?.[1]
                const author = output.match(/author\s+([0-9a-f]{64})/i)?.[1]
                if (url && admin && author) {
                    clearTimeout(timer)
                    resolve({url,admin,author})
                }
            })
        })
        browser = await chromium.launch({headless:true,executablePath:process.argv[3] || undefined})
        const errors = []
        async function visit(role,width) {
            const context = await browser.newContext({viewport:{width,height:850}})
            const page = await context.newPage()
            page.on("pageerror", e=>errors.push(e.message))
            page.setDefaultTimeout(10000)
            await page.goto(site.url + (role?"/admin":"/"))
            if (role) {
                await page.locator("#key").fill(site[role])
                await page.getByRole("button",{name:"登录"}).click()
                await page.locator("#desk").waitFor()
            }
            return page
        }
        const author = await visit("author",390)
        await author.locator("#write").click()
        const form = author.locator("#draft")
        const title = "沿岸的第一场雨 <修订>"
        await form.locator("[name=title]").fill(title)
        await form.locator("[name=category]").fill("随笔")
        await form.locator("textarea").fill("风吹过树梢 & 石桥")
        await form.getByRole("button",{name:"保存草稿"}).click()
        await author.getByRole("button",{name:"送审"}).click()
        await author.locator("#articles").getByText(/待审核/).waitFor()
        assert.equal(await author.locator("#users").isVisible(),false)
        const visitor = await visit(null,390)
        assert.equal(await visitor.getByText(title).count(),0)
        const admin = await visit("admin",1180)
        await admin.getByRole("button",{name:"审核发布"}).click()
        await admin.getByRole("button",{name:"下架"}).waitFor()
        await visitor.reload()
        await visitor.getByRole("searchbox").or(visitor.locator("[name=q]")).first().fill("树梢")
        await visitor.getByRole("button",{name:"搜索"}).click()
        const categoryLink=visitor.locator("#categories a").filter({hasText:"随笔 · 1"})
        const categoryURL=new URL(await categoryLink.getAttribute("href"),site.url)
        assert.equal(categoryURL.searchParams.get("q"),"树梢")
        assert.equal(categoryURL.searchParams.get("category"),"随笔")
        const feedURL = await visitor.getByRole("link",{name:/订阅当前列表/}).getAttribute("href")
        assert.equal(new URL(feedURL, site.url).searchParams.get("q"),"树梢")
        const response = await visitor.request.get(site.url + feedURL)
        assert.match(response.headers()["content-type"], /application\/feed\+json/)
        const feed = await response.json()
        assert.equal(feed.feed_url, site.url + feedURL)
        assert.equal(feed.items.length,1)
        assert.equal(feed.items[0].title,title)
        assert.equal(feed.items[0].content_text,"风吹过树梢 & 石桥")
        assert.equal(feed.items[0].url,site.url+"/post/1")
        assert.ok(Number.isFinite(Date.parse(feed.items[0].date_modified)))
        const detail = await visitor.request.get(site.url+"/api/articles/1")
        assert.equal(detail.status(),200)
        assert.match(detail.headers()["cache-control"],/no-store/)
        const edition = await detail.json()
        assert.deepEqual(edition.related,[])
        assert.equal(edition.body,feed.items[0].content_text)
        assert.equal(edition.url,feed.items[0].url)
        await visitor.locator("a.byline").click()
        await visitor.getByText("取消作者筛选").waitFor()
        const scoped = await visitor.getByRole("link",{name:/订阅当前列表/}).getAttribute("href")
        assert.equal(new URL(scoped,site.url).searchParams.get("author"),edition.author)
        const byline = await (await visitor.request.get(site.url+scoped)).json()
        assert.equal(byline.items.length,1)
        assert.equal(byline.feed_url,site.url+scoped)
        await visitor.getByRole("link",{name:title}).click()
        await visitor.getByText("风吹过树梢 & 石桥").waitFor()
        for (const page of [author,visitor,admin]) {
            assert(await page.evaluate(()=>document.documentElement.scrollWidth <= innerWidth))
        }
        await admin.locator("#log").click()
        await admin.locator("#records").getByText(/publish/).waitFor()
        await admin.locator("#history [data-close]").click()
        admin.once("dialog",d=>d.accept())
        await admin.getByRole("button",{name:"下架"}).click()
        await admin.getByRole("button",{name:"删除"}).waitFor()
        assert.equal((await visitor.reload()).status(),404)
        assert.equal((await visitor.request.get(site.url+"/api/articles/1")).status(),404)
        assert.deepEqual((await (await visitor.request.get(site.url + feedURL)).json()).items,[])
        await author.locator("#exit").click()
        await author.locator("#entry").waitFor()
        assert.deepEqual(errors,[])
        console.log("journal browser OK")
    } finally {
        if (browser) await browser.close().catch(()=>{})
        if (server.exitCode === null) server.kill()
        await closed
        fs.rmSync(temp,{recursive:true,force:true})
    }
}
test().catch(e=>{console.error(e.message.replace(/[0-9a-f]{48,}/ig,"[redacted]"));process.exitCode=1})
