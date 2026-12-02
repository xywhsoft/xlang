# XUI 流程图与工作流

使用 Windows 或 Linux x64 的 xlang 0.6.2 和 XUI 3.0.0（ABI 2）。每节课在无窗口环境运行，课首给出命令、预期输出和一个改动练习。 [启动命令](../../../README.md#开始运行)

## 节点、端口和连线

1. [按业务编号查找流程节点](01_add_and_find_flow_nodes.xl)
1. [读取一个输出端口的数据类型](02_describe_one_typed_flow_port.xl)
1. [连接两个匹配的数据端口](03_connect_an_output_to_an_input.xl)
1. [删除连线后保留两端节点](04_remove_a_flow_edge_and_keep_its_nodes.xl)

节点和端口有稳定的字符串编号。`findNode` 返回当前数字下标，`addPort` 用这个下标找到节点。创建连线时传入两端的字符串编号。

```mermaid
flowchart LR
    Source["source 的 out 端口"] -->|text| Target["target 的 in 端口"]
```

## 模型引用、编辑历史和画布命中

1. [修改读取的配置副本](05_change_a_copy_of_a_flow_node_configuration.xl)
1. [撤销和重做一次节点移动](06_undo_and_redo_a_flow_node_move.xl)
1. [关闭原引用后继续读取流程图](07_keep_a_flow_graph_through_a_shared_reference.xl)
1. [在画布坐标与模型坐标之间换算](08_convert_flow_model_points_through_a_viewport.xl)
1. [在流程画布选择节点，再点空白处清除](09_select_a_node_then_clear_selection_on_a_blank_area.xl)

配置默认按快照读取。`commandMoveNode` 把移动加入撤销历史。画布可以在无窗口上下文中按固定坐标命中模型，并更新选择。

在视口中，先给模型点加平移量，再乘缩放倍数。用 `screenToWorld` 可以把画布上的指针位置换回模型坐标。

## 节点类型、变量和回调

1. [区分节点类型的默认值与实例配置](10_set_a_workflow_schema_default_and_an_instance_override.xl)
1. [读取工作流变量的独立快照](11_read_back_a_workflow_variable_snapshot.xl)
1. [按节点配置重建动态输出端口](12_rebuild_dynamic_workflow_ports_after_configuration_changes.xl)
1. [发布节点诊断并在修正后清除](13_publish_and_clear_a_workflow_diagnostic.xl)
1. [通过工作流控件取得保留的模型](14_access_the_model_retained_by_a_workflow_widget.xl)

回调课注册节点类型时将固定端口数组留空。动态端口与校验回调从节点读取配置，分别向本次调用传入的输出对象写入端口和诊断。

[XUI 原版范例对照](../legacy-topics.md)中可查看需要图形环境的画布脚本。
