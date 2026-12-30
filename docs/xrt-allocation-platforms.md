# XRT 扩展包在两个平台上的内存分配对照

[Windows 记录](../dev/release-materials/provenance/xrt-bench-932-windows-20261230.json) · [Linux 记录](../dev/release-materials/provenance/xrt-bench-932-linux-20261230.json) · [接入进度](xrt-extension-integration.md)

932 版的 25 个包共测 266 组。Windows 有 189 组、Linux 有 188 组与手写 C 一致，其中 188 组在两个平台都一致。

每组在各自平台交替运行 7 对程序，分别记录首次调用和连续 128 次调用。每对的 XRT 分配和扩容次数都相同才计为一致。静态和动态链接分开计数。这些数字不代表调用耗时、其他分配器的成本或整包性能。

最后一栏列出两个平台的逐对差异记录不同的场景。两端通过组数相同，也可能有不同的分配次数或发生在不同轮次。

| 包 | 实测 | Windows 一致 | Linux 一致 | 两端都一致 | 两端差异记录不同的场景 |
| --- | ---: | ---: | ---: | ---: | --- |
| [xacme](../lib/bindings/xacme/README.md) | 4 | 3 | 3 | 3 | — |
| [xcron](../lib/bindings/xcron/README.md) | 16 | 8 | 8 | 8 | — |
| [xhttp](../lib/bindings/xhttp/README.md) | 50 | 30 | 30 | 30 | — |
| [xhttp-client](../lib/bindings/xhttp-client/README.md) | 10 | 6 | 6 | 6 | `dynamic/open`、`static/open` |
| [xhttp-policy](../lib/bindings/xhttp-policy/README.md) | 4 | 4 | 4 | 4 | — |
| [xhttp-server](../lib/bindings/xhttp-server/README.md) | 40 | 24 | 24 | 24 | — |
| [ximap](../lib/bindings/ximap/README.md) | 4 | 4 | 4 | 4 | — |
| [xjwt](../lib/bindings/xjwt/README.md) | 4 | 4 | 4 | 4 | — |
| [xllm](../lib/bindings/xllm/README.md) | 8 | 6 | 6 | 6 | — |
| [xllm-session](../lib/bindings/xllm-session/README.md) | 8 | 4 | 4 | 4 | — |
| [xmail](../lib/bindings/xmail/README.md) | 16 | 10 | 10 | 10 | — |
| [xmqtt](../lib/bindings/xmqtt/README.md) | 20 | 16 | 16 | 16 | — |
| [xoauth2](../lib/bindings/xoauth2/README.md) | 6 | 4 | 4 | 4 | — |
| [xpop3](../lib/bindings/xpop3/README.md) | 4 | 4 | 4 | 4 | — |
| [xredis](../lib/bindings/xredis/README.md) | 4 | 4 | 4 | 4 | — |
| [xrpc](../lib/bindings/xrpc/README.md) | 4 | 4 | 4 | 4 | — |
| [xrudp](../lib/bindings/xrudp/README.md) | 4 | 4 | 4 | 4 | — |
| [xsmtp](../lib/bindings/xsmtp/README.md) | 4 | 4 | 4 | 4 | — |
| [xssh](../lib/bindings/xssh/README.md) | 4 | 4 | 4 | 4 | — |
| [xtp](../lib/bindings/xtp/README.md) | 4 | 4 | 4 | 4 | — |
| [xwork](../lib/bindings/xwork/README.md) | 12 | 10 | 10 | 10 | — |
| [xws](../lib/bindings/xws/README.md) | 6 | 6 | 6 | 6 | — |
| [xws-client](../lib/bindings/xws-client/README.md) | 6 | 4 | 4 | 4 | — |
| [xws-group](../lib/bindings/xws-group/README.md) | 8 | 8 | 7 | 7 | `static/batch` |
| [xws-server](../lib/bindings/xws-server/README.md) | 16 | 10 | 10 | 10 | `dynamic/dispatch`、`dynamic/dispatch_copy`、`static/dispatch`、`static/dispatch_copy` |
