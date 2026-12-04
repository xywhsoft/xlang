# XGE 路径、渐变与图层合成

从用类型化顶点构造轮廓开始，逐步加入填充规则、描边裁剪、渐变色标和场景效果。后半段把图形画进小型离屏目标，在形状内外选取像素，核对每次参数修改的影响。

## 运行条件

需要 xlang 0.6.2、XGE 3.0.0（ABI 2）及发行包随附的依赖。前八课可无窗口运行。第 09 至 16 课需要离屏图形后端，Linux 可使用具备 GLX 和 Mesa 的 Xvfb。请保留同目录的两份辅助源码。

从对应发行根目录运行第一课。它先输出三角形边界的宽和高 `24 16`，再用 `true false` 报告两个采样点的包含结果。每课源码头部附预期输出和修改练习。

```powershell
./xl.exe run examples/learn/extlibs/xge/shape-compositing/01_build_a_closed_contour_from_typed_points.xl
```

```sh
./xl run examples/learn/extlibs/xge/shape-compositing/01_build_a_closed_contour_from_typed_points.xl
```

## 路径与场景属性

| 课程 | 观察点 |
| --- | --- |
| [用类型化顶点创建闭合路径](01_build_a_closed_contour_from_typed_points.xl) | 用顶点数组构造三角形，再核对边界和点包含。 |
| [切换填充规则来检查内轮廓的洞](02_cut_a_hole_by_changing_the_fill_rule.xl) | 比较同向嵌套矩形在两种填充规则下的中心点。 |
| [读取并清除路径裁剪区间](03_read_and_clear_a_path_trim_range.xl) | 读回裁剪的起止比例和是否启用。 |
| [用色标数组设置渐变并核对色标顺序](04_capture_a_gradient_from_typed_color_stops.xl) | 直接提交类型化色标，再从拥有的快照读取色标。 |
| [单独平移渐变坐标并保留路径位置](05_translate_gradient_coordinates_without_moving_the_path.xl) | 比较渐变的变换矩阵与路径的边界。 |
| [比较场景混合覆盖与默认状态](06_clear_an_explicit_scene_blend_override.xl) | 设置一种场景混合模式，再清除显式覆盖。 |
| [读取场景效果的顺序和副本](07_inspect_an_ordered_scene_effect_chain.xl) | 按位置读取模糊和换色效果，验证场景副本保留它们。 |
| [清除场景剪裁后读回保留的剪裁路径](08_retain_a_clip_shape_after_clearing_the_scene_clip.xl) | 在清除场景剪裁后继续读取通过接口得到的自有路径引用。 |

## 像素、裁剪与遮罩

| 课程 | 观察点 |
| --- | --- |
| [比较 SDF 和网格绘制的独立圆角](09_compare_one_rounded_corner_in_sdf_and_mesh.xl) | 在两种绘制模式下分别取左上角和内部像素。 |
| [翻转填充与描边顺序观察边缘覆盖](10_swap_fill_and_stroke_on_the_inner_border.xl) | 比较内侧描边带与形状外边缘的颜色。 |
| [只绘制直线描边的前半段](11_draw_only_the_first_half_of_a_stroked_line.xl) | 观察裁剪结束比例如何影响右侧像素。 |
| [读回线性渐变两端的延伸色](12_read_two_padded_ends_of_a_linear_gradient.xl) | 将渐变限制在形状中间，再比较两端的延伸色。 |
| [在同一底色上比较正片叠底与滤色](13_compare_multiply_and_screen_on_one_background.xl) | 用相同的绿色底和红色源图层比较两种结果。 |
| [用场景剪裁矩形限制可见范围](14_limit_scene_drawing_to_a_clip_rectangle.xl) | 采样剪裁区域内外，改变有效宽度。 |
| [给整个场景换色并保留透明区域](15_recolor_a_scene_without_filling_its_background.xl) | 比较场景换色后的填充区和背景。 |
| [用圆形遮罩合成回调绘制的图层](16_composite_a_layer_through_a_circular_mask.xl) | 在绘制回调内使用合成器提供的变换，再切换普通和反向 Alpha。 |

路径裁剪课用归一化的起止比例解释可见路径段。混合课固定源和底色，便于对照正片叠底和滤色的结果。 [Skia 的路径裁剪](https://api.skia.org/classSkTrimPathEffect.html) · [W3C 的混合模式](https://www.w3.org/TR/compositing-1/#blending)

Windows 的原版形状陈列包含完整参数矩阵，可用末尾参数 `-- 1` 渲染一帧后结束。两平台的 `shape_mask.xl` 自带 90 帧上限。 [Windows 形状陈列对照](legacy-windows.md) · [跨平台圆形遮罩原版](../legacy-topics.md#形状陈列与合成) · [基础二维图元课程](../drawing/README.md)
