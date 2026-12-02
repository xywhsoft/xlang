# TAR 选择提取的双平台验收

`extractSelected` 保持 `array<string>` 公共签名；声明把名称投影为
`const xstrview*` 和 `size_t`，无 `xvalue` 数组快照或名称正文复制。
非空选择仍有一次描述符分配、逐元素填充和内嵌 NUL 验证，核心提取
和原生 C 的 `xrtTarReaderExtractNames` 不变。

固定 64 名称同夹具，已预建输入后测一次提取：Windows XRT 分配
78→11，Linux 76→9。这不是整个 TAR 模块的分配或耗时对比。
双平台各 20 项：旧正例、边界、生成 C ABI、双语固定输出、描述符
分配故障且不推进 Reader；Linux 的独立 C 范例另有 ASan/UBSan。

```powershell
python tools/check_extlib_tar_selection.py --root . --runtime release/win_x64 --out <new-directory>
```

Linux 参数 `--runtime` 指向包含已配齐依赖的 Linux 发行目录。门禁
输出保存在独占目录，不接触用户文件。现行 Windows 安装包含本版；
Linux 验收为隔离运行时和同源候选，不表示四个依赖包已独立签收。
覆盖提取会破坏旧目标、Windows 已关闭事务回滚在 OOM 下遗留临时文件，
两条风险在本轮仍复现。

`package.patch` 相对于原 Windows TAR 包目录，用
`git -c core.autocrlf=false apply --check --unidiff-zero <patch>` 核对。
归档、输入哈希和测试日志见
[发布证据](../../../release-materials/provenance/tar-selection-runtime-20261203.json)。
