# Snappy Reader 查询边界

补丁针对 Windows 发布目录的原包字节。仓库根目录验证和重放：

```powershell
$patch = 'dev/extlibs/snappy/reader-metadata-20261203/package.patch'
git -c core.autocrlf=false -c core.whitespace=cr-at-eol apply --check --unidiff-zero --directory=release/win_x64 $patch
git -c core.autocrlf=false -c core.whitespace=cr-at-eol apply --unidiff-zero --directory=release/win_x64 $patch
```

Windows 使用包内 `test/check.ps1`，Linux 候选使用
`bash release/linux_x64/extlibs/snappy/test/check.sh`。两套门禁均使用
仓库的 `test/support/extlib_codec_reader_metadata.h`。
平台差异、输入指纹和恢复归档见
[交付收据](../../../release-materials/provenance/snappy-reader-metadata-runtime-20261203.json)。
