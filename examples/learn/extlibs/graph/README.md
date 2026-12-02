# Graph 图算法

先读懂边列表及其方向，再计算路径、遍历节点和安排依赖。单元素行可以把没有边的节点也列进图。

需要 Windows 或 Linux 发行目录中的 Graph 1.0.0（ABI 1）。各课从固定输入开始，源码开头列出预期输出与可修改的参数。 [启动命令](../../README.md#开始运行)

## 路径与遍历

先按经过的边数选路，再把权重作为代价。处理已声明但不可达时抛出的 ValueError。

1. [找出用边最少的路径](01_find_fewest_hops.xl)
2. [按边权重求最小代价](02_compare_weighted_routes.xl)
3. [识别有向图中已知但不可达的终点](03_recognize_an_unreachable_destination.xl)
4. [区分直接邻居和可达节点](04_compare_neighbors_with_reachable_nodes.xl)

## 依赖与连通性

练习前置关系、循环依赖、忽略方向的连通性和相互可达的分组。

1. [按前置关系安排步骤](05_schedule_steps_with_topological_order.xl)
2. [在依赖出现环时处理排序失败](06_handle_a_cycle_in_the_dependency_graph.xl)
3. [比较弱连通分量与强连通分量](07_compare_weak_and_strong_components.xl)

## 从数据开始

把相同形状的 JSON 边列表送入图算法。

1. [从 JSON 边列表计算路径代价](08_read_a_weighted_edge_list_from_json.xl)

从发行目录根目录运行包内完整范例。

- `xl run extlibs/graph/examples/from_json.xl` 集中演示遍历、代价、连通分量和环。
