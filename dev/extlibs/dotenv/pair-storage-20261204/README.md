# dotenv 键值正文合并分配

每条记录的 NUL 结尾键和值存入同一块拥有内存；XRT 映射仍保存独立的
字节键以便查找。保留公开接口、配置整体替换、环境写入及借用值合同。
证据与恢复归档见[交付收据](../../../release-materials/provenance/dotenv-pair-storage-20261204.json)。

以已部署的上一版 Windows 包为基线，先校验，再重放：

```powershell
$patch = 'dev/extlibs/dotenv/pair-storage-20261204/package.patch'
git -c core.autocrlf=false -c core.whitespace=cr-at-eol apply --check --unidiff-zero --directory=release/win_x64/extlibs/dotenv $patch
git -c core.autocrlf=false -c core.whitespace=cr-at-eol apply --unidiff-zero --directory=release/win_x64/extlibs/dotenv $patch
```

Windows 使用 `pwsh -NoProfile -File release/win_x64/extlibs/dotenv/test/check.ps1`，
Linux 候选使用 `bash release/linux_x64/extlibs/dotenv/test/check.sh`。
默认门禁保留原顶层生命周期正例，不以普通 AOT 代替它。
