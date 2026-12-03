# BZip2 Reader 查询边界

在 Windows 原包字节基线上，从仓库根目录校验并重放：

```powershell
$patch = 'dev/extlibs/bz2/reader-metadata-20261203/package.patch'
git -c core.autocrlf=false -c core.whitespace=cr-at-eol apply --check --unidiff-zero --directory=release/win_x64 $patch
git -c core.autocrlf=false -c core.whitespace=cr-at-eol apply --unidiff-zero --directory=release/win_x64 $patch
```

补丁含中央独立 C 范例的目录修复。归档同时保存未修改的 `_bzip2` 后端。
门禁为 `tools/check_extlib_bz2.ps1` 和 `tools/check_extlib_bz2.sh`。
两端报告及恢复路径见[交付收据](../../../release-materials/provenance/bz2-reader-metadata-runtime-20261203.json)。
