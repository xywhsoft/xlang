# TAR Writer 头部验证与 PAX 分配

[交付回执](../../../release-materials/provenance/tar-writer-metadata-20261205.json)记录双平台测试、计数、归档和安装状态。将 `writer-metadata.patch` 在旧 `extlibs/tar` 副本中以 `git -c core.autocrlf=false apply --unidiff-zero` 重放。归档以平台发布目录为根；恢复前比对 SHA-256，不覆盖无关文件。

`measure.c` 是单独的计数夹具：使用包内 `test/runtime.c`、`xrt_tar_common.c`、`xrt_tar_reader.c`、`xrt_tar_writer.c` 链接，并在编译时开启 `XRT_MODULE_MEMORY_DEBUG`，包含路径指向 `lib/xrt` 和 `extlibs/tar`。分别用参数 `normal` 和 `extended` 写出 `old-normal.tar`、`new-normal.tar`、`old-extended.tar`、`new-extended.tar`，将输出目录传给 `python check_archives.py`。计数区间只包含添加条目，不包含预留输出容量、创建 Writer 或关闭。
