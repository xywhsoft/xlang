# canbus 2.0.0

用纯 xlang 连接指定的 [socketcand](https://github.com/linux-can/socketcand/tree/343fad6ff62fb3dd1275c4e33a08dc382c987020)，在 RAW 模式收发经典 CAN 和 CAN FD 数据帧。Linux 侧使用已配置的 [SocketCAN](https://docs.kernel.org/networking/can.html) 接口。库不会发现、启用或重新配置设备。

## 接入

```xl
import canbus

auto bus = canbus.Bus("127.0.0.1","vcan0",29536,5000)
try
    auto frame = bus.receive()
    println(frame.id,codec.hexEncode(frame.data))
finally
    bus.close()
end
```

示例假定已在本机提供虚拟总线。只连接授权的可信环境。socketcand 本身使用明文 TCP，建议限制到本机或受保护的链路。随包的[交互样例](examples/demo.xl)会发送数据，仅供验证器的隔离测试总线使用。勿在运行中的车辆或设备上执行这些样例。

- `Bus(host,bus,port=29536,timeoutMs=5000)` 连接并选择接口，完成 RAW 握手。一个连接由一个调用方顺序使用。接收超时抛出 `TimeoutError`，保留未完成消息，可继续读取。协议错误、连接断开或发送失败会关闭连接。重复关闭安全。
- `Frame(id,data,extended=false,fd=false,flags=0)` 的数据是 bytes。标准 ID 为 0 到 0x7ff，扩展 ID 为 0 到 0x1fffffff。低值扩展 ID 仍需指定 extended。经典帧接受 0 到 8 字节。FD 还接受 12、16、20、24、32、48、64 字节，flags 的位 0 表示 BRS，位 1 表示 ESI。接收帧的 `timestampUs` 为远端的微秒时间戳。
- `bus.send(frame)` 只等待传输缓冲排空。服务端不返回每帧确认，故无法承诺对端接收成功。FD 需要支持 [fdsend 和 fdframe](https://github.com/linux-can/socketcand/blob/343fad6ff62fb3dd1275c4e33a08dc382c987020/doc/protocol.md) 的服务端及相应总线配置。暂不提供远程帧、错误帧订阅、周期发送或直连硬件驱动。
- `command(frame)` 和 `parse(text)` 处理 socketcand 报文。1.x 的 `buildStd`、`buildExt`、`getId`、`getDlc`、`getData`、`isExtended`、`frameLen` 仍读写原有十六进制格式。`unpack` 和 `frame.pack()` 转换经典帧。非法 ID、截断、DLC 不符和非十六进制内容抛出 `ValueError`。

## 验证

Windows x64 下使用 Python 3.12+、xl、配套 Linux x64 Clang 工具链、7-Zip、QEMU 和 CorePure64-16.2.iso。在仓库根目录运行

```powershell
python -B tools/check_canbus_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild
```

可用 `--vm` 指向包含 ISO 与 qemu 子目录的路径，用 `--seven` 指定 7z.exe。固定并检查 Debian 6.1 内核、BusyBox、can-utils、socketcand 源码及 Tiny Core 用户空间的哈希。虚拟机不挂载宿主磁盘，只转发一个本地端口。独立的 candump 记录双向流量，cansend 按帧返回响应。另用本地测试服务检查接口拒绝、拆包、超时恢复、连续消息与错误关闭。尚未验证物理接口、总线负载或其他宿主平台。
