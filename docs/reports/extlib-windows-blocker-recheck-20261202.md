# Windows 扩展库阻断复验：graph / watch

以当前 `release/win_x64/xl.exe` 复验，SHA-256 为
`ff7e5c7d531a7a157e262b341cea39fbed472d57722f1f4f610cccb45345ba1d`。
未改包源码或重编工具链。构建产物与原始命令结果保存在
`F:/xlang-validation/graph-boundaries-20261202`。

| 输入 | `xl run` | `xl build` | 独立进程 |
| --- | ---: | ---: | ---: |
| `dev/extlib_blockers/graph_var_array_projection.xl` | 0 | 0 | 0 |
| `test/cases/extlib_graph.xl` | 0 | 0 | 0 |
| `release/win_x64/extlibs/graph/test/boundaries.xl` | 0 | 0 | 0 |
| `release/win_x64/extlibs/graph/test/allocations.xl` | 0 | 0 | 0 |
| `release/win_x64/extlibs/watch/test/top_level.xl` | 0 | 0 | 1 |

**graph：** Windows 本次原数组投影错误未再出现，未把原输入改成
JSON，也未跳过边界或分配故障样例。可优先复验该包完整门禁。
当前 `release/linux_x64/extlibs/graph` 不存在；本次没有验证 Linux
语言路径、当前双语范例或完整 C/宿主验收，不上调包级状态，也不据此
关闭其他扩展库的 M1。

**watch：** 独立程序仍打印 `watch top-level: PASS` 后报
`RuntimeError: operation is not valid in the current state`，退出 1。
保留原最小源，在当前目录布局下可用下面三步重验：

```powershell
release/win_x64/xl.exe run release/win_x64/extlibs/watch/test/top_level.xl
release/win_x64/xl.exe build release/win_x64/extlibs/watch/test/top_level.xl -o build/watch-top-level.exe
build/watch-top-level.exe
```

仍应在主线统一排查全局原生对象自然退役的宿主/独立程序差异，不能
把对象移入 `main` 或提前销毁来使原正例变绿。本轮没有改这条主线路径。
