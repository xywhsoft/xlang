# XUI 停靠面板与布局恢复

[返回图形与界面路线](../../README.md#图形与界面) · [XUI 原版范例对照](../legacy-topics.md#停靠面板与布局恢复)

从发行根目录运行课程。需要 xlang 0.6.2 和配套的 XUI 3.0.0（ABI 2）。练习通过无窗口控件树读取布局或状态。移动示例时请保留同目录的 `fixture.xl`。

```text
xl run examples/learn/extlibs/xui/dock-layout/01_register_a_window_before_showing_it.xl
```

每课开头都列出预期输出和一道练习。先学会用窗口编号操作控件，再用窗格编号观察分组和几何，最后用快照恢复布局。

## 登记、分组与几何

| 课程 | 观察点 |
| --- | --- |
| [01 先登记窗口](01_register_a_window_before_showing_it.xl) | 登记后可读回标题，窗口初始处于隐藏状态。 |
| [02 停靠到指定区域](02_dock_a_window_in_a_named_region.xl) | 读回窗口状态和所属区域。 |
| [03 两个窗口共用一个窗格](03_put_two_windows_in_one_pane.xl) | 按标签顺序读取两个窗口的标题。 |
| [04 选中一个标签](04_choose_the_active_tab_in_a_pane.xl) | 切换活动窗口，再读回活动窗口和标签数量。 |
| [05 拆分窗格](05_split_a_pane_to_place_tools_alongside.xl) | 用两个不同的窗格编号读取相对位置。 |
| [06 指定侧栏的像素宽度](06_give_a_side_region_a_pixel_width.xl) | 比较区域配置值与布局后的宽度。 |
| [07 查询放置位置](07_query_a_drop_target_in_dock_coordinates.xl) | 将 DockPanel 的局部坐标交给查询，核对命中的窗格和边。 |
| [08 查询标签溢出和滚动按钮](08_inspect_tab_scroll_buttons_when_tabs_overflow.xl) | 分别观察标签溢出状态和按钮矩形。 |

## 窗口状态与布局快照

| 课程 | 观察点 |
| --- | --- |
| [09 将窗口浮动到指定矩形](09_float_a_window_and_read_its_bounds.xl) | 读取浮动状态与布局后的宽高。 |
| [10 隐藏并重新加入窗格](10_hide_a_tab_and_rejoin_a_live_pane.xl) | 比较隐藏和重新停靠后的标签数量。 |
| [11 展开和收起自动隐藏的边栏](11_expand_and_collapse_an_auto_hidden_window.xl) | 分别读取自动隐藏状态和当前展开的窗口。 |
| [12 观察状态变化回调](12_observe_an_explicit_window_state_change.xl) | 用窗口编号关联回调中的前态和后态。 |
| [13 对照两份布局快照](13_count_floating_windows_in_a_saved_snapshot.xl) | 改变窗口位置后，分别读取两份快照里的窗口数量。 |
| [14 恢复隐藏前的布局](14_restore_a_layout_after_hiding_a_window.xl) | 核对隐藏后和加载快照后的窗口状态。 |
| [15 核对恢复后的业务数据](15_restore_layout_while_retaining_current_window_data.xl) | 恢复布局后，读回窗口目前持有的业务字段。 |

课程先讲标签分组和拆分，再讲如何保存与恢复布局，参考了 Qt 对主窗口停靠区和布局状态的组织方式。 [Qt QMainWindow](https://doc.qt.io/qt-6/qmainwindow.html)
