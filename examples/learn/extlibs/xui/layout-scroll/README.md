# XUI 页面布局与滚动

可先运行[按列排列控件](../03_lay_out_a_column.xl)，再通过下面的课程观察多层控件树。课程需要 XUI 3.0.0（ABI 2）。标有「窗口」的两课还需要同版 XGE 和[桌面图形后端](../../README.md#桌面绘制与离屏目标)，宿主窗口都会在一帧后关闭。其余课程可在无窗口、无字体的环境下运行。 [启动命令](../../../README.md#开始运行)

单独复制一节课时，请一同保留 [viewport_fixture.xl](viewport_fixture.xl)。它负责创建固定大小的视口，并在课例结束后释放控件上下文。

## 从一行文字到页面结构

1. [替换标签的文字](01_replace_the_text_of_a_label.xl)
2. [移动容器并核对子控件坐标](02_move_a_group_without_repositioning_its_child.xl)
3. [把按钮放进面板客户区](03_put_a_button_in_a_panel_client.xl)
4. [设置分隔线的方向、粗细和颜色](04_set_the_orientation_of_a_separator.xl)
5. [检查浮层子窗口的开启与关闭](05_open_a_window_on_the_floating_layer.xl)（窗口）
6. [让固定栏与伸缩栏共享页面宽度](06_split_a_fixed_panel_from_a_growing_panel.xl)

普通控件从父节点取得位置。面板有单独的客户区。浮层子窗口由同一个上下文管理，适合单独观察页面根节点和窗口的状态。分栏课可以先用总宽减去固定栏和分隔条，再与程序读回的伸缩栏宽度核对。 [GTK 分栏说明](https://docs.gtk.org/gtk4/class.Paned.html)

## 从滚动条到目标行

1. [读回滚动条的页长和位置](07_read_the_page_and_value_of_a_scrollbar.xl)
2. [查看滚动框何时需要滚动条](08_find_when_a_scroll_frame_needs_a_bar.xl)
3. [限制偏移在内容范围内](09_limit_an_offset_to_the_content_bounds.xl)
4. [把指定行移进视口](10_scroll_a_row_into_the_viewport.xl)

先用固定输入跟踪滚动条和视口，再从行的内容坐标算出目标偏移，最后核对滚动后这行出现在视口内的哪个位置。 [Qt 滚动区与可见范围](https://doc.qt.io/qt-6/qscrollarea.html)

## 画布坐标和像素

1. [比较滚动前后同一视口点对应的画布位置](11_convert_a_canvas_point_after_scrolling.xl)
2. [从画布读回绘制标记与背景像素](12_read_a_saved_mark_from_a_canvas.xl)（窗口）

在第一课读回两次滚动快照。固定视口里的采样点，判断它对应画布上的哪个位置。第二课对画布执行绘制并读取独立表面的 RGBA 数据，窗口在一帧后关闭。

[XUI 原版范例对照](../legacy-topics.md#页面布局与滚动) · [Windows 控件图册对照](../control-states/legacy-windows-gallery.md)
