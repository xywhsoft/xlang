# ZIP 平台发布布局验收

补丁包含 ZIP 的 Windows/Linux 门禁、C 中央范例引用和文档。生产代码、
依赖清单及 API/ABI 不变，不新增旧路径别名。以现有 Windows ZIP 包与中央
范例为基线，核对[交付收据](../../../release-materials/provenance/zip-platform-layout-20261204.json)
后可重放：

```powershell
$patch = 'dev/extlibs/zip/platform-layout-20261204/package.patch'
git -c core.autocrlf=false -c core.whitespace=cr-at-eol apply --check --unidiff-zero --directory=release/win_x64 $patch
git -c core.autocrlf=false -c core.whitespace=cr-at-eol apply --unidiff-zero --directory=release/win_x64 $patch
```

Windows：`release/win_x64/extlibs/zip/test/check.ps1`。
Linux 隔离依赖候选：`bash release/linux_x64/extlibs/zip/test/check.sh`。
RFS 仍开放。另可在新的空工作目录中用当前平台 `xl run` 执行
`root_probe.c` 绝对路径，或 `xl build` 后运行，核对四个根句柄原语；
夹具不验证 ZIP 事务或并发目录安全。
