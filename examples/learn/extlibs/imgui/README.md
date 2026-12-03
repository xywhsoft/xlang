# 用 ImGui 生成一帧界面

使用 xlang 0.6.2 和 Windows x64 或 Linux x64 发行目录中的 `imgui` 2.0.0（ABI 1）。短课用 Dear ImGui 在 CPU 上构造绘制列表和顶点，预期结果从终端读取。要把绘制数据呈现在窗体上，需要宿主提供输入接入与渲染后端。 [Dear ImGui 后端范例](https://github.com/ocornut/imgui/blob/v1.92.5/docs/EXAMPLES.md)

## 从一帧到交互

1. [生成一帧文字](01_build_a_frame_with_text.xl)
2. [核对空帧的绘制统计](02_render_a_frame_without_windows.xl)
3. [在一帧中提交两个窗口](03_submit_two_windows_to_one_frame.xl)
4. [比较不同文字产生的几何量](04_compare_geometry_after_changing_a_label.xl)
5. [跨帧完成一次按钮点击](05_click_a_button_across_input_frames.xl)
6. [让应用状态随点击累积](06_keep_application_state_between_frames.xl)

按帧向上下文提交鼠标位置和按钮变化，再调用 `newFrame`。第 5、6 课用固定的逻辑视口和默认窗口位置演示按下、松开与点击结果。每次调用 `beginWindow` 都要配对一次 `endWindow`，返回 `false` 时也要结束窗口。 [Dear ImGui 使用说明](https://github.com/ocornut/imgui/blob/v1.92.5/docs/FAQ.md)

## 绘制数据和失败恢复

7. [在下一帧前借用绘制数据](07_borrow_draw_data_until_the_next_frame.xl)
8. [结束窗口后渲染](08_finish_a_window_before_rendering.xl)
9. [完成上一帧后开始下一帧](09_finish_a_frame_before_starting_another.xl)
10. [从无效视口尺寸恢复](10_recover_from_an_invalid_frame_size.xl)
11. [保存两个上下文的绘制统计](11_keep_draw_counters_from_two_contexts.xl)
12. [拒绝含零字节的文本后继续绘制](12_recover_after_text_with_a_nul_byte.xl)

`render` 返回可以保存的绘制统计。`drawData` 借出用于原生渲染的指针，该借用在调用下一次 `newFrame` 或关闭上下文时结束。

两端随包原版为 `extlibs/imgui/examples/frame.xl`。Windows 另有 `examples/extlibs/ui/imgui.xl`。原版用同一帧提交文字与按钮并检查几何量，对应第 1、5 课。
