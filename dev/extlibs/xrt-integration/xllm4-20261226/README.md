# XLLM 和 XLLM-Session 4.0 源码预览

这份补丁可在新目录还原两个 4.0 绑定、69 个会话范例和 55 个模型范例。两个包需要配套使用。XWORK 的迁移仍在进行中，现有 25 包和运行目录继续沿用原版本。

## 还原源码

需要本机有 xlang 的 `957e5d961` 和 XRT 的 `e8ce7fdc` 两个 Git 提交。脚本只从本地提交中取文件，核对补丁及两包的四份上游头文件，不会切换当前工作树。下面的 PowerShell 命令从 xlang 根目录执行。

```powershell
$tools = "dev/extlibs/xrt-integration/xllm4-20261226"
$work = Join-Path $env:TEMP ("xlang-model-" + [guid]::NewGuid())
$preview = Join-Path $work "preview"
python -B "$tools/prepare.py" --xrt D:/git/xrt --out $preview
```

在生成的 `lib/bindings/xllm-session/README.md` 里按主题查找范例及预期输出。`offline_tools.xl` 演示工具调用，`offline_retry.xl` 示范超时后重试，`tool_pause.xl` 保留待执行调用并允许稍后继续。涉及 HTTP 的例子只访问本机。

## 验证

将 `$xl` 指向配套 Windows x64 命令行工具。源码模式使用不含同名原生包的匹配工具链。原生模式使用解压后的 4.0 联合试用包。各次验证写入独立目录。

```powershell
$xl = "D:/tools/xlang-model-4-win-x64/xl.exe"
python -B "$tools/check.py" --preview $preview --xl $xl --out "$work/native" --mode native --smoke
python -B "$tools/check.py" --preview $preview --xl $xl --out "$work/static" --mode static
python -B "$tools/check.py" --preview $preview --xl $xl --out "$work/dynamic" --mode dynamic
```

将 `--mode native` 改成 `--mode source` 可检查源码包。去掉 `--smoke` 可复验全部范例、XLLM 的测试、两个包各自的 C 对照，以及 72 个会话测试。原生模式还检查接口不匹配时能否明确拒绝加载。检查脚本会先核对两包的测试、对照和范例清单。原生模式还会核对包清单、适配层、头文件、范例与提供原生入口的库。请使用配套的联合试用包。可运行 `python -B "$tools/test_inventory.py"` 单独检查清单校验逻辑。会话和模型的性能检查见下文。

还原目录保留 `examples/learn/stdlib/21-tls/tls_lesson_identity.xl`。运行 `trust_loopback.xl` 时沿用这份本机测试身份，验证 HTTPS 调用和主机名不匹配时的拒绝行为。

## 模型请求与性能对照

[请求正文对照](wire.patch) 将 4.0 默认配置的请求与固定 JSON 和独立 C 调用分别比较。测试使用本地模型名 `local` 和消息 `hello`。默认配置下的正文有 151 个 ASCII 字符，包含 65536 的输出上限和流式用量设置。显式指定上限 2048 的四种协议仍单独检查。

加上 `--model` 可依次运行 118 个模型场景，包括正文、传输引擎、信任设置、异步调用和客户端销毁。每个场景交替执行一对手写 C 和 xlang 进程，各测首次调用和之后 8 次调用。这组短测用于确认功能和定位额外分配。详细计时请使用还原目录中的 `tools/check_xllm_bench.py` 设置分组、配对次数和重复次数。

```powershell
python -B "$tools/check.py" --preview $preview --xl $xl --out "$work/model-static" --mode static --model
python -B "$tools/check.py" --preview $preview --xl $xl --out "$work/model-dynamic" --mode dynamic --model
```

`body` 读取生成的正文长度，`bodyAlias` 同时读取原值和一个别名。两者都通过 `cstring.take` 接管正文。引用计数对象需要一次 XRT 分配，别名复用该对象。手写 C 直接调用 `xllmFree`，因此这两项仍有额外成本。

## 核对 Linux 源码运行记录

用 `audit_guest.py` 读取已有的 Linux 客体目录。应提供与运行时一致的源码目录。示例中的历史批次使用加入创建线程检查之前的双包源码，可在原试用材料的 `inventory498/exact` 下找到。目录包含 `pinned.json`、`inputs/` 和 `vm.log`。检查器核对输入文件摘要、还原源码、执行顺序、预期输出、独立程序编译输入和虚拟机退出状态。它不重新运行程序，也不验证原生链接模式。指定多个目录时，各批程序不能重复。加上 `--complete` 时，要求两包的 233 个源码程序全部通过。

```powershell
python -B "$tools/test_guest.py"
python -B "$tools/audit_guest.py" --preview $preview "$guestRoot/pass25e-403"
```

## 分叉会话与模型客户端

[会话与回调测试](hooks.patch) 覆盖旧版的客户端绑定、请求回调和事件回调。4.0 的会话保存历史和策略。先用会话构建请求，再显式交给模型客户端执行。关闭客户端后，分叉会话仍然可以读写。客户端回调和单次请求回调的生效范围由提交请求的对象决定。会话事件回调则随分叉继承，父会话在回调中清除自己的处理器，不会清除分叉会话的处理器。

## 模型回调的线程归属

[创建线程检查](creator.patch) 同时用于两包和 XWORK 联合还原。通过 `openExchange` 安装的回调只允许在创建客户端的线程进入。其他线程通过原生接口发起请求时会收到 `XLLM_ERROR_HOOK`。拒绝后创建线程仍可使用客户端。需要在其他线程执行模型调用时，在对应线程建立自己的客户端。

## 离线交换与工具往返

[交换回调和 C 对照](exchange.patch) 使用 `ClientConfig.openExchange` 按客户端注入本地模型行为。请求、输出和错误只在回调期间有效。输出只接受一次有效回复。遇到 HTTP 限流时提交状态码 429 和错误正文，传输超时则调用 `failure.report` 并返回 `false`。

先运行 `examples/offline_retry.xl`，观察替换客户端后原问题仍在。再看 `test/test_rounds.xl` 如何检查模型选择、工具调用编号、执行次数与第二轮用量。对应的 `test/model_peer.c` 直接调用 XRT，独立检查工具乱序完成和重复提交、失败的压缩策略以及分叉后超时回滚。完整模式会编译并运行这份对照。

## 工具调用的轮数限制

[限轮范例与回归测试](rounds.patch) 使用调用方维护的循环。先运行 `examples/round_limit.xl`。将首次调用的轮数上限从 1 改成 2，比较两次执行中工具的累计调用次数。达到上限时，已经收到的工具结果保存在会话内。尚未执行的工具可以单独保存并恢复，见 `test/run_resume.xl`。

4.0 将取消令牌和事件处理器交给模型请求与客户端。旧的会话渲染回调已移除。只改写本次发送的内容时，构造独立请求或使用请求回调。需要持久变更系统提示词时，使用 `setSystemPrompt`。测试分别检查请求副本、拒绝改写后的原始历史、工具配对边界和实际发给回环服务的内容。

## 模型调用和会话压缩

[调用与策略测试](dispatch.patch) 演示两个客户端分别处理分叉历史、单次请求和借用视图。借用历史时，先关闭请求，再调用 `addAssistantResponse` 保存回答。超时后用 `abortModelCall` 退出本次调用，已保存的问题仍在历史中。日志恢复会保留收窄后的预算，调用者可以重新选择客户端。

先运行 `examples/compact_gain.xl`。这个范例用本地回调生成固定摘要，不需要模型服务。第一次保留短对话，第二次压缩长对话，观察输出中的摘要代数和最近回答。将第二次调用的 32 改成 0，可以看到两次都没有节省空间。

`test/driver_compact.xl` 用本机服务返回一次主回答和两份摘要。第一份摘要未通过质量检查，调用者中止压缩后重试。第二份摘要用于两段长度不同的历史。短历史会收到 `compaction_no_gain`，长历史会提交摘要并记录本次生成用量。两段历史都保留主回答。策略测试另行检查五个回调的顺序、临时视图失效、前一份摘要的传递和失败后的重试。

## 会话核心操作与持久化

[会话对照程序](session-core.patch) 覆盖 102 个内存与调用场景，以及 6 个文件场景。每项从同一独立程序分别运行手写 C 和 xlang，测量首次调用和后续 8 次。`--session-core` 与 `--model` 分开运行。省略这两个选项时，静态或动态模式仍执行下面的 7 项附件对照。

```powershell
python -B "$tools/check.py" --preview $preview --xl $xl --out "$work/session-static" --mode static --session-core
python -B "$tools/check.py" --preview $preview --xl $xl --out "$work/session-dynamic" --mode dynamic --session-core
```

- `copyNamed` 比较 C 借用配置和 xlang 持有配置的成本。需要两端都保留独立文本时看 `copyOwned`。`copyStyle` 两端都复制并替换摘要风格。
- `viewRepeat`、`viewTwo` 都向非空请求再次写入，验证原消息保留且错误码为参数无效。要同时读取两个会话，使用两个独立请求，见 `twoViewCount`。
- `viewReject` 和 `snapReject` 显式标记已上报的用量，分别验证当前历史超限和快照无法生成请求时的错误码。
- `compactPrefix` 检查前缀压缩计划。`compactTruncate` 在分叉历史中截断至第 2 条，原会话保留 4 条消息。

4.0 预览仅登记已经迁移且通过验证的场景。旧驱动、回调和工具循环等对照不计入这 108 项。原版本仍可在固定的 xlang 提交中查阅。

## 压缩策略的五个回调

[策略对照](strategy.patch) 单独运行 12 个场景。计划、序列化、构造提示词、评估和提交通知由同一会话配置。摘要由调用方提供。这里用固定文本和手动上报的用量，避免引入模型服务的延迟。

```powershell
python -B "$preview/tools/check_xllm_bench.py" --xl $xl --out "$work/ops-static" --workload xllm-session-strategy --linkage static --pairs 5 --warm 64
python -B "$preview/tools/check_xllm_bench.py" --xl $xl --out "$work/ops-dynamic" --workload xllm-session-strategy --linkage dynamic --pairs 5 --warm 64
```

- `opsInstall`、`opsAll` 分别安装并清除一个和五个回调。`opsReplace` 交替替换两种配置。
- `opsForkReset` 在分叉上清除回调。计时结束后在原会话提交，确认原观察器仍收到一次通知。
- `opsPlan`、`opsSerialize`、`opsPrompt` 和 `opsReject` 分别检查切分位置、内置序列化、提示词和拒绝计划。
- `opsCommit` 与 `opsPipeline` 在分叉上提交并核对父会话的摘要代数。后者还检查通知中的 30 个输入和 5 个输出 token。实际回调顺序和视图失效规则见 `test/strategy_flow.xl`。

## 会话事件

[事件对照](events.patch) 分别测量注册、移除、替换和实际调用回调的成本。删除处理器后，`hookDetached` 仍执行与 `hookEvent` 相同的开始回合、添加消息和清空会话操作。`hookStats` 还在回调期间读取事件携带的统计快照。

```powershell
python -B "$preview/tools/check_xllm_bench.py" --xl $xl --out "$work/events-static" --workload xllm-session-events --linkage static --pairs 5 --warm 64
python -B "$preview/tools/check_xllm_bench.py" --xl $xl --out "$work/events-dynamic" --workload xllm-session-events --linkage dynamic --pairs 5 --warm 64
```

`hookTruncate` 先写入两条消息，再截断到第一条的实际序号，检查保留的序号、条数和截断通知。传入零会清空整个会话，清空通知单独见 `hookClear`。`hookBusy` 在模型调用期间尝试移除处理器。中止调用后写入一条消息，确认此前的处理器仍然有效。`hookBranch` 在分叉上写入，`hookFork` 只观察分叉创建。两者都检查原会话仍保留一条消息。

## 单附件的开销

`bench` 中的 xlang 和手写 C 在同一个独立程序中运行。每项交替执行 7 对进程，每个进程先执行 1 次，再执行 10,000 次。写入组包含回退到同一条历史边界的开销。

| 组 | 检查内容 |
|---|---|
| `hasResult`、`assetBytes` | 判断元数据是否存在，读取第一个附件的字节数 |
| `reportedUsage` | 记录明确提供的输入与输出计数 |
| `appendPrepared` | 写入已准备好的附件 |
| `appendReuse` | 清空并重新填写之前分配的容器 |
| `appendFresh` | 每次新建、填写和关闭一个容器 |
| `appendSingle` | 用 `addReferenceAsset` 直接提交一份附件 |

C 对照在栈上构造一份附件。xlang 直接提交也只在本次调用中借用栈空间，写入会话时复制元数据。这里计量 XRT 的分配和重分配次数。上游内部通过普通 `malloc` 分配的内存没有计入。即使两种语言的分配次数相同，也应单独比较耗时。
