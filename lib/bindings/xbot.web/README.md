# xbot.web

xbot 的浏览器自动化源码包，依赖 [xcdp](../xcdp/README.md)。浏览器由调用方安装。普通网页操作可以独立使用，需要设备图像时再导入同一开发版本的 [xbot](../xbot/README.md)。

```xlang
from xbot.web import Browser

auto browser = await Browser.launch(env.get("XCDP_BROWSER") ?? "")
try
    auto context = await browser.newContext()
    auto page = await context.newPage(800, 600)
    await page.goto("data:text/html,<title>example</title>")
    println(await page.title())
    bytes png = await page.screenshot()
finally
    await browser.close()
end
```

## 使用 Windows SDK

配套 Windows x64 SDK 已内置 `xbot.web`、`xcdp` 和 `xbot`。在 SDK 根目录运行下面的命令。请把浏览器路径改成已安装的 Chromium 系浏览器程序路径。无需设置 `XLANG_PACKAGE_PATH`。

```powershell
$env:XCDP_BROWSER = "C:\Program Files\Google\Chrome\Application\chrome.exe"
.\xl.exe run .\extlibs\xbot.web\examples\device.xl
```

## 从本地归档安装

在 Windows x64 仓库根目录设置 `XCDP_BROWSER`，执行 `python tools/check_xbot_packages.py --out build/web-packages`。指定一个新目录。脚本打包当前的 `xcdp`、`xbot.web` 与 `xbot`，在临时项目离线安装、锁定恢复并运行设备示例，成功后保留三个 `.xlpkg`。示例和测试保留在源码仓库中。

在只有一个 `.xlp` 的项目目录执行以下命令，将路径换成上述归档目录的绝对路径。第一条会带入 `xcdp`。仅使用浏览器 API 时执行第一条即可。接入统一设备需执行第二条，它使用本仓库的原生代码和 SDK 的 `stb_image`，请先确认归档来源。

```text
xl pm add xbot.web --source D:\git\x-lang\build\web-packages --offline
xl pm add xbot --source D:\git\x-lang\build\web-packages --offline --allow-native
```

## 资源所有权

- `Browser.launch(executable, headless=true, timeoutMs=20000)` 启动自有实例，使用独立临时目录和动态端口。启动等待到期会清理自有进程。关闭时发送浏览器关闭命令，必要时回收启动的进程树，等待缓存文件释放并移除临时目录。
- `Browser.connect(port)` 连接指定的本机测试实例。`Browser.connectEndpoint(endpoint)` 支持本机 HTTP 源地址或浏览器级 WebSocket 地址，格式与 [xcdp](../xcdp/README.md) 一致。关闭此对象时释放它创建的上下文并断开连接，保留外部进程和原有标签。
- `newContext(timeoutMs=15000)` 创建隔离上下文。`newPage(width=1280, height=720, timeoutMs=20000)` 的创建、附加和初始化共用一个期限。页面使用独立扁平会话，设备像素比固定为 1。`goto` 支持 load、domcontentloaded 和 commit。单个连接上的调用请串行等待。用 `try/finally` 显式关闭资源。
- `python tools/check_xbot_web.py --case lifecycle --repeat 100` 在测试工具自建的临时浏览器中验证外部连接。逐轮检查 Cookie 和 localStorage 隔离、页面失效、待完成命令和活动订阅数量，最后从第二条连接检查初始标签和上下文数量。
- `XBOT_WEB_DIAGNOSTICS=1` 输出自启进程的退出耗时和必要时的进程组回收结果。不会按程序名终止其他实例。

## 统一设备

[完整示例](examples/device.xl) 使用 `xbot.UseWeb(page)` 得到 `AutomationDevice`。设备截图和区域取色使用视口坐标。键盘入口接受常用 Windows 虚拟键码，任意中文内容使用 `Text`。网页设备不接管桌面焦点。关闭绑定后仍可操作页面，关闭上下文后该页面不能再发送操作。

## 导航

`goto(url, waitUntil="load", timeoutMs=...)` 和 `reload()` 返回可空的主文档 `Response`。HTTP 跳转返回最终文档的响应，404 等状态可用 `status` 或 `ok()` 判断。页内锚点、没有文档请求的导航和非 HTTP(S) URL 返回空值。失败的导航抛出异常。按主框架和文档加载 ID 匹配事件，旧页面与子框架的加载不能结束等待。

```xlang
auto response = await page.goto("/cart", "domcontentloaded")
if response != null then assert response.ok() end
await expect(page).toHaveURL("/cart")
await expect(page).toHaveTitle("Shopping cart")
```

以上相对地址依赖运行器配置的 `baseURL`，独立脚本请传完整 URL。`await page.url()` 读取包括片段的当前地址，`waitForURL` 等待精确地址，支持页内锚点与 History API。

## 页面脚本

用 `await page.evaluate("document.title")` 求值固定表达式。需要传入动态数据时用 `evaluateFunction`，函数声明和可序列化参数分开发送。函数在主页面环境运行，支持等待 Promise，返回按值序列化的结果。

```xlang
var result = await page.evaluateFunction("async arg => document.title.includes(arg.term)", {"term":"购物车"})
```

## 定位与断言

```xlang
from xbot.web import expect

auto count = page.getByTestId("cart-count")
await page.getByRole("button", "加入购物车").click()
await expect(count).toHaveText("1")
```

支持 CSS、`getByTestId`、`getByText`、`getByLabel`、`getByPlaceholder` 与 `getByRole`。按当前文档重新查询，包含开放 Shadow DOM。文本和名称按折叠空白后的精确值匹配。角色支持常见表单控件、链接、标题、图片和显式角色，名称计算是常用子集。重复匹配时单元素操作会报错，可显式使用 `first()` 或 `nth(i)`。

点击前检查启用状态、可见范围、遮挡和两帧稳定性。支持普通文本控件的 `fill`、复选框的 `check` 和 `uncheck`。`expect(locator)` 提供文本、数量、值、可见、隐藏、启用、已勾选断言。`count` 和 `isVisible` 即时读取。参见[购物车回归](test/locators.xl)，使用 `--case locators --repeat 100` 可运行重绘与遮挡重复测试。

### 在父元素内继续定位

```xlang
auto row = page.locator("li").filter("Orange")
auto save = row.getByRole("button", "Save")
await save.hover()
await save.click()
await expect(row).toContainText("Saved")
```

每次操作都会从当前文档重新查找整条定位链。`filter(hasText)` 按折叠空白后的大小写敏感子串筛选已有元素。子查询可继续使用 `locator` 和各个 `getBy` 方法。支持 `focus()`、`press(13)`（虚拟键码）、`clear()`、`selectOption("value")`、可空的 `getAttribute`，以及 `toBeDisabled` 和 `toContainText`。下拉框按值选择一个启用的选项并派发 input、change 事件。`python tools/check_xbot_web.py --case controls` 验证父节点重绘后的范围、同名按钮、焦点、按键、选择和嵌套 Shadow DOM 查询。

## 触摸、鼠标拖动与文件选择

```xlang
from xbot.web import WebFile

await page.setTouchEnabled(true)
await page.getByRole("button", "继续").tap()
await page.setTouchEnabled(false)
await page.locator("#source").dragTo(page.locator("#target"), 12)
auto note = WebFile("说明.txt", encoding.encodeUtf8("测试内容"), "text/plain")
await page.locator("input[type=file]").setInputFiles([note])
```

`tap` 使用 CDP 单点触控。鼠标拖动按住左键并分步移动，适用于监听指针或鼠标事件的控件。起止元素须在同一页面中同时可见且未被遮挡，步数范围为 1 到 256。此操作不构造 HTML5 拖放数据。

文件选择可以定位隐藏控件。每次最多 64 个内存文件，内容合计最多 8 MiB。传入空的 `array<WebFile>` 清空选择。实现通过隔离脚本设置文件列表并派发合成的 input 和 change 事件。它不打开系统文件对话框，不支持目录选择。选择后由页面自行提交表单。

## 网页对话框、离线和下载

在触发操作前用 `page.onDialog(handler)` 注册同步处理函数。参数类型是 `Dialog`，可读取 `kind`、`message` 和 `defaultPrompt`，调用一次 `accept()`、`accept("填写内容")` 或 `dismiss()`。重复注册会替换原处理函数。处理失败或没有给出决定时自动关闭对话框并报告错误。用 `page.clearDialogHandler()` 解除注册。

`await page.setOffline(true)` 为当前页面模拟断网。用 `await page.setOffline(false)` 恢复，建议在 `finally` 中执行。系统网络设置保持原样。

```xlang
auto watch = await context.watchDownload(page, folder)
try
    await page.locator("#export").click()
    auto download = await watch.wait(15000)
    println(download.suggestedFilename, download.filePath)
finally
    await watch.cancel()
end
```

仅在 `Browser.launch` 创建的测试实例中使用下载。传入已存在的专用测试目录。监听期间该上下文的下载都会写入此目录，等待操作只跟踪指定页主框架发起的首个下载。同一上下文仅能有一个活动监听。文件按浏览器分配的 GUID 保存。建议文件名只用于展示。等待退出或取消监听会恢复默认行为，已开始的下载可能继续，保留的文件由调用方管理。

## 嵌套框架

```xlang
auto checkout = page.frameLocator("#outer").frameLocator("iframe")
await checkout.getByLabel("Name").fill("张三")
await checkout.getByRole("button", "Add").click()
await expect(checkout.locator("output")).toHaveText("1")
```

每一级 `frameLocator` 的 CSS 必须匹配唯一的框架元素。框架内可使用 CSS、test id、角色、文本、标签和占位文本。查询在对应文档的隔离环境运行。跨进程框架按宿主元素的 frame ID 附加。点击时从内向外逐级换算边框、内边距与轴向缩放，并检查父页面是否遮挡了点击点。旋转、斜切和翻转的框架不支持点击。框架导航中途销毁执行环境时，本次操作可能报错。

运行 `python tools/check_xbot_web.py --case frames` 会用本机的 `127.0.0.1` 和 `localhost` 构造不同站点，并要求浏览器创建独立 iframe 目标。用例检查嵌套点击、中文输入、外层遮挡和无误点。

## 弹窗

```xlang
auto watch = await context.watchPopup(page, "/cart")
try
    await page.getByRole("button", "Open").click()
    auto popup = await watch.wait()
    auto first = watch.firstResponse
    if first != null then assert first.status == 200 end
    await expect(popup).toHaveTitle("Shopping cart")
    await popup.close()
finally
    await watch.cancel()
end
```

先登记再触发。按浏览器上下文、打开方与新目标 ID 筛选，弹窗作为同一上下文的页面使用。自启实例可指定第一个 GET 请求的路径，借助 [CDP Target 自动附加](https://chromedevtools.github.io/devtools-protocol/tot/Target/#method-setAutoAttach) 在页面恢复执行前启用网络事件。外部连接只能使用 `context.watchPopup(page)`，只观察目标创建。每条连接同时只允许一个弹窗监听，等待结束自动注销。没有 opener 关系的标签不会被选中。

## 观察接口响应

```xlang
auto save = page.watchResponse("POST", "/api/save")
try
    await page.getByRole("button", "Save").click()
    auto reply = await save.wait(5000)
    assert reply.status == 201
    var result = json.parse(await reply.text())
finally
    save.cancel()
end
```

触发操作前同步注册观察器，按页面会话、HTTP 方法、精确路径和请求 ID 匹配。路径不含域名、查询和片段。重定向返回匹配请求本身的状态，响应体能否读取取决于浏览器是否仍保留内容。一次 `wait` 无论成功或失败都会注销，触发动作本身失败时用 `finally` 清理。观察器不会重新发送请求。

运行 `python tools/check_xbot_web.py --case network --repeat 100` 验证不同延迟的遮挡、按钮重绘、响应早于等待、客户端存储隔离和服务端写入次数。测试站只监听回环地址。

## 模拟网络请求

```xlang
from xbot.web import Route

func mockSave(Route route)
    route.fulfillJSON(201, {"count":42})
end

await page.route("POST", "/api/save", mockSave)
try
    await page.getByRole("button", "Save").click()
    await expect(page.locator("output")).toHaveText("42")
finally
    await page.unrouteAll()
end
```

页面按方法与路径精确匹配所有来源的 HTTP(S) 请求。处理器可读取 `method`、`url`，必须且只能选择一次 `continueRequest()`、`abort()`、`fulfill(status, text, contentType)`、`fulfillBytes` 或 `fulfillJSON`。未匹配的请求放行。处理器抛错或未作决定时，中止该请求并向调用者报告 `RouteHandlerError`。处理器同步执行，保持简短。请求由异步页面操作或 `pollAsync` 驱动，脚本空闲期间没有独立后台分发线程。请在测试页面开启模拟，结束后解除。

运行 `python tools/check_xbot_web.py --case routing` 检查模拟返回、中止、异常与恢复真实请求。用 `--case disconnect` 可完全离线验证鼠标释放回执丢失时返回 `ActionOutcomeUnknown`，不会重新发送鼠标动作。

## 在测试页面录制并回放

```xlang
auto recorder = await page.startRecording()
try
    await page.getByLabel("Name").fill("example")
    await page.getByRole("button", "Save").click()
    auto recording = await recorder.stop()
    println(recording.source)
finally
    await recorder.cancel()
end
```

录制限定在当前测试文档。启动后也可以在有头浏览器中手动操作，脚本等待操作完成后再调用 `stop()`。记录浏览器派发的点击、普通文本输入、复选框与单选框变化。选择器优先采用 test id、标签、角色与名称、占位文本，再使用 CSS。输出 `async func replay(Page page, array<string> inputs)`，导入 `Page` 后可编辑并调用。按 `recording.inputCount` 准备输入数组。相邻的同一控件填写合并为一次。

输入值不进入生成代码。密码框、文件框和带 `data-xbot-private` 的区域跳过，标签和按钮名称仍可能包含业务信息。请在自有测试页面录制，运行前检查生成的定位和动作并补上业务断言。每次最多 256 个动作，单个选择器字段最多 1024 个字符。当前不跟随导航，不录制跨框架、快捷键与拖放。

`python tools/check_xbot_recorder.py` 用含中文和引号的页面生成源码，在新浏览器中用不同输入回放，验证输入值、勾选和提交结果。

## 截图与视觉回归

```xlang
bytes baseline = file.readBytes("cart.png")
auto result = await page.compareScreenshot(baseline, 2)
if not result.matches(10) then
    assert file.writeBytes("actual.png", result.actual)
    assert file.writeBytes("diff.png", result.diff)
end
await expect(page).toMatchScreenshot(baseline, 2, 10)
```

先固定浏览器、字体、视口与 DPR，等待字体和数据就绪，再用 `page.screenshot()` 生成并人工确认基准 PNG。每次比较读取一帧，在隔离环境比较 RGBA。任一通道绝对差大于 `tolerance`（0 到 255）计为一个变化像素。返回宽、高、`changedPixels`、实测图和红色标出变化的差异图。断言的第三个参数 `maxDiffPixels` 限制变化总数。两种容差默认均为零。尺寸不同抛出 `VisualSizeMismatch`。

要忽略固定区域，以 `await page.maskedScreenshot(".clock")` 制作基准，再用 `await expect(page).toMatchScreenshot(baseline, 0, 0, ".clock")`。CSS 只作用于主文档，矩形按视口坐标覆盖为洋红色。元素缺失、无尺寸或采集前后坐标变化时抛错，不返回原始截图。对运动、溢出内容或跨框架敏感信息应禁用截图。统一设备始终读取原始视口。

`python tools/check_xbot_web.py --case visual` 验证固定视口下的 200 个变化像素、容差、遮罩和尺寸错误。`--case browser --headed` 单独验证有窗口的浏览器启动和截图。

## 用例运行器

[购物车工程](examples/cart/main.xl) 展示了同一个包内的 `Suite`。每个用例接收一个 `TestContext`，包含 `page`、`context`、`name`、`id` 和 `outputDir`。用 `t.step("加入购物车")` 标记业务步骤。每次执行独立创建上下文和页面，`beforeEach` 按注册顺序执行，`afterEach` 逆序执行。测试站的数据库、队列等需要用例自行隔离。

```xlang
from xbot.web import Suite, TestContext, expect

async func smoke(TestContext t)
    await t.page.goto("/cart")
    await expect(t.page.getByTestId("cart-count")).toHaveText("0")
end

func main(...) as int
    auto suite = Suite()
    suite.add("cart.initial", smoke)
    return suite.run(arg)
end
```

设置 `XLANG_PACKAGE_PATH` 和 `XCDP_BROWSER` 后，在示例工程目录执行 `xl run main.xlp -- --config webtest.json --grep cart`。配置中的 `baseURL` 要指向提供 `/cart` 的测试站点。也可在仓库根目录直接运行 `python tools/check_xbot_runner.py --example`，自动分配本机端口、启动站点、检查并运行示例。

- `suite.run()` 采用默认设置。要转发命令行选项需使用 `suite.run(arg)`。`--config` 指定 [JSON 配置](examples/cart/webtest.json)，`--grep` 按区分大小写的子串筛选，`--output` 和 `--browser` 分别覆盖输出目录和浏览器程序路径。配置文件中的 `outputDir` 和 `executablePath` 相对配置文件目录解析。默认使用一个浏览器串行执行，不重试。
- 操作与断言受用例截止时间限制。取消是协作式的，用户代码可检查 `t.cancelled()`。阻塞的用户代码仍需外层进程超时。清理使用单独的时间预算。
- 返回码为 0 全部通过、1 用例失败、2 配置或基础设施错误、3 无匹配。运行目录保存 `report.json`。每次尝试在 `case-N/1` 下写入 `result.json` 和 `steps.jsonl`。失败时先采集 `failure.png`，再清理资源。清理错误单独记录。日志不写入输入值、脚本源码和导航查询参数。自定义步骤名、异常和截图可能包含业务数据，敏感页面可用 `"artifacts": "off"` 关闭截图。
- `python tools/check_xbot_runner.py` 验证过滤、无匹配、错误配置、独立上下文、超时、失败截图和清理失败。带 `--jit-only` 或 `--aot-only` 可单独跑一种模式。

### 追踪与失败现场

在 `suite.add("cart.add-one", addOne, "main.xl:3")` 的第三个参数填写源位置，便于从控制台和报告定位到测试函数。该字符串由用例作者维护，移动函数时请同步更新。

配置 `"trace": true` 后，主测试页会记录用例正文开始和结束时的快照，失败时记录失败现场。用 `await t.checkpoint("加入购物车之前")` 增加业务快照。离线打开运行目录的 `index.html`，展开用例和步骤快照，可按时间查看输入点、网络状态码与路径、控制台级别、异常行号、页面截图和 DOM 结构。DOM 摘要仅包含标签类型、层次、边界框和禁用状态，最多 256 个节点。每次尝试最多 24 个快照、1024 条事件，截断会在报告中标出。追踪会增加耗时，计入用例时限。

默认不启用追踪。可设置 `"screenshotMask": ".private-panel"` 遮盖主文档区域，应用于运行器截图和视觉断言。定位失败时只记录截图错误，禁止退回未遮盖的原图。视觉断言失败会保存 `actual.png` 和 `diff.png`。`"artifacts": "off"` 禁止运行器保存任何截图，手动调用的 `page.screenshot()` 仍可返回原图。测试名、步骤、异常、路径和截图可能含有业务数据，请按测试环境要求保管报告。

`python tools/check_xbot_trace.py` 检查两个预期失败的用例，覆盖源位置、差异图、快照、DOM、日志脱敏和遮罩失效。

### 从 xlang IDE 运行单个用例

在本仓库中设置 `XCDP_BROWSER`，在 [webtest.json](examples/cart/webtest.json) 配置测试站，打开 [main.xlp](examples/cart/main.xlp)。选择 `cart.add-one` 配置并执行 IDE 的测试任务。终端显示运行目录与结果，打开该目录的 `index.html` 查看时间线。其他项目可复制 `ide.configurations[].test`，修改相对项目目录的 `program`、`XLANG_PACKAGE_PATH` 与 `--grep` 参数。筛选使用子串，建议用例名保持唯一。

`python tools/check_xbot_ide.py` 在临时目录打开示例副本，通过仓库的 `xlang_ide.exe --task test` 实测测试站写入次数、退出码与报告。诊断窗口隐藏，使用独立设置和会话目录，不改动开发者的工作区。

### 并行与重试

通过 `suite.run(arg)` 传递 `--workers 2 --retries 1`，或在配置中设置 `workers`（1 到 16）和 `retries`（0 到 5）。并发数超过 1 或重试数大于 0 时，协调进程按用例调度。每次尝试都在新进程中重新加载同一测试程序、启动独立浏览器。用例注册顺序和名称必须稳定，注册时避免执行有副作用的逻辑。

每次尝试都有不同的 `t.id`，`t.attemptNumber` 从 1 开始。写入型用例应先按 ID 隔离或重置服务端数据再启用重试。进程超时按 `testTimeoutMs + workerGraceMs` 计算，启动和清理的额外宽限时间默认为 150000 毫秒。进程中途退出或未交回有效报告会产生基础设施错误。

并行模式在 `report.json` 的各项结果下保留 `attempts`，附件分目录保存。失败后通过的用例标为 `flaky`，最终通过时退出码为 0。运行 `python tools/check_xbot_workers.py` 验证两个进程同时到达就绪点、重试历史和子进程提前退出。

### CI 分片与报告

多个 CI 作业可以分别指定 `--shard 1/2` 和 `--shard 2/2`。先应用 `--grep`，再按照注册顺序把选中的用例轮流分配到各片。所有作业应使用相同的用例列表和筛选条件。配置文件也支持 `"shard":"1/2"`。编号从 1 开始，空片返回 3。用例的目录编号始终使用原始注册序号。

每次运行同时生成 `report.json`、`junit.xml` 和 `index.html`。CI 可读取 JUnit，HTML 可直接在本地打开并按用例展开步骤和失败截图。归档时保留整个运行目录，确保相对链接有效。报告静态生成，无需启动服务。

## 本地验证

从仓库根目录执行 `python tools/check_xbot_web.py`。可用 `--browser` 指定浏览器，`--ocr` 额外验证已配置模型的内存 OCR，`--jit-only` 只检查和直接运行。测试使用本机临时浏览器和内联页面。运行单个示例时设置 `XLANG_PACKAGE_PATH` 为仓库 `lib/bindings` 的绝对路径，`XCDP_BROWSER` 为浏览器可执行文件绝对路径，运行 `release/win_x64/xl.exe run lib/bindings/xbot.web/examples/device.xl`。

在仓库中运行 `python tools/check_xbot_web.py --sdk --case interactions` 验证已安装版本。用 `--case device` 验证统一设备，或用 `python tools/check_xbot_ide.py --sdk` 验证购物车 IDE 测试任务。运行库无需 Node.js 或 Playwright。
