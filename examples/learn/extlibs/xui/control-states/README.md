# XUI 选择与数值控件

[返回 XUI 学习路线](../../README.md#xui-300)

在装有 XUI 3.0.0（ABI 2）的 Windows 或 Linux 发行目录运行。每课有自己的入口，使用固定的数据或指针坐标。课例禁用系统字体，终端就能核对结果。配套的 `headless_controls.xl` 提供上下文和指针事件，不需要图形显示设备。

从仓库根目录运行第一课。

```powershell
./release/win_x64/xl.exe run examples/learn/extlibs/xui/control-states/01_set_a_checkbox_state.xl
```

```sh
./release/linux_x64/xl run examples/learn/extlibs/xui/control-states/01_set_a_checkbox_state.xl
```

从发行目录运行时，用平台目录中的 `./xl.exe` 或 `./xl`。保留课例和配套源码的相对位置。

## 状态与选择

1. [用复选框表示部分选中](01_set_a_checkbox_state.xl)
2. [用三次点击遍历复选框状态](02_cycle_a_three_state_checkbox.xl)
3. [比较程序初值和点击后记录的卡片变化](03_observe_a_check_card_change.xl)
4. [根据开关回调选择提示文字](04_choose_toggle_text_from_a_click.xl)
5. [使两个单选按钮互斥](05_keep_radios_mutually_exclusive.xl)
6. [按控件引用选择单选项](06_select_a_radio_option_by_widget.xl)

## 带编号的条目

1. [在重排下拉选项后按业务编号找回原条目](07_select_a_combo_item_by_business_value.xl)
2. [读取下拉数据中的禁用和分隔标志](08_inspect_disabled_and_separator_combo_items.xl)

下标表示条目目前出现的位置。需要跨更新保存选择时，用应用自己分配的业务值。

## 范围、比例和显示文字

1. [观察滑块的区间限制和归一化比例](09_clamp_and_normalize_a_slider.xl)
2. [用几何尺寸对照滑块填充宽度](10_fill_only_a_fraction_of_a_slider_track.xl)
3. [一次读取范围滑块的两个端点](11_read_both_range_slider_endpoints.xl)
4. [修改数字输入的步长并观察边界](12_step_a_numeric_input_at_its_limit.xl)
5. [用格式化回调显示数字](13_format_a_numeric_input_value.xl)
6. [把进度比例和模板文字一起读回](14_show_the_current_progress_value.xl)

[原版 XUI 范例对照](../legacy-topics.md) · [Windows 控件图册对照](legacy-windows-gallery.md)
