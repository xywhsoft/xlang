# gzip 流式输入配额

以剩余配额读取借用的 Reader，复用 XRT 零字节限额探测，超限时
首个额外字节仍可读取。不改变编解码格式、公开签名或文件提交方式。
验证范围、输入指纹和可恢复归档见
[交付收据](../../../release-materials/provenance/gzip-input-budget-20261204.json)。

以已部署的上一版 Windows gzip 包为基线，校验后重放：

```powershell
$patch = 'dev/extlibs/gzip/input-budget-20261204/package.patch'
git -c core.autocrlf=false -c core.whitespace=cr-at-eol apply --check --unidiff-zero --directory=release/win_x64 $patch
git -c core.autocrlf=false -c core.whitespace=cr-at-eol apply --unidiff-zero --directory=release/win_x64 $patch
```

Windows 使用 `pwsh -NoProfile -File tools/check_extlib_gzip.ps1`；
Linux 候选使用 `bash tools/check_extlib_gzip.sh`。
保留原闭态回滚和顶层 AOT 子门禁；本变化不关闭 RFS 或 M2。
