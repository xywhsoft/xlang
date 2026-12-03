# 用 WebView 加载本地页面并调用宿主

使用 xlang 0.6.2 和 Windows x64 或 Linux x64 发行目录中的 `webview` 2.0.0（ABI 1）。Windows 需要 WebView2 运行时，Linux 需要 GTK 3 和 WebKitGTK 4.1。请在主 GUI 线程创建并使用窗口。Linux 可以在 Xvfb 下运行这些课。短课只加载本地生成的 HTML 或 data URL。 [webview 0.12.0 用法与平台要求](https://github.com/webview/webview/blob/0.12.0/README.md)

## 页面与宿主通信

1. [在终端确认本地页面已就绪](01_report_that_a_local_page_is_ready.xl)
2. [读取页面传来的位置参数](02_read_positional_json_arguments.xl)
3. [向 Promise 返回一个 JSON 对象](03_return_a_json_object_to_a_promise.xl)
4. [让 JavaScript 处理失败回复](04_deliver_a_failed_reply_to_javascript.xl)

`runWith` 在事件循环期间向页面提供一个具名函数。宿主收到请求 ID 和位置参数的 JSON 数组。`reply` 将一个 JSON 值交回对应请求，第三个参数为 `true` 时，页面的 Promise 进入拒绝分支。只给可以信任的页面提供宿主绑定。 [ECMAScript Promise 规范](https://tc39.es/ecma262/multipage/control-abstraction-objects.html#sec-promise-objects)

## 加载时机与窗口生命周期

5. [在页面脚本运行前注入初始值](05_seed_page_state_before_scripts_run.xl)
6. [在页面就绪后通过宿主更新 DOM](06_evaluate_a_dom_update_after_page_ready.xl)
7. [导航到本地 data URL](07_navigate_to_a_local_data_url.xl)
8. [修正无效窗口尺寸并继续加载](08_recover_after_an_invalid_window_size.xl)
9. [先停止事件循环，再销毁窗口](09_stop_the_loop_before_destroying_the_window.xl)
10. [把页面读数送到宿主汇总并回填](10_sum_readings_in_the_host_then_use_the_reply.xl)

`init` 为后续载入的文档登记初始化脚本。`eval` 调度当前页的脚本，可以由页面再次调用宿主来交回结果。没有宿主消息的交互窗口可以调用 `run()` 等待用户关闭。这里的短课用 `runWith` 接收末条消息，调用 `stop()` 后再释放窗口。

两端随包原版为 `extlibs/webview/examples/window.xl`，Windows 另有 `examples/extlibs/ui/webview.xl`。原版设置窗口标题与尺寸，载入本地 HTML，并等页面通知宿主，对应第 1、2 课。
