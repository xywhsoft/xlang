# Gzip Reader 查询与错误快照

补丁针对 Windows 发布目录的原包字节。在仓库根目录验证和重放：

```powershell
$patch = 'dev/extlibs/gzip/reader-metadata-20261203/package.patch'
git -c core.autocrlf=false -c core.whitespace=cr-at-eol apply --check --unidiff-zero --directory=release/win_x64 $patch
git -c core.autocrlf=false -c core.whitespace=cr-at-eol apply --unidiff-zero --directory=release/win_x64 $patch
.\tools\check_extlib_gzip.ps1
```

Linux 候选包放在 `release/linux_x64/extlibs/gzip`，在原生 Linux
文件系统运行 `bash tools/check_extlib_gzip.sh`。这两套脚本保留完整包
验收，包括仍然失败的发布边界，不应把已通过的 Reader 用例视作整包通过。

验证报告、基线指纹及恢复归档见
[交付收据](../../../release-materials/provenance/gzip-reader-metadata-runtime-20261203.json)。
