# R-tree 插入路径复用

`package.patch` 的路径相对于平台运行目录（例如 `release/win_x64`）。
在先前运行目录的副本中，用补丁的绝对路径执行
`git -c core.autocrlf=false apply --check --unidiff-zero <patch>`，再去掉
`--check` 执行。补丁同时更新 Windows/Linux 门禁的目录布局与中央
C 范例的相对头文件路径。应用错误不应强行覆盖现有发布包。

[交付收据](../../../release-materials/provenance/rtree-insert-route-runtime-20261203.json)
记录测试范围、归档和哈希。归档可恢复本包及更新的中央 C 范例，不含
编译器、IDE 或其他包。Windows 已更新原有包；Linux 源码已在原生文件
系统验过普通 AOT 和 sanitizer，但原顶层对象 AOT 仍失败，未安装。
