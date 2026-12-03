# XUI 菜单、工具栏与命令

从[页面布局与滚动](../layout-scroll/README.md)进入本章。各课需要 XUI 3.0.0（ABI 2）和同目录的 [command_fixture.xl](command_fixture.xl)。标有「窗口」的课还使用 [desktop_fixture.xl](desktop_fixture.xl)、同版 XGE 和[桌面图形后端](../../README.md#桌面绘制与离屏目标)，宿主在一帧后退出。 [启动命令](../../../README.md#开始运行)

## 命令与菜单状态

1. [为菜单文字保留独立的命令编号](01_keep_a_menu_command_id_separate_from_its_label.xl)
2. [用掩码改动一个菜单状态位](02_change_only_the_checked_bit_of_a_menu_item.xl)
3. [成批替换菜单项并挂接子菜单](03_replace_menu_rows_and_attach_a_submenu.xl)
4. [提交高亮菜单项并观察勾选和回调](04_receive_a_selected_command_and_toggle_its_check.xl)
5. [把菜单挂接到一个菜单栏项目](05_attach_a_menu_to_one_menu_bar_item.xl)
6. [按位置打开和关闭关联菜单](06_open_and_close_the_menu_at_a_bar_index.xl)（窗口）

菜单栏项目和菜单中的命令各自有位置。先读回文字和编号，再用选择回调核对提交的是哪一个命令。菜单项的显示文字、快捷键提示和业务编号可分别设置。 [Qt 官方菜单示例](https://doc.qt.io/qt-6/qtwidgets-mainwindows-menus-example.html)

确认高亮菜单项会返回 `XUI_EVENT_DISPATCH_STOP`，表示本次事件已由菜单处理。勾选状态和收到的命令编号都可以在提交后核对。

## 工具栏与状态栏

1. [读回工具栏文字、提示和命令编号](07_read_a_toolbar_hint_and_command_id.xl)
2. [缩小工具栏并读取隐藏项目](08_read_commands_hidden_in_toolbar_overflow.xl)
3. [把隐藏命令转入菜单并提交一项](09_send_a_hidden_toolbar_command_through_a_menu.xl)
4. [更新状态栏里的文字](10_update_text_in_the_status_bar.xl)
5. [让状态栏进度保留在范围内](11_clamp_status_progress_to_its_range.xl)

同一个命令可以从工具栏和溢出菜单发出。重建菜单时复制编号，比较原工具栏项目和选择回调收到的值。状态栏的文字和进度各用一种项目。

## 弹层与事件

1. [把弹层放到所属按钮下方](12_anchor_a_popup_to_its_owner.xl)（窗口）
2. [轮询一条视口事件并派发](13_poll_one_viewport_event_before_dispatching_it.xl)
3. [把命令的诊断文字写入缓冲区](14_capture_a_trace_for_one_routed_command.xl)

先读回弹层的实际位置和宽度，再从一条输入事件走到命令回调。访问事件时读出当前需要的数据，命令诊断用调用方持有的缓冲区留存文字。

[XUI 原版范例对照](../legacy-topics.md#菜单工具栏与命令) · [Windows 控件图册对照](../control-states/legacy-windows-gallery.md)
