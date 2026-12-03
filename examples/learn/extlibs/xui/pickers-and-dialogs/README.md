# XUI 颜色、日期与文件选择

[返回图形与界面路线](../../README.md#图形与界面) · [原版范例对照](../legacy-topics.md#颜色日期与文件选择)

进入对应平台的发行目录后运行。需要 xlang 0.6.2 和 XUI 3.0.0（ABI 2）。第 05、06、12、15、16 课另需同版本的 XGE、离屏图形后端和系统字体。第 13 至 16 课使用可写的系统临时目录，运行结束后清理生成的样本文件。单独复制课例时请带上 `fixture.xl`，离屏课另需 `graphics_fixture.xl`，文件课另需 `file_fixture.xl`。

```powershell
./xl.exe run examples/learn/extlibs/xui/pickers-and-dialogs/01_read_the_four_rgba_channels.xl
```

```sh
./xl run examples/learn/extlibs/xui/pickers-and-dialogs/01_read_the_four_rgba_channels.xl
```

## 颜色值与预设

| 课程 | 观察点 |
| --- | --- |
| [01 读回四个 RGBA 分量](01_read_the_four_rgba_channels.xl) | 将一个颜色拆成红、绿、蓝和透明度。 |
| [02 读取规范化的十六进制色值](02_normalize_a_hexadecimal_color.xl) | 比较传入的色值和控件读出的文字。 |
| [03 设置透明度选项](03_enable_the_alpha_control.xl) | 分别查看透明度开关和颜色分量。 |
| [04 提供两个预设色](04_provide_two_color_swatches.xl) | 从调色板的下标读回一个预设色。 |
| [05 观察颜色变化回调](05_observe_a_color_change_callback.xl) | 比较点击另一个预设色与点击当前颜色时的通知。 |
| [06 展开面板并定位色格](06_locate_the_palette_in_an_open_popup.xl) | 观察指定色格的布局区域，以及打开和关闭状态。 |

## 日期、时间与范围

| 课程 | 观察点 |
| --- | --- |
| [07 为固定日期设置显示格式](07_display_a_fixed_calendar_date.xl) | 用闰日比较两种年月日排列。 |
| [08 清空一个可空的日期](08_clear_a_nullable_date.xl) | 用 `hasValue()` 读取清空前后的状态。 |
| [09 切换秒字段](09_show_seconds_in_a_time_picker.xl) | 分别设置时间模式和秒字段的可见性。 |
| [10 读回日期范围的端点](10_read_both_ends_of_a_date_range.xl) | 读出开始和结束日期，试着把范围延伸到下个月。 |
| [11 只给日期设置上界](11_set_a_maximum_without_a_minimum_date.xl) | 分别核对两个边界的启用状态。 |
| [12 展开日历并查找指定日期](12_open_the_calendar_and_locate_a_day.xl) | 按日期查找格子，再查看实际布局矩形。 |

## 文件筛选与选择结果

| 课程 | 观察点 |
| --- | --- |
| [13 更改文件名筛选](13_change_a_file_name_filter.xl) | 比较同一目录在两种通配符下的条目。 |
| [14 返回上级目录](14_browse_a_parent_directory_in_a_file_dialog.xl) | 导航后重新查询目标文件，观察筛选是否保留。 |
| [15 复制已确认的文件路径](15_copy_the_accepted_file_path.xl) | 在回调内复制路径，关闭对话框后读回文件名。 |
| [16 处理取消选择](16_handle_a_cancelled_file_selection.xl) | 分别观察确认和取消的回调结果及路径状态。 |

章节借鉴了 Qt 文档分别讲解颜色属性与变化通知、日期格式与边界、文件筛选与确认结果的安排。 [颜色对话框](https://doc.qt.io/qt-6/qcolordialog.html) · [日期时间编辑](https://doc.qt.io/qt-6/qdatetimeedit.html) · [文件对话框](https://doc.qt.io/qt-6/qfiledialog.html)
