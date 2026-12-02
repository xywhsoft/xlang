# XGE3D 原版范例对照

[返回 XGE3D 课程](README.md)

左列从 Windows 或 Linux 发行目录中的 `examples/xge3d/` 开始。各课使用启用三维功能的 XGE3D 3.0.0。坐标、模型和动画课使用固定 CPU 数据，渲染与模型回收课需要桌面 OpenGL。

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
| `billboard_batch.xl` | [共享公告板批次](21_share_billboard_batch.xl)、[按公告板选择纹理](48_use_per_billboard_textures.xl) | 原版在窗口中以三角形统计核对整个批次。 |
| `decode_budget.xl` | [读取共享解码配额](22_read_shared_decode_budget.xl) | 原版在关闭初始引用后更新配额。 |
| `skin_palette.xl` | [比较关节移动前后的矩阵](23_capture_skin_joint_translation.xl) | 原版创建窗口，并在关闭场景后读取矩阵序列。 |
| `model.xl` | [读取本地模型](24_read_a_local_model.xl)、[从字节加载](25_load_model_from_bytes.xl)、[查询选中的实例节点](26_look_up_a_selected_model_node.xl) | 原版使用解码配额加载模型并在窗口绘制。 |
| `model_cache.xl` | [验证路径缓存命中](27_reuse_a_cached_model_path.xl)、[关闭缓存后使用模型](28_keep_model_after_closing_cache.xl) | 原版在同一程序验证规范化路径和存续引用。 |
| `model_instance.xl` | [分步构建并发布实例](29_publish_a_stepped_model_instance.xl) | 原版在帧回调中分步推进。 |
| `scene_load.xl` | [从列数据创建父子节点](30_build_scene_from_node_columns.xl)、[解析模型别名](31_resolve_a_scene_model_alias.xl) | 原版给列数据配置模型解析回调。 |
| `model_async.xl` | [取出异步加载的节点模型](32_take_an_async_node_model.xl) | 原版还在窗口中推进带网格模型的 GPU 上传。 |
| `animation.xl` | [读取剪辑信息](33_read_clip_duration_and_tracks.xl)、[核对半秒关节平移](34_sample_a_playing_clip.xl)、[比较两种播放方式](35_compare_clip_loop_and_stop.xl) | 原版把单独文件的动作绑定到另一份骨架。 |
| `terrain.xl` | [插值并缩放地形高度](36_sample_scaled_terrain_height.xl) | 原版还返回采样点的法线。 |
| `model_retirement.xl` | [按预算回收模型](37_retire_model_with_an_operation_budget.xl) | 原版每帧推进一次回收。 |
| `offscreen.xl` | [运行一帧](38_draw_an_empty_3d_frame.xl)、[读回 RGBA](39_read_rgba_from_a_3d_target.xl)、[调整目标尺寸](40_resize_a_3d_target.xl)、[把颜色附件用作纹理](41_sample_a_render_target_as_a_texture.xl) | 原版将离屏颜色附件直接用于窗口里的公告板。 |
| `billboards.xl` | [替换公告板提交](42_replace_a_billboard_submission.xl)、[直接提交粒子](43_draw_particles_as_billboards.xl) | 原版将模拟更新和一次粒子绘制放在一起。 |
| `debug_draw.xl` | [验证调试线](44_draw_a_debug_line.xl)、[清空调试命令](45_clear_queued_debug_lines.xl) | 原版也读取渲染器的 CPU 耗时。 |
| `environment.xl` | [比较清屏和天空像素](46_use_an_environment_as_the_sky.xl)、[辨认立方体的面顺序](47_look_toward_two_cubemap_faces.xl) | 原版用六个同色面组成天空立方体。 |
