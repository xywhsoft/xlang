# SQLite 列文本的 UTF-8 边界

[交付回执](../../../release-materials/provenance/sqlite-column-utf8-20261205.json)记录双平台旧版复现、完整门禁、Windows 安装验证与源码归档。归档以平台发布目录为根，只包含 `extlibs/sqlite`；重放 `column-utf8.patch` 时从旧包副本运行 `git -c core.autocrlf=false apply --unidiff-zero`，恢复前核对回执的 SHA-256。

`test_sqlite.c` 和 `nul_inputs.xl` 保留旧的 NUL、状态与生命周期控制，并加入 UTF-8 输出负例及计长读回。用同提交的 SQLite 专用门禁复验，新增的 `text_bytes` 范例第四行属于验收输出。历史 Windows 产物截断和 Linux 无诊断退出不由本轮修复关闭。
