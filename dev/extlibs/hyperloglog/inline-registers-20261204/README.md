# HyperLogLog 单次分配

原生句柄尾随 `2^precision` 个寄存器，创建由两次分配变为一次。
算法、C/XLang 公开接口和 IDE 命令不变。15 种精度均检查唯一分配点失败、
无内存残留和原地重试；旧实现不能在只允许一次分配时创建成功。
原有位向量、估计、合并、线程、ABI、双语固定输出及 AOT 正例仍保留。

`package.patch` 相对 `release/win_x64/extlibs/hyperloglog`。
从仓库根先用 `git apply --check --unidiff-zero --directory=release/win_x64/extlibs/hyperloglog <补丁>` 核对。
源码归档、网站候选、双平台门禁和安装范围见[交付记录](../../../release-materials/provenance/hyperloglog-inline-registers-20261204.json)。
