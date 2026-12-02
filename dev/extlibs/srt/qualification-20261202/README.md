# SRT 借用构建与双平台验收

`srt.build` / `srt.buildVtt` 改用公开只读视图，直接查找 cue 字典的
字段，在借用期间读取行文本。去掉输入树快照；输出缓冲和 WebVTT
ID 去重仍有分配。校验、错误分类、公开签名、C ABI 与拥有型结果不变。
原 M1 最小源经旧快照也能通过；此次只签收 SRT，不外推其他包。

同一批 64 条 cue，在同一 Windows 编译器上旧分配阈值为 694，新为
13。新阈值在 Windows/Linux 的 JIT/AOT 一致。该数字来自 XRT 故障
注入，不是吞吐或整程序分配统计。嵌套借用失败后能修正同一树并重试。
Windows 63、Linux 原生快照 65 个阶段各含 15 个独立程序；六条 ABI
原型、新旧 C/XLang 对照、故障恢复和 Linux ASan/UBSan/泄漏均通过。

从仓库根运行 `release/win_x64/extlibs/srt/test/check.ps1` 或
`bash release/linux_x64/extlibs/srt/test/check.sh`。双语对照在包内
`examples/normalize.*` / `examples/normalize_c.c` 及发布目录的
`examples/extlibs/data_format/srt_pair.xl`、`srt_c.c`。

`release/` 不进 Git。`package.patch` 相对于平台 `extlibs/srt`，
`example.patch` 相对于 `examples/extlibs/data_format`；使用
`git -c core.autocrlf=false apply --check --unidiff-zero --directory=<对应目录> <补丁>`
验证基线后再应用。包与中央范例归档及校验见
`dev/release-materials/provenance/srt-extension-runtime-20261202.json`。
官网详情只生成本地候选，IDE 现有的 import 和六个签名仍匹配。
