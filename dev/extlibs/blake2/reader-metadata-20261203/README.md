# BLAKE2 Reader 查询与错误快照

补丁以 Windows 发布目录先前的字节为基线。在仓库根目录执行：

```powershell
$patch = 'dev/extlibs/blake2/reader-metadata-20261203/package.patch'
git -c core.autocrlf=false -c core.whitespace=cr-at-eol apply --check --unidiff-zero --directory=release/win_x64 $patch
git -c core.autocrlf=false -c core.whitespace=cr-at-eol apply --unidiff-zero --directory=release/win_x64 $patch
.\tools\check_extlib_blake2.ps1
```

Linux 候选位于 `release/linux_x64/extlibs/blake2`，在原生 Linux 文件系统
运行 `bash tools/check_extlib_blake2.sh`。保留真实的私有构造负例与顶层
对象退出正例；不以 Reader 通过作为整包通过。

基线指纹、证据和恢复归档见
[交付收据](../../../release-materials/provenance/blake2-reader-metadata-runtime-20261203.json)。
