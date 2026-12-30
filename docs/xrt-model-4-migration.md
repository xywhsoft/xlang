# 模型、会话和智能体升级到 4.0

这三个包一起升级。修改项目的依赖清单后，重新构建引用它们的动态模块和独立程序。保留原 SDK 的完整副本，分别在两个目录运行旧程序和迁移后的程序。

| 导入名 | 原版本及 ABI | 新版本及 ABI | 主要职责 |
| --- | --- | --- | --- |
| [xllm](../lib/bindings/xllm/README.md) | 3.2.0 / 2 | 4.0.0 / 4 | 客户端、请求、响应和模型事件 |
| [xllm-session](../lib/bindings/xllm-session/README.md) | 3.0.0-dev / 3 | 4.0.0 / 7 | 历史、预算、压缩、分支与持久化 |
| [xwork](../lib/bindings/xwork/README.md) | 3.12.0 / 11 | 4.0.0 / 25 | 工具执行、调度、技能和恢复 |

从 4.0 早期预览版迁移时也要更新依赖。XLLM 包 ABI 从 3 升到 4，新增响应状态、最后进度和工具参数错误码。XLLM-Session 自身 ABI 仍是 7，依赖改为 XLLM ABI 4。XWORK 从 ABI 24 升到 25，运行结果新增草稿替换次数。请重新生成全部三包及其静态链接产物，避免旧程序按原位置读取字段。

使用[中断诊断](../lib/bindings/xllm/examples/stream_receipt.xl)区分收到响应头和完成生成。需要重新生成时，可参考[替换中断草稿](../lib/bindings/xwork/examples/recover_draft.xl)显式设置独立上限。纠正工具参数需要单独开启。

在 XRT `ca51cb40` 对应的版本中，流式请求已经收到模型数据时，查看 `issue.diagnosticModelDataDelivered`。若 `issue.code` 为 `XLLM_ERROR_INCOMPLETE_RESPONSE`，可以按业务规则保留或替换草稿。`XLLM_ERROR_UPSTREAM` 需检查服务商返回的原因，`XLLM_ERROR_PARSE` 表示解析失败，主动取消则应检查 `XLLM_RESULT_CANCELLED`。参考[离线回放](../lib/bindings/xllm/examples/classify_stream_failure.xl)。同一次请求不会自动重放已经传递的草稿。升级时请一起重建 XLLM、XLLM-Session 和 XWORK，避免混用依赖头文件不同的原生包。

## 从 937 版迁移到 938 版

4.0.0 的包版本号和上表的 ABI 编号不足以区分这两批预览包。以下接口需要 XRT `6c39a9ab` 对应的[938 版](xrt-extension-integration.md#当前候选进度)。请同时更新三个包的语言源码、头文件和原生库，并重建使用它们的程序。

### 为下一次请求预留摘要空间

[离线范例](../examples/extlibs/session_budget.xl)把 8,000 个令牌的上下文窗口分成三部分。输出占 1,000，安全余量占 500，输入预算还剩 6,500。程序对同一段四条消息的历史分别准备两种压缩计划，读完结果就调用 `abort` 恢复会话，然后关闭计划。

- `prepareCompaction` 生成的普通计划没有保留量估算。`retainedTokens` 返回 `UINT64_MAX` 时，先处理这个特殊值，再做预算计算。
- `preparePrefixCompaction(true, uint64(2048), issue)` 中的 2,048 限制用于生成摘要的历史输入。返回的 `retainedTokens` 估算下一次请求在加入新摘要前要保留的内容，包括保留的历史、工具和固定消息。自定义计划或缩短保留尾部时也可能没有估算值。
- 拿到估算后，先判断保留量是否超过 `budget.inputBudgetTokens`。在没有超出的情况下，二者的差才是可用于摘要和其他新增内容的估算空间。实际用量以模型返回的统计为准。

### 处理流式草稿和重新生成

收到模型数据后，可用 [`diagnosticOpenDraft`](../lib/bindings/xllm/test/stream_failure_contract.xl) 判断草稿是否未完成。是否允许重新生成由应用决定。[按生成步骤控制重试](../lib/bindings/xwork/examples/step_recovery.xl)用 `enableStepRecovery` 单独限制每一步的重试次数。提交工具结果后，下一步获得新的额度。用 `enableDraftRecovery` 时，整次运行共用额度。

请求上传完毕、响应头尚未到达时断开，服务端可能已开始生成。只有接受再次计费的风险时才调用 [`allowHeaderEofRecovery`](../lib/bindings/xwork/test/recovery_consent.xl) 授权这类重试。

## 先迁移系统提示

旧代码曾在 `Request` 上先添加系统消息，再请求会话填充其余消息。4.0 要求传给 `buildRequest` 和 `buildRequestView` 的请求还没有任何消息。已有消息时，这两个方法返回 `false`，错误码为 `XLLM_ERROR_INVALID_ARGUMENT`。

把提示放到会话里。下方摘自[三个包的联合测试](../test/eco/agents.xl)，`session` 是已创建的会话，`error` 是模型错误对象。

```xl
assert session.setSystemPrompt("请翻译", error)
assert session.addText(session.beginTurn(), model.XLLM_ROLE_USER, "今天")
auto request = model.Request.open()
assert session.buildRequestView(request, error)
assert request.messageCount == 2
assert (request.messageContentAt(c_size(0)) ?? "") == "请翻译"
assert (request.messageContentAt(c_size(1)) ?? "") == "今天"
request.close()
```

`buildRequestView` 借用历史。用完后先关闭请求，再修改或关闭会话。若需要在会话变化后继续使用同一份消息，请用 [`buildRequest` 复制消息](../lib/bindings/xllm-session/examples/copy_or_borrow.xl)。

## 从一次回答迁移到工具循环

1. 将旧的 `Session.openBound`、`bindClient` 或 `Session.send` 调用拆开。用 `Session.open` 建立会话，另行创建客户端。在[一次离线问答](../lib/bindings/xllm-session/examples/bind_request.xl)中，先记录用户消息，调用 `beginModelCall`，再构建请求。用客户端的 `requestConditions` 计算调用条件，交给会话的 `bindRequest`。最后由 `Client.complete` 发出请求。
2. 收到回答后，先释放借用请求，再用 `addAssistantResponse` 写回原轮次。调用失败时先保存错误信息，再调用 [`abortModelCall`](../lib/bindings/xllm-session/examples/abort_call.xl)。用户消息仍保留在会话里。
3. 过去用 `openForTest` 或 `setTestCall` 注入的离线应答，现在可以在 [`ClientConfig.openExchange`](../lib/bindings/xllm/examples/offline_exchange.xl) 里根据请求正文返回固定响应。请求、响应和错误对象仅在回调内有效。
4. 原来由 `runWithTools` 驱动的调用，可参考[逐轮执行工具](../lib/bindings/xllm-session/examples/offline_tools.xl)和[达到轮次上限后继续](../lib/bindings/xllm-session/examples/round_limit.xl)。按工具调用 ID 写回结果，避免把并发返回顺序当作调用顺序。
5. 使用 XWORK 内置工具时，[绑定执行器](../lib/bindings/xwork/examples/executor_session.xl)，用 `copyTools` 填充请求。先检查 `execute` 的返回值，再检查 `success` 判断工具操作是否成功。最后解绑或关闭执行器。

## 选择回调与恢复方式

| 需求 | 4.0 中的做法 |
| --- | --- |
| 观察会话变化 | 用 [会话事件](../lib/bindings/xllm-session/examples/observe_entries.xl) 观察记录写入。会话分支可继承已安装的处理器，参见[分支回调](../lib/bindings/xllm-session/examples/fork_hooks.xl)。 |
| 观察模型输出 | 将事件处理器交给模型客户端，参见[观察工具循环](../lib/bindings/xllm-session/examples/watch_rounds.xl)。 |
| 处理上下文溢出 | 检查会话预算，按[压缩与恢复](../lib/bindings/xllm-session/examples/overflow_recovery.xl)处理失败和重试。 |
| 按请求选择模型参数 | 用 [模型路由](../lib/bindings/xwork/examples/agent_model.xl) 设置本次调用的上限。 |
| 重新获取同一操作的结果 | 仅当服务端支持幂等键时启用 [`enableReconnect`](../lib/bindings/xwork/examples/reconnect_model.xl)。不同操作使用不同的键。重连同一次操作时，保留原键、调用方身份和正文。 |

## 在本地验证

在仓库根目录打开 PowerShell。把 `$xl` 指向配套的 Windows x64 试用包中的 `xl.exe`。使用安装版时应清除当前进程中的包路径覆盖设置，下面的命令会在结束时恢复它们。

```powershell
$packages = $env:XLANG_PACKAGE_PATH
$sdk = $env:XLANG_SDK_ROOT
try {
    $env:XLANG_PACKAGE_PATH = $null
    $env:XLANG_SDK_ROOT = $null
    & $xl run test/eco/agents.xl
    if ($LASTEXITCODE -ne 0) { throw "agents.xl failed" }
} finally {
    $env:XLANG_PACKAGE_PATH = $packages
    $env:XLANG_SDK_ROOT = $sdk
}
```

通过时输出 `AGENTS_OK`。这个测试检查消息顺序和只读工具的资源声明，不执行文件读取，也不需要模型账户。
