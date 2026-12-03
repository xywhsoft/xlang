# TAR 覆盖提取在单条目失败后改写旧文件

## 已验证行为

`tar_overwrite_failed_entry.c` 先在独占临时目录写入 `one.txt=OLD`，再构造
`one.txt=NEW` 的 TAR，只向 reader 提供完整 512 字节头和 2 字节正文。
调用 `xrtTarReaderExtractAll(reader, output, true)` 后，该条目读取失败，
但目标已不再是 `OLD`。Windows 严格 GCC 与 Linux GCC ASan/UBSan 均输出：

```text
reproduced: failed entry changed existing OLD file
```

这是**单个文件写入未成功**时的旧数据破坏，不是“整份归档取消后已完成条目仍保留”
的事务语义争议。直接原因位于 `xrt_tar_extract.c` 的
`__xrtTarExtractFile`：覆盖模式通过锚定根句柄打开目标时带
`XFILE_TRUNCATE`，之后才将 TAR 正文写入；读、写、刷新或关闭失败
无法恢复旧内容。

## 复现命令

从 `demo6` 目录使用包级 `test/runtime.c` 和 `xrt_tar_{common,reader,writer,extract}.c`
编译 `dev/extlib_blockers/tar_overwrite_failed_entry.c`，例如 Windows：

```powershell
gcc -std=c11 -O1 -g -Wall -Wextra -Werror -Ilib/xrt -Irelease/extlibs/tar release/extlibs/tar/xrt_tar_common.c release/extlibs/tar/xrt_tar_reader.c release/extlibs/tar/xrt_tar_writer.c release/extlibs/tar/xrt_tar_extract.c release/extlibs/tar/test/runtime.c dev/extlib_blockers/tar_overwrite_failed_entry.c -o <temporary-exe> -lws2_32 -lbcrypt -lshlwapi
<temporary-exe>
```

## 修复边界

2026-12-03 复验：Windows 现行 XRT 单头和包本体仍复现旧文件被改写。
现行单头已经声明 `xrtRootFileRename`；不再以「不存在」作为阻断。
后续须先核对可在同一锚点内安全创建/持有临时文件并清理失败首因的
合同，再接入原子改名。选择提取已单独修复，不提供覆盖安全保证。
[本轮报告](../release-materials/provenance/tar-selection-runtime-20261203.json)。

保持 `overwrite=true` 的公开能力，不用提前拒绝覆盖或读完整归档到内存来
伪造通过。应先把单条目写入同一父目录下、由同一 `xroot` 锚定的独占临时文件；
只有完整读取、刷新和关闭成功后，才以根内、末级不跟随链接的原子改名提交，
失败时清理本次临时文件并保留旧目标。`overwrite=false` 还需保证提交时
目标仍不存在。后续再单独定义目录、链接条目和整份归档的事务语义；
**逐文件原子提交不等于整份归档全有或全无**。

最初复验的 DEMO6 单头没有根内改名 API；同步已到位后仍需接入根内
临时文件合同，并增加损坏正文、写入失败和并发替换的红绿回归。
本任务不修改 xlang 主线，也不在 TAR 复制 Windows/POSIX 文件实现。

## 2026-12-04 复验与 API 边界

同一现行包和 `lib/xrt/xrt.h` 上，Windows GCC 与 Linux GCC（ASan/UBSan）
均复现损坏正文改写 `OLD`。测试仅用独占临时目录；探针退出 0 表示复现，
不是通过安全门禁。现行单头 SHA-256：
`1bf78a7cc3d8537c20a8fb5498a267fd88181f4c7a916412b7dbaa510616ca0c`。
Windows 的输入摘要与输出、Linux 的源码快照和输出保存于
`F:/xlang-validation/tar-root-transaction-20261204/`。

对照 XRT `154b187a` 的 `include/xrt/file.h`、`src/fs/file_root.c`、
`src/fs/file.c` 和 `tests/file/test_file_root.c`：

- 根内独占创建和原子改名可以复用。`xrtRootFileRename(..., true)`
  遇到目标符号链接会替换链接名称，不会改动链接指向的文件。当前 TAR
  普通文件入口用 `XFILE_NOFOLLOW` 打开，遇到该链接拒绝；两者行为不同。
  不用「先 stat、再 rename」冒充并发下的原子拒绝，也不默默放宽 TAR
  的现行行为。先在 XRT 定清提交策略与各平台能承诺的语义。
- `xrtRootRemove` 会重新解析名称，未承诺低内存下的无分配回滚；
  `xrtFileDeleteOpen` 要求原文件仍打开，POSIX 实现还按路径检查和删除，
  不能直接当作关闭后的根锚定事务清理凭据。
- 建议在创建时准备同一父目录的临时文件及回滚资源；正文、刷新和关闭
  都成功后才提交。失败保留首个错误；验证现有普通文件和链接、目标并发
  变化、禁止覆盖时目标新出现、关闭后回滚 OOM。低内存回滚缺口另见
  [关闭态探针](tar_closed_transaction_oom_cleanup.md)，本次未重跑该探针。
