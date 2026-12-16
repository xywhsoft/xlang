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

## 使用约定

- `RuntimeConfig` 对应上游的十个字段。配置中的零上限按库默认值解释。登记计划任务时需要非空标签，传入计划 ID 时还须设置非零世代号。四段文本只在调用期间借用，原生库保存自己的副本。登记任务不会自动运行命令或启动调度服务。
- `WorkError` 保存最近一次接收它的调用结果。先检查可空对象、布尔值、`created` 或 `result`，再读取诊断。需要底层模型错误时用 `copyModelError` 写入一个已打开的 `xllm.ModelError`。
- `Runtime`、目录和可写记录在创建线程使用。只读的任务和事件快照可以供多线程读取。各线程使用自己的 `TaskInfo` 和 `RuntimeEvent`。成功读取一行会让该行持有对应快照，查找失败保留旧行。用完逐个 `close()`。
- `waitTasks` 的数量传 -1 使用整个 ID 数组，非负值选取前缀。截止时间采用`xrtTimer()` 同一单调时钟上的绝对微秒值。可在诊断参数前传入 `CancellationToken`。等待被取消后，任务本身仍可继续。
- 任务历史最多保留 16 条，运行时事件使用独立的全局游标。事件页大小传 0 时默认取 256 条，最大 1024 条。若观察到 `historyLost`，通过新的任务快照重新同步状态。
- 结果和事件正文可能从 UTF-8 字符中间截断，用 `bytes` 读取。输出窗口按标准输出、标准错误、结果的顺序共用预算。检查各自的 `Dropped`、`Start`、`Next` 和实际长度，`complete` 表示任务已进入终态。
- 已接入运行时、计划任务、任务和事件快照、只读目录计数及关联诊断。计划接口由调用者轮询。代理执行、工具注册、制品读写等入口仍待接入。
- 计划的起始时间、到期时间和下次唤醒时间使用 Unix 纪元微秒。分钟、小时按经过时间计算，每天和每周保持选定时区的钟面时间。本地时区遇到夏令时空缺会跳过该次，重复时段使用 `foldPolicy` 选择较早或较晚的一次。
- 计划 ID 限 1 至 128 个 ASCII 字母、数字、下划线、连字符或点。登记、计算和替换时同时传入 ID、标签，按需传入通知、会话、代理配置名和输入。计划定义在同一个运行时的整个存活期内占用名额，包括已替换或注销的历史定义。请按实际替换频率设置 `uMaxSchedules`。
- `ScheduleInfo` 和 `ScheduleClaim` 保存从运行时借来的文本，首次读到有效记录时会持有该运行时，关闭它们才会归还引用。查找失败时旧记录仍可读。每次领取都先检查 `ok` 和 `claimed`，再访问本次任务。并发占满时，队列策略会保留一个待领取的时间点，跳过策略会把游标推到未来。
