# XGE3D 原版范例对照

[返回 XGE3D 课程](README.md)

左列从 Windows 或 Linux 发行目录中的 `examples/xge3d/` 开始。各课使用启用三维功能的 XGE3D 3.0.0，在 CPU 上核对坐标、查询、场景状态和模拟结果。

| 原版脚本 | 逐课入口 | 深入练习 |
| --- | --- | --- |
| `camera_values.xl` | [写入平移](01_translation_matrix.xl)、[读取正交投影的缩放](02_orthographic_scale.xl)、[计算中心射线](04_trace_ray_from_screen_center.xl) | 原版把模型变换、两种投影和相机射线放在一起。 |
| `screen_ray.xl` | [保留大世界坐标中的偏移](03_preserve_small_world_offset.xl)、[从屏幕中心构造射线](04_trace_ray_from_screen_center.xl) | 原版在同一程序中核对局部偏移与射线方向。 |
| `look_at.xl` | [读取相对坐标](03_preserve_small_world_offset.xl)、[设置相机朝向](04_trace_ray_from_screen_center.xl) | 原版使用 `viewLookAtGlobal`，同时给出浮动原点、相机和目标的位置。 |
| `scene_hierarchy.xl` | [移动父节点](05_move_a_scene_parent.xl) | 原版还按名称查找子节点，并用共享句柄继续访问场景。 |
| `ray_queries.xl` | [按距离限制球体命中](06_limit_ray_distance.xl) | 原版还查询包围盒和三角形。 |
| `collision.xl` | [找出射线沿途最近的碰撞体](07_pick_nearest_scene_collider.xl) | 原版把射线换成移动中的球体，求首次碰撞的移动距离。 |
| `particles.xl` | [读取容量与丢弃计数](08_count_particles_dropped_at_capacity.xl)、[暂停自动补发](09_drain_particles_without_replenishing.xl)、[读回公告板快照](10_read_geometry_from_a_billboard_snapshot.xl) | 原版将容量溢出与自然到期放进同一程序。 |
| `mesh.xl` | [读取三角形包围盒](11_measure_mesh_bounds.xl) | 原版还在窗口中绘制网格。 |
| `mesh_geometry.xl` | [读取索引顺序](12_read_triangle_indices.xl)、[读网格更新前的快照](13_keep_mesh_vertex_snapshot.xl) | 原版创建窗口，然后关闭引擎再遍历几何序列。 |
| `material.xl` | [写入粗糙度](14_set_material_roughness.xl) | 原版用四色纹理在窗口中绘制三角形。 |
| `material_snapshot.xl` | [保留材质设定](15_retain_material_settings.xl)、[取回底色纹理](16_retain_base_color_texture.xl) | 原版在同一程序中读回材质设定和纹理。 |
| `node_user_data.xl` | [保存节点应用数据](17_store_node_user_data.xl)、[选择是否克隆应用数据](18_clone_node_user_data.xl) | 原版还在关闭场景后使用取出的标签。 |
| `scene_controls.xl` | [设置投影标志](19_set_node_shadow_flags.xl)、[分步删除子树](20_retire_subtree_with_node_budget.xl) | 原版还配置灯光和节点颜色。 |
| `billboard_batch.xl` | [共享公告板批次](21_share_billboard_batch.xl) | 原版在窗口中用不同纹理渲染两张公告板。 |
| `decode_budget.xl` | [读取共享解码配额](22_read_shared_decode_budget.xl) | 原版在关闭初始引用后更新配额。 |
| `skin_palette.xl` | [比较关节移动前后的矩阵](23_capture_skin_joint_translation.xl) | 原版创建窗口，并在关闭场景后读取矩阵序列。 |
