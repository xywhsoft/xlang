# Linalg 向量与矩阵

从方向和向量运算入手，再检查矩阵乘积，最后把线性进度用在插值与外推。

需要 Windows 或 Linux 发行目录中的 Linalg 1.0.0（ABI 1）。各课从固定输入开始，源码开头列出预期输出与可修改的参数。 [启动命令](../../README.md#开始运行)

## 向量

比较单位方向、点积、叉积和零向量的边界。

1. [把二维向量转换为单位方向](01_normalize_direction.xl)
2. [用点积判断两个非零方向是否垂直](04_use_a_dot_product_to_check_perpendicular_vectors.xl)
3. [交换向量观察叉积方向](05_reverse_the_direction_of_a_cross_product.xl)
4. [处理无法归一化的零向量](07_handle_the_zero_vector_before_normalizing.xl)

## 线性变换

按行传入矩阵元素，用乘积检查求逆的结果，也练习奇异矩阵的处理。

1. [用矩阵乘积验证二阶矩阵的逆](02_invert_two_by_two_matrix.xl)
2. [处理奇异矩阵无法求逆的情况](03_handle_singular_matrix.xl)

## 插值与外推

把进度和两个端点组合起来，并在结果可能跨过零时检查数值。

1. [用进度控制线性插值与外推](06_compare_linear_interpolation_and_extrapolation.xl)
2. [先外推大数，再换算回便于比对的单位](08_extrapolate_large_values_before_rescaling.xl)

从发行目录根目录运行包内完整范例。

- `xl run extlibs/linalg/examples/calibration.xl` 将两路测量值换算回原坐标。
- `xl run extlibs/linalg/examples/extrapolate.xl` 比较大数的正向和反向外推。
