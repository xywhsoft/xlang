# graph 双语范例

从仓库根目录运行。Windows 使用 `release/win_x64`，Linux 对应
`release/linux_x64`，可执行文件为 `xl`，无 `.exe` 后缀。

```powershell
release/win_x64/xl.exe run release/win_x64/examples/extlibs/algo/graph_basic.xl
release/win_x64/xl.exe run release/win_x64/extlibs/graph/examples/basic.c
release/win_x64/xl.exe run release/win_x64/extlibs/graph/examples/from_json.xl
```

第一份 XLang 范例直接用数组表达图，第三份从 JSON 读入同一类配置。
两份 XLang 和 C 范例均使用 `examples/extlibs/algo/graph_basic.expected.txt`
的十行固定输出，覆盖九项 API、孤立节点、有环输入、最少边路径和带权距离。

`shortestPath` 优先边数，选择 parse→emit；Dijkstra 优先权重，经由
parse→check→emit 的成本是 5。拓扑序按首见节点及出边顺序入队，
不是节点名称排序。C 的返回结果独立拥有，调用方用 `xrtValueRelease` 释放。

运行完整门禁：Windows 执行 `tools/check_extlib_graph.ps1`，Linux 执行
`bash tools/check_extlib_graph.sh`。两端都要求原语言数组投影最小复现、
内嵌 NUL、分配失败、双语对照、DLL/SO 上下文复用与 AOT 通过。
`test/ordered_records_c.c` 是验证器而不是另一个应用范例；结合其 Python
参照检查 27776 条完整有序结果与释放输入后的结果寿命。
