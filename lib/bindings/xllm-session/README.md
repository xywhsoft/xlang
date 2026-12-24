# xllm-session

从会话预算、历史记录、只读快照到持久化、摘要和模型调用的练习。包名中有连字符，用 `import "xllm-session" as session` 导入。上游版本为 3.0.0-dev，包 ABI 为 3，依赖同批的 xllm 3.2.0（包 ABI 2）。无需真实模型、账号或外部网络。

从安装目录开始，Linux 下将 `.\xl.exe` 换成 `./xl`。

1. 运行 `.\xl.exe run extlibs/xllm-session/examples/safety_budget.xl`。三种窗口的安全余量分别为 8000、9000 和 32000。把中间的窗口改为 266700，观察何时超过下限。
2. 运行 `.\xl.exe run extlibs/xllm-session/examples/output_budget.xl`。单次最大输出将预留量限制在 8192。把该值改为 30000，窗口的六分之一会成为新的限制，输出 20000。
3. 运行 `.\xl.exe run extlibs/xllm-session/examples/state_names.xl`。得到 `user_appended` 和 `model_in_flight`。查询只把枚举值转为名称，未知值返回 `unknown`。

`Session.computeSafetyReserve` 的参数与结果均为 64 位无符号数。`Session.computeOutputReserve` 的窗口同为 64 位，输出上限和结果为 32 位无符号数。传入零上限会得到零。两个函数各自独立计算，调用者需另外检查剩余空间。状态名由上游借出，语言层复制成独立字符串。

## 从配置到会话

4. 运行 `.\xl.exe run extlibs/xllm-session/examples/effective_budget.xl`，第一行是 `204800 131072`，第二行是 `32768 8000 164032`。试着把第二行的三个数相加。默认窗口从总量中扣除输出预留和安全余量，输出上限可以大于预留量。
5. 运行 `.\xl.exe run extlibs/xllm-session/examples/window_modes.xl`，输出 `100000`、`107000`。共用窗口下可输入量取输入上限和窗口剩余量的较小值。独立窗口只从输入上限扣除安全余量。把输出预留从 12000 改为 6000，观察哪一行会变化。
6. 运行 `.\xl.exe run extlibs/xllm-session/examples/first_turn.xl`，输出 `1 2 2`。轮次、条目数、最后的序号是不同概念。试着再增加一条同轮消息。
7. 运行 `.\xl.exe run extlibs/xllm-session/examples/abort_call.xl`，依次输出 `model_in_flight`、`user_appended 1`。对照第 3 课。在开始调用后中止，观察状态和还保留的记录。
8. 运行 `.\xl.exe run extlibs/xllm-session/examples/change_model.xl`，依次输出 `1 164032`、`1 904464`。在没有模型调用进行时换用内置配置，留意原有条目和输入预算分别怎样变化。
9. 运行 `.\xl.exe run extlibs/xllm-session/examples/profile_override.xl`，输出 `200000 general`。试着把输入上限改成 1000000，它比内置配置的限制多 1，创建会话会失败。

## 从历史生成请求

10. 运行 `.\xl.exe run extlibs/xllm-session/examples/prompt_history.xl`，依次输出 `2 short`、`1 detailed`。保存两次同样的提示，再换成一个新提示。比较历史里保留的指令和最终发送的指令。
11. 运行 `.\xl.exe run extlibs/xllm-session/examples/reference_entry.xl`，依次输出 `2 true`、`true`。取回合成条目的序号和标记，再看会话关闭后独立保存的引用里是否还有来源。
12. 运行 `.\xl.exe run extlibs/xllm-session/examples/file_notes.xl`，依次输出 `1 1`、`notes.txt`。同一路径读两次、改一次。试着把第二次读取的路径改成另一个名称。
13. 运行 `.\xl.exe run extlibs/xllm-session/examples/branch_turn.xl`，依次输出 `left right`、`2`。从第一条消息的序号建立分支。两边各有自己的第二条消息，回退和关闭原会话后分支仍可用。
14. 运行 `.\xl.exe run extlibs/xllm-session/examples/pending_result.xl`，依次输出 `sum t1`、`0`。按轮次和调用 ID 写回工具结果。试着再提交一次，检查布尔返回值。
15. 运行 `.\xl.exe run extlibs/xllm-session/examples/usage_feedback.xl`，输出 `128 32`。用服务端报告更新统计。缓存命中属于输入的一部分，观察它是否会改变输入与输出的合计。

- `entryCount` 统计保留的原始记录，`tail()` 忽略系统提示。下标从零开始，分支和回退使用 `entrySequenceAt` 取得的序号。先检查 `hasEntry`。模型调用进行中不能检查原始记录。文本和附件按需复制，读出后不依赖会话。
- `buildRequest` 把当前有效内容追加到已初始化的请求，可能收窄输出上限。失败时目标可能已有部分内容。检查诊断后关闭目标，用新请求重试。正常返回后请求内的消息可独立使用。
- `fork` 复制到最后一条记录，`forkAt` 复制到指定序号，`truncateAfter` 保留截至该序号的记录。边界不能拆开已经完成的工具调用和结果。文件记录按路径去重，分支和回退会保留指定边界之前及当时登记的文件。
- `addAssistantResponse` 接收 `xllm.Completion` 中仍然有效的响应，追加助手消息并尝试记录用量。先检查返回值和会话状态再决定是否重试。`addToolResultWithImage` 的文字说明和图片是两个独立的片段，可分别用 `entryPartTextAt` 和 `entryPartDataAt` 读取。

## 固定某一时刻的状态

16. 运行 `.\xl.exe run extlibs/xllm-session/examples/freeze_turn.xl`，输出 `1 2`。用同一个轮次追加两条消息，在中间保存快照。把保存操作移到第二次追加之后，观察两个计数。
17. 运行 `.\xl.exe run extlibs/xllm-session/examples/retain_snapshot.xl`，输出 `guide.txt`。用 `retain` 独立保留快照。把它改成直接赋值，再观察关闭第一个引用后的读取结果。
18. 运行 `.\xl.exe run extlibs/xllm-session/examples/replace_request.xl`，输出 `2`、`1 next`。同一份请求先由会话追加，再由快照替换。比较两次消息数量。关闭两种来源后，目标请求仍然拥有自己的消息。
19. 运行 `.\xl.exe run extlibs/xllm-session/examples/snapshot_reader.xl`，输出 `1 1`。把唯一的快照引用交给读线程，由它关闭。在创建快照前再写一条同轮消息，观察轮次和条目数。

- 在原会话的创建线程上调用 `snapshot`。模型调用进行中不能取快照。已发布的快照拥有自己的数据，关闭会话不会使其失效。每个独立读者可以保留一个引用，最后一个引用关闭后原生数据才释放。请勿在一个引用关闭后继续用它的别名。
- 快照的只读接口可跨线程使用。传入的配置、预算、统计、请求和错误对象依然要由调用线程创建。快照保留了当时的预算和待处理调用。超出预算时仍可以读取统计，生成请求会返回当时的错误，目标保持原样。应在预算恢复后重新取快照。
- `SessionSnapshot.buildRequest` 成功后，旧请求的借用消息、工具和取消令牌都已解除。新请求不继承旧的截止时间。需要取消或超时时，请在替换成功后设置。

## 保存与恢复

第 20 至 23 课各自创建临时目录，结束时清理。这里的快照文件是持久化记录。第 16 至 19 课的 `SessionSnapshot` 用于在内存中共享只读状态。

20. 运行 `.\xl.exe run extlibs/xllm-session/examples/save_reload.xl`，输出 `hello`。先保存，再关闭写入者并从文件加载。试着在保存之后再追加一条消息，查看重新加载时的条目数。
21. 运行 `.\xl.exe run extlibs/xllm-session/examples/journal_resume.xl`，输出 `1 true`、`2`。只写日志，保留一个尚不存在的快照路径。恢复后检查日志是否重新挂接，再续写一条消息。
22. 运行 `.\xl.exe run extlibs/xllm-session/examples/checkpoint_tail.xl`，输出 `1 2`。在两条消息之间创建检查点，比较加载快照与重放增量日志各能读到几条。
23. 运行 `.\xl.exe run extlibs/xllm-session/examples/restore_bytes.xl`，输出 `1 true`。把快照读成字节并删除本课的临时文件。只用内存恢复，检查会话是否还挂接日志。
24. 运行 `.\xl.exe run extlibs/xllm-session/examples/restore_limits.xl`，输出 `true`、`true`。同一个两字节输入先超过预算，再通过长度检查。比较两次诊断。
25. 运行 `.\xl.exe run extlibs/xllm-session/examples/restore_cancel.xl`，输出 `true`、`0`。先传入已取消的令牌，再省略令牌重试。同样的两段空输入可以建立新会话。

- `save` 单独写快照，`load` 加载其中的状态。日志由单个写入者负责。仅对新会话启用空日志。已有日志交给 `recover`，两个路径都必须非空。缺少快照文件时才使用 `configIfNew`。检查点先写入快照再删除已覆盖的日志，之后追加会重新建立日志。
- `flushJournal` 请求稳定存储。失败时先读 `issue`，没有错误输出参数的操作可用 `getLastPersistenceError` 取回最近的持久化诊断。短写可能回滚到写入前的位置。状态为 `XLLM_SESSION_STATE_RECOVERY_REQUIRED` 时，应关闭写入者并用 `recover` 核对已经写入的记录，避免重复提交。
- 文件恢复会在成功重放完整记录后修剪不完整的日志尾部。内存恢复要求每条记录都以换行符结束，输入始终保持原样。`restore` 只在调用期间借用字节、配置和可选取消令牌。成功后没有文件、驱动或令牌绑定。零字节快照使用 `configIfNew` 或默认值，忽略其中的快照路径。
- `SessionRestoreOptions` 的 ABI 为 1。默认上限是快照 32 MiB、日志 64 MiB、每条 JSON 记录 262144 个值、65536 条记录、嵌套深度 64。上限必须大于零，深度不能超过 256。`deadline` 使用 XRT 单调时钟的绝对截止时间，零表示不设截止时间。

## 把早期对话整理为摘要

26. 运行 `.\xl.exe run extlibs/xllm-session/examples/summary_ready.xl`，输出 `true false`、`true`。检查是否需要压缩。第一个值表示调用是否成功，第二个值表示有没有生成摘要。空会话即使强制准备也找不到安全的历史范围。
27. 运行 `.\xl.exe run extlibs/xllm-session/examples/plan_summary.xl`，输出 `2 4`、`true false`。两轮对话共四条消息。计划只覆盖前两条。查看提示中是否出现了第一轮的“筛选”和第二轮的“两行中文”。后面四课复用这里的 `exportConversation`。
28. 运行 `.\xl.exe run extlibs/xllm-session/examples/abort_summary.xl`，输出 `true`、`true 4`。设置提示预算，开始后中止。比较中止前后的会话状态与条目数。把预算从 2048 改为 1，观察计划在哪一步停止。
29. 运行 `.\xl.exe run extlibs/xllm-session/examples/check_summary.xl`，输出 `true false`、`true true`。检查短摘要。评估执行成功后，仍需检查是否通过、是否太短、是否缺少章节。
30. 运行 `.\xl.exe run extlibs/xllm-session/examples/normalize_summary.xl`，输出 `false true`、`true true`。用内容足够且缺少章节的草稿试验规范化。将结果直接传给评估器，再读文本核对原文。换成第 29 课的短摘要，观察长度检查。
31. 运行 `.\xl.exe run extlibs/xllm-session/examples/commit_summary.xl`，输出 `1 2 4`。提交按默认样式写好的摘要。输出依次是代数、覆盖到的序号和原始记录数。删掉一节再执行，观察质量检查如何阻止提交。

- `prepareCompaction` 每次只允许一个活动计划。`force` 允许低于阈值时准备，仍需保留安全的消息边界。`prepareCompactionWithBudget` 的提示预算为零时使用会话预算。错误操作名为 `XLLM_SESSION_COMPACTION_NO_PREFIX` 时，等更多对话完成再试。
- `begin` 标记已开始生成。准备好后也可直接提交。生成时如有真实模型用量，用 `setUsage` 记录输入和输出。质量拒绝时可以修订并重试。提交后会话保留自己的摘要，仍需关闭计划。未提交时可以主动中止，关闭活动计划也会尝试中止。待恢复状态下需要关闭并从日志恢复。
- `normalizeSummary` 在章节缺失时尝试补上占位文本，无法补充事实。原文已经合格、内容过短、超出预算或分配失败都可能得不到结果，错误码也可能仍为零。先看质量报告。成功时，可把返回的对象直接用于评估和提交。读取 `text` 才会复制到语言字符串。使用完单独关闭结果和质量报告。
- `maybeCompact` 在低于阈值时可成功并跳过压缩。真正需要自动生成时还需要模型或回调。`overflowLadder` 可能缩短后续请求使用的历史范围，即使没有生成摘要也可能增加代数。原始历史仍在。

## 绑定模型并发送请求

第 32 至 34 课不发起请求。第 35 至 37 课共用一个本机流式应答示例，每次运行只监听系统分配的回环端口，处理一条请求后关闭。三课使用相同的问题和回答，观察输出中历史条目数的变化。

32. 运行 `.\xl.exe run extlibs/xllm-session/examples/no_driver.xl`，输出 `false`、`true 1`、`你好`。未绑定驱动就调用 `send`，先检查错误，再读第一条记录。遇到失败时请检查历史，避免把同一个问题写入两遍。
33. 运行 `.\xl.exe run extlibs/xllm-session/examples/bind_client.xl`，输出 `false`、`true`。为已有会话绑定客户端。关闭客户端变量后，会话仍持有自己的引用。这里只检查绑定关系，不发出请求。
34. 运行 `.\xl.exe run extlibs/xllm-session/examples/forward_driver.xl`，输出 `true 1`、`true 0`。比较复制历史和转发驱动。两者都有客户端，只有分支包含原来的消息。
35. 运行 `.\xl.exe run extlibs/xllm-session/examples/dispatch_local.xl`，输出 `welcome 0`。构造请求后交给 `dispatchRequest`。单独的请求与会话的历史互相独立。
36. 运行 `.\xl.exe run extlibs/xllm-session/examples/complete_local.xl`，输出 `welcome 1`。先向会话写入问题，再调用 `complete`。它会用当前上下文构造请求。读取回答后历史仍然只有问题。
37. 运行 `.\xl.exe run extlibs/xllm-session/examples/send_local.xl`，输出 `welcome 2`、`welcome`。用 `send` 开始新轮次并保存问答。比较应答内容与第二条记录。

- `openBound` 使用客户端的模型配置建立会话。如果已有会话，例如刚通过 `recover` 重新加载了历史，可调用 `bindClient`。绑定和转发都不会复制原会话的预算。模型调用或压缩过程中禁止换绑，失败时保留原绑定。转发时应让来源和目标保持有效。
- 原生会话借用客户端。语言包为绑定、分支及转发分别持有客户端引用。重新绑定成功后释放之前的引用。请在创建线程操作和关闭这些对象。独立的 `Completion` 拥有返回的应答，关掉它之后就不能再读取其应答视图。
- `dispatchRequest`、`complete` 和 `send` 都可以在诊断参数之后传入一个模型事件回调。先检查返回对象的 `result`，再检查 `issue` 和可空的 `response`。即使自动摘要失败，`send` 也可能成功返回本轮的模型应答，并在 `issue` 中保留摘要错误。这时根据错误处理压缩，避免重发已完成的对话。

## 借用还是复制

38. 运行 `.\xl.exe run extlibs/xllm-session/examples/borrow_messages.xl`，输出 `2 今天`。先给请求加上一条系统消息，借用会话历史后，第二条消息才是问题。去掉系统消息时，也要把读取下标改成零。
39. 运行 `.\xl.exe run extlibs/xllm-session/examples/copy_or_borrow.xl`，输出 `今天 今天`。比较 `buildRequestView` 和 `buildRequest`。前者借用普通消息，后者追加独立副本。要在关闭会话后读取文字，可以预先取出语言字符串，也可以保留复制版请求。
40. 运行 `.\xl.exe run extlibs/xllm-session/examples/finish_borrow.xl`，输出 `0 1 今天`。对照第 38 课，快照的 `buildRequest` 会替换整个请求。成功后清空原会话，请求中仍有一条独立消息。

- 在创建线程使用 `buildRequestView`。用完请求前，保留所有来源会话，避免更改它们。摘要和经过裁剪的消息仍可能需要复制。对已有消息的请求追加视图时，客户端无法只凭一个会话识别完整前缀，接入层会清除这次组合请求的前缀缓存标记。
- 读取、修改、序列化和提交请求时会检查来源是否关闭，以及渲染代数、轮次和记录数是否变化。失效会抛出错误，仍可关闭请求。这些检查没有覆盖每一次状态变更。需要继续修改会话时，请优先使用复制版。
- 构造返回 `false` 时请检查 `issue`。上游可能已追加部分消息，直接重试可能造成重复。关闭该请求，处理失败原因后新建一个再试。快照替换失败的语义不同，旧请求及其借用仍保留。

## 用工具完成多轮请求

41. 运行 `.\xl.exe run extlibs/xllm-session/examples/tool_policy.xl`，输出 `0 0` 和 `0 1`。默认策略的两个字段为零。把截止时间设成早已过去的时刻，检查模型轮数和留下的消息数。即使模型请求没有发出，问题也可能已经入账。
42. 运行 `.\xl.exe run extlibs/xllm-session/examples/tool_list_error.xl`，输出 `0 9 true` 和 `0 1`。列举工具的回调返回 `false` 时，当前上游沿用前一步的成功状态，同时在诊断里报告错误。即使 `result()` 为零，也要检查 `issue.code`、`stoppedByPolicy` 和 `finalText`。
43. 运行 `.\xl.exe run extlibs/xllm-session/examples/tool_rounds.xl`，输出 `2 1 done` 和 `4`。先读 `listTools`、`execute` 和 `main`。本机服务在第一轮请求工具，第二轮确认工具结果后给出回答。四条记录依次是问题、工具调用、工具结果和回答。修改 `model` 时也要调整示例服务检查的模型名。
44. 运行 `.\xl.exe run extlibs/xllm-session/examples/tool_pause.xl`，输出 `1 count 1`、`true 0 1` 和 `1 done 4`。轮次回调返回 `false` 后，工具保持待执行状态。再把 `null` 作为问题传入，用同一会话继续。第二份结果只统计恢复后的调用。

- `RunPolicy.open()` 默认使用 32 轮上限，设置 `maxRounds` 为 4294967295 关闭上限。`deadline` 是绝对微秒时间，零和最大无符号 64 位值都表示无限制。模型覆盖名称和轮次回调只用于当前运行。
- `runWithTools` 的普通重载在诊断之后接收问题。需要取消时，在问题前插入 `CancellationToken`。传入 `null` 表示恢复，空字符串仍是一次提交。恢复先处理待执行调用，再检查下一轮模型请求的截止时间和取消状态。在工具产生外部影响前，先检查 `ToolContext.cancelled()` 和截止时间。
- 每轮模型请求通过 `ToolList` 追加定义。需要执行工具时，检查 `ToolCall` 中的名字和参数。回调返回 `false` 表示执行过程无法完成，保留未处理的工具调用。如果工具执行完毕但业务失败，用 `setTextCopy` 写入可交给模型的说明，设 `success = false` 后返回 `true`。工具结果可附一张图片，`setImageCopy` 复制字节和媒体类型，`clearImage` 只清除图片。
- 工具与轮次回调在调用线程同步执行，退出后不能继续访问其中收到的对象。避免在回调中修改原会话。轮次回调发生在带工具调用的模型回答入账之后、执行工具之前。当前支持串行执行和逐事件订阅。批处理执行器仍待接入。
- `RunSummary` 持有末轮用量、调用计数、暂停标记和可空的最终文字。模型传输中断时可再检查 `transportMessage()` 等诊断。使用完毕关闭结果和策略，预先取出的文字仍有效。

## 观察事件和调整请求

45. 运行 `.\xl.exe run extlibs/xllm-session/examples/observe_entries.xl`，依次输出 `记录 1 1`、`记录 1 2` 和 `总数 3`。在观察函数里只处理新增记录。试着把移除钩子的语句移到最后，再数一数收到几个事件。
46. 运行 `.\xl.exe run extlibs/xllm-session/examples/render_message.xl`，先输出 `导出前两列`，再显示原问题。消息回调拿到的是工作副本。保留、修改和省略对应 `XLLM_RENDER_KEEP`、`XLLM_RENDER_MODIFIED` 和 `XLLM_RENDER_SKIP`。不能只省略工具调用或它的结果，否则工具配对检查会让本次构造失败。
47. 运行 `.\xl.exe run extlibs/xllm-session/examples/render_tail.xl`，输出 `1 2` 和 `用两行回答`。最后的回调把格式要求追加到请求末尾，会话依然只有一条记录。返回 `false` 会拒绝这次构造。失败时仍要关闭请求，它可能包含已写入的前几条消息。
48. 运行 `.\xl.exe run extlibs/xllm-session/examples/fork_hooks.xl`，依次输出 `1` 和 `2`。父子会话共享回调捕获的计数器，分别管理钩子。分支创建事件会在 `fork()` 返回前发生。移除父会话的钩子并关闭父会话后，子会话仍能更新计数。

- `setHooks` 每次替换整组回调。全空时移除。会话正在请求模型、压缩或等待恢复时，上游可能拒绝替换。检查布尔结果。更换钩子会让此前借用该会话的请求失效。回调随分支继承，保存检查点时不写出。
- 回调期间，`RoundSession` 只提供当前会话状态。`SessionEvent.getStats` 把当时的统计复制到已有的 `SessionStats`，返回 `true` 才能读。保存要用的文字、数字或统计，不要在回调结束后使用传进来的对象。
- `renderSummary` 接受摘要视图和一条已填入默认摘要的工作消息。修改后返回 `true` 采用新消息，返回 `false` 只在本次请求省略摘要。使用自定义摘要时，接入层会重新序列化消息前缀，避免同一轮使用旧的摘要文字。`renderComplete` 通过回调参数追加内容，不能通过捕获的原请求重入。不要在回调中关闭或修改同一会话及正在工作的压缩事务。

## 定制压缩策略

49. 运行 `.\xl.exe run extlibs/xllm-session/examples/compact_decision.xl`，输出 `4 true` 和 `true false`。用四条消息和模拟用量触发检查。默认策略建议压缩，自定义决策暂缓。本次检查成功，摘要未改变。把输入用量和总量都改成 200，观察第一行是否还会出现。
50. 运行 `.\xl.exe run extlibs/xllm-session/examples/compact_cut.xl`，输出 `2 4` 和 `true`。第一轮结束于第 2 条，第二轮保留。关闭计划后调用不带参数的 `setCompactionOps()`，恢复全部默认阶段。
51. 运行 `.\xl.exe run extlibs/xllm-session/examples/compact_prompt.xl`，输出 `true true` 和 `false`。试着修改提示中的要求。上游只把选中的那一轮写入候选区。已有摘要可能为空，复制文字前先判断。
52. 运行 `.\xl.exe run extlibs/xllm-session/examples/compact_local.xl`，输出 `2 30 5` 和 `true 旧问题已回答`。本课给已知输入提供固定摘要和模拟用量，离线演示生成、评估和提交。把评估中的预期文字改成另一句，观察提交回调是否执行。

- `setCompactionOps` 每次替换整组策略，和 `setHooks` 分开管理。分支继承原策略，任一方可以独立替换。持久化不保存回调。未设置的阶段沿用原生行为。通过 `CompactionDefaults.get()` 可以在回调内调用默认决策、规划、序列化、构造提示或评估。默认表没有生成和提交通知函数。自动生成未自定义时需要已绑定的客户端。
- 压力达到阈值才会询问 `shouldCompact`。手动准备计划可以强制跳过阈值检查。规划器将完整轮次的末尾写入 `throughSequence`。需要保留拆分轮次的上下文时，`prefixThroughSequence` 可指定更晚的前缀末尾。要拒绝规划，请保持输出为空再返回 `false`。当前上游在收到有效边界后即使返回 `false` 也可能继续。
- `RoundSession`、统计、候选、报告和输出对象只在对应回调内有效。原生文字的 `length` 以字节为单位，`copy()` 得到可保留的字符串。用 `setTextCopy` 设置输出，成功后替换前一次内容。内嵌零字节会被拒绝。只在实际写入了输出时返回成功。
- `evaluate` 返回评估是否完成，`report.accepted` 表示是否接受。评估返回 `false` 时操作失败，当前上游可能仍报告诊断码 0。总要先检查操作结果。提交回调发生在摘要已写入之后。回调抛错时先核对 `summaryGeneration` 和 `summaryThroughSequence`，避免重复提交。

## 不依赖模型服务的测试

53. 运行 `.\xl.exe run extlibs/xllm-session/examples/offline_reply.xl`，输出 `你好 5` 和 `2`。写一个固定回答的函数，给它填入模拟用量。把回答换成自己的文字，再看会话记录数是否改变。
54. 运行 `.\xl.exe run extlibs/xllm-session/examples/offline_retry.xl`，输出 `true 模拟超时 1` 和 `你好 1`。第一次 `send` 已写入问题。替换回调后用 `complete` 再试，这次只取回结果。对照上一课，看看为什么两次程序最后的记录数不同。
55. 运行 `.\xl.exe run extlibs/xllm-session/examples/offline_forward.xl`，依次输出 `true 0`、`true 2` 和 `false`。转交驱动时目标的历史保持不变，原会话关闭后目标仍能应答。最后移除回调，检查驱动是否还在。
56. 运行 `.\xl.exe run extlibs/xllm-session/examples/offline_tools.xl`，输出 `2 1 工具返回 count = 1`。复用第 43 课的工具定义和执行函数，第一轮编排工具调用，第二轮从历史读取执行结果。可以只改执行函数的返回文字再运行，观察回答如何变化。

- `Session.openForTest` 从创建时接入驱动，也可在已有会话调用 `setTestCall`。测试回调优先于客户端。移除回调后，原有客户端继续工作。分支和转交都会保留这两份引用。接收驱动的会话可以独立更换客户端或回调。检查点不会保存它们。
- 真实客户端的 [模型调用钩子](../xllm/README.md#单次模型调用的钩子) 与会话的渲染钩子分别管理。`dispatchRequest` 优先使用传入请求的钩子。同一客户端的默认设置对持有它的会话分支和接收驱动的会话都有效。正在调用模型时不要更换该会话的客户端。快照成功覆盖请求后，会移除原请求的钩子。
- 回调收到只读请求、可空的流回调表、应答输出和可空诊断。四个对象只在本次回调内有效。需要保留消息时，用 `request.copyMessageAt` 复制到已有的 `xllm.Message`。订阅了模型事件时，`stream` 非空，`stream.hasEvent` 为真。未订阅时，`stream` 为空，`request.stream` 仍可为真。调用 `output.forward(client, request, stream, failure)` 可以将请求交给已有的客户端，保留其原生输出。转发前确认输出为空。
- `setTextCopy` 写入正文和用量。需要推理文字或工具调用时，先创建助手消息再用 `setMessageCopy`。这个简化的应答构造器只接受普通助手消息，不接受分段内容、工具结果标识或整条消息的原生重放数据。成功时替换输出，失败时保留旧值。`clear()` 释放原有应答。
- 回调成功时写入输出并返回 `XLLM_RESULT_OK`。模拟失败时请同时设置诊断码并返回对应的模型结果码。`failure.setMessageCopy` 接受最多 511 个 UTF-8 字节，拒绝内嵌零字节。回调内不要关闭所属会话、通过捕获的原请求修改参数或重入同一个模型调用。

## 观察多轮模型应答

57. 运行 `.\xl.exe run extlibs/xllm-session/examples/watch_rounds.xl`，输出 `count done 2`。沿用第 43 课的本机服务。第一轮收到工具名，执行后第二轮收到回答。试着只计数 `XLLM_EVENT_RESPONSE_DONE`，比较它和 `run.rounds`。

## 离线检查会话快照和恢复

58. [待处理工具快照](examples/snapshot_pending.xl) 在等待工具时创建快照，给原会话提交一个红色像素。快照仍有一项待处理调用。输出 `pending 1 0` 和 `id-1 pixel`。
59. [从快照读取预算](examples/snapshot_budget.xl) 关闭原会话后读出窗口大小和输入预算，确认尚无摘要。输出 `204800 164032` 和 `summary false 0`。
60. [停止写入日志](examples/journal_stop.xl) 把第一条记录刷入临时日志，检查最近一次持久化错误，再停用日志并追加消息。输出 `persistence error false`、`memory 2`、`journal 1`。退出时清理本次创建的临时目录。
61. [处理窗口溢出](examples/overflow_recovery.xl) 使用模拟用量和两轮短对话。未配置摘要服务时，观察自动压缩失败后的内置降级处理。输出 `compacted false` 和 `generation 1 entries 4`。
62. [推迟重写快照](examples/defer_checkpoint.xl) 在日志 FLUSH 模式下建立基线，再追加一条记录。输出 `keep journal` 和 `restored 2`。只允许单个写入者独占快照和日志，判断期间不可并发替换文件。`Session.canDeferCheckpoint` 仅检查是否可以推迟，不会创建快照、写入或加锁。返回假时应按正常流程调用 `checkpoint` 并检查结果。

- 在 `runWithTools(issue, receive, prompt, listTools, execute)` 中，`receive` 只观察本次运行的模型事件。使用取消令牌时，顺序是 `issue, token, receive, prompt`。第 45 课的会话钩子独立观察历史变化。
- 模型事件可能由工作线程发送，工具执行和轮次回调仍在调用线程上运行。用传入的事件读取模型数据，避免在回调内操作会话。完整字段及取消结果见[模型第 38 至 43 课](../xllm/README.md#逐个读取应答事件)。

## 失败和所有权

- 在创建线程使用并关闭会话、配置、预算、统计及 `xllm.ModelError`。创建会话可能返回空值，请检查诊断。传入 `openForProfile` 的限制可以收窄模型范围。上下文、输入和输出字段显式置零表示继承。用 `initFromProfile` 开始，可以同时取得模型推荐值，初始化成功会清除原样式与路径。
- `setSummaryStyleCopy` 和 `setSnapshotPathCopy` 分别保存一份独立文本。空串和未指定不同，后者用 `clearSummaryStyle` 和 `clearSnapshotPath`。这些设置不会立即写入文件。创建会话时上游再复制两项文本。`copyConfig` 把会话的生效配置复制回来，分配失败时保留目标原值。
- `getBudget` 和 `getStats` 写入可复用的对象。检查返回值后再读取。会话发生变化后请重新取值。精确用量要先看 `fillExactValid`。追加失败不增加序号，`clear` 清空会话内容并保留配置。
- 98 个会话函数均有语言入口，另有 71 个常量。可以订阅模型流事件，工具执行目前只支持串行。这些程序均可离线运行。
