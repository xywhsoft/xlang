# XGE 原版游戏与短课对照

[返回游戏循环、碰撞与网格](README.md)

两平台发行目录的 `examples/xge/games/` 包含这组 `.xl` 文件。Windows 的 `examples/games/` 中还有相同的源码和素材。运行时可以先进入 `examples/xge/games/`，让原版从当前目录的 `assets/` 读取纹理与声音。九个程序都接受一个可选的正整数来限制绘制的帧数。例如，从游戏目录运行 `../../xl.exe run breakout.xl -- 3` 或 `../../xl run breakout.xl -- 3` 会绘制三帧后关闭窗口。

| 原版文件 | 对应短课 | 回看原版 |
| --- | --- | --- |
| `_game.xl` | [先更新后绘制](01_separate_update_from_drawing.xl)、[区分按下与按住](02_separate_a_key_press_from_a_held_key.xl) | 共用模块封装初始化、开始和结束绘制、退出以及输入和资源函数。从调用它的九个入口运行。 |
| `2048.xl` | [压紧槽位](16_compact_slots_without_reordering.xl)、[选择空格](20_choose_a_free_cell_without_a_retry_loop.xl) | `slideLine` 还会合并相邻值，`spawnTile` 在空格中选择位置。 |
| `asteroids.xl` | [按秒推进](03_multiply_velocity_by_elapsed_time.xl)、[越过视口](06_wrap_position_with_overshoot.xl)、[比较圆心距平方](08_compare_squared_circle_distance.xl) | `update` 用同一帧的秒数积分多个对象，`wrap` 为视口边缘加上余量，命中检查计算圆心距离。短课用等价的平方比较。 |
| `breakout.xl` | [区分相切与重叠](07_detect_rectangle_overlap.xl)、[墙面反射](09_reflect_only_when_crossing_a_wall.xl)、[接触偏移控制反弹](10_steer_a_rebound_using_contact_offset.xl) | 比较 `updateBall` 的墙面反射、`bouncePaddle` 的方向调整与 `hitBricks` 的边界处理。 |
| `flappy.xl` | [先更新后绘制](01_separate_update_from_drawing.xl)、[按秒推进](03_multiply_velocity_by_elapsed_time.xl)、[矩形检测](07_detect_rectangle_overlap.xl) | 对照 `on_frame` 的游戏更新顺序、`update` 的逐帧积分和 `hitPipe` 的障碍边界。 |
| `minesweeper.xl` | [像素换算格子](13_map_a_pointer_to_a_grid_cell.xl)、[边缘邻居](14_count_valid_neighbors_at_board_edges.xl)、[访问连通区](15_visit_connected_cells_once.xl) | 依次查看 `handleInput`、`computeCounts` 和 `reveal`。 |
| `pong.xl` | [按秒推进](03_multiply_velocity_by_elapsed_time.xl)、[接触偏移控制反弹](10_steer_a_rebound_using_contact_offset.xl) | `updateBall` 处理位移和接触，`bouncePaddle` 根据偏移改变速度方向。 |
| `shooter.xl` | [矩形检测](07_detect_rectangle_overlap.xl)、[交换删除](11_recheck_the_slot_after_swap_removal.xl)、[持续动作限频](12_rate_limit_a_held_action_with_ticks.xl) | 在 `update` 中观察对象的增删、剩余冷却时间和重叠检查。 |
| `snake.xl` | [固定步进的余量](04_carry_time_into_the_next_fixed_step.xl)、[选择空格](20_choose_a_free_cell_without_a_retry_loop.xl)、[每步只接受一次转向](21_apply_only_one_direction_change_per_tick.xl) | 比较 `on_frame` 的步进、`spawnFood` 的空格处理和 `handleInput` 的反向检查。 |
| `tetris.xl` | [检查摆放](17_validate_a_footprint_before_placing_it.xl)、[移除完成行](18_pack_rows_after_shipping_completed_ones.xl) | 先读 `canPlace` 的棋盘边界和占用判断，再读 `clearLines` 的行移位。 |
