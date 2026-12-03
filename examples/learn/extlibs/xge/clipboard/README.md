# XGE 数据对象与剪贴板

使用 xlang 0.6.2、XGE 3.0.0（ABI 2）和同版原生依赖。前七节可在 Windows 和 Linux 的无窗口环境运行。 [启动命令](../../../README.md#开始运行)

## 在内存中准备内容

1. [从数据对象读回 UTF-8 文字](01_read_back_utf8_from_a_data_object.xl)
2. [列出同一内容的纯文本与 HTML 表示](02_choose_between_plain_text_and_html.xl)
3. [保留自定义二进制格式中的零字节](03_keep_zero_bytes_in_a_binary_representation.xl)
4. [替换同名格式并保留此前读出的值](04_replace_one_format_and_keep_an_earlier_read.xl)
5. [观察按需数据提供器的两次调用](05_supply_a_payload_only_when_asked.xl)
6. [按字节偏移写入两段数据](06_write_two_payload_parts_at_byte_offsets.xl)
7. [关闭原句柄后从共享句柄读取内容](07_keep_a_shared_data_object_after_closing_one_view.xl)

先用 `readInto(format)` 查询字节数，再用相同格式填充缓冲区。按需提供器会分别响应查询和读取。回调结束后，继续持有数据时应使用自己的缓冲区或独立的对象句柄。

## 在私有 X11 显示中读写剪贴板

8. [写入固定文本并从剪贴板读回](08_copy_fixed_text_and_read_it_back.xl)
9. [从剪贴板选择读取纯文本或 HTML](09_read_a_chosen_clipboard_representation.xl)
10. [把准备好的数据对象发布到剪贴板](10_publish_a_data_object_on_the_clipboard.xl)

后三节需要 Linux 桌面图形后端，并带 `--demo` 参数。程序会替换当前显示的剪贴板内容，请在私有 X11 显示中运行，例如使用 Xvfb。

```sh
xvfb-run -a ./release/linux_x64/xl run examples/learn/extlibs/xge/clipboard/08_copy_fixed_text_and_read_it_back.xl -- --demo
```

X11 由当前选择所有者回应其他进程的读取请求。课程在窗口退出前核对两个表示。两份原版可用来观察两个窗口之间如何传输内容。 [X11 剪贴板选择](https://www.x.org/docs/ICCCM/icccm.pdf#page=16) · [原版范例对照](../legacy-topics.md#数据对象与剪贴板)
