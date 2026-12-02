# Windows 测试窗口与控件定位

[返回图形与界面路线](../README.md#图形与界面)

需要 Windows 发行目录中的 `uia`、`ui.auto` 0.1.0，以及可用的桌面会话。每个程序用包自带的工厂创建并关闭测试窗口。所有元素查询和读写均从这些窗口的句柄开始。

## 从元素到控件操作

1. [按输入框句柄获取元素，设置并读回值](01_read_an_edit_value_after_setting_it.xl)
2. [在同一个窗口的后代中组合类与类型条件](02_find_control_using_two_conditions.xl)
3. [切换复选框并读回状态](03_compare_checkbox_states_before_and_after_toggle.xl)

条件与元素句柄先释放，然后关闭测试窗口并结束 UIA。第二课使用窗口后代作为查找范围。[Microsoft UI Automation 元素查询](https://learn.microsoft.com/en-us/windows/win32/winauto/uiauto-obtainingelements)

## 用定位器组合查询和操作

1. [在指定窗口中等待、输入并读回](../ui-auto/01_read_text_by_window_scoped_locator.xl)
2. [区分两个窗口中具有相同类和类型的控件](../ui-auto/02_distinguish_identical_controls_in_two_windows.xl)
3. [由 JSON 构造定位器并区分命中与未找到](../ui-auto/03_compare_matching_and_missing_json_locators.xl)

从仓库根目录启用需要桌面会话的课例。

```powershell
python -X utf8 tools/check_learning_examples.py --runtime release/win_x64 --aot --with-graphics --lesson extlibs/uia/01_read_an_edit_value_after_setting_it.xl
```
