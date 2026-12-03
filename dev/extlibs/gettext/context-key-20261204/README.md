# Gettext 短上下文键

最多 128 字节的组合键在栈上构造；更长的键仍走原有 XRT 分配路径。
借用型查询无需为短键分配，拥有型结果仍有自己的副本。
检查 128/129 字节边界、长键命中、OOM、原文回退和返回值寿命。
公开 C/XLang 签名、目录结构、复数语义及 IDE 命令不变。

`package.patch` 相对 `release/win_x64/extlibs/gettext`。先用
`git apply --check --unidiff-zero --directory=release/win_x64/extlibs/gettext <补丁>` 预检。
源码、官网候选、双平台及第三方 MO 证据见[交付记录](../../../release-materials/provenance/gettext-context-key-20261204.json)。
