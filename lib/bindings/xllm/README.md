# xllm

从 56 段离线和本机回环程序开始练习 `import "xllm" as model`。使用 XRT 的 xllm 4.0.0，无需账号或外部网络。从安装目录执行命令，Linux 下将 `.\xl.exe` 换成 `./xl`。

1. 运行 `.\xl.exe run extlibs/xllm/examples/estimate_text.xl`，输出 2 和 4。把 `hello` 缩短为四个字母，观察第一个结果变为 1。上游把所有 ASCII 字符合计后除以四并向上取整，再加上非 ASCII 字符数。这是近似估算，服务端使用的分词器可能给出不同结果。
2. 运行 `.\xl.exe run extlibs/xllm/examples/diagnostic_names.xl`，输出 `xllm.parser parse parse`。依次读出错误来源、发生阶段和原因。试着把错误码换成 `XLLM_ERROR_TIMEOUT`，观察第三项的变化。
3. 运行 `.\xl.exe run extlibs/xllm/examples/message_budget.xl`，先看到空消息的 12，再看到写入 `hello` 后的 14。改成 `hello中文`，对比第一课，看看正文以外的固定开销。
4. 运行 `.\xl.exe run extlibs/xllm/examples/text_part.xl`，输出 `first second`。同一片段写了两次，消息各保留一份。试着删除第二次 `addPart`，观察索引 1 越界时的错误。
5. 运行 `.\xl.exe run extlibs/xllm/examples/file_part.xl`，依次输出 `1 3` 和 `0 3`。第一列是片段数，第二列是先前读出的字节数。改用纯文本后，独立的字节副本仍然有效。
6. 运行 `.\xl.exe run extlibs/xllm/examples/tool_arguments.xl`，依次输出 `today {}` 和 `calendar {"day":1}`。给第一个调用也传入第三个参数，观察省略参数和传入字符串的差别。这里只构造消息，不会执行这些工具。
7. 运行 `.\xl.exe run extlibs/xllm/examples/request_messages.xl`，输出 `2 Hello`。先加系统消息，再把用户消息加入请求。观察原消息关闭后如何读取请求里的副本。
8. 运行 `.\xl.exe run extlibs/xllm/examples/request_options.xl`，输出 `false` 和 `true 256`。温度值与是否启用温度分开保存，试着只改值，观察标志是否变化。
9. 运行 `.\xl.exe run extlibs/xllm/examples/request_time.xl`，输出 `250` 和 `-1 0`。相对超时按毫秒计，绝对截止时间使用单调时钟的微秒值。后一次设置会取消前一个限制。示例里的 0 只为演示替换规则。
10. 运行 `.\xl.exe run extlibs/xllm/examples/request_tools.xl`，输出工具名 `today` 和缺省参数模式 `{"type":"object","properties":{}}`。将末尾的 `true` 改成 `"{}", true`，观察显式模式如何替换缺省值。
11. 运行 `.\xl.exe run extlibs/xllm/examples/profile_lookup.xl`，查看配置 ID 和上下文窗口 `glm-5.2-coding 1000000`，以及输入、输出上限 `999999 131072`。改为 `glm-5.1`，比较两个窗口。共享窗口的输入和输出还要合计考虑。
12. 运行 `.\xl.exe run extlibs/xllm/examples/profile_limits.xl`，先输出 `true` 再输出 `false`。多申请一个输出词元就超过上限。这里做请求参数检查，不会精确计算输入词元。
13. 运行 `.\xl.exe run extlibs/xllm/examples/profile_errors.xl`，先读到 `request model does not match the active model profile` 与 `provider-response false`，修正模型名后看到 `true 0`。试试保存错误文本，再做下一次校验。
14. 运行 `.\xl.exe run extlibs/xllm/examples/profile_custom.xl`，依次输出 `true`、`false`、`true`。比较配置本身有效与请求符合配置这两个条件。试着声明 `XLLM_CAP_PARALLEL_TOOL_CALL`，观察还缺少哪种能力。
15. 运行 `.\xl.exe run extlibs/xllm/examples/client_defaults.xl`，查看超时和输出上限的默认值 `1800000 65536`，再把它们改为 `5000 512`。观察输入窗口和输出上限各自的来源。
16. 运行 `.\xl.exe run extlibs/xllm/examples/client_body.xl`，输出含 `"model":"local"`、`"content":"hi"` 和 `"max_tokens":64` 的完整 JSON。将 `request.stream` 调为 `true`，看看多出了哪些字段。客户端只构造正文，不连接示例地址。
17. 运行 `.\xl.exe run extlibs/xllm/examples/client_profile.xl`，输出 `glm-5.2 131072`。对比第 11 课，注意这次读取的是从客户端独立复制出来的配置。
18. 运行 `.\xl.exe run extlibs/xllm/examples/client_recover.xl`，看到 `client model does not match the model profile`，修正参数后错误码归为 0。显式给出的模型名在创建时需要精确匹配。试着只改变大小写，和第 11 课的查找进行比较。
19. 运行 `.\xl.exe run extlibs/xllm/examples/complete_timeout.xl`，输出 `-2 4`。前一项是调用结果，后一项是具体错误码。绝对截止时间已过，所以不会发送请求。
20. 运行 `.\xl.exe run extlibs/xllm/examples/complete_local.xl`，输出 `200 welcome`。程序会在本机临时端口回复一条固定消息。先看 `main` 怎样检查响应，再看 `localCompletion` 如何发出同步请求。
21. 运行 `.\xl.exe run extlibs/xllm/examples/complete_usage.xl`，输出 `3 2 5`。输入、输出和总词元数来自模拟服务返回的用量记录。试着把读取 `reply.usage` 的语句移到关闭结果之后，观察生命周期检查。
22. 运行 `.\xl.exe run extlibs/xllm/examples/complete_message.xl`，输出 `welcome`。把响应复制到一条空的助理消息中。试着在关闭结果前再复制一次，观察已有内容如何受到保护。

## 兼容旧项目的历史记录

上游已将 `History` 标为弃用。以下三课供已有代码迁移时对照。新项目优先了解 [xllm-session](../xllm-session/README.md)。这里的容器只存储和复制消息。

23. 运行 `.\xl.exe run extlibs/xllm/examples/history_text.xl`，输出 `你好 false`。删除消息后，已保存的文本可以继续使用，原位置已不存在。试试在删除后再追加一条不同的消息。
24. 运行 `.\xl.exe run extlibs/xllm/examples/history_request.xl`，输出 `brief question`。观察请求原有的系统消息位于哪一项。重复追加会再次复制全部历史。
25. 运行 `.\xl.exe run extlibs/xllm/examples/history_response.xl`，输出 `2 welcome`。沿用第 20 课的本机应答，保存助理消息，关闭结果，再从历史中读取。

先检查 `History.open()` 是否为空。写入和移除返回布尔值。省略的文本和工具 ID 按上游空串处理。移除数量为零会失败，数量超过剩余长度时删至末尾。追加到请求失败时保留原来的前缀。

`has(index)` 检查该位置是否有消息。读取字段前先检查消息索引以及相应的片段或工具索引。索引越界会抛出错误。消息中的文本字段可以为空。修改会移动存储，下次查询应重新检查索引。循环多次写入相同文本时，可在循环外保存字符串。

## 取消与异步调用

26. 运行 `.\xl.exe run extlibs/xllm/examples/request_cancel.xl`，输出 `-3 5`。请求保存令牌，来源在调用前取消。对照第 19 课，看看超时和取消的结果码有何区别。
27. 运行 `.\xl.exe run extlibs/xllm/examples/start_reject.xl`，输出 `request output limit exceeds the model profile`。超限请求在启动时被拒绝，检查 `issue` 后即可结束。
28. 运行 `.\xl.exe run extlibs/xllm/examples/start_local.xl`，依次看到 `false` 和 `welcome`。先启动调用，在本机接收连接并查询就绪状态，再发送应答和等待结果。
29. 运行 `.\xl.exe run extlibs/xllm/examples/start_cancel.xl`，输出 `true true`。服务端收完请求后暂不应答。第一个值表示令牌接受了取消请求，第二个表示没有响应。试着打印 `result.result` 和 `issue.code`。取消先结束等待时得到 `-3 5`，接收因中止而先结束时可能得到 `-1 3`，此时检查接收阶段的诊断。与第 26 课对比取消时机。

- `request.setCancel(source.token)` 持有一个独立的 XRT 令牌引用。替换令牌、调用 `clearCancel()` 或关闭请求都会释放原引用。已启动的调用保留自己的子令牌。
- `client.start(request, issue)` 返回空值时先查看诊断。启动后即可释放请求。关闭客户端会结束对该客户端对象的访问。尚未关闭的调用各自持有原生客户端，最后一个调用销毁后才会完成原生释放。
- 首次 `call.wait(issue)` 前可用 `call.futureDone()` 快速查询，或调用 `call.future()` 取得独立的 `CallFuture`。每份引用分别关闭。已经取得的信号在调用关闭后仍能读取状态。在创建线程使用这些对象。
- `signal.waitFor(ms)` 等待传输结束，0 表示立即查询，省略超时时间表示一直等。可选第二个参数 `CancellationToken` 只中断本次等待。超时返回 `XWAIT_TIMEOUT`，令牌取消返回 `XWAIT_CANCELLED`。若要停止模型请求，请用 `call.cancel()`。
- `signal.done` 和 `signal.state` 描述信号，无须取出响应。`XWAIT_OK` 表示等待结束，模型请求仍可能失败。`raiseCause()` 只转发信号自身的错误。传输结束后仍需 `call.wait(issue)` 解析结果。重复解析会得到上游的参数错误。
- 正常路径先等待，再关闭调用，最后关闭结果。需要停止时可先 `call.cancel()` 再等待。直接关闭尚未应答的调用会中止传输。内部关闭等待产生的取消状态不会覆盖模型请求的结果，已经销毁的调用不可再次使用。
- 取消或超时后先检查结果码和 `issue`。若底层同时报告中断，可通过 `result.transportMessage()`、`transportDomain()`、`transportKind()` 和 `transportCode()` 查询。没有附加诊断时文本为空值，数值为零。

## 多个请求共用内容

30. 运行 `.\xl.exe run extlibs/xllm/examples/shared_message.xl`，输出 `first second`。把第一条消息的内容移交给只读对象，再用原消息写第二条。对照第 7 课，区分借用和深复制。
31. 运行 `.\xl.exe run extlibs/xllm/examples/shared_tools.xl`，依次输出 `0 1` 和 `sum 0`。第一行比较移交后两个对象各自持有的工具数量，第二行展示清空工具表后还能读取先前取出的名字。
32. 运行 `.\xl.exe run extlibs/xllm/examples/shared_requests.xl`，依次输出 `2 1` 和 `brief lookup`。两个请求共用前缀和工具。试着只向右边追加消息，观察第一行的变化。

- `Message.moveToShared()` 移交现有内容，原消息保留角色。需要继续修改同一份内容时用第 7 课的 `addMessage` 复制。
- `Request.moveTools()` 只移交自己拥有的工具表。请求只要还借用了工具，就不能移交整张表。先 `clearTools()` 会同时清除借用的和后来追加的工具。
- `addMessageView` 追加一条消息。`setToolsView` 替换整个工具表，传入空表也可清空。两者都复制外层记录，保留对底层内容的引用。检查返回值，失败时原有内容仍然有效。
- 将同一个只读对象传给多个请求后即可关闭该对象。每个请求会单独保留引用，直到它关闭或工具表被替换。这些操作都在创建线程完成。
- 来自 `xllm-session` 的 `Session.buildRequestView` 借用会话历史。用完请求前请保持所有来源会话存活且不变。若要跨越会话变更继续使用请求，请用 `Session.buildRequest` 复制。渲染回调只能通过传入的 `RenderRequest` 追加内容。在回调中通过别名再访问正在构造的 `Request` 会被拒绝。用法见 [会话第 38 至 40 课](../xllm-session/README.md#借用还是复制)。
- 4.0 把工具执行器移到了 xwork。需要一次模型调用时，使用本包的 `Client`。

## 单次模型调用的钩子

33. 运行 `.\xl.exe run extlibs/xllm/examples/wire_replay.xl`，输出 `welcome`。第一次进入 `onResponseBody` 时，`body` 为空。写入一份完整响应，观察模型库如何离线解析它。把应答中的问候语换成自己的文字再运行。
34. 运行 `.\xl.exe run extlibs/xllm/examples/hook_clone.xl`，依次输出 `true`、`welcome` 和 `1`。先在请求副本中追加一句话，再查看序列化结果。调用结束后，原请求还有几条消息？
35. 运行 `.\xl.exe run extlibs/xllm/examples/hook_tool.xl`，依次输出 `1 second` 和 `true`。把保留条件改成 `index == 0`，观察第一个名字的变化。过滤后，工具表会重新编号。
36. 运行 `.\xl.exe run extlibs/xllm/examples/hook_review.xl`，依次输出 `welcome` 和 `true`。修改通过条件，让它接受 `welcome`，观察完成结果能否取到应答。
37. 运行 `.\xl.exe run extlibs/xllm/examples/hook_inherit.xl`，依次输出 `true` 和 `welcome`。请求发出后先恢复默认设置，再启动第二次调用，最后等待第一次调用。比较两次的返回值。

- 优先用 `Request.setHooks(...)`，每次替换整张表。省略的阶段保持为空。无参数时移除整张表，后续调用恢复客户端默认设置。上游已将 `Client.setHooks(...)` 标为兼容接口。调用开始时选择一张表，重试和异步等待沿用该表。注册失败时旧表仍有效。
- `onRequest` 操作上游的深复制请求，使用回调参数读写，避免通过别名访问正在执行的原请求。只在回调期间使用传入的视图。跨回调需要保留的值请先复制，例如读取 `wire.body` 保存字符串。
- `onRequestBody` 收到序列化文本。`onResponseBody` 首次收到空值，保留空值即可正常发送，收到可解析的响应后再次进入。可用 `setBodyCopy` 替换正文，内嵌 NUL 会被拒绝，旧值保持不变。正文长度按字节计算。应答的 `setContentCopy` 修改汇总文本，已生成的内容块保持原样。
- 请求、请求正文、应答正文和最终应答回调返回 `false` 会产生 `XLLM_ERROR_HOOK`。`onToolCall` 返回 `false` 只移除当前工具。`onRetry` 仅在同步调用将要重试时运行，返回 `false` 会保留本次错误并停止重试。本机 429 的两条路径见 [重试测试](test/hook_retry.xl)。

## 逐个读取应答事件

38. 运行 `.\xl.exe run extlibs/xllm/examples/stream_text.xl`，输出 `welcome 7`。第 33 课的固定应答也会产生事件。把回放文字改成“早安”，观察第二个值如何随 UTF-8 字节数改变。
39. 运行 `.\xl.exe run extlibs/xllm/examples/stream_usage.xl`，输出 `5`。在用量事件中保存总数，等调用结束再取出。改成读取 `uOutputTokens`，结果应为 `2`。
40. 运行 `.\xl.exe run extlibs/xllm/examples/stream_wait.xl`，输出 `200`。先启动调用，关闭请求和客户端，再等待结果。试着在等待前后各加一行输出，观察这次离线回放在什么时候收到完成事件。
41. 运行 `.\xl.exe run extlibs/xllm/examples/stream_stop.xl`，依次输出 `-1 true` 和 `-3 true`。两次都返回 `false` 来停止处理。当前上游在离线 JSON 解析中途停止时返回通用错误，在完成事件停止时返回取消。两次诊断码都表示取消。
42. 运行 `.\xl.exe run extlibs/xllm/examples/stream_live.xl`，输出 `checking`。本机服务发送一串服务器推送事件（SSE）。把筛选条件从 `XLLM_EVENT_TEXT_DELTA` 换成 `XLLM_EVENT_REASONING_DELTA`，就能单独读到 `plan`。
43. 运行 `.\xl.exe run extlibs/xllm/examples/stream_tools.xl`，输出 `{"day":1} {}`。同一个内容块里有两次工具调用。按工具编号分别收集参数，收到完整结果后再解析 JSON。接着看[会话第 57 课](../xllm-session/README.md#观察多轮模型应答)。
44. 运行 `.\xl.exe run extlibs/xllm/examples/wait_transport.xl`，依次输出 `timeout`、`ready`、`welcome`。第一次等待超时，第二次只取消等待，第三次收到本机的模拟响应。最后调用 `call.wait(issue)` 解析模型结果。
45. [共享网络引擎](examples/shared_engine.xl)在同一组工作线程上运行两个模型客户端和一个模拟服务。输出 `first welcome` 和 `second welcome`。第一个客户端在收到回复前关闭，正在进行的调用仍能取得结果。
46. [使用自己的 CA](examples/trust_model.xl)将 TLS 课程的公开根证书加入信任库，取快照后创建 HTTPS 客户端。输出 `trusted client ready`。范例只演示配置。本地握手与域名不符时的拒绝行为见[回环测试](test/trust_loopback.xl)。

## 离线检查请求和消息

以下示例只在本机组装对象。无需密钥，不发送请求，也不下载媒体。

47. [图像、音频和 URL 片段](examples/media_parts.xl) 把一个红色像素和一帧静音写入不同片段，再保存图片地址。临时片段关闭后，消息仍持有三份内容。输出 `14 2` 和图片地址。实际可接受的媒体类型由模型提供方决定。
48. [给部署名附加能力描述](examples/profile_binding.xl) 把内置配置绑定到本地客户端。输出 `local-chat true`，表示部署名保留，能力描述同时支持文本输入和输出。
49. [请求选项和结束原因](examples/request_limits.xl) 设置推理强度、停止串和附加字段，读回 `high <end>`、`{"seed":7}`。最后将长度限制的结束原因转换为 `length`。
50. [配对工具结果](examples/tool_result_paths.xl) 分别向请求和历史记录追加工具调用与结果。两次都输出 `sum-1 5`。在同一份对话里只需要追加一次。
51. [保存提供方的附加内容](examples/message_metadata.xl) 区分消息字段和片段字段，原消息关闭后从历史记录读回 `demo {"trace":7}` 和 `note`。
52. [识别续传记录](examples/replay_history.xl) 输出 `history hello`。`Message.hasReplay()` 仅识别助手消息的原生格式前缀，不验证来源。正式请求使用提供方返回的原始数据，不要手写示例标记。通过 `Response.responsesReplay` 读取可选元数据，或复用 `copyTo` 复制整个消息。

53. [比较请求条件和内容](examples/request_conditions.xl) 打印 `tool budget true`、`same conditions true` 和 `new content true`。普通消息改变内容指纹，条件指纹和工具预算保持不变。把 `XLLM_ROLE_USER` 改成 `XLLM_ROLE_SYSTEM`，第二行会变为 `same conditions false`。
54. [离线应答](examples/offline_exchange.xl) 在回调里读取请求正文，返回本地构造的 JSON，输出 `200 welcome`。将 JSON 中的 `welcome` 换成 `早安`，再运行查看中文结果。
55. [原生检查点](examples/checkpoint.xl) 用本地应答演示 Responses 的上下文压缩。输出 `checkpoint true` 和 `assistant text false`。保存检查点时保留完整内容，仅在同一服务与模型范围里重放，不要把它显示为助手回复。
56. [复用消息填写问答](examples/reuse_message.xl) 输出两行 `几点出发？` 和 `八点。`。把第二条消息的角色改为用户，检查 `request.messageRoleAt(c_size(1))` 的变化。

57. [判断中断位置](examples/stream_receipt.xl) 接收本机推送的正文和空白，服务端在结束标记之前关闭连接。输出 `local.42 200 unfinished`。检查 `Completion.result` 确认是否完成。`diagnosticResponseStatus` 保留收到的 HTTP 状态，`requestId` 用于关联这次请求。
58. [区分流中断和服务商拒绝](examples/classify_stream_failure.xl) 用本地交换回调回放两条 Responses 事件流。两次都先收到正文，随后分别输出 `interrupted server_error` 和 `refused insufficient_quota`。检查 `issue.code` 决定如何处理草稿，查看 `issue.providerCode` 获得服务商的具体原因。即使允许三次尝试，两次回放各只发送一次请求。

在 Responses 流中，服务端返回结构化错误时，可以查看 `issue.causeOperation`。`XLLM_SSE_SERVER_DRAFT` 表示已有文本草稿，`XLLM_SSE_TOOL_DRAFT` 表示正在组装尚未分派的工具调用。两者只用于诊断，不授权重发请求。[回放测试](test/stream_failure_contract.xl)也覆盖了没有正文、配额不足和明确拒绝的情况。

`diagnosticLastProgressKind` 记录最近一次实时 SSE 的非空白增量，取值包括 `XLLM_PROGRESS_NONE`、`XLLM_PROGRESS_TEXT`、`XLLM_PROGRESS_REASONING` 和 `XLLM_PROGRESS_TOOL`。`diagnosticLastProgressMs` 从传输开始计时，单位是毫秒，同一毫秒内的有效增量也可能为零。重试回调的 `RetryDiagnostics` 可读 `responseStatus`、`lastProgressKind` 和 `lastProgressMs`。

[工具参数校验](test/invalid_batch.xl) 在任何工具回调之前检查整批参数。若模型返回的参数 JSON 有误，`issue.code` 为 `XLLM_ERROR_TOOL_ARGUMENTS`，本次请求不能自动重发。工具回调自己写入无效参数时则报告 `XLLM_ERROR_HOOK`。

`message.reset(role)` 在创建线程清空正文、推理内容、工具调用和片段，释放附属存储，保留可写的消息对象并设置新角色。指向同一对象的变量都会看到新状态。`addMessage` 已经保存的副本和 `moveToShared` 已经移交的内容保持原样。用完仍需 `close()`。

## 请求预算和离线传输

- `Client.requestConditions` 会固定客户端配置。先设置配置，再读取条件。`Request.estimateToolTokens()` 估算工具定义的开销，`Response.estimateOutputTokens()` 估算本次输出。用 `usage.uReported` 与对应的 `XLLM_USAGE_*` 位标志判断提供方是否上报了该字段。显式上报零和没有上报含义不同。
- `Request.maxRequestBodyBytes` 限制序列化后的正文大小，零表示不限制。`attemptLimit` 为零时沿用客户端设置，设为 1 时只尝试一次。`ModelError.isContextLimit()` 识别请求过大或输入上下文不足。输出达到上限单独处理。
- `ClientConfig.openExchange` 接收同步传输回调。它可以看到序列化后的请求正文，请自行控制保留范围。检查 `cancelled()` 和 `deadline`，不要长时间阻塞。客户端和未结束的调用会保留回调。输入、输出和错误对象只能在当次回调内使用。
- 调用 `output.reply(status, body, requestId)` 写入一次 HTTP 应答。正文和请求编号不能含零字节，编号不超过 159 字节。HTTP 错误也用 `reply` 返回。传输本身失败时可先调用 `error.report(code, message)`，再返回 `false`。注册回调后不会回退到网络。

本批 xllm 包 ABI 为 4。与 xllm-session 或 xwork 一起使用时需要同批构建的 4.0 版本。`Request.setReplayIdentity` 接收至多 64 字节、不含零字节的非机密身份标记。以空串恢复上游默认行为。不要传入密钥。只有支持将推理字段作为输入的端点才应开启 `XLLM_CAP_REASONING_REPLAY`。`XLLM_CAP_SCOPED_HISTORY` 跳过来源无法确认的旧签名。`XLLM_BLOCK_REDACTED_THINKING` 是不透明的原生数据，不能作为增量文本拼接。

`request.stream` 控制发往服务的请求。给 `complete` 或 `start` 传入第三个参数即可订阅这次调用的事件。省略时只收集完整应答。回调返回 `true` 继续，返回 `false` 请求停止。实时 SSE 可能在引擎工作线程回调。若提交时传输已经就绪，也可能在调用线程内直接回调。完成事件及由应答正文钩子推迟的解析可能在等待线程回调。用尽量短的处理函数，只在调用完成后读取收集的内容。不要在回调里等待、关闭当前调用或重入其客户端。

先看 `event.kind`，再读取对应内容。读取不匹配的字段会报错。事件视图在本次回调退出时失效，取出的字符串和用量值可以继续使用。

| `XLLM_EVENT_` 后缀 | 可以读取的内容 |
| --- | --- |
| `RESPONSE_START`、`RESPONSE_DONE` | `httpStatus()`、可空的 `requestId()` |
| `TEXT_DELTA`、`REASONING_DELTA` | `block()`、`text()`、`byteLength()` |
| `TOOL_CALL_DELTA` | `block()`、`toolIndex()` 及可空的 `idDelta()`、`nameDelta()`、`argumentsDelta()` |
| `BLOCK_META` | `block()`、`blockKind()`、`blockEnd()` |
| `USAGE` | `usage()` |

## 读写和释放

`Llm.estimateTextTokens` 以只读 C 字符串传参。空串返回 0，内嵌 NUL 会抛出 Error，防止 C 端只读入前缀。`errorCodeName`、`errorDomainName`、`errorStageName` 和 `finishReasonName` 将借用的名称复制成独立字符串，未知枚举返回 `unknown`。

用 `Part.open(kind)`、`Message.open(role)` 或 `Request.open()` 创建对象，在创建线程使用并调用 `close()`。释放后再次读写会报错。对返回 `bool` 的写入方法，请检查结果。普通文本不能含 NUL，二进制内容使用 `bytes`。读出的字符串和字节均为独立副本，未设置的文本为 `null`。索引从 0 开始，先检查 `partCount` 或 `toolCallCount`。

- `Message.addPart` 深复制片段并清除纯文本，`setContent` 清空已加入的片段。两者保留独立的工具调用记录。传入空字符串与清除可选字段不同，可用 `clearReasoning()` 和 `clearToolCallId()` 恢复缺省值。
- `Part.setText` 将种类切换为 `XLLM_PART_TEXT`。`setImageUrl(url)` 清除二进制数据并保留原媒体类型，第二个参数可替换媒体类型。`setImageData`、`setAudioData` 和 `setFileData` 需要非空媒体类型。上游切换种类时可能保留其他字段，创建无关片段时请另开对象。
- `Part.setNative(type, json)` 与 `Message.setNative(json)` 会验证 JSON。空串返回 `false`，语法错误可能触发 XRT 解析异常，原值保留。`addToolCall` 则按原样存储参数文本，名称不能为空。

## 请求构造

- `addMessage` 深复制消息，`addTextMessage` 可以直接添加系统、用户或助理文本。添加工具结果请使用 `addToolResult` 并提供非空调用 ID。索引访问时先检查 `messageCount` 或 `toolCount`。数组扩容不会改变已读出的副本。
- `clearModel`、`clearReasoningEffort`、`clearExtraBody` 恢复未指定状态。`setStop("")` 存储空串。`setExtraBody` 在构造时仅校验 JSON 语法，设置空串会清除该字段。用于请求的额外正文请传入对象。
- `stream`、`parallelToolCalls` 默认开启，`temperature` 与 `topP` 分别由 `hasTemperature` 与 `hasTopP` 标记是否启用。发送前才会确定相对超时的起点。`timeout` 的缺省值为 -1，`deadline` 缺省为 64 位无符号整数最大值。
- `setToolChoice(XLLM_TOOL_CHOICE_NAMED, name)` 要求非空名称。切换到其他模式时会清除旧名称。示例定义和选择工具，实际执行由调用方负责。

## 模型配置与诊断

- `BuiltinProfile.find` 忽略大小写，找不到返回 `null`。内置项由上游持有，只读，无需关闭。`supports(mask)` 检查掩码内的全部能力。
- `ModelProfile.open()` 使用上游默认值，两项名称均为 `null`。C 结构只借用字符串地址，`setIdentityCopy(id, model)` 会将二者复制到同一块存储，拒绝内嵌 NUL 或分配失败时保留旧值。`reset()` 释放名称并恢复默认设置。
- `validate()` 与 `validateRequest(request)` 直接返回原生布尔值。需要详细信息时，把 `ModelError.open()` 得到的对象作为最后一个参数。每次都会重写它，错误原因读 `cause` 开头的属性，诊断记录读 `diagnostic` 开头的属性。`retryable()` 使用上游重试规则，和诊断记录中的单个标志有不同含义。读出的文本为独立副本。可写配置和错误对象均需在创建线程使用和关闭。

## 客户端与离线序列化

- `ClientConfig.open()` 从上游默认值开始。先设置标量，再用 `openClient(issue, baseUrl, model)` 创建客户端。自定义配置用具名参数 `profile` 传入，内置项用 `openBuiltin(issue, profile, baseUrl)`。带配置时可省略模型名。字符串仅借用至创建返回，上游复制所需内容。默认省略推理强度。需要指定时显式传入 `reasoningEffort="max"`，先确认模型支持该值。默认客户端拥有私有引擎。关闭配置不会关闭客户端。
- 指定信任库时，使用 `config.openTrustedClient(issue, store.snapshot(), url, model)` 或 `openTrustedBuiltin(issue, snapshot, profile, url)`。已有引擎时用 `openTrustedClientOn` 或 `openTrustedBuiltinOn`，将引擎放在第一个参数。传入快照后可以继续修改原信任库，当前客户端仍使用该版本。调用和绑定会话会保留其客户端所用的快照。
- HTTPS 客户端优先采用显式快照，忽略 `caPem`。空快照会导致创建失败。请使用服务证书涵盖的主机名。教学证书限本机练习，连接实际服务时请换用对应的根证书。
- 复用已启动的 `NetEngine` 时使用 `config.openClientOn(engine, issue, url, model)` 或 `config.openBuiltinOn(engine, issue, profile, url)`。其余参数与私有引擎版本相同。不要在引擎自身的工作线程中创建客户端、同步请求或等待结果。
- 每个客户端、调用和绑定会话持有独立的引擎引用。启动失败或构造语言对象失败时回滚。结束业务时先关闭调用和会话，再关闭客户端，最后关闭引擎并等待退出。提早调用 `engine.close()` 时，`engine.wait(0)` 在这些引用释放前仍返回 `false`。
- `copyModelProfile(output)` 返回是否存在模型配置。无配置时保留输出对象。上游读取成功便锁定客户端的配置，即使随后复制名称失败，客户端也已锁定。复制失败会抛出错误，原输出对象仍然有效。兼容接口 `setModelProfile` 仅可在首次使用前调用，保留客户端原模型名且要求提供方一致。新程序请在创建时指定配置。
- `Llm.buildRequestJson(client, request, issue)` 只构造请求正文。失败返回 `null`，检查 `issue`。成功得到 `cstring`，读取时可共享上游缓冲区。最后一个所有者释放时自动调用 `xllmFree`，接管失败时同样归还。正常使用请在创建线程关闭配置、请求、客户端和诊断对象。所有范例均不需要密钥。

## 同步结果和响应

- `Client.complete(request, issue)` 同步等待，返回的 `Completion.result` 保留上游成功、错误、超时或取消状态。请同时检查 `response` 是否为空。失败时从 `issue` 读取详细原因。请求在上游调用期间必须有效。返回后可关闭客户端及请求。
- 只读 `Response` 从属于 `Completion`，在创建线程使用。多次读取时建议保留 `auto reply = outcome.response`。最后一个视图离开作用域后，重新取得视图会再次分配控制记录。关闭结果会释放上游响应，之前取得的所有别名随之失效。可先保存独立字符串或 `usage`、`stats` 值。用 `blockCount`、`toolCallCount` 检查索引范围，块顺序由上游决定。工具块的索引指向工具调用表。
- `copyTo(message)` 要求目标消息没有已分配的文本、片段和工具表。非空时返回 `false` 并保留旧值，复制时分配失败会清理部分结果。成功后新消息独立拥有文本、片段和工具参数。
- 当前候选已有 78/78 个函数的语言入口和 124 个模型常量，另有 10 个 XRT 信号及等待状态常量。已验证离线回放、本机回环、同步与异步事件。支持共享网络引擎和不可变的证书信任库快照。
