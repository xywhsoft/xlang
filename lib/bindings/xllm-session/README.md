# XLLM-Session 4.0 范例

从准备好的源码目录使用 `import "xllm-session" as s`，搭配 [XLLM 4.0](../xllm/README.md)。示例命令假设 `xl.exe` 位于当前目录，已将两个源码包所在的 `lib/bindings` 设置为 `XLANG_PACKAGE_PATH`。

## 从一次问答开始

```powershell
.\xl.exe run lib/bindings/xllm-session/examples/bind_request.xl
.\xl.exe build lib/bindings/xllm-session/examples/bind_request.xl -o answer.exe
.\answer.exe
```

两种方式都应输出 `2 welcome`。打开 [bind_request.xl](examples/bind_request.xl)，把回调正文中的 `welcome` 改成 `你好`。重新运行第一条命令，观察第二条会话记录的变化。

一次问答由三个对象配合完成。`Session` 保存消息和预算，`Request` 在调用期间借用这段历史，`Client` 负责执行请求。客户端先计算条件，会话再根据条件设置本次输出上限。修改会话前先关闭请求。调用失败时用 `abortModelCall` 结束本次尝试，已写入的提问仍会保留。

## 复用会话配置

[用同一份配置创建两个会话](examples/reuse_config.xl)先把输出上限改为 4096，再调用 `config.reset()` 恢复上游默认值。读回两个会话的设置，依次得到 `general 4096` 和 `default 131072`。其中 `default` 是范例用来表示未指定摘要样式的文字。

`SessionConfig.reset()` 释放配置中复制的样式，并重置所有预算、窗口和日志选项。它会同时影响指向这份配置的其他变量，已经创建的会话保留各自的设置。只想去掉样式时用 `clearSummaryStyle()`。配置用完后仍需调用 `close()`。

## 记录状态名称

查看状态时可以直接调用 `Session.stateName(item.state)`。日志收集器若已持有可复用的 `Buffer`，可以像 [state_buffer.xl](examples/state_buffer.xl) 那样调用 `Session.stateNameInto(item.state, output)`。

返回值是名称需要的字节数。先用 `resize` 设置可写长度，单独预留容量无效。长度不足时原内容保持不变，按返回值扩容后再试。成功时只改写前面对应的字节，不追加零字节，也不改变缓冲区长度。未知状态写入 `unknown`。范例先写入 `model_in_flight`，再写入较短的 `idle`，展示如何避免输出旧数据。最后为了打印才把字节转成字符串。

## 让模型调用本地工具

运行 [offline_tools.xl](examples/offline_tools.xl)。第一轮返回工具名和调用编号，程序找到对应的工具、执行它并写入结果。第二轮读取结果，输出最终回答。工具能运行哪些操作、何时暂停、是否允许重试，都由调用方决定。运行 [tool_pause.xl](examples/tool_pause.xl) 可在执行前暂停，核对待处理项后继续。

```powershell
.\xl.exe run lib/bindings/xllm-session/examples/offline_tools.xl
.\xl.exe run lib/bindings/xllm-session/examples/tool_pause.xl
.\xl.exe run lib/bindings/xllm-session/examples/watch_rounds.xl
```

最后两个例子在本机回环地址上启动临时服务。它们和下面的本机请求范例都需要系统允许程序监听本机端口。

运行 [round_limit.xl](examples/round_limit.xl) 时，第一次调用 `advance` 只允许模型回答一轮。工具结果已写入，历史共有 3 条。第二次从已有结果继续，模型给出最终回答，历史增加到 4 条。这个例子只处理一个无参数的 `count` 工具，借助本机回环服务检查两次请求，不需要外部模型。

## 会话基础

表中用 ` / ` 分隔多行输出。

| 范例 | 观察内容 | 顺序输出 |
|---|---|---|
| [first_turn.xl](examples/first_turn.xl) | 写入一轮对话 | `1 2 2` |
| [reference_entry.xl](examples/reference_entry.xl) | 标记引用来源 | `2 true / true` |
| [file_notes.xl](examples/file_notes.xl) | 记录读写文件 | `1 1 / notes.txt` |
| [observe_entries.xl](examples/observe_entries.xl) | 观察条目写入并撤销回调 | `记录 1 1 / 记录 1 2 / 总数 3` |
| [bind_request.xl](examples/bind_request.xl) | 绑定请求条件并写回离线回答 | `2 welcome` |
| [abort_call.xl](examples/abort_call.xl) | 撤销一次模型调用 | `model_in_flight / user_appended 1` |
| [borrow_messages.xl](examples/borrow_messages.xl) | 给会话设置系统提示 | `2 今天` |
| [copy_or_borrow.xl](examples/copy_or_borrow.xl) | 比较借用与复制 | `今天 今天` |
| [finish_borrow.xl](examples/finish_borrow.xl) | 用快照结束借用 | `0 1 今天` |
| [branch_turn.xl](examples/branch_turn.xl) | 从一段历史创建两条分支 | `left right / 2` |
| [freeze_turn.xl](examples/freeze_turn.xl) | 读取冻结的历史 | `1 2` |
| [retain_snapshot.xl](examples/retain_snapshot.xl) | 保留快照引用 | `guide.txt` |
| [plan_summary.xl](examples/plan_summary.xl) | 选择待压缩范围 | `2 4 / true false` |
| [compact_decision.xl](examples/compact_decision.xl) | 验证溢出时仍可自动重试 | `4 true / 4` |
| [compact_cut.xl](examples/compact_cut.xl) | 自定义压缩截止点 | `2 4 / true` |
| [prefix_history.xl](examples/prefix_history.xl) | 保留原始角色和最近一轮 | `2 3 / old request old reply` |
| [abort_summary.xl](examples/abort_summary.xl) | 撤销压缩 | `true / true 4` |
| [commit_summary.xl](examples/commit_summary.xl) | 写入本地摘要 | `1 2 4` |
| [pending_result.xl](examples/pending_result.xl) | 向待处理的工具调用填入结果 | `sum t1 / 0` |
| [save_reload.xl](examples/save_reload.xl) | 保存并恢复一轮对话 | `hello` |
| [reference_asset.xl](examples/reference_asset.xl) | 读取会话保存的附件元数据 | `笔记.txt 5 / true` |
| [task_delivery.xl](examples/task_delivery.xl) | 区分任务发出与结果交付 | `42 true / 42 false` |

### 模型配置与用量

| 范例 | 观察内容 | 顺序输出 |
|---|---|---|
| [safety_budget.xl](examples/safety_budget.xl) | 计算安全余量 | `8000 / 9000 / 32000` |
| [output_budget.xl](examples/output_budget.xl) | 限制本轮输出 | `8192` |
| [state_names.xl](examples/state_names.xl) | 识别正在调用模型的会话 | `user_appended / model_in_flight` |
| [effective_budget.xl](examples/effective_budget.xl) | 计算输入预算 | `204800 131072 / 32768 8000 164032` |
| [window_modes.xl](examples/window_modes.xl) | 区分共享窗口和独立输入上限 | `100000 / 107000` |
| [change_model.xl](examples/change_model.xl) | 更换模型并保留历史 | `1 164032 / 1 904464` |
| [profile_override.xl](examples/profile_override.xl) | 调整模型配置 | `200000 general` |
| [prompt_history.xl](examples/prompt_history.xl) | 更新系统提示 | `2 short / 1 detailed` |
| [usage_feedback.xl](examples/usage_feedback.xl) | 标记服务端实际报告的计数 | `128 32` |
| [replace_request.xl](examples/replace_request.xl) | 保留原请求，再用快照替换 | `1 first / 1 next` |

### 保存与恢复

| 范例 | 观察内容 | 顺序输出 |
|---|---|---|
| [snapshot_reader.xl](examples/snapshot_reader.xl) | 在线程间读取快照 | `1 1` |
| [snapshot_pending.xl](examples/snapshot_pending.xl) | 在快照中查找未完成的工具调用 | `pending 1 0 / id-1 pixel` |
| [snapshot_budget.xl](examples/snapshot_budget.xl) | 查看快照预算和摘要状态 | `204800 164032 / summary false 0` |
| [journal_resume.xl](examples/journal_resume.xl) | 从日志继续 | `1 true / 2` |
| [defer_checkpoint.xl](examples/defer_checkpoint.xl) | 推迟检查点并保留日志 | `keep journal / restored 2` |
| [checkpoint_tail.xl](examples/checkpoint_tail.xl) | 合并检查点后的增量记录 | `1 2` |
| [journal_stop.xl](examples/journal_stop.xl) | 检查持久化失败后的内存和日志 | `persistence error false / memory 2 / journal 1` |
| [restore_bytes.xl](examples/restore_bytes.xl) | 从字节恢复历史 | `1 true` |
| [restore_limits.xl](examples/restore_limits.xl) | 限制可恢复的输入 | `true / true` |
| [restore_cancel.xl](examples/restore_cancel.xl) | 取消恢复操作 | `true / 0` |

### 摘要与溢出

当压力为 `XLLM_SESSION_PRESSURE_COMPACT` 时，对活动计划调用 `deferRetry()` 后再撤销计划，同一窗口的自动压缩请求会返回空计划。用 `issue.causeOperation == XLLM_SESSION_COMPACTION_NO_PREFIX` 识别这种结果。没有安全前缀时也可能返回同一结果。

追加普通对话不会改变 `windowGeneration`，因此不能靠多写一轮解除暂缓。截断历史会改变窗口代次。显式传入 `force = true` 或进入 `XLLM_SESSION_PRESSURE_OVERFLOW` 时可以立即再次尝试，能否生成计划仍取决于可压缩的前缀。见[窗口边界测试](test/compact_pressure.xl)。

| 范例 | 观察内容 | 顺序输出 |
|---|---|---|
| [summary_ready.xl](examples/summary_ready.xl) | 判断摘要是否可用 | `true false / true` |
| [check_summary.xl](examples/check_summary.xl) | 逐项检查摘要质量 | `true false / true true` |
| [normalize_summary.xl](examples/normalize_summary.xl) | 整理摘要格式并复查 | `false true / true true` |
| [compact_prompt.xl](examples/compact_prompt.xl) | 核对压缩提示中的历史范围 | `true true / false` |
| [compact_with_defaults.xl](examples/compact_with_defaults.xl) | 保留默认提示和最近一轮对话，给摘要追加归档要求，预览后放弃计划 | `归档到第 2 条 / 请在摘要中单列尚未解决的问题。` |
| [compact_local.xl](examples/compact_local.xl) | 记录本机模型生成摘要的用量 | `2 30 5 / true 旧问题已回答` |
| [compact_gain.xl](examples/compact_gain.xl) | 比较相同摘要提交到长短两段历史的结果 | `compaction_no_gain / 0 核对两行。 / 1 核对两行。` |
| [overflow_recovery.xl](examples/overflow_recovery.xl) | 压缩溢出的上下文后重建请求 | `compacted false / generation 1 entries 4` |

### 客户端与工具

| 范例 | 观察内容 | 顺序输出 |
|---|---|---|
| [no_driver.xl](examples/no_driver.xl) | 不配置模型服务也能记录问题 | `false / true 1 / 你好` |
| [bind_client.xl](examples/bind_client.xl) | 保存请求条件后关闭客户端 | `false / true` |
| [forward_driver.xl](examples/forward_driver.xl) | 在不同会话间复用客户端 | `true 1 / true 0` |
| [offline_reply.xl](examples/offline_reply.xl) | 用回调模拟一次请求 | `你好 5 / 2` |
| [offline_retry.xl](examples/offline_retry.xl) | 超时后保留原问题并重试 | `true 模拟超时 1 / 你好 1` |
| [offline_forward.xl](examples/offline_forward.xl) | 复用客户端并隔离历史 | `0 / 2 打个招呼` |
| [offline_tools.xl](examples/offline_tools.xl) | 离线完成两轮工具调用 | `2 1 工具返回 count = 1` |
| [dispatch_local.xl](examples/dispatch_local.xl) | 发出独立请求 | `welcome 0` |
| [complete_local.xl](examples/complete_local.xl) | 读取回答并保留原历史 | `welcome 1` |
| [send_local.xl](examples/send_local.xl) | 将回答写入历史 | `welcome 2 / welcome` |
| [tool_list_error.xl](examples/tool_list_error.xl) | 在发出请求前检查工具列表 | `false 0 1 / 1 1` |
| [tool_policy.xl](examples/tool_policy.xl) | 在调用前检查期限 | `0 true / 0 1` |
| [tool_rounds.xl](examples/tool_rounds.xl) | 用本机服务完成两轮调用 | `2 1 done / 4` |
| [tool_pause.xl](examples/tool_pause.xl) | 暂停并继续执行工具 | `1 count 1 / true 0 1 / 1 done 4` |
| [round_limit.xl](examples/round_limit.xl) | 分两次请求模型，工具只执行一次 | `1 1 false 3 / 1 0 done 4` |
| [watch_rounds.xl](examples/watch_rounds.xl) | 观察流式工具事件 | `count done 2` |
| [render_message.xl](examples/render_message.xl) | 只在请求副本中改写问题 | `导出前两列 / 请把表格中的第一列和第二列导出` |
| [render_tail.xl](examples/render_tail.xl) | 追加仅本轮可见的要求 | `1 2 / 用两行回答` |
| [fork_hooks.xl](examples/fork_hooks.xl) | 在分支中观察事件 | `1 / 2` |
| [single_asset.xl](examples/single_asset.xl) | 一次写入一份附件的元数据 | `笔记.txt 5` |

## 保存结果元数据

一条引用只附带一个文件时，调用 `addReferenceAsset` 即可。`single_asset.xl` 示范这种写法。文件键限 1 至 255 个 UTF-8 字节，内容摘要使用 64 位小写十六进制字符串，字节数使用 `uint64`。这里只是写入元数据，调用方负责核实文件内容。需要多个附件或额外标记时，使用 `ResultRef`。在循环外预留容量，写入成功后用 `clear` 清空并复用。

`ResultRef.open(assets=c_size(1))` 为一个附件预留位置。`addAsset` 登记键名、内容摘要和字节数，不会上传文件。写入成功后会话保留独立副本，准备对象可用 `clear` 重新填写或 `close` 关闭。通过 `hasResultRefAt` 判断记录是否有元数据，再按索引读取。调用 `setSource` 指定的起点和长度均按 UTF-8 字节计算，`linkSource` 引用有效来源的序列号。工具结果可登记任务的发出标记，后续引用记录结果交付。

## 核对边界条件

运行 `.\xl.exe run lib/bindings/xllm-session/test/single_asset_copy.xl` 检查过长文件键、无效摘要、连续写入和保存恢复。`test/ledger_usage.xl` 可用于检查用量字段缺失时会话怎样保留已有统计。`test/compact_pressure.xl` 会中断压缩，并验证原始历史仍在。

会话部分基于 XRT `e8ce7fdc`，复验清单内有 38 个会话测试。此包不包含 XWORK。请保留原有运行目录。
