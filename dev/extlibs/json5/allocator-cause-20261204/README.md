# JSON5 词法分配错误保真

词法器分配失败时保留底层内存错误，避免重写诊断时再次分配。
补丁以 2026-12-03 键缓存修复部署后的 JSON5 包为基线，不改变 API/ABI。
测试结果、精确输入指纹、可恢复归档和适用范围见
[交付收据](../../../release-materials/provenance/json5-allocator-cause-20261204.json)。

仅在相同基线上重放：

```powershell
$patch = 'dev/extlibs/json5/allocator-cause-20261204/package.patch'
git -c core.autocrlf=false -c core.whitespace=cr-at-eol apply --check --unidiff-zero --directory=release/win_x64 $patch
git -c core.autocrlf=false -c core.whitespace=cr-at-eol apply --unidiff-zero --directory=release/win_x64 $patch
```

从仓库根运行包内 `test/check.ps1`；Linux 候选运行 `test/check.sh`。
两者均保留 [M10](../../../extlib_blockers/var_int_explicit_float.md) 数字消费正例。
