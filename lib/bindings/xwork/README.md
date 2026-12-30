# xwork

用 xwork 4.0.0 在内存里登记一个整理书目的任务，观察状态变化、分段读取结果，并尝试恢复中断的记录。此预览包的 ABI 版本为 25，配套 xllm 4.0.0、xllm-session 4.0.0 及同批 xhttp、xhttp-policy 和 xhttp-client。练习不需要外网或模型账号。第 59、60 个练习使用进程内的回环服务。文件读写在练习创建的临时目录中进行。

从安装目录执行命令，Linux 下把 `.\xl.exe` 换成 `./xl`。

1. 运行 `.\xl.exe run extlibs/xwork/examples/error_names.xl`，输出 `context timeout`。把第二个常量改成 `XWORK_ERROR_LIMIT`，观察名称变化。未知错误码返回 `unknown`。返回值是从库的只读文本复制出的独立字符串。
2. 运行 `.\xl.exe run extlibs/xwork/examples/runtime_limits.xl`，输出 `64 4096 256`，分别表示任务、事件和计划上限。试着读取 `iMaxEventTextBytes`，它以字节为单位。
3. 运行 `.\xl.exe run extlibs/xwork/examples/independent_limits.xl`，输出 `3 64`。每次调用 `Work.runtimeConfigInit()` 都会得到独立的配置值。保留初始化器设置的结构大小和 ABI 版本。
4. 运行 `.\xl.exe run extlibs/xwork/examples/open_runtime.xl`，输出两个零，分别是任务数和计划数。用无配置参数的 `Runtime.open(issue)` 采用库默认值。
5. 运行 `.\xl.exe run extlibs/xwork/examples/retry_limits.xl`，把任务上限从 65537 改成 2，输出 `invalid_argument 0`。第二次调用会重置诊断，需要提前保存错误名称。
6. 运行 `.\xl.exe run extlibs/xwork/examples/retain_runtime.xl`，输出 `0`。每次成功的 `retain()` 都给同一个对象增加独立引用。关闭原句柄后仍能读取任务数。
7. 运行 `.\xl.exe run extlibs/xwork/examples/task_steps.xl`，输出 `1 0`。登记、开始、完成、释放依次改变任务状态。完成的任务仍占用一个名额，释放后名额才归还。
8. 运行 `.\xl.exe run extlibs/xwork/examples/task_snapshot.xl`，输出 `整理书目 0`。取消任务不会改写早先快照中的 `PENDING`。把取样语句移到取消操作后，观察 `CANCELLED` 的数值。
9. 运行 `.\xl.exe run extlibs/xwork/examples/result_pages.xl`，把五字节结果分两次取出，输出 `2 3 5`。前两项是分段长度，最后一项是下次的字节偏移。试着把结果改成中文，观察一个字符跨两段时的字节长度。
10. 运行 `.\xl.exe run extlibs/xwork/examples/task_history.xl`，输出 `1 2 3`。先取到任务的第一条修订，再读到两条，最终修订号为 3。`nextRevision` 只在同一个任务内使用。
11. 运行 `.\xl.exe run extlibs/xwork/examples/event_gap.xl`，只保留两条运行时事件，输出 `1 2 3`。一条已丢失，第一页结束在事件 2，最新事件号为 3。把 `uMaxEvents` 改成 3，观察何时不再进入 `historyLost` 分支。
12. 运行 `.\xl.exe run extlibs/xwork/examples/wait_any.xl`，输出 `-4 0`。第一次等待超时，取消任务后再等待就成功了。`WAIT_ANY` 关注任务是否到达终态，任务的执行结果要另查快照。
13. 运行 `.\xl.exe run extlibs/xwork/examples/restore_interrupted.xl`，输出 `1 6`。将运行中的任务信息恢复到新运行时，它会标为 `LOST`。去掉开始步骤，再看待执行任务的状态。

## 对照手写 C

在还原目录用 `tools/check_xwork_bench.py` 运行性能对照。脚本需要已安装这六个同版本原生包的独立工具链。用 `--workload skill` 依次测量头部及路径检查、解析、参数展开、建目录、搜索、调用、读取、复用页面和复用参数名。两侧都在计时前准备相同的内存文档、目录、摘要和三字节资源。搜索每次返回一项，读取只核对字节数，未计入把结果进一步复制为语言层字节数组的成本。

`--workload model` 和 `--workload observer` 都通过本地交换回调提供固定 JSON 应答。回调配置、会话和代理的使用方式可对照 [xlang 工作负载](bench/workload.xl) 与 [C 对照](bench/reference.c)。模型轮次包含新建和销毁客户端。通知场景先观察启动事件，再把任务登记到实际接收通知的代理名下。

`samples.jsonl` 记录冷启动和重复运行的原始数据。报告将 XRT 的分配、重新分配与时间分开。把分配次数相同的结果解释为这项计数相同，不能据此推断耗时相同。单独运行 `tools/check_xwork_allocations.py` 可测试分配失败后的清理，并比较 XWORK 本身请求的次数和字节数。

## 从单次任务到重复计划

下面各例用给定时间模拟轮询，每次运行都能立即看到结果。

14. 运行 `.\xl.exe run extlibs/xwork/examples/next_once.xl`，输出 `1000000 exhausted`。按微秒询问某一时刻之后的下一次执行。用 `ok` 判断调用成功，再看 `hasOccurrence`。一次性计划执行完后再查，后者为假。
15. 运行 `.\xl.exe run extlibs/xwork/examples/weekly_calendar.xl`，输出 `1772587800000000`，对应东八区 2026 年 3 月 4 日星期三上午九点半。把 `weekdayMask` 改为 0，观察只保留开始日所在星期几时，下一次为何落在星期一。
16. 运行 `.\xl.exe run extlibs/xwork/examples/register_schedule.xl`，输出 `1 1000000`，分别是当前登记数和下一次到期时间。登记后可以用 ID 查询，也能用从零开始的序号读取。示例最后按 ID 注销计划并核对剩余数量。
17. 运行 `.\xl.exe run extlibs/xwork/examples/claim_schedule.xl`，输出 `1000000 61000000`。第一次轮询返回下次唤醒时间，第二次领取到已经开始的任务。调用者负责完成并释放它。
18. 运行 `.\xl.exe run extlibs/xwork/examples/trigger_disabled.xl`，输出 `manual 3000000`。停用计划会跳过自动领取，仍可显式触发任务。显式触发不会推进原定的下次执行时间。
19. 运行 `.\xl.exe run extlibs/xwork/examples/missed_schedule.xl`，输出 `0 1 2`。六次过期时，三种策略依次跳过全部、只领取最近一次、按顺序补领最早两次。把 `maxCatchUp` 改为 3，观察最后一个计数。
20. 运行 `.\xl.exe run extlibs/xwork/examples/schedule_rollback.xl`，输出 `更新索引 整理书目`。同一 ID 可替换定义。若新计划已执行、有活跃任务或已推进错过次数，按原世代号回滚会失败。
21. 运行 `.\xl.exe run extlibs/xwork/examples/resume_schedule.xl`，输出 `整理书目 61000000`。记录保持定义文本有效，目标运行时会复制定义及计数。此例在同一进程内恢复，未写文件。

## 记录工具结果和进程输出

这些练习直接传入数据，无需启动进程。只有最后一例会写文件，它使用单独创建的临时目录。

22. 运行 `.\xl.exe run extlibs/xwork/examples/tool_text.xl`，输出 `查到两条 0`。重置后还能读取之前取出的文本。仅传成功标志时，上游把内容设为空字符串。刚初始化或重置的内容则为 `null`。
23. 运行 `.\xl.exe run extlibs/xwork/examples/tool_bytes.xl`，输出 `image/png 3`。中间的零字节也计入长度。这里只演示字节如何传递，三字节样本不含完整图片。
24. 运行 `.\xl.exe run extlibs/xwork/examples/share_scope.xl`，输出 `shared`。两个引用共享同一份外部路径开关，关闭其中一个后另一个仍可读写。此例不会访问任何外部文件。
25. 运行 `.\xl.exe run extlibs/xwork/examples/store_root.xl`，输出 `ready`。用标准库的目录句柄创建制品存储，依次关闭目录和初始引用。保留的引用仍有效。
26. 运行 `.\xl.exe run extlibs/xwork/examples/separate_output.xl`，输出 `ok warn`。写入时第一个参数为假表示标准输出，为真表示标准错误。把第二次写入改到同一条流，观察两个预览的变化。
27. 运行 `.\xl.exe run extlibs/xwork/examples/output_budget.xl`，输出 `6 4 output_limit`。合并后收到六字节，只保存四字节。将额度改成 6，再检查 `complete` 和诊断。只看计数时用 `snapshot(false)`。
28. 运行 `.\xl.exe run extlibs/xwork/examples/collect_output.xl`，输出 `active removed`。把清理目标设成一字节，先验证写入中的文件受到保护，再结束写入并清理。正式目录里请按需设置保留额度，清理可能删除以前的已完成记录。

## 从创建代理到观察任务

以下练习只检查本地状态。使用空会话，关闭自动登记，手动查看工具目录时也不会执行其中的工具。

29. 运行 `.\xl.exe run extlibs/xwork/examples/agent_defaults.xl`，输出 `8 4 120000`。三个值分别是最多管理的任务数、并行工具数和命令超时毫秒数。定义可以复用，创建代理时另传会话和工作目录。
30. 运行 `.\xl.exe run extlibs/xwork/examples/agent_definition.xl`，输出 `invalid_argument ready`。将并行上限设为 65 会失败，改成 2 就能创建。再试上限 64。定义复制所需文本和配置，之后可以关闭配置。
31. 运行 `.\xl.exe run extlibs/xwork/examples/agent_offline.xl`，输出 `0 0`。这次用 `AgentConfig` 直接创建一个代理，库内部为它准备运行时和定义。两个零分别表示工具数和会话条目数。
32. 运行 `.\xl.exe run extlibs/xwork/examples/agent_tools.xl`，输出 `read builtin`。登记内置的只读工具后，用索引 0 读第一行。尝试打印它的 `description`。枚举其他行时先检查 `toolCount`。
33. 运行 `.\xl.exe run extlibs/xwork/examples/agent_generation.xl`，输出 `read books`。变更并发配置后，再读取同一个工具。检查两行的 `parallelSafe` 和 `catalogGeneration`，观察旧行为何仍能显示之前的状态。
34. 运行 `.\xl.exe run extlibs/xwork/examples/agent_driver.xl`，输出 `busy ready`。外部驱动进入运行循环后不能再次进入，退出后可以重新进入。用 `finally` 保证归还成功取得的执行权。
35. 运行 `.\xl.exe run extlibs/xwork/examples/watch_tasks.xl`，输出 `0 1 0`。从启动事件读取代理编号，写入任务配置的 ownerAgentId。监视器只统计归属这个代理且允许访问的任务。监视器只报告状态，推进任务仍由调用者负责。

## 规划工具调用

36. 运行 `.\xl.exe run extlibs/xwork/examples/tool_batch.xl`，输出 `2 1`。先用 `Message.addToolCall` 建立两项只读请求，再把消息交给 `agent.planToolBatch`。两项请求可以在一轮内执行。规划不会读取目标文件。
37. 运行 `.\xl.exe run extlibs/xwork/examples/batch_order.xl`。限制 `read` 的并发后，两行依次为 `0 0 books` 和 `1 1 books`。第一列是消息里的序号，第二列是计划轮次，最后一列是串行组。修改规则后需要重新规划。
38. 运行 `.\xl.exe run extlibs/xwork/examples/batch_resource.xl`，输出 `books.txt 1`。访问标志 `1` 对应 `XWORK_RESOURCE_ACCESS_READ`。先检查 `resourceCount`，资源索引越界会抛出异常。资源声明不代表调用已经获准。
39. 运行 `.\xl.exe run extlibs/xwork/examples/batch_keep.xl`，输出 `read index.txt`。保留一份计划，关闭原计划，再通过 `itemAt` 读取第二行。行会持有该计划的引用，读取失败时保留旧行。

`planToolBatch` 也接受仍有效的 `xllm.Response`，可直接规划非流式应答中的调用。可选的 `turn` 表示会话轮次，`deadline` 为模型单调时钟的绝对微秒数，默认零表示无期限。每批最多 4096 项，空批次合法。未知工具仍出现在计划中，调度时保守地隔离它。这组接口仅生成计划，应用仍须检查工具、权限与执行结果。

## 管理子智能体目录

40. 运行 `.\xl.exe run extlibs/xwork/examples/subagent_defaults.xl`，输出 `8 120000 65536 true`。默认最多 8 轮，超时 120 秒，最终输出上限 64 KiB，权限为只读。
41. 运行 `.\xl.exe run extlibs/xwork/examples/subagent_skills.xl`，输出 `reader read review`。`setTools` 和 `setSkills` 会复制名称数组，工具必须在父目录中可用。技能名称只是元数据，宿主负责约束实际可用技能。
42. 运行 `.\xl.exe run extlibs/xwork/examples/subagent_roster.xl`，输出 `2 0`。`SubagentDefinitions.add` 在加入时复制当前配置。调用 `replaceSubagentDefinitions` 一次发布最多 256 项，传空目录可清空。运行中、名称重复或引用未知工具时，替换失败且原目录不变。
43. 运行 `.\xl.exe run extlibs/xwork/examples/subagent_snapshot.xl`，输出 `reader 检查书目`。替换目录后，旧快照仍保留当时的名称、说明、工具和技能，成功取出的行也独立保留该代目录。
44. 运行 `.\xl.exe run extlibs/xwork/examples/subagent_legacy.xl`，依次输出 `1` 和 `0`。兼容接口使用单独的 `SubagentType`，默认只读，支持后台工作，不再向下委派。需要明确技能和委派限制时请用新版目录。

## 检查恢复快照

45. 运行 `.\xl.exe run extlibs/xwork/examples/recovery_pending.xl`，输出 `id-1 read true`。模拟进程中断后，助手消息中有一次尚未写回结果的只读调用。
46. 运行 `.\xl.exe run extlibs/xwork/examples/recovery_unknown.xl`，观察可用工具和未知工具的两行结果。`automaticRetrySafe` 取决于快照时的工具目录。缺少结果并不能证明外部操作尚未发生。
47. 运行 `.\xl.exe run extlibs/xwork/examples/recovery_refresh.xl`，输出 `1 0`。确认操作已完成后，宿主写回结果，再读取新快照。快照只读，只有空闲代理能创建快照，运行时应等到 `runEnd` 之后检查。

## 离线运行和恢复

48. 运行 `.\xl.exe run extlibs/xwork/examples/run_offline.xl`，由客户端的本地传输回调返回固定回答。第一行是 `已完成 1 5`，表示一次模型调用，共五个令牌。第二行 `2` 是本轮用户和助手消息的总条数。
49. 运行 `.\xl.exe run extlibs/xwork/examples/resume_turn.xl`，输出 `已完成 2 1`。会话已保存用户消息，调用 resume 直接继续当前轮，避免重复追加问题。
50. 运行 `.\xl.exe run extlibs/xwork/examples/resume_decision.xl`，第一次尝试后仍有一个未决调用。从快照取出与调用 ID 对应的记录，用 identify 把执行 ID 复制给决定。将结果记录为不确定后，第二行输出 `0 已完成`。该操作不会重新执行这个工具。
51. 运行 `.\xl.exe run extlibs/xwork/examples/resume_group.xl`，输出 `2 0 已完成`。每次调用 add 都会复制动作、调用 ID 和执行 ID。用 snapshot.validate 检查已有决定。执行时仍会检查当前快照。原生库会先核对全部决定，缺失、重复或未匹配的决定可能导致整批拒绝。

最后两个练习只构造历史消息，工具从未执行，所以仅在练习中关闭写后验证。真实中断后应先核实外部状态，保留默认验证，避免重复提交有副作用的操作。记录不确定结果后，未知效果仍可能被视为工作区发生变更。

每次调用 run 或 resume 都会更新传入的 RunResult，失败时不会遗留上一次的回答。需要长期保存的文本请在下一次调用前读取，统计值可以用 copyStats 复制到独立的 SessionStats。只读子代理使用独立会话，示例中的子代理通过父代理持有的客户端取得本地应答。

## 领取通知和读取制品

52. 运行 `.\xl.exe run extlibs/xwork/examples/collect_notices.xl`，第一行是 `bookcase 整理完成`。任务和领取通知的代理必须匹配。释放任务后仍可读到通知地址和预览，第二次领取返回的条数是零。通知只会被领取一次，应在拥有代理的线程上调用，期间不要并发修改任务。
53. 运行 `.\xl.exe run extlibs/xwork/examples/read_artifact.xl`，内置 read 工具读取临时工作区的文件。超过内联限制后，完整输出存为制品。第一行 `1 read 64` 表示有一份制品，来源为 read，SHA-256 字符串长度为 64。随后两行显示读取前 16 字节及余下内容后的偏移和结束标志。练习退出前删除自己创建的临时目录。

`takeTaskNotices` 返回假时未领取新通知。返回真时先检查 count 和 textComplete。若文本分配失败，已领取的任务 ID、退出码与状态仍可读取，文本返回 null。读取范围为 0 到 count 减 1。下一次领取会复用缓冲区，已取出的字符串独立有效。

`ArtifactInfo` 持有运行时引用，查询失败时保留上一次成功的记录。文件本身仍可能被删除或修改。`ArtifactChunk` 可反复用于分块读取，长度上限为 1 MiB，传 0 时采用默认的 64 KiB。读取失败时查看 WorkError，只有成功时才消费数据。dataBytes 返回独立的字节串。

## 管理 MCP 服务

[用标准输入输出调用工具](examples/mcp_stdio_count.xl)在两个本地进程之间传递 JSON-RPC 消息。运行 `./xl run extlibs/xwork/examples/mcp_stdio_count.xl`，客户端输出 `three books`。无需联网，也无需安装 Python。

同一个文件里包含客户端和服务端。JIT 模式启动子进程时传入 `-DXWORK_BOOK_SERVICE`，子进程只编译标准输入输出和 JSON 处理代码，无需再次载入客户端的扩展包。编译为独立程序时，两种角色都保留，用 `--book-service` 选择服务端。启动等待上限为 180 秒，普通请求的等待上限为 15 秒。

客户端用 `McpClient.connect` 建立连接，调用 `refreshTools` 把工具加入代理，然后向 `callTool` 提交空对象。服务端只提供固定的书目计数，每行写一份协议回复，调用 `console.flush()` 后再读下一行。代理持有已注册工具的客户端引用，因此结束时也要关闭代理。

[在本机发现和恢复工具](examples/mcp_local_catalog.xl)启动临时 HTTP 服务，公布一个只读的书目统计工具。运行 `./xl run extlibs/xwork/examples/mcp_local_catalog.xl`，预期输出 `library count restored 1`。无需外部服务、模型或账号。

1. 用 `refreshMcpServer` 取得工具目录，限定代理只能使用 `library`。
2. 加载 `count`，用服务名和工具名取得选择记录，记下实际调用名和定义摘要。
3. 卸载工具后，按只读权限和 4 KiB 的模式上限恢复选择。用调用名查回记录，确认摘要一致。
4. 用 `mcpRead` 读取资源列表并检查书目条目。最后断开服务并注销。此例只读目录，不执行工具。

54. 运行 `.\xl.exe run extlibs/xwork/examples/mcp_registry.xl`。注册一项禁用的服务，启用后仍未连接。注销后服务数量为零。
55. 运行 `.\xl.exe run extlibs/xwork/examples/mcp_sources.xl`，输出两行 `2 0 2` 和 `2 0`。同一来源的配置可以整批替换，提交空列表移除这一来源。McpServers.take 成功后接收配置中全部数据，传入的配置恢复为默认值。
56. 运行 `.\xl.exe run extlibs/xwork/examples/mcp_scope.xl`。代理获得 tools、load 和 fetch 三个发现工具。setMcpServers 指定代理可用的服务器，修改范围时代理必须空闲。
57. 运行 `.\xl.exe run extlibs/xwork/examples/mcp_stdio.xl`，输出 `books false 0`。创建标准输入输出客户端时只复制配置，调用 connect 才会启动程序。练习使用的程序名仅作示例，四个练习都不会启动外部程序。

McpServerConfig.configure 设置标识、摘要、程序、目录、服务地址和协议版本。使用标准输入输出时传入程序，使用 HTTP 时传入服务地址并设置匹配的 transport。环境变量和参数在设置时复制，reset 释放全部已配置内容。跨配置复用时请先 reset。默认继承环境变量，可用 inheritEnvironment 关闭。

McpClient.refreshTools 成功后代理保留相应客户端，关闭调用方的客户端变量不会使目录中的代理工具失效。销毁代理后再释放它持有的客户端。McpInfo 复制状态字符串，McpServerInfo 则持有所在运行时，查询失败时保留上一行。调用 callTool 后需要分别检查 XWORK 返回码和 ToolOutput.success。用量、超时和截止时间均沿用原生配置，同一运行时的 MCP HTTP 授权可参考第 65 个练习。

## 启动异步任务

58. 运行 `.\xl.exe run extlibs/xwork/examples/async_status.xl`，输出 `true true false` 和 `0`。新建的任务具有独立标识，必须显式启动才会把提示写入会话。
59. 运行 `.\xl.exe run extlibs/xwork/examples/async_loop.xl`，等待本机回环服务响应。第一次等待的截止时间已过，任务仍在运行。服务返回回答后再次等待，输出 `welcome 5 2`。本例不连接外部网络。
60. 运行 `.\xl.exe run extlibs/xwork/examples/async_resume.xl`，用已有用户消息创建恢复任务，输出 `true true 2`。创建时原生库已复制恢复决定，原始配置可以释放。

任务持有代理，先关闭任务再关闭代理。启动后会话由工作线程独占，主线程可以查询状态、等待或请求取消。wait 的截止时间只约束本次等待，超时后应检查任务状态。wait 或 getInfo 确认进入终态后可再次访问会话。直接关闭仍在运行的任务会请求取消，并等待工作线程退出。

RunConfig.deadline 使用单调时钟的绝对微秒值，默认不设截止时间。普通提示使用 Run.open，图文消息使用 Run.openWithUserMessage，首段文本必须与提示相同，其后跟 1 至 4 个图像数据段。带有 xlang 传输回调、代理回调或模型钩子的配置仍使用同步 Agent.run。异步 start 会拒绝这些配置，避免在原生工作线程上进入 xlang 回调。

## 让会话驱动工具调用

61. 运行 `.\xl.exe run extlibs/xwork/examples/executor_session.xl`，输出 `true true 0`。用 `Executor.bind` 绑定代理，通过 `copyTools` 向空请求复制工具定义。用 `execute` 直接调用 `read`，在解绑后读取已保存的结果。会话没有新增消息。

调用 `execute` 返回真，表示执行器已经交付了一份结果。用 `success` 判断工具操作是否成功。`test/executor_tools.xl` 先读取书目文件，再读取缺失文件并检查失败内容，最后用同一执行器重新读取书目。下一次调用会更新结果，需提前保存文本。用完后先 `unbind` 再关闭代理。

## 注册自己的工具

62. 运行 `.\xl.exe run extlibs/xwork/examples/toolcb_register.xl`，输出 `count_books`。先创建 ToolHandler，声明 effects，再向运行时注册工具。代理使用自己的目录，调用 adoptRuntimeToolCatalog 可以取得最新的运行时目录。
63. 运行 `.\xl.exe run extlibs/xwork/examples/toolcb_call.xl`，输出 `三本书 2`。第一次模型回答请求工具，第二次读取工具的实际输出。两个回调分别声明只读路径和写入统计结果。整个过程无需模型服务。

- ToolHandler 持有语言回调。工具目录复制注册时的设置和说明，应用应保留处理器，直到不再需要执行该工具。关闭处理器后，任何目录里的旧条目仍可查看，执行时会返回失败信息。不要把语言工具设置为并行工具。工作线程不会调用语言回调。
- 回调只在创建处理器的线程上运行。ToolInvocation、PermissionResourceWriter 和 ToolResultWriter 仅在本次回调内有效。权限描述阶段只声明资源，不执行操作。执行时可用 write、writeText、setImage 组合结果，最后调用 setSuccess 并返回 XWORK_RESULT_OK。
- ToolDefinitions.add 复制一项工具的设置。replaceToolsBySource 原子替换指定来源，检查返回值的 ok 和 removed。传入空表可移除该来源的所有条目。失败时保留原目录。调用后可以关闭表。
- prepareRequest 用作用域区分服务和账户，持久化能力取决于会话存储和宿主明确声明的可重试只读策略。临时会话得到非持久令牌，令牌本身不保证操作可重试。saveArtifact 仅在允许保存时有效，返回非零制品编号，失败时检查 WorkError。

## 管理进程额度和 MCP 授权

64. 运行 `.\xl.exe run extlibs/xwork/examples/owner_budget.xl`，输出 `2 0 0 0`。ProcessOwner 给共享它的代理设置同时在用的进程额度。零额度拒绝新进程。额度只约束内置 exec 和 spawn，不提供沙箱。活动任务持有独立引用，进程清理后归还额度。关闭代理不会取消运行时里的后台任务，等待完成后还应调用 releaseTask。
65. 运行 `.\xl.exe run extlibs/xwork/examples/owner_auth.xl`，输出 `books`。运行时和它的所有别名共享一份 MCP HTTP 授权绑定。再次绑定会返回 null。保留绑定直到请求结束，close 后可重新绑定。授权回调只在创建线程执行，工作线程遇到有效绑定会拒绝请求。回调应核对服务标识、端点和取消状态。需要刷新时 refresh 为真。setHeader 只写入本次请求的授权值，传空串保留普通配置，非法值会拒绝整次请求。局域网专用传输和标准输入输出传输不调用该提供器。示例不发出网络请求。

## 查询子智能体的运行限制

66. 运行 `.\xl.exe run extlibs/xwork/examples/subagent_policy.xl`，输出 `8 120000 true`。用 `replaceSubagentDefinitions(issue, name, description, systemPrompt)` 可以按 XWORK 默认配置发布一个子智能体。这会替换整个目录。可选的后两个参数是模型和推理强度。需要指定技能、工具和限制时使用带配置对象的重载。
67. 运行 `.\xl.exe run extlibs/xwork/examples/agent_events.xl`，依次输出 `start 1`、`tokens 5`、`done` 和 `已完成`。模型回答和用量来自本地测试函数。试着在收到 `XWORK_EVENT_AGENT_START` 时返回 `false`，把运行结果断言改为 `XWORK_RESULT_CANCELLED`，观察模型是否被调用。
68. 运行 `.\xl.exe run extlibs/xwork/examples/tool_permissions.xl`，依次输出 `allow count_books`、`before count_books`、`after true` 和 `三本书 2`。这个本地工具声明一个只读资源，返回固定的计数，无需准备文件。把检查中的文件名改为 `other.txt`，观察权限被拒后不再触发工具钩子。此时本例的模拟模型也需要改为接受拒绝消息。
69. 运行 `.\xl.exe run extlibs/xwork/examples/agent_model.xl`，输出 `收到 书目 3`。第 5 个回调接收 ModelAttempt 和 ModelRoute。用 `route.outputLimit` 把输出限制设为 128，传输回调检查发出的请求并提供固定应答。
70. 运行 `.\xl.exe run extlibs/xwork/examples/agent_phases.xl`，输出 `prepare false`、`finished 0` 和 `收到 书目`。第 6 个回调在准备阶段检查运行类型，在结束阶段读取结果。
71. 运行 `.\xl.exe run extlibs/xwork/examples/task_progress.xl`，输出 `0 1 2`。三个任务事件记录等待、运行和成功。用最后一条事件的任务修订号核对任务快照，确认二者对应同一次更新。
72. 运行 `.\xl.exe run extlibs/xwork/examples/workspace_scope.xl`，输出 `true false`。安装文件范围，关闭调用方的引用，再挂载当前目录。两条示例路径只用于受保护路径判定，不访问磁盘上的对应文件。
73. 运行 `.\xl.exe run extlibs/xwork/examples/catalog_sources.xl`，输出 `builtin 0`。按来源移除工具时，`builtin-explore` 会独立保留。切换到空的运行时目录后，仍能从变更前的快照读取工具来源。
74. 运行 `.\xl.exe run extlibs/xwork/examples/replace_runtime_tools.xl`，输出 `books count_books db`。一次替换同一来源的工具，再为新工具指定串行组。示例中的计数工具只读且可重复执行，因此允许恢复时重试。
75. 运行 `.\xl.exe run extlibs/xwork/examples/save_tool_artifact.xl`，输出 `9 三本书`。工具回调申请请求标识，返回简短文字并在临时目录保存制品。关闭智能体后按编号读取制品，核对 UTF-8 字节数。
76. 运行 `.\xl.exe run extlibs/xwork/examples/return_tool_image.xl`，输出 `image/png 70`。工具同时写入文字和单像素 PNG。会话关闭前取出图片和媒体类型，关闭后继续使用独立副本。
77. 运行 `.\xl.exe run extlibs/xwork/examples/read_only_child.xl`，输出 `indexed 1 0`。固定响应来自本机钩子，子任务深度为 1，父会话没有新增记录。
78. 运行 `.\xl.exe run extlibs/xwork/examples/limit_recovery.xl`，输出 `true false 2`。恢复策略只接受第一次请求。取消智能体后，再次申请恢复不会进入回调。
79. 运行 `.\xl.exe run extlibs/xwork/examples/compact_history.xl`，输出 `0 1 true`。使用本地模型回调压缩历史，检查摘要代次和覆盖的记录序号。
80. [优先预览错误输出](examples/preview_streams.xl) 将预算设为 8 字节，用 `preview(true)` 优先预览标准错误，输出 `pr failur`。改用 `preview(false)` 观察两路长度。`disableAutoSave` 禁止自动转存，超出预算可能丢失内容。通过 `foldWarnings` 控制警告折叠，`storeBytes` 和 `maxAgeSeconds` 分别设置存储配额和保留时长。
81. [限制进程输出](examples/process_limits.xl) 用 `setResultLimits` 和 `setProcessLimits` 向智能体和定义配置传入独立副本。输出 `512 4096 65536`。预览、每批、捕获和存储上限以字节为单位，零采用库默认值。
82. [结束中断的对话](examples/finish_interrupted.xl) 记录会话末尾的序号，调用 `finishInterrupted`，输出 `true 0`。未完成的工具调用会标为结果不确定，随后追加一条合成回复。不调用模型，也不重试工具。返回零时请重新检查会话，写入可能已部分完成。
83. [保存工具选择](examples/mcp_selection.xl) 用四个演示字段重建本地记录，关闭记录后打印 `library count 64`。实际使用时应通过 `agent.findMcpSelection` 按服务和工具名查找，或通过 `agent.mcpSelection` 按调用名查找。查找和导入失败会清空目标记录。只在相同项目和连接身份下重用记录，不保存请求参数、服务地址或授权头。
84. [定制长结果的预览](examples/tool_preview.xl) 输出 `true true false`。正文超过内联上限时会采用工具给出的预览。本例关闭了制品写入，完整统计不会另存为文件。`setPreview` 只接受一次非空 UTF-8 文本，最多 8192 字节，超长或重复的请求会返回假。
85. [复用技能说明](examples/skill_reuse.xl) 输出 `true false` 和 `false true`。仅在获准读取完整的纯文本技能说明后，用只读工具写入正文并标记成功，最后调用 `markSkill`。两次都执行工具回调。正文与参数相同且先前的完整记录仍有效时，第二次可以只写入对先前记录的引用。不要给搜索结果、检查信息或资源片段加此标记。
86. [读取技能文档](examples/skill_document.xl) 检查标题是否完整，再解析名称、说明、依赖和参数。分段读取时，`headerBytes` 返回零表示尚未读到完整的头部。最后一段才把 `endOfFile` 设为真。返回长度按字节计。取出的字符串在文档关闭后仍可读。
87. [展开技能参数](examples/skill_expand.xl) 用 `alpha` 替换 `$target`。这里只做文字替换。要检查来源、依赖和版本，请通过目录调用。输出对象可复用，展开失败会清除上次的结果。
88. [从目录调用技能](examples/skill_catalog.xl) 在内存里查找 `verify`，按来源和所需的 MCP 服务授权，输出 `Inspect build alpha`。把允许的服务改成其他名称，搜索页就会变为空页。读取条目前应先检查 `count`。
89. [读取技能资源](examples/skill_resource.xl) 只允许从指定文档版本读取内存中的调色板。读取后还要重新核对权限。改用文件系统时，宿主需要确保文件是获准版本、获准目录里的常规文件。单独检查路径格式无法保证实际文件满足这些条件。
90. [复用结果页](examples/skill_page.xl) 每页只读一个标识，按游标再次查询，输出 `one two`。保留要用的字符串再翻页。获取最后一项后继续查，成功的空页会清除之前的条目。
91. [同一操作断线重连](examples/reconnect_model.xl) 模拟网关先返回 503，一秒后再取回结果，输出 `重连` 和 `收到 2 0`。两次模型调用共用一个操作键，生成重试计数仍为零。只有在网关支持幂等键并检查请求正文一致性时才启用。每个新操作都要分配不同的键，重连时使用原键和原调用方身份。不要在身份字段填写令牌或密钥。

92. [替换中断的草稿](examples/recover_draft.xl) 模拟生成到一半失去连接。`route.enableDraftRecovery(c_uint(1), false)` 只允许替换一次。输出 `重新生成` 和 `complete 2 1`，对应两次模型调用和一次草稿替换。

93. [按生成步骤限制重试](examples/step_recovery.xl) 在查询书目之前和取得结果之后各模拟一次断流。共用一次额度时输出 `run 1 exhausted`。改用每步一次后输出 `step 2 三本书`。两种情况下查询都只执行一次。可把第二次断流移到同一步，观察额度何时耗尽。

## 在路由回调中选择恢复方式

- `enableDraftRecovery(streamRetryLimit, correctArguments)` 为这次路由选择策略。首个参数是本轮运行累计允许的草稿替换次数，填零关闭独立额度。替换只适用于尚未提交的智能体草稿，尝试类型是 `XWORK_MODEL_STREAM_RETRY`。通过 `result.streamRetries` 查看消耗，`result.modelRetries` 仍只记录常规重试。
- 第二个参数为 `true` 时，若模型返回的整批工具参数在回调前校验失败，智能体可以追加一次纠正提示，尝试类型为 `XWORK_MODEL_ARGUMENT_CORRECTION`。错误批次中的工具都不会执行。纠正本身中断时不再使用草稿额度。
- 两项都关闭时无需调用。两项都关闭或重复设置都会返回 `false`。该方法可与 `enableReconnect` 一起使用。重连复用原键，重新生成和参数纠正要分配新键。每次取得路由都要明确选择策略，回调结束后路由立即失效。详见[恢复边界测试](test/draft_recovery.xl)。
- `enableStepRecovery(streamRetryLimit, correctArguments)` 把替换额度限定在一次模型生成内。提交工具结果、开始下一次生成时可重新使用额度。同一步内反复断流仍受上限约束。它和 `enableDraftRecovery` 每次取得路由只能选一个。
- 请求已全部上传、尚未收到响应字节就断开连接时，服务端可能已经计费。只有在明确接受再次生成的成本后，才在设置非零额度的同一个回调中调用 `route.allowHeaderEofRecovery()`。它和断流替换共用额度，每次取得路由都要单独授权。仅允许参数纠正、尚未设置额度或重复授权均返回 `false`。
- 用 `issue.copyModelError(model)` 取得模型错误后，`Work.modelHeaderEof(model)` 判断上传后是否在响应头前断连，`Work.modelIdleStream(model)` 判断响应流是否一直没有进展，`Work.modelToolDraftFault(model)` 判断未完成的工具草稿是否遇到上游错误。这些函数只读取诊断。调用它们不会授权重试或执行工具。见[路由授权测试](test/recovery_consent.xl)。

### 技能目录的生命周期

`SkillCatalog.open` 依次接收标识、来源、目录、文档和优先级数组。数量传 `-1` 表示使用全部行。每个标识以优先级最高的来源为准，优先级相同时保留最早的来源。创建后可释放原始数组。搜索页按标识排序，`cursor` 可用于下一次查询。结果页的容量范围是 1 到 1024，非空页默认指向首项。调用 `select(i)` 切换到同一页的其他条目，失败时保留原位置。页面保留原始目录，使用完后请调用 `close()`。

需要反复查询时，先用 `search` 创建固定容量的结果页，再用 `searchInto(access, page, query, cursor)` 填充同一页。它返回本次查询是否执行。成功后用 `count` 判断有没有结果。另一目录也可以复用这页，查询完成后由它持有新目录。回调期间无法读取半写入的条目，也无法向正在查询的同一页再次写入。超长查询被拒绝并保留原结果，见 [重入与跨目录测试](test/skill_reentry.xl)。

宿主已经解析了文档时，可用 `doc.expandTemplate` 按声明的参数名展开宿主提供的文本，省去每次创建参数数组的开销。它不读取正文，也不检查调用权限。需要执行访问控制时请使用 `catalog.invoke`。

`SkillAccess` 的授权和读取回调在创建它的线程执行。`SkillRequest` 只在本次回调期间有效。`requirement` 指明需要检查的权限，`requested` 给出具体标识、依赖名称或路径。按需启用 `userSelected`，只有用户明确选择时才允许使用手动调用权限。搜索成功后，调用和读取仍必须传入选中的标识、文档摘要并重新授权。

资源回调只可调用一次 `provide`，空文件也请显式传入 `b""`。超出上限、重复提交、回调失败或读取期间撤销权限都不会交付数据。成功后用 `dataBytes()` 复制字节，二进制资源的 `text` 为空。有关版本失效、权限变化和重入行为，请参阅 [搜索测试](test/skill_search.xl) 与 [资源测试](test/skill_read.xl)。

`restoreMcpTool` 根据当前服务范围、调用名、定义摘要、允许的工具效果和参数定义字节上限重新核对选择。恢复不执行工具，也不能替代调用时的权限检查。使用支持取消的重载时，将 `CancellationToken` 放在 `WorkError` 前面。`test/mcp/stdio.xl` 在本机演示取消、超时、拒绝过期定义、恢复和重复恢复。

`agent.subagentPolicyAt(index)` 返回当前目录中一项的限制、权限、工具与技能数量。先检查 `ok`。索引无效或未取得目录时，`ok` 为假，其他字段归零。多次读取同一代目录时，先取得 `subagentCatalogSnapshot()`，再用快照的 `policyAt(index)`。结果是独立的数值与布尔字段，关闭快照后仍然有效。需要按同一代目录依次读多条完整记录时，用快照的 `definitionAt(index, row)`。

[刷新一条子智能体记录](examples/refresh_subagent.xl) 用 `SubagentDefinitionInfo.open()` 准备一个可重复写入的 `row`。每次调用 `agent.subagentDefinitionAt(index, row)` 都从当前目录读取。读取成功返回 `true`，记录持有该代目录的引用，关闭代理后仍能读取名称、提示词、工具和技能。未能取得目录或索引越界时返回 `false`，记录保持不变。用完调用 `row.close()`。范例输出如下。

~~~text
reader 核对书名
保留 reader
editor 整理索引
~~~

用 `tools/check_xwork_bench.py --workload subagent` 对照子智能体目录的四种用法。`subagent-row` 每轮创建记录并取得目录快照，`subagent-reuse` 在计时前创建记录、每轮直接刷新，`subagent-policy` 循环复用事先准备的字符串并按值读取限制，`subagent-literal` 直接在调用处传入三个字面量。各组都在计时前创建会话和代理。手写 C 每轮用默认配置替换目录并检查限制。复用组的 C 代码也将目录引用保留到下次读取成功。各组只检查只读标志与最大轮数，未计入把名称等文本复制为字符串的成本。

## 使用约定

- `RuntimeConfig` 对应上游的十个字段。配置中的零上限按库默认值解释。登记计划任务时需要非空标签，传入计划 ID 时还须设置非零世代号。四段文本只在调用期间借用，原生库保存自己的副本。登记任务不会自动运行命令或启动调度服务。
- `WorkError` 保存最近一次接收它的调用结果。先检查可空对象、布尔值、`created` 或 `result`，再读取诊断。需要底层模型错误时用 `copyModelError` 写入一个已打开的 `xllm.ModelError`。
- `Runtime`、目录和可写记录在创建线程使用。只读的任务和事件快照可以供多线程读取。各线程使用自己的 `TaskInfo` 和 `RuntimeEvent`。成功读取一行会让该行持有对应快照，查找失败保留旧行。用完逐个 `close()`。
- `waitTasks` 的数量传 -1 使用整个 ID 数组，非负值选取前缀。截止时间采用`xrtTimer()` 同一单调时钟上的绝对微秒值。可在诊断参数前传入 `CancellationToken`。等待被取消后，任务本身仍可继续。
- 任务历史最多保留 16 条，运行时事件使用独立的全局游标。事件页大小传 0 时默认取 256 条，最大 1024 条。若观察到 `historyLost`，通过新的任务快照重新同步状态。
- 结果和事件正文可能从 UTF-8 字符中间截断，用 `bytes` 读取。输出窗口按标准输出、标准错误、结果的顺序共用预算。检查各自的 `Dropped`、`Start`、`Next` 和实际长度，`complete` 表示任务已进入终态。
- 已接入运行时、计划任务、任务和事件快照、代理创建、工具目录与任务监视、文件作用域、制品存储的创建与引用、工具输出和进程输出。计划接口由调用者轮询。支持客户端传输回调、V2 工具注册和制品读写。支持同步事件、权限检查、审批和工具钩子。
- 计划的起始时间、到期时间和下次唤醒时间使用 Unix 纪元微秒。分钟、小时按经过时间计算，每天和每周保持选定时区的钟面时间。本地时区遇到夏令时空缺会跳过该次，重复时段使用 `foldPolicy` 选择较早或较晚的一次。
- 计划 ID 限 1 至 128 个 ASCII 字母、数字、下划线、连字符或点。登记、计算和替换时同时传入 ID、标签，按需传入通知、会话、代理配置名和输入。计划定义在同一个运行时的整个存活期内占用名额，包括已替换或注销的历史定义。请按实际替换频率设置 `uMaxSchedules`。
- `ScheduleInfo` 和 `ScheduleClaim` 保存从运行时借来的文本，首次读到有效记录时会持有该运行时，关闭它们才会归还引用。查找失败时旧记录仍可读。每次领取都先检查 `ok` 和 `claimed`，再访问本次任务。并发占满时，队列策略会保留一个待领取的时间点，跳过策略会把游标推到未来。
- `ToolOutput` 分别保存文本和图像。重设一项保留另一项，`reset()` 同时清除两项。MIME 最多保存 31 字节，过长时可能截断 UTF-8 字符，此时用 `imageMimeBytes()`。取出的文本和字节在关闭记录后仍可用。
- `FileScope` 支持跨线程持有。其他新增对象在创建线程操作。传入目录时用标准库的 `FileRoot`。制品存储和进程输出各自在创建期间取得自己的目录引用。若指定标准输出或标准错误的显式路径，上游直接使用该路径创建新文件，路径不受传入目录约束，也不属于自动清理范围。
- `ProcessOptions.inlineBytes` 取值 1 到 1048576，默认 32768。两路预览共用这份预算。启用自动保存时，一路超过预算的四分之一（上限 4096 字节）就尝试转存。二进制或需要折叠的输出可能更早转存。无法打开文件时会保留有限的内存前缀。两条流共用 `maxBytes`。即使超出额度或保存失败，`write` 也可能继续接收数据。用 `finish()` 结束写入，检查快照的 `complete`、`outputError` 和 `systemCode`。
- 快照独立于写入对象。传 `true` 时文本是预览，可能含省略提示。传 `false` 时两个文本属性都为 `null`。自动文件的 `stdoutPath` 是逻辑路径，读取文件用 `stdoutNativePath`。清理按目录中各次写入的总量和年龄限制执行，活动记录按预留上限计，无法降至目标时返回假。
- 选择 `Agent.open` 时使用 `AgentConfig`，选择 `Agent.openWithRuntime` 时提供运行时、定义和 `AgentOptions`。均可在工作目录参数之前传入取消令牌。需要自定义模型或观察运行阶段时可以用下文的回调组。本组例程不连接模型服务。
- 需要在当前线程读取实时事件时，用 `Agent.openObserved` 或 `Agent.openObservedWithRuntime`，把 `AgentObserver` 放在工作目录之前。可选的取消令牌在回调之前。返回真继续，返回假请求取消。回调抛出的异常会回到调用方。回调期间不要再调用该代理的方法。
- `AgentEvent` 只在一次回调期间有效。跨回调保存时先取出所需字段，或用 `textBytes()` 复制文本。代理持有回调和它捕获的对象，结束时应显式关闭代理。带观察器的代理不支持 `Run.start`。对其他线程发来的事件，底层会拒绝投递并返回假。
- 使用 `tools/check_xwork_bench.py --workload observer` 对照普通回合和观察事件的回合。两组都计入会话和代理的创建、一次本地模型回答、结果检查与释放。
- 在创建线程用 `AgentCallbacks.open(observe, permission, approval, hook, model, extension)` 准备回调组。六个位置均可传 `null`，至少提供一个回调。用 `Agent.openWithCallbacks` 或 `Agent.openWithRuntimeCallbacks` 创建代理。参数位置与 `openObserved` 系列的观察器一致。一个组可供多个代理复用，创建完毕可关闭组句柄。最后一个持有者关闭时释放回调。不要从回调中重入同组的代理。该组同样不支持工作线程运行。
- 权限检查可返回 `XWORK_PERMISSION_ALLOW`、`XWORK_PERMISSION_DENY` 或 `XWORK_PERMISSION_DEFAULT`。最后一种沿用原生规则，例如只读工具可以直接执行，其他调用可按 `XWORK_APPROVAL_CALLBACK` 请求审批。资源来自工具自身声明。读取前检查 `resourceCount`，下标越界时资源名返回空值，种类和访问位返回零。所有请求和钩子视图都只在回调期间有效。
- 工具钩子返回 `XWORK_HOOK_CONTINUE`、`XWORK_HOOK_DENY` 或 `XWORK_HOOK_CANCEL`。要阻止操作，请在执行前拒绝。执行后拒绝会使工具结果失败，已经产生的影响无法撤销。无效的权限结果会拒绝调用，无效的钩子结果会取消运行。回调抛出的异常会返回到发起运行的位置。
- 使用本地应答时，以 `ClientConfig.openExchange` 创建客户端。客户端只在创建线程调用 xlang 传输回调。需要跨线程运行时使用原生传输。
- `model` 接收本次尝试和路由配置。先检查 `attempt.cancelled` 和 `attempt.purpose`，再设置输出限制。返回真允许通过客户端继续，返回假拒绝本次请求。尝试和路由对象离开回调即失效。
- `extension` 收到的 `AgentContext` 只在当前回调有效。按 `phase` 区分准备、工具和结束阶段。返回 `XWORK_RESULT_OK` 允许继续。已发生的操作不会回滚。
- 只在 `XWORK_AGENT_EXTENSION_REQUEST` 阶段用 `requestCompaction()` 请求先压缩再构建。上游只允许一次重建，没有可安全压缩的历史时会失败。只在 `XWORK_AGENT_EXTENSION_RECOVERY` 阶段且 `recoverySafe` 为真时，可用 `retryAfter(delayMs)` 登记恢复等待。根据 `recoveryStage`、`recoveryAttempt` 和截止时间限制次数。返回成功本身不会请求重试。此接口不能用来重放工具。
- 使用 `tools/check_xwork_bench.py --workload model` 比较会话应答、预先准备的代理模型和带请求及应答检查的代理模型。各组都包含同一轮本地应答及会话、智能体和结果的创建与释放。
- 代理会保留会话引用，调用者的变量离开作用域后仍可查询代理。若提前显式关闭会话，代理的后续普通调用会失败，此时仍要关闭代理。运行时、定义和制品存储由原生库保留，选传的模型客户端也会获得独立引用。
- 会话为空且启用 `injectSystemPrompt` 时，创建代理会向会话添加一条系统消息。默认关闭。工作目录必须存在，目录别名仅允许 1 至 48 个小写字母、数字或连字符。
- 工具目录按世代保留。读取 `ToolInfo` 会保留对应的目录，失败保留原行。更改代理的并发策略不修改此前取得的记录。调用 `adoptRuntimeToolCatalog` 会用运行时目录替换代理当前的本地目录。

## 只读取任务和事件的数值

用 `TaskSnapshot.statusAt(index)` 按位置读取，或用 `statusOf(taskId)` 按编号查找。先检查 `ok`，因为等待状态的值也是零。成功时可读 `taskId`、`kind`、`state`、`revision`。需要标签、调度信息时继续使用 `TaskInfo`。

`EventSnapshot.summaryAt(index)` 返回事件编号、类型、任务编号及任务变更的类型、状态和修订号。只在 `kind == XWORK_EVENT_TASK_UPDATED` 时解释任务变更字段。历史被截断时先检查 `historyLost`，重新取得任务快照。需要文本时用 `RuntimeEvent` 读取完整记录。

以上数值在快照关闭后仍有效。索引越界或任务不存在时 `ok` 为假，其他字段为零。已关闭的快照不能再次查询。[快照测试](test/snapshot_values.xl)演示失效边界。用 `tools/check_xwork_bench.py --workload snapshot` 对照复用完整记录、按值读取和手写 C，每次测量都按位置和编号各查一次任务，再查一次事件。
