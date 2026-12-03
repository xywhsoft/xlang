# XUI 图标与资源

[返回图形与界面路线](../../README.md#图形与界面) · [原版范例对照](../legacy-topics.md#图标与资源)

进入对应平台的发行目录后运行。需要 xlang 0.6.2 和 XUI 3.0.0（ABI 2）。第 09、10、12、13、14 课另需同版本的 XGE、离屏图形后端和可用的系统字体。第 09、10 课在可写的系统临时目录生成样本文件并清理。第 01、02 课可以单独复制，其余课需要同目录的 `fixture.xl`。离屏课另需 `graphics_fixture.xl`，文件课另需 `file_fixture.xl`。

```powershell
./xl.exe run examples/learn/extlibs/xui/icon-assets/01_find_a_named_region_in_the_builtin_atlas.xl
```

```sh
./xl run examples/learn/extlibs/xui/icon-assets/01_find_a_named_region_in_the_builtin_atlas.xl
```

## 内置资源与图标分类

| 课程 | 观察点 |
| --- | --- |
| [01 在图集中定位一个区域](01_find_a_named_region_in_the_builtin_atlas.xl) | 用索引和名称定位同一个区域，并检查它是否超出图集。 |
| [02 查验矢量图标的名称](02_test_whether_a_builtin_vector_name_exists.xl) | 遍历内置名称，判断查找是否成功。 |
| [03 设置查找名和显示名](03_give_an_icon_a_stable_name_and_display_label.xl) | 用固定名字查找图标，再读出显示标签和标记。 |
| [04 按编号选择备用图标](04_choose_a_fallback_by_icon_id.xl) | 处理编号存在和缺失两种情况。 |
| [05 批量登记图标](05_group_two_icon_updates_into_one_change.xl) | 比较逐项和批量登记对分类修订号的影响。 |
| [06 让别名拥有自己的业务数据](06_keep_alias_user_data_independent.xl) | 读出原图标的操作名和别名的所在位置。 |
| [07 移除登记时保留引用](07_retain_an_icon_when_removing_its_registry_entry.xl) | 分别观察分类是否找到该图标，以及显式引用是否仍然有效。 |

## 内存和文件来源

| 课程 | 观察点 |
| --- | --- |
| [08 从内存登记 SVG](08_register_svg_bytes_from_memory.xl) | 把字节和显示名登记到同一个分类。 |
| [09 预备一个文件 SVG](09_prepare_a_file_svg_for_a_requested_size.xl) | 比较请求的尺寸和分类规则决定的预备尺寸。 |
| [10 读取 PNG 尺寸](10_read_the_size_of_a_raster_icon.xl) | 对比从文件和从内存载入同一个两像素位图。 |

## 选择、绘制和共享位图

| 课程 | 观察点 |
| --- | --- |
| [11 用编号设置当前图标](11_select_an_icon_by_its_id.xl) | 分别读取当前编号和对应图标。 |
| [12 在回调中生成显示文字](12_format_the_selected_icon_in_a_callback.xl) | 在实际绘制选择器时生成标签。 |
| [13 点击图标弹层的网格项](13_choose_an_icon_through_a_popup_cell.xl) | 根据格子位置派发点击，再查询当前项和通知次数。 |
| [14 采样自绘图标的颜色](14_sample_a_custom_painted_icon.xl) | 在回调内绘制并读回图标中心的 RGBA 像素。 |
| [15 让库存槽共享位图](15_share_one_surface_between_two_inventory_slots.xl) | 关闭最初的位图句柄后，从槽位取回像素并比较清空一个槽位前后的状态。 |

课程安排参考了 Qt 对名称查找、备用图标和实际尺寸的讲解，也参考了 Flutter 从资源标识讲到图像加载的顺序。 [Qt 图标文档](https://doc.qt.io/qt-6/qicon.html) · [Flutter 资源和图像文档](https://docs.flutter.dev/ui/assets/assets-and-images)
