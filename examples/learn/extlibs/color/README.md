# Color 颜色处理

使用 xlang 0.6.2 和 Windows 发行目录中的 Color 1.0.0（ABI 1）。课程只读写固定色值和终端文本，无需图片、窗口或外部文件。当前 Linux 发行目录缺少这个扩展包。 [启动命令](../../README.md#开始运行)

## 读取与构造色值

1. [展开短写颜色并读取蓝色分量](01_normalize_hex.xl)
1. [比较两种文字颜色的对比度](02_choose_text_color.xl)
1. [校验十六进制输入并选择备用色](03_validate_hex_before_choosing_a_fallback.xl)
1. [从短写 RGBA 读出末尾的 alpha](04_read_the_alpha_of_a_short_hex_color.xl)
1. [从四个字节构造 RGBA 并识别分量越界](05_build_rgba_from_four_bytes.xl)
1. [把命名色转换为 RGB 并读回一个标准名称](06_round_trip_a_named_color_alias.xl)

第四课从 `#36c8` 读出的 alpha 为 136，前三个分量仍对应 `#3366CC`。`hexA` 可把 RGB 和 alpha 一起写回。命名色反查会选用同值颜色的首个名称，`cyan` 转换后会读回 `aqua`。 [W3C 十六进制颜色](https://www.w3.org/TR/css-color-4/#hex-notation) · [W3C 命名色](https://www.w3.org/TR/css-color-4/#named-colors)

## 转换、混合与合成

1. [读取 HSV 分量并还原 RGB](07_read_hsv_and_round_trip_an_rgb_color.xl)
1. [用同一组数值比较 HSL 和 HSV 的输出](08_compare_hsl_lightness_with_hsv_value.xl)
1. [按比例插值 RGB 字节](09_mix_encoded_color_channels.xl)
1. [把半透明颜色合成到不透明背景](10_composite_a_translucent_color_over_a_background.xl)

第九课的 `mix` 插值 RGB 字节，返回六位颜色。第十课让 alpha 参与计算，求出不透明背景上的结果。

## 检查文字和背景

1. [比较 HSL 亮度相同的颜色的相对亮度](11_compare_colors_with_equal_hsl_lightness.xl)
1. [用未舍入的对比度判断普通文字阈值](12_check_the_contrast_threshold_before_rounding.xl)
1. [给默认和悬停背景选择同一种文字色](13_check_text_color_for_both_theme_states.xl)

普通文字的最低对比度练习采用 4.5:1。第十二课将两组对比度都显示为 4.5，用未舍入的数值判断时只有一组达到阈值。透明文字或背景应先确定实际合成后的色值。 [WCAG 2.2 最低对比度](https://www.w3.org/TR/WCAG22/#contrast-minimum)

Windows 发行包中的 `extlibs/color/examples/theme.xl` 可以继续练习用命名色生成多组 CSS 变量。 [Windows 原版范例对照](../legacy-topics.md)
