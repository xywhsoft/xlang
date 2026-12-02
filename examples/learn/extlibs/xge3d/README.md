# XGE3D 3.0.0

[返回扩展库路线](../README.md#图形与界面)

课程使用 Windows 或 Linux 发行目录中启用三维功能的 `xge3d` 3.0.0。粒子、异步加载与动画课需要发行包启用对应功能。每节开头有命令与练习。前六个章节在 CPU 上运行，模型回收课使用桌面 OpenGL，运行后自动关闭窗口。从仓库根目录运行时，用当前平台的 `release/win_x64/xl.exe` 或 `release/linux_x64/xl` 代替命令中的 `xl`。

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

## 模型加载与场景实例

带素材的课程从本目录读取配套 glTF。从仓库根目录进入课程目录后，可按以下方式运行第一课。

```powershell
Set-Location examples/learn/extlibs/xge3d
../../../../release/win_x64/xl.exe run 24_read_a_local_model.xl
```

```sh
cd examples/learn/extlibs/xge3d
../../../../release/linux_x64/xl run 24_read_a_local_model.xl
```

从发行目录进入课程目录时，编译器在四级父目录，路径用 `../../../../xl.exe` 或 `../../../../xl`。

1. [读取本地模型的节点和图元数量](24_read_a_local_model.xl)
2. [从字节加载内嵌缓冲区的模型](25_load_model_from_bytes.xl)
3. [通过模型的源下标寻找场景中的实例节点](26_look_up_a_selected_model_node.xl)
4. [查看两个等效路径的缓存命中](27_reuse_a_cached_model_path.xl)
5. [关闭缓存后使用已取得的模型](28_keep_model_after_closing_cache.xl)
6. [按节点预算推进实例构建，完成后发布](29_publish_a_stepped_model_instance.xl)
7. [从列数据创建父子节点](30_build_scene_from_node_columns.xl)
8. [把场景引用的模型别名解析为已加载的模型](31_resolve_a_scene_model_alias.xl)
9. [在异步请求就绪后取出节点模型](32_take_an_async_node_model.xl)

## 动画与地形

1. [读取剪辑时长和轨道数量](33_read_clip_duration_and_tracks.xl)
2. [播放半秒，核对关节平移](34_sample_a_playing_clip.xl)
3. [观察循环播放与停在末尾的差异](35_compare_clip_loop_and_stop.xl)
4. [在固定高度样本之间插值](36_sample_scaled_terrain_height.xl)

本目录的 `lesson-triangle.gltf` 含一个三角形和一个未选入场景的备用节点，`lesson-nodes.gltf` 只有两个节点，`lesson-motion.gltf` 含三角形、两个关节和一条一秒的平移轨道。网格和动画缓冲区内嵌在 glTF，运行时只需本目录的文件。

## 图形线程上的资源回收

[按操作预算分步回收模型](37_retire_model_with_an_operation_budget.xl) 使用桌面 OpenGL。课例先验证零操作预算会暂停回收，再完成回收并在一帧后关闭窗口。用验收工具运行这一课时，加入 `--with-graphics`。Linux 验收使用 Xvfb 和 Mesa 软件渲染。

[原版脚本与课程对照](legacy-topics.md)
