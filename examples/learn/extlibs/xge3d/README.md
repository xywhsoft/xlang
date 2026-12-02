# XGE3D 3.0.0

[返回扩展库路线](../README.md#图形与界面)

课程使用 Windows 或 Linux 发行目录中启用三维功能的 `xge3d` 3.0.0。粒子三课需要该包的粒子功能。所有练习在 CPU 上运行，使用源码自身创建的坐标、几何和颜色。每节开头有命令与练习。从仓库根目录运行时，用当前平台的 `release/win_x64/xl.exe` 或 `release/linux_x64/xl` 代替命令中的 `xl`。

## 坐标和查询

1. [把位移写入三维变换矩阵](01_translation_matrix.xl)
2. [从正交投影矩阵读出缩放](02_orthographic_scale.xl)
3. [在大世界坐标中保留微小偏移](03_preserve_small_world_offset.xl)
4. [从屏幕中心得到相机射线](04_trace_ray_from_screen_center.xl)
5. [移动父节点，观察子节点世界坐标](05_move_a_scene_parent.xl)
6. [在最大距离内查询射线命中](06_limit_ray_distance.xl)
7. [从场景碰撞查询取出最近节点](07_pick_nearest_scene_collider.xl)

## 粒子和公告板

1. [读取容量不足时的计数](08_count_particles_dropped_at_capacity.xl)
2. [暂停自动补发，等待粒子到期](09_drain_particles_without_replenishing.xl)
3. [关闭粒子模拟后读取公告板几何](10_read_geometry_from_a_billboard_snapshot.xl)
4. [关闭原引用后使用共享的公告板批次](21_share_billboard_batch.xl)

## 网格与材质

1. [从三个顶点得到包围盒](11_measure_mesh_bounds.xl)
2. [按网格索引顺序读取顶点](12_read_triangle_indices.xl)
3. [在更新网格后读取旧快照](13_keep_mesh_vertex_snapshot.xl)
4. [设置并读回材质粗糙度](14_set_material_roughness.xl)
5. [对照材质快照和更新后的参数](15_retain_material_settings.xl)
6. [关闭材质后从快照取出底色纹理](16_retain_base_color_texture.xl)
7. [比较关节移动前后的两份蒙皮矩阵快照](23_capture_skin_joint_translation.xl)

## 场景节点与预算

1. [在节点中保存应用数据](17_store_node_user_data.xl)
2. [克隆节点时选择是否带上应用数据](18_clone_node_user_data.xl)
3. [写入和清除节点的投影标志](19_set_node_shadow_flags.xl)
4. [用每步节点上限分批删除子树](20_retire_subtree_with_node_budget.xl)
5. [从另一个引用读回共享的解码配额](22_read_shared_decode_budget.xl)

[原版脚本与课程对照](legacy-topics.md)
