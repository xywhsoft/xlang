# XUI 控件图册与嵌入式浏览器

先用按钮、开关和下拉选择器构造一个小图册，逐步加入页面替换、浮动窗口清理和固定步进。再观察嵌入式浏览器从创建到关闭的状态，最后把本地 HTML 交给就绪后的浏览器。

## 运行条件

需要 xlang 0.6.2、XUI 3.0.0（ABI 2）和发行包自带的依赖。第 03、06、08 课使用 XGE 3.0.0（ABI 2）的离屏帧来演示键盘选择、浮层关闭和指针点击。第 14 课使用桌面宿主。Linux 图形课可以用真实 X11 或 Xvfb。其余课可无窗口运行。请保留同目录的辅助源码。

从对应发行根目录运行第一课。它会依次输出 `2 true` 和 `48 72`，表示根控件有两个直接子控件，选择器下边和页面上边之间有间隔。每课源码头部列出预期输出和修改练习。

```powershell
./xl.exe run examples/learn/extlibs/xui/gallery-and-browser/01_give_the_gallery_a_persistent_selector.xl
```

```sh
./xl run examples/learn/extlibs/xui/gallery-and-browser/01_give_the_gallery_a_persistent_selector.xl
```

## 选择器、页面与交互

| 课程 | 观察点 |
| --- | --- |
| [给图册布置常驻选择器和页面容器](01_give_the_gallery_a_persistent_selector.xl) | 读回两个并列容器的位置。 |
| [程序切换选项后主动初始化页面](02_initialize_the_page_for_a_programmatic_choice.xl) | 比较选择结果和用户回调次数。 |
| [用键盘选项回调切换图册内容](03_open_the_page_selected_with_the_keyboard.xl) | 按向下键打开选项，再用 Enter 提交。 |
| [在同一容器内销毁旧页并创建新页](04_replace_the_page_under_one_container.xl) | 核对切换前、清理后及重建后的子控件数量。 |
| [重建页面时从应用变量恢复开关](05_restore_app_data_when_a_page_is_rebuilt.xl) | 将需要保留的数据放在页面之外。 |
| [离开页面前先关闭它的浮动窗口](06_close_a_floating_window_before_leaving_its_page.xl) | 分别清理浮层和普通页面。 |
| [按固定更新次数推进图册](07_advance_a_small_gallery_at_fixed_ticks.xl) | 按更新次数切换场景，核对最后一页。 |
| [让按钮只更新当前页的标签](08_let_a_button_update_only_its_page_label.xl) | 点击页内按钮后同时核对页内反馈和常驻标题。 |

课程采用选择器触发页面切换的布局，Qt 的堆叠控件文档也用下拉选择器讲解这一交互。 [Qt 的 QStackedWidget](https://doc.qt.io/qt-6/qstackedwidget.html#details)

## 浏览器状态、启动与本地 HTML

| 课程 | 观察点 |
| --- | --- |
| [分别读取两个浏览器控件的初始状态](09_compare_two_browser_widget_lifecycles.xl) | 关闭其中一个实例后分别读回两个状态。 |
| [分别读取浏览器启动结果与原生错误](10_read_the_browser_startup_result_and_native_error.xl) | 观察启动返回值、控件状态和原生错误三个读数。 |
| [观察浏览器就绪前的导航状态](11_guard_local_navigation_until_the_browser_is_ready.xl) | 核对过早导航的结果，保留应用持有的 HTML。 |
| [区分缩放参数校验与浏览器准备状态](12_validate_the_zoom_value_before_browser_operations.xl) | 比较超出范围的缩放值与有效参数得到的返回码。 |
| [观察浏览器关闭回调和控件归属](13_observe_one_closed_event_before_destroying_the_widget.xl) | 重复关闭浏览器，观察通知次数，再销毁控件。 |
| [在浏览器就绪回调中加载内存页面](14_load_an_in_memory_page_from_a_ready_callback.xl) | 在 `READY` 中提交 HTML，等待 `NAVIGATION_COMPLETE`。默认发行包输出 `fallback Notes`。 |

Windows 和 Linux 的默认 XUI 发行包均可创建浏览器控件并查询状态，启动入口返回 `XUI_ERROR_UNSUPPORTED`。Windows 的实际浏览器绘制需要启用 WebView2 的匹配 XUI 构建、随包加载器、系统 WebView2 Runtime 和桌面窗口。第 14 课在导航完成后输出 `loaded Notes`，遇到同步拒绝、失败回调或等待超时则保留原始标题并输出 `fallback Notes`。 [WebView2 的异步初始化](https://learn.microsoft.com/en-us/windows/apps/develop/ui/controls/webview2#initialize-the-control) · [WebView2 的内存 HTML 入口](https://learn.microsoft.com/en-us/microsoft-edge/webview2/reference/win32/icorewebview2?view=webview2-1.0.3856.49#navigatetostring)

使用发行编译器和保留的 WebView2 SDK，已在 Windows 的 JIT 模式观察到导航完成。该可选 SDK 的独立验收程序完成了构建，启动时被 Microsoft Defender 拦截并返回 `WinError 225`。默认发行包的独立程序已验证终端回退。 [验收记录](../../../../../dev/release-materials/provenance/example-curriculum-batch-131-20261204.json)

运行原版可以继续查看 57 个控件场景和 HTML 窗口。独立 WebView 扩展另有通过 Windows WebView2 和 Linux WebKitGTK 验收的课程。 [XUI 原版对照](../legacy-topics.md#控件图册与嵌入式浏览器) · [Windows 图册对照](../control-states/legacy-windows-gallery.md#图册入门与嵌入式浏览器) · [独立 WebView 扩展课程](../../webview/README.md)
