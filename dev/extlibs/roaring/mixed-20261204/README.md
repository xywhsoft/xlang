# roaring 混合桶集合运算

位图与稀疏数组组合时，交集和稀疏减密集只查询稀疏侧的成员。
并集和密集减稀疏按位字处理，稀疏元素直接组成当前掩码，不分配
中间位图。非空结果桶只分配最终容器；空结果不分配桶。
结果完成后才替换目标，公开接口、阈值和对象所有权不变。

在最高桶的 6 种布局验证两种顺序，共 36 个结果、96 次普通 OOM
回滚，以及两个别名方向。覆盖完整 65536 位、最后一位和 4095、
4096、4097 三个结果大小。双语范例新增同一组混合运算和反向差集。

`package.patch` 从原包根目录回放；`central-example.patch` 从
平台的 `examples/extlibs/algo` 回放。保留原目录行尾：

```text
git -c core.autocrlf=false -c core.whitespace=cr-at-eol apply --check --unidiff-zero /absolute/path/to/patch
git -c core.autocrlf=false -c core.whitespace=cr-at-eol apply --unidiff-zero /absolute/path/to/patch
```

[验收回执](../../../release-materials/provenance/roaring-mixed-20261204.json)
记录新旧分配计数、双平台证据、Windows 同步与 Linux 隔离归档。
原顶层对象 AOT 退役 M2 不属于本次修复。
