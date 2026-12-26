# 墨页 · xlang 桌面助手

墨页将 xllm、XUI、本地资料检索和 MCP stdio 接到一个会话。默认离线，练习模式只展示指引和本地计数结果。生成式回答需要自行配置兼容 Chat Completions 流式接口的模型。

## 核心流程回归

从仓库根目录运行。使用 Windows x64 SDK 和仓库内的 xllm 绑定，不向 SDK 安装扩展。以下检查只访问临时文件、本机回环服务和自己编译的计数进程。

~~~powershell
$xl = ".\release\win_x64\xl.exe"
$src = ".\examples\showcase\assistant"
$out = ".\build\showcase\assistant"
New-Item -ItemType Directory -Force -Path $out | Out-Null
& $xl build "$src\counter.xl" -o "$out\counter.exe"
$counter = (Resolve-Path "$out\counter.exe").Path
& $xl run "$src\check_library.xl"
& $xl run "$src\check_mcp.xl" -- $counter
& $xl run "$src\check_session.xl" --extlibs lib\bindings -- $counter
& $xl run "$src\check_stream.xl" --extlibs lib\bindings -- $counter
~~~

- [资料检查](check_library.xl)验证中英文检索、跨段匹配、重开索引、原件丢失和移除保护。
- [协议检查](check_mcp.xl)启动真实子进程，覆盖发现、拒绝、工具名不匹配、错误参数与调用成功。
- [会话检查](check_session.xl)验证离线计数、拒绝调用和停止生成后不写入上下文。
- [流式检查](check_stream.xl)使用动态回环端口。服务端先发一个汉字，等客户端确实读到再发余下内容。随后挂起请求验证取消，并检查模型提出工具调用后收到的编号、角色与内容。测试使用固定响应，无法说明真实模型的回答质量。

## 实现边界

[会话层](session.xl)在工作线程中调用 xllm。回调只写入加锁的文本区，工作线程退出后才向界面交付完整消息。仅保留内存中最近四个已完成问答作为后续上下文。每轮至多一次工具调用，拒绝、取消和失败的轮次不进上下文。

[客户端](mcp.xl)实现 MCP 2025-06-18 的 [stdio 传输](https://modelcontextprotocol.io/specification/2025-06-18/basic/transports)、[初始化](https://modelcontextprotocol.io/specification/2025-06-18/basic/lifecycle)和[文本工具](https://modelcontextprotocol.io/specification/2025-06-18/server/tools)子集。每次连接和调用都单独启动进程，选择第一页的一个工具，不保留服务端会话。实际执行前再次核对工具名和参数结构。子进程只继承少量路径环境变量，错误输出丢弃，每次会话限时约 10 秒。只应配置可信的本地程序，启动程序本身就会执行它的代码。
