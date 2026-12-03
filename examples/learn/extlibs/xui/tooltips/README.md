# XUI 工具提示与本地链接

[返回图形与界面路线](../../README.md#图形与界面) · [XUI 原版范例对照](../legacy-topics.md#工具提示与本地链接)

从发行根目录运行课程。需要 xlang 0.6.2 和配套的 XUI 3.0.0（ABI 2）。第 01 至 05 课可无窗口运行，第 06 至 12 课还需要同版本的 XGE 和可用的离屏图形后端，每次执行一帧。移动示例时请保留同目录的 `fixture.xl`，离屏课程还需要 `graphics_fixture.xl`。

```text
xl run examples/learn/extlibs/xui/tooltips/01_set_a_static_tooltip.xl
```

每课都有预期输出和一道练习。先配置和读回控件属性，再用指定的指针位置和更新步长观察提示何时打开、移动或关闭。

## 控件上的提示与链接

| 课程 | 观察点 |
| --- | --- |
| [01 设置静态提示](01_set_a_static_tooltip.xl) | 读回提示类型和文案。 |
| [02 指定提示的位置](02_set_an_anchor_and_read_its_offsets.xl) | 给控件右侧的提示配置横向和纵向偏移。 |
| [03 清除一条提示](03_clear_one_controls_tooltip.xl) | 清除一个控件的提示，核对两个控件各自的状态。 |
| [04 用可访问性动作激活本地链接](04_activate_a_local_hyperlink.xl) | 向链接节点发送默认激活动作，检查回调是否改写了文案。 |
| [05 按状态选择下划线](05_choose_underline_states_for_a_link.xl) | 分别配置普通、悬停和按下状态。 |

## 提示的生命周期和绘制

| 课程 | 观察点 |
| --- | --- |
| [06 推进悬停时钟](06_advance_hover_time_to_open_a_tip.xl) | 分别检查提示延迟结束前和结束时的状态。 |
| [07 离开时关闭提示](07_close_a_tip_when_the_pointer_leaves.xl) | 派发指针离开事件，读取更新后的可见状态。 |
| [08 测量自定义提示](08_measure_the_bounds_of_a_custom_tip.xl) | 用测量回调决定提示实际打开后的矩形尺寸。 |
| [09 锚定到指定矩形](09_anchor_a_tip_to_a_specific_rectangle.xl) | 用视口中的矩形定位提示，并读回坐标。 |
| [10 按控件状态刷新提示](10_refresh_a_tip_from_current_control_state.xl) | 保持悬停，修改按钮状态，再检查解析回调读到的值。 |
| [11 用空回复关闭动态提示](11_hide_a_tip_by_leaving_the_reply_empty.xl) | 在解析时省略回复内容，观察已经打开的提示。 |
| [12 绘制并采样提示中的色块](12_paint_a_swatch_inside_a_tooltip.xl) | 在绘制回调里填充颜色，再从离屏表面读回像素。 |

课程从控件的静态提示属性过渡到按当前状态解析内容，参考了 Qt 对常规提示和上下文提示的教学顺序。 [Qt Tool Tips Example](https://doc.qt.io/qt-6.5/qtwidgets-widgets-tooltips-example.html)
