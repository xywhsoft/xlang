# XGE 图像、纹理与绘制

需要当前平台发布目录中的 XGE 3.0.0（ABI 2）和同版原生依赖。文件轮询课需要可写临时目录。最后三节绘制课需要[桌面图形后端](../../README.md#桌面绘制与离屏目标)，各开一帧窗口并自动退出。 [启动命令](../../../README.md#开始运行)

## 图像请求

1. [查看已经就绪的内存图像请求](01_observe_a_ready_image_request.xl)
2. [在开始前登记完成回调](02_register_completion_before_start.xl)
3. [限制文件请求的轮询次数](03_poll_an_image_file_with_a_bound.xl)
4. [找不到资源时重置请求](04_reset_after_a_missing_resource.xl)
5. [关闭请求后继续使用已经取走的图像](05_keep_the_image_after_closing_the_request.xl)

内存提供器可能在 `start` 返回前交出结果。文件请求可采用后台线程。轮询结束后用 `throwIfFailed` 检查失败，再用 `take` 接管图像。关闭图像请求后，已经取出的图像由调用方关闭。

## 准备纹理、着色器与缓冲区

1. [查看上传前的纹理和像素](06_inspect_a_texture_before_gpu_upload.xl)
2. [在版本声明后拼接 UV 辅助函数](10_place_uv_helpers_after_the_shader_version.xl)
3. [按字节更新指定容量的索引缓冲区](11_bound_an_update_to_the_size_of_an_index_buffer.xl)

上面的纹理课用 CPU 读取 RGBA。源码课组装着色器文本，缓冲区课验证以字节为单位的更新边界。

## 上传后验证绘制结果

1. [在帧回调中完成纹理上传](07_flush_a_queued_texture_in_a_frame.xl)
2. [把纹理画进离屏目标并读回一个像素](08_read_an_uploaded_pixel_from_a_target.xl)
3. [比较九宫格中间区域的拉伸与平铺](09_compare_stretching_and_tiling_a_panel.xl)

纹理请求的就绪状态表示可以接管纹理。渲染时可以查询 `storageInfo().bResident`，并在帧回调中刷新上传队列。最后一课固定边缘，通过两行像素比较拉伸与平铺。 [原版 XGE 范例对照](../legacy-topics.md#图像)
