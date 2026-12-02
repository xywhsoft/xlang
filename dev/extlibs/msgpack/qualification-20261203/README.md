# MessagePack 对象遍历与 HEX 输入

生产编码器按插入顺序借用字典项。相同 4,096 项的测试夹具比较
旧索引路径对应的 8,390,656 次底层推进与新游标的 4,096 次推进，
要求完整字节一致，不将次数比当作速度比。逐点内存故障测试验证
游标成对结束、源不变、无存活泄漏，恢复后的结果仍字节相同。

`fromHex(string text) as Buffer` 不变；C 增加计长
`xmsgpack_from_hex_view`。不改变 CBOR 等其他扩展或主线。计长
入口借用文本，旧 C 接口仍可用，不牺牲空值、NUL、范围或内存错误。
XRT 仍执行实际校验和解码。双语范例的五行输出不变。

门禁从仓库根目录运行：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File release/win_x64/extlibs/msgpack/test/check.ps1
```

```sh
bash release/linux_x64/extlibs/msgpack/test/check.sh
```

`package.patch` 相对于原包，可用
`git -c core.autocrlf=false apply --check --unidiff-zero <patch>`
核对。完整包、报告和离线官网详情见
[交付证据](../../../release-materials/provenance/msgpack-extension-runtime-20261203.json)。
