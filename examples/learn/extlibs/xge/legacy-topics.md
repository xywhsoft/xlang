# XGE 原版范例对照

[返回扩展库路线](../README.md#图形与界面)

左列从 Windows 或 Linux 发行目录中的 `examples/xge/` 开始。逐课练习使用同版 XGE 3.0.0，在 CPU 上运行。

## 几何

| 原版脚本 | 逐课入口 | 深入练习 |
| --- | --- | --- |
| `headless_shape.xl` | [创建路径](01_create_shape.xl)、[复制形状](02_clone_shape.xl) | 原版在同一程序中断言原形状与副本的 ID 各自保留。 |
| `shape_matrix.xl` | [先缩放再平移](06_scale_then_translate.xl) | 观察原版用容差验证二维逆变换的结果。 |
| `shape_svg_path.xl` | [导出并重新导入路径](07_round_trip_svg_path.xl) | 原版将二次贝塞尔路径嵌进 SVG 文档，再读取它的边界。 |
| `shape_bounds.xl` | [读取矩形原点和尺寸](08_measure_rectangle_bounds.xl)、[比较边界框和三角形的命中](09_test_a_point_inside_a_triangle.xl) | 原版用 `getOBB` 读取定向包围盒的四个顶点。 |
| `shape_references.xl` | [关闭场景后读取命中结果](10_keep_hit_after_closing_scene.xl)、[按父场景坐标查询](11_pick_using_scene_coordinates.xl) | 原版还通过 `share` 保留场景的另一份引用。 |
| `shape_traversal.xl` | [访问嵌套场景里的形状](12_visit_shapes_in_nested_scenes.xl) | 原版从只有一个形状的场景开始，展示如何释放回调取得的形状引用。 |
| `shape_snapshots.xl` | [读取路径顶点](13_read_path_points_from_snapshot.xl)、[在编辑后读取旧虚线样式](14_read_dash_snapshot_after_edit.xl) | 原版还捕获渐变色标，并在快照关闭后使用其保留的序列。 |
| `headless_batches.xl` | [数出矩形批次生成的三角形](21_count_prepared_rectangles_as_triangles.xl) | 原版从只放入一个矩形的批次开始。 |

## SVG 文档

| 原版脚本 | 逐课入口 | 深入练习 |
| --- | --- | --- |
| `svg_documents.xl` | [比较画布与内容尺寸](15_compare_svg_canvas_and_content.xl)、[改变副本画布](16_resize_an_svg_copy.xl) | 原版从发行目录的 `data/vector.svg` 加载文档，进一步练习关闭缓存和共享文档。 |
| `svg_paint.xl` | [按名称移动单个元素](17_move_one_named_svg_element.xl) | 原版还通过回调访问图形节点并打印类型。 |

## 图像

| 原版脚本 | 逐课入口 | 深入练习 |
| --- | --- | --- |
| `encode_image_png.xl` | [从内存中的 PNG 读取尺寸](18_read_png_dimensions_in_memory.xl) | 原版还打印编码后的字节数。 |
| `image_io.xl` | [在内存中读取 PNG 尺寸](18_read_png_dimensions_in_memory.xl)、[解码后取得像素副本](19_keep_decoded_pixels_after_close.xl) | 原版将 PNG 写到当前目录后读回，请从可写目录运行。 |
| `image_pixels.xl` | [关闭图像后读取像素副本](19_keep_decoded_pixels_after_close.xl) | 原版还演示回调内的像素视图和可复用的缓冲区。 |
| `image_alpha.xl` | [预乘半透明像素的颜色分量](20_premultiply_pixel_channels.xl) | 原版还检查图像的预乘标志。 |

## 音频

| 原版脚本 | 逐课入口 | 深入练习 |
| --- | --- | --- |
| `audio_clip.xl` | [在内存中解码 WAV](03_decode_pcm_wave_in_memory.xl)、[写出文件再读回](04_write_and_read_pcm_wave.xl)、[限制解码大小](05_limit_decoded_audio_size.xl) | 原版读取随发行目录提供的 `data/tone.wav` 并计算峰值，还展示样本视图的生命周期。 |

原版目录还提供播放、设备回退和音频资源加载范例。查看发行目录中 XGE 的索引可了解这些范例的运行条件。
