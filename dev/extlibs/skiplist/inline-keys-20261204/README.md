# SkipList 节点内联键

新键由三次原生分配减为两次。只把不变的键放进节点；覆盖仍单独替换值。
独立测试检查两处插入分配失败、RNG 未推进、旧表未改变，以及
8 KiB 二进制键和删表后仍能持有的值快照。公开声明及 IDE 目录不变。

`package.patch` 相对 `release/win_x64/extlibs/skiplist`，`example.patch`
相对 `release/win_x64/examples/extlibs/algo`，修正中央 C 范例的相对路径。
用 `git apply --check --unidiff-zero --directory=<对应目录> <补丁>` 预检。
源码归档、原始门禁、离线详情页和交付范围见[交付记录](../../../release-materials/provenance/skiplist-inline-keys-20261204.json)。
