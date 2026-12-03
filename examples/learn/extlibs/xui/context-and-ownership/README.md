# XUI 上下文、控件树与资源归属

在命令行建立控件树，观察移动控件前后的父子关系，再从类型数据、实例数据和资源句柄理解各自的生命周期。最后用二进制数据和错误观察者练习从回调中取值。

## 运行条件

需要 xlang 0.6.2、XUI 3.0.0（ABI 2）以及发行包自带的依赖。所有程序都可无窗口运行。保留同目录的 `fixture.xl`，其中集中创建和释放 Context 及其代理。每课源码开头都列出预期输出与练习。

从对应发行根目录运行第一课。

```powershell
./xl.exe run examples/learn/extlibs/xui/context-and-ownership/01_assign_a_root_to_an_empty_context.xl
```

```sh
./xl run examples/learn/extlibs/xui/context-and-ownership/01_assign_a_root_to_an_empty_context.xl
```

程序会输出两行 `true`，分别表示设置前根控件为空、设置后可以取到根控件。

## 建立和移动控件

| 课程 | 观察点 |
| --- | --- |
| [给空的 Context 指定根控件](01_assign_a_root_to_an_empty_context.xl) | 创建控件后显式把它设为根。 |
| [调整两个同级控件的顺序](02_control_the_order_of_two_sibling_widgets.xl) | 在已有子控件前插入新控件，再沿同级指针读取顺序。 |
| [把按钮从一个父控件移到另一个](03_move_a_button_between_two_parents.xl) | 检查两个容器的子控件数和按钮保留的文字。 |
| [区分 Context 归属与控件树挂接](04_distinguish_context_ownership_from_tree_attachment.xl) | 从根树移除控件后仍可查询其所属 Context。 |

## 管理器、类型和实例数据

| 课程 | 观察点 |
| --- | --- |
| [读取尚未打开的消息框管理器](05_read_a_message_manager_without_opening_it.xl) | 构造后直接读取标题、正文和打开状态。 |
| [关闭管理器后继续使用已读取的标题](06_keep_an_owned_title_after_closing_its_manager.xl) | 保存返回的字符串，在关闭管理器及 Context 后读取。 |
| [按注册名查找控件类型](07_find_a_registered_widget_type_by_name.xl) | 先判断查询结果，再访问类型名。 |
| [读取类型数据与控件实例数据](08_read_type_metadata_alongside_local_widget_data.xl) | 一份类型标题对应两个独立的未读数。 |
| [分开保存控件运行状态和业务数据](09_store_instance_state_separately_from_application_data.xl) | 单独修改运行状态，保留业务编号。 |
| [观察控件保存的用户数据副本](10_inspect_a_copy_of_widget_user_data.xl) | 修改输入映射后分别读取原映射和控件中的值。 |

## 单元格句柄与二进制数据

| 课程 | 观察点 |
| --- | --- |
| [给单元格保存文字、提示和业务值](11_store_cell_text_tooltip_and_raw_value.xl) | 单元格可独立使用，并保存三个不同用途的字段。 |
| [观察共享单元格何时失效](12_observe_the_lifetime_of_a_shared_cell.xl) | 使用弱引用检查最后一个所有者释放前后的状态。 |
| [从仍有效的弱引用取得单元格所有权](13_lock_a_live_cell_to_acquire_ownership.xl) | 用 `lock` 取得须单独关闭的所有者。 |
| [按字节读回含零字节的数据](14_read_binary_data_containing_a_zero_byte.xl) | 先查询长度，再分配缓冲区并验证逐字节结果。 |
| [读正文前先查询已登记的数据格式](15_query_registered_data_formats_before_reading.xl) | 查询格式数量、名称以及目标格式是否存在。 |
| [在读取指定格式时才生成正文](16_produce_data_when_a_format_is_read.xl) | 对比读取前后的回调次数与实际填入的字节。 |

## 错误观察者

| 课程 | 观察点 |
| --- | --- |
| [从错误观察者读取状态码、阶段和消息](17_read_error_code_stage_and_message.xl) | 读取一次显式上报的字段。 |
| [取消错误观察后停止接收通知](18_stop_receiving_reports_after_unsubscribing.xl) | 用两次上报核对订阅范围。 |
| [从回调中复制错误定位信息](19_copy_error_details_from_the_callback_scope.xl) | 在回调内读取控件是否存在，把可继续使用的文本和数值保存下来。 |

课程先介绍父子关系与对象归属，再讨论类型级数据和实例数据。编排参考 [Qt 对象树与所有权](https://doc.qt.io/qt-6/objecttrees.html)和 [WPF 属性元数据](https://learn.microsoft.com/dotnet/desktop/wpf/properties/dependency-property-metadata)。

[查看原版范例对照](../legacy-topics.md#上下文控件树与资源归属)
