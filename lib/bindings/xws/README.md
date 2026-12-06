# xws

`import "xws" as ws` 接入 XRT 的 WebSocket 连接扩展。连接配置、分片 Writer 和连接 Future 属于这个包。帧与 HTTP Upgrade 握手复用标准库，组管理由上游 `xws-group` 提供。

## 设置连接预算

```powershell
xl run lib/bindings/xws/examples/configure_connection.xl
xl run lib/bindings/xws/examples/configure_compressed_connection.xl
```

第一例设置客户端角色、线路帧、逻辑消息和发送队列预算，输出 `client 65536 16384 5000`。第二例将已有的压缩协商结果填入连接配置，限制解压输出，输出 `deflate 12 65536`。

`ControlReserve` 在发送预算中为控制帧留出空间。客户端帧的掩码占用额外线路字节。异步队列预算与线路发送预算分别生效，超时以毫秒为单位。显式子协议只在同步校验时借用。

本阶段的语言候选支持连接配置和预检。连接接管、事件、Writer 和 Future 的原生入口随候选包提供，语言所有权及传输验收继续推进。
