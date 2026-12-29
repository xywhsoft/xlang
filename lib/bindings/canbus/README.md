# canbus 2.1.0

可以直接使用 Linux 本机的 SocketCAN，也可以用 xlang 连接指定的 [socketcand](https://github.com/linux-can/socketcand/tree/343fad6ff62fb3dd1275c4e33a08dc382c987020)，在 RAW 模式收发经典 CAN 和 CAN FD 数据帧。Linux 侧使用已配置的 [SocketCAN](https://docs.kernel.org/networking/can.html) 接口。库不会发现、启用或重新配置设备。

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
- `bus.send(frame)` 只等待传输缓冲排空。服务端不返回每帧确认，故无法承诺对端接收成功。FD 需要支持 [fdsend 和 fdframe](https://github.com/linux-can/socketcand/blob/343fad6ff62fb3dd1275c4e33a08dc382c987020/doc/protocol.md) 的服务端及相应总线配置。网关接口暂不提供远程帧、错误帧订阅或周期发送。
- `command(frame)` 和 `parse(text)` 处理 socketcand 报文。1.x 的 `buildStd`、`buildExt`、`getId`、`getDlc`、`getData`、`isExtended`、`frameLen` 仍读写原有十六进制格式。`unpack` 和 `frame.pack()` 转换经典帧。非法 ID、截断、DLC 不符和非十六进制内容抛出 `ValueError`。

## Linux 本机直连

`SocketCAN(bus, fd=false, timeoutMs=5000)` 在 Linux 上直接绑定一个已有的 CAN 网络接口，默认只接收经典数据帧。设为 `fd=true` 同时接受经典帧与 CAN FD，要求接口的 MTU 支持 FD。此接口使用内核的 [SocketCAN RAW 套接字](https://docs.kernel.org/networking/can.html)，不需要启动网关。只在已配置、已授权的接口上使用。下面的示例只接收数据。

```xl
import canbus

auto listener = canbus.SocketCAN("vcan0",fd=true,timeoutMs=1000)
try
    listener.setFilter(0x120,mask=0x7f0)
    try
        auto frame = listener.receive()
        println(frame.id,frame.timestampUs,codec.hexEncode(frame.data))
    catch TimeoutError expired
        println("一秒内没有匹配帧")
    end
finally
    listener.close()
end
```

- `hasSocketCAN()` 查询当前构建是否带有 Linux 后端。它不探测实际设备、权限或驱动。平台不支持时创建对象会抛出 `RuntimeError`。设备或内核操作失败会抛出带 errno 的 `IOError`。
- `setFilter(id, extended=false, mask=-1)` 替换当前接收规则。默认完整匹配标识符。自定义掩码中值为 1 的位必须相同。例如上面的掩码匹配标准 ID 0x120 到 0x12f。即使数值相同，标准 ID 和扩展 ID 也不会混淆。掩码为零时匹配指定类型的所有 ID。`clearFilter()` 恢复接收两种 ID。修改规则不会清空已排队的帧。
- `send(frame)` 将完整数据帧提交给本地内核，无法确认其他设备是否接收。`receive()` 每次返回一个独立的 `Frame`。根据内核返回的帧结构大小区分经典帧和 FD，`flags` 只返回 BRS 和 ESI。时间戳 `timestampUs` 来自内核的 [接收时间戳](https://docs.kernel.org/networking/timestamping.html)，按系统时钟记录 Unix 微秒。它不代表硬件时间或单调时间。
- 超时范围为 0 到 2147483647 毫秒。设为 0 只尝试一次。等待超时抛出 `TimeoutError`，同一连接可以继续使用。按顺序使用同一个对象，使用完调用 `close()`。不会接收本套接字自己发出的帧、远程请求帧或错误帧。
- [双套接字范例](integration/loopback.xl)在隔离的 vcan0 上发送和接收一帧。[直连测试](integration/socketcan.xl)依赖独立的 can-utils 应答和两条虚拟总线。两者都只用于隔离测试环境。

## 验证

本机 Windows x64 上可用同一套工具复验两条路径。下列命令在独立目录中编译验证，自动清理临时文件。第一条保留两次构建比对后的 ZIP 和记录。第二条交叉编译 Linux x64 程序并在隔离虚拟机中运行，保留验收记录。

```powershell
python -B tools/core_package_store.py --check canbus --store D:/xlang-dev-materials/core-extlibs/packages --fetch
python -B tools/check_core_linux_aot.py canbus --work D:/xlang-dev-materials/core-extlibs --fetch
```

需要 Python 3.12+、xl、配套 Linux x64 Clang 工具链、7-Zip、QEMU 和 CorePure64-16.2.iso。工具固定并检查 Debian 6.1 内核、BusyBox、can-utils、socketcand 源码及 Tiny Core 用户空间的哈希。虚拟机不挂载宿主磁盘。

Windows 客户端通过仅转发给本机的端口访问测试网关，另用本地测试服务检查接口拒绝、拆包、超时恢复、连续消息与错误关闭。Linux 程序的虚拟机没有外部网卡，先直连 vcan0 与 vcan1，再启动回环地址上的网关。独立的 candump 记录双向流量，cansend 按帧返回响应。尚未在物理总线验证仲裁、负载、电气故障或硬件时间戳。
