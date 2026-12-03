# LZ4 Reader 查询边界

补丁针对 Windows 原包字节基线。从仓库根目录先核对、再重放：

```powershell
$patch = 'dev/extlibs/lz4/reader-metadata-20261203/package.patch'
git -c core.autocrlf=false -c core.whitespace=cr-at-eol apply --check --unidiff-zero --directory=release/win_x64 $patch
git -c core.autocrlf=false -c core.whitespace=cr-at-eol apply --unidiff-zero --directory=release/win_x64 $patch
```

Windows 使用 `tools/check_extlib_lz4.ps1`；Linux 候选在原生目录用
`tools/check_extlib_lz4.sh`。跨包语言回归需要另备 `xxhash`，
它并非 LZ4 核心的外部依赖。双端报告、独立格式对照及恢复路径见
[交付收据](../../../release-materials/provenance/lz4-reader-metadata-runtime-20261203.json)。
