# snmp 2.0.0

用纯 xlang 读取明确配置的 SNMPv2c 应用指标，或为本机应用生成只读 GET 应答。仅适用于授权的隔离监控环境。[SNMPv2c 的 community 随报文传输](https://www.rfc-editor.org/rfc/rfc1901.html)，没有加密保护。不要将报文、community 或测试用配置提交到仓库。

## 读取指标

在包目录运行 `xl run examples/read.xl -- 1161 community.bin 1.3.6.1.4.1.32473.1.0`。示例假定自己的本机应用在该端口提供一个 Integer32 指标。文件内容是 community 的原始字节，换行也会计入。

```xl
import snmp

array<string> names = ["1.3.6.1.4.1.32473.1.0","1.3.6.1.4.1.32473.2.0"]
auto address = NetAddress.parse("127.0.0.1",1161)
auto reply = snmp.get(address,file.readBytes("community.bin"),names)
if reply.errorStatus != 0
    println(snmp.errorName(reply.errorStatus))
else
    for item in reply.variables
        println(item.oid + " " + snmp.berName(item.tag))
    end
end
```

- `get(address, community, oids, timeoutMs=3000, retries=1)` 使用 UDP 关联一个指定端点。1 至 128 个 OID，community 为 1 至 255 字节，总超时预算 1 至 60000 毫秒，最多重发 3 次。忽略来源、版本、community、请求号、OID 顺序不匹配和无法解析的报文。超时抛出 `TimeoutError`。
- 先检查 `Response.errorStatus` 和 `errorIndex`。非零索引从 1 开始。成功后按顺序读取 `variables`，用 `missing()` 识别 noSuchObject 和 noSuchInstance。Integer32 用 `signedNumber()`，Counter32、Counter64、Gauge32 和 TimeTicks 用 `unsignedNumber()`，对象标识用 `objectId()`。原始值字节位于 `data`，不含 BER 标签和长度。
- `getRequest(requestId, community, oids)`、`getResponse(data, requestId, community, oids)` 可与自有传输层组合。报文最多 65507 字节，字段使用确定长度。解析器兼容 pyasn1 0.6.2 在部分负数边界附加的一个符号字节。
- `answerGet(request, community, metrics, maxBytes=65507)` 按请求顺序查找调用方提供的至多 1024 个指标，同名取第一项。可用 `signedMetric`、`unsignedMetric` 或 `Variable(oid,tag,data)` 构造。未提供的对象返回 noSuchObject，过大的应答返回 tooBig。无效请求抛出 `ValueError`，监听方应丢弃。参见[本机应答测试](test/respond.xl)。
- 兼容已有的名称查询函数和十六进制 BER 接口。编码返回完整 TLV，`oidDecode`、`intDecode` 只读取内容。OID 为 2 至 128 个无前导零的十进制分量，支持 32 位无符号分量。无效输入会被拒绝。

## 复查与限制

在仓库根目录运行，使用 Windows x64、Python 3.12+ 和现有 xl。

```powershell
python -B tools/check_snmp_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild
```

脚本在外部目录校验并加载 PySNMP 7.1.22 和 pyasn1 0.6.2。回环 UDP 对端使用临时随机 community，双向验证 [GET 与 Response](https://www.rfc-editor.org/rfc/rfc3416.html#section-4.2.1)。覆盖 11 项批量读取、64 位无符号上界、长字节串、错包、丢包重发、超时、异常值与错误状态。未实现 SNMPv3、MIB 文本装载、写操作、通知和常驻代理。其他平台、IPv6 和真实设备互通尚待验证。
