# xxHash Reader 查询与错误快照

补丁以 Windows 发布目录先前的包为基线。在仓库根目录执行：

```powershell
$patch = 'dev/extlibs/xxhash/reader-metadata-20261203/package.patch'
git -c core.autocrlf=false -c core.whitespace=cr-at-eol apply --check --unidiff-zero --directory=release/win_x64 $patch
git -c core.autocrlf=false -c core.whitespace=cr-at-eol apply --unidiff-zero --directory=release/win_x64 $patch
.\tools\check_extlib_xxhash.ps1
```

Linux 候选放在 `release/linux_x64/extlibs/xxhash`，在原生 Linux
文件系统运行 `bash tools/check_extlib_xxhash.sh`。两端保留顶层对象
真实退出测试。该包不再用 `snprintf` 复制诊断，但用户 C 环境的通用
截断缺陷由无包负控独立追踪。

基线、原始报告和恢复归档见
[交付收据](../../../release-materials/provenance/xxhash-reader-metadata-runtime-20261203.json)。
