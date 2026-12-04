# TAR Writer 提交重试

[交付回执](../../../release-materials/provenance/tar-commit-retry-20261205.json)记录双平台旧红新绿结果、包归档及安装验证。将 `writer-commit-retry.patch` 在旧 `extlibs/tar` 副本中以 `git -c core.autocrlf=false apply --unidiff-zero` 重放；归档中的路径相对平台发布目录，不包含运行时或其他包。恢复前核对回执的 SHA-256，不覆盖无关文件。

专项 `test/check_writer.ps1` / `test/check_writer.sh` 使用现行平台布局，验证恢复后归档逐字节一致以及 C/XLang 的 JIT/AOT 输出。Windows 已关闭事务在 OOM 下的回滚残留仍是明确失败；不跳过此探针，不因此签收整包。Linux 仅作隔离验收。
