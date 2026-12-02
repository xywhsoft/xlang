# XGE3D 原版范例对照

[返回图形与界面路线](../README.md#图形与界面)

左列从 Windows 或 Linux 发行目录中的 `examples/xge3d/` 开始。各课使用启用三维功能的 XGE3D 3.0.0，在 CPU 上核对坐标、查询和模拟结果。

| 原版脚本 | 逐课入口 | 深入练习 |
| --- | --- | --- |
| `camera_values.xl` | [写入平移](01_translation_matrix.xl)、[读取正交投影的缩放](02_orthographic_scale.xl)、[计算中心射线](04_trace_ray_from_screen_center.xl) | 原版把模型变换、两种投影和相机射线放在一起。 |
| `screen_ray.xl` | [保留大世界坐标中的偏移](03_preserve_small_world_offset.xl)、[从屏幕中心构造射线](04_trace_ray_from_screen_center.xl) | 原版在同一程序中核对局部偏移与射线方向。 |
| `look_at.xl` | [读取相对坐标](03_preserve_small_world_offset.xl)、[设置相机朝向](04_trace_ray_from_screen_center.xl) | 原版使用 `viewLookAtGlobal`，同时给出浮动原点、相机和目标的位置。 |
| `scene_hierarchy.xl` | [移动父节点](05_move_a_scene_parent.xl) | 原版还按名称查找子节点，并用共享句柄继续访问场景。 |
| `ray_queries.xl` | [按距离限制球体命中](06_limit_ray_distance.xl) | 原版还查询包围盒和三角形。 |
| `collision.xl` | [找出射线沿途最近的碰撞体](07_pick_nearest_scene_collider.xl) | 原版把射线换成移动中的球体，求首次碰撞的移动距离。 |
| `particles.xl` | [读取容量与丢弃计数](08_count_particles_dropped_at_capacity.xl)、[暂停自动补发](09_drain_particles_without_replenishing.xl)、[读回公告板快照](10_read_geometry_from_a_billboard_snapshot.xl) | 原版将容量溢出与自然到期放进同一程序。 |
