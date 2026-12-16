# xwork

用 xwork 3.11.0 在内存里登记一个整理书目的任务，观察状态变化、分段读取结果，并尝试恢复中断的记录。包的 ABI 版本为 10，使用同批 xllm、xllm-session、xhttp、xhttp-policy 和 xhttp-client。练习无需网络、模型账号或本地服务，也不会运行工具。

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

## 从单次任务到重复计划

下面各例用给定时间模拟轮询，每次运行都能立即看到结果。

14. 运行 `.\xl.exe run extlibs/xwork/examples/next_once.xl`，输出 `1000000 exhausted`。按微秒询问某一时刻之后的下一次执行。用 `ok` 判断调用成功，再看 `hasOccurrence`。一次性计划执行完后再查，后者为假。
15. 运行 `.\xl.exe run extlibs/xwork/examples/weekly_calendar.xl`，输出 `1772587800000000`，对应东八区 2026 年 3 月 4 日星期三上午九点半。把 `weekdayMask` 改为 0，观察只保留开始日所在星期几时，下一次为何落在星期一。
16. 运行 `.\xl.exe run extlibs/xwork/examples/register_schedule.xl`，输出 `1 1000000`，分别是当前登记数和下一次到期时间。登记后可以用 ID 查询，也能用从零开始的序号读取。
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
35. 运行 `.\xl.exe run extlibs/xwork/examples/watch_tasks.xl`，输出 `0 1 0`。这次使用已有的运行时和定义创建代理。观察同一运行时里任务开始前、运行中和完成后的计数。监视器只报告状态，推进任务仍由调用者负责。

## 使用约定

- `RuntimeConfig` 对应上游的十个字段。配置中的零上限按库默认值解释。登记计划任务时需要非空标签，传入计划 ID 时还须设置非零世代号。四段文本只在调用期间借用，原生库保存自己的副本。登记任务不会自动运行命令或启动调度服务。
- `WorkError` 保存最近一次接收它的调用结果。先检查可空对象、布尔值、`created` 或 `result`，再读取诊断。需要底层模型错误时用 `copyModelError` 写入一个已打开的 `xllm.ModelError`。
- `Runtime`、目录和可写记录在创建线程使用。只读的任务和事件快照可以供多线程读取。各线程使用自己的 `TaskInfo` 和 `RuntimeEvent`。成功读取一行会让该行持有对应快照，查找失败保留旧行。用完逐个 `close()`。
- `waitTasks` 的数量传 -1 使用整个 ID 数组，非负值选取前缀。截止时间采用`xrtTimer()` 同一单调时钟上的绝对微秒值。可在诊断参数前传入 `CancellationToken`。等待被取消后，任务本身仍可继续。
- 任务历史最多保留 16 条，运行时事件使用独立的全局游标。事件页大小传 0 时默认取 256 条，最大 1024 条。若观察到 `historyLost`，通过新的任务快照重新同步状态。
- 结果和事件正文可能从 UTF-8 字符中间截断，用 `bytes` 读取。输出窗口按标准输出、标准错误、结果的顺序共用预算。检查各自的 `Dropped`、`Start`、`Next` 和实际长度，`complete` 表示任务已进入终态。
- 已接入运行时、计划任务、任务和事件快照、代理创建、工具目录与任务监视、文件作用域、制品存储的创建与引用、工具输出和进程输出。计划接口由调用者轮询。自定义代理回调、模型执行、用户工具注册和制品内容访问等入口仍待接入。
- 计划的起始时间、到期时间和下次唤醒时间使用 Unix 纪元微秒。分钟、小时按经过时间计算，每天和每周保持选定时区的钟面时间。本地时区遇到夏令时空缺会跳过该次，重复时段使用 `foldPolicy` 选择较早或较晚的一次。
- 计划 ID 限 1 至 128 个 ASCII 字母、数字、下划线、连字符或点。登记、计算和替换时同时传入 ID、标签，按需传入通知、会话、代理配置名和输入。计划定义在同一个运行时的整个存活期内占用名额，包括已替换或注销的历史定义。请按实际替换频率设置 `uMaxSchedules`。
- `ScheduleInfo` 和 `ScheduleClaim` 保存从运行时借来的文本，首次读到有效记录时会持有该运行时，关闭它们才会归还引用。查找失败时旧记录仍可读。每次领取都先检查 `ok` 和 `claimed`，再访问本次任务。并发占满时，队列策略会保留一个待领取的时间点，跳过策略会把游标推到未来。
- `ToolOutput` 分别保存文本和图像。重设一项保留另一项，`reset()` 同时清除两项。MIME 最多保存 31 字节，过长时可能截断 UTF-8 字符，此时用 `imageMimeBytes()`。取出的文本和字节在关闭记录后仍可用。
- `FileScope` 支持跨线程持有。其他新增对象在创建线程操作。传入目录时用标准库的 `FileRoot`。制品存储和进程输出各自在创建期间取得自己的目录引用。若指定标准输出或标准错误的显式路径，上游直接使用该路径创建新文件，路径不受传入目录约束，也不属于自动清理范围。
- `ProcessOptions.inlineBytes` 取值 256 到 1048576，每条流预留其三分之一。超过这一阈值后需要存储目录，或提前指定输出路径。两条流共用 `maxBytes`。即使超出额度或保存失败，`write` 也可能继续接收数据。用 `finish()` 结束写入，检查快照的 `complete`、`outputError` 和 `systemCode`。
- 快照独立于写入对象。传 `true` 时文本是预览，可能含省略提示。传 `false` 时两个文本属性都为 `null`。自动文件的 `stdoutPath` 是逻辑路径，读取文件用 `stdoutNativePath`。清理按目录中各次写入的总量和年龄限制执行，活动记录按预留上限计，无法降至目标时返回假。
- 选择 `Agent.open` 时使用 `AgentConfig`，选择 `Agent.openWithRuntime` 时提供运行时、定义和 `AgentOptions`。均可在工作目录参数之前传入取消令牌。自定义审批、事件、权限、模型和扩展回调暂未开放。本组例程不连接模型服务。
- 代理会保留会话引用，调用者的变量离开作用域后仍可查询代理。若提前显式关闭会话，代理的后续普通调用会失败，此时仍要关闭代理。运行时、定义和制品存储由原生库保留，选传的模型客户端也会获得独立引用。
- 会话为空且启用 `injectSystemPrompt` 时，创建代理会向会话添加一条系统消息。默认关闭。工作目录必须存在，目录别名仅允许 1 至 48 个小写字母、数字或连字符。
- 工具目录按世代保留。读取 `ToolInfo` 会保留对应的目录，失败保留原行。更改代理的并发策略不修改此前取得的记录。调用 `adoptRuntimeToolCatalog` 会用运行时目录替换代理当前的本地目录。
