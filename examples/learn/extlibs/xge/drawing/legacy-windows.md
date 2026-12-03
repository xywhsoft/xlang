# Windows XGE 原版教程逐章对照

原版位于 Windows 发布目录的 `examples/xge/tutorial/`。各章可用 `./xl.exe run examples/xge/tutorial/ch01.xl -- 1` 的形式打开窗口并在一帧后退出。把命令中的 `ch01` 换成所需章节。从新课开始可以先预测输出，再回到原版看较大的布局和用法组合。 [从帧循环到二维图元](README.md)

| 原版脚本 | 可运行的课程入口 | 回看原版时可以核对 |
| --- | --- | --- |
| `ch01.xl` | [计数已经完成的帧](04_count_completed_frames.xl) | 源码、编译器、引擎和窗口是用形状绘制的工具链图。 |
| `ch02.xl` | [执行两帧回调](../22_dispatch_two_frames_by_hand.xl)、[计数已经完成的帧](04_count_completed_frames.xl) | 共用模块负责窗口初始化和退出。窗口示意图中的标题栏也是绘制内容。 |
| `ch03.xl` | [用弧度旋转一个点](01_rotate_a_point_in_radians.xl)、[用固定秒数推进位置](02_move_by_elapsed_seconds.xl) | 计算固定 45 度后的正方形顶点，然后重复显示这张静态图。 |
| `ch04.xl` | [手动派发帧回调](../22_dispatch_two_frames_by_hand.xl)、[向离屏目标的一像素绘制](../31_draw_into_one_target_pixel.xl) | 用窗口内的形状表示帧缓冲区及其放大结果。 |
| `ch05.xl` | [在宿主改变大小后查询画布](../48_resize_a_host_canvas.xl)、[比较圆与椭圆](10_change_a_circle_into_an_ellipse.xl) | 画面按 800 × 600 像素设计，原版使用固定圆心和 180 像素半径。 |
| `ch06.xl` | [按经过的秒数移动](02_move_by_elapsed_seconds.xl)、[查看实际帧数和帧间隔](04_count_completed_frames.xl) | 用固定位置画出物体运动的几个时刻。 |
| `ch07.xl` | [在错误回调结束后读回消息](../45_keep_an_error_message_after_callback.xl) | 调用 `logWrite`，同时绘制日志等级示意。短课练习诊断消息的另一条路径，即错误回调。 |
| `ch08.xl` | [在实际绘制后读取帧统计](04_count_completed_frames.xl) | 使用固定数据绘制性能面板。 |
| `ch09.xl` | [从当前包读出真实能力标志](03_read_platform_capability_flags.xl) | 开关状态来自源码中的常量。 |
| `ch10.xl` | [读取默认后端和编译能力](../25_query_render_backend_capabilities.xl) | 用图表示平台与渲染后端的分工。 |
| `ch11.xl` | [读回离屏清屏颜色](../30_read_clear_color_from_a_target.xl)、[预乘像素通道](../20_premultiply_pixel_channels.xl) | 色板用多种 RGB 和透明度叠放。 |
| `ch12.xl` | [读回透明度混合与相加混合的结果](07_compare_alpha_and_add_blending.xl) | 原版还演示乘法混合，观察应用模式切换前后的重叠区域。 |
| `ch13.xl` | [临时设置深度测试开关](14_save_and_restore_depth_testing.xl) | 画出的矩形按照绘制顺序覆盖。短课实测开关状态。 |
| `ch14.xl` | [移动摄像机并还原世界坐标](05_round_trip_a_camera_coordinate.xl) | 先平移并缩放相机，再恢复默认相机绘制视口边框。 |
| `ch15.xl` | [用三维透视摄像机求屏幕中心射线](../../xge3d/04_trace_ray_from_screen_center.xl) | 梯形和会聚线是二维绘制的透视示意。 |
| `ch16.xl` | [先缩放，再平移](../06_scale_then_translate.xl)、[按父场景坐标拾取](../11_pick_using_scene_coordinates.xl) | 原版绘制世界坐标、屏幕坐标和小地图示意。 |
| `ch17.xl` | [读取并恢复视口](15_choose_the_size_of_a_viewport.xl)、[裁剪一列像素](06_clip_drawing_to_one_column.xl) | 通过边框、分区及手动跳过列表项表现裁剪效果。 |
| `ch18.xl` | [显式请求宿主转发绘制](../47_request_a_frame_from_a_host.xl) | 工具界面在共用帧循环中重复绘制。短课观察宿主请求回调。 |
| `ch19.xl` | [等待工作线程并取回结果](../../../stdlib/15-concurrent/03_wait_for_thread.xl) | 原版绘制渲染线程协作图。短课可作线程同步预习。 |
| `ch20.xl` | [覆盖菜单时暂停原场景](../44_pause_a_scene_while_menu_is_open.xl) | 窗口内绘制场景栈示意。短课实际执行入栈与出栈。 |
| `ch21.xl` | [放置点与线段并采样](08_place_a_point_and_draw_a_line.xl) | 检查网格和不同宽度的线在画面中的变化。 |
| `ch22.xl` | [从矩形内部读像素](09_fill_a_rectangle_and_outline_a_triangle.xl)、[数矩形生成的三角形](../21_count_prepared_rectangles_as_triangles.xl) | 原版还用矩形的描边画网格。 |
| `ch23.xl` | [比较圆和椭圆的填充范围](10_change_a_circle_into_an_ellipse.xl) | 交替使用填充圆和圆形轮廓。 |
| `ch24.xl` | [比较弧、扇形和弓形](11_close_an_arc_with_radii_or_a_chord.xl) | 弧的起止角使用弧度。 |
| `ch25.xl` | [读回三角形的轮廓并切换到填充](09_fill_a_rectangle_and_outline_a_triangle.xl)、[测试三角形命中](../09_test_a_point_inside_a_triangle.xl) | 原版用三角形的三顶点组合锯齿和箭头。 |
| `ch26.xl` | [改变椭圆的横半径](10_change_a_circle_into_an_ellipse.xl) | 原版用两个半径、正弦和余弦画轨道与行星的位置。 |
| `ch27.xl` | [用像素判断扇形和弓形的内部](11_close_an_arc_with_radii_or_a_chord.xl) | 原版用填充扇形画饼图，用弓形画冷却遮罩。 |
| `ch28.xl` | [采样胶囊的端部和内部](12_leave_room_for_rounded_caps.xl) | 原版还用胶囊组合按钮、描边和进度条。 |
| `ch29.xl` | [在同一调用里填充并描边圆角矩形](12_leave_room_for_rounded_caps.xl) | 观察统一半径的大小如何影响卡片边角。 |
| `ch30.xl` | [分别设置各角的半径](13_round_one_corner_at_a_time.xl) | 原版使用 AUTO 与 SDF。短课用 MESH 读回独立圆角。 |
| `_tut.xl` | [在实际窗口中执行有限帧数](04_count_completed_frames.xl) | 这是各章导入的共用模块，负责画图辅助函数与帧计数，由 `chNN.xl` 运行。 |
