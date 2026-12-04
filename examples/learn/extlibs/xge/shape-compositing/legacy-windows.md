# Windows XGE 形状陈列原版对照

左列来自 Windows 发行目录 `examples/xge/shapes/`。从发行根目录执行 `./xl.exe run examples/xge/shapes/shape.xl -- 1` 可在一帧后退出。短课提供对应的边界和像素读回。 [返回合成课程](README.md)

| 发行原版 | 逐课入口 | 原版行为 |
| --- | --- | --- |
| `shape.xl` | [比较 SDF 和网格圆角](09_compare_one_rounded_corner_in_sdf_and_mesh.xl)、[绘制基础图元](../drawing/README.md) | 按九个面板陈列线段、圆弧、胶囊和圆角矩形。 |
| `shape_ex.xl` | [提交类型化轮廓](01_build_a_closed_contour_from_typed_points.xl)、[切换填充规则](02_cut_a_hole_by_changing_the_fill_rule.xl)、[保留剪裁路径](08_retain_a_clip_shape_after_clearing_the_scene_clip.xl)、[合成圆形遮罩](16_composite_a_layer_through_a_circular_mask.xl) | 陈列路径构建、嵌套场景、剪裁、遮罩与效果。 |
| `shape_ex_blend.xl` | [清除混合覆盖](06_clear_an_explicit_scene_blend_override.xl)、[比较正片叠底与滤色](13_compare_multiply_and_screen_on_one_background.xl) | 在相同底色上陈列十七种混合模式。 |
| `shape_ex_effects.xl` | [读取效果顺序与副本](07_inspect_an_ordered_scene_effect_chain.xl)、[给整个场景换色](15_recolor_a_scene_without_filling_its_background.xl) | 在独立单元中比较模糊、投影和换色。 |
| `shape_ex_gradient_blend.xl` | [用类型化数组提交色标](04_capture_a_gradient_from_typed_color_stops.xl)、[平移渐变坐标](05_translate_gradient_coordinates_without_moving_the_path.xl)、[核对渐变延伸色](12_read_two_padded_ends_of_a_linear_gradient.xl)、[核对混合像素](13_compare_multiply_and_screen_on_one_background.xl) | 比较多种填充和描边渐变叠加后的结果。 |
| `shape_ex_paint_order.xl` | [观察填充和描边的顺序](10_swap_fill_and_stroke_on_the_inner_border.xl) | 比较开放曲线、折线和闭合三角形的两种顺序。 |
| `shape_ex_trim.xl` | [读回裁剪区间](03_read_and_clear_a_path_trim_range.xl)、[绘制前半段描边](11_draw_only_the_first_half_of_a_stroked_line.xl) | 对比完整路径和裁剪后的曲线、闭环及多子路径。 |
