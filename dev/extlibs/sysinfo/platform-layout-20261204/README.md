# sysinfo 发布目录验收

两平台门禁各自使用对应平台的 SDK、编译器和包，公共范例来自 `system`
分类，JIT 和独立程序均检查其完成标记。基础字段双语逐字比对；瞬时指标
分别校验格式和范围，不要求不同采样时刻数值相同。实现与 ABI 不变。

`package.patch` 相对 `release/<平台>/extlibs/sysinfo`，可用
`git apply --check --unidiff-zero --directory=<包目录> <补丁>` 检查。
完整包和公共范例见[交付记录](../../../release-materials/provenance/sysinfo-platform-layout-20261204.json)。
