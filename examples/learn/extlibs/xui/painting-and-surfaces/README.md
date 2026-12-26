# XUI 几何、自定义绘制与表面

先用路径和控件矩形理解坐标，再把图形画到表面并读回像素。最后用自绘控件和共享上下文观察状态、像素覆盖及资源所有权。

初次使用 XUI 可以先[建立一条无窗口路径](../01_headless_path.xl)，再[读取布局后的控件世界坐标](../02_read_widget_world_position.xl)。

## 运行条件

所有课程使用 xlang 0.6.2 和 XUI 3.0.0（ABI 2）。第 04、07–15、17–18 课还需要同版本的 XGE 图形后端。Linux 上可用 X11 会话或 Xvfb，第 04、15 课还需要可用的系统字体。课程读取固定布局和像素，执行结束后自行退出。

从对应发行根目录运行，保留同目录下的 `fixture.xl` 和 `graphics_fixture.xl`。

```powershell
./xl.exe run examples/learn/extlibs/xui/painting-and-surfaces/01_close_and_clear_a_vector_path.xl
```

```sh
./xl run examples/learn/extlibs/xui/painting-and-surfaces/01_close_and_clear_a_vector_path.xl
```

第 01 课输出两行，分别为 `4` 和 `0`。每课源码开头列出预期输出和可独立验证的练习，建议先运行原例，再只改练习所指的输入。

## 路径、布局与坐标

| 课程 | 观察点 |
| --- | --- |
| [闭合一条路径并清空命令](01_close_and_clear_a_vector_path.xl) | 闭合增加一条路径命令，清空后仍可使用同一个对象。 |
| [在视口点查询命中的控件](02_find_the_widget_at_a_viewport_point.xl) | 通过布局后的矩形判断视口坐标命中了哪个控件。 |
| [对照控件外框和内容区](03_compare_outer_and_content_rectangles.xl) | 内边距减少内容区的宽高。 |
| [把图表数据坐标往返转换为像素](04_round_trip_chart_data_through_pixel_coordinates.xl) | 用已排版的图表验证正向转换与逆向转换。 |

## 表面、像素与绘制会话

| 课程 | 观察点 |
| --- | --- |
| [关闭初始句柄后继续读取表面](05_read_a_surface_after_releasing_its_first_handle.xl) | 用 `share` 取得独立的所有权。 |
| [把一个像素写入指定子区域](06_update_one_pixel_of_a_surface.xl) | 更新一个区域后读取更新前后相邻像素。 |
| [在 Painter 回调中清填图形表面](07_clear_a_render_target_using_a_painter.xl) | 在回调作用域使用 Painter，绘制结束后再读表面。 |
| [用裁剪矩形限制填充范围](08_limit_drawing_to_a_clip_rectangle.xl) | 比较裁剪状态与裁剪边界内外的像素。 |
| [从共享句柄结束同一绘制会话](09_finish_one_draw_session_from_a_shared_handle.xl) | 会话结束状态会通过其共享句柄反映出来。 |
| [把源表面中的一个区域画到目标](10_draw_only_a_selected_source_rectangle.xl) | 源矩形决定哪些像素被采样。 |
| [把路径从视图框映射到表面](11_map_a_vector_path_from_view_box_to_surface.xl) | 用 XUI 打开绘制会话，在目标表面绘制经 XGE 缩放的矢量路径。 |
| [让图像控件保留绑定的源表面](12_let_an_image_widget_retain_its_source_surface.xl) | 释放调用方句柄后，通过控件绘制验证它持有的源表面。 |

## 控件自绘与像素验证

| 课程 | 观察点 |
| --- | --- |
| [共享绘制函数并读取各自的控件状态](13_paint_two_widgets_from_their_own_state.xl) | 从回调实参取得当前实例的颜色。 |
| [修改状态后刷新控件的绘制缓存](14_invalidate_a_widget_after_updating_its_state.xl) | 使绘制结果失效后再次采样同一点。 |
| [用自绘回调接管树节点的预留图标](15_paint_the_reserved_icon_of_each_tree_node.xl) | 用节点标识核对进入图标回调的节点。 |

## 圆角与共享表面

先在无窗口环境里看按钮半径的变化，再把绘制目标从一个上下文交给另一个。最后一课运行完整的绘制会话，用两个采样点检查胶囊的轮廓。

| 课程 | 观察点 |
| --- | --- |
| [设置按钮圆角](16_choose_a_button_radius.xl) | 比较默认半径和修改后的半径，验证布局宽度保持不变。 |
| [在两个上下文间共享表面](17_share_a_surface_between_contexts.xl) | 查看共享缩放和独立的资源引用。 |
| [验证胶囊像素](18_check_capsule_pixels.xl) | 读取胶囊角点与中心的 RGBA 值。 |

在 Windows 上，第 17、18 课使用的离屏后端有时会向标准错误输出一行 `libpng warning: iCCP: cHRM chunk does not match sRGB`。这是 PNG 色彩配置提示。第 17 课的标准输出为 `32`，第 18 课为 `00000000` 和 `2563ebff`，各占一行。

先练习绘图坐标、目标、裁剪和状态范围，再学习控件重绘。课程编排参考 [Qt QPainter](https://doc.qt.io/qt-6/qpainter.html) 与 [Godot CanvasItem](https://docs.godotengine.org/en/stable/classes/class_canvasitem.html)。

[查找对应的原版 XUI 窗口及命令行示范](../legacy-topics.md#几何自定义绘制与表面)
