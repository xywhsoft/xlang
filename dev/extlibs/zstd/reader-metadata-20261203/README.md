# Zstd Reader 查询边界

补丁针对 Windows 发布目录的原包字节基线。仓库根目录校验并重放：

```powershell
$patch = 'dev/extlibs/zstd/reader-metadata-20261203/package.patch'
git -c core.autocrlf=false -c core.whitespace=cr-at-eol apply --check --unidiff-zero --directory=release/win_x64 $patch
git -c core.autocrlf=false -c core.whitespace=cr-at-eol apply --unidiff-zero --directory=release/win_x64 $patch
```

Windows 使用包内 `test/check.ps1`，Linux 候选在原生目录运行
`bash release/linux_x64/extlibs/zstd/test/check.sh`。Windows 独立帧
互通由包内 `test/check_interop.ps1` 验证，要求 Python Zstandard 0.25.0。
报告、输入指纹和恢复归档见
[交付收据](../../../release-materials/provenance/zstd-reader-metadata-runtime-20261203.json)。
