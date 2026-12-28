# webview

Standalone browser windows powered by upstream webview 0.12.0. Import
`webview` to open a native top-level window with a shared GUI event loop. XUI
continues to provide and maintain its separate embedded `xui.WebView`.
The package depends on the system WebView2 runtime on Windows and GTK 3 with
WebKitGTK 4.1 on Linux.

`Window` provides title, sizing, navigation, inline HTML, initialization and
evaluation of JavaScript, and a blocking event loop. Use `bind` and `unbind`
to manage named JavaScript functions individually, or `runWith` and `runWithStatus` to register
one for the duration of the event loop. Each handler receives an opaque
request ID and a JSON array of arguments. `reply` returns a JSON value, and
`replyStatus` accepts the integer status defined by the upstream API. Calling
`stop` ends the loop.

`bindSync(name, handler)` takes a function from the JSON argument array to
a JSON result string. The binding replies automatically with status zero,
as in the upstream C++ synchronous overload. An empty result yields JavaScript
`undefined`. Use `bind` for a delayed reply or to reject a promise. A callback
exception stops the loop and propagates to the xlang caller of `run` or
`runWith`. A callback can unbind itself and register a new function under
the same name. The new binding survives the end of `runWith`.

Use `Window.tryCreate()` to get `null` when the platform backend cannot
create a window. It accepts the same debug and host arguments as `Window`.
`titleStatus`, `sizeStatus`, `navigateStatus`, `htmlStatus`, `initStatus`,
`evalStatus`, `bindStatus`, `bindSyncStatus`, `unbindStatus`, `dispatchStatus`, `runStatus`,
`runWithStatus`, `stopStatus`, `closeStatus`, and `returnStatus` expose the operation's
`c_int` status. `returnStatus` takes a separate JavaScript promise status.
An empty reply resolves or rejects with `undefined`. The default reply
is JSON `null`.

`bindStatus`, `runWithStatus`, and `unbindStatus` accept an empty JavaScript property name
(`window[""]`). Duplicate binding and missing unbinding return
`WEBVIEW_ERROR_DUPLICATE` and `WEBVIEW_ERROR_NOT_FOUND` respectively.
Both satisfy `succeeded` as defined by upstream. The status methods
return `WEBVIEW_ERROR_INVALID_STATE` for a closed window or an attempt
to run again or close during an active loop. Embedded NUL characters and
invalid size hints return `WEBVIEW_ERROR_INVALID_ARGUMENT`.

Use `Window(host=...)` to embed the browser in an existing HWND or GtkWindow.
The application owns the host and its GUI loop. On Windows initialize the
host thread as a COM single-threaded apartment before creating the browser.
`nativeWindow` and `nativeHandle` return borrowed, platform-specific handles.
`tryNativeHandle(kind)` returns null for an unknown kind or closed window.
Use `version()` to query the linked library and the six `WEBVIEW_VERSION_*`
constants to inspect the SDK version used for the binding.

Create, use and close the window on the application's main GUI thread.
`dispatch` schedules an action on that thread. Workers may call `stop` or reply to a request.
On both platforms a stop from a worker queues a cancellable termination
on the window thread. Its status describes submission. Producers must finish
submitting actions before the window is closed. Closing releases pending
actions, and unbinding releases the registered closure after any invocation
already in progress. Keep the window alive through its GUI loop and close it
explicitly when callbacks capture the window. Register a binding only on
content you trust to call the native handler.

## 页面复核后关闭窗口

[装箱复核](examples/batch_signoff.xl)模拟两次扫码。B17 应有 24 件，第一次只扫到
22 件。页面收到尚缺 2 件的答复，补扫后再次调用同一个处理函数。页面把复核结果写入
DOM 并通知 xlang。此时回调只调用 `stop()`，等 `run()` 返回后再关闭窗口。
提前关窗会输出取消提示，不确认本批次。

在本窗口的回调里调用 `closeStatus()` 会得到 `WEBVIEW_ERROR_INVALID_STATE`。
窗口仍保留已有绑定。`test/close_retry.xl` 在真实页面里验证拒绝关闭后仍能再次调用
同一个函数。原生夹具另行模拟后端拒绝销毁但仍持有窗口的情形。未投递的任务和绑定
保留原标识。后端在销毁期间取走的任务被取消，重复通知不会再次执行。成功关闭后，
该窗口的剩余任务和绑定全部释放。

## 从包裹编号展开配送详情

[展开包裹标签](examples/expand_label.xl)先显示固定宽度的编号，页面加载后调用 xlang
把窗口调宽。页面实际变宽且配送详情可见时，范例输出 `Parcel A17 expanded`。
页面内容只用内置的 HTML 和 CSS。

- `view.size(320, 220, webview.WEBVIEW_HINT_FIXED)` 禁止手动调整尺寸。
  `view.size(640, 320)` 使用 `WEBVIEW_HINT_NONE`，恢复手动调整。页面的布局可能稍后才更新。
- `WEBVIEW_HINT_MIN` 和 `WEBVIEW_HINT_MAX` 分别请求最小和最大尺寸。Windows 0.12.0
  将限制写入原生窗口跟踪尺寸，普通尺寸按 DPI 换算客户区。GTK 3 固定尺寸会设置
  控件的最小尺寸请求，恢复可调整状态后该请求仍可生效。需要更小的窗口时，先重设
  最小尺寸。最大尺寸由窗口管理器处理。
- 原生宿主测试读取中文标题和缩放开关。在 Windows 上同时检查最小、最大跟踪尺寸，
  在 GTK 上检查控件的最小尺寸请求。测试不依赖用户拖动窗口，也不推断所有显示器的 DPI。

## 用 xlang 值收发 JSON

[运费报价](examples/shipping_fee.xl)将重量和目的地转换为按分计价的结果。它可以离线运行，
无需创建窗口。在实际页面中，把相同的 `quote` 函数传给 `window.bindJson("quote", quote)`，
脚本就可以调用 `await window.quote(1750, "上海")` 读取报价对象。

- `invokeJson(handler, arguments)` 用标准库解析参数数组，调用一次处理函数，返回编码后的 JSON 文本。
  参数根节点须为数组。无效输入或处理函数错误会抛出异常。
- `bindJson` 和 `bindJsonStatus` 在窗口线程上完成相同转换。返回字符串时，调用方无需手工添加引号。
  传回 `null` 表示 JavaScript 的 `null`。使用 `bindSync` 仍可直接返回 JSON 文本或用空串表示 `undefined`。
- `replyJson(id, value, failed)` 可以完成或拒绝异步请求。需要指定整数状态时使用
  `returnJsonStatus(id, status, value)`，其返回值描述本地投递结果。编码错误在投递前抛出。
  已有的 `reply` 和 `returnStatus` 仍接收原始 JSON 文本。

## 同时处理多个请求

运行 `examples/pick_list.xl` 可查看两行拣货单。页面同时查询笔和笔记本，宿主保存两个
请求 ID，先返回笔记本缺货的原因，再确认笔的库位和预留数量。页面用
`Promise.allSettled` 按原有行序显示结果。示例使用内存数据，核对两行后自动退出。

`reply`、`replyStatus`、`returnStatus` 和同步绑定在提交时复制 ID 和结果。
空字符串表示 JavaScript 的 `undefined`，非空结果应为 JSON 文本。非零状态拒绝请求。
如需让页面确认收件，请像范例那样由页面另行调用宿主。提交成功只表示已入队。
窗口关闭会撤销尚未执行的回复。工作线程应保留窗口并在 GUI 线程显式关闭前结束。

WebView 0.12.0 的 `resolve` 把浏览器对象捕获到异步回调中。为避免销毁期间投递给已释放的对象，
托管接口按同版本的 `onReply` 协议编码参数，交给可撤销的投递队列，在 GUI 线程调用
`webview_eval`。原生兼容入口 `xl_webview_return` 仍直通 SDK，调用方须确保回复执行前浏览器一直有效。

## 安装脚本时的嵌套消息

WebView2 添加文档脚本时可能处理其他窗口的消息。若回调在此期间尝试关闭正在
安装脚本的窗口，或再次对它调用 `initStatus`、`bindStatus`、`unbindStatus`，
会得到 `WEBVIEW_ERROR_INVALID_STATE`。可通过 `dispatch` 等待安装结束后重试。
其他窗口可以更新各自的脚本。普通页面请求仍可在回调中更换绑定。

`test/slot_lifetime.c` 使用可控的嵌套回调验证初始化、注册、解除失败及重试，
并检查注册引用的保留和释放。真实引擎运行无法保证嵌套消息的到达时刻。

## 处理临时绑定的重名和退出状态

[退货核对](examples/return_count.xl)中，宿主的 `count()` 返回发货量 32。
退货面板第一次注册同名函数时得到 `WEBVIEW_ERROR_DUPLICATE`，于是改用
`recordReturns`。页面读取原函数的发货量，减去签收的 29 件，回传 3 件退货。

- `runWithStatus(name, handler)` 只在注册返回 `WEBVIEW_ERROR_OK` 后进入事件循环。
  处理重名时应检查具体状态，`succeeded` 也会接受正值的重名状态。
- 事件循环失败时优先返回运行状态。循环成功时返回解除绑定的状态。回调主动解绑后，
  即使提交了同名新绑定，退出时也只清理原注册。窗口已由系统关闭时不再调用原生解绑。
- 回调抛出的 xlang 异常仍会传到调用方。可在捕获后重试。
  若原生解绑失败，旧回调已失效，可使用 `unbindStatus` 重试清理或关闭窗口。
- 与 `bindStatus` 一致，此方法接受空属性名。原来的 `runWith` 仍要求非空名称，
  并对非零状态抛出异常。

## 请求中更换绑定

运行 `examples/shift_handover.xl` 可查看交班流程。页面第一次调用 `shift()` 取得批次和件数，
宿主在处理请求时解绑并重新注册同名函数。第二次调用 `shift(17)` 由新处理器确认批次。
两次请求分别按自己的标识回复。范例使用内存数据，收到渲染结果后自动退出。

每次调用都会独立保留回调。解绑可移除注册，已经进入的调用仍能完成。
原生适配层在调用所有者的 `Hold` 和 `Drop` 之前释放注册表锁。若保留失败，
本次请求会被拒绝，事件循环退出。已撤销的旧回调标识不会转给同名新绑定。

## 多个窗口共享事件循环

运行 `examples/order_preview.xl` 可以查看订单和装箱单。订单页提交商品名、数量和
以分为单位的单价，预览页通过独立的绑定取得订单，在页面上计算和显示总价。
主窗口调用一次 `run()` 即可处理同一 GUI 线程上两个窗口的事件。两个窗口可绑定同名
函数，请在收到请求的原窗口上答复。嵌套调用 `run` 或 `runWith` 会被拒绝。

从预览窗口调用 `stop()` 也会结束主窗口的循环。预览窗口的回调抛出异常时，
异常会传回运行循环的调用者。工作线程请求停止时，GUI 线程收到投递后才决定
要停止的循环。窗口若先关闭，尚未执行的投递会被取消。循环返回后，请在 GUI
线程上显式关闭所有窗口。由宿主管理的 GUI 循环仍由宿主负责退出。

即使请求方正在运行自己的消息循环，托管窗口的 `stop()` 和 `stopStatus()` 仍把跨线程请求
投递到目标窗口的创建线程。返回成功表示请求已入队。目标窗口在消息送达前关闭会取消该请求。
应用仍应在主 GUI 线程上创建和管理窗口。原生测试 [owner_threads.c](test/owner_threads.c)
用两个真实线程和模拟消息队列核对停止、回调撤销和延迟回收。它不验证后端允许并行创建 GUI 窗口。

## 系统关闭窗口

在 GUI 线程上调用 `Window.isOpen()` 可检查顶层窗口是否仍然存在。窗口已被系统关闭、
已显式释放或调用者不在所属线程时返回 `false`。顶层窗口被关闭后，浏览器对象仍需在
事件循环退出后调用 `close()` 释放。宿主传入窗口时，仍由宿主负责保证它的生命周期。

WebView2 注册页面脚本时可能处理队列消息。绑定会暂存这段时间到达的普通投递，
等脚本操作结束后按顺序重新投递。窗口关闭后不会执行迟到的应用回调，停止共享循环的
操作仍可执行。GUI 线程确认窗口已消失后，工作线程的新投递和回复会返回
`WEBVIEW_ERROR_INVALID_STATE`。工作线程仍需由应用协调退出。

`test/native_close.xl` 用测试窗口自己的 Win32 关闭消息或 GTK 销毁信号验证两窗口的
独立性、迟到回调和最后一个窗口关闭后的退出流程。测试辅助函数不进入运行时绑定。

## 后台计算和关闭窗口

运行 `examples/stock_report.xl`，页面会向本机请求库存报表。窗口回调保存请求 ID
并通知工作线程。后台汇总库存，通过 `returnStatus` 回传 JSON。页面用回传的数据
更新内容，再通知主线程结束循环。这个例子只处理一个请求。多请求应用应为每个
任务保存各自的请求 ID。

工作线程可以投递 `dispatch`、答复请求或请求 `stop`。成功提交不保证页面已收到结果。
请把其余操作留给创建窗口的 GUI 线程。跨线程获取窗口句柄返回空值，跨线程调用
界面操作的状态接口返回 `WEBVIEW_ERROR_INVALID_STATE`。旧版 C 接口仍使用裸窗口句柄，
原生调用方需要自行同步窗口的使用和销毁。

GUI 线程须保留窗口引用，退出循环后等待工作线程结束，再显式调用 `close()`。
当工作线程正在向后端提交请求时，`closeStatus()` 返回 `WEBVIEW_ERROR_INVALID_STATE`，
提交结束后可以重试。关闭会取消尚未执行的绑定层任务。关闭后旧引用不能操作新窗口，
即使底层复用了地址。`test/worker_close.xl` 验证这些线程限制和关闭后的状态。

## 并行核算出入库

[库存结算](examples/stock_balance.xl)让页面同时请求入库和出库汇总。每个工作线程保留自己的请求编号，用
`returnJsonStatus` 回复数量。页面用 `Promise.all` 等待两个答复，按请求顺序取值。期初 38 件，入库
17 件，出库 10 件，期末应显示 45 件。结果通过页面回调核对。用户提前关窗时，主线程会唤醒等待中的工作线程，
等两个线程退出后再释放窗口。示例每个方向只处理一份请求，多次刷新时需要为每份请求单独保存编号和状态。

`test/parallel_dispatch.xl` 使用一个真实窗口，三个线程各投递 24 个任务。回调只在创建窗口的线程上更新
计数和位图，检查丢失和重复。Windows 专用的 `test/two_owners.xl` 还启动两个独立的 WebView2 循环，
从主窗口回调停止另一个线程的循环，随后主窗口仍能接收最后一条消息。GTK 版本保留单一 GUI 线程。

## 消息循环退出后的窗口回收

[装箱预览](examples/packing_preview.xl)由页面统计 17 件货物，主线程结束事件循环，
后台任务计算需要三个纸箱，并释放最后一个预览引用。等待任务退出后，创建窗口的线程调用
`webview.collectWindows()`，它返回本次实际销毁的窗口数量。

- 仍持有窗口时，优先在 GUI 线程显式 `close()`。如果最后一个引用在工作线程释放，
  原生窗口就转入创建线程的待回收列表。投递通知失败或消息循环已经停止时，仍能手动回收。
- 循环结束时会尝试回收。工作线程可能在这之后才释放引用，因此请在等待工作线程结束后、
  GUI 线程退出前再调用一次。当前仍在回调、执行投递或销毁失败的窗口可在稍后重试。
- 只回收当前线程创建且不再有托管引用的窗口。退出后其他线程不能替代原创建线程。
  长期绑定的回调若捕获窗口，须先解除绑定或显式关闭，避免互相持有。

## 启动诊断

`Window.createDetailed(debug=false, host=null)` 返回窗口和 `array<CreationError>`。
成功时错误数组为空，关闭方式与 `Window()` 一致。失败时窗口为 `null`，
错误从外层到内层排列。每项都有 `code` 和 `message`，消息在回调中复制，
后续创建窗口不会使这些消息失效。非 WebView 异常使用 `WEBVIEW_ERROR_UNSPECIFIED`。
普通构造函数仍抛出原来的通用异常，`Window.tryCreate()` 保留可空返回值。
`examples/startup.xl` 演示如何在初始化失败时提示用户，并在启动成功后用
JavaScript 消息确认浏览器已就绪。

`hasCreationDiagnostics()` 指示原生运行时是否支持读取 C++ 构造异常。
原版 C 运行时只返回空指针，适配层此时提供一条通用错误。
增强构建将原有 C 入口和诊断构造函数放在同一动态库中，
每个窗口都由该库的 `webview_destroy` 销毁。创建和销毁均须在 GUI 主线程执行。

在 Windows 上使用 webview 0.12.0 原始头文件和 Microsoft.Web.WebView2
1.0.1150.38 的 `build/native/include`。Linux 使用同版本源码，先在源码根目录
应用 `native/webview-0.12.0-gtk-size.patch`，并安装 GTK 3 和 WebKitGTK 4.1 开发包。
以下命令构建带诊断的运行时并测试嵌套异常及中止回调。Windows 额外传入
`--webview2-headers "$WEBVIEW2_HEADERS"`。

```sh
python tools/build_webview_runtime.py --headers "$HEADERS" --output "$RUNTIME" --check
```

用 `tools/stage_service_extlib.py webview` 打包时同时传入 `--webview-diagnostics`
和 `--library` 指向对应的 `libwebview-0.12.dll` 或 `libwebview.so`，保留依赖许可。
不指定诊断开关时可以继续使用原版 C 动态库。

## 打开本地出库手册

[出库复核单](examples/dispatch_manual.xl) 加载同目录的 [HTML 手册](examples/dispatch_manual.html)，在页面初始化时写入工位编号，再由页面回传当前协议、工位和检查项数。程序收到三项检查后关闭窗口，直接打开 HTML 也能阅读手册。

在包含 `webview` 包的目录执行以下命令。示例使用绑定回调，只应指定可信的本地页面。

```powershell
$env:XLANG_WEBVIEW_MANUAL = (Resolve-Path './webview/examples/dispatch_manual.html').Path
xl run ./webview/examples/dispatch_manual.xl
```

```sh
XLANG_WEBVIEW_MANUAL="$PWD/webview/examples/dispatch_manual.html" xl run ./webview/examples/dispatch_manual.xl
```

- `fileUrl(path)` 把本机绝对路径转换成文件 URL。Windows 使用带盘符的路径，Linux 使用单个斜杠开头的路径。相对路径、网络共享路径、已有 URL 和内嵌零字节都会触发 `ValueError`。传入原始文件名即可，`#`、`%`、空格和中文按 UTF-8 字节编码。
- `Window.navigateFile(path)` 发起导航，`navigateFileStatus` 返回原生状态码。关闭的窗口返回 `WEBVIEW_ERROR_INVALID_STATE`，路径格式错误返回 `WEBVIEW_ERROR_INVALID_ARGUMENT`。成功只表示发起了导航。需要确认加载结果时，可参考 [跨页面回调测试](test/file_navigation.xl)，由新页面报告实际内容。

## Examples and verification

Run `examples/window.xl` for a complete window and `test/integration.xl` to
verify multiple bindings, dispatch, a JavaScript promise round-trip and
callback retirement. `test/embedding.c` uses a caller-owned native window
to check that closing the browser preserves the host and retires pending
dispatch. It also checks callback ownership after retention fails, a
duplicate binding is refused, and the original binding is removed.
The native fixture links the package bridge and the platform
GUI libraries (`ole32` on Windows and `gtk+-3.0` on Linux). A native display
or Xvfb is required for these tests on Linux. `test/status.xl` exercises
native status codes, invalid arguments, and JavaScript promise results.
Run `examples/synchronous.xl` for a JSON round trip with automatic replies.
`test/worker.xl`, `test/callback_errors.xl`, and `test/binding_scope.xl` cover
worker dispatch and stop, exception propagation and binding replacement.

From the repository root use the following commands with the staged package
parent directory, the release CLI and the webview 0.12.0 SDK include root.

```sh
python tools/check_native_extlib.py webview --cli "$CLI" --package-root "$PACKAGES"
python tools/check_webview_host.py --cli "$CLI" --package-root "$PACKAGES" --headers "$HEADERS"
```

The second command builds a temporary test-only host for `test/hosted.xl`
and `test/unavailable.xl`. It runs a caller-owned GUI loop and separately
induces creation failure using COM MTA on Windows or no display on Linux.
It also compiles `test/embedding.c` against the staged bridge and
`test/slot_lifetime.c` against the binding source. The latter injects
allocation, callback retention, unbind and destroy failures and delayed delivery.
The native host runs six pairs of calls in one page. Each pair uses the
original C return path and the cancellable managed reply path. The page
checks fulfillment with undefined, null and an object, rejection with
undefined or a string and the Error for malformed JSON. It consumes all
replies before shutdown. The host checks reference counts after unbinding.
It pauses a worker during submission and reuses the same native address
after closing to check cancellation and callback ownership.
Use GCC and the platform GUI development libraries for these native tests.
