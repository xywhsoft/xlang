# XUI 时间线

使用 Windows 或 Linux x64 的 xlang 0.6.2 和 XUI 3.0.0（ABI 2）。前九课无需窗口，保留发行目录的课程结构即可导入共用的上下文初始化代码。第 10 课另需 XGE 3.0.0（ABI 2）和桌面图形后端，程序绘制一帧到内存表面，读回像素后关闭窗口。 [启动命令](../../../README.md#开始运行)

## 帧、图层与区间

1. [区分总帧数、帧率与播放头](01_keep_the_playhead_separate_from_frame_count.xl)
1. [分别读取图层的可见和锁定状态](02_read_visibility_and_lock_for_one_layer.xl)
1. [清除关键帧并检查相邻空白关键帧](03_clear_a_keyframe_without_clearing_its_neighbor.xl)
1. [按区间编号修改范围与文字](04_edit_an_existing_span_by_id.xl)
1. [给区间附加元数据并读取副本](05_save_metadata_on_a_span_and_read_a_snapshot.xl)

帧标记用图层和帧号查找。区间有自己的编号，可用它更新同一条记录的范围和标签。给区间附加的字典可以读作快照。程序改动读取到的字典后，再读回区间原有的值。

## 选择、坐标与绘制

1. [选择含端点的帧范围，再取消其中一帧](06_select_a_range_and_remove_one_frame.xl)
1. [用同一个像素点核对滚动前后的命中](07_hit_a_span_after_scrolling_the_timeline.xl)
1. [缩放帧宽时核对上下限](08_limit_frame_width_when_zooming.xl)
1. [区分播放头变更请求与已完成的变更](09_allow_or_veto_a_playhead_change.xl)
1. [让一个区间自绘，其余区间继续用默认绘制](10_draw_one_span_with_a_custom_renderer.xl)

第 7 课的图层标题宽 40 像素，每帧宽 10 像素。测试点取在第一行中间的 `(81, 30)`。减去标题宽度后，横坐标 41 落在第 4 帧。视口向右滚动 60 像素后，同一点落在第 10 帧，命中第 8 到 12 帧的区间。

试把两次测试的纵坐标都改成 21。此时点在行顶端的留白里，帧号相同，区间却没有被命中。

第 9 课在变更请求回调中返回 0 来保留当前帧，只在变更生效时打印完成通知。

最后一课在自绘和默认绘制的区间内各取一个像素，用 RGBA 值核对颜色。窗口原版可以继续观察真实交互。 [Windows 与 Linux 原版对照](../legacy-topics.md) · [Qt Quick 时间线概念参考](https://doc.qt.io/qt-6/qtquicktimeline-overview.html)
