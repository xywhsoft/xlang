# XUI 文档中的公式、图示和 HTML

先把公式和 HTML 作为文档对象保存，比较两种 Markdown 方言和 HTML 导出的结果。再用快照计算占位尺寸、提供测量回调，最后检查浏览器能力缺失时仍能读取和排版的内容。

需要 XUI 3.0.0（ABI 2）。从仓库或对应平台发布目录的根目录运行源码顶部的命令。课例使用固定的本地字符串和无窗口上下文。 [启动命令](../../../README.md#开始运行)

## 对象源码与导出

扩展 Markdown 会识别公式标记和 Mermaid 围栏。HTML 导出用对象标记和转义文本保存这类内容。

1. [写入公式块并从快照读回原始文字](01_save_the_exact_source_of_a_formula_block.xl)
2. [比较两种 Markdown 方言识别公式的结果](02_compare_math_in_two_markdown_dialects.xl)
3. [读取扩展 Markdown 的 Mermaid 对象标记](03_recognize_a_diagram_fence_in_extended_markdown.xl)
4. [从本地 HTML 节点读回源码并核对转义导出](04_export_an_html_node_as_escaped_source.xl)
5. [把公式作为带标记的转义文字导出](05_preserve_formula_operators_in_html_export.xl)

## 占位布局和应用测量

占位矩形先在文本流里保留空间。回调提供的内容尺寸会和块的内边距一起参与排版。

1. [在无浏览器布局中读取公式占位矩形](06_measure_a_formula_placeholder_without_a_browser.xl)
2. [在布局回调中为指定公式提供尺寸](07_supply_dimensions_for_a_formula_in_a_layout_callback.xl)
3. [移除测量回调并重新计算占位尺寸](08_invalidate_layout_after_removing_a_measure_callback.xl)

## 浏览器能力探测

这两课的预期状态对应仓库的默认发布包，执行时会调用实际扩展接口。

1. [检测文档 WebProvider 并保留普通布局](09_handle_an_unavailable_document_web_provider.xl)
2. [探测 HTML 交互面板并保留原始内容](10_probe_html_interaction_and_keep_the_source.xl)

当前 Windows 和 Linux 的默认发布包都返回 WebView 初始化不支持。Windows 无窗口上下文尝试创建交互面板时还可能先遇到宿主尚未初始化，课程会保留文档源码并报告失败。实际浏览器绘制需要支持 WebView2 的 Windows XUI 构建及其 Loader、系统已安装的 WebView2 Runtime，以及可用的桌面环境。公式和图示的浏览器绘制还需要同版的本地渲染资产目录。 [原版范例与运行条件](../legacy-topics.md#文档浏览器对象)
