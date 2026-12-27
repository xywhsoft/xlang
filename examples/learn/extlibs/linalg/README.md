# Linalg 向量与矩阵

需要 Windows 或 Linux 发行目录中的 Linalg 1.0.0（ABI 1）。本章按下面的顺序阅读。先在纸上算出一个小例子的答案，再用[启动命令](../../README.md#开始运行)核对。

## 向量

### 长度、距离和方向

先画一条从原点到 (3, 4) 的线段，算出长度为 5。将起点平移到 (2, 1) 后，终点也一起平移到 (5, 5)。长度会变吗？归一化就是用两个分量分别除以长度，需要先考虑长度为零的情况。

- [从直角三角形算出向量长度](09_length_345.xl)
- [从起点和终点算出移动距离](10_distance_two_points.xl)
- [把二维向量转换为单位方向](01_normalize_direction.xl)
- [处理无法归一化的零向量](07_handle_the_zero_vector_before_normalizing.xl)

### 点积和夹角

先用垂直的两个方向验证点积为零，再查看弧度。第 12 课把长度为 5 的水平位移和 12 的高度组合起来。最后比较点积返回的数值与叉积返回的向量。

- [用点积判断两个非零方向是否垂直](04_use_a_dot_product_to_check_perpendicular_vectors.xl)
- [读出同向、垂直和反向的夹角](11_angle_radians.xl)
- [把平面距离扩展到三维](12_length_in_space.xl)
- [用三维点积提取沿竖直方向的位移](13_project_height.xl)
- [交换向量观察叉积方向](05_reverse_the_direction_of_a_cross_product.xl)

## 线性变换

二阶矩阵按行传入四个数。先看对角矩阵分别怎样改变水平和竖直方向，再看面积变为零时为什么无法还原原始坐标。第 2 课把原矩阵和逆矩阵相乘，检查是否得到单位矩阵。

- [组合两次坐标轴缩放](15_matrix_scale.xl)
- [用行列式检查面积缩放和方向](14_matrix_area.xl)
- [用矩阵乘积验证二阶矩阵的逆](02_invert_two_by_two_matrix.xl)
- [处理奇异矩阵无法求逆的情况](03_handle_singular_matrix.xl)

## 插值与外推

先从起点走到终点，再把第 10 课的坐标带入第 17 课，把进度调到 0.25，预测离起点有多远。进度超过 1 后，沿相同方向继续前进。

- [先从一个端点走到中点](16_halfway_point.xl)
- [用同一进度插值两个坐标并检查路程](17_halfway_distance.xl)
- [用进度控制线性插值与外推](06_compare_linear_interpolation_and_extrapolation.xl)
- [先外推大数，再换算回便于比对的单位](08_extrapolate_large_values_before_rescaling.xl)

从发行目录根目录运行包内完整范例。

- `xl run extlibs/linalg/examples/calibration.xl` 将两路测量值换算回原坐标。
- `xl run extlibs/linalg/examples/extrapolate.xl` 比较大数的正向和反向外推。
