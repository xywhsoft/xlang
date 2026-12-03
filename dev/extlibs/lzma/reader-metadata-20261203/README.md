# LZMA Reader 查询错误

补丁针对 Windows 现有包的原字节基线。仓库根目录校验后重放：

```powershell
$patch = 'dev/extlibs/lzma/reader-metadata-20261203/package.patch'
git -c core.autocrlf=false -c core.whitespace=cr-at-eol apply --check --unidiff-zero --directory=release/win_x64 $patch
git -c core.autocrlf=false -c core.whitespace=cr-at-eol apply --unidiff-zero --directory=release/win_x64 $patch
```

门禁为 `release/win_x64/extlibs/lzma/test/check.ps1`，Linux 候选
在原生文件系统上用 `bash release/linux_x64/extlibs/lzma/test/check.sh`。
共享测试头为仓库的 `test/support/extlib_native_codec_file_rollback.h`。
[交付收据](../../../release-materials/provenance/lzma-reader-metadata-runtime-20261203.json)
保存还原归档、输入指纹、两端门禁和未关闭的独立阻断。
