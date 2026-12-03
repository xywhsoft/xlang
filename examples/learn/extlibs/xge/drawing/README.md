# XGE 从帧循环到二维图元

先学[第一帧与离屏像素](../../README.md#桌面绘制与离屏目标)中的初始化、自动退出和读回流程，再从下面挑一节运行。每课使用 XGE 3.0.0（ABI 2）。标有「窗口」的课会打开窗口并自动退出，需要可用的桌面图形后端。Linux 可用 Xvfb 和 Mesa 软件渲染。 [启动命令](../../../README.md#开始运行)

## 坐标与帧

1. [把一个点按弧度旋转](01_rotate_a_point_in_radians.xl)
2. [将经过的秒数换算成移动距离](02_move_by_elapsed_seconds.xl)
3. [在初始化前读取平台能力标志](03_read_platform_capability_flags.xl)
4. [在结束绘制后读取累计帧数](04_count_completed_frames.xl)（窗口）
5. [移动摄像机并还原一个世界坐标](05_round_trip_a_camera_coordinate.xl)

用三段固定时间预测匀速物体的位置。接上帧循环后，可读取 `xge.getDelta()` 与 `xge.frameStatsGet()`。练习只比较已经完成的帧数和帧间隔的符号，输出在不同运行环境中都可核对。 [Godot 帧间隔教学](https://docs.godotengine.org/en/stable/tutorials/scripting/idle_and_physics_processing.html)

## 会影响后续绘制的状态

1. [读取并恢复像素视口](15_choose_the_size_of_a_viewport.xl)（窗口）
2. [把绘制限制在目标的一列](06_clip_drawing_to_one_column.xl)（窗口）
3. [比较透明度混合与相加混合](07_compare_alpha_and_add_blending.xl)（窗口）
4. [保存并恢复深度测试开关](14_save_and_restore_depth_testing.xl)

视口指定渲染映射使用的像素区域。裁剪限制允许改写的像素。先读回视口，再把裁剪从左列改到右列，核对背景在哪一列保留。混合课对相同背景绘制同一种半透明颜色，比较红、蓝通道。深度课练习状态的设置与恢复。 [Khronos 裁剪说明](https://wikis.khronos.org/opengl/Scissor_Test)

## 从点和线条到曲边

1. [放置一个点和一条线段](08_place_a_point_and_draw_a_line.xl)（窗口）
2. [填充矩形并只画三角形的轮廓](09_fill_a_rectangle_and_outline_a_triangle.xl)（窗口）
3. [用两个半径把圆拉成椭圆](10_change_a_circle_into_an_ellipse.xl)（窗口）
4. [把弧的端点接到圆心或用弦相连](11_close_an_arc_with_radii_or_a_chord.xl)（窗口）
5. [比较胶囊的端帽与圆角矩形](12_leave_room_for_rounded_caps.xl)（窗口）
6. [独立指定矩形四个角的半径](13_round_one_corner_at_a_time.xl)（窗口）

每课从一小块离屏目标读回几个像素。RGBA 每像素四字节，`000000ff` 是不透明的黑色背景。优先选择图形深处或离边界有一段距离的采样点，这样可比较形状覆盖，边缘抗锯齿的取整由图形后端决定。需要改造窗口或绘制目标时，从同目录的 [target_fixture.xl](target_fixture.xl) 学习资源的创建和清理顺序。

[回到 Windows 原版教程的章节对照](legacy-windows.md)
