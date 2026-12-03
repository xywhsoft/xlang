# XUI 单行输入、装饰与标签

[返回图形与界面路线](../../README.md#图形与界面) · [XUI 原版范例对照](../legacy-topics.md#单行输入装饰与标签)

从发行根目录运行课程。需要 xlang 0.6.2 和发行目录配套的 XUI 3.0.0（ABI 2）。第 07、08 课还需要配套 XGE 和可用的桌面图形后端，执行一帧后退出。其余课程可在无窗口环境运行。移动示例时请保留同目录的 `fixture.xl`，两节图形课程还需要 `graphics_fixture.xl`。

```text
xl run examples/learn/extlibs/xui/line-input/01_give_an_empty_input_a_hint.xl
```

每课都可直接运行，文件开头列出预期输出和一道练习。需要多行编辑、撤销或查找时，继续学习 [文本编辑、查找与替换](../edit-search/README.md)。

## 提示与装饰

| 课程 | 观察点 |
| --- | --- |
| [01 设置输入提示](01_give_an_empty_input_a_hint.xl) | 分别读回提示文字和用户输入的值。 |
| [02 在两端添加装饰](02_add_leading_and_trailing_decorations.xl) | 在前端放文字，在尾端放清空按钮，按端读回数量。 |
| [03 修改已有装饰](03_replace_a_decoration_description.xl) | 用已有句柄更新文字和宽度，再从先前取得的视图读回属性。 |
| [04 移除指定装饰](04_remove_one_decoration_by_handle.xl) | 删除一项后，按下标读出余下的那一项。 |
| [05 只在有正文时显示](05_show_a_decoration_when_text_is_present.xl) | 比较输入前后装饰的实际布局宽度。 |
| [06 点击尾端清空按钮](06_clear_text_by_clicking_a_decoration.xl) | 用装饰的坐标定位点击，检查清空结果和回调次数。 |
| [07 把纹理交给装饰](07_let_a_decoration_retain_its_texture.xl) | 关闭最初的引用后，由装饰读回纹理尺寸。 |
| [08 在回调里绘制装饰](08_paint_into_a_decoration_rectangle.xl) | 在回调有效期内绘制色块，读回窗口对应位置的像素。 |

提示、清空按钮与前后装饰的学习顺序参考了 Qt 对单行输入及内嵌操作的组织。 [Qt QLineEdit](https://doc.qt.io/qt-6/qlineedit.html)

## 焦点、快捷键与命令

| 课程 | 观察点 |
| --- | --- |
| [09 将文字送给焦点控件](09_deliver_text_to_the_focused_input.xl) | 将同一个 Unicode 字符送入一个视口，读取两个输入框的内容。 |
| [10 组合修饰键和按键](10_bind_the_modifier_and_key_to_a_callback.xl) | 给 Ctrl+F2 注册回调，比较去掉 Ctrl 后的结果。 |
| [11 注销一个快捷键](11_unregister_a_shortcut.xl) | 观察注销前后的计数。 |
| [12 复用插入命令](12_reuse_one_insert_command_from_two_paths.xl) | 快捷键和显式派发都通过命令编号进入相同的处理函数。 |

快捷键部分先从键和修饰键讲起，再进入组合键在指定控件中的触发过程。 [Qt QShortcut](https://doc.qt.io/qt-6/qshortcut.html)

## 标签输入

| 课程 | 观察点 |
| --- | --- |
| [13 初始化并读回标签](13_initialize_and_read_named_tags.xl) | 按原顺序读出已经存在的标签。 |
| [14 把草稿提交为标签](14_turn_a_tag_draft_into_a_committed_tag.xl) | 比较提交前的草稿和提交后的标签列表。 |
| [15 删除标签并接收变化通知](15_remove_a_tag_and_observe_the_new_count.xl) | 在回调中取出新数量，核对剩余标签。 |
