# xbot.web 浏览器自动化测试设计

**Windows x64 SDK 已内置 xbot.web 0.1.1、xcdp 0.1.0 和 xbot 0.1.0。** `xcdp` 是独立的协议客户端。浏览器自动化是 [xbot](xbot-redesign.md) 的一项能力，页面操作、断言、测试运行器和报告统一放入 `xbot.web`。下文描述目标设计和验收指标，当前可用接口见 [xcdp 源码包](../lib/bindings/xcdp/README.md) 和 [xbot.web 源码包](../lib/bindings/xbot.web/README.md)。

已接通本机端点发现、协议命令与事件、独立上下文、导航、脚本执行、截图、输入、定位、断言、接口响应观察、网络模拟、弹窗和跨进程框架。应用可将页面交给 `xbot.UseWeb(page)` 获得 `AutomationDevice`。内置运行器支持按名称筛选、独立上下文、钩子、进程并行、重试、分片、JSON、JUnit、HTML 报告和失败截图。协议层由连接调用者驱动分发，暂不支持多个线程同时驱动同一连接。

调试支持可选的步骤快照、结构化 DOM 摘要、控制台与网络摘要、截图遮罩、视觉差异图和单文档操作录制。购物车工程接入 IDE 测试任务。文中后续目标是长期路线，实际范围以包说明和末尾的验证记录为准。

## Windows x64 SDK 使用与复验

在 `release/win_x64` 下设置 `XCDP_BROWSER` 指向本机 Chromium 系浏览器，使用 `xl.exe run extlibs/xbot.web/examples/device.xl`。SDK 内的购物车工程 `extlibs/xbot.web/examples/cart/main.xlp` 通过相对路径调用同目录树的编译器。将 `webtest.json` 的 `baseURL` 指向测试站后，即可运行 IDE 测试任务。两个入口都无需设置源码搜索路径。

本次补充了单点触控、鼠标拖动、内存文件选择、下载、JavaScript 对话框和页面离线模拟。拖动要求起点与终点同时可见。上传测试使用合成的文件选择事件。下载只允许在自有测试浏览器中开启，等待当前页面主框架发起的首个下载。详见[接口示例与限制](../lib/bindings/xbot.web/README.md)。

可在仓库根目录运行下列命令。第一条只生成待安装内容和哈希清单，输出目录需尚不存在。后续命令直接检查已安装 SDK。设备测试包括旧类型之外的真实截图、点击、中文输入和按键，交互测试还会读取落盘的下载文件。

```powershell
python tools/stage_xbot_sdk.py --out build/web-sdk-stage
python tools/check_xcdp.py --sdk
python tools/check_xbot_web.py --sdk --case interactions
python tools/check_xbot_web.py --sdk --case device
python tools/check_xbot_ide.py --sdk
```

已安装的 SDK 可直接通过 `xl pm add xbot.web --source sdk --offline` 获取依赖。需要设备能力时再执行 `xl pm add xbot --source sdk --offline`。归档验证工具显式选择三个本地包，避免已内置的协议包代替待验归档。

## 1. 先验收一个会重绘的购物车

测试页从空购物车开始。页面加载后短暂显示遮罩，按钮启用前会重新渲染。点击一次会提交一次请求，响应返回后整个计数节点会被替换。以下用例应稳定通过，服务端计数必须恰好增加一次。移除按钮、保留遮罩和复制按钮应得到三种可区分的失败。

```xlang
from xbot.web import Suite, TestContext, expect

async func addOne(TestContext t)
    auto page = t.page
    await page.goto("/cart")
    auto count = page.getByTestId("cart-count")
    await expect(count).toHaveText("0")
    await page.getByRole("button", "加入购物车").click()
    await expect(count).toHaveText("1")
end

func main(...) as int
    auto suite = Suite()
    suite.add("cart.add-one", addOne)
    return suite.run(arg)
end
```

这里的 `count` 保存查询条件。即使页面替换了节点，第二个断言也会读取新节点。测试作者无需插入固定延时，也无需管理浏览器进程。运行器从项目配置读取 `baseURL`，为每次执行创建独立上下文和页面。测试站点另按用例执行 ID 隔离购物车数据。

### 兼容目标

先支持 Windows x64 上的 Chrome for Testing，随后验证 Edge 与 Linux x64。CI 固定浏览器版本和测试环境，开发机允许显式指定浏览器路径。对齐 Playwright 的可观察行为，使用同一组本地网页对比结果。

[Playwright 的 CDP 连接说明](https://playwright.dev/docs/api/class-browsertype#browser-type-connect-over-cdp)限定于 Chromium 系，并指出这种连接与其自有协议存在能力差距。[Playwright 支持的浏览器](https://playwright.dev/docs/browsers)还包括 Firefox 和 WebKit。后两者需要独立后端。本设计只在内部隔离浏览器相关实现，首版不承诺跨引擎兼容、直接运行 Playwright 脚本或读取其 trace 文件。

| 能力 | 首个可用版本 | 后续目标 |
|---|---|---|
| 浏览器 | 有头和无头启动、连接专用测试实例、独立上下文、页面、视口 | 多标签联动、弹窗、跨进程 iframe、设备与权限模拟 |
| 定位 | CSS、test id、文本、标签、常见角色与名称、严格匹配 | 组合过滤、开放 Shadow DOM、FrameLocator、更多无障碍语义 |
| 操作与断言 | 导航、点击、填写、按键、勾选、文本和状态断言、截图 | 拖放、上传下载、对话框、触摸、视觉回归 |
| 网络 | 观察请求和响应、等待特定响应 | 拦截和模拟、离线、HAR 回放、独立 API 测试 |
| 执行 | 显式注册、单进程顺序执行、基础 fixture、超时、过滤、失败证据、JSON 报告 | 项目矩阵、并行、分片、重试、JUnit、HTML、可扩展 fixture |
| 调试 | 有序步骤、错误分类、截图、控制台与网络摘要 | DOM 快照、时间线查看器、录制生成 xlang、IDE 单测入口、视频 |

## 2. 包与依赖

新增两个源码包。依赖方向为 `xbot.web → xcdp`。只用协议时导入 `xcdp`，写浏览器脚本或测试时只需导入 `xbot.web`。无需常驻 Node.js 服务或浏览器扩展。

| 源码目录 | 导入名 | 责任 |
|---|---|---|
| `lib/bindings/xcdp/` | `xcdp` | 端点发现、WebSocket、命令与事件、会话和错误。可独立调用协议 |
| `lib/bindings/xbot.web/` | `xbot.web` | 浏览器启动、上下文、页面、定位、输入、网络、断言、用例注册、资源管理、调度、报告和退出状态 |

在 `xbot.web/src/` 内按浏览器对象、定位与操作、网络、断言、运行器和报告分文件维护，统一由一个包清单导出。只有显式调用 `Suite.run()` 才创建测试运行环境。直接调用 `Browser.launch()` 的脚本无需创建用例或报告目录。录制、追踪和 IDE 运行接口也由这个包提供。

### 与设备和图色能力组合

沿用 [xbot.hash](../lib/bindings/xbot.hash/xlang.package.json) 等同系列子包独立导入的方式。`xbot` 核心不反向加载浏览器。当前 [xbot 候选包清单](../lib/bindings/xbot/xlang.package.json) 链接 Windows 的 `user32` 和 `gdi32`，建议基础网页操作只依赖 `xcdp`。需要找图或 OCR 的应用再显式组合对应包，避免把 Windows 桌面依赖带入 Linux 无头测试。

页面优先使用 DOM 定位。针对 Canvas 或缺少语义信息的画面，网页设备通过 `WebPageDevice` 协议接入 [AutomationDevice](../lib/bindings/xbot/src/device.xl)，与桌面和 ADB 共用 `Snapshot`、`Click`、`Key`、`Text` 和 [图像接口](../lib/bindings/xbot/src/image.xl)。绑定持有页面引用，`Close()` 只解除绑定，页面及上下文仍由创建方管理。

```xlang
from xbot.web import Page
from xbot import UseWeb, Snapshot, DeviceFrame

func captureViewport(Page page) as DeviceFrame
    auto device = UseWeb(page)
    try
        return Snapshot(device)
    finally
        device.Close()
    end
end
```

此帧以截图左上角为原点，`frame.image.FindImage(...)` 可在本地找图，[MemoryOCR.Frame](../lib/bindings/xbot.ocr.memory/README.md) 可识别内存帧。若要把结果用于输入，须保存截图时的视口大小、裁剪原点和文档代次。用截取区域的 CSS 宽高与实际图片宽高分别换算坐标，再加上裁剪偏移。导航、滚动或缩放后先重新取帧。浏览器输入始终走页面会话，禁止定位失败时自动改用桌面点击或将截图上传给视觉服务。

### 包交付

每包包含 `xlang.package.json`、`src/`、`test/`、`examples/` 和 README。清单参考 [xbot.hash](../lib/bindings/xbot.hash/xlang.package.json)，开发和安装走 [xlpm 本地包流程](xlpm-guide.md)。协议代码手写小范围类型化封装，保留 `CdpSession.send(method, params)` 与可取消的事件订阅。后续按已验收浏览器版本从固定协议定义生成常量与类型。测试层不暴露 CDP 的节点 ID。

优先使用 xlang 标准库，页面内查询和命中测试用小型、可审查的 JavaScript 辅助函数。将脚本作为版本化源码随包构建，使用参数传值，禁止拼接定位文本形成代码。只有平台进程回收等能力存在已验证缺口时才增加 C 辅助层。浏览器单独安装。源码受 Git 管理，`release/` 只接收生成的运行包，测试产物写入项目指定的输出目录。

### 本机依赖核验

在 `release/win_x64` 使用 xlang 0.8.0 验证了下列基础能力。真实浏览器的验证结果见文末。

| 路径 | 观察结果与设计决定 |
|---|---|
| [HTTP 回环](../examples/learn/stdlib/10-http/04_loopback_exchange.xl)、[WebSocket 回环](../examples/learn/stdlib/11-websocket/05_loopback_echo.xl) | `xl run` 通过。优先走内建 `Http1TcpTransport`、`WsUpgrade`、`webSocketAsync`。现有回环发二进制，首个实验必须补测 CDP 文本消息、分片和大响应 |
| [JSON](../examples/learn/stdlib/02-json/01_read_field.xl)、[进程](../examples/learn/stdlib/07-process/02_capture_output.xl)、[Promise](../examples/learn/stdlib/15-concurrent/12_resolve_promise_once.xl)、[取消](../examples/learn/stdlib/15-concurrent/14_propagate_cancellation.xl) | `xl run` 通过。复用现有 JSON 和并发设施。[长驻进程与异步退出](进程标准库异步等待.md)另做浏览器专项验证 |
| `extlibs/xhttp.client/test/xhttp_client_transport_test.xl` 与 `extlibs/xws/test/xws_loopback_test.xl` | `xl check` 均退出 1，分别出现 `QueryParams.nativeHandle`、`WsUpgrade.protocol` 等接口不匹配。首版不依赖这两个包 |

[XRT 扩展库接入记录](xrt-extension-integration.md)还列出了 `xhttp-client` 和 `xws-client` 候选包。以上检查仅针对本机发布目录中的旧包。建议在 `xcdp` 内部把传输接口限制为连接、发送文本、交付完整消息、报告断开和关闭。模拟传输与内建实现共用同一组测试。待候选包随 SDK 交付并通过这些测试后，可替换传输实现，页面层和用例无需改动。

## 3. 从启动到关闭

1. **启动测试浏览器**　`Browser.launch(options)` 用独立参数启动指定的测试浏览器。默认只监听回环地址，每个进程分配独立临时 `--user-data-dir`，使用 `--remote-debugging-port=0`。有界等待该目录的 `DevToolsActivePort` 写完，同时观察进程退出并排空输出。超时返回启动阶段与裁剪后的诊断。依据见 [Chrome 的调试目录要求](https://developer.chrome.com/blog/remote-debugging-port)和 [Chromium 的启动实现](https://github.com/chromium/chromium/blob/main/chrome/test/chromedriver/chrome_launcher.cc)。
2. **连接已有实例**　`Browser.connect(port)` 和 `Browser.connectEndpoint(endpoint)` 只连接显式指定的专用测试实例。首版接受本机 HTTP 端点或浏览器级 WebSocket 地址。HTTP 路径通过 `/json/version` 获取 `webSocketDebuggerUrl`，校验返回地址仍属于该实例。页面级连接缺少浏览器范围的管理能力，直接提示换用浏览器端点。参见 [Edge 协议端点示例](https://learn.microsoft.com/en-us/microsoft-edge/devtools/protocol/)。
3. **检查浏览器能力**　建立一条浏览器级 WebSocket，调用 [Browser.getVersion](https://chromedevtools.github.io/devtools-protocol/tot/Browser/#method-getVersion)。记录实际浏览器和协议版本，以所需方法与参数的真实结果判断能力。必需能力缺失则提前失败，可选项返回 `UnsupportedFeature`。保留未知事件的兼容空间。
4. **创建独立环境**　`browser.newContext()` 使用 `Target.createBrowserContext`，优先开启 `disposeOnDetach`。`context.newPage()` 在该上下文创建空目标并附加会话。完成事件订阅、启用必要域和初始化脚本后才允许导航。显式创建和自动附加按目标去重，避免重复初始化。参见 [Target 协议定义](https://github.com/ChromeDevTools/devtools-protocol/blob/master/pdl/domains/Target.pdl)。
5. **按所有权关闭资源**　停止接收新操作，取消等待、处理暂停请求，保存有界诊断，释放页面与自己创建的上下文，再关闭连接。`launch` 负责退出自己启动的进程，并在确认退出后清理自己的目录。`connect` 仅释放本次创建的资源并断开，保留外部浏览器和已有页面。重复关闭安全，清理失败附在原始错误之后。

### 消息与对象的生命期

- 一个接收循环按顺序更新状态。WebSocket 回调只收集有上限的消息并交付自有字节，完整 UTF-8 文本才交给 JSON 解析器。写操作串行化。用户回调与报告写入放在接收循环之外，避免回调等待另一条 CDP 命令时阻塞收包。
- 同一连接内命令 ID 单调递增，先登记等待项再发包。扁平会话通过 `sessionId` 路由。响应按连接代次和 ID 查找并核对会话。响应、超时、取消、断线只能完成同一个 Promise 一次。迟到响应记入计数，不得交给其他操作。可诊断事件允许限量截断，命令响应和关键生命周期事件积压超限时显式终止受影响连接。
- `BrowserContext` 管理页面。每个 `Page` 管理逻辑帧树，帧可更换底层会话。跨文档导航递增文档代次，执行环境销毁即撤销其句柄。短时远端对象按操作分组释放，参见 [Runtime.releaseObjectGroup](https://chromedevtools.github.io/devtools-protocol/tot/Runtime/#method-releaseObjectGroup)。业务层长期保存 `Locator`。
- 需要处理跨进程 iframe 时，为关联目标递归配置自动附加。若使用启动暂停，初始化失败也要恢复或关闭自有目标。外部连接只管理属于本次测试的目标。首版遇到未支持的帧操作报告具体限制，避免误操作同名主页面元素。
- 会话断开只终止对应页面的等待，浏览器断线则结束整条连接上的所有等待。对结果未知的输入、导航和提交禁止自动重放。

## 4. 页面操作的行为约定

### 公开操作与协议对应关系

| xlang 入口 | 主要命令或事件 | 返回约定 |
|---|---|---|
| `browser.newContext()`、`context.newPage()` | `Target.createBrowserContext`、`Target.createTarget`、`Target.attachedToTarget` | 返回初始化完成的对象，页面归属于创建它的上下文 |
| `page.goto(url)` | `Page.navigate`、`Page.lifecycleEvent`、`Network.responseReceived` | 主文档响应。没有新文档响应时允许返回空值 |
| `page.evaluate(expression)`、`page.evaluateFunction(fn, arg)` | `Runtime.evaluate`、`Runtime.callFunctionOn` | 在页面主环境运行，等待 Promise，返回可序列化值。函数参数与脚本分开发送 |
| `locator.click()` | `Page.createIsolatedWorld`、`Runtime.callFunctionOn`、`Input.dispatchMouseEvent` | 隔离环境负责定位与检查，输入事件由浏览器派发 |
| `page.screenshot()` | `Page.captureScreenshot` | 默认返回 PNG 字节，落盘由调用方或报告组件负责 |
| `page.watchResponse(method, path)` | `Network.requestWillBeSent`、`Network.responseReceived`、`Network.loadingFinished` | 返回可取消的等待对象，关联同一请求的不同阶段 |

### 定位与输入

`page.locator(css)`、`getByTestId`、`getByText`、`getByLabel`、`getByRole` 返回惰性查询。每个查询保存页面、帧范围和过滤条件，可在父定位器内继续查找。每次操作从当前文档重新求值。参考 [Playwright 定位器与严格匹配](https://playwright.dev/docs/locators)。

- 单元素动作匹配零个时等待，多个时立即报告 `StrictModeViolation` 和有限的候选摘要。仅显式 `first()`、`nth(i)` 允许选取其中一个。`count()` 即时读取，`toHaveCount(n)` 可重试，二者允许多匹配。
- 首版 test id 属性默认为 `data-testid`。文本折叠空白，支持精确匹配。角色先覆盖 button、textbox、checkbox、link 等常见控件，验证原生隐式角色、显式角色、标签、`aria-labelledby`、`aria-label`、可见文本和隐藏状态。按控件类型和[可访问名称规则](https://www.w3.org/TR/accname-1.2/)测试。明确公布子集，未支持的角色报错，禁止用相似文本代替角色匹配。
- 辅助函数在各帧的隔离执行环境内运行。使用 DOM 变化通知、动画帧和有界兜底轮询唤醒检查。文档更换后重建辅助环境。点击选取裁剪后可见区域内的点，逐层检查遮挡。跨帧坐标最终换算为主视口 CSS 像素，参见 [CDP Input](https://github.com/ChromeDevTools/devtools-protocol/blob/master/pdl/domains/Input.pdl)。
- 同一页面的鼠标与键盘动作串行，独立页面可并发。输入前滚动到可见区域并重新检查目标。点击通过浏览器输入事件派发，禁止用脚本 `element.click()` 绕过遮挡。填写普通文本框时聚焦、选中旧值并输入，再校验。特殊控件分别验证事件语义。

| 操作 | 等待条件 | 何时停止重试 |
|---|---|---|
| `click()` | 唯一、可见、连续两帧边界框稳定、可接收指针事件、启用、非 inert | 发送前节点被替换可重查。按下事件一旦可能送达，后续异常返回 `ActionOutcomeUnknown` 并清理按键状态 |
| `fill(value)` | 唯一、可见、启用、可编辑、非 inert | 输入后检查最终值。失配记录脱敏结果，不重复输入 |
| `check()` | 已勾选直接成功，否则按点击条件执行 | 动作后检查选中状态，失败时不再次切换 |
| `expect(locator).toHaveText(s)` | 在同一截止时间内重新查询并比较文本 | 到期报告期望、最后实测值和检查次数，绝不重跑前一个动作 |

各动作分别定义检查项，详见 [Playwright 可操作性矩阵](https://playwright.dev/docs/actionability)与[自动重试断言](https://playwright.dev/docs/test-assertions)。首批断言还包括 `toBeVisible`、`toBeHidden`、`toBeEnabled`、`toBeChecked`、`toHaveValue` 和页面的 `toHaveURL`。隐藏断言允许节点不存在。页面关闭、无效选择器和语法错误应立即失败。

### 导航与事件

`page.goto(url)` 默认等待目标文档的 `load`，支持 `commit` 和 `domcontentloaded`。先登记监听，再发 `Page.navigate`。缓存命令返回前已发生的事件，按帧、文档和 loader 关联，避免旧文档的 load 满足新导航。遇到重定向返回最终响应。HTTP 404/500 可由用例断言，网络失败单独抛错。同文档跳转可能没有新 loader，结合 URL 和 `Page.navigatedWithinDocument` 判断。详见 [Page 协议](https://github.com/ChromeDevTools/devtools-protocol/blob/master/pdl/domains/Page.pdl)。

按钮点击与业务完成分开判断。对确定的页面跳转使用 URL 或目标元素断言，对请求、弹窗、下载等一次性事件使用预先注册的监听。长轮询页面也能完成测试，业务就绪遵循 [Playwright 对导航等待的建议](https://playwright.dev/docs/api/class-page#page-goto)。

```xlang
from xbot.web import Page, expect

async func saveName(Page page)
    await page.getByLabel("名称").fill("测试项目")
    auto saved = page.watchResponse("POST", "/api/projects")
    try
        await page.getByRole("button", "保存").click()
        auto response = await saved.wait()
        assert response.status == 201
        await expect(page.getByTestId("notice")).toHaveText("已保存")
    finally
        saved.cancel()
    end
end
```

`watchResponse` 在返回前同步登记监听。页面在开放给用例前已启用网络事件。默认只匹配登记之后由当前页面发起的请求，按方法和解析后的路径精确匹配。即便响应早于 `click()` 返回，`wait()` 仍可取到结果。默认等响应头，读取正文另等完成。等待项在命中、取消、超时或页面关闭时移除，`cancel()` 可重复调用。

### 网络模拟与拦截

[Network](https://github.com/ChromeDevTools/devtools-protocol/blob/master/pdl/domains/Network.pdl) 负责观察，按会话、请求 ID 和重定向序号记录每一跳。只在启用路由时打开 [Fetch](https://github.com/ChromeDevTools/devtools-protocol/blob/master/pdl/domains/Fetch.pdl) 拦截。页面规则优先于上下文，同级后注册者优先，允许显式交给下一条规则。

每次暂停只允许一次最终处置，分别为放行、模拟响应或中止。无匹配时放行。处理函数抛错或超时则中止并标记用例失败，避免模拟失败后误发真实写请求。关闭时收回所有挂起操作。Service Worker 可能改变可观察的网络事件，提供显式绕过选项并在报告记录生效范围，参见 [Playwright 网络说明](https://playwright.dev/docs/network#missing-network-events-and-service-workers)。

## 5. 运行器、插件接口与诊断

### 执行入口

首版通过普通 xlang 工程显式注册用例，`Suite.run()` 是同步入口，内部调度异步用例并返回退出码。项目可以用多个模块的 `register(suite)` 组织测试。[购物车示例](../lib/bindings/xbot.web/examples/cart/main.xl) 使用 `suite.run(arg)` 转发双横线后的参数。运行示例时设置 `XCDP_BROWSER` 并进入示例目录。

```text
xl run main.xlp -- --config webtest.json --grep cart
```

```json
{
  "baseURL": "http://127.0.0.1:8080",
  "browser": "chromium",
  "headless": true,
  "testTimeoutMs": 30000,
  "navigationTimeoutMs": 15000,
  "actionTimeoutMs": 5000,
  "expectTimeoutMs": 5000,
  "workers": 1,
  "retries": 0,
  "artifacts": "on-failure",
  "outputDir": "test-results"
}
```

示例假定本机已启动测试站点。配置按命令行、项目文件、默认值的顺序取值，路径相对配置文件解析。未知字段或当前版本不支持的配置立即报错。默认串行且不重跑。支持 `--workers 1` 到 `--workers 16`、`--retries 0` 到 `--retries 5` 和 `--shard 1/2` 等分片。退出码为 0 全部最终通过，1 用例失败，2 配置或基础设施故障，3 未选中用例。

### 资源和扩展点

| 作用域 | 所有者与扩展点 | 释放时机 |
|---|---|---|
| 一次运行 | 协调器生成运行 ID，读取配置、筛选用例。Reporter 接受 `runStart`、`caseStart`、`stepEnd`、`attachment`、`caseEnd`、`runEnd` | 汇总报告，关闭输出 |
| 一个 worker | 独立持有浏览器和网络引擎，后续可注册 worker 级 fixture | 退出或故障时回收。并行版由父进程监控并限时终止失去响应的自有 worker |
| 一次用例尝试 | `TestContext` 提供独立上下文、页面、取消信号、输出目录和执行 ID。提供 `beforeEach`、`afterEach` | 每次尝试结束先采集失败现场，然后按逆序释放已成功创建的资源 |

- **隔离用例状态**　浏览器上下文隔离客户端数据。数据库、队列等服务端状态需用 fixture 按执行 ID 初始化和回收。并行版按筛选和分片后的用例分配进程，每次尝试都有新的浏览器与上下文。首次失败后通过标为 `flaky`，保留每次尝试。写入型测试须有可重置夹具才开启整例重跑。参见 [Playwright fixtures](https://playwright.dev/docs/test-fixtures)、[并行执行](https://playwright.dev/docs/test-parallel)和[重试语义](https://playwright.dev/docs/test-retries)。
- **统一计算截止时间**　按[项目时间合同](time-milliseconds.md)使用 `time.monotonic()`。实际截止时间为用例截止与本次操作截止的较小值，查询、等待、输入共享同一期限。用例超时触发协作取消，清理另给有限预算。首版进程内执行无法强制中断任意死循环，CI 应另设外层超时。
- **定义报告事件**　事件记录版本、运行 ID、尝试 ID、有序序号、相对时间、步骤、结果和附件引用。内置控制台、JSON、JUnit 和静态 HTML 报告。后续扩展的报告插件只接收脱敏快照，不持有活页面。报告写入失败须明确显示，并保留原始用例错误。
- **保留失败现场**　默认输出 `<run>/<case>/<attempt>/` 下的 `result.json`、`steps.jsonl` 和可用时的 `failure.png`。路径使用受控 ID。用例记录最后 URL 路径、定位链、等待原因、候选摘要及控制台和网络摘要。丢失截图或截断日志都要标注原因。默认省略请求体、认证头、Cookie、查询值和输入值。截图可关闭或配置遮罩，遮罩失败时跳过截图。
- **扩展追踪能力**　按步骤关联前后 DOM 快照、输入点、截图、请求和异常，提供本地只读时间线。先完成可定位失败的事件记录，再开发查看器。借鉴 [Playwright Trace Viewer](https://playwright.dev/docs/trace-viewer) 和[录制工具](https://playwright.dev/docs/codegen)。录制器生成可编辑的角色、标签和 test id 查询，用例作者补充业务断言。

例如遮罩一直存在时，控制台应直接说明哪个元素阻止了操作。

```text
FAIL cart.add-one  5000 ms  ActionTimeout
  getByRole("button", "加入购物车").click()
  匹配 1 个，可见、稳定、已启用
  点击点 (386, 212) 被 .loading-mask 遮挡
  未派发鼠标按下事件
  附件 failure.png  steps.jsonl
```

## 6. 实施顺序与验收

以下是各阶段完整的准入条件。部分功能的测试通过情况见源码包与对应检查脚本，不代表整阶段验收完成。

| 阶段 | 交付 | 合并前必须验证 |
|---|---|---|
| M0 传输与进程 | `xcdp` 最小客户端、浏览器启动和关闭实验、运行器回调原型 | 在固定版 Chrome for Testing 上取版本、建上下文、开空页、读标题、截图、关闭。模拟服务覆盖 UTF-8 跨帧、消息超限、乱序、并发超时、取消后迟到响应和断线。验证异步用例可以注册、等待并传回异常 |
| M1 页面与操作 | `xbot.web` 的独立脚本模式、本机测试站点 | 页面刷新、同文档跳转、遮挡、禁用、节点替换、中文输入、重复匹配、响应早于点击返回、输入后断线。连接模式退出后保留原有页面。分别验证有头、无头和截图到图像的转换 |
| M2 首个可用版本 | 在同一个 `xbot.web` 包内加入运行器、示例工程、JSON 和失败附件 | 运行下方购物车回归，验证用例隔离、过滤、空集、超时、断言失败、浏览器崩溃、清理失败和退出码。两个包通过 `xl check`、`xl run` 与 `xl build` 后独立运行验证 |
| M3 复杂业务与 CI | 跨进程帧、弹窗、网络模拟、并行进程、重试、分片、JUnit 和 HTML | 真实跨站 iframe、嵌套坐标、弹窗首个请求、模拟处理器抛错、worker 崩溃、分片无遗漏无重复，Edge 与 Linux x64 分别出具实测结果 |
| M4 调试与扩展 | 追踪查看器、录制生成代码、视觉对比、IDE 集成 | 从失败报告定位到源用例与步骤。录制用例可编辑、可回放。固定字体、视口和设备像素比后做截图差异测试 |

**首版回归门槛建议**

1. 本机站点可控制遮罩消失时间、DOM 重绘和响应时序。按固定种子组合正常场景，无用例重试连续运行 100 次，必须 100 次通过，每次只有一次服务端写入。刻意断开点击响应时，允许报告结果未知，最多一次写入。
2. 负例分别验证零匹配超时、重复匹配、永久遮挡、上下文关闭。要求错误类型正确、超时有界、无误点。记录触发顺序、种子、浏览器版本和运行模式，能够单独复现。
3. 连续创建并销毁 100 个上下文，同源页面间不串用 Cookie 和 localStorage。结束时待处理命令、事件监听和未关闭的测试上下文回到基线，未遗留自启浏览器进程或测试目录。另测启动失败和外部连接清理。
4. 用同一浏览器版本、视口和本地站点运行少量 Playwright 参考用例，比较页面最终状态、事件次数和错误类别。独立记录差异，尤其是角色名称、遮挡、导航和输入。参考套件仅供开发验收，运行包不依赖 Playwright。

### 仓库内复验

| 命令 | 检查内容 |
|---|---|
| `python tools/check_xcdp.py` | 协议模拟服务、真实浏览器、页面标题与 PNG |
| `python tools/check_xbot_web.py --ocr` | 浏览器、定位、网络、统一设备和本机模型 OCR |
| `python tools/check_xbot_web.py --case crash` | 命令尚未得到响应时结束测试进程组，检查命令失败、订阅释放和拒绝后续点击 |
| `python tools/check_xbot_web.py --case network --repeat 100` | 无重试，按序号确定遮挡时间，逐次核对 DOM、响应体与服务端 POST 次数 |
| `python tools/check_xbot_web.py --case lifecycle --repeat 100` | 外部连接的初始标签、独立上下文存储和资源计数 |
| `python tools/check_xbot_parity.py` | 同一 Chromium 实例下的 Playwright、JIT、AOT 三端对照。开发机的 Node 需能加载 `playwright` |
| `python tools/check_xbot_runner.py --example` | 在本地测试站上运行购物车工程 |
| `python tools/check_xbot_runner.py` | 运行器正反例、退出码、隔离与附件 |
| `python tools/check_xbot_workers.py` | 并行、失败后重试、进程提前退出和多次尝试报告 |
| `python tools/check_xbot_web.py --case controls` | 父定位器、过滤、重绘、表单控件、结构化页面脚本传参 |
| `python tools/check_xbot_web.py --case visual` | 固定视口和 DPR 后的逐像素比较、容差、遮罩和尺寸不匹配 |
| `python tools/check_xbot_trace.py` | 源位置、步骤、网络与控制台摘要、结构快照、差异附件与遮罩失效 |
| `python tools/check_xbot_recorder.py` | 录制、生成源码、检查和在新浏览器回放 |
| `python tools/check_xbot_ide.py` | 隔离设置的 IDE 原生项目测试任务、服务器计数与报告 |
| `python tools/check_xbot_packages.py --out build/web-packages` | 生成本地归档，离线安装和锁定恢复，在独立工程运行统一设备示例 |
| `python tools/check_xbot_linux.py --vm build/dap/linux --cache <外部缓存>` | Linux x64 交叉编译与无外网虚拟机中的真实无头浏览器 |
| `python tools/check_xbot_redesign.py` | Windows 上现有设备和图像能力的离线回归，包含模拟 ADB |

Windows 浏览器测试默认校验、直接运行、构建并运行独立程序。Linux 客户机运行交叉编译的 AOT 程序。

### 0.1.0 源码候选的验证范围

| 范围 | 实测与边界 |
|---|---|
| 协议 | 回环服务用真正的 WebSocket 分片拆开一个汉字，验证跨会话乱序、迟到响应、回调内发命令和超限断开。超长消息只发送长度头。外部连接只接受本机 IPv4 回环 |
| 动作与隔离 | 每种运行模式各完成 100 次购物车写入，服务端各收到 100 次，没有用例重试。另各完成 100 次上下文创建与销毁，检查存储隔离、命令与订阅计数和外部标签。点击回执丢失时，离线对端只看到一次按下和一次释放 |
| 失败诊断 | 独立浏览器被强制停止后，未完成的协议命令失败、活动订阅归零，页面拒绝后续点击。运行器另测用例中途关闭浏览器、截不到图、清理报错、超时和无匹配，核对报告及退出码 |
| 业务与 CI | 真实跨站嵌套 iframe、父级遮挡、弹窗首个请求、网络模拟和异常处理。不同进程同时进入用例，首次失败后重试通过标记为 flaky。子进程退出码 17 且缺失报告时，协调器记录基础设施错误 |
| 调试 | HTML 中展示测试作者登记的源位置、步骤、脱敏摘要和可选快照。可见 DOM 结构不包含输入值、原页面脚本或完整源码。固定视口下识别 200 个变化像素，另测视觉断言失败时的差异图和遮罩丢失。用带中文与引号的测试表单录制并重新编译回放。IDE 通过项目的测试任务运行单个购物车用例 |
| 交付 | [本地归档记录](../dev/release-materials/provenance/xbot-web-local-packages-20261220.json)列出三个包、大小、SHA-256 和校验工具。清除验证进程的源码搜索路径后，在独立工程离线安装并锁定恢复，使用统一设备完成输入和截图。没有替换 SDK 内置包或发布到在线目录 |

早期实测曾遇到未定位的运行时状态错误。加入阶段诊断后，Windows 的完整 100 轮写入复验和 Linux 探针均通过。Windows 上浏览器有时超过正常退出的宽限时间，工具仅回收自己启动的进程组。早期失败保留了少量临时目录，后续验收逐轮检查自建目录和资源计数。

当前不覆盖全部 Playwright API。角色匹配实现常用名称规则，跨进程框架支持轴向缩放。录制限定在一个主文档，输入值由回放者提供。追踪文件采用包内格式。Firefox、WebKit、完整无障碍树、视频和 HAR 回放仍属于后续目标。

### 跨平台验证

Windows x64 的 Edge 144.0.3719.115 通过 `--case network` 的 JIT 和 AOT 测试，两种模式各有两次预期写入。Chrome for Testing 159.0.8154.112 也用 `--case browser --headed` 实测了有头启动、导航、标题、视口、PNG 与资源释放。

Linux x64 使用仓库的 Debian 客户机材料（含 QEMU、内核、initrd.gz、user.gz、Packages.xz）。首次准备可加 `--fetch`，脚本从 Chrome for Testing 和 Debian 获取缺少的文件，按固定 SHA-256 或本地 Debian 索引校验。缓存目录在仓库外，后续不加 `--fetch` 可离线复验。可用 `--program` 指定已交叉编译的 [Linux 测试程序](../lib/bindings/xbot.web/test/linux.xl)。

客户机仅有回环接口，没有宿主挂载或持久磁盘。仅在此一次性 root 文件系统中用 `--no-sandbox` 启动固定版本的 headless shell，测试页面是程序内置的静态 HTML。宿主启动参数保持沙箱默认设置。HeadlessChrome 159.0.8154.112 上实测了连接、独立上下文、640 × 400 视口、导航、标题、填写、按角色点击、可见断言、PNG 截图和关闭。此项只覆盖连接模式，Linux 桌面启动、统一设备图像接口仍未在该环境验证。

### 首轮对照结果

Windows x64 使用 [Chrome for Testing](https://developer.chrome.com/docs/automation-and-testing/chrome-for-testing) 159.0.8154.112，视口 800 × 600，DPR 1。将 `XCDP_BROWSER` 指向该版本的可执行文件。Playwright 1.62.1、xbot.web JIT 和 AOT 各自在新上下文中打开相同内容的本地测试站。三端各有一次服务端写入，以下 13 个字段均与预期一致。

| 检查 | 三端结果 |
|---|---|
| 保存后的计数、响应码、页面标题 | `1`、`201`、`Shopping cart` |
| 购物车点击次数、输入事件次数、文本框值、复选框、Shadow DOM 文本 | `1`、`1`、`中文 xbot`、已勾选、`ready` |
| 视口宽、高 | `800`、`600` |
| 多元素、永久遮挡、缺少节点 | 分别归为严格匹配失败、遮挡超时、零匹配超时 |

两端错误类型和文本不同，参考脚本按原因归类，再比较最终结果。此测试未覆盖完整可访问名称算法和所有输入类型。完成核对后由测试工具关闭自有浏览器，本轮关闭超出宽限期后通过专用进程组回收，临时目录清理成功。两种 xlang 模式另各完成 100 轮上下文隔离验证并保留外部标签。运行包不依赖 Node 或 Playwright。
