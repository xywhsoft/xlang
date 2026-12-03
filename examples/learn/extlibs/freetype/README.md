# 用 FreeType 读取和绘制字形

使用 xlang 0.6.2 和 Windows x64 或 Linux x64 发行目录中的 `freetype` 2.0.0（ABI 1）。短课读取随包的 `extlibs/freetype/resources/font_fixture.ttf`。单独运行 AOT 程序时，把同一字体放在可执行文件旁的这一相对路径。测量值对应这份固定字体。它的测试轮廓刻意简化，第四课默认显示一个矩形。也可以给该课传入自己的 TrueType 字体查看实际轮廓。

## 打开字体并绘制字形

1. [打开字体面并读取家族名](01_load_a_font_face.xl)
2. [检查字体的 Unicode 覆盖](02_check_unicode_coverage.xl)
3. [读取一张灰度位图](03_read_a_grayscale_bitmap.xl)
4. [在终端画出字形的覆盖率](04_draw_a_bitmap_in_the_terminal.xl)

`glyphIndex` 返回 0 时，字体没有为该 Unicode 标量提供字形。渲染时指定请求像素尺寸，例如 `setPixelSize(12)`，再用 `width` 和 `height` 读取实际位图尺寸。灰度像素按行存放。 [FreeType 字形加载教程](https://freetype.org/freetype2/docs/tutorial/step1.html)

## 定位、尺寸变化和生命周期

5. [把位图放到基线上](05_position_a_bitmap_on_a_baseline.xl)
6. [比较两种请求像素尺寸](06_compare_two_pixel_sizes.xl)
7. [在第二次渲染与关闭后保留像素](07_keep_pixels_after_another_render.xl)
8. [为空格保留前进量](08_advance_the_pen_for_blank_space.xl)
9. [拒绝 Unicode 代理码点](09_reject_a_surrogate_code_point.xl)
10. [从无效像素尺寸恢复](10_recover_from_an_invalid_pixel_size.xl)

`left` 和 `top` 定位光标与基线附近的位图起点。横向前进量以 1/64 像素为单位，可在线性累加后换算成像素。字号换算、字形布局和文字成形是不同步骤，需要连字或复杂文字处理时，可继续阅读 [XGE 字体与文字成形](../xge/fonts/README.md)。 [FreeType 字形度量教程](https://freetype.org/freetype2/docs/tutorial/step2.html)

以点指定字号时，先按 `字号 × DPI ÷ 72` 转成请求像素尺寸。把第 6 课的请求改为 16 和 24 像素，即可比较 12 点文字在 96 DPI 和 144 DPI 下的位图和前进量。 [FreeType 字号与分辨率说明](https://freetype.org/freetype2/docs/tutorial/step1.html)

随包原版 `extlibs/freetype/examples/glyph.xl` 在两端都有，Windows 还提供 `examples/extlibs/graphics/freetype.xl`。运行原版时将 `XLANG_FONT_FIXTURE` 指向测试字体。两份原版都打开字体、栅格化并核对像素字节数，对应第 1、3 课。
