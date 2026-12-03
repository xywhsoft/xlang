# 用 GLAD 加载 OpenGL 上下文

使用 xlang 0.6.2 和 Windows x64 或 Linux x64 发行目录中的 `glad` 2.0.0（ABI 1）。需要可连接的桌面显示和 OpenGL 3.3 核心模式。短课在主线程创建隐藏的 GLFW 窗口，Linux 可以通过 Xvfb 与 Mesa 软件渲染运行。

已安装 Xvfb 和 Mesa 的 Linux 环境可以从发行目录执行以下命令，查看实际的 OpenGL 版本和渲染器。

```sh
LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a ./xl run examples/learn/extlibs/glad/01_open_an_opengl_core_context.xl -- --show
```

## 创建上下文并读取像素

1. [创建上下文并检查版本](01_open_an_opengl_core_context.xl)
2. [清除背景并读回一个像素](02_clear_and_read_one_pixel.xl)
3. [从打包的像素解出三个色彩通道](03_unpack_red_green_and_blue.xl)
4. [读回同一帧里的两个位置](04_read_two_positions_in_one_frame.xl)
5. [分别清除两个窗口的帧缓冲](05_keep_two_framebuffers_independent.xl)

第 1 课追加 `-- --show` 可看到实际版本及渲染器。版本的编码规则是主版本 × 10000 + 次版本。`pixel` 的坐标在帧缓冲中从左下角开始，结果是 `0xRRGGBB`。这些练习在交换缓冲前读取刚完成的像素。 [GLFW 上下文与缓冲交换指南](https://www.glfw.org/docs/3.4/context_guide.html)

## 显示循环和上下文生命周期

6. [交换固定数目的帧并轮询事件](06_present_three_bounded_frames.xl)
7. [在当前上下文查询核心 OpenGL 函数](07_lookup_a_core_procedure_in_the_current_context.xl)
8. [关闭一个上下文后继续使用另一个](08_continue_after_closing_a_peer_context.xl)
9. [处理帧缓冲边界外的坐标](09_handle_a_pixel_outside_the_framebuffer.xl)
10. [从无效窗口尺寸恢复](10_recover_after_invalid_context_dimensions.xl)

`procedure` 的返回值需要与原生函数签名匹配的 FFI。使用时保持对应上下文存活且处于当前状态。第 7 课取得地址供检查。 [GLFW 查询函数指针](https://www.glfw.org/docs/3.4/context_guide.html#context_glext_proc)

两端随包原版为 `extlibs/glad/examples/context.xl`。Windows 另有 `examples/extlibs/graphics/glad.xl`。原版在同一程序创建窗口、清屏、读回像素并交换缓冲，对应第 1、2、6 课。
