# EPUB 双平台验收

删除每次 `build` 对元数据和章节的两棵拥有型快照；只读视图直接读语言槽及 XRT 数据，
归档收尾后、磁盘发布前结束借用。将逐位 CRC32 替换为 XRT 公共函数；XML 转义按连续
片段提交到缓冲区，文件格式和公开 API 未变。归档和章节缓冲仍分配内存。

原中央测试和类型化字典、同一章节别名、坏第二章、失败后重试均走包内真实实现，
Windows/Linux 各运行 7 个独立程序。C 构建的逐分配故障注入 Windows 27 点、Linux
24 点，每次失败核对旧文件字节及输入可再次修改。Linux C 还通过 ASan/UBSan 和
时钟故障；两平台的 C GCC、C JIT/AOT 和 XLang JIT/AOT 教学 EPUB 逐字节相同，
并经 Python 独立检查。固定 C 教学输入在旧版与新版中也得到相同 SHA-256；
这不是泛化 EPUB 编辑能力或完整格式认证，也未报告未经测量的延时收益。

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File release/win_x64/extlibs/epub/test/check.ps1
```

```sh
bash release/linux_x64/extlibs/epub/test/check.sh
```

`release/` 不进 Git。`package.patch` 相对于 `release/win_x64/extlibs/epub`；
基线用 `git -c core.autocrlf=false apply --check --unidiff-zero --directory=<包目录> <补丁>` 核对。
两平台使用同一源码和 C/XLang 范例，恢复 ZIP 与指纹见
[发布证据](../../../release-materials/provenance/epub-extension-runtime-20261203.json)。
