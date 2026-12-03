# 当前发布版的 Watcher 顶层对象 AOT 退役失败

从仓库根目录用当前 Windows 发布物执行原正例：

```powershell
$source = 'release/win_x64/extlibs/watch/test/top_level.xl'
$target = Join-Path $env:TEMP ('watch-global-' + [guid]::NewGuid() + '.exe')
release/win_x64/xl.exe run $source
release/win_x64/xl.exe build $source -o $target
& $target
```

JIT、构建都退出 0；独立程序输出 `watch top-level: PASS` 后报告
`RuntimeError: operation is not valid in the current state`，退出 1。
先用未修改的 Windows 包复现，包侧优化后 Win/Linux 完整门禁再次在
同一边界失败。当前 Windows 的 `consistent_hash/test/boundaries.xl`、
`lru/test/boundaries.xl`、`rtree/test/allocations.xl` 也为 0/0/1，
不是 Watcher 的文件轮询专有问题。

建议主线保留顶部对象，不移动到 `main`、不在脚本中提早销毁。
对比 JIT 与 AOT 生成的全局清理和运行时退出顺序，先定位状态错误发生
在全局对象退役、异常帧弹出还是运行时卸载。可配对无文件调用的局部
Watcher 作为控制；不要吞掉退出错误。见
[历史共享问题](global_native_class_aot_fini.md)和
[当前证据](../release-materials/provenance/watch-dense-slots-runtime-20261203.json)。
