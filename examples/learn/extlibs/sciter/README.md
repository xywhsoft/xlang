# 用 Sciter 打开本地界面并读取脚本结果

使用 xlang 0.6.2 和 Windows x64 或 Linux x64 发行目录中的 `sciter` 2.0.0（扩展包 ABI 1）。需要系统桌面显示。短课从可执行文件旁的 `extlibs/sciter/resources/` 读取匹配的引擎。Linux 可在 Xvfb 下运行，classic 引擎另需 GTK 3。

## 加载页面和执行脚本

1. [打开窗口并执行整数表达式](01_open_a_window_and_run_an_integer_expression.xl)
2. [用选择器计数页面元素](02_count_matching_elements_in_local_html.xl)
3. [读取页面里的数字](03_read_an_integer_from_the_page.xl)
4. [修改当前文档中的文字](04_update_text_in_the_current_document.xl)
5. [在 classic TIScript 引擎中计算整数](05_evaluate_an_expression_with_classic_tiscript.xl)
6. [核对引擎与窗口模式是否匹配](06_match_the_engine_to_its_window_mode.xl)

标准模式使用 `sciter-standard.engine`（Sciter 引擎 ABI 10，JavaScript）。classic 模式使用 `sciter-legacy.engine`（引擎 ABI 9，TIScript）。`enginePath` 根据模式产生路径，构造 `Window` 时也用同一模式。第 2 至 4 课在标准引擎里用 DOM 读写已加载的本地 HTML。 [Sciter DOM 文档](https://docs.sciter.com/docs/DOM/)

## 文档与窗口的生命周期

7. [替换当前文档](07_replace_the_current_document.xl)
8. [处理无法返回整数的脚本](08_reject_a_non_integer_script_result.xl)
9. [拒绝含零字节的 HTML 后继续加载](09_recover_from_html_with_a_nul_byte.xl)
10. [运行事件循环，等待页面关闭窗口](10_run_until_the_page_closes_the_window.xl)

`evalInteger` 只接受整数结果。`run` 显示窗口并等待事件循环结束，随后释放窗口。第 10 课用 `Window.this.close()` 自动结束。直接结束窗口时可以调用 `close`。单独运行 AOT 课例时把需要的引擎文件放回可执行文件旁的 `extlibs/sciter/resources/`。 [Sciter Window 文档](https://docs.sciter.com/docs/DOM/Window/)

两端随包原版为 `extlibs/sciter/examples/window.xl`，Windows 另有 `examples/extlibs/ui/sciter.xl`。运行原版时，用 `XLANG_SCITER_ENGINES` 指向引擎目录。原版加载 HTML 并核对整数结果，对应第 1、3 课。
