# XUI 图表、批量条目和二维码

先用数据列构建图表，再观察控件命中和指针回调。接着用批量接口配置导航、菜单和状态栏。最后从二维码的内容和版本走到模块查询、容量处理和像素读取。

## 运行条件

需要 xlang 0.6.2、XUI 3.0.0（ABI 2）及发行包自带的依赖。第 06、07、08、18 课还需要 XGE 3.0.0（ABI 2）和离屏图形后端，Linux 可使用 X11 会话或 Xvfb。三节图表图形课使用同目录的固定测试字体。请保留本目录的辅助源码与字体。 [字体来源](FONT-NOTICE.md)

从对应发行根目录运行第一课。

```powershell
./xl.exe run examples/learn/extlibs/xui/charts-control-items-and-qr/01_register_two_series_with_different_types.xl
```

```sh
./xl run examples/learn/extlibs/xui/charts-control-items-and-qr/01_register_two_series_with_different_types.xl
```

第一课先输出系列数 `2`，再用 `true true` 核对折线和散点的类型。每课源码头部列出预期输出和练习。

## 图表数据、坐标与指针

| 课程 | 观察点 |
| --- | --- |
| [给同一图表添加两种数据系列](01_register_two_series_with_different_types.xl) | 分别保留两个系列的编号与类型。 |
| [给长度不同的数据列指定共同前缀](02_choose_an_explicit_prefix_for_unequal_chart_columns.xl) | 比较默认数量校验和显式指定可用行数。 |
| [把手动坐标范围恢复为自动范围](03_switch_from_manual_axes_to_automatic_ranges.xl) | 读出当前手动范围及恢复自动后的标记。 |
| [隐藏一个系列并保留其编号](04_hide_one_series_without_removing_it.xl) | 修改可见性后检查系列数和两个可见标记。 |
| [归一化并清除图表框选范围](05_normalize_and_clear_a_chart_brush_range.xl) | 以倒序端点输入，再读取归一化的框选范围。 |
| [从图表像素读取命中的系列与数据下标](06_read_the_series_and_item_at_a_chart_pixel.xl) | 从数据坐标定位像素，再查回原数据项。 |
| [通过右键事件取得图表中的样本下标](07_route_a_chart_context_click_to_a_sample.xl) | 加上图表的视口偏移，用实际事件触发回调。 |
| [为悬停的样本生成图表提示](08_format_a_chart_tooltip_for_a_hovered_sample.xl) | 用悬停和渲染验证提示回调收到的是哪一项。 |

更多坐标往返查询见 [图表坐标课](../painting-and-surfaces/04_round_trip_chart_data_through_pixel_coordinates.xl)。

## 批量控件条目

| 课程 | 观察点 |
| --- | --- |
| [按列写入面包屑的标题、状态和编号](09_build_breadcrumb_items_from_parallel_columns.xl) | 相同下标组成一项，可显式限定装入数量。 |
| [批量替换显示中的面包屑路径](10_replace_a_breadcrumb_path_as_one_batch.xl) | 更新后一并核对路径总长度和新条目。 |
| [在一次批量设置中给菜单栏连接两个子菜单](11_attach_two_popup_menus_in_one_menu_bar_batch.xl) | 读取菜单栏项目的值与子菜单中的命令编号。 |
| [批量设置状态栏中的文字与进度区域](12_place_text_and_progress_in_a_status_bar_batch.xl) | 查询左区文字、右区进度和对应类型。 |
| [更新进度时检查状态栏的上限](13_bound_an_updated_status_bar_progress_value.xl) | 写入超出范围的数值，再读实际保存的进度。 |

## 二维码控件

| 课程 | 观察点 |
| --- | --- |
| [设置并读回二维码控件的 UTF-8 内容](14_set_and_read_utf8_qr_content.xl) | 检查原文和已生成的模块。 |
| [用固定版本核对二维码的模块数](15_read_the_module_count_for_a_fixed_qr_version.xl) | 比较版本号、每边的模块数及其关系。 |
| [读取二维码定位图案内的单元](16_inspect_modules_inside_a_qr_finder_pattern.xl) | 比较同一定位图案里的深浅单元。 |
| [内容超出容量后读取原二维码内容](17_preserve_a_qr_symbol_after_capacity_rejection.xl) | 在固定版本下比较装不下的内容与短内容。 |
| [从离屏图像核对二维码留白和前景色](18_inspect_the_quiet_zone_and_foreground_pixels.xl) | 按整数模块网格选两个采样点，核对留白和定位图案。 |

图表的编排参考了按序列和坐标组织数据的方式。二维码的绘制课用整数像素表示每个模块，并为四边各留四个模块。 [Chart.js 数据结构](https://www.chartjs.org/docs/latest/general/data-structures) · [DENSO WAVE 的二维码区域说明](https://www.qrcode.com/en/howto/code.html)

[查看三份原版范例的逐课对照](../legacy-topics.md#图表批量条目和二维码)
