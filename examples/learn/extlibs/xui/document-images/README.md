# XUI 文档图片

先用一个内存像素认识表面，再解码本地 PNG，观察同一资源名下的登记记录和表面引用。后半组用真实解码器练习等待、取消和读取异步结果。

需要 XUI 3.0.0（ABI 2）。从仓库或对应平台发布目录的根目录运行源码顶部的命令。课例在无窗口的 XUI 上下文中执行，输出尺寸、像素或状态。 [启动命令](../../../README.md#开始运行)

## 像素、解码和 Markdown 资源

资源名是上下文登记表的键。Markdown 图片节点保存这个名字，视图可以用它查找图片。

1. [创建一个 RGBA 像素并读回四个通道](01_round_trip_one_pixel_in_memory.xl)
2. [从 PNG 字节建立一个有名称的表面资源](02_decode_png_bytes_into_a_surface_resource.xl)
3. [加载本地图片，再通过名称查询登记表](03_look_up_a_document_image_loaded_from_disk.xl)
4. [从 Markdown 图片节点读取资源名并在上下文中查询](04_resolve_a_markdown_image_name_in_the_context.xl)

## 表面引用与加载上限

登记条目和表面有各自的生命周期。同名替换会更新登记代数，已取得的表面仍可读取。

1. [登记同名新图片时保留原来的表面引用](05_keep_the_old_surface_when_a_resource_is_replaced.xl)
2. [观察临时保留如何改变资源引用计数](06_observe_a_scoped_resource_reservation.xl)
3. [把表面交给图片控件再关闭调用方引用](07_give_an_image_widget_its_own_surface_reference.xl)
4. [按像素数量检查图片加载上限](08_enforce_a_pixel_limit_before_registering_an_image.xl)

## 异步请求

后台线程解码。所属上下文的线程轮询到完成状态时，结果才可以发布到登记表。

1. [轮询异步图片并读取发布的表面](09_publish_an_async_file_decode_and_take_its_surface.xl)
2. [发布前取消图片请求并检查登记表](10_cancel_an_async_image_before_publication.xl)
3. [资源名被重用后从旧请求查询结果](11_look_up_an_async_result_after_the_name_is_reused.xl)
4. [区分异步解码失败与已登记的结果](12_recognize_an_async_png_decode_failure.xl)

各课共用 `image_fixture.xl` 创建并关闭上下文，异步课程也用它在上下文所属线程等待结果。配套 `badge.png` 只有 2 × 3 像素。 [图片来源](ASSET-NOTICE.md)

[原版 XUI 图片范例](../legacy-topics.md#文档图片与资源) · [Windows 图片图册对照](../control-states/legacy-windows-gallery.md#文档图片)
