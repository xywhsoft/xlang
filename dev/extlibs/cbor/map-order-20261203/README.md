# CBOR 线性字典编码

使用 XRT 公开顺序迭代器保持插入顺序，不逐索引重扫。相同 4,096
项夹具的旧路径对应 8,390,656 次推进，新路径推进 4,096 次，完整
编码字节相同。这是遍历次数，不是吞吐比。预留输出失败时，原始错误、
源树与挂在两条路径上的子字典都不变。

双语 `validate_wire` 范例均在同一报文上检查 decode/encode 后字节一致，
不把这一样本当作任意 CBOR 的规范排序。C ABI、XLang 声明和先前
计长 HEX 桥接均保持不变。

门禁从仓库根目录运行：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File release/win_x64/extlibs/cbor/test/check.ps1
```

```sh
bash release/linux_x64/extlibs/cbor/test/check.sh
```

`package.patch` 相对于已经安装的计长 HEX 版本（`dc7074c82`）。
可用 `git -c core.autocrlf=false apply --check --unidiff-zero <patch>`
核对，或从[交付证据](../../../release-materials/provenance/cbor-map-runtime-20261203.json)
中的 ZIP 恢复完整包。
