# XGE 游戏循环、碰撞与网格

先观察每帧的更新和绘制，再用可重复的输入练习时间累积、碰撞检测和响应。网格部分从坐标换算开始，走到连通区、占用检查与空格选择。最后把固定步进和绘制接到同一个 XGE 窗口。

需要发行版的 xlang 0.6.2。第 01、22 课需要 XGE 3.0.0（ABI 2）及桌面图形后端，绘制数帧后自动关闭窗口。第 02 课在 XGE 手动模式下提交输入事件，无需键盘或桌面。第 03、07、08、13 课使用 XGE 的坐标与几何类型，无需窗口。所有练习均使用内置数据，无需素材文件。

从发行根目录运行固定步进课。Windows 使用 `xl.exe`，Linux 使用 `xl`。预期依次输出 `0 6`、`3 3`、`1 0`，每行分别是执行的步数和保留的毫秒数。

```powershell
./xl.exe run examples/learn/extlibs/xge/game-mechanics/04_carry_time_into_the_next_fixed_step.xl
```

```sh
./xl run examples/learn/extlibs/xge/game-mechanics/04_carry_time_into_the_next_fixed_step.xl
```

## 帧循环与时间

| 课程 | 观察点 |
| --- | --- |
| [在每帧先更新状态再绘制](01_separate_update_from_drawing.xl) | 记录送去绘制的位置，结束指定帧数后退出。 |
| [按下时触发一次，按住时持续更新](02_separate_a_key_press_from_a_held_key.xl) | 两条按下事件只建立一次按住状态，松开事件结束该状态。 |
| [把每秒速度乘以这一帧的秒数](03_multiply_velocity_by_elapsed_time.xl) | 恒定速度下，比较同一秒拆成两帧和四帧的位置。 |
| [把不足一步的时间留给下一帧](04_carry_time_into_the_next_fixed_step.xl) | 一帧可以推进零次、一次或多次。 |
| [为长帧限制追赶步数](05_bound_catch_up_after_a_slow_frame.xl) | 记录舍弃的积压时间，保留不足一步的余量。 |
| [跨过视口边缘时保留越界位移](06_wrap_position_with_overshoot.xl) | 用取余处理负位置和跨过多个视口的位移。 |

实际帧间隔可从 `xge.getDelta()` 读取。时间课使用固定数据来复现余量、积压和不同帧间隔下的位置。模拟步与绘制帧的划分参考 Godot 的入门教程。 [Godot 帧处理与物理处理](https://docs.godotengine.org/en/stable/tutorials/scripting/idle_and_physics_processing.html)

## 碰撞与对象状态

| 课程 | 观察点 |
| --- | --- |
| [用轴对齐矩形区分相切与重叠](07_detect_rectangle_overlap.xl) | 两条坐标轴都必须存在正长度的交叠。 |
| [用圆心距离的平方判断到达范围](08_compare_squared_circle_distance.xl) | 比较平方距离与半径和的平方。 |
| [穿过墙面时修正位置和速度](09_reflect_only_when_crossing_a_wall.xl) | 单面反射后保留本步多走的距离。 |
| [由接触点偏移调整反弹方向](10_steer_a_rebound_using_contact_offset.xl) | 依据接触点相对反弹面中心的位置计算横向速度。 |
| [交换删除后重新检查当前位置](11_recheck_the_slot_after_swap_removal.xl) | 删掉不需要保序的对象后，检查换入的对象。 |
| [用模拟步编号限制持续动作的频率](12_rate_limit_a_held_action_with_ticks.xl) | 记录下一次可执行的步编号。 |

矩形和圆形检测借鉴 MonoGame 教程先检测、再处理响应的讲法。两节检测课都把刚好相切定义为无重叠。 [MonoGame 碰撞检测](https://docs.monogame.net/articles/tutorials/building_2d_games/12_collision_detection/index.html)

## 网格与状态组合

| 课程 | 观察点 |
| --- | --- |
| [把指针像素坐标映射到格子](13_map_a_pointer_to_a_grid_cell.xl) | 先减面板原点、核对半开边界，再做整数除法。 |
| [数出角落和中心格的有效邻居](14_count_valid_neighbors_at_board_edges.xl) | 把邻居限制在棋盘范围内并排除中心格。 |
| [用队列访问连通区并避免重复入队](15_visit_connected_cells_once.xl) | 入队时就标记已访问，保证同一个格子只入队一次。 |
| [压紧槽位并保持物品原有顺序](16_compact_slots_without_reordering.xl) | 分别移动读指针和写指针，再清空尾部。 |
| [摆放前逐格检查占用与边界](17_validate_a_footprint_before_placing_it.xl) | 将货件的局部偏移转换成棋盘坐标。 |
| [发走整行货件后保留未完成行](18_pack_rows_after_shipping_completed_ones.xl) | 自下而上压紧行，同时保留行内数据。 |
| [持续接触期间只触发一次计分](19_award_a_contact_once_until_it_clears.xl) | 用上一次重叠状态识别进入的瞬间。 |
| [从空格中按序选择生成位置](20_choose_a_free_cell_without_a_retry_loop.xl) | 满盘时返回明确结果，空格很少时也只扫描一次。 |
| [每个模拟步最多接受一次转向](21_apply_only_one_direction_change_per_tick.xl) | 拒绝立即掉头，只接受这一批输入的第一个有效转向。 |
| [组合固定步进与信号站的帧绘制](22_draw_a_signal_after_a_fixed_update.xl) | 每帧绘制全部固定更新后的状态，到站后换色。 |

[随包游戏与短课对照](legacy-topics.md)列出每个原版最适合回看的函数或行为。
