# XUI 终端

在固定网格中写入文本和控制序列，用代码读取终端状态。先认识字符占用的格子，再读取历史和选区，最后观察终端在协议回调和进程内会话中传递的数据。

需要 XUI 3.0.0（ABI 2）。从仓库或对应平台发布目录的根目录运行源码顶部的命令。所有课都用固定文本和无窗口上下文。 [启动命令](../../../README.md#开始运行)

## 网格、字符和样式

终端坐标从零开始。组合符与基字符共享一个格子，宽字符占用两个格子。

1. [将文本写入固定终端网格并读回单元格](01_read_cells_from_a_fixed_terminal_grid.xl)
2. [用回车将写入位置移回行首](02_overwrite_the_first_cell_with_carriage_return.xl)
3. [从基字符所在的格子读组合符号](03_read_a_combining_mark_from_its_base_cell.xl)
4. [区分宽字符和它的续格](04_distinguish_a_wide_cell_from_its_continuation.xl)
5. [应用 ANSI 前景色并恢复默认色](05_apply_an_ansi_palette_color_and_reset_it.xl)

## 滚动历史、选区与查找

保存的历史行可滚动访问。选区和查找用终端格子定位，缓冲区返回的是按字节计数的文本。

1. [限制滚动历史并清空已保留的记录](06_limit_and_clear_terminal_history.xl)
2. [在最早与最新的终端历史之间滚动](13_scroll_between_the_start_and_end_of_history.xl)
3. [把终端选区读入调用方的缓冲区](07_read_terminal_selection_into_a_buffer.xl)
4. [沿终端格子定位并继续查找匹配](08_find_the_next_match_by_terminal_cell_column.xl)
5. [切换终端查找的大小写匹配选项](09_change_case_sensitivity_when_searching_terminal_output.xl)

## 协议回调和进程内会话

通过固定 Sixel 载荷观察解析回调，通过本地回显和粘贴直接检查送入、送出的字节。

1. [从 Sixel 回调读出协议、位置与载荷](10_observe_the_position_and_payload_of_a_sixel_callback.xl)
2. [用内存会话把提示符和回显送入终端](11_echo_text_through_an_in_memory_terminal_session.xl)
3. [在输入回调中查看带边界的粘贴字节](12_inspect_the_bytes_sent_by_bracketed_paste.xl)

[原版 XUI 终端范例](../legacy-topics.md#终端) · [Windows 终端图册对照](../control-states/legacy-windows-gallery.md#终端)
