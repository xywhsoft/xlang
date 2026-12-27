# pcap 2.0.1

纯 xlang 离线抓包文件读写。按记录读取，保留原始字节和截短信息。无需抓包驱动。此包不打开网络接口。

```xl
import pcap

auto input = pcap.Reader("sample.pcapng")
try
    while true
        auto packet = input.next()
        if packet == null then break end
        println(pcap.linktypeName(packet.linkType))
        println(packet.data.length)
        println(packet.originalLength)
    end
finally
    input.close()
end
```

## 读取

- `Reader(filename, maxPacket = 16777216)` 依据文件头识别格式和字节序，默认允许单条记录最多 16 MiB，按需调整。读取常规文件，打开后请勿在其他地方改写它。
- `next()` 返回独立的 `Packet`，正常到达文件末尾时返回 `null`。`rewind()` 回到首条记录之前。文件结构错误、声明长度越界、超出限制或未知接口会抛出 `ValueError`，读取失败后关闭文件。底层文件错误直接向调用者报告。`close()` 可重复调用。
- `data` 是实际保存的字节，`originalLength` 为原始长度，`truncated()` 判断抓包时是否只保存了前缀。另有 `linkType`、`snapLen`、从零起算的 `section` 和 `interfaceId`。文件损坏导致的字节缺失会报错。
- `hasTimestamp` 为真时，可取 `seconds` 和 `nanoseconds`。保留原始 `ticks`、分辨率编码 `resolution` 和秒偏移 `timeOffset`。全程使用整数运算，不足一纳秒的部分向下取整。简单包块没有时间戳。
- 读取器提供 `isPcapng()`、`bigEndian()`、`section()`、`interfaceCount()`、`linkType(id)`、`snapLen(id)`、`resolution(id)`。后三个接口默认查询编号 0。PCAPNG 的接口随 `next()` 逐步读入，切换节后重新编号。经典 PCAP 可用 `fcsBytes()` 查询文件头声明的帧校验序列长度，未知时返回 -1。

## 写入

```xl
import pcap

auto output = pcap.Writer("sample.pcapng", snapLen = 14, pcapng = true)
try
    bytes frame = codec.hexDecode("0200000000010200000000020800")
    output.write(frame, 1700000000, 125000000, originalLength = 60)
    output.close()
finally
    output.abort()
end
```

- `Writer(filename, linkType = 1, snapLen = 65535, nanosecond = false, bigEndian = false, pcapng = false, fcsBytes = -1)` 默认写小端、微秒精度的经典 PCAP。格式由参数决定，扩展名不参与判断。仅经典 PCAP 可指定 0 到 30 的偶数 FCS 字节数。
- `write(data, seconds, nanoseconds = 0, originalLength = -1, interfaceId = 0)` 的小数部分始终用纳秒表示。微秒模式要求是 1000 的整数倍。默认原始长度等于实际长度。数据大于快照上限时会拒绝，调用者可显式传入前缀并记录原始长度。
- PCAPNG 可通过 `addInterface(linkType, snapLen = 65535, nanosecond = false)` 增加接口并取得编号，快照上限 0 表示不限。`writeSimple(data, originalLength = -1)` 在接口 0 写无时间戳记录，保存长度必须能从快照上限与原始长度推导。
- `close()` 关闭临时文件后替换目标，`abort()` 或析构取消未发布的写入。写入 I/O 失败会取消输出。建议按范例仅在全部写入成功后调用 `close()`。

## 范围与验证

旧接口 `ethType`、`ipv4Proto` 和 TCP 头解析遇到截短或无效的十六进制头部时返回 0，并清空对应的上一次解析结果。这个兼容行为仅限字符串辅助接口。读取损坏的抓包文件仍会抛出错误。

经典 PCAP 2.4 支持大小端、微秒和纳秒。PCAPNG 1.0 支持多节、多接口、增强包块、简单包块和旧式包块，读取十进制 0 到 18 与二进制 0 到 63 的分辨率指数及有符号时间偏移。秒数须在有符号 64 位范围内。写出单节，时间精度选微秒或纳秒。跳过其他块和非时间选项，不保留注释、名称解析等附加元数据。1.0 的 23 个辅助函数仍可用，其中按上次报头取值的函数共享状态，并发处理时请直接使用独立记录。

在仓库根目录运行以下命令。依赖 Python 3.12，dpkt 仅用于对照验证，下载存放在外部工作目录。

```text
python -B tools/check_pcap_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild
```

验证器独立构造六种布局各 1024 条记录，用 dpkt 回读并逐字节比较 JIT 和 AOT 的写出结果。另测混合节、时间精度、文件截断、写入取消和旧接口。将 `XLANG_PACKAGE_PATH` 指向解包的 extlibs 后运行 `xl run lib/bindings/pcap/examples/records.xl`。
