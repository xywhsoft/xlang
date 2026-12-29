# 墨页 · xlang 桌面助手

墨页将 xllm、XUI、本地资料检索和 MCP stdio 接到一个会话。默认离线，练习模式只展示指引和本地计数结果。生成式回答需要自行配置兼容 Chat Completions 流式接口的模型。

## 启动窗口

从仓库根目录运行 [ink.ps1](ink.ps1)。脚本在 build/showcase/assistant 中准备私有扩展目录，不改写 SDK。即时运行取用 SDK 根扩展里的 XGE 动态库，Clang 构建取用目标工具链的静态图形库，两者都使用 lib/bindings/xllm 的源码。

~~~powershell
$ink = ".\examples\showcase\assistant\ink.ps1"
& $ink Run
& $ink Check
& $ink Build
& $ink Verify
~~~

四条命令分别用于打开 [工程](ink.xlp)、执行所有脚本检查、构建并检查独立窗口、执行脚本与原生回归。构建后可直接启动 build/showcase/assistant/ink.exe，保留旁边的 counter.exe。缺少 SDK 字体时使用系统微软雅黑。首次运行请尝试以下操作。

1. 在左侧添加本地 UTF-8 的 TXT 或 Markdown 文档，输入关键词并点「检索」。核对摘录，通过「将摘录插入草稿」插入原文及文件名。在草稿中仍可编辑，点击「发送」后才会交给模型。
2. 点击「连接工具」，默认启动同目录下的统计程序。离线时发送「/统计 海风吹过码头」。核对程序名、工具名和参数，先选择「拒绝」。再次发送并选择「执行并回传」，预期字符数为 6、行数为 1。
3. 点击「新对话」清空记录与草稿，保留资料索引和工具连接。生成时可以点「停止」，已执行的工具无法撤销。

本地索引位于用户主目录下的 .xlang-ink/catalog.json，仅保存绝对路径。最多 20 份，每份不超过 256 KiB。检索时重新读取文件，按空行分段，长段以 420 字符窗口、340 字符步长匹配词串及相邻字符对，每份资料保留得分最高的一段，再按相关度排列。相同得分按添加顺序展示。没有向量模型依赖。「移除」只改索引。会话和授权均不写入磁盘。

在「资料 1 / 2」旁点击「上篇」或「下篇」核对文件名和出处。切换只更新预览，按「将摘录插入草稿」才能引用当前来源。可依次插入多份摘录再提问。查不到结果时会清空预览。被移走或无法读取的文件会跳过并显示数量。

Windows x64 的两份文档回归覆盖不同分数和同分排序、CRLF 段落、文件移走与重开。界面回放逐篇添加两份引用，检查切换来源不会改变草稿和对话历史。临时安装中的计数工具、模型回环与授权流程同时通过。

## 网络中断后继续编辑

请求失败、停止或结束后，点击「取回上次提问」，可将上一条实际发送的文本连同当时的资料摘录放回空白草稿。检查文本后手动发送。操作不会自动重放网络请求或 MCP 调用，也不会覆盖非空草稿。生成中和等待工具批准时不可取回。若上次工具可能已经执行，先核对其结果。新对话会清除取回记录。

## 使用模型与外部程序

在启动墨页的 PowerShell 进程中设置环境变量。示例假定本机已有兼容服务，请把模型名改成该服务实际提供的名称。

~~~powershell
$env:INK_BASE_URL = "http://127.0.0.1:11434/v1"
$env:INK_MODEL = "local-model"
& .\build\showcase\assistant\ink.exe
~~~

远程服务使用 HTTPS。若服务需要凭据，由本地凭据管理程序向进程注入 INK_API_KEY。程序不保存密钥。启动时读取配置，发送问题后才建立模型连接。对话会包含已发送的草稿、最近四轮问答和已连接工具的描述与参数结构。收到工具请求时先审阅，确认后工具结果也会发给模型。不要把不适合发送的资料放入问题或交给外部程序。

自有 stdio 服务可用 INK_MCP_EXE 指定可信程序的绝对路径，INK_MCP_ARGS 填 JSON 字符串数组，INK_MCP_TOOL 填工具名，默认选择第一项。参数与程序直接传给进程接口。自有服务需支持本项目的 MCP 子集。离线快捷指令只匹配 text_stats，连接模型后由模型提出工具请求。

## 已验证范围

Windows x64 实测脚本检查通过，Clang 静态编译的流式检查和墨页窗口均正常退出。[窗口回归](main.xl)以隔离索引运行，忽略用户模型、工具与目录配置。检查两个尺寸的布局、导入资料、检索与插入、工具拒绝与批准、重建对话。两种方式输出的 1152 × 756 RGBA 像素一致。图形加载时 libpng 输出了色彩配置警告。图形检查走真实控件与命令处理函数，未自动操作系统窗口。模型网络验证使用本地响应夹具，没有调用远端服务或测量真实模型质量。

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

## 限定检索来源

在检索框输入 `@.md 交接` 只读 Markdown 文件，`@计划 交通` 只搜文件名含「计划」的条目。文件名片段用一个不含空格的词，忽略大小写，目录名不参加匹配。未选中的失效文件不计入跳过数。要搜索以 @ 开头的内容，写成 `@@memo`。检索不会自动发送摘录。
