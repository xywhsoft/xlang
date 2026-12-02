# Statistics 双平台验收

删除 XLang 整数组快照；值槽由公开同步视图访问，包含普通和类型化阵列。
`count` 返回 C 整数，预先构造 `var` 后不触发 XRT 分配；同一探针在旧快照版
触发 `MemoryError`。这不计调用方创建 `var` 的费用，也不代表整个统计模块零分配。
极值流式扫描；排序、中心化、直方图等仍使用算法工作区。C 公开头和 23 个实际
生成原型未改。C 教学程序使用原生 XRT 数据和同一实现，不嵌入编译器。

保留原数组及 `math.abs` 混用复现，后者获益于现行发布宿主，无包内重定义。
新增类型化数值、同一数组传两次、失败后修改数组和重试等回归。独立参照覆盖
1024 组平移数值及 3043 条调和平均数记录；五组双语范例与黄金输出一致。

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File release/win_x64/extlibs/statistics/test/check.ps1
```

```sh
bash release/linux_x64/extlibs/statistics/test/check.sh
```

`release/` 不进 Git；`package.patch` 相对于 `release/win_x64/extlibs/statistics`。
用 `git -c core.autocrlf=false apply --check --unidiff-zero --directory=<包目录> <补丁>`
核对基线。恢复 ZIP、宿主指纹和门禁证据见
[发布证据](../../../release-materials/provenance/statistics-extension-runtime-20261203.json)。
