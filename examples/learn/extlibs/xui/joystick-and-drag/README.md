# XUI 虚拟摇杆与外部拖放

用程序设置摇杆的两个轴，再加入方向通道、状态回调和实际指针事件。拖放从一个接收区开始，逐步加入格式筛选、动作协商、目标切换、载荷读取和会话结束。

## 运行条件

需要 xlang 0.6.2、XUI 3.0.0（ABI 2）和发行包自带的依赖。第 07、08 课需要 XGE 3.0.0（ABI 2）及离屏图形后端，Linux 可使用 X11 或 Xvfb。其余十四课可无窗口运行。请保留同目录的两个辅助源码。指针课用固定视口坐标注入输入，拖放课由程序模拟宿主发送的消息。源码头部列出预期输出和可修改的练习。

从对应的发行根目录运行第一课。它的两行输出都是 `true true`。

```powershell
./xl.exe run examples/learn/extlibs/xui/joystick-and-drag/01_read_programmatic_axes.xl
```

```sh
./xl run examples/learn/extlibs/xui/joystick-and-drag/01_read_programmatic_axes.xl
```

## 摇杆向量、输入通道与指针

| 课程 | 观察点 |
| --- | --- |
| [读取程序设置的摇杆向量](01_read_programmatic_axes.xl) | 比较轴值、输入来源和活动状态。 |
| [把对角线输入限制为单位长度](02_limit_diagonal_magnitude.xl) | 比较两个轴、幅度与方向角。 |
| [用死区过滤小幅输入](03_filter_small_motion_with_a_dead_zone.xl) | 比较同一死区下两种幅度的输出。 |
| [合成两个方向通道的推力](04_combine_opposing_direction_channels.xl) | 观察相反方向的通道如何叠加。 |
| [在变化回调中保存摇杆轴值](05_read_notified_axes_in_a_change_callback.xl) | 对比静默更新和通知更新，在回调内读出数值。 |
| [读取并清除保持按下的方向通道](06_clear_held_direction_channels.xl) | 查询单个通道的按下状态与推力，再清除全部方向通道。 |
| [在控件外继续追踪已捕获的指针](07_follow_a_captured_pointer_beyond_the_widget.xl) | 在控件中央按下，再移动到控件边界外。 |
| [松开指针后恢复仍按住的方向通道](08_return_to_held_channels_on_pointer_release.xl) | 观察输入来源在指针和通道之间切换。 |

## 外部拖放与载荷

| 课程 | 观察点 |
| --- | --- |
| [打开控件的外部拖放入口](09_enable_a_drop_target.xl) | 确认只有启用拖放的命中控件参与协商。 |
| [按载荷格式决定是否接收拖入](10_accept_only_a_known_payload_format.xl) | 读取事件的外部来源标记和载荷 MIME 类型。 |
| [在来源允许的动作中选择复制](11_choose_a_supported_drag_effect.xl) | 分别处理来源给出的动作集合和建议动作。 |
| [移动到目标内的另一区域时重新协商](12_renegotiate_while_hovering_over_a_target.xl) | 比较首次进入与后续移动返回的动作。 |
| [在两个相邻接收控件之间移动](13_transfer_negotiation_between_two_widgets.xl) | 记录离开旧目标和进入新目标的顺序。 |
| [只在放下时确认实际复制](14_commit_a_copy_only_at_drop_time.xl) | 比较预览动作、最终动作和会话状态。 |
| [从放下事件读出含零字节的载荷](15_copy_binary_drop_data_into_a_buffer.xl) | 在回调中按长度读入自有缓冲区，回调结束后再查看字节。 |
| [来源离开后清空当前拖放会话](16_clear_drag_state_when_the_source_leaves.xl) | 比较进入、离开与取消时的动作和活动标记。 |

`dragAccept` 在相应的目标事件回调中调用。`ENTER` 和 `OVER` 用于预览，`DROP` 用于确认。读取载荷所用的回调对象只在回调期间有效。课程 15 将实际读取的字节保存到应用缓冲区。

摇杆课程的向量与死区顺序参考 Godot 的输入向量文档，指针课按捕获、移动、释放组织。拖放课程将 MIME 类型、建议动作和接收控件的选择分开讲解。 [Godot 输入向量](https://docs.godotengine.org/en/stable/classes/class_input.html#class-input-method-get-vector) · [W3C 指针捕获](https://www.w3.org/TR/pointerevents3/#pointer-capture) · [Qt 拖放动作](https://doc.qt.io/qt-6/dnd.html#drag-and-drop-actions)

接着可以运行带窗口、实时显示轴值的摇杆原版，或运行模拟宿主复制请求的外部拖放原版。 [原版范例对照](../legacy-topics.md#虚拟摇杆与外部拖放) · [Windows 图册对照](../control-states/legacy-windows-gallery.md#虚拟摇杆)
