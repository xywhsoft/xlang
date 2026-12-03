# XUI 消息列表、消息框与通知

[返回图形与界面路线](../../README.md#图形与界面) · [原版范例对照](../legacy-topics.md#消息列表消息框与通知)

进入对应平台的发行目录后运行。需要 xlang 0.6.2 和 XUI 3.0.0（ABI 2）。第 04、05、08、09、10、18 课另需同版本 XGE、离屏图形后端和系统字体。单独复制课例时请带上同目录的 `fixture.xl`，离屏课还需 `graphics_fixture.xl`。测试中的点击、按键和时间由程序提供，运行时可以对照每个脚本开头的预期输出和练习。

```powershell
./xl.exe run examples/learn/extlibs/xui/messages-and-notifications/01_append_text_to_an_existing_message.xl
```

```sh
./xl run examples/learn/extlibs/xui/messages-and-notifications/01_append_text_to_an_existing_message.xl
```

## 消息列表

| 课程 | 观察点 |
| --- | --- |
| [01 按消息编号追加文本](01_append_text_to_an_existing_message.xl) | 用编号定位需要更新的消息，再读回正文。 |
| [02 按同一下标读取消息各列](02_read_a_row_from_message_columns.xl) | 按一行读回发送者和时间。 |
| [03 折叠辅助消息](03_collapse_an_auxiliary_message.xl) | 核对父节点、折叠状态和节点数。 |
| [04 选中消息并取得编号](04_copy_the_selected_message_id_in_a_callback.xl) | 通过点击观察选择事件和控件的选中下标。 |
| [05 自绘系统消息](05_paint_a_system_message_and_sample_its_color.xl) | 用节点类型决定是否自绘，再读回背景像素。 |

## 确认与取消

| 课程 | 观察点 |
| --- | --- |
| [06 配置消息框标题、正文和图标](06_configure_the_title_body_and_icon_of_a_message_box.xl) | 分别读回三项配置。 |
| [07 给预设按钮改名](07_rename_a_preset_button_and_choose_modality.xl) | 分别核对按钮文本、按钮数和模态状态。 |
| [08 取得点击结果](08_read_the_result_of_a_clicked_message_box_button.xl) | 对照结果回调、结果属性和窗口状态。 |
| [09 配置按钮的业务编号](09_attach_business_codes_to_custom_dialog_buttons.xl) | 用自定义文字和编号组成按钮，再读取对应结果。 |
| [10 用键盘结束模态消息框](10_cancel_a_modal_message_box_with_escape.xl) | 对比 Esc 和 Enter 的预设结果。 |

## 短提示与通知队列

| 课程 | 观察点 |
| --- | --- |
| [11 配置短提示](11_configure_a_short_hint_before_showing_it.xl) | 在显示前读回提示文本和时长。 |
| [12 更新可见的短提示](12_replace_the_text_of_a_visible_short_hint.xl) | 修改当前提示并观察可见状态。 |
| [13 推进短提示的时间](13_expire_a_short_hint_with_fixed_update_steps.xl) | 用固定步长观察是否到期。 |
| [14 配置通知堆叠](14_configure_where_notifications_stack.xl) | 分别读回锚点和堆叠方向。 |
| [15 按编号关闭一条通知](15_dismiss_one_notification_by_its_id.xl) | 在回调中核对编号与关闭原因。 |
| [16 让排队的通知进入活动区](16_admit_a_pending_notification_after_dismissal.xl) | 关闭一条通知前后，比较活动数和排队数。 |
| [17 比较定时通知和常驻通知](17_distinguish_expiring_and_persistent_notifications.xl) | 推进相同的时间，观察活动数和到期编号。 |
| [18 点击通知正文或关闭按钮](18_run_an_action_from_the_notification_body.xl) | 点击后推进一次更新，比较操作回调和关闭原因。 |

消息框课程参考了 Qt 从预设按钮讲到自定义结果和键盘操作的顺序。通知课程参考了 WinUI 对信息类型、用户动作与关闭时机的分别讲解。 [Qt 消息框](https://doc.qt.io/qt-6/qmessagebox.html) · [WinUI InfoBar](https://learn.microsoft.com/en-us/windows/apps/develop/ui/controls/infobar)
