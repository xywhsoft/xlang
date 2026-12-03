# 用 stb_image_resize2 缩放图像

需要 xlang 0.6.2 和随 Windows x64 或 Linux x64 发行的 `stb_image_resize2` 0.1.0（ABI 1）。各课自行创建像素缓冲，可以独立运行，无需图片、窗口或 GPU。先运行每课顶部的命令，对照预期输出，再改一处代码完成练习。

## 像素与行布局

1. [查询缩放库的运行状态和版本](03_check_the_linked_resize_library.xl)
2. [把灰度图缩为一个像素](01_resize_grayscale.xl)
3. [把一个灰度像素放大为矩形](04_expand_one_grayscale_pixel_to_a_rectangle.xl)
4. [保持 RGB 像素的分量顺序](05_keep_the_channel_order_of_rgb_pixels.xl)
5. [按行跨度跳过填充字节](02_skip_row_padding.xl)
6. [单行像素可以省略末尾的填充](09_allow_a_single_row_without_trailing_padding.xl)

每个分量占一个字节。分量数 1、2、3、4 对应灰度、灰度加 alpha、RGB 和 RGBA。默认 `stride = 0` 采用紧密排列；指定行跨度时，缓冲只需包含最后一行的全部像素。缩放后的各行紧密排列。[上游像素布局说明](https://github.com/nothings/stb/blob/master/stb_image_resize2.h)

## 色彩与透明度

7. [比较 sRGB 和线性灰度的中点](06_compare_srgb_and_linear_gray_midpoints.xl)
8. [用 alpha 对灰度加权](07_weight_gray_by_alpha.xl)
9. [透明像素存在时保留可见的 RGB](08_preserve_visible_rgb_when_alpha_changes.xl)

`resize` 在插值前将 sRGB 色值转换到线性空间，再编码为 sRGB。`resizeLinear` 直接在线性数值上插值。带 alpha 的布局按像素的覆盖率计算可见颜色，alpha 自身按线性数值处理。[W3C sRGB 与线性 sRGB](https://www.w3.org/TR/css-color/) · [上游透明度说明](https://github.com/nothings/stb/blob/master/stb_image_resize2.h)

## 缓冲区与输入校验

10. [修改一份输出并检查其他缓冲](10_modify_one_output_without_changing_other_buffers.xl)
11. [补齐被截断的最后一个像素](11_restore_a_truncated_final_pixel.xl)
12. [确认 RGB 行跨度足以容纳整行](12_require_a_stride_wide_enough_for_one_rgb_row.xl)
13. [在转换为 C 整数前校验宽度](13_validate_width_before_converting_to_c_int.xl)
14. [计算输出字节上限](14_check_the_output_byte_budget.xl)

输入缓冲由调用方持有，每次成功调用返回独立的 `Buffer`。包装层校验宽高的取值范围，原生库还限制输入覆盖范围和输出长度各为 64 MiB。第十四课用两个单独合法的输出维度触发字节上限。

## 随发行包提供的范例

- 两端都有 `extlibs/stb_image_resize2/examples/padded_rows.xl` 和 `padded_rows_c.c`。两份程序分别用 xlang 和 C 对照行间填充、sRGB 中点及截断输入，对应第 5、7、11 课。
- Windows 的 `examples/extlibs/graphics/stb_image_resize2.xl` 和 `stb_image_resize2_c.c` 使用 `tiny.png` 演示解码后缩放，并演示第 8 课中的灰度 alpha 操作。运行原版程序需要 Windows 发行包中的 `stb_image` 解码器和样图。Linux 发行包提供缓冲区缩放接口。 [原版扩展范例对照](../legacy-topics.md)
