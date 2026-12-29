# xlang 的 25 个 XRT 扩展包入门

第一次使用可以从 `xhttp` 开始。下面的程序尝试追加一组查询条件，遇到错误转义后检查原数据，再提交修正过的条件。无需启动服务。

从[试用包索引](xrt-extension-integration.md#当前候选进度)选择 Windows x64 或 Linux x86-64 原生包，解压到新目录。在包含 `xl.exe` 或 `xl` 和 `extlibs` 的目录打开终端。使用同一份包中的编译器、运行库和扩展库。若之前设置过 `XLANG_PACKAGE_PATH` 或 `XLANG_SDK_ROOT`，请在本次终端中清除这两个覆盖项。

**Windows PowerShell**

```powershell
.\xl.exe run extlibs/xhttp/examples/append_query_safely.xl
.\xl.exe build extlibs/xhttp/examples/append_query_safely.xl -o query-demo.exe
.\query-demo.exe
```

**Linux**

```sh
./xl run extlibs/xhttp/examples/append_query_safely.xl
./xl build extlibs/xhttp/examples/append_query_safely.xl -o query-demo
./query-demo
```

第一条命令立即运行源码。后两条命令生成并运行独立程序。两次输出都应为

```text
bad escape 11
page=1
accepted 13 20
```

`11` 是错误转义的起始字节偏移，从零开始计数。“茶”占三个 UTF-8 字节。第二行仍是原来的页码，说明失败的追加没有写入半组条件。最后一行表示重试时读完了 13 个字节，`size` 的值为 `20`。

## 换一个范例

把命令中的源码路径替换成下表的文件路径。点击路径可查看仓库里的源码，点击包名可查看这个包的用法。输出栏用换行区分多行结果。

这些程序使用本地数据或本机回环连接。HTTP 客户端和 Redis 范例会在本机临时监听端口。模型相关的三个范例在本地构造配置、请求和计划，运行时无需模型服务或密钥。

### HTTP 与 WebSocket

| 包 | 练习 | 安装包内的源码路径 | 预期输出 |
| --- | --- | --- | --- |
| [xhttp](../lib/bindings/xhttp/README.md) | 追加条件时定位错误的百分号，检查原有页码，再重试 | [`extlibs/xhttp/examples/append_query_safely.xl`](../lib/bindings/xhttp/examples/append_query_safely.xl) | `bad escape 11`<br>`page=1`<br>`accepted 13 20` |
| [xhttp-policy](../lib/bindings/xhttp-policy/README.md) | 已有第 2 到 4 字节时，算出还要请求的两个区间 | [`extlibs/xhttp-policy/examples/find_uncached_bytes.xl`](../lib/bindings/xhttp-policy/examples/find_uncached_bytes.xl) | `request bytes 0 1`<br>`request bytes 5 9` |
| [xhttp-server](../lib/bindings/xhttp-server/README.md) | 匹配带尾部通配符的路径，保留编码过的斜杠 | [`extlibs/xhttp-server/examples/route_pattern.xl`](../lib/bindings/xhttp-server/examples/route_pattern.xl) | `lee a%2Fb/c` |
| [xhttp-client](../lib/bindings/xhttp-client/README.md) | 用本机回环连接发出 GET，读取状态码和正文 | [`extlibs/xhttp-client/examples/get_over_loopback.xl`](../lib/bindings/xhttp-client/examples/get_over_loopback.xl) | `200 hello` |
| [xws](../lib/bindings/xws/README.md) | 设置客户端模式，核对连接配置 | [`extlibs/xws/examples/configure_connection.xl`](../lib/bindings/xws/examples/configure_connection.xl) | `client 65536 16384 5000` |
| [xws-client](../lib/bindings/xws-client/README.md) | 检查握手响应选中了哪个子协议 | [`extlibs/xws-client/examples/check_subprotocol.xl`](../lib/bindings/xws-client/examples/check_subprotocol.xl) | `demo.v1 false`<br>`demo.v2 true` |
| [xws-server](../lib/bindings/xws-server/README.md) | 从客户端给出的两个选项中确认服务端最终选中的子协议 | [`extlibs/xws-server/examples/check_subprotocol.xl`](../lib/bindings/xws-server/examples/check_subprotocol.xl) | `chat.v1 false`<br>`chat.v2 true` |
| [xws-group](../lib/bindings/xws-group/README.md) | 对空连接组拍快照，封闭后等待发送操作结束 | [`extlibs/xws-group/examples/group_lifecycle.xl`](../lib/bindings/xws-group/examples/group_lifecycle.xl) | `0 0 true` |

### 任务、网络与中间件

| 包 | 练习 | 安装包内的源码路径 | 预期输出 |
| --- | --- | --- | --- |
| [xcron](../lib/bindings/xcron/README.md) | 让工作线程唤醒正在等待的调度器 | [`extlibs/xcron/examples/wake_scheduler.xl`](../lib/bindings/xcron/examples/wake_scheduler.xl) | `woken 0` |
| [xmqtt](../lib/bindings/xmqtt/README.md) | 首部尚未收齐时保留前缀，再算出完整帧长度 | [`extlibs/xmqtt/examples/measure_a_split_header.xl`](../lib/bindings/xmqtt/examples/measure_a_split_header.xl) | `more`<br>`131` |
| [xredis](../lib/bindings/xredis/README.md) | 向本机的模拟服务发送 PING 并读取一条响应 | [`extlibs/xredis/examples/client_ping.xl`](../lib/bindings/xredis/examples/client_ping.xl) | `PING -> PONG` |
| [xrpc](../lib/bindings/xrpc/README.md) | 区分批量请求中的方法调用和通知 | [`extlibs/xrpc/examples/decode_requests.xl`](../lib/bindings/xrpc/examples/decode_requests.xl) | `call "add" id 42`<br>`notification "log"` |
| [xrudp](../lib/bindings/xrudp/README.md) | 向确认记录加入序号，查看两个区间如何合并 | [`extlibs/xrudp/examples/ack_ranges.xl`](../lib/bindings/xrudp/examples/ack_ranges.xl) | `ranges before 2`<br>`merged 5 7`<br>`largest at 101` |
| [xssh](../lib/bindings/xssh/README.md) | 由三字节载荷算出填充长度、包长字段和实际传输字节数 | [`extlibs/xssh/examples/packet_dimensions.xl`](../lib/bindings/xssh/examples/packet_dimensions.xl) | `8 12 16` |
| [xtp](../lib/bindings/xtp/README.md) | 编码数组参数，读取含零字节的值的长度 | [`extlibs/xtp/examples/array.xl`](../lib/bindings/xtp/examples/array.xl) | `true 3` |

### 邮件

| 包 | 练习 | 安装包内的源码路径 | 预期输出 |
| --- | --- | --- | --- |
| [xmail](../lib/bindings/xmail/README.md) | 检查重复邮件头和二进制正文的长度 | [`extlibs/xmail/examples/inspect_message.xl`](../lib/bindings/xmail/examples/inspect_message.xl) | `headers 2 tag bytes 6 body bytes 4` |
| [ximap](../lib/bindings/ximap/README.md) | 用游标依次取出服务端声明的能力 | [`extlibs/ximap/examples/capabilities.xl`](../lib/bindings/ximap/examples/capabilities.xl) | `IMAP4rev1`<br>`IDLE`<br>`MOVE` |
| [xpop3](../lib/bindings/xpop3/README.md) | 从 STAT 回复读取邮件数量和总字节数 | [`extlibs/xpop3/examples/mailbox_size.xl`](../lib/bindings/xpop3/examples/mailbox_size.xl) | `12 4096` |
| [xsmtp](../lib/bindings/xsmtp/README.md) | 从多行回复的第一行读取状态码和文本位置 | [`extlibs/xsmtp/examples/reply_line.xl`](../lib/bindings/xsmtp/examples/reply_line.xl) | `250 4 5` |

### 身份与证书

| 包 | 练习 | 安装包内的源码路径 | 预期输出 |
| --- | --- | --- | --- |
| [xjwt](../lib/bindings/xjwt/README.md) | 本地签发测试令牌，校验签发方和受众 | [`extlibs/xjwt/examples/require_issuer_and_audience.xl`](../lib/bindings/xjwt/examples/require_issuer_and_audience.xl) | `example-service` |
| [xoauth2](../lib/bindings/xoauth2/README.md) | 用示例配置生成授权地址，不发起登录 | [`extlibs/xoauth2/examples/select_provider.xl`](../lib/bindings/xoauth2/examples/select_provider.xl) | `GitHub authorization URL prepared locally` |
| [xacme](../lib/bindings/xacme/README.md) | 查询内置 DNS 服务商的序号，处理未知名称 | [`extlibs/xacme/examples/find_provider.xl`](../lib/bindings/xacme/examples/find_provider.xl) | `tencent 2`<br>`local-only unavailable` |

### 模型与智能体

| 包 | 练习 | 安装包内的源码路径 | 预期输出 |
| --- | --- | --- | --- |
| [xllm](../lib/bindings/xllm/README.md) | 查看并修改请求超时和输出词元上限 | [`extlibs/xllm/examples/client_defaults.xl`](../lib/bindings/xllm/examples/client_defaults.xl) | `1800000 65536`<br>`5000 512` |
| [xllm-session](../lib/bindings/xllm-session/README.md) | 合并系统提示和用户消息，读取借用的请求视图 | [`extlibs/xllm-session/examples/borrow_messages.xl`](../lib/bindings/xllm-session/examples/borrow_messages.xl) | `2 今天` |
| [xwork](../lib/bindings/xwork/README.md) | 为两个工具调用生成计划，查看第一个调用声明的文件资源 | [`extlibs/xwork/examples/batch_resource.xl`](../lib/bindings/xwork/examples/batch_resource.xl) | `books.txt 1` |

## 继续练习

- [从 48 节短课开始](xrt-extension-integration.md#从-48-节短课开始)可以按主题逐步学习。解压目录中的 `examples/packages/` 也有各包的练习指南。
- [模型、会话和智能体迁移](xrt-model-4-migration.md)说明了三个 4.0 包需要一起升级的原因。
- [双平台运行记录](xrt-extension-integration.md#2026-12-29-两个-900-版试用包的源码与输出对照)列出了核对范围。这里的 25 个程序都在两个 900 版原生包中通过了即时运行和独立程序运行。
