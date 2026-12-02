# XUI 原版范例对照

[返回图形与界面路线](../README.md#图形与界面)

左列从 Windows 或 Linux 发行目录中的 `examples/xui/` 开始。短课使用无窗口控件树，带窗口的原版范例需要可用的图形显示环境和同目录的 `_window.xl`。

| 原版脚本 | 逐课入口 | 深入练习 |
| --- | --- | --- |
| `widget_inspect.xl` | [读出控件的局部和视口坐标](02_read_widget_world_position.xl) | 原版在指定视口点查询控件，读取深度和宽度，也无需窗口。 |
| `basic.xl` | [按列安排控件位置](03_lay_out_a_column.xl)、[派发指针点击](04_route_button_click.xl) | 原版手动定位按钮、标签和开关，在窗口中查看状态变化。 |
| `button.xl` | [让按钮响应指针点击](04_route_button_click.xl) | 原版在窗口中用真实点击更新按钮文字。 |
| `widget_user_data.xl` | [在回调中读取触发按钮的条目编号](04_route_button_click.xl) | 原版将取出的条目编号用于更新窗口文字。 |
| `widget_measure.xl` | [计算受宽度约束的内容大小](05_measure_with_a_constraint.xl) | 原版在窗口中测量带字体的标签，再据结果定位它。 |
| `widget_callback_snapshot.xl` | [将测量回调迁移到另一个控件](06_reuse_measurement_callback.xl) | 原版独立演示回调快照，与窗口和字体无关。 |
