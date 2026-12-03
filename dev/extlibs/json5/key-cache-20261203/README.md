# JSON5 键名缓冲区复用

补丁相对于 `release/win_x64` 中更新前的同一版本包，保留公开接口。
基线和候选完整树的哈希、双平台门禁及实际部署范围见
[交付收据](../../../release-materials/provenance/json5-key-cache-runtime-20261203.json)。
在相同基线且没有更新的包改动时，可以先校验、再重放：

```powershell
$patch = 'dev/extlibs/json5/key-cache-20261203/package.patch'
git -c core.autocrlf=false -c core.whitespace=cr-at-eol apply --check --unidiff-zero --directory=release/win_x64 $patch
git -c core.autocrlf=false -c core.whitespace=cr-at-eol apply --unidiff-zero --directory=release/win_x64 $patch
```

从仓库根目录运行 `release/win_x64/extlibs/json5/test/check.ps1`；
Linux 原生候选使用 `bash release/linux_x64/extlibs/json5/test/check.sh`。
两者保留 [M10](../../../extlib_blockers/var_int_explicit_float.md) 正例，
不得用包内转换绕过。Linux 当前没有已部署的 JSON5 包；可从收据所列
的候选归档恢复源码作本地复验，不把该候选视为正式发布物。
