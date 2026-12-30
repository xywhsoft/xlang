# sciter

Two windowed Sciter engines are supported by this binding. Use
`Window(enginePath, true)` for the classic TIScript SDK with ABI 9 or
`Window(enginePath)` for the modern JavaScript SDK with ABI 10. Supply
the absolute path to the correct engine from the SDK for your platform.
Each bridge translation unit uses its matching SDK headers and validates
the API table version before making calls.

Create and use windows and their values on the main GUI thread. Use `html` to
load a page and `evalInteger` to retrieve an integer script result. Call `run` to
show the native window and enter that engine's event loop until it closes.
The classic Linux engine uses GTK 3 and the modern Linux engine supplies
its own windowing layer. Classic GTK hooks window destruction for the
duration of `run`. A helper window can close without terminating another
window's loop. Closing a hidden window needs no main loop. If the host
interrupts the GTK loop, the hook is removed before `run` returns and
closes the window. Do not reenter `run` on the same window or from a
script callback. See the [GTK loop test](test/gtk_loop.cpp).

## 按元素查找行为资产

[标签分流](examples/label_route.xl)给 A17 工位的根元素挂上 `LabelPrinterXL` 标记。
有标记时走打印分支，撤销后转人工处理，输出 `A17 print then manual`。
这个范例只模拟工位能力，不会访问打印机。

- `element.markAsset(name)` 返回状态和可空的 `EventSubscription`。保留订阅才能让
  标记持续生效。用 `close()` 主动解绑。只在当前元素上响应 SOM 查询，同名标记可在
  不同元素上独立撤销。标记没有属性和方法。请使用少量固定名称，引擎会缓存类描述。
- `element.asset(name)` 按名称调用 `SciterGetElementAsset`。成功时返回
  `SCDOM_OK` 和持有独立引用的 `Value`，类型为 `T_ASSET`。用毕关闭值。
  解绑标记后应重新查询，不要依靠旧值继续访问行为。窗口关闭后值不可用。
- 两套锁定引擎在名称不匹配时均返回 `SCDOM_OPERATION_FAILED`，值为空。
  这个状态也可能由其他操作失败引起。需要区分设备故障时请单独检查设备状态。
  名称为空或含零字节返回 `BAD_INPUT`。查询可同步触发 `HANDLE_SOM`，
  此时同一窗口内再次查询或新挂标记会得到 `BUSY`。
- 此处用的是 SOM 资产。旧版 `SciterGetObject` 和
  `SciterGetElementNamespace` 的输出类型为脚本虚拟机句柄。
  在两套 Windows 引擎的根元素试验中这两个入口都返回了错误码 5，
  未写入有效对象。常规元素脚本数据可通过 `expando()` 读取。

## 同一引擎内共享只读整数

[月台容量](examples/dock_limits.xl)用两个窗口分别计算东西月台的空位。
在装入页面前调用 `owner.setGlobalIntegers("DockLimitsXL", limits)`，
其中 `limits` 是 `array<c_int>`。脚本用 `DockLimitsXL[0]` 取第一项。
数组按值复制。由原窗口再次设置同名数组时，已持有该对象的页面也能
读到新值。空数组、越界和已撤销的对象都返回空值。

所有同引擎页面都可以读这些数据。只发布可公开的数值，使用少量固定、
不与已有脚本全局变量冲突的标识符。SDK 要求类型描述符在引擎存续期间
有效，桥接层会保留每个名称的描述符。请在窗口所属的 GUI 线程调用。
空名称或包含零字节的名称返回 `BAD_INPUT`，其他窗口尝试覆盖同名对象
或在同步选择器回调内操作时返回 `BUSY`。只有发布窗口可以撤销自己的对象。

`owner.releaseGlobalAsset("DockLimitsXL")` 先清空副本，再请求引擎
注销名称。关闭发布窗口也会清空副本。已读取到脚本变量中的数字仍由
页面持有。锁定的 Windows 标准版在下次载入页面时反映名称的注册与注销，
旧页面的引用保持空值，即使同名对象再次发布。经典版能立即读到新对象，
会拒绝注销并返回 `REJECTED`。此时旧名称仍然存在，数据已清空，在引擎
释放该引用前不可复用该名称。撤销未知名称同样返回 `REJECTED`。

**Master style sheets**

Use `sciter.appendMasterCss(engine, css, legacy=false)` on the GUI thread
before opening windows. [Stock labels](examples/stock_labels.xl) gives two
packing stations the same low-stock marker and checks the resulting DOM.
Pass the same absolute path and ABI flag as for `Window`. The CSS argument is
a UTF-8 byte span. A return value of zero means that Sciter accepted the call.
It does not validate each rule.

`setMasterCss` replaces the engine's entire master sheet, including default
rules that affect controls and document structure. Use it only when supplying
a complete replacement. There is no getter or automatic rollback. To change
just the current document, use `window.setCss`. The two SDKs have separate
master sheets. After the last window closes, the pinned Windows classic
engine clears the sheet. Linux classic and the standard engines retain it.
For consistent behavior across platforms, set the complete sheet at the
start of a fresh session before appending any extra rules. Each engine's
test runs in its own process.

An empty path returns `BAD_INPUT`. A NUL in the path raises `ValueError`.
A missing or incompatible module returns `WRONG_ENGINE`, a missing entry
returns `UNSUPPORTED`, and a rejected request returns `REJECTED`. A call from
a synchronous DOM selector callback returns `BUSY`.

`Window.loadFile(path)` takes an absolute path or a URL accepted by the
selected engine. `loadHtml(content, baseUrl?)` accepts a string or bytes
and passes the byte length directly. Use a base URL to resolve relative
resources and `setHomeUrl(url)` to set the engine's `sciter:` resource base.
For Windows drive paths, the classic engine accepts local URLs in the form
`file://C:/path/page.htm`.

## 清单勾选和控件行为

[复核清单](examples/checklist.xl)用标准引擎打开隐藏窗口。扫描前读取 `STATE_CHECKED`，
未选中时才调用 `Element.click()`，避免第二次扫描同一货号时取消勾选。

- `click()` 发送 `DO_CLICK`。`behaviorEmpty()` 和 `behaviorValue()` 返回状态和结果，
  `setBehaviorValue(value)` 返回状态。先检查状态。两个引擎中，原生复选框接受点击，
  普通文本框对行为层的读值请求返回 `SCDOM_OK_NOT_HANDLED`。表单控件可用
  `controlValue()`、`setControlValue(value)`。没有处理请求时的 `false` 或 `null`
  不能用来判断控件为空。
- 自定义控件通过 `element.subscribe(handler, sciter.HANDLE_METHOD_CALL)` 订阅。
  先检查 `view.group()`，再读取 `view.methodId()`。只对实际处理的请求返回 1。
  其他组或其他方法返回 0，交给后续处理程序。结束时关闭订阅。
- `IS_EMPTY` 用 `view.setMethodEmpty(1)` 或 `view.setMethodEmpty(0)` 回答。
  `SET_VALUE` 用 `Value.copyFromEvent(view)` 复制输入。`GET_VALUE` 用当前窗口创建的
  `value.replyToMethod(view)` 回答，复制成功后可以立即释放源值。
  借用的事件视图仅在本次回调中有效，返回值副本随所属窗口关闭而失效。
- 绑定在调用期间持有元素和源值，区分窗口已关闭、引擎不同、同引擎不同窗口及参数错误。
  方法号和布局按两套 SDK 分别核对。未暴露任意原生参数指针。
  [两套控件测试](test/behavior_fixture.xl)包含自定义控件、取消订阅和回调异常后的恢复。

## 按窗口收集脚本与页面诊断

[库存警告](examples/stock_warning.xl)用标准引擎执行一条库存规则。页面通过
`console.warn` 报告 B17 只剩 3 件，宿主读取消息后关闭窗口，输出 `Stock warning B17 3`。
需要设置 `XLANG_SCITER_ENGINES` 指向包含两种引擎的目录。范例使用隐藏窗口。

- 在界面线程调用 `window.startDiagnostics(capacity)`，容量为 1 到 4096 条，默认 128。
  再次启用已运行的队列会返回 `BUSY`。经典引擎脚本可使用 `stdout.println`。
  `hostCallbackAttached()` 用引擎返回的宿主参数核对窗口归属，不暴露原生地址。
- `nextDiagnostic()` 返回状态和最早的一条消息。队列为空时返回 `HV_OK, null`。
  `message` 采用 UTF-8 并保留内嵌零字节。消息独立于窗口。来源 `source` 可为
  `OUTPUT_DOM`、`OUTPUT_CSSS`、`OUTPUT_CSS` 或 `OUTPUT_SCRIPT`，严重程度
  `severity` 可为 `OUTPUT_INFO`、`OUTPUT_WARNING` 或 `OUTPUT_ERROR`。未知编号原样保留。
- `diagnosticStatus()` 依次返回状态、队列条数、丢弃总数和启用状态。
  每条回调最多 65536 个 UTF-16 代码单元，队列合计最多 1 MiB UTF-8 正文。
  容量不足或转换失败时保留旧消息并增加丢弃计数。消息按回调分段，可能含换行。
- `stopDiagnostics()` 停止接收，仍可取出旧消息。成功重启后计数与队列清空。
  关闭窗口释放未读取的消息。原生回调只复制内容，应用可在脚本调用返回后读取。
  一个窗口只使用一个诊断接收器。不同引擎报告的错误可能不同，仍需检查脚本求值状态。
  本接口只设置指定窗口的接收器，不操作全局接收器。

## Named script calls

[Order quote](examples/order_quote.xl) passes a unit price and an item count to
the page as two integer arguments. The page adds shipping for a small order
and returns 1340 cents.

- `Window.callFunction(name, arguments)` calls a global function with
  `SciterCall`. Its Boolean result maps to `HV_OK` or `EVAL_FAILED`.
- `Element.callFunction` resolves a function in the element's document or
  frame. `Element.callMethod` calls a method on the element.
  `Element.evalValue(source)` evaluates code in that element's context.
  These calls preserve the native DOM result code.
- Each method returns a status and a nullable `Value`. Inspect both.
  A failed SDK call can still supply a diagnostic or an undefined value.
  On both pinned engines a window call can report success even when the
  function throws a string. The standard engine returns a string tagged
  `UT_STRING_ERROR`. The legacy engine returns an ordinary string.
  For the same function on a document element, the legacy engine reports
  `SCDOM_OPERATION_FAILED` and the standard engine reports success.
  Check the type and units, and define an explicit application result
  format when a string could represent either success or failure.
- Omit arguments for a zero-argument call or provide an array from the same
  window. Each item is copied before script execution. Empty names and
  names with embedded NUL are rejected. A callback may close the original
  array or element. Closing the window during execution returns `CLOSED`
  and discards the result. Keep script source trusted and pass application
  data through the argument list.

## 把补货看板嵌入 GTK 3

[补货看板](examples/reorder_tile.xl)根据库存、预留量和目标库存计算整箱订货量。
A17 有 13 件库存，预留 3 件，目标 24 件，每箱 6 件，因此需要 3 箱。
Linux 使用经典引擎的 `SciterCreateWidget`，Windows 使用普通经典窗口。

```xl
auto panel = sciter.Window(path, true, 320, 100, gtkWidget=true)
point child = panel.gtkHandle()
```

在 GTK 主线程把借用的 `child` 传给宿主。例如 C 端可用
`gtk_container_add(GTK_CONTAINER(box), GTK_WIDGET(child))`。保留 `panel`，
先把控件加入以 `GtkWindow` 为根的容器，再加载文档。只有尚未挂载的 `GtkBox` 仍然不够。
没有宿主的独立程序可以像范例一样先调用 `panel.attachGtkPreview()`，让绑定创建隐藏的顶层窗口。
该方法仅适用于尚无父容器的经典 GTK 控件，成功时返回真。重复挂载、普通窗口及关闭后均返回假。
加载成功后，绑定会在 GTK 子控件上调用一次引擎更新，不显示隐藏窗口，也不启动事件循环。
这样可以在加载后立即关闭预览。预览窗口随控件关闭，外部宿主由调用方管理。
挂载前调用 `loadHtml`、`loadFile` 返回 `BUSY`，
调用 `html` 抛出 `RuntimeError`。这时仍可挂载并重试。

由宿主驱动 GTK 事件循环。`panel.show()` 只显示控件，`panel.run()` 拒绝嵌套循环。
普通窗口、非创建线程和已关闭的控件返回空指针。Windows 不提供此创建方式。
`gtkWidget` 不能和标准引擎、Win32 宿主或 DirectX 同用。

绑定通过 [g_object_ref_sink](https://docs.gtk.org/gobject/method.Object.ref_sink.html)
持有一个引用，允许宿主移除后重新装入。`panel.close()` 只销毁子控件。宿主先销毁时，
先前借用的指针立即失效，仍需关闭 `panel`。即便另有引用，也不能查询
[已销毁的 GTK 控件](https://docs.gtk.org/gtk3/method.Widget.destroy.html)。
[原生宿主测试](test/gtk_widget.cpp)需要源码目录、经典版 SDK、GTK 3 和图形会话。
它覆盖容器移除与重新装入、两种关闭顺序、额外引用和相邻控件的存活状态。

## 在 Win32 宿主中嵌入 Sciter 面板

[月台看板](examples/dock_panel.xl)把车次和托盘数写入一个独立的 HTML 面板。
Windows 范例在隐藏的测试窗体内创建面板。接入应用时可直接传入现有窗体的 HWND。
Linux 范例在普通 Sciter 窗口中复用同一段更新逻辑。

```xl
auto view = sciter.Window(engine, false, 320, 140, sciter.Win32Host(parent))
view.html("<html><body>Dock 3</body></html>")
view.show()
```

- `parent` 必须是当前 UI 线程上的有效 Win32 窗口。宿主保留父窗口的所有权。
  子窗口从父窗口客户区左上角开始，初始隐藏，调用 `show()` 显示。
  调整布局可通过根元素的 `nativeWindow()` 得到子 HWND，交给宿主布局代码。
- 默认使用 `SciterProcND`，未处理的消息交给 `DefWindowProcW`。
  经典引擎还可传入 `sciter.Win32Host(parent, true)` 直接使用 `SciterProc`。
  标准引擎拒绝后一种模式。
- 嵌入视图共用宿主的事件循环，调用 `run()` 抛出异常。需要处理定时任务时可在宿主循环
  调用 `pumpMessages()`。关闭子视图不会退出宿主。若先销毁父窗口，已保留的 DOM 句柄
  会失效，仍须调用 `view.close()` 释放包装对象。所有创建、使用和关闭操作都在 UI 线程执行。
- `test/win32_host.xl`、`test/win32_host_errors.xl` 和 `test/win32_host_native.cpp`
  覆盖两种关闭顺序、消息循环保护、错误线程和无效句柄。非 Windows 平台不创建 Win32 子窗口。

## 在现有 Windows 主循环中处理窗口消息

[扫码入库](examples/scan_queue.xl)在标准引擎中投递两次称重事件，按帧处理，得到 12 kg。
有自己的帧循环时，用 `Window.pumpMessages(limit=32)` 代替阻塞的 `run()`。
返回值依次为状态、已分发的 Win32 消息条数、是否看到线程退出请求。

- 窗口不会自动显示。需要界面时先调用 `show()`，然后在创建窗口的线程按帧调用。
  只从目标窗口和子控件取消息。其他窗口仍由宿主程序处理。发现 `WM_QUIT` 时停止，
  将退出码留给外层循环。返回时窗口可能已经关闭，注意检查 `CLOSED`。
- 标准引擎每次还会执行一次应用级调度，检查待处理任务和计时器。因此消息条数为零时，
  脚本或其他标准引擎窗口的回调仍可能运行。条数上限只约束从队列取出的 Win32 消息，
  不约束回调个数或耗时。经典引擎先调用自己的消息翻译器，再按需使用系统翻译器。
- 上限必须在 1 到 4294967295 之间，否则返回 `BAD_INPUT`。跨线程、回调重入或已有窗口
  循环时返回 `BUSY`。Linux 返回 `UNSUPPORTED`，范例在该平台改用同步投递。

## Window variables and atom names

[The reorder example](examples/reorder.xl) passes the quantity on hand into a
standard engine page without building JavaScript from input data. Set
`XLANG_SCITER_ENGINES` to the package resources directory and run the example
on a desktop. It reads back an order for 33 units.

`Window.setVariable(name, value)` requires a live value from the same window.
The adapter passes a temporary SDK copy so that replacement can release a
native function and close the original wrapper. Closing the window from that
release callback yields `CLOSED`. The write may already have taken effect.
`Window.getVariable(name)` returns the SDK status and an owned value. Close
the result when done. Closing the window invalidates its values.

Use the standard engine for the example. The standard table uses a narrow
name. The classic table takes a UTF-16 path. On the pinned classic Windows
engine both calls returned zero, but even a declared script variable kept
its previous value and the output was undefined. Check the returned type
before using it. Neither method targets a null window or global application
state. Embedded NUL in a name is rejected.

`Window.atomValue(name)` interns a string or a byte sequence through the
engine's narrow API. Store the returned uint64 only for that engine session.
`atomNameBytes(id)` copies the callback bytes, including an empty name.
A failed lookup yields `REJECTED` and null. Use ASCII identifiers for portable
round trips. The two engines may encode non-ASCII names differently.

## 在 DirectX 窗口和纹理上绘制

[仓位占用条](examples/capacity_strip.xl)把 75 个已占用的仓位绘制到 100 像素宽的纹理上，
在视图关闭后读取中间一行，核对已占用与剩余数量。Windows 路径使用经典引擎和
D3D11 的 WARP 软件驱动，Linux 路径使用标准引擎的无窗口位图。

```xl
auto view = sciter.Window(sciter.enginePath(folder, true), true, 320, 160, directX=sciter.DX_WARP)
view.html("<html><body>Dock 3</body></html>")
auto status, pixels = view.paintDirectXTexture()
view.close()
```

- `Window` 的 `directX` 默认为 0。仅 Windows 经典引擎窗口支持非零值。`DX_WARP` 用软件设备，
  `DX_HARDWARE` 请求硬件设备，创建失败时不自动降级。每边至多 16,384 像素，
  总像素数至多 16,777,216，实际可用尺寸还受设备能力限制。此模式自建固定尺寸
  的窗口和交换链，不能同时指定 `Win32Host`。
- `paintDirectXWindow(element=null, frontLayer=false)` 绘制到后台缓冲，窗口已经
  显示时提交画面。经典 ABI 9 对空元素的窗口绘制返回失败，省略元素时绑定显式取根。
  `paintDirectXTexture(element=null)` 每次在同一设备上创建独立纹理，缺省绘制整个文档。
  元素必须仍属于当前文档。两者均返回状态及可空字节串，成功时是从上到下的 BGRA 数据，
  每行恰为宽度乘 4 字节，可在重绘和关闭后保留。
- `test/directx.xl`、`test/directx_errors.xl` 和 `test/directx_native.cpp` 测试
  WARP 下的窗口与纹理读回、元素归属、跨线程调用和文档失效。这里没有验证硬件驱动、
  可见窗口的显示效果或跨设备纹理共享。接口不接管外部交换链。

## Windows 经典引擎的 Direct2D 和 DirectWrite

[标签工作站](examples/label_station.xl)检查系统中是否有 Segoe UI，
没有时用通用无衬线字体。范例在桌面环境运行，将 `XLANG_SCITER_ENGINES` 指向包内
`resources` 目录。程序在隐藏窗口中生成 N12 的闸口标签，读回文本后退出。

- `Window.withDirectWriteFactory(visit)` 把工厂借给同步回调。
  `view.systemFontCount()` 返回状态和系统字体家族数量。
  `view.hasFontFamily(name)` 返回状态和 0 或 1。未安装的字体返回成功和 0。
  空名称或内含零字节的名称返回 `BAD_INPUT`。
- `Window.withDirect2DFactory(visit)` 提供绘图工厂。
  `view.desktopDpi()` 返回状态和桌面横纵 DPI。需要窗口所在显示器的 DPI 时应另行查询。
  在另一种工厂上调用上述方法会返回 `BAD_INPUT` 和清零的输出。
- 回调返回 1 表示成功，返回 0 时外层得到 `REJECTED`。抛出的异常继续传播。
  `FactoryView` 只在本次回调内有效。原生代码可用 `borrowedHandle()` 借用
  `IDWriteFactory*` 或 `ID2D1Factory*`，不得释放这份借用引用。回调结束时绑定释放
  SDK 交出的引用。若在回调内关闭窗口，本次调用返回 `CLOSED`。
- `Window.renderDirect2D(target)` 把当前文档画到宿主提供的有效
  `ID2D1RenderTarget*` 上。先在工厂回调内创建目标，随后在回调外调用绘制。
  目标由宿主保管和释放。调用前应结束宿主的绘制周期，Sciter 自行调用
  `BeginDraw` 和 `EndDraw`。空指针会被拒绝，绑定无法验证任意非空地址。
  [原生测试](test/factory_native.cpp)使用软件 DC 目标和 32 位位图核对颜色。

这三个窗口方法应在创建窗口的线程调用。跨线程和回调内重入会返回 `BUSY`。
标准引擎和 Linux 没有这组工厂或渲染入口，合法调用返回 `UNSUPPORTED`，
不执行回调。这里的像素测试只覆盖软件目标，不涉及 GPU 纹理共享。

## 无窗口 HTML 位图

`BitmapView` 通过标准引擎 ABI 10 的 `SciterProcX` 在内存中绘制 HTML。
经典引擎的消息布局不同，传入经典引擎会在创建时触发 `RuntimeError`。
[装箱进度条](examples/packing_strip.xl)演示了在自己的宿主中使用像素结果，
无需创建系统窗口或调用 `Window.run()`。Linux 验收仍使用图形显示环境。

```xlang
auto panel = sciter.BitmapView(sciter.enginePath(engines), 160, 24)
try
    panel.loadHtml("<html style='background:#105030'><body></body></html>")
    bytes frame = panel.paint()
    assert frame.length == 160 * 24 * 4
finally
    panel.close()
end
```

- 在主 GUI 线程创建、调用和关闭。一个视图持有一块绘制缓冲区。
  宽高分别限制为 1 到 16384，像素总量最多 16,777,216。超过限制时抛出
  `ValueError`。调整尺寸时新旧缓冲区会短暂共存。若引擎拒绝调整，旧帧仍可用。
- `loadHtml(html, baseUrl)` 接收 UTF-8 文档和可选的资源基址。调用
  `paint()` 取得整帧副本，从左到右逐行排列，每行恰好 `width * 4` 字节。
  SDK 允许 BGRA 或 RGBA。配套 Windows 引擎实测为 BGRA。前一帧可在重绘、
  调整尺寸和关闭后继续使用。宿主自行安排重绘和异步资源的等待。
- `paintRegion(x, y, width, height)` 以位图左上角为原点，按像素指定重绘矩形。
  传给引擎的右边和下边为开区间。返回独立副本，每行 `width * 4` 字节，
  没有左右填充。宽高必须为正，范围需完整落在当前视图内，越界抛出
  `ValueError`。这能减少宿主复制的字节数，实际重绘范围由引擎决定。
  [货架状态灯](examples/shelf_lights.xl)只读取第二盏灯的窗口并对比补货前后的结果。
- `resolution(dpi)` 设置像素密度，`heartbeat(ticks)` 接受宿主的 32 位
  毫秒计数。`focus(got)`、`mouse(event, x, y, buttons, modifiers)`
  和 `key(event, code, modifiers)` 转发输入。使用标准引擎的
  `KEYBOARD_STATE_*` 修饰位，`KEY_CHAR` 接收 Unicode 标量。
  这些消息返回引擎的处理标记，未处理时宿主可继续分发。
- 默认 `directX=0` 创建内存位图。Windows 上可用
  `sciter.BitmapView(engine, 47, 21, directX=sciter.DX_WARP)` 选择 D3D11
  软件设备，或用 `DX_HARDWARE` 请求硬件设备。仅标准引擎支持这条无窗口路径。
  [冷库警示带](examples/cold_display.xl)只读回 41 × 5 个像素，Linux 使用内存位图。
  纹理格式为 BGRA8。读取时只复制所选矩形，按从上到下的顺序去除行填充，返回独立的字节串。
- 每个标准引擎首次创建 D3D11 设备后，在桥接模块生存期内固定使用该设备和创建线程，
  关闭最后一个视图也不会切换设备。同一引擎可交替使用内存位图和纹理。每个视图独立
  持有自己的纹理，调整尺寸成功后才释放旧纹理。请选择一种驱动，在主 GUI 线程使用。
  参数非法抛出 `ValueError`，非 Windows、跨线程创建纹理、驱动切换或设备不可用时
  抛出 `RuntimeError`。接口不暴露设备地址，不做硬件到软件的自动回退。
- `close()` 可重复调用，也会使同一视图的所有别名失效。对已关闭的视图
  绘制或发送输入会抛出 `RuntimeError`。若引擎拒绝关闭，显式 `close()`
  抛出异常并保留句柄，可在创建线程重试。构造失败或析构时若引擎仍拒绝销毁，
  桥接层会保留视图地址和缓冲区。此线程下次创建视图时先重试销毁，仍被拒绝
  则停止创建。若没有后续重试，相关内存将保留至进程退出。
- 首次加载同一路径的引擎期间，重入或并发加载会返回失败，可在加载结束后重试。
  该保护仅针对引擎缓存，窗口和位图操作仍须在 GUI 线程执行。

## Offscreen images and drawing

Run [the stock chart](examples/stock_chart.xl) with `XLANG_SCITER_ENGINES`
pointing to the package's resources directory. Set `XLANG_SCITER_CHART` to
a writable PNG filename to save the chart. The example also decodes the
PNG and checks the resulting dimensions in memory.

- `Window.createImage`, `imageFromPixmap` and `loadImage` return a status
  and a nullable `Image`. Packed pixel input has four BGRA bytes per pixel.
  The default uses premultiplied alpha. The classic engine supports the
  ignore-alpha and premultiplied modes. The standard SDK also defines raw input.
- `Image.info` reports width, height and alpha use. Use `rgba` to obtain
  an engine color, `clear` to fill the image and `save` to collect independent
  bytes. PNG is the default. Raw, JPEG and WebP follow the selected engine.
  JPEG and WebP quality must be 10 through 100. Windows classic returned
  GRAPHIN_PANIC when decoding its own 8×8 JPEG test image. The direct SDK
  call returned the same result. Check status for each operation.
- Use `Image.paint` to draw within the SDK callback. Its arguments are the
  graphics context and the image dimensions. Return GRAPHIN_OK on success.
  The callback can use lines, rectangles, arcs, ellipses, stars, colors,
  stroke settings, transforms, clipping, coordinate conversion and
  `drawImage`. Angles are radians. Omit both destination dimensions for
  the natural size and both source dimensions for the full image.
  Keep clip and save/restore operations in reverse nesting order.
- The context expires on return or exception. Attempts to keep or reenter
  the same image for drawing, mutation or export during painting return BUSY.
  A retained image reference protects the backing store if the original is
  closed by the callback. Cross-engine drawing returns WRONG_ENGINE.
  `Image.graphics()` exposes the direct SDK constructor. Both pinned Windows
  engines returned GRAPHIN_NOTSUPPORTED for it. The Windows standard engine
  returned the same code for `fillMode`. Use `Image.paint` for portability.
- `retain()` on an image or independently created context shares the native
  resource with a separate reference. Use and release all handles on the
  creating GUI thread. Image bytes and retained images survive window closure.

Compile `test/graphics_native.cpp` for each SDK as for `resources_native.cpp`.
Its two arguments are the engine path and result log. It compares native
codec output and decode statuses with the bridge and injects first and
later output allocation failures. It also compares the entire 64×64 vector
rendering against the same scene drawn through the SDK directly.

### Paths, gradients and point lists

[The trend chart](examples/trend_chart.xl) turns daily request counts into a
filled area and a line. Set `XLANG_SCITER_TREND` to a writable PNG path to
save its 320×144 result. Use the same engine directory as the stock chart.

- Call `createPath()` on an image or a live canvas. A path owns its native
  reference independently of the canvas. `retain()` shares the geometry.
  Close each reference on its creating thread. `closePath()` joins the
  contour back to its start and keeps the path usable. `close()` releases it.
- Start with `moveTo`. Append `lineTo`, `arcTo`, `quadraticCurveTo` or
  `bezierCurveTo`. Set the final relative argument to true for offsets.
  `arcTo` takes endpoint x/y, rotation in radians, radii x/y, then the
  large-arc, clockwise and relative flags.
- `drawPath` accepts DRAW_FILL_ONLY, DRAW_STROKE_ONLY or the default
  DRAW_FILL_AND_STROKE. Pair `pushClipPath(path, opacity)` with `popClip()`
  in reverse order alongside box clips and saved states. Keep opacity in [0, 1].
- `polyline` and `polygon` take alternating x/y coordinates in an
  `array<float>`, at least two points for lines and three for polygons.
  `roundedRectangle` takes four pairs of nonnegative corner radii.
- Pass at least two `ColorStop(color, offset)` values in nondecreasing
  order with offsets in [0, 1]. Use `lineGradientLinear` or
  `fillGradientLinear` with endpoints. Use `lineGradientRadial` or
  `fillGradientRadial` with a center and two positive radii.
  Arrays are copied for the duration of the call. Invalid geometry, stop
  order or drawing modes yield GRAPHIN_BAD_PARAM.

### Text and document snapshots

[The packing label](examples/shipping_label.xl) draws an order number and
a destination using class-based and inline CSS. Set `XLANG_SCITER_LABEL` to
a writable filename to save the PNG.

1. Load a document. Call `element.createText(content, className)` using an
   optional class name without a leading dot, or `createStyledText(content, css)`
   with a list of style declarations. A class name cannot contain a NUL.
2. Read `layout.metrics()` for a status and a snapshot containing `minWidth`,
   `maxWidth`, `height`, `ascent`, `descent` and `lines`. After `setBox(width, height)`,
   measure again. Font availability and wrapping depend on the engine. On
   Windows the same 96-pixel box reported three lines in classic and one in
   standard. Direct SDK calls returned the same measurements.
3. In an image paint callback use `g.drawText(layout, x, y, position)`.
   Anchors match a numeric keypad, from 1 at bottom left to 9 at top right.
   The default is 7 at top left. Use 5 for centered labels.
4. Each layout reference holds the source element. Closing the element
   wrapper is safe. `retain()` shares the layout including box changes.
   Loading another document or closing its window invalidates every layout
   for that document. Subsequent calls report CLOSED. Close the references
   on the creating GUI thread.

`element.snapshot()` returns a status and a separately owned image of the
element. The standard SDK exposes this operation. The classic ABI does not
have that slot and returns GRAPHIN_NOTSUPPORTED. The image and saved bytes
remain available after the original page is gone. The native comparison in
`test/graphics_native.cpp` checks text metrics before and after setting the
box and checks the snapshot result against the matching SDK.

## Element data delivery

[The inventory card](examples/stock_card.xl) reads a four-byte stock record
from an in-memory application resource, then calculates the available
quantity after the window closes. Set `XLANG_SCITER_ENGINES` to the package's
absolute resources directory. The standard engine can briefly show its window
while waiting for the record.

Subscribe to `HANDLE_DATA_ARRIVED` on the receiving element **before** calling
`element.requestData(url, kind=RT_DATA_RAW, initiator=null)`. Keep the
subscription alive through delivery. Request submission returns a DOM status.
The callback can run inside the request or later in the GUI loop. Keep a
timer or another cancellation path for requests that never deliver. Use
`Window.onResource` to serve application URLs locally. The initiator must
belong to the same window. Empty URLs and embedded NULs are rejected.

Inside the callback, `view.arrival()` returns the accessor status, resource
type, response status and byte count. The response is the engine's raw value.
A local response can have status zero with nonempty bytes. On the pinned
Windows engines the same local raw request produced type 1 on classic and
type 5 on standard. Check the URI and payload before interpreting a record.

- `arrivalUri(view)` returns the status and a UTF-8 copy. A missing URI gives
  `SCDOM_OK_NOT_HANDLED`.
- `arrivalBytes(view)` returns the status and an owned binary copy. A missing
  buffer yields null and a present zero-length buffer yields empty bytes.
- `Element.fromEventSource(view)` retains the initiator if supplied. Close that
  handle independently. The event view itself expires on return.

Compile `test/arrival_native.cpp` once per engine using the same options as
`test/variables_native.cpp`. Pass the engine file and output log. This calls
the SDK directly and compares the notification fields with the accessors.

## Form requests with an element

See [delivery_quote.xl](examples/delivery_quote.xl) for a local delivery
estimate. It posts a service choice and two parcels through a single
window. The host reads the form and returns a quote without a network service.

`Element.httpRequest(url, method=GET_ASYNC, parameters=[], kind=RT_DATA_RAW)`
accepts an ordered array of `RequestParam(name, value)`. Duplicate names,
empty values and Unicode are preserved when passed to Sciter. A zero byte
in the URL, name or value returns `BAD_INPUT`. The four modes are
`GET_ASYNC`, `POST_ASYNC`, `GET_SYNC` and `POST_SYNC`.

Keep the window and event subscription alive for `HANDLE_DATA_ARRIVED`.
Check both the immediate DOM result and the later response. On Windows,
both engines returned `SCDOM_OPERATION_FAILED` for sync requests completed
by the local `LOAD_MYSELF` handler, then delivered status 200 and the
response bytes. Retrying on that return value alone can repeat a POST.
Use a single window loop for related requests. Classic Windows windows
do not set `SW_MAIN`. Closing a helper leaves the host loop running, and
`run()` returns when its own window closes. A host's `WM_QUIT` is preserved.
The example and tests use local `app://` handlers. They do not test
remote delivery, redirects, proxies or TLS.

## 读取 packfolder 资源包

[库存页面](examples/stock_bundle.xl)从 `stock.sar` 读取 HTML，在关闭归档后把已复制的页面交给窗口。
在候选包的 sciter 目录中运行，或把 `XLANG_SCITER_WINDOW_FIXTURES` 指向该包的 `test/fixtures`，
并将 `XLANG_SCITER_ENGINES` 指向 `resources`。示例和测试需要桌面环境。

用锁定 SDK 中的 `packfolder.exe bundle stock.sar -binary` 打包自己的目录。
将生成的二进制数据作为 `bytes` 传给 `Window.openArchive`，只打开可信的 SDK 归档。
包内路径使用 `stock/index.htm` 这样的相对名称。归档读取在 GUI 线程上进行。

- `openArchive(data)` 返回状态和可空的 `Archive`。绑定保存原始内容的副本，窗口关闭后仍可读取归档。
- `item(path)` 返回状态和可空的字节副本。成功时即使内容为空也能与查找失败区分。后续查找和关闭归档均不改变已经返回的内容。
- `close()` 调用上游关闭函数一次并释放本地副本。重复调用返回 `HV_OK`，关闭后读取返回 `CLOSED`。
- 空输入、空路径和含 NUL 的路径返回 `BAD_INPUT`。上游拒绝打开、读取或关闭时返回 `REJECTED`。缺少所需的 API 表项返回 `UNSUPPORTED`。

测试材料保存在 `test/fixtures/stock.sar.hex`，组包工具解码为 `stock.sar`。
原始目录中有三个文件，均无尾随换行。页面 `stock/index.htm` 的内容为
`<html><body><h1>Inventory 42</h1></body></html>`，`stock/note.txt` 为 UTF-8 的“库存”，
`stock/labels.bin` 包含字节 `00 41 FF 42 00`。用 `test/archive_native.cpp` 单独验证
借用指针的有效期、关闭失败和异常返回值。ABI 10 编译时定义 `XL_SCITER_TEST_STANDARD`。

## 读取和回填表单控件

[恢复配送路线](examples/dispatch_form.xl)在标准引擎上打开一个包含文本框的页面，
把草稿中的路线写回控件，提交前读取当前内容。设置 `XLANG_SCITER_ENGINES` 为包内
`resources` 的绝对路径，在图形桌面运行 `xl run examples/dispatch_form.xl`，
预期输出 `Dispatch route NW-08`。

- `Element.controlType()` 返回状态和引擎原始控件编号。两个版本通用的类型可直接用
  `CTL_EDIT`、`CTL_CHECKBOX` 等常量比较。classic 的 `CLASSIC_CTL_HTMLAREA` 为 12，
  `CLASSIC_CTL_RICHTEXT` 为 20。standard 的 `STANDARD_CTL_HTML_SELECTION` 为 12，
  `STANDARD_CTL_HTMLAREA` 为 20。请按窗口使用的引擎选择。
- `controlValue()` 返回状态和可空的 `Value`。读取的是控件当前值，初始 HTML 的
  `value` 属性可能仍是旧值。读取成功后用对应类型的方法取值，再调用 `close()`。
  关闭元素不会撤销已取出的值。关闭所属窗口后，值和元素都返回 `CLOSED`。
- `setControlValue(value)` 在调用期间保留一份 SDK 值，调用者仍负责关闭传入值。
  这沿用 SDK 的 `ValueCopy` 语义，对象可能共享底层数据。请传入同一窗口创建的值。
  跨窗口返回 `HV_BAD_PARAMETER`，跨引擎返回 `WRONG_ENGINE`。
- 三个接口均在窗口线程上调用。状态为零表示成功。缺少函数表入口时返回
  `UNSUPPORTED`，其余 SDK 失败码原样返回。请先检查状态再使用输出。
  `test/control_native.cpp` 覆盖读取失败清理、复制失败和写入回调内释放元素和值。
  ABI 10 的测试编译需定义 `XL_SCITER_TEST_STANDARD`。

## 局部排序和交换元素

[配送队列](examples/shipping_queue.xl)按单个数字的优先级排列服务，保留表头和合计行。
与配送表单使用相同的引擎目录和图形桌面。运行 `xl run examples/shipping_queue.xl`，
预期输出 `Priority queue Air Rail Road`。

- `parent.sortChildren(first, pastLast, compare)` 使用从零开始的半开区间。
  例如 `sortChildren(1, 4, compare)` 只排下标 1、2、3。空区间和单元素区间直接成功。
  区间逆序或越界返回 `SCDOM_INVALID_PARAMETER`。
- 比较器接收两个只在本次回调有效的 `ElementView`。按小于、等于、大于的顺序返回
  -1、0、1。用 `viewElementAttribute` 或 `viewElementText` 读排序键。
  需要在排序后访问元素时，在回调内调用 `Element.retain`，使用结束后关闭所得元素。
- 比较期间避免修改 DOM、执行脚本或启动事件循环。对同一窗口的普通元素和节点操作
  返回 `BUSY`，仍可读取回调视图。比较器抛错时异常会传回调用者，已经发生的重排
  不会回滚。关闭窗口会停止后续用户比较并返回 `CLOSED`。
- `element.swapWith(other)` 可以交换同一窗口中不同父元素下的两个位置。交换后已有
  引用仍指向原元素。拒绝跨窗口、祖先与后代互换，以及与无父节点的元素互换。
  同一元素和自己交换直接成功。
- 用 `test/sort_native.cpp` 检查获取第二个元素失败时的引用释放、重入和 SDK 错误码。
  ABI 10 的测试编译需定义 `XL_SCITER_TEST_STANDARD`。

## 在值列表中保留元素和节点

[库存选择](examples/stock_selection.xl)把选中的行放入 `Value` 列表，随后恢复该行并读取商品编号。
与配送表单使用相同的引擎目录和图形桌面。运行 `xl run examples/stock_selection.xl`，
预期输出 `Selected SKU P-42`。

- `Element.asValue()` 和 `DomNode.asValue()` 返回状态与可空的 `Value`，保存对原对象的引用。
  用 `Value.asElement()` 或 `Value.asNode()` 重新取得独立持有的句柄。取得成功后可以关闭值。
  对不匹配的值先检查状态和空结果。不要将这些引用持久化或传给其他窗口。
- 文本节点可以直接调用 `text()`。在两套 Windows 引擎上，元素节点的 `text()` 返回
  `SCDOM_OK_NOT_HANDLED` 和空值。要读它的文字，先用 `asElement()` 再读取。
- 关闭所属窗口后，未释放的值和句柄均失效。子树移到其他窗口后，如果引擎报告了不同的
  根窗口，尝试从旧值取回句柄会返回 `SCDOM_INVALID_PARAMETER`。应在目标窗口重新取得引用。
- `Element.expando(forceCreation=false)` 访问关联的脚本对象。两套锁定引擎的返回类型不同。
  classic 的元素脚本对象可以转回元素，standard 的对象在此操作上返回
  `SCDOM_OPERATION_FAILED`。需要稳定往返时请直接使用 `asValue()`。
- `Window.viewExpando()` 获取窗口脚本对象。classic 支持这一入口，当前 standard 函数表中
  没有该入口，返回 `UNSUPPORTED`。调用失败时不返回部分初始化的值。
  `test/envelope_native.cpp` 覆盖缺失入口、写入后失败、获取引用失败和跨窗口清理。
  ABI 10 的测试编译需定义 `XL_SCITER_TEST_STANDARD`。

## 在商品旁显示库位

通过 `root.childByTag("body")` 查找正文，避免依赖空 `head` 的位置。
`Element.childByTag(name)` 只遍历直接子元素，按文档顺序返回第一个标签名完全匹配的元素。
名称以引擎 `tag()` 的返回值为准，不自动转换大小写。找不到时返回 `(SCDOM_OK, null)`，
已关闭的元素或已被替换的文档返回 `(CLOSED, null)`。

把 `XLANG_SCITER_ENGINES` 指向包内 `resources` 目录，运行 `xl run examples/bin_hint.xl`。
[库位提示](examples/bin_hint.xl)读取选中行的库位属性，把它作为纯文本显示在该行右侧，
读取提示内容后关闭弹出层，预期输出 `P-42 Bin B-07`。范例自动结束，无需手动点击。

- `panel.showPopup(anchor, placement)` 要求面板和锚点是同一窗口中的两个不同元素。
  支持 `POPUP_BELOW`（默认）、`POPUP_LEFT`、`POPUP_RIGHT` 和 `POPUP_ABOVE`。
- `panel.showPopupAt(x, y, placement)` 使用相对 Sciter 窗口的坐标，位置按数字小键盘 1 到 9 编号。
  默认值 7 表示将面板左上角放到指定坐标。
- 面板或其子元素都能调用 `hidePopup()`。隐藏面板会保留元素句柄，替换页面或关闭窗口会使其失效。
  方法返回引擎状态。Windows 标准版引擎在成功隐藏后仍可能保留 `STATE_POPUP`，
  请勿轮询这个标志等待面板关闭。

## 用页面地址解析资源路径

[零件资料](examples/parts_link.xl)读取链接属性，用页面地址解析上一级目录中的相对路径。
设置 `XLANG_SCITER_ENGINES` 并运行 `xl run examples/parts_link.xl`，预期输出
`Parts app://warehouse/files/P-42.pdf`。示例在内存中载入页面，不打开 PDF 或请求远端资源。

- `Element.combineUrl(relative, capacity=4096)` 把链接交给 `SciterCombineURL`。
  容量以 UTF-16 编码单元计算，包含结尾零。容量为零、输入放不下或含有内嵌零时返回
  `BAD_INPUT`。SDK 报错时保留原码。结果缓冲区缺少结尾零时返回 `REJECTED`。
  请为解析后的完整地址预留空间，SDK 没有单独返回所需长度。
  在 Windows 多字节代码页下，经典和标准引擎都可能截断非 ASCII 链接末尾。
  适配器用两份等长 ASCII 文本交给引擎解析，再根据两次结果的差异还原原始字符。
  原有的百分号转义保持不变。两次结果不匹配或还原后的地址放不下时返回 `REJECTED`。
- `Element.typeName()` 复制 `SciterGetElementType` 返回的标签名称。已有的
  `tag()` 通过接收回调读取名称。两个结果都可在关闭元素后使用。
- `Window.engineClassName()` 复制引擎类名，SDK 返回空指针时给出 `REJECTED` 和空值。
  `graphicsCaps()` 原样保留 SDK 报告的整数。此值因引擎和驱动而异，不能用作实际渲染的验收依据。
- `Window.updateWindow()` 调用上游的窗口刷新函数。加载文档或排序期间返回 `BUSY`。
  成功表示刷新调用已返回，屏幕内容应另行验证。
- 编译 `test/links_native.cpp` 并分别传入引擎路径和输出文件路径，核对原生类名、能力值、
  临时字符串的复制、失效缓冲区和缺失入口。ABI 10 的测试编译需定义 `XL_SCITER_TEST_STANDARD`。

## Host resources and request ownership

`Window.onResource(handler)` installs one GUI-thread handler for both `SC_LOAD_DATA`
and `SC_DATA_LOADED`. `clearResourceHandler()` removes it. Replacement, removal
and window closure release the previous handler after any active call returns.
Explicitly close the window if the handler captures it. `ResourceView` expires
on callback return. `resourceUri(view)` and `resourceBytes(view)` copy the URI
and cached or received data. `view.status()` is valid on completion only.
`Element.fromResource(view, initiator)` retains either the principal or initiator
when present. A new document load during the callback returns `BUSY`.

For a load notification, doing nothing lets Sciter resolve the URI. Use
`view.discard()` to deny a load or `view.supply(bytes)` to supply it immediately.
A handler exception discards an undecided load. Once accepted, a response or
transfer of responsibility cannot be undone by the handler. The example
`examples/resource_loader.xl` serves a page and its relative CSS entirely from
memory. Set `XLANG_SCITER_ENGINES` to the package's absolute `resources` directory.
Include a charset declaration or UTF-8 BOM in multilingual HTML.

`ResourceRequest.acquire(view, mode)` calls `RequestUse` and returns a retained
request when the engine supplies a request ID. Missing IDs return
`REQUEST_NOTSUPPORTED`. Choose one of the following modes.

- `LOAD_OK` observes a request, leaving the load decision open. Read URLs,
  parameters, headers, response data, timings, proxy and completion status.
- `LOAD_MYSELF` transfers responsibility to the host. Set headers and MIME type,
  append chunks, then `succeed(status, data)` or `fail(status, data)` once.
- `LOAD_DELAYED` requires a later `deliver(bytes)` on the GUI thread. Keep the
  request alive and process the event loop. The two `test/resource_delayed_*.xl`
  programs deliver an SVG from a timer and check the actual load notification.

`loadFile()` reports the synchronous native result. An unfinished top-level
request may return `REJECTED` while the acquired request remains valid. Use
`completion()` and the completion notification to track subsequent work.
`close()` retires the reference, failing unfinished host-owned requests or
answering outstanding delayed requests with no data while the window is alive.
Window teardown invalidates all retained requests. Repeated completion returns
`REJECTED`. Closed requests return `CLOSED`.

`method()` maps classic method IDs to their HTTP names and reads the standard
engine's string directly. `legacyMethod()` exposes the original classic ID.
`requestor()` is standard-only. Use ASCII HTTP header values. Both pinned
Windows engines transform a tested Chinese value even through the direct SDK.
`test/resources_native.cpp` compares both paths, checks owner retention failure
and tests pending request teardown. Build once per SDK with the two include
roots, defining `XL_SCITER_TEST_STANDARD` for ABI 10. Pass the absolute engine
path and optionally a report file. The comparison concerns these engine versions.

## Window configuration

Call `setMediaType` before loading the document. `setCss(css, baseUrl?, media?)`
replaces the current document stylesheet. `setMediaVars(value)` accepts a
map built by the same window. `setOption(option, value, engineWide?)` passes
the SDK's pointer-width option operand. Select `engineWide=true` when the
SDK requires a null window handle. Pointer-valued options follow the selected
SDK's argument and lifetime requirements.

`ppi`, `minWidth`, `minHeight`, and `engineVersion` return the SDK's display
metrics, layout measurements, and version components. `state`, `setState`,
`activate`, `placement`, and `setPlacement` use the standard engine's
window control API and return `UNSUPPORTED` with the classic engine.
Placement coordinates and sizes are in physical pixels. Pass
`PLACEMENT_POSITION` or `PLACEMENT_SIZE` to change either independently.
Window methods return `REJECTED` when the upstream boolean operation returns
false. Standard window commands keep the SDK's signed native result beside
the binding status.

`Window.rootElement()`, `focusElement()`, `elementAt(x, y)`, and
`elementByUid(uid)` return an SDK DOM status and an optional `Element`.
Element indexes count child elements. `Element.asNode()` gives access to
`DomNode` traversal, where child and sibling operations include text and
comment nodes. The binding preserves the SDK's status for a missing node
or an incompatible cast. Text setters take UTF-8, including supplementary
characters, and text getters handle a successful empty value.

Each returned handle holds its own SDK reference. Release it with `close()`
or let xlang release it when the object is destroyed. Starting an explicit
document load through `html`, `loadHtml`, or `loadFile` releases the old
handles for that window. Closing the window also releases its handles.
Operations on retired wrappers return `CLOSED`. Use the GUI thread for DOM
access and destruction.

`Element.attribute`, `attributeName`, and `attributeValue` return the SDK
status and optional text. An empty attribute returns an empty string, and a
missing name returns the SDK status with null. Set an attribute to `null`
to remove it. `clearAttributes()` removes all attributes. `style` and
`setStyle` map the SDK's CSS property access.

`Element.html(outer?)` returns the SDK serializer's UTF-8 bytes.
`setHtml(content, where?)` accepts UTF-8 strings or source bytes and maps
all six SDK placement modes. The default replaces the element's contents.
An empty input to `setHtml` returns the SDK's invalid parameter status.
Use `setText("")` to empty an element. Previously retained children keep
their own SDK references when a subtree is replaced.

`Element.select(selector, visitor)` uses the SDK's wide selector entry for
`string` and its narrow entry for `bytes`. Return zero from the visitor to
continue or a nonzero value to stop. The SDK element reference stays live
during the callback. `ElementView` expires when that callback returns, and
`Element.retain(view)` acquires an independent element reference.
Use `viewElementTag`, `viewElementText`, or `viewElementAttribute` to read
the borrowed element. `selectParent(selector, depth?)` includes the starting
element and uses a depth of zero to search through the root.

`Window.newElement`, `newTextNode`, and `newCommentNode` create detached
DOM objects. `Element.clone()` makes a detached deep copy. `insertInto()`
accepts an element parent and optionally an index. Out-of-range indexes
append, using the positive index range supported by the SDK. `detach()`
removes the element from its parent. `deleteElement()` also finalizes its
behaviors. Existing owned references remain usable as the SDK permits.

`DomNode.insert(where, child)` maps the four `NIT_*` positions.
`remove(finalize?)` defaults to finalizing the node. The native insert
status still applies to a node detached with `remove(false)`. A successful
move between windows of the same engine transfers owned references to
the destination document, including references to nodes in the moved
subtree. Handles from different engines return `WRONG_ENGINE`.
Insertion that would create a cycle returns `SCDOM_INVALID_PARAMETER`.

`Element.state()` returns the full SDK state mask. `setState(setBits,
clearBits, updateView?)` applies masks, and `visible()` and `enabled()`
query the SDK's visibility and enabled state. `location(area?)` returns
signed rectangle edges in the requested coordinate space. Combine the box
and reference flags, then add `AS_PPX` to request physical pixels from the
standard engine. The classic engine reports `UNSUPPORTED` for that flag.
`intrinsicWidths()` and `intrinsicHeight(width)` return the SDK layout
measurements.

`scrollInfo()` returns the scroll position, viewport and content size.
`setScrollPosition()` sets coordinates and `scrollToView()` uses native
scroll flags. `update(true)` can apply a pending scroll before measuring.
`refresh(area)` requests repaint of a rectangle, and `setCapture()` pairs
with `releaseCapture()`. `nativeWindow(rootWindow?)` returns a borrowed
platform handle. Pass an element from the same window to
`Window.setHighlightedElement()` to highlight it. Omit the element to
clear the highlight.

### Hosting a native control on Windows

`element.attachNativeWindow(child)` lets Sciter position a Win32 control in
the element's content area. Create the control on the UI thread as a
`WS_CHILD` of the handle returned by `element.nativeWindow()`. Call
`window.updateWindow()` and use `element.nativeWindow(false)` to retrieve
the nearest control. The handle is borrowed. Call
`element.detachNativeWindow()` before moving the element, replacing the
document, or destroying the control. The caller still owns the control
after it is detached. Win32 can destroy children when their parent closes.

A null, expired or foreign child handle returns `BAD_INPUT`. A stale
element returns `CLOSED` for a live child or a detach request. A missing
engine entry or a non-Windows build returns `UNSUPPORTED`. The current
binding has no GTK control adapter. [Scale display](examples/scale_display.xl)
uses a Win32 label for a scale reading and ordinary DOM text on Linux.

`Window.subscribe(handler, mask?)` and `Element.subscribe(handler, mask?)`
register persistent DOM listeners. Keep the returned `EventSubscription`
to query its state or detach it with `close()`. Element listeners follow a
subtree moved to a different window of the same engine. Window listeners
survive document reload. Closing the window releases its listeners and
their captured xlang values.
If the initialization callback fails, the owning subscription is released
while the error is propagated to the caller.

`EventView` is only valid during the callback. Its typed readers cover
initialization, behavior, timer, mouse, key, focus, scroll, gesture and drag
exchange events. The standard SDK's gesture record contains coordinates.
`legacyGesture()` reads the extra flags, time, displacement and scale or
angle available in the classic SDK. Use `*_KEY_PRESSED` with the classic
engine and `KEYBOARD_STATE_*` with the standard engine.
`Element.fromEventListener`, `fromEventTarget`, `fromEventSource` and
`fromEventDragging` retain independent element references.
`Value.copyFromEvent` copies the behavior or drag payload, and `eventName`
returns the SDK name when available.
Return zero to leave normal event propagation enabled or a nonzero
value to mark a behavior event as handled.

`sendEvent` dispatches synchronously and returns whether a handler
consumed it. `postEvent` queues delivery. `fireEvent` additionally accepts
a name and an SDK value from the same window. Use `CUSTOM` for a named
event and pass `post=true` to queue it. The engine retains the queued name
and value, so callers may release them after a successful post. During
synchronous delivery the value stays pinned and attempts to mutate it
report `BUSY`. When the source is omitted it defaults to the receiver.
An explicit null source preserves the native behavior. The classic engine
accepts that record without delivering an event, while the standard engine
delivers it with an empty source.

`traverseMouse` and `traverseKey` use the SDK's sink and bubble traversal.
The callback can use `setMouseCursor`, `setFocusCancel` or
`setExchangeMode` to update the corresponding native event fields.

`setTimer(milliseconds, timerId)`
uses the pointer-width timer ID. Pass zero milliseconds to cancel it.
For timer callbacks, return zero to stop the timer.

### EGL 绘图请求

[装货进度](examples/dock_chart.xl)先用 HTML 绘制文本和百分比条，再检查标准引擎能否查到绘图入口。宿主没有处理图表请求时，已有的进度条仍然可用。

- `Element.eglProcAddress(name)` 返回状态和借用的函数指针。引擎执行了查询时，状态是 `SCDOM_OK`，指针原样返回。对于未知名称，Windows 上的锁定标准引擎返回空指针，Linux 驱动也可能返回非空的分发入口。使用前须核对当前上下文的版本和扩展支持。空名称或内含零字节返回 `BAD_INPUT`。经典引擎或缺少入口时返回 `UNSUPPORTED`。
- `Element.sendEglEvent(sequence, reason=0)` 将应用事件编号和指针宽度的参数交给标准引擎。它保留引擎的返回值，包括 `SCDOM_OK_NOT_HANDLED`。窗口关闭、元素释放或文档替换后，这两个方法均返回 `CLOSED`。
- 在 GUI 线程使用。查到函数地址不能证明当前线程存在兼容的图形上下文。调用方需要自己提供正确的函数签名、调用约定和当前上下文。不要释放指针或在宿主或图形上下文结束后使用它。范例不直接调用裸指针。
- `test/egl_native.cpp` 通过可控函数表检查空入口、截断名称、未处理返回值和 64 位参数。普通窗口可以测试入口查询和未处理分支。实际 EGL 表面和绘制回调需要另外的宿主环境。

On the standard engine `Element.requestAnimationFrame(sequence, reason=0)`
asks for a behavior event at the next frame. Subscribe to
`HANDLE_BEHAVIOR_EVENT` first and run the window loop. Use an application
event code and a pointer-width integer to identify the request. A successful
request does not guarantee delivery if the element or its document goes away.
`Element.requestPaint()` asks for repainting without waiting for presentation.
Both methods return `UNSUPPORTED` on the classic engine and `CLOSED` after
handle retirement. Native status codes pass through unchanged.

[Scan counter](examples/scan_counter.xl) adds three quantities to shared state
and queues one update. It reads the new label before closing its hidden window
and prints `A17 scanned 7 in one update`. The application tracks its pending
request. It does not assume that the engine merges duplicate events.

`Window.evalValue(source)` returns the status and an owned `Value`.
`Value.typeInfo()` returns the SDK type and unit tags. `integer`, `integer64`,
`floating`, `text`, and `binary` use the matching SDK getters and return their
status. The type tag 7 describes classic currency or modern JavaScript BigInt.
`count`, `item`, and `key` use the SDK's container accessors. Call `isolate`
to request the engine's conversion of a script object to an SDK map or array.
`Window.newValue()` creates a native undefined value. `setBinary` copies a
length-bearing byte sequence into the SDK.

`setInteger`, `setInteger64`, `setFloating`, and `setText` write through the
SDK and accept its type and unit tags. `reset` clears the current value.
`clone` uses the SDK's copy semantics and `compare` returns `HV_OK_TRUE` for
an equal pair. `setItem`, `setKey`, and `lookup` work with live values from
the same window, so a collection keeps its script objects in one owner.
Mixing engine ABIs returns `WRONG_ENGINE`. Using another window on the same
ABI returns `HV_BAD_PARAMETER`.

`toString` changes the value in place. `fromString` keeps the backend's
unsigned remainder in a signed 64-bit result and uses negative values for
binding errors. Parsing behavior can differ by engine. For example, the
pinned classic SDK reports four unparsed UTF-16 code units for `[1,2` in
JSON literal mode, and the pinned standard SDK returns zero for that input.

`Value.invoke(arguments, receiver, url)` calls a script function. Omit
`arguments` for a zero-argument call, or pass a Sciter array built with
`setItem` or returned by a script. The optional `receiver` supplies `this`.
The optional `url` supplies a script name for diagnostics and supports Unicode.
The binding obtains each argument by index into the contiguous array required
by the SDK. Up to eight argument records fit in local storage.

Invocation returns the SDK status and its owned return value. Inspect both
when handling script errors. When a function throws a string, the pinned
classic engine returns `HV_OK` with an ordinary string, and the pinned standard
engine returns `HV_OK` with a string tagged `UT_STRING_ERROR`.

`Value.enumerate(visitor)` calls the visitor synchronously in the order
provided by the engine. Return zero to stop or a nonzero value to continue.
A missing key or item is passed as null. Read a borrowed `ValueView` during
its callback. Its numeric and type queries use the SDK accessors.
`viewText` and `viewBinary` return independent xlang data.
Use `Value.copyFromView` to retain a native value beyond the callback.

An active enumeration retains the source value until the SDK returns.
Closing its window from a visitor stops delivery, invalidates the window's
values, and reports `CLOSED`. The bridge finishes native window teardown
after the SDK iterator returns. On the same GUI thread, `Window.run` raises
if called from a visitor or native function because the event loop can destroy
the window while the engine is still using its values.

`Value.setFunctor(callback, onRelease)` registers an xlang closure as a Sciter function
that can be called from either engine's script. The SDK retains the callback
through copies and script references. Closing one xlang value releases that
reference. When the SDK releases the last reference to the function, the
bridge releases the callback and its captures.

The optional `onRelease` closure runs once on the original GUI thread when the
SDK releases a successfully installed function. It can run during replacement,
reset, script collection, or window shutdown. Replacement publishes the new
function before retiring the old one. A value whose SDK slot is still being
modified returns `BUSY` to reentrant access from the release callback.
The SDK release hook has no result channel, so an exception in `onRelease`
is caught at the binding boundary.

Use `NativeCall.count()` and `argument(index)` to read the callback's arguments.
The call and its derived views expire on return. Write a primitive with the
result setters, or call `Value.writeResult(call)` to return an existing Sciter
value from the same window. Return `HV_OK` to accept the result. An xlang
exception becomes a Sciter error string carrying the original message.

Callbacks run on the original GUI thread. If a callback closes its window,
the current engine call finishes first. A callback invoked from the event
loop schedules native teardown after the callback returns.

Value status codes `HV_OK`, `HV_OK_TRUE`, `HV_BAD_PARAMETER`, and
`HV_INCOMPATIBLE_TYPE` follow the SDK. The bridge reports `BAD_INPUT` for an
invalid encoding or unrepresentable length and `NO_MEMORY` for its own
allocation failures. `EVAL_FAILED` can carry a diagnostic value, including an
error string with units `UT_STRING_ERROR`. Inspect that value while the window
is live.

Closing a value releases its SDK storage. Closing its window also releases
that storage and subsequent value operations report `CLOSED`. Child values
remain usable after their parent value is closed while their window is live.
Strings and bytes extracted into xlang retain their own storage, including
embedded NUL bytes, after both objects are closed.

The qualification examples use `sciter-legacy.engine` and
`sciter-standard.engine` in the directory given by `XLANG_SCITER_ENGINES`.
Copy the matching original SDK engine bytes to those names for local tests.
Follow the respective Sciter SDK license and attribution terms when
distributing an application.

## 图像、路径、文字与脚本值

`Window.imageValue(image)`、`pathValue(path)` 和 `textValue(layout)` 返回状态与
`Value?`。用 `Value.asImage()`、`asPath()`、`asTextLayout()` 取回相应对象。
这些对象共享原生资源。关闭其中一个引用不影响其他持有者。
图像和路径可以存入脚本映射，见 `examples/icon_catalog.xl`。设置环境变量
`XLANG_SCITER_ICONS` 指定输出 PNG，范例会拼出待处理、已发货和已送达三种图标。
同一图像的所有引用在绘制期间都禁止重入清空、保存或开始新的绘制。

文字布局依赖原文档。只有从当前窗口的布局产生的值和直接 `clone()` 副本携带
原始文档引用。重新加载后无法继续使用这些布局。任意脚本传入或从容器取回的
文字值没有可证明的文档归属，转换会返回错误。

`Graphics.withCanvasValue(visitor)` 向原生扩展传递受作用域限制的 `CanvasValue`。
`Graphics.matches(view)` 可核对它是否指向当前画布。原生读取方在回调期间可将
`xl_sciter_canvas_view.value` 转为同一引擎的 `const VALUE *`，不能保存或清除它。
Windows 标准引擎的 `Graphics.withNativeDC(kind, visitor)` 接受
`ID2D1_RENDER_TARGET` 或 `ID2D1_DEVICE_CONTEXT`。原生端可按
`xl_sciter_dc_view.kind` 使用借来的 `dc`，不得释放。离屏绘图可能返回
`GRAPHIN_FAILURE`，旧引擎和 Linux 返回 `GRAPHIN_NOTSUPPORTED`。
只在取得有效上下文时执行回调。
