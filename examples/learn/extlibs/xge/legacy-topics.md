# XGE 原版范例对照

[返回扩展库路线](../README.md#图形与界面)

左列从 Windows 或 Linux 发行目录中的 `examples/xge/` 开始。逐课练习使用同版 XGE 3.0.0。桌面和隐藏上下文课程的运行条件见[渲染路线](../README.md#桌面绘制与离屏目标)。

Windows 发行目录的 `examples/xge/tutorial/` 有单独的 [30 章逐章对照](drawing/legacy-windows.md)。

两平台的 `examples/xge/games/` 和 Windows 的 `examples/games/` 共用一份[游戏逐课对照](game-mechanics/legacy-topics.md)。

## 几何

| 原版脚本 | 逐课入口 | 深入练习 |
| --- | --- | --- |
| `headless_shape.xl` | [创建路径](01_create_shape.xl)、[复制形状](02_clone_shape.xl) | 原版在同一程序中断言原形状与副本的 ID 各自保留。 |
| `shape_matrix.xl` | [先缩放再平移](06_scale_then_translate.xl) | 观察原版用容差验证二维逆变换的结果。 |
| `shape_svg_path.xl` | [导出并重新导入路径](07_round_trip_svg_path.xl) | 原版将二次贝塞尔路径嵌进 SVG 文档，再读取它的边界。 |
| `shape_bounds.xl` | [读取矩形原点和尺寸](08_measure_rectangle_bounds.xl)、[比较边界框和三角形的命中](09_test_a_point_inside_a_triangle.xl) | 原版用 `getOBB` 读取定向包围盒的四个顶点。 |
| `shape_references.xl` | [关闭场景后读取命中结果](10_keep_hit_after_closing_scene.xl)、[按父场景坐标查询](11_pick_using_scene_coordinates.xl) | 原版还通过 `share` 保留场景的另一份引用。 |
| `shape_traversal.xl` | [访问嵌套场景里的形状](12_visit_shapes_in_nested_scenes.xl) | 原版从只有一个形状的场景开始，展示如何释放回调取得的形状引用。 |
| `shape_snapshots.xl` | [读取路径顶点](13_read_path_points_from_snapshot.xl)、[在编辑后读取旧虚线样式](14_read_dash_snapshot_after_edit.xl) | 原版还捕获渐变色标，并在快照关闭后使用其保留的序列。 |
| `headless_batches.xl` | [数出矩形批次生成的三角形](21_count_prepared_rectangles_as_triangles.xl) | 原版从只放入一个矩形的批次开始。 |

## 形状陈列与合成

Windows 发行目录还有七个形状陈列原版。 [Windows 形状陈列对照](shape-compositing/legacy-windows.md)

| 发行原版 | 逐课入口 | 原版行为 |
| --- | --- | --- |
| `shape_mask.xl` | [用圆形遮罩合成图层](shape-compositing/16_composite_a_layer_through_a_circular_mask.xl) | 两平台原版均通过圆形 Alpha 遮罩绘制橙色层。 |

## SVG 文档

| 原版脚本 | 逐课入口 | 深入练习 |
| --- | --- | --- |
| `svg_documents.xl` | [比较画布与内容尺寸](15_compare_svg_canvas_and_content.xl)、[改变副本画布](16_resize_an_svg_copy.xl) | 原版从发行目录的 `data/vector.svg` 加载文档，进一步练习关闭缓存和共享文档。 |
| `svg_paint.xl` | [按名称移动单个元素](17_move_one_named_svg_element.xl) | 原版还通过回调访问图形节点并打印类型。 |

## 图像

| 原版脚本 | 逐课入口 | 深入练习 |
| --- | --- | --- |
| `encode_image_png.xl` | [从内存中的 PNG 读取尺寸](18_read_png_dimensions_in_memory.xl) | 原版还打印编码后的字节数。 |
| `image_io.xl` | [在内存中读取 PNG 尺寸](18_read_png_dimensions_in_memory.xl)、[解码后取得像素副本](19_keep_decoded_pixels_after_close.xl) | 原版将 PNG 写到当前目录后读回，请从可写目录运行。 |
| `image_pixels.xl` | [关闭图像后读取像素副本](19_keep_decoded_pixels_after_close.xl) | 原版还演示回调内的像素视图和可复用的缓冲区。 |
| `image_alpha.xl` | [预乘半透明像素的颜色分量](20_premultiply_pixel_channels.xl) | 原版还检查图像的预乘标志。 |
| `async_image.xl` | [查看就绪状态](image-loading/01_observe_a_ready_image_request.xl)、[登记回调](image-loading/02_register_completion_before_start.xl)、[轮询文件](image-loading/03_poll_an_image_file_with_a_bound.xl) | 原版通过内存资源提供一个 TGA 像素，并打印回调和图像尺寸。 |

## 帧、纹理与渲染

| 原版脚本 | 逐课入口 | 深入练习 |
| --- | --- | --- |
| `headless_frame.xl` | [手动派发帧回调](22_dispatch_two_frames_by_hand.xl)、[替换回调](23_replace_a_frame_callback.xl) | 原版让回调直接返回计数值，并断言派发取得该值。 |
| `window_title.xl` | [比较原窗口标题与修改后的标题](24_keep_a_title_snapshot.xl) | 原版还断言两次读取的标题内容。 |
| `backend_capabilities.xl` | [读取后端和 EGL 能力](25_query_render_backend_capabilities.xl) | 原版还打印默认平台回调标志和各类 EGL 表面的编译支持。 |
| `texture_pixels.xl` | [更新指定位置的像素](26_replace_one_texture_pixel.xl) | 原版对比整行 RGBA 字节。 |
| `share_texture.xl` | [用共享引用读取像素](27_keep_a_shared_texture.xl) | 原版从两份纹理引用演示资源所有权。 |
| `gui_shapes.xl` | [画一帧就退出](29_draw_one_desktop_frame.xl)、[向目标画一块矩形](31_draw_into_one_target_pixel.xl) | 原版持续绘制矩形和圆，需要手动关闭窗口。 |
| `offscreen_pass.xl` | [逐像素读回清除色](30_read_clear_color_from_a_target.xl)、[只改变一格像素](31_draw_into_one_target_pixel.xl) | 原版在离屏 Pass 内同时读取宿主窗口的帧缓冲尺寸。 |
| `offscreen_context.xl` | [隐藏上下文绘制](28_clear_without_a_visible_window.xl)（Windows）、[通过桌面后端读回离屏目标](30_read_clear_color_from_a_target.xl) | 原版在 Windows 使用隐藏 OpenGL 窗口，在 Linux 需要编译启用 EGL 的包。 |
| `egl_context.xl` | [先核对包中编译的 EGL 能力](25_query_render_backend_capabilities.xl) | 原版需要具备 EGL 能力的包和系统驱动。当前两套发行包运行时给出缺少 EGL 的提示。 |
| `textured_quad.xl` | [把小纹理画进离屏目标](32_draw_a_texture_into_a_target.xl) | 原版为三角形带传入四个顶点，可以分别修改每点的坐标与纹理坐标。 |
| `async_texture.xl` | [查看上传前的纹理](image-loading/06_inspect_a_texture_before_gpu_upload.xl)、[在帧中上传](image-loading/07_flush_a_queued_texture_in_a_frame.xl)、[读回绘制的像素](image-loading/08_read_an_uploaded_pixel_from_a_target.xl) | 原版在一个桌面帧中刷新并绘制纹理。 |
| `nine_patch.xl` | [比较拉伸与平铺](image-loading/09_compare_stretching_and_tiling_a_panel.xl) | 原版并排绘制两块面板，在有限帧数后自动退出。 |
| `shader_preamble.xl` | [按顺序拼接 UV 辅助函数](image-loading/10_place_uv_helpers_after_the_shader_version.xl) | 原版打印完整的片元着色器源码。 |
| `zeroed_gpu_buffer.xl` | [核对索引缓冲区的字节范围](image-loading/11_bound_an_update_to_the_size_of_an_index_buffer.xl) | 原版以字节容量创建缓冲区，再写入三个 16 位索引。 |

## 输入、场景与宿主

| 原版脚本 | 逐课入口 | 深入练习 |
| --- | --- | --- |
| `input_events.xl` | [读取按键队列](33_read_key_events_in_order.xl)、[按需扩大文本缓冲区](34_retry_an_ime_read_with_more_space.xl) | 原版在同一个队列中读取组合文本和键盘事件。 |
| `read_utf8.xl` | [按 UTF-8 字节偏移读取码点](35_step_through_utf8_byte_offsets.xl) | 原版还读取含零字节和四字节码点的字符串。 |
| `input_actions.xl` | [追踪动作的按下、持续和释放](36_track_action_press_hold_release.xl)、[设置动作死区](37_ignore_small_analog_motion.xl) | 原版从一次采样和一个动作的当前值开始。 |
| `touch_value.xl` | [复制触点记录](38_copy_a_touch_record.xl) | 原版还断言原触点在副本移动后仍保留旧坐标。 |
| `miniprogram_touch.xl` | [把宿主坐标换算为像素](39_scale_host_touch_coordinates.xl)、[按 ID 跟踪触点](40_follow_a_touch_by_id.xl) | 原版一次提交两个触点，并查找其中一个。 |
| `drag_event.xl` | [检查媒体类型](41_accept_dragged_plain_text.xl)、[核对源允许的操作](42_honor_allowed_drag_effects.xl) | 原版注册文本处理回调，模拟一次拖动进入。 |
| `gamepad_state.xl` | [设置和读取模拟手柄状态](43_read_simulated_gamepad_state.xl) | 原版逐项断言连接状态、按钮和轴。 |
| `scene_stack.xl` | [通过菜单压栈体验暂停和继续](44_pause_a_scene_while_menu_is_open.xl) | 原版还手动处理一帧，并观察栈顶菜单的绘制回调。 |
| `error_callback.xl` | [回调结束后读取诊断文本](45_keep_an_error_message_after_callback.xl) | 原版捕获一次诊断并检查独立保存的消息。 |
| `resource_provider.xl` | [从内存资源读回原始字节](46_read_bytes_from_a_resource_provider.xl) | 原版查询一个资源 URI，并将资源正文解码成文本。 |
| `miniprogram_bridge.xl` | [转发帧请求](47_request_a_frame_from_a_host.xl)、[改变宿主画布的像素尺寸](48_resize_a_host_canvas.xl) | 原版还把资源读取和音频命令交给宿主回调。 |

## 输入法文本客户端

| 原版脚本 | 逐课入口 | 原版行为 |
| --- | --- | --- |
| `ime_text_client.xl` | [按字节读取选区](ime-text-input/02_read_utf8_selection_offsets_and_display_attributes.xl)、[向 Windows TSF 提供选区](ime-text-input/10_provide_a_selection_to_a_native_text_client.xl)、[为全文的一段提交带版本的窗口](ime-text-input/11_provide_a_document_window_with_a_revision.xl)、[Linux 能力探测](ime-text-input/14_handle_an_unavailable_native_text_client_on_linux.xl) | Windows 原版在自己的窗口为 TSF 注册所选文本。Linux 原版输出 Windows TSF 的运行条件。 |

## 粒子

| 原版脚本 | 逐课入口 | 深入练习 |
| --- | --- | --- |
| `particle_curves.xl` | [比较插值](49_sample_linear_and_step_curves.xl)、[为空曲线提供默认值](50_fall_back_when_a_curve_is_empty.xl)、[采样颜色梯度](51_sample_the_middle_of_a_gradient.xl) | 原版还把曲线写入发射器的大小参数。 |
| `particle_definition.xl` | [保存发射器参数](52_keep_emitter_values_in_a_definition.xl)、[往返 JSON](53_round_trip_emission_settings_as_json.xl)、[读取解析诊断](54_capture_invalid_definition_diagnostics.xl) | 原版还演示保留独立共享引用。 |
| `particle_world.xl` | [容量上限](55_bound_a_manual_particle_burst.xl)、[固定步](56_accumulate_time_to_a_fixed_step.xl)、[暂停和恢复](57_pause_particle_age_and_resume.xl)、[读取到期事件](58_poll_birth_and_expiry_events.xl)、[计算接触点](59_find_where_a_particle_crosses_a_plane.xl)、[接入碰撞回调](60_remove_a_particle_on_collision.xl)、[运行两个效果实例](62_play_two_effects_from_one_definition.xl) | 原版将固定步、碰撞查询和移除粒子放在一次完整模拟中。 |
| `particle_renderer.xl` | [绘制单颗粒子并读回像素](61_read_back_a_rendered_particle.xl) | 原版在桌面窗口播放一批带随机颜色和方向的粒子，结束后退出。 |

## 数据对象与剪贴板

| 原版脚本 | 逐课入口 | 深入练习 |
| --- | --- | --- |
| `clipboard_text.xl` | [读取 UTF-8 字节](clipboard/01_read_back_utf8_from_a_data_object.xl)、[写入固定文本再读回](clipboard/08_copy_fixed_text_and_read_it_back.xl) | 原版等待 Enter 后读取剪贴板。 |
| `clipboard_formats.xl` | [区分同一内容的两种表示](clipboard/02_choose_between_plain_text_and_html.xl)、[从剪贴板选择格式](clipboard/09_read_a_chosen_clipboard_representation.xl)、[发布数据对象](clipboard/10_publish_a_data_object_on_the_clipboard.xl) | 原版等待 Enter 后发布纯文本和 HTML，再读回 HTML。 |

涉及系统剪贴板的课程使用 Linux 的私有 X11 显示验收。两平台的数据对象课在内存中运行。 [课程入口](clipboard/README.md)

## 音频

| 原版脚本 | 逐课入口 | 深入练习 |
| --- | --- | --- |
| `audio_clip.xl` | [在内存中解码 WAV](03_decode_pcm_wave_in_memory.xl)、[写出文件再读回](04_write_and_read_pcm_wave.xl)、[限制解码大小](05_limit_decoded_audio_size.xl) | 原版读取随发行目录提供的 `data/tone.wav` 并计算峰值，还展示样本视图的生命周期。 |
| `audio_playback.xl` | [启动与关闭引擎](audio/04_start_and_stop_the_audio_engine.xl)、[核对播放状态](audio/05_pause_resume_and_stop_a_looped_sound.xl)、[设置音量](audio/06_read_group_volume_separately_from_master_volume.xl)、[打开 WAV 流](audio/09_stream_a_wave_until_playback_is_stopped.xl) | 原版使用同一个音频组依次播放音效、音乐和音频流。 |
| `audio_fallback.xl` | [缺少音效时播放回退资源](audio/08_play_a_fallback_when_an_optional_sound_is_missing.xl) | 原版还会直接从回退设置创建一个独立音效。 |
| `sound_loading.xl` | [回调就绪后接管音效](audio/07_take_a_sound_before_closing_its_load_request.xl) | 原版取出声音后共享句柄，关闭原句柄，再用共享句柄播放。 |

原版播放课需要桌面图形后端和可用的音频输出。发行样本位于 `examples/xge/data/tone.wav`，播放接口从运行时目录解析原版脚本中的 `data/tone.wav`。新课生成自己的样本并用绝对路径加载。 [XGE 音频课程](audio/README.md)

## 字体与文字成形

| 原版脚本 | 逐课入口 | 深入练习 |
| --- | --- | --- |
| `font_loading.xl` | [观察完成回调](fonts/08_observe_a_font_load_callback.xl) | 原版接管字体并关闭加载请求，随后用独立字体句柄读尺寸与前进量。 |
| `font_faces.xl` | [从字体族选择字体面](fonts/03_resolve_a_face_from_a_family.xl)、[保留共享引用](fonts/04_keep_a_shared_font_reference.xl) | 原版串起字体面、字体族与共享字体实例的生命周期。 |
| `font_xrf_memory.xl` | [在内存读回 XRF](fonts/07_restore_a_baked_font_from_memory.xl) | 原版输出编码长度和恢复后的字形前进量。 |
| `glyph_outline.xl` | [关闭字体后测量轮廓](fonts/05_keep_an_outline_after_closing_a_font.xl)、[读取字形位图](fonts/06_inspect_a_rasterized_glyph.xl) | 原版把轮廓放进形状并读取宽高。 |
| `shaped_text.xl` | [计算连字字形数](fonts/09_count_glyphs_after_shaping_a_ligature.xl)、[读内部光标](fonts/10_read_carets_inside_a_ligature.xl)、[读保留的簇记录](fonts/11_read_a_retained_glyph_cluster.xl) | 原版关闭成形句柄后，依次检查保留的两组原生序列。 |
| `system_font.xl` | [请求系统等宽字体](fonts/14_load_a_system_monospace_font.xl) | 运行环境需要能解析等宽字体，输出不依赖固定字体名称。 |
| `emoji_pack.xl` | [匹配最长前缀](fonts/12_find_the_longest_emoji_prefix.xl)、[把自定义 Emoji 纳入成形](fonts/13_shape_text_with_a_custom_emoji.xl) | 原版最后在窗口中绘制文本。短课用成形记录检查资源 ID。 |
