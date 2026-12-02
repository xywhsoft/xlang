# CBOR 计长 HEX 输入交付

XLang `cbor.fromHex(string text) as Buffer` 借用 `xstrview`，不做
NUL 前置扫描或 C 字符串转换；实际解码和必要的校验仍由 XRT 完成。
C 可调用 `xcbor_from_hex_view`，原零终止入口和其他 ABI 保留。
两份范例的七行输出相同。格式错误、内嵌 NUL、无终止符片段和逐点
内存失败仍由门禁分别检查；不把少扫一遍等同于已实测吞吐提升。

从仓库根目录执行：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File release/win_x64/extlibs/cbor/test/check.ps1
```

```sh
bash release/linux_x64/extlibs/cbor/test/check.sh
```

恢复补丁相对于本轮原包，使用
`git -c core.autocrlf=false apply --check --unidiff-zero <patch>`
验后应用；也可用[交付证据](../../../release-materials/provenance/cbor-extension-runtime-20261203.json)
中的完整 ZIP。现行 IDE 命令签名不变，发布级全局目录绑定仍需收口。
