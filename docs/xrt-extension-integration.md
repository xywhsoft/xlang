# XRT 扩展接入 xlang

## 2026-12-31 修复 SSE 连续等待时的崩溃

[Windows 938 第三版 SSE 修订包](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/events1363/patch3/xlang-xrt25-windows-x64-938-r3-sse1.zip) · [修订版离线手册](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/sse1364/guide2/xrt25-938-windows-sse1.html) · [双平台专项记录](../dev/release-materials/provenance/xrt-http-server-watch-20261231.json)

**使用流式响应时，请解压修订包到新目录。** 原第三版的 `send_server_events.xl` 在 Windows 上可能以 `0xC0000005` 退出。第二版也不含此修复。只替换 XHTTP-Server 会让原有的 XWS-Server 拒绝加载。修订包包含两个配套重建的包和原第三版的其余文件，无需另行覆盖旧目录。

在解压出的 `xl.exe` 所在目录执行以下命令，两次都应输出 `update 17 ready`。范例仅使用本机回环。

```powershell
.\xl.exe run .\extlibs\xhttp-server\examples\send_server_events.xl --native-linkage dynamic
.\xl.exe run .\extlibs\xhttp-server\examples\send_server_events.xl --native-linkage static
```

完整 ZIP 的 SHA-256 为 `44a45ac4ee938a02ac89d7a7d6af7b4bb9457dd05be0d1f0949dfab685886aec`。解压前可用 `Get-FileHash -Algorithm SHA256 .\xlang-xrt25-windows-x64-938-r3-sse1.zip` 核对。

**如何确认解压的是修订包**　根目录的 `README.md` 沿用原第三版，其中的 `6c39a9ab` 和第二版运行进度写于修订前。请在解压目录运行下面的命令。XHTTP-Server 和 XWS-Server 两行都应显示 `95e72a2e469ea32fba7f3e3ce340ccab6653c199`。其余 23 个包复用了原第三版文件，保留 `6c39a9ab` 的来源记录。

```powershell
foreach ($name in 'xhttp-server', 'xws-server') {
    $source = Get-Content -LiteralPath ".\extlibs\$name\upstream.json" -Raw | ConvertFrom-Json
    "$name $($source.revision)"
}
```

异步响应在第一次通知结束前重新使用了等待节点。旧通知收尾时会清掉下一次等待的 Future。XRT 现在将恢复操作排到所属工作线程，等前一次通知退出后才继续写入。已经就绪、没有注册等待节点的响应仍直接继续。

- Windows 原第三版在四组压力测试中运行 140 次，遇到 12 次访问冲突。每组遇到 3 次冲突即停止，不能用它估计日常故障率。修复后的 XHTTP-Server 在两种链接方式下分别通过 100 次独立运行和 32 次 JIT。修订包包含相同的实现头、指纹头、原生库和清单。
- 重新解压修订包后核对全部 2,022 个文件，其中 11 个有变化。25 包联合导入通过。SSE 范例、事件响应、延迟任务、流队列和 WebSocket 升级回滚共通过 56 次运行。原生连续等待回归在 select 和 IOCP 下各通过 8 次，另有 5 项原生测试通过。
- Linux x86-64 使用第三版编译器和修复后的源码。SSE 范例通过 JIT 和连续 24 次独立运行。原生回归在 select 和 epoll 下各通过 3 次。
- Windows 已复核 25 个包的 ABI，覆盖 3,353 个函数名、118 种回调和 5,376 个字段。3,078 项常量分别通过 JIT 和独立程序验证。3,297 个函数名有调用路径，4 个共享实现，9 个使用等效入口，43 个由常驻组件提供。这里核对的是映射关系，各程序是否实际调用另计。
- 938 个程序与 12 个辅助文件全部通过 `xl check`。修订版离线手册用包内编译器重新导出 16,374 项声明，核对了 938 份下载 ZIP，其中 120 份含多个文件。[ABI、示例和手册验收](../dev/release-materials/provenance/xrt-938-sse1-abi-windows-20261231.json)保存了逐包结果。
- 修订包的 [938 个程序](#2026-12-31-windows-sse-修订包全量运行)已全部通过 JIT 和独立运行。另已完成[性能对照](#2026-12-31-windows-sse-修订包的-278-组性能对照)、[模块卸载](#2026-12-31-windows-sse-修订包的链接和卸载)和[旧包迁移](#2026-12-31-windows-sse-修订包的旧包迁移)。现用 `release/` 未改动。

## 2026-12-31 Linux SSE 修订包构建输入

[构建前核对记录](../dev/release-materials/provenance/xrt-938-sse1-linux-inputs-20261231.json)固定了 xlang `c94011d5d` 和 XRT `95e72a2e`。逐一对照 Git 中的 413 个上游文件，覆盖 25 个扩展包。Linux 工具链对应 Windows 修订包的编译器源码版本。按装包规则处理换行后，938 个范例程序、12 个辅助文件和 3 个公共 SDK 头文件均与 Windows 修订包一致。

首次构建在读取 `tools/xrt_hosted/contract.h.in` 时停止。源码模式不会使用原生提供程序的生成模板，离线准备脚本漏掉了全部 5 份 `.in` 文件。补齐后，在启动编译前实际读取全部模板和 XHTTP-Server 接口清单，重新核对 11,317 份输入。这一节只记录构建前检查。Linux 的构建、全量运行和性能结果单独验收。

## 2026-12-31 Windows SSE 修订包全量运行

[全量运行记录](../dev/release-materials/provenance/xrt-trial938-windows-r3-sse1-20261231.json)对应上方的修订包和离线手册。直接解压 ZIP，核对 2,022 个文件和工具链摘要后，逐个执行 938 个程序。每个程序的 JIT 和独立运行都符合预期，输出与原第三版相同。核对了 938 份不同的独立程序映像。其中 929 个程序使用相应包的静态归档，9 个 XACME 程序使用常驻组件。

本次对照的源码版本为 `c94011d5d`。938 个程序和 12 个辅助文件均与该版本的范例一致。之后主线已更新[会话压缩决策范例](../lib/bindings/xllm-session/examples/compact_decision.xl)，其[独立验证](../dev/release-materials/provenance/xrt-session-cookie-retry-20261231.json)单独记录。Linux 的 SSE 专项不计入 Windows 全量结果。

## 2026-12-31 Windows SSE 修订包的 278 组性能对照

[交互报告](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/sse1364/measure1/measure.html) · [逐组数据及重放记录](../dev/release-materials/provenance/xrt-bench-938-windows-r3-sse1-20261231.json) · [25 包进度表](#产品与首轮工作顺序)

使用修订包内的编译器和原生库，沿用原第三版的 461 份对照输入。61 个测试程序覆盖 278 组场景，每组交替启动 7 对 xlang 和手写 C 进程，共 3,892 个进程。每个进程测一次首次调用和连续 128 次热调用。重放原始计数后，分配结果和 HTML 与测量时一致。

| XRT 分配和扩容均与 C 相同 | 组数 |
| --- | ---: |
| 热调用中位数相同 | 202/278 |
| 每对首次调用均相同 | 202/278 |
| 每对热调用均相同 | 201/278 |
| 每对首次和热调用均相同 | 201/278 |

与原第三版相比，分配中位数变化仅见于 XWS-Server 的 `dispatch` 和 `dispatch_copy`，各含静态和动态链接。动态 `dispatch` 的两端热调用中位数相同，但 7 对中有 5 对计数不同。例如第 2 对在 128 次热调用中，xlang 分配 4,488 次，C 分配 4,483 次。复制房间名的 `dispatch_copy` 在两种链接下共 14 对热调用，每对多分配 121 到 141 次。这些计数包含回环网络处理，无法单独归因于桥接。计时期间有其他验证并发运行，耗时只供参考。仍有 77 组未达到逐对一致。

## 2026-12-31 XMQTT 发布和只读字符串参数

[Windows 可选编译器补丁](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/mqtt1367/compiler-patch/xlang-938-r3-sse1-compiler-3b7a4e457.zip) · [专项记录](../dev/release-materials/provenance/xrt-mqtt-literal-arguments-20261231.json) · [原编译器对照](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/mqtt1367/prior1/measure.html) · [新编译器对照](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/mqtt1367/after1/measure.html)

需要单独保留完整报文时，可以像[二进制发布范例](../lib/bindings/xmqtt/examples/compat_publish.xl)一样使用 `publishFrame`。连续发送时，若上一帧已经用完，可以[复用发送缓冲区](../lib/bindings/xmqtt/examples/reuse_publish_frame.xl)。报文长短不一时，请按[有效前缀范例](../lib/bindings/xmqtt/examples/read_publish_prefix.xl)的做法，只读写本次返回的字节数。

下表是同一份 Windows SSE 修订包上单次调用的 XRT 分配次数。两个对照组只更换编译器。静态和动态链接各测 10 个场景，每组交替运行 7 对进程，每个进程先调用一次，再连续调用 128 次。两版共 560 个进程，原始计数回放与报告一致。

| 操作 | 手写 C | 编译器 `90bb23f21` | 编译器 `3b7a4e457` |
| --- | ---: | ---: | ---: |
| `publishFrame(1, "t", "a\0b", 7)` | 2 | 14 | 12 |
| `payloadBytes(frame)` | 2 | 12 | 12 |
| `publishFrameInto` 写入已有缓冲区 | 0 | 0 | 0 |
| `payloadInto` 写入已有缓冲区 | 0 | 0 | 0 |

只有两种链接方式下的文本发布发生变化，每次少分配两次。返回新缓冲区的两项仍各比 C 多 10 次分配。每对首次和热调用的分配与扩容均与 C 相同的场景保持在 16/20。这里不推断耗时收益或全部扩展包的开销。

编译器现在能在同步函数只读借用参数时直接引用字符串字面量。可变参数绑定、捕获参数、外部调用和调试模式沿用原路径。[专项测试](../test/xrt/text_comparison.xl)覆盖内嵌零字节、参数改写、返回值和两条异常退出路径。普通模式下 32 次双字符串调用的分配从 64 降至 0，调试模式均为 192。4 个 XMQTT 测试和 3 个范例通过动态 JIT 和两种链接方式的独立运行。

**试用补丁时，请使用上方 SSE 修订包的新解压副本。** 补丁 ZIP 的 SHA-256 为 `caedbf034cc322a57a78d011f9ba9322c470ae8ea8b1cd77fcb896fe7a2fecfc`。将补丁解压到单独目录，按其中的 README 复制 `xlc.dll` 并运行随包测试。复核 2,022 个文件后，仅编译器发生变化。原包的 938 个程序运行记录不涵盖这个补丁。Linux 同版工具链另行验收。

[Linux x86-64 构建记录](../dev/release-materials/provenance/xrt-literal-arguments-linux-build-20261231.json)核对了 4,719 个目标文件的链接结果。对照 `90bb23f21`，`xl` 的 SHA-256 不变，`xl`、`libxl.so`、`libxlc.so` 和原生测试程序的动态依赖、导入与导出符号清单一致。记录中的 4 组计数是 Linux JIT 与独立程序的预期值，尚未计入运行通过数。

## 2026-12-31 可选编译器补丁的 25 包复测

[278 组交互报告](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/mqtt1367/all1/measure.html) · [逐对变化和复测记录](../dev/release-materials/provenance/xrt-938-sse1-literal-arguments-windows-20261231.json) · [补丁和试用步骤](#2026-12-31-xmqtt-发布和只读字符串参数)

这次以 SSE 修订包自带的编译器为基线，包含可空字符串比较和只读参数两次改动。保持 461 份对照输入及 25 个扩展包不变，替换 `xlc.dll` 后重建 61 个程序，交替运行 3,892 个进程。按每组 7 对首次调用和 7 对连续 128 次调用重放，分配结果与 HTML 均可复现。

**10 组每次稳定减少 2 至 4 次 XRT 分配**，下表每行包括静态和动态链接两组。各组全部 7 对首次和热调用均达到所列降幅，手写 C 的计数不变。

| 场景 | 手写 C | 修订包 | 加补丁 |
| --- | ---: | ---: | ---: |
| XHTTP `direct` | 0 | 10 | 7 |
| XHTTP `snapshot` | 3 | 107 | 103 |
| XHTTP `snapshot_cursor` | 3 | 26 | 23 |
| XHTTP `snapshot_text` | 3 | 15 | 12 |
| XMQTT `publish` | 2 | 14 | 12 |

**每对首次和热调用的分配及扩容均与 C 相同的仍有 201/278 组**，存在差异的 77 组名单未变。按热调用中位数看，符合条件的从 202 组变为 201 组。除表中 10 组外，只有 XWS-Server 的 `dispatch` 和 `dispatch_copy` 在两种链接方式下出现计数变化。

单独复核路由程序时，固定源码与 SDK 路径，两版生成的 C 和头文件逐字节相同。静态程序的 SHA-256 一致，动态程序的 SHA-256 不同。另运行 80 个进程，重复使用同一个补丁版动态程序测量 `dispatch`，5 次各处理 128 条消息，C 的分配总数为 4,432 至 4,491，xlang 为 4,457 至 4,475。计数在同一程序上也会波动，不能仅凭这次中位数变化判定编译器引入了额外分配。

跨库回归另测了 WebSocket 握手和升级回滚、HTTP 会话下标交接、模型流失败和 XWORK 步骤恢复。5 个用例各以两种链接方式执行 JIT 和独立程序，共 20 次，输出与预期一致。这里的结果仅覆盖 Windows 补丁版，上方原包验收和下方进度表的统计基线保持不变。

## 2026-12-31 Windows SSE 修订包的链接和卸载

[逐包链接记录](../dev/release-materials/provenance/xrt-938-sse1-linkage-windows-20261231.json)覆盖每个包的一个入门范例。25 个程序分别通过动态 JIT、动态链接和静态链接的独立运行。另构建了 50 个共享模块，每个连续调用两次，输出与预期一致，随后确认模块和选定的动态库已实际卸载。合计核对 100 个不同的独立程序和共享模块映像。54 项验证工具测试通过。

XACME 由常驻组件提供。其余 24 个包实际选用的动态库和静态归档都与修订包相符。与原第三版逐项比较，XHTTP-Server 的动态库和静态归档均有变化，XWS-Server 的动态库有变化，静态归档字节相同。XWS-Server 范例同时使用了更新后的 XHTTP-Server。验证前后，解压目录中的 2,022 份文件内容一致。

## 2026-12-31 Windows SSE 修订包的旧包迁移

[迁移验收记录](../dev/release-materials/provenance/xrt-938-sse1-migration-windows-20261231.json)列出了旧包、替换包和新增包。用现有 Windows 安装的隔离副本验证升级，包数从 218 变为 224。副本中退役 11 个旧包，替换 8 个同名包，新增 17 个，迁移 `volc.core`、`volc.phone` 和 `volc.sts` 的依赖。另有 196 个包的目录摘要保持一致。

现用工具链与修订包工具链都通过了 69 个运行时符号和 24 个原生包的宿主检查。使用修订包工具链验证迁移后的副本，25 包联合导入通过 JIT 和独立运行，独立程序选用的 24 个静态归档与候选包一致。57 课全部通过，无跳过。MQTT 和 Redis 的 4 个程序分别与手写 C 输出一致。6 个 HTTP 相关程序的 JIT 和独立运行输出一致，4 个 C 程序各运行 5 次。共核对 76 份不同的独立程序映像。

原目录的 `xge_shape_ex` 要求 `_xge_native` 2.0.0、ABI 1，实际为 3.0.0、ABI 2。该冲突在升级前已存在，仍保留在记录中。验证结束后已清理副本，现用 `release/` 保持原样。

## 2026-12-31 WebSocket 群组控制帧边界

[空组契约测试](../lib/bindings/xws-group/test/group_failures.xl)核对 Ping、Pong 的 125 字节上限和关闭原因的 123 字节上限。每种操作先测试超长一字节的输入，再测试上限值。已完成的操作同时核对 `waitFor(0)` 和 `wait()`。[Windows 和 Linux 验证记录](../dev/release-materials/provenance/xrt-group-control-limits-20261231.json)只覆盖这组边界。需要检查两个对端的实际收发时，运行[回环范例](../lib/bindings/xws-group/examples/control_frames.xl)。

## 2026-12-31 压缩重试和 Cookie 缓冲区边界

[压缩决策范例](../lib/bindings/xllm-session/examples/compact_decision.xl)现在会实际尝试一次非强制重试。达到预算但尚未溢出时，`deferRetry()` 可以在同一窗口内暂缓自动重试。单纯追加对话不会改变窗口代次。强制压缩或窗口已溢出时仍可重试。[CookieJar 测试](../lib/bindings/xhttp-policy/test/cookie_jar_contract.xl)还验证缓冲区少一个字节时保留原内容、扩容后重试，以及路径不匹配时返回零长度。

[双平台记录](../dev/release-materials/provenance/xrt-session-cookie-retry-20261231.json)覆盖上述范例和两组契约测试。Windows 还复验了引用示例共享函数的六个范例和三个测试。源码改动晚于 SSE 修订包，包内旧范例的打印结果相同，但未演示溢出后的非强制重试。复查该包的范例源码时，请使用 `c94011d5d` 的文件。

## 2026-12-31 源码基线更新

核心仍使用 XRT 6c39a9ab，25 个扩展库已同步到 95e72a2e。这次只有 XHTTP-Server 的实现头发生变化。25 个声明头没有变化，按包去重后共有 3,353 个函数名。核心继续携带 [DER 错误诊断修复](../dev/extlibs/pkcs-oid/xrt-source.patch)，同步时校验补丁指纹。下文的候选包和验收记录仍对应各自标明的历史版本。

- xllm 的诊断结构新增 `openDraft`。模型错误、响应和 xwork 事件可以通过 `diagnosticOpenDraft` 区分未结束的流式草稿。该字段不授予重试权限。
- xllm-session 的 `Compaction.retainedTokens` 表示加入新摘要前预计保留的令牌数。请使用 `preparePrefixCompaction` 获取估算。普通压缩、自定义计划或缩短保留尾部时可能返回 `UINT64_MAX`，表示没有估计值。
- xwork 公开 `XWORK_MODEL_RETRY_HEADER_EOF`、`XWORK_MODEL_RETRY_STREAM_STEP` 和 `XWORK_MODEL_RETRY_HEADER_EOF_STEP` 常量，原有路由默认行为保持不变。请求已上传后重新生成可能再次计费。

更新原生提供程序时请一起重建 xllm、xllm-session 和 xwork。

[会话压缩预算范例](../examples/extlibs/session_budget.xl)演示如何处理缺失的保留量估算，以及如何判断新摘要是否放得下。它是独立的跨库范例，未加入 938 版试用包。[双平台复验](../dev/release-materials/provenance/xrt-session-budget-20261231.json)使用 Windows 第三版原包和 Linux 第三版编译器配套的绑定源码。两端的 JIT 与独立程序输出相同。详见[从 937 版迁移到 938 版](xrt-model-4-migration.md#从-937-版迁移到-938-版)。

XWORK 的新范例[按生成步骤限制草稿重试](../lib/bindings/xwork/examples/step_recovery.xl)使用这批源码。每次取得路由后可选择 `enableStepRecovery`，提交工具结果后下一次生成获得独立额度。请求已全部上传且在响应头前断开时，必须另行调用 `allowHeaderEofRecovery` 才允许使用该额度。旧版 937 候选包不含这些方法。

## 当前候选进度

[原 Windows 938 第三版试用包，仅供复核](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/kit1354/kit3/xlang-xrt25-windows-x64-938-r3.zip) · [比较测试与逐组结果](#2026-12-31-windows-938-第三版字符串比较复验) · [可选编译器补丁](#2026-12-31-可空字符串比较的编译器补丁)

第三版的 [938 个范例](#2026-12-31-windows-938-第三版全量运行)均已通过 JIT 和独立运行，包含两次字符串比较优化。后续重复运行发现 SSE 偶发崩溃，试用请选上方修订包。第二版保留作性能对照。

[Windows 938 第二版试用包](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/base1348/kit2/xlang-xrt25-windows-x64-938-r2.zip) · [938 版离线手册](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/base1348/browser1/xrt25-938-windows.html) · [接口和试运行记录](../dev/release-materials/provenance/xrt-938-windows-r2-20261231.json) · [938 个程序运行记录](../dev/release-materials/provenance/xrt-938-windows-programs-20261231.json) · [首包记录](../dev/release-materials/provenance/xrt-938-windows-kit-20261231.json)

Windows x64 第二版候选使用 XRT `6c39a9ab` 和本次更新的 DLL。已核对压缩包内 2,022 个文件，938 个独立程序和 12 份辅助源码均与当前范例一致。另含 48 个练习和 7 个迁移示例。XACME 使用常驻组件，其他 24 个包同时提供动态库和静态归档。

将 ZIP 解压到新目录，在包根目录执行 `.\xl.exe run extlibs/xwork/examples/step_recovery.xl`。已从 ZIP 实测输出 `run 1 exhausted` 和 `step 2 三本书`。同版本编译器配合 XWORK 及其 5 个依赖包在自动、动态、静态三种链接方式下也都通过了此范例的 JIT 和独立运行。[性能对照](#2026-12-31-windows-938-第二版的-278-组性能对照)使用第二版。双平台对照包仍为 937 版。第二版保留优化前的编译器。

第二版补齐了首包遗漏的 `XLLM_SSE_SERVER_DRAFT` 和 `XLLM_SSE_TOOL_DRAFT`。在包根目录运行 `.\xl.exe run extlibs/xllm/examples/classify_stream_failure.xl`，可看到中断与明确拒绝两种结果。[15 个错误场景](../lib/bindings/xllm/test/stream_failure_contract.xl)覆盖文本与工具草稿、配额不足、拒绝和不完整响应。测试检查每次只发起一次请求。草稿标记本身不授予自动重试权限。

25 个包的 3,078 项常量断言全部通过 JIT 与独立运行。3,353 个函数声明均可追溯到实现，其中 3,297 项有调用路径、4 项共享实现、9 项有等效实现、43 项由常驻组件提供。此项核对覆盖映射关系，各函数的行为和性能须另行验证。

Windows 第二版的 938 个程序都通过了 JIT 和独立程序运行，输出逐项与手册中的预期一致。共核对 938 个不同的程序映像，其中 XACME 的 9 个范例使用常驻组件，其余 929 个程序的输入均能追溯到对应包的静态归档。与 937 版共有的程序输出全部保持一致。

[入门程序的链接和卸载复验](../dev/release-materials/provenance/xrt-938-windows-starters-20261231.json)覆盖全部 25 个包。每包取一个入门程序，动态 JIT、动态链接和静态链接的独立程序输出均与手册一致。另将这 25 个程序分别构建成两种链接方式的共享模块，逐个调用两次，核对输出并确认卸载。共核对 100 个不同的程序和模块映像，以及 24 个动态库和 24 个静态归档。XACME 使用常驻组件。验证前后，解压目录中的 2,022 个文件内容一致。

离线手册可以按包筛选范例、搜索接口声明，也可只看每个包的首个示例。已从生成后的页面逐一解出 938 个源码下载包，核对文件内容。其中 120 个含多个文件，下载后请保留相对位置。[手册验收记录](../dev/release-materials/provenance/xrt-938-browser-20261231.json)列出了比 937 版新增的 17 条声明。

[Windows 迁移复验](../dev/release-materials/provenance/xrt-938-windows-migration-20261231.json) · [独立工具链构建](../dev/release-materials/provenance/xrt-6c39a9ab-toolchains-20261231.json)

首包与第二版各有 950 份源码通过 `xl check`，另通过联合导入检查。两次均在隔离副本中从 218 个包迁移到 224 个，保留 196 个包，新增 17 个、替换 8 个、移除 11 个旧包。首包通过 57 个课程，第二版的联合程序实际选中 25 个包及 24 个静态归档。另把 XLLM 和 XWORK 范例复制到包外，验证迁移后的 JIT 和独立运行。单独复制 `step_recovery.xl` 时要一并保留同目录下的 `toolcb_call.xl`。

现有 `xge_shape_ex` 要求 `_xge_native 2.0.0` 和 ABI 1，原目录提供 3.0.0 和 ABI 2。本次保留这组原有依赖，不在正式目录安装。另从 `3f635981d` 独立重建了工具链。Windows 重建版通过 XLLM 与 XWORK 的五个源码案例。Linux x86-64 完成 4,719 个目标文件的编译和工具链链接，另已在[Linux 虚拟机](#2026-12-31-linux-938-第三版字符串比较复验)核对两版的比较和原生视图数组行为。

[Linux 938 组装输入](../dev/release-materials/provenance/xrt-938-linux-inputs-20261231.json)已在 Windows 预检。归档固定了 11,307 个输入文件，包括与本地 XRT 提交逐字节核过的 50 个扩展发布头文件。926 份普通范例源码和 MQTT 原生包带入的 24 份文件均与 Windows 第二版对应。预检只确认源文件和构建输入，Linux 原生包仍待组装验收。

### 937 版双平台候选

[每个包先跑一个范例](xrt-quick-start.md) · [937 版离线手册](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/paired1340/trial1/xrt25-937.html) · [连接槽双平台验证](#2026-12-31-linux-连接槽越界修复复验)

入门页提供 Windows 和 Linux 命令、25 个程序的源码与预期输出。第一次使用可从查询条件追加失败后的重试开始。

937 版候选包锁定 XRT `ca51cb40`。[对照本地上游 `324dacea`](#2026-12-30-上游-324dacea-复核)时，25 个扩展目录、50 个发布头文件一致，核心单头文件和模块清单有差异。[模型、会话和智能体迁移指南](xrt-model-4-migration.md)列出 4.0 的版本、ABI 和调用变化。三个包需一起重建。主线范例清单共有 938 个独立程序。新增[按生成步骤限制草稿重试](../lib/bindings/xwork/examples/step_recovery.xl)、[中止未知命令](../lib/bindings/xhttp-server/examples/abort_unknown_command.xl)、[读取第二个同名表单字段](../lib/bindings/xhttp/examples/repeated_form_values.xl)、[把连接交给两个观察者](../lib/bindings/xhttp-server/examples/relay_connection.xl)、[复制路由参数](../lib/bindings/xhttp-server/examples/copy_route_parameter.xl)、[复制指定分段的正文](../lib/bindings/xmail/examples/copy_part_body.xl)、[复用邮件头缓冲区](../lib/bindings/xmail/examples/reuse_header_buffer.xl)、[按有效长度读 MQTT 报文](../lib/bindings/xmqtt/examples/read_publish_prefix.xl)、[临时路由索引](../lib/bindings/xhttp-server/examples/preview_routes.xl)、[核对登录请求的 nonce](../lib/bindings/xoauth2/examples/verify_login_nonce.xl)、[等待上传许可](../lib/bindings/xhttp/examples/wait_for_continue.xl)、[刷新子智能体记录](../lib/bindings/xwork/examples/refresh_subagent.xl)、[按位置读取快照字段](../lib/bindings/xhttp/examples/read_snapshot_at.xl)、[区分流中断和服务商拒绝](../lib/bindings/xllm/examples/classify_stream_failure.xl)、[中止一条连接](../lib/bindings/xhttp-server/examples/abort_one_connection.xl)、[文件就绪后重试](../lib/bindings/xhttp-server/examples/retry_file_body.xl)、[只发送文件预览](../lib/bindings/xhttp-server/examples/serve_file_preview.xl)、[根据请求压缩响应](../lib/bindings/xhttp-server/examples/negotiate_reply.xl)、[在线切换站点](../lib/bindings/xhttp-server/examples/switch_virtual_host.xl)、[读取多段文件正文](../lib/bindings/xhttp-server/examples/read_multipart_file.xl)、[检查连接对端](../lib/bindings/xhttp-server/examples/inspect_peer.xl)、[在查询快照中按名查找](../lib/bindings/xhttp/examples/find_snapshot_field.xl)、[选择响应存储方式](../lib/bindings/xhttp-server/examples/choose_response_storage.xl)、[检查路由容量](../lib/bindings/xhttp-server/examples/route_budget.xl)、[先发预加载提示](../lib/bindings/xhttp-server/examples/send_early_hints.xl)、[在中间件中检查单位](../lib/bindings/xhttp-server/examples/check_units_in_middleware.xl)、[按请求选择是否重试](../lib/bindings/xhttp-client/examples/choose_retry_per_request.xl)、[移交 TLS 连接](../lib/bindings/xhttp-client/examples/upgrade_tls_over_loopback.xl)、[保留请求副本](../lib/bindings/xhttp-client/examples/keep_request_snapshot.xl)、[编辑上传草稿](../lib/bindings/xhttp/examples/edit_upload_draft.xl)、[通过标准输入输出调用 MCP 工具](../lib/bindings/xwork/examples/mcp_stdio_count.xl)、[本机发现和恢复 MCP 工具](../lib/bindings/xwork/examples/mcp_local_catalog.xl)、[HTTPS 票据缓存](../lib/bindings/xhttp-client/examples/resume_https.xl)、[暂停和恢复下载](../lib/bindings/xhttp-client/examples/pause_download.xl)、[按默认规则整理会话](../lib/bindings/xllm-session/examples/compact_with_defaults.xl)、[压缩回复](../lib/bindings/xws/examples/reply_compressed.xl)和[通过 TLS 升级连接](../lib/bindings/xws-server/examples/upgrade_over_tls.xl)。

### 选择试用版本

Windows 首选 938 第三版 SSE 修订包。要同时核对两个平台的范例源码，可用 937 版。请解压到新目录，使用包内配套的编译器、运行库、头文件和扩展包。现用 `release/` 保持原样。

| 用途 | 版本 | 已验证的范围 |
| --- | --- | --- |
| 在 Windows 命令行运行 | [Windows 938 第三版 SSE 修订包](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/events1363/patch3/xlang-xrt25-windows-x64-938-r3-sse1.zip) · [修订版离线手册](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/sse1364/guide2/xrt25-938-windows-sse1.html) | 25 个包联合导入，938 个程序通过 JIT 和独立运行。[全量记录](../dev/release-materials/provenance/xrt-trial938-windows-r3-sse1-20261231.json) · [双平台专项记录](../dev/release-materials/provenance/xrt-http-server-watch-20261231.json) |
| 复查原第三版全量运行记录 | [938 第三版](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/kit1354/kit3/xlang-xrt25-windows-x64-938-r3.zip) · [离线手册](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/base1348/browser1/xrt25-938-windows.html) | 25 个包联合导入，950 份源码通过检查，938 个程序全部通过 JIT 和独立运行 |
| 在 Windows IDE 中编辑范例 | [933 版说明](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/desk1258/ready1/preview/README.md) · [范例工作副本](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/desk1258/ready1/preview/lessons) | [42 个 IDE 任务通过](#2026-12-30-windows-933-版-ide-验证)，覆盖 25 个包。可试改邮件正文和 MQTT 载荷 |
| 在两个平台对照同一份源码 | [Linux 937](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/paired1341/trial1/xlang-xrt25-linux-x64-937.tar.gz) · [Windows 937](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/paired1340/trial1/xlang-xrt25-windows-x64-937.zip) | 949 份范例源码逐字节一致。Linux 版已通过压缩包静态检查，完整运行待验收 |
| 查看 Windows 共享模块记录 | [938 第三版](../dev/release-materials/provenance/xrt-938-borrowed-comparison-windows-20261231.json) · [937 版](#2026-12-31-双平台-937-版候选包) | 每包一个入门程序，50 个共享模块均通过重复调用和物理卸载 |
| 对照手写 C 分配次数 | [Windows 938 第三版](#2026-12-31-windows-938-第三版字符串比较复验) · [交互报告](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/borrow1353/measure1/measure.html) | 278 组中有 201 组的首次和热调用均逐对一致 |
| 对照 Windows 与 Linux | [932 版逐包分配表](xrt-allocation-platforms.md) | 同版 266 组中，188 组在两个平台均逐对一致。7 组的具体差异记录随平台变化 |
| 核对函数调用来源 | [Windows 926 版](#2026-12-30-windows-926-版逐函数调用复核) | 24 个动态库命中 3,298 条声明，常驻组件、共享实现和等价入口单列 |

### 已有范例

包括[复用调度任务的回调](#2026-12-29-xcron-复用已准备的回调)、[回调结束后取得 HTTP 响应](#2026-12-29-xhttp-client-临时客户端)、[直接比较快照字段](#2026-12-29-xhttp-直接比较快照字段)、[定位非法查询参数](#2026-12-28-xhttp-定位非法查询参数)、[客户端判断协商子协议](#2026-12-28-xws-client-判断协商子协议)、[服务端判断协商子协议](#2026-12-28-xws-server-判断协商子协议)、[刷新查询快照](#2026-12-28-xhttp-刷新查询快照)、[按名称查找 DNS 服务商](#2026-12-28-xacme-按名称查找-dns-服务商)、[读取连接槽状态](#2026-12-28-xhttp-server-读取连接槽状态)、[定位查询快照](#2026-12-28-xhttp-定位查询快照)、[复用会话配置](#2026-12-28-xllm-session-复用会话配置)、[诊断流中断与重新生成](#2026-12-28-模型中断与草稿恢复)、[逐段读取邮件位置](#2026-12-28-xmail-逐段读取邮件位置)、[在缓冲区解码表单](#2026-12-28-xhttp-在缓冲区解码表单)、[编辑请求头与 Trailer](#2026-12-28-xhttp-编辑请求头和-trailer)、[重选授权范围](#2026-12-27-xoauth2-复用客户端调整授权范围)、[复用 MQTT 载荷缓冲区](#2026-12-27-xmqtt-复用载荷缓冲区)、[复用缓冲区记录会话状态](#2026-12-27-xllm-session-状态名称写入缓冲区)、[按名称读取二进制查询值](#2026-12-27-xhttp-按名称读取重复查询值)、[定位二进制附件](#2026-12-27-xmail-直接定位-mime-分段)、[直接读取 MQTT 载荷](#2026-12-27-xmqtt-直接读取发布载荷)、[查询备份复用](#2026-12-27-xhttp-复用查询备份)和[复用消息填写问答](#2026-12-27-xllm-复用消息对象)。[接入与测试记录](#2026-12-27-三个模型相关包同步至主线)区分了静态核对、程序执行与正式安装。

### Windows 901 第二版

[IDE 预览使用说明](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/desk803/ready1/preview/README.md) · [可编辑范例](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/desk803/ready1/preview/lessons) · [IDE 验收](#2026-12-29-windows-901-第二版的-ide-预览)

[下载命令行包](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/update781/xlang-xrt25-windows-x64-901-r2.zip) · [离线手册](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/update781/xrt25-901.html) · [归档和验收](#2026-12-29-windows-901-第二版的归档与验收) · [六包 143 个范例](#2026-12-29-windows-901-第二版六包复验)

解压到新目录，打开 `xrt25-901.html`，选择“每包一例”。可以先试 XHTTP 追加查询条件，也可以在解压目录运行下面的本机转发范例。收到消息后，程序等待服务停止，再核对最终计数并输出 `forwarded sensors/room 21`。

```powershell
.\xl.exe run extlibs/xmqtt/examples/forward_a_local_mqtt_message.xl
```

### Windows 901 试用版

[IDE 预览使用说明](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/desk758/ready1/preview/README.md) · [可编辑范例](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/desk758/ready1/preview/lessons) · [IDE 运行验证](#2026-12-29-windows-901-版-ide-预览)

[Windows x64 命令行包](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/trial746/xlang-xrt25-windows-x64-901-sync.zip) · [离线范例手册](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/trial746/xrt25-901.html) · [归档验收](#2026-12-29-windows-901-试用包) · [初版完整运行](#2026-12-29-windows-901-初版完整运行) · [联合导入与卸载](#2026-12-29-windows-901-版联合导入和模块卸载) · [回调的使用时机与开销](#2026-12-29-xcron-注册任务时的对象检查成本) · [Clang 静态联合构建](#2026-12-29-windows-901-版-clang-静态联合构建)

[交互性能报告](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/metrics827/offline10/xrt25-windows.html) · [查看相关用法](#2026-12-29-性能报告中的相关用法) · [242 组性能对照](#2026-12-29-windows-901-第二版的-242-组性能对照)

解压到新目录，打开 `xrt25-901.html`，搜索 `addPrepared`。也可以在解压目录运行以下命令。范例用同一个回调注册两个任务，取消其中一个后让另一个执行一次，输出 `ticks 1`。

```powershell
.\xl.exe run extlibs/xcron/examples/reuse_callback.xl
```

### Windows 900 试用版

[IDE 预览使用说明](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/lsp712/pair2/preview/README.md) · [可编辑的范例](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/lsp712/pair2/preview/lessons) · [IDE 验收](#2026-12-29-windows-900-版-ide-重载提示复测)

[交互性能报告](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/full737/offline1/xrt25-windows.html) · [查看相关用法](#2026-12-29-性能报告中的相关用法) · [206 组性能对照](#2026-12-29-windows-900-版的-206-组性能对照) · [联合导入和卸载](#2026-12-29-windows-900-版联合导入和模块卸载)

[Windows x64 试用包](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/release700/xlang-xrt25-windows-x64-900-sync.zip) · [离线手册与独立编译命令](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/manual730/guide1/xrt25-900.html) · [归档和运行记录](#2026-12-29-windows-900-试用包)

解压到新目录后打开 `xrt25-900.html`，搜索 `HttpClient.scoped`。在解压目录中运行下面的命令，程序在本机提交请求，等回调返回后再读取响应，输出 `after scope 204`。

```powershell
.\xl.exe run extlibs/xhttp-client/examples/scoped_request.xl
```

### Linux x86-64 900 候选包

[Linux 命令行包](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/portable708/trial1/xlang-xrt25-linux-x64-900-sync.tar.gz) · [运行说明](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/portable708/intro.md) · [文件清单](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/portable708/trial1/inventory.json) · [组包与专项验证](#2026-12-29-linux-900-版组包和四项专项) · [双平台类型检查](#2026-12-29-linux-900-版类型检查与分批输入核对) · [两批共 64 个程序](#2026-12-29-linux-900-版两批运行结果) · [选择 Linux 运行命令](#2026-12-29-用离线手册构建独立程序)

在新目录解压后，进入 `xlang-xrt25-linux-x64-900-sync`，用 `./xl run extlibs/xhttp-client/examples/scoped_request.xl` 运行本机请求。解压后已通过[四条起步命令](#2026-12-29-linux-900-版解压运行四条起步命令)和[全部 25 个包共 33 个程序](#2026-12-29-linux-900-版解压后逐包运行)的 JIT 与独立执行验证。[双平台对照](#2026-12-29-两个-900-版试用包的源码与输出对照)列出核验范围。

### Windows 899b 试用版

[交互性能报告](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/query692/controls1/xrt25-899b.html) · [194 组性能对照](#2026-12-29-windows-899b-版的-194-组性能对照) · [联合导入和卸载](#2026-12-29-windows-899b-版联合导入和模块卸载)

[Windows x64 试用包](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/query692/xlang-xrt25-windows-x64-899b-sync.zip) · [离线手册](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/query692/xrt25-899b.html) · [归档和运行记录](#2026-12-29-windows-899b-试用包) · [全部 899 个程序](#2026-12-29-windows-899b-版完整执行)

解压到新目录后打开 `xrt25-899b.html`，搜索 `matchesAt`。运行 `read_query_snapshot.xl` 查看无等号的键与空值的区别，以及如何直接比较二进制字段。此包不含后续增加的 `HttpClient.scoped`。

### Windows 899 试用版

[交互性能报告](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/phases693/preview1/xrt25-both.html) · [190 组性能对照](#2026-12-29-windows-899-版的-190-组性能对照) · [联合导入和卸载](#2026-12-29-windows-899-版联合导入和模块卸载)

[Windows x64 试用包](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/release683/xlang-xrt25-windows-x64-899-sync.zip) · [899 个范例的离线手册](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/release683/xrt25-899.html) · [归档和运行记录](#2026-12-29-windows-899-试用包) · [全部 899 个程序](#2026-12-29-windows-899-版完整执行)

解压到新目录，打开 `xrt25-899.html`，搜索 `tryParseAppend`。用非法转义范例查看失败的位置和回滚结果。试用包与 Linux 检查使用相同的 911 个范例和辅助文件。本版组包后新增的 `QueryParamsSnapshot.matchesAt` 需使用更新的 XHTTP 源码。

### Windows 898 试用版

[交互性能报告](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/kit674/suite5-898.html) · [190 组性能对照](#2026-12-28-windows-898-版的-190-组性能对照) · [联合导入和卸载](#2026-12-28-windows-898-版联合导入和模块卸载) · [全部 898 个程序](#2026-12-29-windows-898-版完整执行)

[Windows x64 试用包](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/kit674/xlang-xrt25-windows-x64-898-sync.zip) · [898 个范例的离线手册](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/kit674/xrt25-898.html) · [归档和运行记录](#2026-12-28-windows-898-试用包)

解压到新目录，打开 `xrt25-898.html`，搜索 `matchesProtocol` 可以对照客户端和服务端的握手检查。归档同时提供 48 节短课。

### 从 48 节短课开始

[Windows x64 练习包](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/lessons665/trial1/xlang-xrt25-win64-learn48.zip) · [直接浏览离线练习册](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/study666/second.html) · [运行检查和摘要](#2026-12-28-xrt-离线练习册)

下载后解压到新目录，打开 `learn.html`。在同目录的 PowerShell 中运行页面上的命令。练习包包含 25 个扩展包，短课用到其中 11 个。要改源码，请编辑 `examples/learn` 中的对应文件。

### Linux x86-64 899 试用版

[Linux 命令行包](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/portable690/trial1/xlang-xrt25-linux-x64-899-sync.tar.gz) · [运行说明](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/portable690/intro.md) · [文件清单](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/portable690/trial1/inventory.json) · [组包和起步范例](#2026-12-29-linux-899-版组包和起步范例) · [解压运行全部 25 个包](#2026-12-29-linux-899-版逐包解压验证) · [全量检查](#2026-12-29-linux-899-版类型检查与分批核对)

在新目录解压，使用包内的 `./xl`。本版含 899 个独立范例和 48 节短课，带有 WebSocket 子协议判断和 XHTTP 查询追加。快照的 `matchesAt` 和临时客户端 `HttpClient.scoped` 需要更新的包。

### Linux x86-64 同步回调试用版

[Linux 896 命令行包](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/portable689/trial1/xlang-xrt25-linux-x64-896-sync.tar.gz) · [运行说明](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/portable689/intro.md) · [文件清单](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/portable689/trial1/inventory.json) · [组包和起步范例](#2026-12-29-linux-896-版组包和起步范例)

在新目录解压，使用包内的 `./xl`。这一版附 46 节短课和 Markdown 目录。已在 Linux 虚拟机验证[覆盖全部 25 个包的 28 个范例](#2026-12-29-linux-896-版解压后运行全部-25-个包的代表范例)，其中包括说明里的三条运行命令。较新的 WebSocket 子协议判断和 XHTTP 查询追加、快照比较仍需更新的包。

### Windows 同步回调试用版

[Windows 937 版升级演练和旧包迁移](#2026-12-31-双平台-937-版候选包)

[交互性能报告](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/sync656/html1/xrt25-896-sync.html) · [176 组性能对照](#2026-12-28-同步回调版的-176-组性能对照) · [联合导入和卸载](#2026-12-28-同步回调版的联合导入和卸载)

[IDE 预览说明](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/desktop667/preview/README.md) · [可编辑范例和短课](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/desktop667/preview/lessons) · [IDE 运行记录](#2026-12-28-在-ide-中练习同步回调)

[Windows x64 试用包](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/sync656/xlang-xrt25-windows-x64-896-sync.zip) · [896 个范例的离线手册](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/sync656/xrt25-896.html) · [工具链及运行记录](#2026-12-28-windows-896-同步回调试用包)

需要直接检索接口和下载独立范例时使用这一版。编译器、运行库及 25 个包与上面的练习包一致。随包保留 46 节短课，另两节见 48 节练习包。两份压缩包解压到各自的新目录即可使用。

### Windows 896 试用版

[接口、卸载和升级演练](#2026-12-28-windows-896-版的接口和升级演练)

[交互性能报告](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/metrics635/new1/xrt25-896.html) · [176 组性能对照](#2026-12-28-windows-896-版的-176-组性能对照)

[IDE 预览操作说明](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/desktop636/preview/README.md) · [可编辑的范例](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/desktop636/preview/lessons) · [GUI 运行验证](#2026-12-28-windows-896-的-ide-预览)

[Windows x64 原生试用包](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/kit630/xlang-xrt25-windows-x64-896-refresh.zip) · [离线手册](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/kit630/xrt25-896.html) · [核验记录](#2026-12-28-windows-896-试用包) · [语言服务](#2026-12-28-windows-896-查询快照的语言服务) · [迁移前检查](#2026-12-28-windows-896-迁移前的运行库检查)

解压到新目录，保留包内工具链和 `extlibs` 的相对位置。在解压后的根目录运行以下离线范例。

```powershell
.\xl.exe run extlibs/xhttp/examples/refresh_query_snapshot.xl
```

依次输出 `page 1`、`page 2` 和 `flag true`。同一个快照先保存第一页，用 `replaceFrom` 刷新后从第二页的首个字段开始读取。

### Windows 895 试用版

[IDE 预览操作说明](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/desktop629/preview/README.md) · [可编辑的范例](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/desktop629/preview/lessons) · [GUI 运行验证](#2026-12-28-windows-895-的-ide-预览)

[接口和升级验证](#2026-12-28-windows-895-优化版升级) · [性能对照](#2026-12-28-windows-895-优化版性能对照) · [离线筛选](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/metrics635/review4/xrt25-895.html) · [语言服务](#2026-12-28-语言服务验证服务商查询与连接状态)

[Windows x64 优化版](E:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/view619/xlang-xrt25-windows-x64-895-view.zip) · [离线手册](E:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/view619/xrt25-895.html) · [核验记录](#2026-12-28-windows-895-试用包)

请解压到独立目录。在包的根目录运行两个离线范例，分别演示按名称查找 DNS 服务商，以及连接关闭后读取连接槽的状态。

```powershell
.\xl.exe run extlibs/xacme/examples/find_provider.xl
.\xl.exe run extlibs/xhttp-server/examples/observe_connection.xl
```

第一条命令输出 `tencent 2` 和 `local-only unavailable`，第二条命令输出 `closed endpoint 0 tls false`。包中已带新版常驻组件，旧版运行库缺少查询入口。

### Windows 893 试用版

[全量运行结果](#2026-12-28-windows-893-全量运行)

[接口和升级验证](#2026-12-28-windows-893-接口和升级验证) · [性能对照](#2026-12-28-windows-893-版的-162-组性能对照)

[Windows x64 原生试用包](E:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/reader603/xlang-xrt25-windows-x64-893-work4.zip) · [离线手册](E:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/reader603/xrt25-893.html) · [核验记录](#2026-12-28-windows-893-试用包)

解压到新目录，在包内根目录运行查询快照范例。该范例完全离线。

```powershell
.\xl.exe run extlibs/xhttp/examples/read_query_snapshot.xl
```

程序先输出 `weather` 和 `flag true`，再返回之前记下的位置，扩容后读出 `data 0 255`。此包尚未包含之后添加的 `HttpConnectionSlot.status()` 和 `DnsProvider.IndexOf()`。

### Windows 892 试用版

[全量运行结果](#2026-12-28-windows-892-全量运行)

[Windows x64 原生试用包](E:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/reset596/xlang-xrt25-windows-x64-892-work4.zip) · [离线手册](E:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/reset596/xrt25-892.html) · [核验记录](#2026-12-28-windows-892-试用包) · [模块和迁移](#2026-12-28-windows-892-的模块和旧包迁移) · [性能对照](#2026-12-28-windows-892-版的-162-组性能对照) · [模型包迁移指南](xrt-model-4-migration.md)

[IDE 本机预览说明](E:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/editor597/preview/README.md) · [可编辑的范例](E:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/editor597/preview/lessons) · [IDE 运行结果](#2026-12-28-windows-892-的-ide-预览)

解压到新目录，在包内根目录运行会话配置范例。它使用两个本机会话，不需要模型账户。

```powershell
.\xl.exe run extlibs/xllm-session/examples/reuse_config.xl
```

第一行 `general 4096` 是自定义会话的配置。调用 `config.reset()` 后，用同一个配置对象创建第二个会话。第二行 `default 131072` 是新会话的默认设置。

### Windows 891 试用版

[全量运行结果](#2026-12-28-windows-891-全量运行)

[Windows x64 原生试用包](E:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/guide593/xlang-xrt25-windows-x64-891-work4.zip) · [离线手册](E:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/guide593/xrt25-891.html) · [核验记录](#2026-12-28-windows-891-试用包) · [模块和迁移](#2026-12-28-windows-891-的模块和旧包迁移) · [性能对照](#2026-12-28-windows-891-版的-158-组性能对照) · [模型包迁移指南](xrt-model-4-migration.md)

[IDE 本机预览说明](E:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/editor594/preview/README.md) · [可编辑的范例](E:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/editor594/preview/lessons) · [IDE 运行结果](#2026-12-28-windows-891-的-ide-预览)

解压到新目录，在包内根目录运行下面两个练习。第一个使用本机回环服务，第二个使用离线模拟响应，都无需模型账户。

```powershell
.\xl.exe run extlibs/xllm/examples/stream_receipt.xl
.\xl.exe run extlibs/xwork/examples/recover_draft.xl
```

第一个练习输出 `local.42 200 unfinished`。服务端已响应 HTTP 200，但生成中途断开。第二个练习先输出 `重新生成`，再输出 `complete 2 1`，表示两次模型调用、一次草稿替换，最终只保留完整的回答。

### Windows 889 试用版

[全量运行结果](#2026-12-28-windows-889-全量运行)

[Windows x64 原生试用包](E:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/mail588/xlang-xrt25-windows-x64-889-work4.zip) · [离线手册](E:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/mail588/xrt25-889.html) · [核验记录](#2026-12-28-windows-889-试用包) · [模块和迁移](#2026-12-28-windows-889-的模块和旧包迁移) · [性能对照](#2026-12-28-windows-889-版的-158-组性能对照)

解压到新目录，在包内根目录运行以下命令。这个练习逐段读取本地邮件，按原始位置查看正文。

```powershell
.\xl.exe run extlibs/xmail/examples/list_part_ranges.xl
```

第一行 `bytes 3 first 116` 表示第一段有 3 字节，首字节为 116。第二行 `bytes 2 first 0` 说明下一段的第一个字节是零。

### Windows 888 试用版

[全量运行结果](#2026-12-28-windows-888-全量运行)

[Windows x64 原生试用包](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/form583/xlang-xrt25-windows-x64-888-work4.zip) · [离线手册](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/form583/xrt25-888.html) · [核验记录](#2026-12-28-windows-888-试用包) · [模块和迁移](#2026-12-28-windows-888-的模块和旧包迁移) · [性能对照](#2026-12-28-windows-888-版的-158-组性能对照)

[IDE 本机预览与操作说明](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/editor584/preview/README.md) · [独立范例目录](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/editor584/preview/lessons) · [语言服务验收](#2026-12-28-windows-888-的-ide-预览和语言服务) · [IDE 运行和迁移复验](#2026-12-28-windows-888-迁移复验和-ide-运行)

解压到新目录，在包内根目录运行以下命令。这个练习在原始缓冲区解码本地表单。

```powershell
.\xl.exe run extlibs/xhttp/examples/form_in_place.xl
```

第一行 `space 32` 表示加号已转为空格。第二行 `sample 2 0 255` 说明 `%00%FF` 解码后保留了两个字节。

### Windows 887 试用版

[全量运行结果](#2026-12-28-windows-887-全量运行)

[Windows x64 原生试用包](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/headers581/xlang-xrt25-windows-x64-887-work4.zip) · [离线手册](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/headers581/xrt25-887.html) · [核验记录](#2026-12-28-windows-887-试用包) · [模块和迁移](#2026-12-28-windows-887-的模块和旧包迁移) · [性能对照](#2026-12-28-windows-887-版的-158-组性能对照)

解压到新目录，在包内根目录运行以下命令。这个练习离线编辑 HTTP 请求，不会连接服务器。

```powershell
.\xl.exe run extlibs/xhttp/examples/edit_request_fields.xl
```

第一行 `2 1` 表示独立副本保留两个同名字段，请求中的两个字段已合并成一个。第二行 `ready` 来自请求关闭前复制的 Trailer。

### Windows 886 试用版

[全量运行结果](#2026-12-28-windows-886-全量运行)

[Windows x64 原生试用包](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/oauth576/xlang-xrt25-windows-x64-886-work4.zip) · [离线手册](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/oauth576/xrt25-886.html) · [核验记录](#2026-12-27-windows-886-试用包) · [模块和迁移](#2026-12-27-windows-886-的模块和旧包迁移) · [性能对照](#2026-12-27-windows-886-版的-158-组性能对照)

解压到新目录，在包内根目录运行以下命令。它只生成本地预览，不需要账号或网络。

```powershell
.\xl.exe run extlibs/xoauth2/examples/choose_scope.xl
```

第一行是 `preview profile`，第二行是 `selected email`。切换授权范围后，先前预览的登录状态也会清除。

### Windows 885 R3 试用版

[全量运行结果](#2026-12-28-windows-885-r3-全量运行)

[Windows x64 原生试用包](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/closure574/xlang-xrt25-windows-x64-885-r3-work4.zip) · [离线手册](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/closure574/xrt25-885.html) · [文件和运行核验](#2026-12-27-windows-885-r3-试用包) · [模块和迁移](#2026-12-27-windows-885-r3-的模块和旧包迁移) · [性能对照](#2026-12-27-windows-885-r3-的-156-组性能对照)

此版按当前会话头文件重建了 XWORK，也包含 XHTTP 查询快照的游标优化。请解压到新目录，在包内根目录运行以下范例。示例使用本地数据，不需要 HTTP 服务。

```powershell
.\xl.exe run extlibs/xhttp/examples/query_mixed_fields.xl
```

程序依次输出 `hot tea`、`data bytes 2` 和 `preview false`。第一个字段按文本读取，第二个字段按字节读取，最后用循环读取没有等号的标记。三种方式共用同一游标。

> **Windows 试用包更新提示**　884 和最初的 885 含有按旧会话头构建的 XWORK，已停止推荐。这两份包及其报告保留用于复现。[依赖检查和处理记录](#2026-12-27-xwork-构建依赖核对)

### 885 程序试用版

**旧构建，仅供复现。** [初版运行记录](#2026-12-27-windows-885-初版全量运行记录) · [依赖检查结果](#2026-12-27-xwork-构建依赖核对)

[25 包进度表](#产品与首轮工作顺序) · [模块与升级](#2026-12-27-windows-885-版的模块和旧包迁移) · [156 组性能对照](#2026-12-27-windows-885-版的-156-组性能对照)

[Windows x64 原生试用包](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/copy562/xlang-xrt25-windows-x64-885-work4.zip) · [离线手册](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/copy562/xrt25-885.html) · [压缩包核对记录](#2026-12-27-windows-885-程序试用版)

解压到新目录，在包内根目录运行以下命令。练习在本机构造报文，无需连接 MQTT 服务。

```powershell
.\xl.exe run extlibs/xmqtt/examples/copy_publish_payload.xl
```

第一帧输出 `first 3 0100ff`，第二帧输出 `next 2 8000`。两次写入复用同一个缓冲区。第二帧较短，打印前要按返回的字节数缩短缓冲区。

### 884 程序试用版

**旧构建，仅供复现。** [依赖检查结果](#2026-12-27-xwork-构建依赖核对)

[全量运行结果](#2026-12-27-windows-884-版全量运行)

[25 包进度表](#产品与首轮工作顺序) · [模块与升级](#2026-12-27-windows-884-版的模块和旧包迁移) · [154 组性能对照](#2026-12-27-windows-884-版的-154-组性能对照)

[Windows x64 原生试用包](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/state558/xlang-xrt25-windows-x64-884-work4.zip) · [离线手册](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/state558/xrt25-884.html) · [压缩包核对记录](#2026-12-27-windows-884-程序试用版)

将压缩包解压到新目录，在包内根目录打开 PowerShell 运行以下命令。

```powershell
.\xl.exe run extlibs/xllm-session/examples/state_buffer.xl
```

程序先输出 `model_in_flight`，再输出 `idle`。可以把初始长度从 8 改为 15，比较首次写入是否需要扩容。这个练习不需要模型服务。

### 883 程序试用版

[全量运行结果](#2026-12-27-windows-883-版全量运行)

[25 包进度表](#产品与首轮工作顺序) · [模块与升级](#2026-12-27-windows-883-版的模块和旧包迁移) · [154 组性能对照](#2026-12-27-windows-883-版的-154-组性能对照)

[Windows x64 原生试用包](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/value553/xlang-xrt25-windows-x64-883-work4.zip) · [离线手册](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/value553/xrt25-883.html) · [压缩包核对记录](#2026-12-27-windows-883-程序试用版)

解压到新目录，在包内根目录打开 PowerShell 运行以下命令。

```powershell
.\xl.exe run extlibs/xhttp/examples/query_values.xl
```

程序读取四个同名查询项。第一行 `sample 2 255` 表示读到两个字节，末字节为 255。随后用 `flag` 和 `empty` 区分无等号的开关与显式空值，最后打印 `sample 1 127`。全程无需外部服务。

### 882 程序试用版

[Windows x64 原生试用包](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/rooms546/xlang-xrt25-windows-x64-882-work4.zip) · [离线手册](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/rooms546/xrt25-882.html) · [解压核对记录](#2026-12-27-windows-882-程序试用版)

解压到新目录后，在包内根目录打开 PowerShell。直接运行下面两条命令，无需外部服务。

```powershell
.\xl.exe run extlibs/xmail/examples/locate_part.xl
.\xl.exe run extlibs/xws-server/examples/route_by_room.xl
```

第一条定位二进制附件，输出 `attachment bytes 4 last byte 255`。第二条在本机测试房间授权，输出 `403 101 ready`。试用包使用独立的编译器和扩展目录。

### 881 程序试用版

[Windows x64 原生试用包](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/mqtt542/xlang-xrt25-windows-x64-881-work4.zip) · [离线手册](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/mqtt542/xrt25-881.html) · [解压核对记录](#2026-12-27-windows-881-程序试用版)

解压到新目录，进入包内根目录，在 PowerShell 运行 `.\xl.exe run extlibs/xmqtt/examples/inspect_publish_payload.xl`。无需连接服务器，预期输出 `7 2 256`，依次表示载荷偏移、长度和传感器值。此版保留 880 R2 的会话库修复。

### 880 程序试用版

[Windows x64 原生试用包 R2](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/rebuild543/xlang-xrt25-windows-x64-880-work4-r2.zip) · [离线手册](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/rebuild543/xrt25-880.html) · [R2 核对记录](#2026-12-27-880-r2-重建会话库)

解压到新目录，在包内打开 PowerShell，运行 `.\xl.exe run extlibs/xllm/examples/reuse_message.xl`。程序离线组装两条消息，依次打印提问和回答。R2 已修正首版会话库的依赖校验值，880 个程序与 12 个辅助文件已重新通过编译检查。

### 879 程序试用版

[Windows x64 原生试用包](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/promotion531/xlang-xrt25-windows-x64-879-work4.zip) · [离线手册](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/promotion531/xrt25-879.html) · [解压与核对记录](#2026-12-27-windows-879-程序试用版) · [旧版迁移演练](#2026-12-27-windows-25-包联合验证与旧版迁移演练)

解压到新目录后在包内打开 PowerShell，运行 `.\xl.exe run extlibs/xhttp/examples/reuse_query_snapshot.xl`。预期依次输出 `2 true false` 和 `1 false true`。25 个包的 879 个独立程序和 12 个辅助文件均通过编译检查。下方 878 程序版的全量运行结果单独统计。

### 878 程序试用版

[Windows x64 原生试用包](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/cohort516/xlang-xrt25-windows-x64-878-work4.zip) · [离线手册](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/cohort516/xrt25-878.html) · [接口和运行核对](#2026-12-27-25-包原生版联合试用) · [本机 IDE 试用](#2026-12-27-本机-ide-与语言服务)

截至 2026-12-27，该 [25 包](#产品与首轮工作顺序)独立试用版采用 XRT `e4fc359f`。XLLM、XLLM-Session、XWORK 一起升级至 4.0，分别有 55、69、91 个独立范例。全包 878 个程序和 12 个辅助文件均通过编译检查。25 包的联合程序已通过 JIT 和独立运行，50 个共享模块完成调用与卸载。[手册新增的 20 个范例](#2026-12-27-手册新增范例与-xwork-源码回归)均已从下载文件运行。[878 个程序逐项运行](#2026-12-27-windows-逐项运行-878-个程序)均通过 JIT 和独立编译运行。[性能复核](#2026-12-27-原生试用版的-138-组性能对照)发现 12 个包的 45 组操作仍有额外分配。请解压到新目录，避免覆盖原 SDK。

[源码试用包](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/cohort516/xlang-xrt25-source-windows-x64-856-work4.zip)及[源码版手册](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/cohort516/xrt25-856.html)含 856 个独立程序，未附带 XMQTT 原生网络和后台线程范例。参见[源码还原](../dev/extlibs/xrt-integration/xwork4-20261226/README.md#一起还原-25-个包)和[源码验收范围](#2026-12-27-25-包源码版联合试用)。

### 858 程序版与旧基线

这批历史记录对应 XRT `140bd179`。858 程序版含[用两个缓冲区组装 MQTT 发布报文](#2026-12-25-xmqtt-用两个缓冲区组装发布报文)、[复用查询字段缓冲区](#2026-12-25-xhttp-复用查询字段缓冲区)、[逐项统计广播结果](#2026-12-25-xws-group-遍历广播结果)和[交替读取文本和字节的查询快照](#2026-12-25-xhttp-快照交替读取文本和字节)。[XRUDP 分块读取修复](#2026-12-26-xrudp-分块读到-eof-后处理迟到通知)已随 878 程序版提供。两个原生试用版均含 [XHTTP 快照写入失败修复](#2026-12-25-xhttp-快照缓冲区写入失败后重试)。

[Windows 接口核对](../dev/release-materials/provenance/xrt-trial-cursor-20261225.json)按产品计入 3,334 个函数声明，其中 3,278 项有静态调用或引用路径，9 项采用等价实现，4 项跨包共用，43 项由宿主内置。该统计包括共用声明，不能用作运行覆盖率。本批包含 [XMAIL 报文位置查询](../dev/release-materials/provenance/xrt-mail-message-info-20261225.json)和 [XHTTP-Client 的 4 个新增本机范例](../dev/release-materials/provenance/xrt-client-lessons-20261225.json)。[客户端计量复核](../dev/release-materials/provenance/xrt-client-cold-20261225.json)仍测得每次创建多 2 次分配。

[Windows 修复版全量运行](#2026-12-25-windows-x64-查询快照修复试用版)已通过全部 858 个程序的 JIT 和独立运行。手册中的 858 份源码 ZIP 均已与实际编译输入核对。857 个程序版的[动态调用复核](#2026-12-25-windows-查询缓冲区版动态调用复核)合并 849 个动态范例、627 项契约测试和六组专项，观察到 3,280 项函数声明，另有 9 项等价实现和 45 项无独立计数。计数包括库内调用。

[上一批 Windows 分配对照](#2026-12-25-windows-25-包-138-组性能对照)覆盖 25 包的 138 组操作，其中 93 组与手写 C 的分配计数相同，45 组仍有额外分配。[上一版](#2026-12-25-windows-856-个范例版性能复验)另测 16 组静态文件任务池操作。先前的[双平台分配对照](#2026-12-25-linux-与-windows-的-104-组分配对照)覆盖所有包的 104 组热调用。两端均有 73 组与手写 C 的分配计数相同，31 组仍有额外分配。

[858 程序版 Windows x64 试用入口](#2026-12-25-windows-x64-查询快照修复试用版)提供独立命令行包、本机 IDE 和离线手册。手册可[切换 Windows 和 Linux 命令](#2026-12-25-离线手册切换-windows-和-linux-命令)，并支持[直接从压缩包复验](#2026-12-25-直接复验试用包中的离线手册)。858 个程序和 12 个辅助文件全部通过 Windows 编译检查。每包各有一个范例通过 IDE 的编译运行检查，另测了[MQTT 负载重载](#2026-12-25-编辑器中的-mqtt-负载类型)、[查询缓冲区](#2026-12-25-编辑器中的查询缓冲区参数)和[重载补全](#2026-12-25-编辑器中的重载补全与签名选择)。[Linux x64 命令行试用包](#2026-12-26-linux-x64-查询快照修复试用版)含 858 个程序和 12 个辅助文件，全部通过编译检查。已验证 25 包联合导入、33 个代表范例和查询快照分配失败回归。较早的 Linux 853 程序版中，852 个程序的两种运行输出与 Windows 一致，1 个 XRUDP 范例失败。该范例已在源码中修复并单独完成双平台复验。[Windows 隔离升级](#2026-12-25-mqtt-缓冲区版的隔离升级复验)通过 55 个旧范例和 7 个包内范例。两平台组合运行、生命周期和性能仍在验证。正式运行包尚未切换。以下分批记录保留各自的版本、范围和结论。

## 上游基线

首批接入以远端 XRT `6e0bc21385900fb65de37a00012e2a8673c80d60` 为起点。2026-12-04 复核时，本地和远端主线均为 `8ff3dda72a75c44a2b47b8305e894cd1989cade3`，含 `xjwt` 的 PEM 格式回退修复和 `xoauth2` 的成功响应诊断修复。范围为 `extlibs` 中的 25 个独立产品。宿主使用的 XRT Core 和 `xruntime` 不计入接入数量。

[上游基线](../dev/extlibs/xrt-integration/upstream.json) 记录产品源码树 ID、模块清单、实现及声明头、许可证的 SHA-256，以及依赖和非 `implemented` 模块。校验读取 Git 对象里的原始字节，工作区未提交改动和换行设置不影响结果。接入某个产品前和交付前分别复核上游增量。

2026-12-06 复核远端 `f6084d31`，25 个扩展产品的源码树与基线一致。供应方 XRT Core 已变化。候选继续锁定实际使用的宿主 SDK，并在回执中单独记录上游原生测试使用的 Core。

2026-12-07 复核远端 `d93ac3ac`，相对上次复核，`xhttp` 的分配失败测试将分配器上下文保存至进程退出。当时的 25 个实现及声明头均与 12 月 4 日基线相同。

2026-12-14 将接入基线更新到本地和远端主线 `4dec969e`。相对 12 月 7 日，`xllm-session` 更新了大型检查点加载和快照恢复时的工具状态处理。其余 24 个实现头及所有产品的声明头、模块清单与许可证保持一致。宿主 SDK 版本以各次运行回执为准。

```powershell
python tools/snapshot_xrt_extlibs.py --xrt D:/GIT/xrt --ref ea48ba0e3248cf6500c05749dfbab00e20fc4053 --check
```

同日[在隔离目录重新生成 25 个产品的实现头和声明头](../dev/release-materials/provenance/xrt-extlibs-regeneration-20261214.json)。远端 `4dec969e` 的 50 个头文件均可逐字节复现。本地 `7ba052d3` 只有 `xwork` 的两个头文件与重生成结果不同，源码新增的 `XWORK_MCP_TRANSPORT_SSE` 和 `XWORK_MCP_TRANSPORT_LAN_HTTP` 尚未写入已提交的合并头。接入 `xwork` 前应复核届时的源码和合并头。

当日远端后来前进到 `3b99afa8`。[再次核验的回执](../dev/release-materials/provenance/xrt-extlibs-regeneration-3b99afa8-20261214.json)对照了 `4dec969e`、`3b99afa8` 和本地 `fc56d21c` 三份独立源码。后两份生成的 50 个产品头完全相同，只有 `xwork` 的实现头与声明头和各自 Git 中的文件不一致。其余 24 个产品的源码树和 48 个头都与接入基线一致。该比较不包括 Core，运行仍使用每份回执锁定的实际 SDK。

同日本地和远端已同步到 `9d278380`。[最新再生成回执](../dev/release-materials/provenance/xrt-extlibs-regeneration-9d278380-20261214.json)确认相对 `3b99afa8`，25 个扩展的源码和 50 个重生成头没有变化，Core 合并头已变化。`xwork` 仍有两份已提交的头与源码不符，单独保留差异清单。

当晚本地和远端同步到 `c15d9793`，已将[接入基线与声明索引更新至此版本](../dev/release-materials/provenance/xrt-extlibs-regeneration-c15d9793-20261214.json)。25 个产品的全部 50 个合并头可逐字节重建。相对 `4dec969e`，只有 xwork 的产品树、实现头与声明头变化。`xwork_mcp_transport` 增加 `XWORK_MCP_TRANSPORT_SSE` 和 `XWORK_MCP_TRANSPORT_LAN_HTTP`，所有函数签名、产品依赖和许可证不变。每份详细声明文件包含提交 ID，因此 25 项摘要都已刷新。Core 的模块清单另有更新，各候选包仍以实际编译时锁定的 SDK 为准。

随后本地和远端同步至 `cfeac8be`。[隔离重建回执](../dev/release-materials/provenance/xrt-extlibs-regeneration-cfeac8be-20261214.json)记录 25 个产品的 50 份头文件均与该版本的 Git 对象逐字节一致。产品源码树、依赖、模块清单和许可证与 `c15d9793` 一致。Core 的 TLS 实现和模块清单另有变化，本轮没有替换宿主 SDK。

当晚本地和远端同步至 `b9bf0c6d`，已更新接入基线和 25 项声明索引。[逐产品复核](../dev/release-materials/provenance/xrt-extlibs-regeneration-b9bf0c6d-20261214.json)确认 50 份合并头与干净重建的结果逐字节一致。相对 `c15d9793`，`xhttp` 的异步请求体显式要求 Future，`xrudp` 补充直接依赖检查，`xwork` 修正内部路径处理。三个产品的实现头发生变化，前两个的声明头也发生变化。去掉行号后，清单内的公开声明无变化。产品模块清单、依赖清单和许可证不变。Core 清单另有变化。

已同步 `xhttp` 的原始实现头。现有包显式启用了 `XRT_MODULE_FUTURE`。[Windows 和 Linux 源码验收](../dev/release-materials/provenance/xrt-xhttp-async-future-b9bf0c6d-20261214.json)使用 `7fb2b434` 和 `b9bf0c6d` 共有的头文件字节，覆盖读就绪、取消、数据源错误的 JIT 与独立 AOT，并检查手动撤掉 Future 特性时是否拒绝编译。此前的原生交付记录仍只证明各自锁定的版本。

随后将接入基线更新至本地 `9a169026`，当时远端 `2c8fe835` 与其在 25 个产品上相同。[隔离重建回执](../dev/release-materials/provenance/xrt-extlibs-regeneration-9a169026-20261214.json)确认全部 50 份头文件均可重建。相对 `b9bf0c6d`，扩展目录仅更新了 `xmqtt` 的日志线程故障测试与 `xredis` 的事务配置初始化测试。Core 模块清单另有变化，原生包使用的宿主 SDK 仍按各自回执核对。

2026-12-15 本地和远端同步至 `0eb65f0e`。[隔离重建回执](../dev/release-materials/provenance/xrt-extlibs-regeneration-0eb65f0e-20261215.json)核对了全部 50 份头文件。相对 `9a169026`，`xacme` 调整首次本地握手的测试超时，`xredis` 等待 Sentinel 退出 TILT 后再计时。25 个扩展的实现头、声明头、模块清单和许可证保持一致。Core 模块清单有变动。回执中的 `snapshotSha256` 对应按键排序的外部 `committed.json`，与仓库的 `upstream.json` 逐项比较后内容一致。

复核命令需要新的外部目录。工具先在 `baselineChanges` 中列出两份提交间的源码、清单、许可证和声明变化，再将同一提交的 Git 归档和重新生成结果比较，写入 `differences`。后一项有声明差异时额外生成逐项清单。退出码 0 表示本次生成可复现，2 表示生成结果与归档存在差异，1 表示检查未完成。

```powershell
python tools/check_xrt_extlib_regeneration.py --xrt D:/GIT/xrt --ref 3c6b7c93971ab8439a22a3662d5805a19c2992d5 --out F:/xlang-acceptance/recheck-3c6b7c93
```

2026-12-15 按本地 XRT `56bbc31e` 更新基线。复核时远端为 `e8f84ee3`。与 `0eb65f0e` 相比，扩展树只有 `xredis` 的两份 Sentinel 互通脚本调整了监听端口区间。[隔离重建回执](../dev/release-materials/provenance/xrt-extlibs-regeneration-56bbc31e-20261215.json)确认 25 对实现头和声明头均与新提交一致。模块清单和许可证未变。外部验收目录中的 `committed.json` 与仓库的 `upstream.json` 逐项相同。

2026-12-16 更新至 XRT `3c6b7c93`。本地复核 `3c6b7c93` 和远端复核 `3c6b7c93` 的 25 个扩展树一致。[隔离重建回执](../dev/release-materials/provenance/xrt-extlibs-regeneration-3c6b7c93-20261216.json)确认 50 份产品头均可逐字节复现。相对 `56bbc31e`，只有 XWORK 的源码树和实现头变化。所有声明头、产品模块清单和许可证保持一致。XACME 和 XMQTT 同步来源版本，产品代码未变。上游 Core 清单另有变化，已交付的 SDK 和历史回执保持原样。

[工具批次回滚测试](../dev/release-materials/provenance/xrt-xwork-batch-rollback-20261216.json)对两个工具调用的条目数组注入分配失败。原版在 Linux 清理时异常退出。XWORK 现在先检查分配结果，成功后才登记条目数。Windows 和 Linux 分别运行三轮 `test_single_xwork_mdo --tool-schedule`，每轮 17 项通过。检查包括返回内存不足诊断、避免提前调用权限查询、复用原代理重试以及保留并行执行时的结果顺序。本次验证范围为原生调度和 25 个源码包，语言层批次规划仍待接入。

2026-12-18 同步本地 XRT `cf0573f9`。[隔离重生成记录](../dev/release-materials/provenance/xrt-extlibs-regeneration-cf0573f9-20261218.json)核对 25 个产品、50 个合并头。相对 3c6b7c93，仅 XWORK 的产品树及实现头发生变化，包含 12c4ab09 修复的子智能体技能复制失败时工具名泄漏。全部声明头、许可证和模块清单保持一致。XACME 和 XMQTT 的来源记录及 25 项含版本号的声明摘要已更新。历史验收使用的 Core 2.0.0 保留原记录，本轮 Windows 宿主为 Core 2.1.0。

2026-12-19 同步本地 XRT `0f39bb93`。Linux GCC 12.2 在 `-O2 -Wall -Wextra -Werror` 下构建 XRUDP 时，报告会话输入可能读取未初始化的发送状态。上游在同一段逻辑中检查接收和发送状态查询，失败时走既有的内部错误处理。Windows `rudp_session` 模块化和单头版共 4 项通过。[隔离重生成记录](../dev/release-materials/provenance/xrt-extlibs-regeneration-0f39bb93-20261219.json)核对 50 份头文件，只有 XRUDP 产品树和实现头相对 `cf0573f9` 变化。所有声明头、许可证和模块清单未变。25 份声明摘要随提交号刷新。原始测试和重生成日志在 `build/xrt25/tp19/rudp/`。

2026-12-20 同步本地 XRT `68c06d54`。[隔离重生成和原生回归记录](../dev/release-materials/provenance/xrt-extlibs-regeneration-68c06d54-20261220.json)核对 25 个产品的 50 份头文件。相对 `0f39bb93`，XSSH 仅调整一个流测试，XHTTP 实现修复了路径归一化时精确大小缓冲区写入失败的问题，并显式初始化字段，消除 GCC 12 优化构建中的两处警告。声明头均未变化。Core 模块清单有更新，实际宿主仍以各次回执为准。

Windows 复现路径问题后，URL、Link 与查询参数 15 项通过，Accept 和多段范围 6 项通过。Linux x64 QEMU 同样复现路径问题，修复后 URL 与 Link 13 项通过，另有 4 项字段用例通过，优化构建覆盖 719 个 XHTTP 符号。同步更新 XACME 的来源、API 映射版本号和 XMQTT 的检查点来源。

2026-12-21 同步本地 XRT `c9c871d6`。[重生成与回归记录](../dev/release-materials/provenance/xrt-xllm-transport-20261221.json)核对了 25 个包的全部 50 份头文件。相对 `68c06d54`，只有 XLLM 的产品树和实现头变化。公开声明、模块清单和许可证保持一致。XACME 的来源、API 映射与 XMQTT 的检查点来源已核实并更新版本号。

## 检查源码包和内置版本

2026-12-16 复核 XRT 本地 `3efaec58` 和远端 `f69f5f92`。相对 `56bbc31e`，25 个产品的源码树、成对单头、模块清单和许可证均未变。核心模块清单多出一项内存测试，继续使用已验证的扩展基线。

在仓库根目录运行 `python -B tools/check_xrt_package_inputs.py --xrt ../xrt`。工具读取指定提交的 Git 对象，复算声明清单，检查 25 个源码包、依赖版本和 ABI、示例入口、测试文件、许可证及独立快照。添加 `--compiler-stamp <路径>` 可核对本机编译器的 `tcc_builtin_resources.c.stamp.json` 及其源文件，确认内置 XACME 头与包内版本相同。使用 `--out <新文件>` 保存逐包结果。运行 `python -B tools/test_check_xrt_package_inputs.py` 验证错误输入会被拒绝。

- 两种 Git 换行设置下的 Windows 归档及 Linux 解包均通过。为七个包补齐了原始字节保留规则。20 条语言包依赖的版本和 ABI 全部匹配。清单中的 272 个顶层示例文件、494 个测试文件仅按路径计数，运行结果见各产品回执。
- 上游清单和语言包的依赖分别记录。`xoauth2` 的 OIDC 组合涉及 `xjwt`，`xws-server` 与 `xws-client` 有互通用例。两者的基础包均不强制加载这些对端。`xwork` 显式列出联接所需的 `xhttp`、`xhttp-policy` 和 `xllm`。
- [XMQTT 检查点复核](../dev/release-materials/provenance/xrt-xmqtt-checkpoint-refresh-20261216.json)对齐两份上游示例的版本记录。读取同步测试在每次创建线程前重置标志。Windows 和 Linux 各复核 43 份输入报告，重跑 33 个独立程序，并验证 10 个下游共享模块各调用两次、完成清理并卸载。静态 JIT 对线程局部存储仍按预期拒绝。

## 按声明核对接入范围

[逐字段复核](../dev/release-materials/provenance/xrt-extlibs-fields-cfeac8be-20261214.json)把 4,463 条字段声明展开为 5,182 个成员。其中 319 条声明含多个成员，涉及 `xllm-session`、`xmqtt`、`xredis`、`xrpc`、`xrudp` 和 `xtp`。通用 C 检查现在逐个核对同一条声明中各字段的类型与偏移，并能识别匿名联合体中直接可见的成员和多维数组。计数涵盖预处理前的声明分支，各产品的编译、运行与交付仍分别记录。

[声明清单](../dev/extlibs/xrt-integration/declarations.json) 按产品记录预处理前的声明数量和详细清单的 SHA-256。基线含 3,331 处公开函数声明，按产品内函数名去重后合计 3,330 个。`xacme` 的 `xrtAcmeGrantUnit` 有两处声明。另有 116 个回调类型名和 87 个直接声明为函数指针的结构字段。使用回调类型的普通字段保留在结构声明里。

以下命令从锁定的 Git 对象重建详细清单，每个产品生成一个 JSON 文件。文件包含声明、字段、枚举成员、宏、所在行和条件编译分支。查看同名项时要检查所有分支。内联函数单列，其中可能包含内部辅助函数。详细文件保存在仓库外。

```powershell
python tools/inventory_xrt_extlibs.py --xrt D:/GIT/xrt --check --details "$env:TEMP/xrt-declarations-c15d9793"
```

[六个候选包的符号对照](../dev/release-materials/provenance/xrt-http-ws-exports-20261214.json) 逐名比较 Windows 和 Linux 的动态导出与静态归档。四次比较的结果一致。下表只统计与公开函数声明同名的符号。类型、行为、语言层覆盖和实际交付分别验收。

| 产品 | 声明函数名 | 候选包匹配数 | 尚未导出的范围 |
| --- | ---: | ---: | --- |
| `xhttp` | 719 | 605 | 114 个，涉及结构化字段、Link、Forwarded、Via 等 |
| `xhttp-policy` | 134 | 94 | 40 个，涉及 Digest 会话、重放检查、校验等 |
| `xhttp-client` | 87 | 87 | 无 |
| `xhttp-server` | 141 | 141 | 无 |
| `xws` | 68 | 68 | 无 |
| `xws-server` | 14 | 14 | 无 |

### 从原生导出核对到 xlang 方法

#### 2026-12-16 静态资源的路径与响应

[静态资源验收回执](../dev/release-materials/provenance/xrt-xhttp-static-response-candidate-20261216.json)更新了两端逐函数、字段和常量的核对结果。在 141 个上游函数中，36 个有常规映射，25 个有限制，3 个由适配层内部使用，77 个仍待映射。对应候选包见 [xhttp-server 教程](../lib/bindings/xhttp-server/README.md)。本轮的四步示例覆盖[相对路径](../lib/bindings/xhttp-server/examples/static_path.xl)、[写入缓冲区](../lib/bindings/xhttp-server/examples/static_buffer.xl)、[范围计划](../lib/bindings/xhttp-server/examples/static_range.xl)和[响应字段](../lib/bindings/xhttp-server/examples/static_response.xl)。这些接口只处理 HTTP 语义，静态文件打开和正文移交仍待接入。

`HttpStaticPath.measure` 只查询长度。`writeInto` 对空缓冲区和其他短缓冲区采用同一规则，命中时抛错并保持原始字节。路径长度不含结尾的零字节。`HttpStaticPlan.build` 复用 `xhttp` 的请求头、实体信息和范围记录。`HttpStaticResponse` 只在同步访问函数内借用工作区。路径和响应短写都需要先测量才能在语言层拿到所需长度。

每端源码包和解包后的安装包合计通过 94 次 JIT、93 次独立程序执行，新增六项用例又独立复跑 72 次。各有四个下游模块完成两次调用和实际卸载。先前的 Windows 安装包曾在自动链接 JIT 运行 HTTPS 用例时无输出结束。与前版交替复跑 24 次、首次安装包整套重跑和修正后的双端验收均通过。首次结束的原因仍未查明，独立记录在回执的 `windowsTlsIncident`。

使用 `tools/check_xhttp_server_bench.py --workload static` 可对照同一进程映像中的手写 C。复用输入并只检查响应标量时，直接写路径、计算单段范围计划及生成响应的额外堆分配中位数都为 0。创建路径对象、读取独立字节并关闭比 C 多 4 次分配。上述基准不含打开文件和发送响应。工作区固定、回调进入与退出、借用检查以及错误处理仍有成本。

#### 2026-12-16 离线路由索引

[本轮回执](../dev/release-materials/provenance/xrt-xhttp-router-index-candidate-20261216.json)中，`platforms.win.surface` 和 `platforms.linux.surface` 分别记录两个平台的 141 个函数。29 个已有常规映射，23 个有使用范围或返回类型限制，3 个只在适配代码内部使用，86 个仍待映射。语言层新增 9 个状态值和 2 个标志。两端 GCC 都拒绝了 13 项有意改错的 ABI 断言。

[单个路径模板](../lib/bindings/xhttp-server/examples/route_pattern.xl)、[冻结索引](../lib/bindings/xhttp-server/examples/route_index.xl)和[枚举方法](../lib/bindings/xhttp-server/examples/route_methods.xl)可依次离线运行。`HttpRoute` 和 `HttpRouter` 复用原生匹配器，保留容量不足时的数量、已命中路由、HEAD 回退和方法不允许等结果。路由编号只用作不透明整数。索引属于创建线程，参数和方法列表仅在同步访问函数内有效。

每端源码包和还原安装包合计通过 70 次 JIT、69 次独立程序运行及 60 次新增用例复跑。两项契约程序分别生成静态、动态链接的共享库，各调用两次并验证卸载。故障用例覆盖注册和冻结失败、输出分配失败、回调抛错、回调内关闭与过期视图访问。

`tools/check_xhttp_server_bench.py --workload index` 在同一独立程序中比较 xlang 和手写 C。每端每种链接方式各做 11 对测试，每进程测首次和随后 1000 次调用。模板校验和未命中时额外分配中位数为 0。索引生命周期多 2 次，返回方法与模板多 6 次，再读取一个参数共多 7 次，枚举并读出两个方法多 2 次。各组完整参数查询的热路径中位数为 xlang 2.81 至 12.59 微秒、C 0.23 至 0.29 微秒。计时包含校验且与其他验收任务重叠，结果只适用于这组用例。

#### 此前的流式路由核对

[流式路由回执](../dev/release-materials/provenance/xrt-xhttp-server-stream-routes-candidate-20261214.json)中的 `mapping` 记录了 `xhttp-server` 的 141 个函数。21 个有常规映射，19 个有使用范围或返回类型的限制，3 个只供适配代码内部使用，98 个尚未映射。[上一版逐项清单](../dev/release-materials/provenance/xrt-xhttp-server-surface-20261214.json)可用于比较本次变化。比如 `localPort` 只返回本机地址中的端口。带响应头的 `reply` 内部调用 `xrtHttpConnRespond`，调用方还不能传入自己的 `HttpReply`。

Windows 的 GCC 已对照上游声明头检查候选包的 141 个函数、8 个别名、6 个回调类型、41 个结构或枚举、111 个结构字段（含 7 个函数指针字段）、112 个枚举值和 6 个宏。语言层公开其中 36 个枚举值，另公开来自 `xhttp` 的 4 种正文策略。构建还校验 3 个来自 Core 的结果常量。11 项故意改错的编译测试均被拒绝，其中一项交换了请求超时和空闲超时的编号。运行和交付状态仍按各自回执核对。

复查时用 `$sdk` 指向含 `xrt.h` 的配套 SDK，`$packages` 指向已安装同一版 `xhttp` 和 `xhttp-server` 的候选树 `extlibs` 目录，输出到新目录。生成的 `surface.c` 可查看每条类型、偏移和取值断言。

```powershell
python tools/check_xhttp_server_surface.py --xrt D:/GIT/xrt --sdk $sdk --package-root $packages --out "$env:TEMP/xhttp-server-surface"
```

### 2026-12-16 双平台路由复验

[四包路由回执](../dev/release-materials/provenance/xrt-xhttp-server-routes-candidate-20261216.json)分别记录 Windows 和 Linux x64 上从归档恢复的 `xhttp`、`xhttp-server`、`xws` 和 `xws-server`。本轮重新核对了服务端全部 141 个函数的声明与语言映射分类。两端各拒绝 12 项有意改错的 ABI 探针，覆盖指针层级、回调、字段偏移、枚举与继承的正文策略。

每端的两个服务端安装包共通过 79 次 JIT 和 77 次独立程序运行。六项路由用例在两种链接方式下分别生成下游共享库，每个库调用两次并确认其自身和相应依赖均已卸载。回环测试包括回调异常、暂停后继续、握手超时、证书选择、会话恢复和同端口 HTTPS 与 WSS。下方的工作线程退出问题单独验收。

默认构建会把 `xhttp/native/server.c` 等源文件编入归档。用 `--xhttp-build` 指向本次 `stage_xhttp_native.py` 输出的 `build.json`，让测试和计时工具核对源文件、SDK、两种清单及实际库文件。使用 `--source-adapters` 构建时保留 C 源码，可省略此参数。下面假定四个包已安装到同一测试 SDK，`$xl` 为该 SDK 的命令行程序，`$reports` 为开发侧构建输出目录。

```powershell
$xhttpBuild = Join-Path $reports "build-xhttp/build.json"
python tools/check_xhttp_server.py --xl $xl --xhttp-build $xhttpBuild --out "$reports/check-http-server"
python tools/check_xws_server.py --xl $xl --xhttp-build $xhttpBuild --out "$reports/check-ws-server"
```

本轮对照中，三种流式正文操作的稳态堆分配中位数与手写 C 相同，耗时中位数为 C 的 1.00 至 1.22 倍。固定证书和证书选择器两种 HTTPS 路由每次请求均多 3 次分配。WebSocket 路由注册多 11 次，实际分派约多 3 次。计时期间有其他编译和测试进程运行，原始范围与首次调用开销见回执。

### 在请求回调中创建 HttpReply 的退出问题

以下为早期故障记录。修复后通过了[双平台复验](#2026-12-21-linux-http-迁移和双平台工作线程退出复验)和[Windows 重建复验](#2026-12-27-xhttp-server-原生构建前检查)。

2026-12-21 复测通过。使用配套核心和新原生包重跑下方原始程序，Windows 和 Linux x86_64 各 12 次均出现完成标记并正常退出。下方的超时描述保留为历史记录，复测未单独定位哪次修改消除了超时。详见[复测结果](../dev/release-materials/provenance/xrt-linux-http-20261221.json)。

Windows 上的[最小复现](../dev/extlibs/xrt-integration/xhttp-server-reply-20261214/worker.xl) 在回调内创建并关闭一个 `HttpReply`，实际的 202 响应由 `connection.reply` 发出。客户端收到正文，服务关停且 `engine.wait` 成功后，程序打印完成标志，进程仍未退出。静态与动态 JIT、独立 AOT 均可复现。移除这两行或将它们移到主线程，四种组合均正常退出。

在独立副本中观察回调线程的待清理视图，计数由 0 增至 1，两个对照组均保持为 0。这里需要继续核对创建线程退出前的清理时机。`HttpReply` 有调用作用域和字段视图，不能沿用只适用于无依赖资源的跨线程释放标记。[诊断回执](../dev/release-materials/provenance/xrt-xhttp-server-reply-retirement-20261214.json)

2026-12-16 复验时，Windows 和 Linux 的静态及动态 JIT、独立程序各四种组合均在 25 秒后超时。两端的八次对照运行各自正常退出。Linux 重定向输出时没有读到完成标志。用 `stdbuf -oL` 重跑同一静态独立程序时读到了完成标志，随后仍超时。

复查脚本为三个程序分别验证完成标志和进程退出状态。任一程序超时或未完成都会返回非零。此项独立于通过的路由回归。

```powershell
python dev/extlibs/xrt-integration/xhttp-server-reply-20261214/check.py --xl $xl --out "$env:TEMP/xhttp-reply-exit"
```

## 产品与首轮工作顺序

独立范例按 [Windows 938 第三版 SSE 修订包的安装清单](../dev/release-materials/provenance/xrt-trial938-windows-r3-sse1-20261231.json)统计，排除 12 个辅助文件。函数声明按包内名称去重，跨包共用的声明在各自产品下列出。[分配一致](#2026-12-31-windows-sse-修订包的-278-组性能对照)显示 XRT 分配与重分配两项热调用中位数均与 C 相同的组数及实测组数。按热调用中位数统计为 202/278，要求每对首次和热调用均一致时为 201/278。每种链接方式单独计数。当前 25 个包的 `src`、`test`、`bench` 目录分别有 183、1,129、213 个 `.xl` 文件，包含辅助代码。表中已计入 XCRON 调度器、[复用已准备回调的对照](#2026-12-29-xcron-准备和重复注册的成本)和 XHTTP-Server 的 50 组测试。

总表采用 XRT `95e72a2e` 对应的 Windows SSE 修订包。使用 `python tools/check_xrt_progress.py --trial-inventory` 可按打包时的 Git 版本和摘要复核声明。

声明清单与候选包版本一致时，用 `python tools/check_xrt_progress.py` 对照[总表性能记录](../dev/release-materials/provenance/xrt-bench-938-windows-r3-sse1-20261231.json)核对安装树、声明清单和性能场景。首页的主线数量按登记了预期输出的程序统计，包含原生 MQTT 范例，排除辅助文件。新增范例后用 `--write` 刷新首页、分配汇总和表格。工具还核对编译器、运行库及每组首次和热调用的分配差异记录。只有切换实测版本时才更新总表性能链接。用 `--benchmark` 可以单独指定报告，历史记录保持原样。

核对 ZIP 或 tar 包时，`tools/check_xrt_portable.py` 还会检查 HTTP 和 WebSocket 系列 8 个原生包。检查工具根据各包生成的头文件，逐项核对所用的 XRT 版本以及直接和间接依赖的实现头。只有运行目录、没有 SDK 时，8 个包记录的 SDK 指纹仍须一致。例如，更新 XHTTP-Server 后需要一起重建 XWS-Server，即便两包的接口声明没有变化。归档检查不能代替运行验证。

核对归档与源码时，可在 `python tools/check_xrt_portable.py` 的归档参数后加 `--example-checkout .`。在对应版本的 xlang 仓库根目录运行。检查覆盖 25 个包的范例及辅助文件，包括 XMQTT 的原生范例和标准库教学证书。[核对范围与验证结果](#2026-12-29-归档与仓库范例对照)

依赖列表示上游声明的产品清单关系。构建时按所选模块的 `depends` 求实际闭包。例如 `xoauth2` 的 OIDC 模块使用 `xjwt`，`xtp` 的 WebSocket 和 XRUDP 传输模块各有自己的依赖。

| 批次 | 产品文档 | 上游扩展依赖 | 函数声明 | 独立范例 | 分配一致 | 接入与验收记录 |
| --- | --- | --- | ---: | ---: | ---: | --- |
| 1 | [xjwt](../lib/bindings/xjwt/README.md) |  | 24 | 10 | 4/4 | 候选覆盖 24 个函数。[6 个离线范例和 5 项契约测试](../dev/release-materials/provenance/xrt-xjwt-lessons-20261221.json)已在 Windows 和 Linux 验证源码、自动选择、静态和动态包。新增[第七个公钥复用范例和分配对照](../dev/release-materials/provenance/xrt-xjwt-reuse-20261221.json)。创建受管对象仍有附加分配，正式交付待完成 |
| 1 | [xoauth2](../lib/bindings/xoauth2/README.md) | `xjwt` | 27 | 13 | 4/6 | 27/27 个函数、34 条语言签名和 14 个常量已核对。覆盖自定义回调、独立传输、回环与模拟微信资料。在线服务商、性能差距和正式交付待验收。[传输和回调验收记录](../dev/release-materials/provenance/xrt-xoauth2-transport-candidate-20261220.json) |
| 1 | [xacme](../lib/bindings/xacme/README.md) |  | 43 | 9 | 3/4 | 已核对 43 个函数和 38 个常量。[九个范例](../lib/bindings/xacme/examples/README.md)中有八个可以直接离线运行。新增[按名称查询](#2026-12-28-xacme-按名称查找-dns-服务商)需要新版常驻组件。Windows 和 Linux 均通过[源码包与默认安装包验收](../dev/release-materials/provenance/xrt-xacme-offline-20261221.json)。独立原生变体、额外分配与交付待处理 |
| 2 | [xhttp](../lib/bindings/xhttp/README.md) |  | 719 | 105 | 30/50 | [刷新查询快照](../lib/bindings/xhttp/examples/refresh_query_snapshot.xl)、[定位查询快照](../lib/bindings/xhttp/examples/read_query_snapshot.xl)、[在缓冲区解码表单](../lib/bindings/xhttp/examples/form_in_place.xl)、[编辑请求头与 Trailer](../lib/bindings/xhttp/examples/edit_request_fields.xl)、[复用查询备份](../lib/bindings/xhttp/examples/reuse_query_snapshot.xl)、[复用查询缓冲区](../lib/bindings/xhttp/examples/query_buffer.xl)和[混合读取查询字段](../lib/bindings/xhttp/examples/query_mixed_fields.xl)。719/719 个原生函数导出并可从公开语言接口静态追踪。覆盖结构化字段、Link、Via、Forwarded、Cookie、SSE、消息准备与正文移交等。已验证[定长正文填充回调](../dev/release-materials/provenance/xrt-xhttp-body-fill-20261221.json)。支持[按需生成和重放正文](../dev/release-materials/provenance/xrt-xhttp-body-source-20261221.json)。完整行为、成本和旧包迁移仍待验收。[消息与正文验收记录](../dev/release-materials/provenance/xrt-xhttp-message-candidate-20261220.json) |
| 2 | [xhttp-policy](../lib/bindings/xhttp-policy/README.md) | `xhttp` | 135 | 25 | 4/4 | 135/135 个原生函数导出并可从公开语言接口静态追踪。覆盖重定向、重试、Cookie Jar、缓存决策、验证、失效、范围片段、内存存储、只读视图、[自定义缓存后端](../dev/release-materials/provenance/xrt-xhttp-policy-custom-cache-20261221.json)和 Digest。已验证[公共后缀回调与最后一次释放](../dev/release-materials/provenance/xrt-cookie-jar-owned-20261221.json)，[回调开销](../dev/release-materials/provenance/xrt-cookie-domain-20261221.json)仍待优化。[策略与缓存验收记录](../dev/release-materials/provenance/xrt-xhttp-policy-digest-candidate-20261220.json) |
| 2 | [xhttp-client](../lib/bindings/xhttp-client/README.md) | `xhttp`, `xhttp-policy` | 87 | 25 | 6/10 | 87/87 个原生函数可从公开语言接口静态追踪。覆盖 HTTP、HTTPS、连接池、重试、缓存、异步正文和响应、SSE、共享解析器、Worker 借用和升级后的 TCP/TLS 流调用。[按需生成的 PUT 正文](../lib/bindings/xhttp-client/test/generated_retry.xl)已通过重试验证。另有 [SSE 暂停与重连范例](../lib/bindings/xhttp-client/README.md#sse-暂停和断线重连)。旧包迁移和完整性能验收待完成。[客户端验收记录](../dev/release-materials/provenance/xrt-xhttp-client-stream-candidate-20261220.json) |
| 2 | [xhttp-server](../lib/bindings/xhttp-server/README.md) | `xhttp` | 141 | 66 | 34/50 | Windows 和 Linux 的动态库和静态归档包含全部 141 个上游入口。[静态资源协议处理](../dev/release-materials/provenance/xrt-xhttp-static-response-candidate-20261216.json)已支持路径、范围计划和响应字段。[离线路由索引](../dev/release-materials/provenance/xrt-xhttp-router-index-candidate-20261216.json)已支持单模板匹配、参数捕获、方法查询和冻结索引。已支持多端点共用的[监听和 TCP 选项](../dev/release-materials/provenance/xrt-xhttp-server-listen-20261221.json)。语言候选支持[多端点 HTTP/HTTPS](../dev/release-materials/provenance/xrt-xhttp-server-endpoints-20261221.json)、缓冲请求、固定正文响应、请求引用移交、关停与统计。`HttpServerRouter` 已支持注册完整请求处理函数、读取原始路径参数、冻结和启动明文服务。`startTls` 以及 `routeEvents` 的请求头决策、正文分块、完整请求和释放回调已通过 Windows 和 Linux 验收。已验证默认 404、405、OPTIONS、异常响应和回调引用释放。复用连接的回环测试中，普通缓冲路由每个请求比分发到手写 C 处理函数多 3 次分配。已支持[连接观察、原始响应和 SSE](../dev/release-materials/provenance/xrt-xhttp-server-wire-candidate-20261220.json)。已支持[虚拟主机、路由中间件及最终响应](../dev/release-materials/provenance/xrt-xhttp-server-mux-candidate-20261220.json)。已支持[压缩协商和静态响应转换](../dev/release-materials/provenance/xrt-xhttp-server-compress-candidate-20261221.json)。已支持[从目录根打开静态资源](../dev/release-materials/provenance/xrt-xhttp-server-files-candidate-20261221.json)。已支持[异步文件响应和发送](../dev/release-materials/provenance/xrt-xhttp-server-future-candidate-20261221.json)、[直接提交文件和站点响应 Future](../dev/release-materials/provenance/xrt-http-submit-20261222.json)。已支持[静态站点和异步首页查找](../dev/release-materials/provenance/xrt-xhttp-server-mount-candidate-20261221.json)。已支持[升级后的 TCP 和 TLS 连接移交](../dev/release-materials/provenance/xrt-xhttp-server-tunnel-candidate-20261221.json)。已支持[暂停后跨线程恢复接收与关闭连接](../dev/release-materials/provenance/xrt-xhttp-server-resume-20261221.json)。已支持[以值返回本地和对端地址](../dev/release-materials/provenance/xrt-xhttp-server-address-20261221.json)。[调用路径复核](../dev/release-materials/provenance/xrt-xhttp-server-event-reply-20261221.json)、[短缓冲区重试](../dev/release-materials/provenance/xrt-http-static-retry-20261222.json)、[独立监听配置](../dev/release-materials/provenance/xrt-http-listeners-20261222.json)、[默认事件响应](../dev/release-materials/provenance/xrt-http-default-events-20261222.json)、[独立连接引用](../dev/release-materials/provenance/xrt-http-connection-ref-20261222.json)、[请求和服务引用](../dev/release-materials/provenance/xrt-http-request-ref-20261222.json)、[结构化错误](../dev/release-materials/provenance/xrt-http-service-errors-20261222.json)、[路由参数](../dev/release-materials/provenance/xrt-http-route-captures-20261222.json)、[静态站点默认值](../dev/release-materials/provenance/xrt-http-mount-defaults-20261222.json)、[泛型路由表](../dev/release-materials/provenance/xrt-http-route-values-20261222.json)、[路径输入](../dev/release-materials/provenance/xrt-http-route-input-20261222.json)、[网络引用与统计](../dev/release-materials/provenance/xrt-http-network-reference-20261222.json)等路径已纳入[入口核对](../dev/release-materials/provenance/xrt-http-surface-routes-20261229.json)。其中 115 个已映射、15 个受限、3 个由绑定内部初始化、8 个通过等价入口实现。已支持[服务级事件和自定义回退](../dev/release-materials/provenance/xrt-xhttp-server-events-20261221.json)。 [HTTPS 候选回执](../dev/release-materials/provenance/xrt-xhttp-server-tls-candidate-20261206.json) · [路由验收及 WebSocket 复核](../dev/release-materials/provenance/xrt-xhttp-server-router-candidate-20261214.json) · [HTTPS 与 WSS 路由回执](../dev/release-materials/provenance/xrt-xhttp-server-router-tls-candidate-20261214.json) · [流式路由回执](../dev/release-materials/provenance/xrt-xhttp-server-stream-routes-candidate-20261214.json) |
| 2 | [xws](../lib/bindings/xws/README.md) |  | 68 | 15 | 6/6 | 双平台静态和动态候选含全部 68 个原生入口。语言层覆盖连接配置、消息与关闭回调视图、文本和二进制 Future、排空、关停、Worker 回调内的普通及压缩分片 Writer 和连续 `Buffer` 的所有权移交。已补齐控制帧、连接观察、不可变 `bytes` 引用发送和已验证 HTTP 升级的传输接管。静态追踪覆盖 68/68，含 2 个从客户端调用的入口。[普通与压缩发送可直接使用 NetBytes 区间](../dev/release-materials/provenance/xrt-ws-net-bytes-20261222.json)。任意外部流和跨回调 Writer 仍有限制。[传输回执](../dev/release-materials/provenance/xrt-xws-transport-candidate-20261220.json) [连接配置回执](../dev/release-materials/provenance/xrt-xws-native-config-candidate-20261206.json) · [分片 Writer 回执](../dev/release-materials/provenance/xrt-xws-writer-candidate-20261207.json) · [Buffer 移交回执](../dev/release-materials/provenance/xrt-xws-take-candidate-20261207.json) |
| 2 | [xws-client](../lib/bindings/xws-client/README.md) | `xws`, `xhttp-client` | 17 | 8 | 4/6 | 17/17 个原生函数可从公开语言接口静态追踪。支持接管已升级的 TCP/TLS 流、WS/WSS、URL 和自定义请求、握手校验、回调、Future、同步连接和连接与响应的独立移交。结果句柄有额外分配。[客户端验收记录](../dev/release-materials/provenance/xrt-xws-client-future-candidate-20261220.json) |
| 2 | [xws-group](../lib/bindings/xws-group/README.md) | `xws` | 38 | 8 | 8/8 | [顺序访问广播结果](../lib/bindings/xws-group/examples/inspect_results.xl)。双平台候选覆盖 38 个原生入口。类型化语言层覆盖组成员、稳定快照、复制广播、控制帧、逐槽结果、等待与取消。真实回环广播、部分拒绝和取消通过双平台 JIT 与独立 AOT，静态和动态示例通过恢复安装包后的复核。已接入三项共享引用广播，静态追踪覆盖 38/38。快照和广播仍有附加分配。[共享引用回执](../dev/release-materials/provenance/xrt-xws-transport-candidate-20261220.json) [组管理候选回执](../dev/release-materials/provenance/xrt-xws-group-candidate-20261207.json) |
| 2 | [xws-server](../lib/bindings/xws-server/README.md) | `xws`, `xhttp-server`（传递依赖 `xhttp`） | 14 | 9 | 11/16 | 双平台候选提供 14 个原生入口。语言层已验证配置、握手检查、拒绝响应、回调式 Upgrade、预校验提交、附加响应头、101 Reply 和自定义压缩策略。回环验收覆盖早到帧、TLS、策略拒绝和异常，以及用修改后的窗口压缩和解压消息。候选编译器按包声明的依赖排列静态归档。Windows 和 Linux 的静态与动态 JIT 均实跑两种导入顺序，压缩窗口示例输出一致。上游清单中的 `xws-client` 供集成测试使用。`Server.upgradeAsync` 可在请求 Worker 提交，交给等待线程后只取走一次连接。两端已验证取消、结果丢弃和分配失败回滚。四组回环对照的稳态分配次数中位数比手写 C 多 6.46 至 6.71 次。`Server.route` 已对接 `HttpServerRouter`，支持 Origin、授权和连接事件。14 个原生函数中，13 个已有完整候选映射。可在取走连接前[读取值快照或在回调中观察](../dev/release-materials/provenance/xrt-xws-preview-20261221.json)。Future 暂未接入消息事件。 [基础候选](../dev/release-materials/provenance/xrt-xws-server-candidate-20261207.json) · [预校验提交回执](../dev/release-materials/provenance/xrt-xws-server-accept-candidate-20261207.json) · [压缩策略回执](../dev/release-materials/provenance/xrt-xws-server-deflate-candidate-20261208.json) · [静态归档顺序回执](../dev/release-materials/provenance/xrt-xws-server-static-order-candidate-20261208.json) · [Future 接口、验收与性能回执](../dev/release-materials/provenance/xrt-xws-server-future-candidate-20261214.json) · [固定路由回执](../dev/release-materials/provenance/xrt-xws-server-routes-candidate-20261214.json) |
| 3 | [xmail](../lib/bindings/xmail/README.md) |  | 89 | 32 | 12/18 | 候选映射 89/89 个函数。[逐段读取位置](../lib/bindings/xmail/examples/list_part_ranges.xl) · [MIME 分段汇总](../lib/bindings/xmail/examples/inspect_multipart.xl)。可[直接读取字段偏移与长度](../lib/bindings/xmail/examples/inspect_message.xl)。已接入 22 个缓冲区写入接口及[网络配置初始化和校验](#2026-12-19-xmail-网络配置)。耗时、体积和交付仍待验收。[传输宿主已验证](#2026-12-19-邮件传输宿主) · [写入回执](../dev/release-materials/provenance/xrt-mail-writers-candidate-20261219.json) |
| 3 | [ximap](../lib/bindings/ximap/README.md) | `xmail` | 101 | 29 | 4/4 | 候选映射 101/101 个函数。支持登录、TLS、邮箱操作、IDLE、正文、MIME 树、上传与压缩。[会话验收](#2026-12-19-ximap-会话与邮箱) · [写入回执](../dev/release-materials/provenance/xrt-mail-writers-candidate-20261219.json) |
| 3 | [xpop3](../lib/bindings/xpop3/README.md) | `xmail` | 47 | 13 | 4/4 | 候选映射 47/47 个函数。支持直接 TLS、STLS、登录、列表、多行响应、流式收信和 MIME 树。性能、外部互通和交付待验收。[会话复验](#2026-12-19-xpop3-会话与收信) |
| 3 | [xsmtp](../lib/bindings/xsmtp/README.md) | `xmail` | 43 | 14 | 4/4 | 候选映射 43/43 个函数。已接入直接 TLS、STARTTLS、认证、DATA、BDAT 和 XMAIL 消息提交。性能、外部互通和交付待验收。[会话复验](#2026-12-19-xsmtp-会话与提交) |
| 4 | [xcron](../lib/bindings/xcron/README.md) |  | 16 | 13 | 8/16 | 已映射 16/16 个函数，含 7 个调度器入口。已增加[本地时间与描述兼容入口](../dev/release-materials/provenance/xrt-xcron-local-20261221.json)。每次创建、注册、移除和关闭比 C 多 7 次分配。[复用调度器和回调](#2026-12-29-xcron-复用调度器与任务回调)后，每次注册、移除及空轮询多 2 次。[预先准备回调](#2026-12-29-xcron-复用已准备的回调)可省去重复分配，[准备成本与实测耗时](#2026-12-29-xcron-准备和重复注册的成本)另列。旧包退役及正式交付待验收 |
| 4 | [xmqtt](../lib/bindings/xmqtt/README.md) |  | 228 | 49 | 16/20 | [复制载荷](../lib/bindings/xmqtt/examples/copy_publish_payload.xl)和[采样缓冲区](../lib/bindings/xmqtt/examples/publish_buffer.xl)分别演示接收与发送时的缓冲区复用。228 个原生入口已纳入双端动态库与静态归档候选。TCP、TLS、WS 和 WSS 客户端覆盖数字地址、主机名、预设端点、会话、持久化及 MQTT 5 增强认证。自动重连支持按代租约、订阅意图和原生日志恢复。TCP、TLS、WS 和 WSS 服务端支持混合监听、原生授权、TLS 证书策略和 MQTT 5 增强认证。服务端支持离线快照恢复、保留消息在线提交、在线会话及合并事务。[已升级的 WS 和 WSS 流](../dev/release-materials/provenance/xrt-xmqtt-handoff-candidate-20261221.json)可独占移交给 MQTT 客户端。原生函数中可追踪 227 个调用路径，另有 1 个等价入口。[旧 `mqtt` 的 3.1.1 报文与握手入口](../dev/release-materials/provenance/xrt-xmqtt-compat-20261221.json)已验证。显式传入原生取消指针的程序要改用取消令牌。历史 Inbox 恢复沿用原生离线接口 |
| 4 | [xredis](../lib/bindings/xredis/README.md) |  | 215 | 40 | 4/4 | 已映射 215 个函数、297 个常量、568 个字段和 12 种回调。双平台候选覆盖命令、回复、发布订阅、订阅恢复与自动重连、TCP、拨号、事务、WATCH、TLS、客户端证书、独占池和共享池、租约、ASKING、自动补连、客户端缓存跟踪、ROLE、Sentinel 发现、主节点连接池与切换订阅、集群拓扑、逐次路由、节点连接池、地图刷新与托管集群客户端。[工作线程退出](../dev/release-materials/provenance/xrt-xredis-worker-20261221.json)已通过双平台回归。[旧包的 RESP2 入口和 5 个快捷命令](../dev/release-materials/provenance/xrt-xredis-compat-20261221.json)已接入。旧包退役、额外分配和正式交付待处理。[客户端回执](../dev/release-materials/provenance/xrt-xredis-cluster-client-candidate-20261215.json) |
| 4 | [xrpc](../lib/bindings/xrpc/README.md) |  | 63 | 21 | 4/4 | 已映射 63/63 个函数、108 个常量和 170 个字段。方法索引可独立保留，回调按分派传入。创建和保留索引的额外分配待优化。[方法表验收记录](../dev/release-materials/provenance/xrt-rpc-methods-candidate-20261219.json) |
| 4 | [xrudp](../lib/bindings/xrudp/README.md) |  | 220 | 35 | 4/4 | 双端候选覆盖 220/220 个函数，含端点、Peer、异步 Future。[工作线程退出](../dev/release-materials/provenance/xrt-xrudp-retirement-20261221.json)与常规卸载已通过复验，历史中断原因仍未确认。Cipher 创建和更新成本、旧包迁移与正式交付待处理。[端点回执摘要](../dev/release-materials/xrudp-endpoint-20261215-index.json) |
| 4 | [xssh](../lib/bindings/xssh/README.md) |  | 586 | 146 | 4/4 | 已核对 586 个原生函数，语言层覆盖线格式、编解码、通道管理、回复队列、消息、收发、终端参数、通道请求、多通道集合、传输层消息、KEXINIT、传输状态、更新策略、传输对象、公钥、指纹、主机记录检查、密钥交换、认证消息、资源限制、认证方法、认证会话、转发报文、连接会话、统一会话核心、TCP 传输、TCP 会话、会话读取器、OpenSSH 密钥容器、客户端核心、双向流式会话、事件驱动客户端、客户端通道、会话请求、异步等待、入站连接接管和主机名拨号的全部 586 个函数、451 个常量。完整性能验证、旧包替换和正式交付待完成。[客户端拨号验收记录](../dev/release-materials/provenance/xrt-ssh-client-dial-candidate-20261220.json) |
| 4 | [xtp](../lib/bindings/xtp/README.md) | `xws`, `xrudp` | 42 | 27 | 4/4 | 已映射 42/42 个原生函数、6 个内联函数、72 个常量。TCP、TLS、WebSocket、XRUDP 写入均已有用例。TLS 的网络线程切换成本仍待优化。[双平台候选记录](../dev/release-materials/provenance/xrt-xtp-tls-candidate-20261219.json) |
| 5 | [xllm](../lib/bindings/xllm/README.md) |  | 78 | 58 | 6/8 | 4.0 支持[流中断诊断](../lib/bindings/xllm/examples/stream_receipt.xl)、[本机交换回调](../lib/bindings/xllm/examples/offline_exchange.xl)、[预算与请求条件](../lib/bindings/xllm/examples/request_conditions.xl)和[检查点](../lib/bindings/xllm/examples/checkpoint.xl)。模型客户端负责提交请求。 |
| 5 | [xllm-session](../lib/bindings/xllm-session/README.md) | `xllm` | 95 | 72 | 4/8 | 4.0 有 93 项独立函数和两项与 XLLM 共用的估算函数。会话管理历史、快照、预算和压缩。见[一次离线问答](../lib/bindings/xllm-session/examples/bind_request.xl)和[轮次限制](../lib/bindings/xllm-session/examples/round_limit.xl)。 |
| 5 | [xwork](../lib/bindings/xwork/README.md) | `xllm-session`, `xhttp-client` | 217 | 96 | 10/12 | 4.0 支持[草稿恢复](../lib/bindings/xwork/examples/recover_draft.xl)、[按生成步骤重试](../lib/bindings/xwork/examples/step_recovery.xl)、[工具执行器](../lib/bindings/xwork/examples/executor_session.xl)、[技能目录](../lib/bindings/xwork/examples/skill_catalog.xl)、[中断恢复](../lib/bindings/xwork/examples/finish_interrupted.xl)和[模型重连](../lib/bindings/xwork/examples/reconnect_model.xl)。 |

`xjwt` 已将静态归档和平台动态库纳入同一安装包。Windows 和 Linux 在隔离运行树验证三种选择模式的五组 JIT 与独立 AOT 合同、两个教学示例，并由原生宿主加载、调用和卸载两种下游共享模块。默认 JIT 使用动态库，默认 AOT 使用静态归档；所选产物缺失或 ABI 不匹配时报告错误。正式运行树安装仍待验收。 [接口及成本回执](../dev/release-materials/provenance/xrt-xjwt-api-and-cost-candidate-20261204.json) · [源码交付候选回执](../dev/release-materials/provenance/xrt-xjwt-source-delivery-20261204.json) · [动态交付候选回执](../dev/release-materials/provenance/xrt-xjwt-dynamic-candidate-20261204.json) · [统一安装包回执](../dev/release-materials/provenance/xrt-xjwt-unified-native-candidate-20261204.json)

2026-12-16 [XOAUTH2 原生候选回执](../dev/release-materials/provenance/xrt-xoauth2-presets-candidate-20261216.json)逐项列出 27 个函数的上游签名和语言映射。两端核对全部 14 个常量、三个结构体、回调与别名，隐藏 11 个内部函数。安装包解压后每端通过 28 次 JIT 和 27 次独立 AOT，含使用测试专用 XJWT 的动态与静态回环。六个共享消费者分别调用两次并确认卸载。四种服务商预设只在本地生成 URL。见[四个练习与所有权说明](../lib/bindings/xoauth2/README.md)。

两端均验证了新建客户端失败回滚、配置扩容失败保留旧状态，以及进入 Microsoft 预设后地址分配失败清空端点。复用 GitHub 预设时未观察到额外的热路径堆分配，仍有字符串检查、复制和擦除。自定义客户端每次创建并关闭比手写 C 多 3 次分配，分平台顺序复测的热调用为 C 的 21.75 到 87.20 倍。Microsoft 预设的完整创建和关闭多 4 次分配。三轮对照的首轮值与热测样本摘要分别保留。真实 HTTPS 服务商、独立传输和语言回调等仍待补齐。[早期回环回执](../dev/release-materials/provenance/xrt-xoauth2-loopback-candidate-20261204.json)

[2026-12-16 XACME 隔离运行包回执](../dev/release-materials/provenance/xrt-xacme-resident-candidate-20261216.json)覆盖 Windows 和 Linux 的新编译器。各平台在原目录及独立解压目录验证默认导入、六组本地签发与生命周期用例、[三课离线示例](../lib/bindings/xacme/examples/README.md)、分配失败重试和下游共享模块卸载。每端复核 31 份编译输入报告。当前实现随宿主构建。独立原生动态库、静态库和正式运行包仍待验收。

`tools/check_xacme_offline.py` 使用同一程序中的手写 C 对照服务商数量与标识查询。每组 11 对进程，各记录首次调用和之后 1,000 次热调用。数量查询的热调用中位数，Windows 为 C 2.6 ns、xlang 68.5 ns，Linux 为 2.9 ns、45.7 ns，均未观察到 XRT 堆分配。查询标识时，C 借用指针，语言桥扫描长度并复制字符串，每次多一次分配。Windows 分别为 22.3 ns、580.4 ns，Linux 为 14.2 ns、200.4 ns。测量仅适用于当前机器和两条路径。配置快照、回调转换和资源管理开销仍需独立测量。

`xacme` 的源码包位于 `lib/bindings/xacme`，两种编译器的 VFS 清单均从该目录取源。DNS 等待用 XRT 的原生绝对截止时间和同一个宿主运行时。Windows 和 Linux 上的原生测试完成模拟签发、证书私钥配对、借用引擎、回调、分配失败回滚和清理重试。上游 DNS 期限与诊断测试另行通过。双端隔离重建的运行树均以默认导入执行六组 JIT 和独立 AOT 用例，并由原生宿主加载、调用和卸载依赖 `xacme` 的共享模块。2026-12-04 验收时正式 Windows 运行包记录旧快照 `2d1c55d7`。 [源码与宿主回执](../dev/release-materials/provenance/xrt-xacme-resident-source-candidate-20261204.json) · [Windows 默认运行树回执](../dev/release-materials/provenance/xrt-xacme-default-win-candidate-20261204.json) · [Windows 共享模块回执](../dev/release-materials/provenance/xrt-xacme-shared-consumer-win-20261204.json) · [Linux 默认运行树和共享模块回执](../dev/release-materials/provenance/xrt-xacme-default-linux-candidate-20261204.json)

`xhttp` 的源码候选覆盖 URL、相对引用、查询参数容器、原始查询、表单，以及 HTTP 字段参数和指令。Windows 和 Linux 从隔离运行树默认导入源码归档，执行 JIT 和独立 AOT 合同测试及分配失败检查。字段参数新增 quoted-string 语义校验、Host 和 URI-reference 验证，以及可重置的字节游标。调用方缓冲区的原位表单解析、失败时的附加原生输出、正文及其他协议模块、旧式快照迭代和桥接成本测量仍待完成。 [源码候选](../lib/bindings/xhttp/README.md) · [URL 候选验收回执](../dev/release-materials/provenance/xrt-xhttp-url-candidate-20261204.json) · [查询参数候选回执](../dev/release-materials/provenance/xrt-xhttp-query-params-candidate-20261204.json) · [原始查询与表单候选回执](../dev/release-materials/provenance/xrt-xhttp-query-form-candidate-20261204.json) · [HTTP 参数候选回执](../dev/release-materials/provenance/xrt-xhttp-parameter-candidate-20261204.json)

头字段集合与语言协商新增重复字段的原生查询、事务性字段块追加、Basic Filtering 与 Lookup。Windows 和 Linux 候选各导出 95 个所选原生函数，经过 JIT、独立 AOT、下游共享模块物理卸载及同产物手写 C 成本对照。头字段的批量借用和解析异常中的原生偏移仍待映射。[头字段与语言协商回执](../dev/release-materials/provenance/xrt-xhttp-headers-language-candidate-20261205.json)

MIME 与媒体类型协商将候选原生入口增至 114 个。接入覆盖路径与扩展名的原生类型查询、严格媒体类型解析与写出、媒体范围复用、重复 `Accept` 字段及按服务端偏好选择。验收分开检查上游格式错误和绑定扩容失败的结果槽状态，并对静态、动态候选分别使用同一产物的手写 C 测量。 [MIME 与媒体协商候选回执](../dev/release-materials/provenance/xrt-xhttp-media-accept-candidate-20261205.json)

正文核心、异步可读性与组合模块将候选原生入口增至 137 个。类型化接口覆盖固定正文、独立读取器、分块租约、调用方缓冲、可读性 Future 和字节与子正文组合。Windows 与 Linux 通过 JIT、独立 AOT、故障回滚、下游共享模块物理卸载及手写 C 对照。裸指针来源、自定义回调接管、缓冲区移交及流式生产接口仍待完成语言层接入。 [正文源码与示例](../lib/bindings/xhttp/README.md) · [正文候选回执](../dev/release-materials/provenance/xrt-xhttp-body-candidate-20261205.json)

流式生产端将候选原生入口增至 150 个。语言层支持一对独立的正文和生产端句柄、有界复制或借用写入、可写性 Future、已排队或在途预算、原错误链和正常 EOF。Windows 和 Linux 的候选通过 JIT、独立 AOT、失败后的堆平衡和下游共享模块卸载。生产者并发由上游线程测试验证，语言层按创建线程约束验收。原生缓冲区移交和填充回调仍待接入。 [流式正文源码与示例](../lib/bindings/xhttp/README.md) · [流式正文候选回执](../dev/release-materials/provenance/xrt-xhttp-body-stream-candidate-20261205.json)

正文压缩、解压与内容编码解码将候选原生入口增至 157 个。绑定复用宿主 XRT 编解码器，覆盖 raw DEFLATE、zlib、gzip、重复字段逆序解码、未知编码回退、输出限额及异步可读性传递。Windows 和 Linux 均通过原生合同、线程与故障测试、JIT、独立 AOT 和下游共享模块卸载，并记录冷构造与热读取的手写 C 对照。 [正文编解码源码与示例](../lib/bindings/xhttp/README.md) · [正文编解码候选回执](../dev/release-materials/provenance/xrt-xhttp-body-coding-candidate-20261205.json)

编码协商将 12 个驻留 XRT 入口映射到 `xhttp.HttpEncoding`，覆盖缺失与空字段、重复字段、质量与偏好、内容编码计划、游标及调用方缓冲区写入。Windows 和 Linux 均验证了 JIT、独立 AOT、token 复制失败回滚及下游共享模块卸载，也通过了内置 HTTP 标准库的字段语义回归。 [编码协商与字段检查](../lib/bindings/xhttp/README.md) · [编码协商候选回执](../dev/release-materials/provenance/xrt-xhttp-encoding-candidate-20261205.json)

原生请求、查询和 URL 编码表单将候选原生入口增至 180 个。应用通过 `xhttp.HttpRequest` 构建、克隆和更新请求，并将原生 URL、头字段与正文结合起来。Windows 和 Linux 均通过原生合同、JIT、独立 AOT、逐分配故障回滚和下游共享模块卸载测试。跨调用借用的可变头字段对象仍待接入。 [构建客户端请求](../lib/bindings/xhttp/README.md) · [请求构建候选回执](../dev/release-materials/provenance/xrt-xhttp-request-candidate-20261205.json)

HTTP/1 请求准备、响应 Trailer 协商和请求 Trailer 将候选原生入口增至 208 个。应用可生成独立线路计划，检查实际目标、端点、分帧、100 Continue 和连接关闭标志，并取得冻结的请求头、终块和独立正文引用。双平台通过真实 JIT、独立 AOT、逐分配故障回滚及下游共享模块卸载验收。 [HTTP/1 线路准备与 Trailer](../lib/bindings/xhttp/README.md) · [请求计划候选回执](../dev/release-materials/provenance/xrt-xhttp-request-plan-candidate-20261205.json)

原生 HTTP/1 客户端交换和响应将候选原生入口增至 268 个。`Http1Exchange` 以短写确认和分片输入推进同一个状态机，保留 100 Continue、正文就绪、连接复用和升级状态。应用可移交完成的响应，独立读取正文和 Trailer。本机 TCP 示例通过 Windows 与 Linux 的 JIT 和静态、动态独立 AOT 验收。 [HTTP/1 交换](../lib/bindings/xhttp/README.md) · [本机 TCP 示例](../lib/bindings/xhttp/examples/exchange_over_loopback_tcp.xl) · [HTTP/1 交换候选回执](../dev/release-materials/provenance/xrt-xhttp-exchange-candidate-20261205.json)

`xhttp-policy` 的首个独立候选从原生状态和封顶退避开始，按 Location 构建独立的 `xhttp.HttpRequest`。覆盖跨源凭据、HTTPS 降级、重放限制和 fragment。Windows、Linux 通过静态和动态候选的所有权、分配失败和双包联接验收。 [策略候选与教学示例](../lib/bindings/xhttp-policy/README.md) · [重定向与重试候选回执](../dev/release-materials/provenance/xrt-xhttp-policy-transfer-candidate-20261205.json)

Cookie Jar 使用 `xhttp` 新增的原生 Cookie 字段模块，支持逐条接收响应、作用域匹配、分区、过期、并发稳定快照及向请求写回字段。批量处理中断时可读取已提交前缀，缓冲区不足时保留原内容和所需大小。双平台候选通过静态与动态联接、原生公共后缀回调、分配失败和共享模块卸载验收。 [Cookie Jar 与教学示例](../lib/bindings/xhttp-policy/README.md) · [Cookie 字段与 Jar 候选回执](../dev/release-materials/provenance/xrt-xhttp-policy-cookie-jar-candidate-20261205.json)

缓存字段、年龄和新鲜期在 `xhttp` 启用 20 个原生入口。`xhttp-policy` 另启用 6 个保存和复用决策入口，保留动作、原因及正常拒绝决定。两平台验证同一组语义、游标与所有权故障、静态和动态 JIT、独立 AOT 及下游共享模块卸载。缓存键、验证、Range 和存储模块继续接入。 [缓存字段示例](../lib/bindings/xhttp/examples/measure_cached_response_age.xl) · [保存和复用示例](../lib/bindings/xhttp-policy/examples/decide_whether_to_reuse_response.xl) · [候选与成本回执](../dev/release-materials/provenance/xrt-xhttp-policy-cache-decisions-candidate-20261205.json)

`Vary` 解析和逐跳转发字段增加 10 个原生入口。支持重复字段、星号与空字段、名称查找、缓冲区内合并写出，以及 `Connection` 提名和 `Max-Forwards` 转发预算。缓存主键和按 `Vary` 匹配请求值由上游 `http_cache_store` 处理。 [Vary 示例](../lib/bindings/xhttp/examples/inspect_vary_dimensions.xl) · [OPTIONS 转发示例](../lib/bindings/xhttp/examples/prepare_forwarded_options.xl) · [候选与成本回执](../dev/release-materials/provenance/xrt-xhttp-vary-forward-candidate-20261205.json)

ETag 和条件请求增加 13 个原生入口，涵盖强弱标签比较、完整列表验证、条件优先级及 `If-Range`。实体标签解析结果拥有不透明字节，条件计算只借用请求头和标签。缓存验证和存储将复用这些原语。 [强弱标签示例](../lib/bindings/xhttp/examples/compare_entity_tags.xl) · [条件请求示例](../lib/bindings/xhttp/examples/evaluate_conditional_request.xl) · [候选与成本回执](../dev/release-materials/provenance/xrt-xhttp-validators-candidate-20261205.json)

Origin 解析与规范写出增加 13 个原生入口。语言接口提供来源快照、单头字段读取、历史列表游标、默认端口比较和列表写出。至此 `http_cache_validate` 声明的 `xhttp` 模块依赖已齐备。 [URL 来源示例](../lib/bindings/xhttp/examples/derive_origin_from_url.xl) · [读取请求头示例](../lib/bindings/xhttp/examples/read_request_origin.xl) · [候选与成本回执](../dev/release-materials/provenance/xrt-xhttp-origin-candidate-20261205.json)

`xhttp-policy` 的缓存验证新增 13 个原生入口。类型化入口覆盖候选 ETag 去重、缓存侧条件求值、304 与 HEAD 更新、字段过滤及同源 URI 失效。 [条件请求示例](../lib/bindings/xhttp-policy/examples/prepare_conditional_cache_request.xl) · [304 选择示例](../lib/bindings/xhttp-policy/examples/select_304_cache_entries.xl) · [失效目标示例](../lib/bindings/xhttp-policy/examples/list_cache_invalidation_targets.xl) · [候选与成本回执](../dev/release-materials/provenance/xrt-xhttp-policy-cache-validate-candidate-20261205.json)

`xhttp` 的字节范围与 multipart 写出增加 18 个原生入口。语言入口保留无匹配与空表示的独立结果，覆盖范围裁剪、排序与合并、`Content-Range` 解析以及 multipart 测量与写出。 [单范围示例](../lib/bindings/xhttp/examples/apply_byte_range.xl) · [多范围示例](../lib/bindings/xhttp/examples/build_multipart_ranges.xl) · [候选与成本回执](../dev/release-materials/provenance/xrt-xhttp-range-candidate-20261205.json)

`xhttp-policy` 的缓存范围增加 9 个原生入口。值记录保留接纳原因、字段动作和合并窗口，响应头在校验和合并期间借用。上层存储可据此保存完整或截断 200、单段 206 及 multipart 片段，并根据覆盖缺口继续获取字节。 [缺口示例](../lib/bindings/xhttp-policy/examples/find_uncached_bytes.xl) · [强验证器合并示例](../lib/bindings/xhttp-policy/examples/combine_cached_fragments.xl) · [候选与成本回执](../dev/release-materials/provenance/xrt-xhttp-policy-cache-range-candidate-20261205.json)

`xhttp-policy` 的缓存存储增加 41 个原生入口，语言层覆盖不可变记录、主键和 `Vary` 匹配、有界内存存储以及按版本更新和删除。自定义存储回调目前具备原生 ABI 和测试，语言层仍需接入回调的并发及清退契约。 [选择缓存变体](../lib/bindings/xhttp-policy/examples/match_vary_cache_record.xl) · [更新缓存版本](../lib/bindings/xhttp-policy/examples/update_cached_version.xl) · [候选与成本回执](../dev/release-materials/provenance/xrt-xhttp-policy-cache-store-candidate-20261205.json)

自定义缓存查找的回调复现在双平台 JIT 与独立 AOT 中确认了通用拥有型输出与原生命中状态的差异。记录了命中引用回收、正常未命中被拒绝以及共享回调上下文的跟踪要求。 [回调复现](../dev/extlib_blockers/xhttp_cache_lookup_projection.md)

`xhttp` 认证字段、Digest 元数据和 RFC 8187 扩展值增加 22 个原生入口。支持跨同名头字段的 challenge 迭代、带引号的参数、token68、标准算法及 qop 元数据，以及扩展参数的严格读写。 [读取认证 challenge](../lib/bindings/xhttp/examples/read_authentication_challenges.xl) · [编码扩展文件名](../lib/bindings/xhttp/examples/encode_extended_filename.xl) · [候选与成本回执](../dev/release-materials/provenance/xrt-xhttp-auth-fields-candidate-20261205.json)

`xhttp` 的 Digest challenge、凭据和响应认证字段增加 6 个原生读写入口。解码直接使用调用方缓冲区，值记录保留字段位置，规范写出可直接借用原缓冲区。 [读取 Digest challenge](../lib/bindings/xhttp/examples/read_digest_challenge.xl) · [读取扩展用户名](../lib/bindings/xhttp/examples/read_digest_extended_username.xl) · [写入响应认证字段](../lib/bindings/xhttp/examples/write_digest_authentication_info.xl) · [候选与成本回执](../dev/release-materials/provenance/xrt-xhttp-digest-wire-candidate-20261205.json)

`xhttp` 的 Basic 和 Bearer 增加 9 个原生入口，覆盖凭据、token 字符校验和 challenge。Basic 长输入沿用上游的临时缓冲区分配与擦除。Bearer 的凭据记录指向原字段的字节范围。 [Basic 凭据往返](../lib/bindings/xhttp/examples/write_basic_credentials.xl) · [读取 Bearer 凭据](../lib/bindings/xhttp/examples/read_bearer_credentials.xl) · [读取 Bearer challenge](../lib/bindings/xhttp/examples/read_bearer_challenge.xl) · [候选与成本回执](../dev/release-materials/provenance/xrt-xhttp-basic-bearer-candidate-20261205.json)

`xhttp` 的客户端认证适配增加 20 个原生入口。请求独立管理源站和代理凭据，响应保留质询游标的查询、推进和结束语义。未知 Digest 算法名以响应字段的有界位置表示，可按需取得独立副本。本机 TCP 回环测试核对了实际发送的两个请求认证字段和分片返回的 Basic 质询。 [设置客户端认证](../lib/bindings/xhttp/examples/set_client_authentication.xl) · [读取响应质询](../lib/bindings/xhttp/examples/read_client_challenges.xl) · [读取 Digest 响应信息](../lib/bindings/xhttp/examples/read_client_digest_info.xl) · [候选与成本回执](../dev/release-materials/provenance/xrt-xhttp-client-auth-candidate-20261205.json)

`xhttp` 的服务端核心候选增加 84 个上游原生入口，覆盖请求和回复对象、缓冲请求状态机、冻结与发送响应及异步正文可读性。服务端请求的引用、Reply 字段视图以及已冻结响应各自保留原生生命周期。 [解析请求](../lib/bindings/xhttp/examples/parse_http1_server_request.xl) · [构建回复](../lib/bindings/xhttp/examples/build_http1_server_reply.xl) · [TCP 回环服务](../lib/bindings/xhttp/examples/serve_http1_over_loopback.xl) · [候选与成本回执](../dev/release-materials/provenance/xrt-xhttp-server-core-candidate-20261205.json)

`xhttp` 的服务端认证绑定增加 18 个原生入口。源站与代理字段各自使用原生的唯一性、错误和写出规则。Basic 与 Digest 提供长度查询和调用方缓冲区，Bearer 与 Digest 的回复描述符由编译器直接组装。 [读取 Basic 用户名](../lib/bindings/xhttp/examples/read_server_basic_auth.xl) · [构造认证质询](../lib/bindings/xhttp/examples/build_server_auth_challenges.xl) · [TCP 回环质询](../lib/bindings/xhttp/examples/challenge_over_loopback_tcp.xl) · [候选与成本回执](../dev/release-materials/provenance/xrt-xhttp-server-auth-candidate-20261205.json)

`xhttp` 的服务端查询、Cookie、Content-Type 和 URL 编码表单增加 5 个原生入口。查询与表单保留原生解析偏移，Cookie 批量结果通过独立引用保留原始请求存储。 [查询参数](../lib/bindings/xhttp/examples/read_server_query_params.xl) · [读取 Cookie](../lib/bindings/xhttp/examples/read_server_cookies.xl) · [TCP 回环表单](../lib/bindings/xhttp/examples/handle_server_form_over_loopback.xl) · [候选与成本回执](../dev/release-materials/provenance/xrt-xhttp-server-fields-candidate-20261206.json)

Multipart 与文件表单增加 57 个原生入口。绑定覆盖整包解析、分片事件、Content-Disposition 文件名解码、可流写入、随机边界，以及客户端和服务端请求接口。四个原有教学入口已切换到 `xhttp`，通过双平台 JIT 和独立 AOT。已安装的 `xhttp.client` 仍依赖 `xhttp.multipart` 和 `xhttp.form_data`，两个旧包待客户端迁移后统一退役。复核远端 `f6084d31` 后确认该产品源码树和生成头仍与锁定版本一致。按该头文件的 719 个公开函数核对，候选尚余 24 个模块中的 143 个函数未导出。 [用法与示例](../lib/bindings/xhttp/README.md#multipart-与文件表单) · [候选与成本回执](../dev/release-materials/provenance/xrt-xhttp-multipart-candidate-20261206.json)

`xhttp-client` 首个候选复用 `NetEngine`、`xhttp.HttpRequest`、`xhttp.HttpResponse` 及已匹配的 `xhttp-policy`。Windows 和 Linux 回环测试逐项验证独立的响应所有权、错误原因链、取消、排空、重定向、连接复用和响应取出前的分配故障回滚。已安装的旧 `xhttp.client` 继续供旧调用方使用，待能力补齐后一起迁移。 [入门与当前范围](../lib/bindings/xhttp-client/README.md) · [候选与成本回执](../dev/release-materials/provenance/xrt-xhttp-client-core-candidate-20261206.json)

同一独立产物内的手写 C 对照中，重复构造、排空和释放客户端耗时为 C 的 1.03–1.16 倍。进程内第一次操作为 1.08–1.23 倍。重复读取已完成 Future 并保留、查询、释放独立结果为 62.15–77.31 倍，每次多两次分配。计时从引擎启动后开始，结果路径使用已完成的回环响应。 [xlang 工作负载](../lib/bindings/xhttp-client/bench/client_workload.xl) · [手写 C 对照](../lib/bindings/xhttp-client/bench/client_reference.c) · [冷热路径数据](../dev/release-materials/provenance/xrt-xhttp-client-core-candidate-20261206.json)

第二个 `xhttp-client` 候选启用 HTTPS 和上游的 TLS 票据缓存。新增回环验收覆盖证书主机名错误、两条独立连接之间的票据复用、HTTP CONNECT、SOCKS5、Cookie 处理、压缩原文和按分区存储的缓存响应。新增练习演示关闭源站后命中已有缓存。 [HTTPS 合同](../lib/bindings/xhttp-client/test/https_contract.xl) · [策略合同](../lib/bindings/xhttp-client/test/client_policy_contract.xl) · [缓存练习](../lib/bindings/xhttp-client/examples/reuse_cached_response.xl) · [候选与成本回执](../dev/release-materials/provenance/xrt-xhttp-client-transport-policy-candidate-20261206.json)

`xhttp` 候选增加 Retry-After 与 SSE 的 29 个原生入口，覆盖等待时间解析、SSE 封包、HTTP 字段和增量解析。双平台编译核对了 `xhttp-client` 剩余模块的原生依赖，全部 87 个函数均可编译。 [等待时间练习](../lib/bindings/xhttp/examples/read_retry_after.xl) · [分块 SSE 练习](../lib/bindings/xhttp/examples/read_sse_in_chunks.xl) · [候选与成本回执](../dev/release-materials/provenance/xrt-xhttp-sse-retry-candidate-20261206.json)

第三个 `xhttp-client` 候选复用 XRT 的重试调度及 `xhttp` 的 Retry-After 解析。双平台回环验证客户端额度和单次覆盖、Retry-After 上限、最终 503 响应、幂等与正文重放边界、部分响应后遇到 EOF 时停止重放、退避期取消和总超时。 [回环重试练习](../lib/bindings/xhttp-client/examples/retry_get_over_loopback.xl) · [重试验收与成本回执](../dev/release-materials/provenance/xrt-xhttp-client-retry-candidate-20261206.json)

同一独立产物内，两条路径都经历一次 503 后的成功重试，并复制五字节响应正文。四种平台与联接组合中，xlang 热路径的中位耗时为手写 C 的 0.98–1.03 倍，每次多五次分配，重分配中位数相同。计数包含同一回环服务及 Worker 的进程内分配。 [配对测量](../dev/release-materials/provenance/xrt-xhttp-client-retry-candidate-20261206.json)

为下一阶段复跑了 SSE 会话及异步正文的上游原生测试，每个平台通过 15 项，覆盖回调重入、重连、暂停、终态、取消和分配失败。这组结果用来核对后续语言绑定所需保留的行为。 [原生前置验收](../dev/release-materials/provenance/xrt-xhttp-client-retry-candidate-20261206.json)

`xhttp-client` SSE 候选接入 12 个原生函数及六类回调。回环验收覆盖请求克隆、续传时的 `Last-Event-ID`、跨线程恢复、回调借用失效、HTTP CONNECT 代理、取消令牌、异常原因链和分配回滚。独立候选从包归档还原后完成静态和动态联接。 [回环 SSE 练习](../lib/bindings/xhttp-client/examples/receive_sse_over_loopback.xl) · [SSE 验收与成本回执](../dev/release-materials/provenance/xrt-xhttp-client-sse-candidate-20261206.json)

配对测量使用同一版本 XRT 和同一回环服务。预热后每个会话接收 1,024 条消息并重连一次。四种平台与联接组合均比手写 C 多 19 次进程级分配，额外逐条复制数据的路径没有扩大这一差值。Linux 的中位耗时为 C 的 1.30–1.85 倍，Windows 的回环耗时分布重叠。 [xlang 工作负载](../lib/bindings/xhttp-client/bench/sse_workload.xl) · [手写 C 对照](../lib/bindings/xhttp-client/bench/sse_reference.c)

直接 Call 候选绑定临时响应、最终响应头、正文块及完成回调，覆盖请求快照、跨线程恢复、回调借用和单次响应移交。复用 `xhttp.openBodyStream()` 生产端，回环验收检查请求头先于生成的分块正文、EOF 帧和等待正文时取消。 [流式响应练习](../lib/bindings/xhttp-client/examples/stream_response_body.xl) · [异步上传练习](../lib/bindings/xhttp-client/examples/post_generated_body.xl) · [直接 Call 验收与成本回执](../dev/release-materials/provenance/xrt-xhttp-client-call-candidate-20261206.json)

完成回调直接创建并关闭受管响应时，Windows 和 Linux JIT 的功能用例完成后仍停在模块退役。候选通过预建 `HttpCallResponseSlot` 移交原生响应，在接收线程创建受管响应。满槽保留第一份响应，移交失败时由此次完成回调回收资源。

预热后接收 1,024 个单字节正文块，四种联接组合均比手写 C 多 20 次进程级分配，两条路径逐块复制时分配差值仍为 20 次。中位耗时为 C 的 2.86–4.23 倍。 [xlang 工作负载](../lib/bindings/xhttp-client/bench/call_workload.xl) · [手写 C 对照](../lib/bindings/xhttp-client/bench/call_reference.c)

单独复测响应移交时，两条路径都把原生响应交给接收线程再释放。首次调用和预热调用的分配差值均为每次 Call 25 次。 [响应移交测量](../dev/release-materials/provenance/xrt-xhttp-client-call-candidate-20261206.json)

HTTP Upgrade 候选在 Future 结果和直接 Call 完成回调中都能接管 TCP 或 TLS 流，并继续读取 HTTP 解析后留在原连接中的字节。回环验收覆盖 101 响应、类型匹配、单次接管、双向传输、槽占用、分配回滚和放弃时中止连接。接管保留现有原生流和接收缓冲，`copy()` 显式取得独立字节。两个原生借用查询目前只暴露传输是否存在。 [TCP Upgrade 练习](../lib/bindings/xhttp-client/examples/upgrade_tcp_over_loopback.xl) · [验收与成本回执](../dev/release-materials/provenance/xrt-xhttp-client-upgrade-candidate-20261206.json)

从已完成的 TCP Future 取得流并读取、复制三字节缓冲数据时，Windows 和 Linux 的静态、动态独立产物中，xlang 每次均比同产物中的手写 C 多九次分配，重分配次数相同。首次操作耗时中位数为 C 的 1.44–2.69 倍，预热后为 1.32–1.97 倍。计时从 HTTP Future 完成后开始，覆盖接管、读取、复制和中止连接。 [xlang 工作负载](../lib/bindings/xhttp-client/bench/upgrade_workload.xl) · [手写 C 对照](../lib/bindings/xhttp-client/bench/upgrade_reference.c)

共享 Resolver 仍需处理原生对象的寿命。XRT 要求借用的 Resolver 至少活到客户端及其 Call 最后一次释放。双平台探针确认 xlang 对资源的额外引用可保留管理对象，而显式 `close()` 和 `wait()` 仍会销毁内部 Resolver。此路径需要能跨调用保护原生寿命的通用机制。 [寿命探针回执](../dev/release-materials/provenance/xrt-xhttp-client-upgrade-candidate-20261206.json)

直接 `get`、`post` 和 `sendBytes` 分别调用同名 XRT 原生入口，复用直接 Call 的回调、路由和取消。回环测试覆盖全部 12 个重载、自定请求目标、临时响应和最终响应回调、临时二进制正文、空 Content-Type、取消以及提交失败回滚。同产物的手写 C 对照使用三字节 POST，Windows 和 Linux 的四种联接组合在首次和预热调用中均多 15 次分配，重分配中位数相同。首次耗时中位数为 C 的 0.97–0.99 倍，预热后为 0.98–1.08 倍。 [固定正文 POST 练习](../lib/bindings/xhttp-client/examples/post_over_loopback.xl) · [回执](../dev/release-materials/provenance/xrt-xhttp-client-easy-candidate-20261206.json)

在隔离运行树将 `volc.core` 的原生 C 依赖切换为 `xhttp-client` 后，`volc.core`、`volc.phone` 和 `volc.sts` 在 Windows 与 Linux 均通过导入、离线调用及两种独立联接。正式依赖迁移还需验证实际签名请求的 HTTPS 路径，并更新交付和 IDE 目录。 [旧包依赖验证](../dev/release-materials/provenance/xrt-xhttp-client-easy-candidate-20261206.json)

`xhttp-server` 首个语言候选绑定到已有 `NetEngine`，在原生连接 Worker 接收缓冲请求并提交固定正文。双平台回环用例覆盖同一连接连续请求、回调借用失效、取消关停等待、占用地址回滚和分配失败。接收线程可取出 `HttpRequestSlot` 中的原生请求引用，在服务器关闭后继续使用现有 `xhttp.HttpServerRequest`。包归档还原后的静态和动态独立产物均已运行。 [回环服务示例](../lib/bindings/xhttp-server/examples/serve_over_loopback.xl) · [候选回执](../dev/release-materials/provenance/xrt-xhttp-server-service-candidate-20261206.json)

同产物手写 C 对照涵盖启动、一次回环 GET、固定正文、排空和释放，xlang 首次和预热每轮均额外分配 23 次。耗时中位数首次为 C 的 1.07–1.11 倍，预热后为 1.01–1.12 倍。 [xlang 工作负载](../lib/bindings/xhttp-server/bench/server_workload.xl) · [手写 C 对照](../lib/bindings/xhttp-server/bench/server_reference.c)

HTTPS 候选以原生 `xrtHttpServerStartTls` 接入 `TlsServerContext` 和可选的 `TlsStreamOptions`。上游保有握手参数和证书，绑定在关停前保有证书选择器与票据查询所需的角色对象。源码与原生包验收覆盖证书名称与 SNI 拒绝、TLS 1.3 会话恢复、TLS 1.2 无 ALPN、TLS 流视图失效、无效 ALPN、握手超时和分配失败回滚。 [HTTPS 回环示例](../lib/bindings/xhttp-server/examples/serve_https_over_loopback.xl) · [候选回执](../dev/release-materials/provenance/xrt-xhttp-server-tls-candidate-20261206.json)

归档恢复后，双平台的静态和动态独立 HTTPS 示例均输出 `200 secure`。在固定证书、一次握手和 GET、固定正文、排空与释放的同产物 C 对照中，xlang 首次与预热每轮的分配中位数均多 23 次，重分配中位数相同。四种组合的耗时中位数首次为 C 的 0.990–1.019 倍，预热后为 0.980–1.025 倍。选择器、票据查询和 TLS 流查询额外成本单列于回执。 [HTTPS 验收与成本](../dev/release-materials/provenance/xrt-xhttp-server-tls-candidate-20261206.json)

`xws` 复用 XRT Core 的帧、消息和握手实现。独立的连接库包含原生 TCP/TLS 接管、异步发送和分片 Writer。双平台使用同一宿主 XRT 验证原生回环的普通、引用和压缩分片发送、Pong、干净关闭及资源清理。连接配置的语言测试覆盖客户端和服务端的最小控制帧预算、最大帧长、异步队列限制、压缩协商和无分配预检。旧 Windows 包的组和广播接口归入 `xws-group` 的后续迁移。 [设置连接预算](../lib/bindings/xws/examples/configure_connection.xl) · [设置压缩窗口](../lib/bindings/xws/examples/configure_compressed_connection.xl) · [候选回执](../dev/release-materials/provenance/xrt-xws-native-config-candidate-20261206.json)

同一独立产物内，对配置初始化、数值修改和原生预检，与手写 C 比较。四种平台与联接组合的分配和重分配中位数均为零。xlang 预热后每组操作的耗时中位数为 0.29–0.63 微秒，C 为 0.03–0.08 微秒。xlang 配置值只包含标量和数值记录，校验时在栈上恢复完整 C 描述符并借用子协议。 [成本与样本](../dev/release-materials/provenance/xrt-xws-native-config-candidate-20261206.json)

`xws-client` 在 HTTP Call 的 Worker 上完成原生握手与传输接管。连接尝试独立拥有握手响应和连接，调用方分别取走引用。完成回调的捕获在完成时释放，消息与关闭回调的捕获随连接终态释放。双平台回环覆盖 101 响应夹带首帧、自定义请求字段、WSS、失效回调视图、取消、放弃尝试、分配失败与消息回调错误。 [回环教学](../lib/bindings/xws-client/examples/connect_over_loopback.xl) · [候选回执](../dev/release-materials/provenance/xrt-xws-client-connect-candidate-20261206.json)

同一独立产物内，以 IPv4 回环完成一次 WS 握手、读取 101 并中止释放连接，xlang 的分配次数中位数比手写 C 多 6–7 次，重分配中位数相同。四种平台与联接组合的耗时中位数首次为 C 的 1.006–1.198 倍，预热后为 0.989–1.145 倍。该工作负载未启用语言事件回调。 [握手成本与样本](../dev/release-materials/provenance/xrt-xws-client-connect-candidate-20261206.json)

`xcron` 的表达式与日历候选使用原生位图、UTC 毫秒、不带时区的民用时间和有界月搜索。两端从同一源码归档默认导入，运行合同、分配失败与独立 AOT 检查，以及三个离线教学示例。成本对照分别测量编译、匹配、下一次触发和游标生命周期。旧 `crontab` 的本地秒数、时区转换和文本描述属于后续迁移范围。 [源码与教学示例](../lib/bindings/xcron/README.md) · [表达式与日历验收回执](../dev/release-materials/provenance/xrt-xcron-calendar-candidate-20261204.json)

2026-12-16 [日历原生包回执](../dev/release-materials/provenance/xrt-xcron-native-candidate-20261216.json)记录了 16 个声明、1 个回调类型及结构字段的编译核对。原生库发布面限于 9 个日历与表达式入口，隐藏 5 个内部函数。两端分别使用上游和 SDK 的 XRT 头运行原版表达式、日历、调度器与时钟测试。解压后的安装包每端通过 29 项 JIT 和 28 项独立 AOT，4 个共享消费者各调用两次并完成卸载。普通查询没有观察到额外 XRT 堆分配。游标每次创建、推进并关闭比栈上 C 游标多 3 次分配，热调用耗时为 C 的 11.24 到 21.91 倍。见[七个离线示例](../lib/bindings/xcron/examples/README.md)。

[迁移对照](../dev/extlibs/xrt-integration/xcron-migration-20261216/compare.xl)仅在独立目录中同时导入旧 `crontab` 与 `xcron`。分别向 JIT 和独立程序传入 `minute`，验证单位换算、排他下界与分钟内匹配的差异。Linux 设置进程环境 `TZ=America/New_York` 后传入 `New_York`，或设置 `TZ=Australia/Lord_Howe` 后传入 `Lord_Howe`。这九个时区案例中，本地秒数转换成毫秒均与直接进行 UTC 搜索的结果不同。包括两次出现的同一时刻、夏令时缺口和历史秒级偏移。旧包的文本描述也没有对应的上游函数。

`xcron` 调度器的隔离原型复用上游七个入口。Windows 和 Linux 的独立 AOT 均通过注册、移除、回调异常、跨线程唤醒和分配失败验证。原生时钟测试覆盖最后一次触发后释放闭包。Linux 另通过默认导入的 JIT 验证。Windows 的宿主 DLL 有 `__xrtEventWaiterWaitUntil` 和 `__xrtNowWithSubMs` 导出，当前 JIT 的宿主符号表缺少这两个接口。调度器继续保存在独立补丁中，等待双端 JIT、关闭与唤醒并发、成本对照及原生产物验收。 [原型补丁](../dev/extlibs/xrt-integration/xcron-scheduler-20261204/package.patch) · [调度器原型回执](../dev/release-materials/provenance/xrt-xcron-scheduler-prototype-20261204.json)

`xmqtt` 首批 `xmqtt_wire` 复用宿主 XRT Unicode。Windows 和 Linux 从同一源码归档默认导入，执行两组 JIT 与独立 AOT 合同测试及三个示例。帧和字段使用输入中的范围，写入直接使用调用方 `Buffer`。五项手写 C 热路径对照均观测到零额外堆分配，xlang 中位数为 C 的约 2.75–31.87 倍。写入的额外开销包含缓冲区占用检查、加锁、引用记账和错误作用域。旧 `mqtt` 的帧长度检查可在该层映射，报文构建与解析依赖后续编解码模块，TCP 收发与握手由客户端层迁移。 [源码候选](../lib/bindings/xmqtt/README.md) · [上游原生基线](../dev/release-materials/provenance/xrt-xmqtt-wire-native-baseline-20261204.json) · [语言候选回执](../dev/release-materials/provenance/xrt-xmqtt-wire-source-candidate-20261204.json)

`xmqtt_properties` 增加 MQTT 5 属性段的配置、读取、测量和写入。可复用的属性表保留原顺序并持有输入字节值。输入不足或读取失败会保留上一次提交的属性。分配故障下仍可区分格式错误、协议错误和本地限制。双端从同一归档通过线协议与属性共四组合同和分配失败测试，以及五个示例的 JIT 与独立 AOT。复用属性表的读取、测量和写入未观测到额外堆分配，三项热路径中位数为手写 C 的 1.93–4.98 倍。合并原生工作区后，每次创建、读取并关闭属性表的堆分配由 5 次降至 3 次，含宿主受管控制记录，全流程热路径中位数为手写 C 的 5.60–14.24 倍。 [属性候选回执](../dev/release-materials/provenance/xrt-xmqtt-properties-source-candidate-20261205.json)

`xmqtt_packet`、`xmqtt_codec311` 和 `xmqtt_codec5` 增加报文初始化、完整解码、测量和编码。Windows 和 Linux 原生测试覆盖 MQTT 3.1.1 的 14 类报文和 MQTT 5 的 15 类报文。语言候选从同一源码归档通过六组测试和七个示例的 JIT 与独立 AOT。Windows 实机对照中，旧 `mqtt` 与新 `xmqtt` 编码的六种常用 MQTT 3.1.1 报文逐字节相同。复用已打开的 `Packet` 时，基准覆盖的读取、测量和写入均未观测到额外堆分配，耗时中位数为手写 C 的 2.07–9.19 倍。创建、读取、关闭全流程每次额外分配三次。旧接口的解析结果、错误边界以及 TCP 收发仍需按原调用点迁移。 [编解码候选回执](../dev/release-materials/provenance/xrt-xmqtt-codecs-source-candidate-20261205.json)

`xmqtt_negotiation` 增加连接协商、正常拒绝和发包限制检查。成功或拒绝时发布新结果，错误时保留旧结果。结果可在 CONNECT、CONNACK 和属性表关闭后继续使用。测试覆盖空与缺失文本、原生拒绝原因、不同版本的会话规则及诊断分配失败。Windows 和 Linux 从同一归档通过八组测试及九个示例的 JIT 与独立 AOT。复用协商对象时，基准覆盖的两种协商和发包尺寸检查均无额外堆分配，热路径中位数为手写 C 的 2.48–6.33 倍。创建、协商并关闭的全流程每次额外分配三次。 [协商候选回执](../dev/release-materials/provenance/xrt-xmqtt-negotiation-source-candidate-20261205.json)

`xmqtt_session` 接入 23 个原生入口，支持固定和服务端分配的客户端 ID、QoS 1/2、连接中断后重放、到期和保留报文引用。成功操作才替换调用方的报文槽位。发送确认使用保留的原生帧令牌，拒绝过期或重复使用的令牌。Windows 和 Linux 从同一源码归档通过十组测试和十一个示例的 JIT 与独立 AOT，共享消费者完成独立加载、调用和清退。相对同版本手写 C，复用会话的入站 QoS 2、中途保存协商结果的连接流程、出站 QoS 1 均无额外堆分配，耗时中位数分别为 19.73–36.27、3.22–9.68、2.64–4.01 倍。创建至关闭的完整流程为 3.08–6.06 倍，每次 5 次分配，原生 C 为 1 次。静态归档验收受当前编译器的受管模块归档能力限制。 [会话候选回执](../dev/release-materials/provenance/xrt-xmqtt-session-source-candidate-20261205.json)

`xmqtt_session_image` 接入快照配置、测量、写入和两种恢复方式，共 5 个原生入口。MQTT 3.1.1 和 5 的快照在 Windows、Linux 的 C 和 xlang 之间逐字节相同，双向恢复验证了报文重放、入站标识符和版本差异。双端从同一归档通过十二组测试和十三个示例的 JIT 与独立 AOT，以及独立共享消费者的加载、调用和清退。149 字节快照的测量和写入均无额外堆分配，耗时中位数分别约为 C 的 4.16–8.78 倍和 1.00–1.09 倍。复用恢复报告时每次恢复增加 3 次分配，含创建报告时增加 6 次。接入时复核远端 `a118a9da` 与本地 `cfe2efdc` 均与锁定版本的 MQTT 源码和发布头一致。 [会话快照候选回执](../dev/release-materials/provenance/xrt-xmqtt-session-image-candidate-20261205.json)

`xmqtt_journal` 接入 8 个原生入口，复用标准库 `File` 并保持它的原生引用，保留追加、重放、发布前缀和失败结果的原始合同。Windows 和 Linux 从同一源码归档通过十四组测试和十五个示例的 JIT 与独立 AOT，共享消费者完成独立加载、调用和清退。两端从 7 个实际进程中断点各自恢复，原生 C、xlang 与独立格式校验器对相同日志得出一致结果。与同版本手写 C 相比，追加和重放中位数分别为 0.96–1.09 倍和 1.03–1.55 倍，均无额外堆分配。查询缓存状态为 15.72–37.23 倍，创建至关闭每次增加 3 次堆分配。 [事务日志候选回执](../dev/release-materials/provenance/xrt-xmqtt-journal-source-candidate-20261205.json)

`xmqtt_journal_worker` 使用的线程局部存储由操作系统装载。双端候选使用原生编译器生成动态库和静态归档。默认 JIT 选择动态库，默认独立 AOT 选择静态归档。实际运行覆盖双 Worker 共用原生任务池、提交结果跨任务池销毁存活，以及静态和动态下游共享消费者。显式静态 JIT 在装载阶段拒绝线程局部存储。动态库解析 47 个原生函数绑定到同一份宿主 XRT，ABI 不兼容、缺少函数和不同运行时的重新绑定均被拒绝。新产物的日志同步追加中位数为同产物手写 C 的 0.95–1.08 倍，两边均无额外堆分配。缓存状态查询的 C 中位数约为 6–8 纳秒，xlang 约为 432–1155 纳秒。工作线程原生入口已通过真实调用，语言层仍需交付可长期借用的任务池接口和原生 Future 结果的类型化所有权。 [原生库候选回执](../dev/release-materials/provenance/xrt-xmqtt-native-worker-candidate-20261205.json)

后续候选加入类型化的 `JournalPool` 和 `JournalCommit`，并从恢复日志接管 `StoreWriter`。在线检查点支持在写入 FIFO 中切换代数以及关闭后恢复。自定义 Apply、Prepare 和 Select 复用同一原生事务，双端验收覆盖回调视图失效、取消、过期、分配失败和发布结果不确定时停止写入。 [类型化工作线程回执](../dev/release-materials/provenance/xrt-xmqtt-typed-worker-candidate-20261205.json) · [在线检查点回执](../dev/release-materials/provenance/xrt-xmqtt-online-checkpoint-candidate-20261205.json) · [自定义检查点回执](../dev/release-materials/provenance/xrt-xmqtt-checkpoint-callbacks-candidate-20261205.json)

TCP 客户端沿用标准库 `NetEngine`。请求接纳、协议结果和物理退役分别检查，确认报文和收件消息可独立持有。回环测试覆盖 MQTT 3.1.1 与 5、握手、QoS 1/2、部分成功订阅、在握手前取消或超时，以及对端拒绝。成对基准分别记录连接、状态查询、QoS 0 写入退役及最终清理。 [TCP 客户端候选回执](../dev/release-materials/provenance/xrt-xmqtt-tcp-client-candidate-20261205.json)

会话客户端和持久化客户端复用原生重放。验证覆盖独占 Session 和 Writer、上游分配失败后的重试、时钟拒绝及从磁盘重建后重新发送原 QoS 1 报文。四段成对基准分别测量连接提交、持久化 OPEN 后的就绪、QoS 1 封包与确认，以及原生 END 和物理退役。 [持久化 TCP 候选回执](../dev/release-materials/provenance/xrt-xmqtt-durable-tcp-candidate-20261205.json)

普通、会话、持久化客户端均可通过标准库 `NetResolver` 或已经准备好的 `NetAddressList` 拨号。语言层回环验收覆盖取消、统一握手时限、端点尝试上限、传输错误、重放及持久化 END。测量分别记录两种拨号的输入准备与提交、就绪和物理退役。 [TCP 拨号候选回执](../dev/release-materials/provenance/xrt-xmqtt-tcp-dial-candidate-20261205.json)

增强认证覆盖普通、会话和持久化客户端各自的三种 TCP 入口。回环验收包括跨线程票据交接、拒绝与超时、初次认证期间隔离早到的消息、同步和异步重新认证，以及本地确认前的会话和日志隔离。 [TCP 增强认证候选回执](../dev/release-materials/provenance/xrt-xmqtt-tcp-auth-candidate-20261205.json)

TLS 客户端覆盖普通、Session 和 Store 的三种接入方式及对应 MQTT 5 增强认证。使用标准库 TLS 配置及验证策略，验证 TLS 1.2/1.3 双向认证、名称拒绝、凭据跨 Engine 交接及真实恢复握手。 [TLS 客户端候选回执](../dev/release-materials/provenance/xrt-xmqtt-tls-client-candidate-20261205.json)

WS 和 WSS 支持严格 URI、显式 HTTP 请求字段、升级状态、MQTT 5 增强认证和持久化。已验收升级后的二进制消息、HTTP 401 结果、会话及日志门控和 WSS TLS 恢复。原生已升级流独占移交通过上游测试，语言层交接继续处理。 [WebSocket 客户端候选回执](../dev/release-materials/provenance/xrt-xmqtt-websocket-client-candidate-20261205.json)

自动重连沿用原生退避、Session 重放及物理退役。xlang 工厂在原生 Worker 上选择已接入的 22 个传输入口，按代租约隔离旧 Future 和新连接。回环验收覆盖重试、租约耗尽、旧代待确认报文重放和 MQTT 增强认证门控。当前上游客户端将新消息送入有界 `takeMessage` 队列，应用自行持久化消息和处理确认。旧日志中的 Inbox 记录仍可由 `StoreRecovery` 恢复，用原来的绑定、代与记录键建立应用交付身份。 [自动重连候选回执](../dev/release-materials/provenance/xrt-xmqtt-reconnect-client-candidate-20261205.json)

订阅意图恢复沿用原生期望状态、修订号和逐过滤器结果。已验证初始订阅完成前不发放连接租约、旧 Session 丢失后重放、保留会话中的离线删除、部分拒绝的原因及回调 ACK 的跨线程生命周期。 [订阅恢复候选回执](../dev/release-materials/provenance/xrt-xmqtt-subscription-recovery-candidate-20261205.json)

持久化自动重连接入原生 `Store` 计划。接入包含 TCP、TLS 和 WS/WSS URI 的 16 个入口，并保留订阅组合、日志 OPEN/END 和 Session 所有权转移。已验证新旧两代的 QoS 1 重放、终止后重开日志与冷恢复、同一任务池的拒绝和日志接管失败后的条件恢复。 [持久化重连候选回执](../dev/release-materials/provenance/xrt-xmqtt-durable-reconnect-candidate-20261205.json)

原生 TCP 服务端已接入，包含创建、Accept Worker 上的流接管、连接和主题授权、状态以及物理退役。双平台已实跑两个监听端口、MQTT 5 和 3.1.1、通配符转发及回调退役。 [TCP 服务端候选回执](../dev/release-materials/provenance/xrt-xmqtt-tcp-broker-candidate-20261205.json)

TLS 服务端通过原生 `xmqttServerAttachTls` 在同一个 Worker 上接管流。验收覆盖 TLS 1.2、证书名称失败、SNI、ALPN、使用外部票据的 TLS 1.3 会话恢复，以及关闭正在握手的连接。回环示例验证真实 TLS 下的订阅和转发。 [TLS 服务端候选回执](../dev/release-materials/provenance/xrt-xmqtt-tls-broker-candidate-20261205.json)

MQTT 5 服务端增强认证接入原生配置、可选认证和强制认证三个入口。双平台验收覆盖多轮挑战、在线重新认证、正在认证时继续处理 PING、失败和超时下的交换清理，以及 TLS 与增强认证组合。 [服务端增强认证候选回执](../dev/release-materials/provenance/xrt-xmqtt-server-auth-candidate-20261205.json)

服务端离线快照接入关闭并保留会话、遍历保留消息及会话、恢复保留消息及会话五个类型化接口。Windows 与 Linux 分别从另一进程写入的快照恢复待送 QoS 1 消息和保留消息，独立验证故障回滚、六类会话记录、64 位标识和借用视图失效。成对基准中，两种恢复各增加一次临时记录数组分配，耗时中位数为手写 C 的 1.34–2.26 倍。仅遍历标量字段时为 5.50–11.70 倍，每批增加 7 次分配。两侧都完整复制同一批字节并校验内容时，xlang 为手写 C 的 5.61–9.41 倍。 [服务端快照候选回执](../dev/release-materials/provenance/xrt-xmqtt-server-checkpoint-candidate-20261205.json)

在线保留消息提交接入同步完成、跨线程票据、存储拒绝、结果不确定和关停清退。Windows 与 Linux 使用真实 MQTT 验证写入文件之后才收到 PUBACK，新订阅者可以从文件恢复保留消息。上游原生探针另行覆盖进程中断、故障回滚和保留遗嘱。成对基准中，同步提交至 PUBACK 的中位数为手写 C 的 1.02–1.10 倍，未观测到额外分配。跨线程接单增加 3 次分配，测得的延迟包含应用轮询。 [在线保留消息候选回执](../dev/release-materials/provenance/xrt-xmqtt-server-retained-candidate-20261205.json)

在线会话事务接入三种互斥存储回调、提交票据、订阅与接收方遍历，以及六种事务开关。回环用例覆盖全部 14 种在线会话操作、延迟确认、跨线程完成、分配失败回滚和遍历期间的所有权检查。配套示例用原子的会话文件更新验证 CONNACK 与 SUBACK 的提交顺序。锁定版本的上游原生回归另测了两版协议、进程中断、离线会话恢复、会话标识隔离及合并保留消息提交。 [在线会话事务候选回执](../dev/release-materials/provenance/xrt-xmqtt-server-transactions-candidate-20261205.json)

## WebSocket 固定路由

[房间路由示例](../lib/bindings/xws-server/examples/route_by_room.xl) 先拒绝受限房间，再访问公开房间，预期输出 `403 101 ready`。路由表冻结后可以启动服务。关闭 HTTP 服务后，已升级的两条连接仍能收发消息。第一条连接关闭时，路由仍持有回调。最后一条连接关闭后，应用的 `release` 只执行一次。注册失败不触发它。

两端的回环测试还覆盖来源策略、授权回调抛错、压缩协商、失效视图和分配失败回滚。归档还原后分别构建静态与动态独立程序和下游共享模块。共享模块在同一进程运行两次后，宿主验证了模块和动态依赖的卸载。

在包含四个匹配扩展包的候选运行树中，用 `--xl` 指向该树的编译器。每次运行使用新的输出目录。下面的命令测量静态链接，换成 `--linkage dynamic` 可测动态链接。用 `--workload future` 可复测异步升级。

```powershell
python tools/check_xws_server_bench.py --xl $xl --workload route --linkage static --out "$env:TEMP/xws-route-static"
```

每组交替启动 9 对手写 C 与 xlang 进程，分别记录首次操作和后续 48 次操作。注册阶段包含同样的路由表创建、冻结和释放。无回调注册时每次多分配 2 次，注册授权与打开回调时多 11 次。单独将路径和子协议字符串提前构造后，这两个差值降至 0 和 9 次。实际升级从客户端发送请求计时到收到 101 和首帧，四组稳态耗时中位数为手写 C 的 1.01 至 1.10 倍，每次多分配约 3 次。计时包含调度，堆计数覆盖整个进程。

## 为 HTTP 和 WebSocket 路由启用 TLS

[HTTPS 路由示例](../lib/bindings/xhttp-server/examples/route_https_over_loopback.xl) 从明文颜色路由继续。冻结后调用 `router.startTls(engine, address, config, context)`，用验证过证书的客户端请求 `/colors/blue`，预期输出 `200 blue`。第五个实参可以传 `TlsStreamOptions`。服务只在配置证书选择器或会话恢复回调时额外持有 TLS 上下文，启动失败回滚，正常启动则在最终关停时释放。

[同端口回环测试](../lib/bindings/xws-server/test/route_tls_contract.xl) 同时提供 HTTPS 健康检查和 WSS 房间。错误来源和无权访问的房间均返回 403。客户端进入公开房间后关闭 HTTP 服务，已升级的连接还能收发消息，正常关闭后只释放一次路由回调。Windows 和 Linux 均已验证源码和安装包、静态和动态独立程序、下游共享模块及卸载。[双平台复验](../dev/release-materials/provenance/xrt-xhttp-server-routes-candidate-20261216.json)补齐了早期 Ubuntu 无法启动时缺少的 Linux 记录。[HTTPS 与 WSS 路由回执](../dev/release-materials/provenance/xrt-xhttp-server-router-tls-candidate-20261214.json)

下面的命令分别测试固定证书和证书选择器。将 `--linkage` 换为 `dynamic` 时使用新的输出目录。

```powershell
python tools/check_xhttp_server_bench.py --xl $xl --xhttp-build $xhttpBuild --workload router_tls --linkage static --out "$env:TEMP/xhttp-router-tls-static"
```

Windows 四组测试中，首次建表、启动、握手并完成一次 GET 比手写 C 多分配 25 次。复用 TLS 连接时，每次 GET 的分配中位数多 3 次，耗时中位数为 C 的 1.004 至 1.089 倍。对照实验把方法、路径、参数名和响应类型提前创建，后两项由回调捕获，首次差额增至 26 次，稳态降至 1 次。`params.value("id")` 把借用的五字节路径参数复制为独立的 `bytes`。两侧共用客户端和证书选择器，计时不含服务关停。

## 分阶段接收 HTTP 上传

[上传示例](../lib/bindings/xhttp-server/examples/stream_upload_over_loopback.xl) 在本机发送一次分块的 `POST /upload/note`，预期输出 `200 streamed`。在 `headers` 中设置本次请求的字节上限，再选择缓冲、流式接收、丢弃或拒绝。采用流式接收时，`body` 中的 `chunk.size` 读取当前片段的长度。若需在回调返回后保存正文，请在返回前调用 `chunk.copy()`。完整请求处理函数可通过 `request.bodyBytes` 核对总长度。

[正常用例](../lib/bindings/xhttp-server/test/route_events_contract.xl) 在同一连接上切换四种策略，验证二进制正文、暂停恢复和借用失效。[故障用例](../lib/bindings/xhttp-server/test/route_events_failures.xl) 验证注册失败后可重试，只有成功注册才把最终通知责任交给路由表，并检查超限和回调异常的响应。

```powershell
& $xl run lib/bindings/xhttp-server/examples/stream_upload_over_loopback.xl
python tools/check_xhttp_server_bench.py --xl $xl --xhttp-build $xhttpBuild --workload stream --linkage static --out "$env:TEMP/xhttp-server-stream-static"
python tools/check_xhttp_server_bench.py --xl $xl --xhttp-build $xhttpBuild --workload stream --linkage dynamic --out "$env:TEMP/xhttp-server-stream-dynamic"
```

Windows 六组对照分别测量读取片段长度、逐片复制、暂停后恢复。首次计入建表、注册、启动、连接和一次上传，xlang 比同一程序中的手写 C 多分配 33 次。复用连接再传 48 次，每次分配中位数相同，耗时中位数为 C 的 1.061–1.094 倍。回调进入、错误作用域、借用检查和持有释放仍有成本。测量时机器上有其他构建，时间只供参考。[流式路由回执](../dev/release-materials/provenance/xrt-xhttp-server-stream-routes-candidate-20261214.json)

## 从离线邮件内容开始

[邮件教程和运行命令](../lib/bindings/xmail/README.md)从字段折行、二进制附件、传输编码与字符集开始，再练习地址、日期、整封邮件、分段文件名、分段正文和嵌套 MIME 树。最后练习组装邮件、写入并读回附件、跨块换行以及整封邮件的一次性和流式输出。Windows 与 Linux 各运行 15 份契约和故障用例、16 个示例。每个平台源码通过 62 项，还原后的原生包通过 189 项，后者含 3 项原生绑定拒绝测试。静态和动态两种链接方式都已运行独立程序、共享模块及卸载测试。

消息及四种游标各自持有输入字节。解析或推进时，XRT 直接读取输入。派生游标能在原消息关闭后继续工作。读取字段时复制所选片段，保留空字段与缺失字段的区别。清单按上游符号去重，地址校验与地址拆分共用一个函数，直接打开和从消息派生的两种游标也各自共用初始化函数。另核对了 57 个常量、83 个字段访问入口和输出回调。[分配失败与重试](../lib/bindings/xmail/test/message_failures.xl)逐次注入失败，再检查重复执行后的存活对象数、存活字节数和内存错误计数。

`Tree.parse` 由 XRT 复制原始报文并管理所有节点。`Part` 子视图会保活整棵树，树显式关闭后原有节点和别名均不可再读。只在调用方索取字节时复制对应片段。已验证中文分段文件名、二进制附件、转发邮件、空正文、六种解析预算、三种显式兼容标志及分配失败回滚。[嵌套附件测试](../lib/bindings/xmail/test/tree_contract.xl) · [错误和堆检查](../lib/bindings/xmail/test/tree_failures.xl)

[邮件四库检查工具](../tools/check_xmail_products.py)按上游声明复核 280 个函数、99 个结构或枚举、316 个字段、4 个别名、1 个回调、115 个枚举值和 98 个宏。工具将完整产品编译成独立目标文件以便检查依赖。完整的邮件传输代码使用 `__xrtNetConnect`、`__xrtNetStreamRecv` 和 `__xrtNetStreamWait`，12 月 14 日的宿主符号表没有提供这三个接收绝对截止时间的函数。[12 月 19 日已修复并复验](#2026-12-19-邮件传输宿主)。协议库还需要共享邮件内部接口。旧组合包的消息树、组装、解析和协议客户端仍在使用原入口，本候选没有覆盖发布目录。

[双平台复现](../dev/extlibs/xrt-integration/xmail-transport-link-20261214/README.md)确认上游公开头缺少这三处声明。加入同版内部声明并合并四库目标文件后，89 个 XRT 导入中仍有这三项未登记。Windows 的 `xl.dll` 和 Linux 的 `libxl.so` 都导出它们，但两端 JIT 与独立 AOT 的扩展查询均返回空。此项只验证声明、导入和查询，未收发邮件。[链接诊断回执](../dev/release-materials/provenance/xrt-xmail-transport-link-20261214.json)

返回新数据的函数用内联适配保留长度并移交 XRT 内存。写入外部缓冲区的 `Write` 接口还需要同时保留布尔状态和输出长度。以 `xrtMailBase64Write` 编码一个字节为例，空指针查询返回成功和 6，容量为 6 时返回失败和 6，容量为 7 时返回成功和 6。最后一个字节用于写入末尾的零。当前 `@c_outputs(-1,5)` 要求首项为 `c_int`，不能用它直接声明布尔返回值。可用以下命令复现。

```powershell
python dev/extlibs/xrt-integration/xmail-write-output-20261214/check.py --xl $xl --out "$env:TEMP/xmail-write-output"
```

2026-12-15 用 xlang 0.8.0 在 Windows 和 Linux 复测。[原生写入对照](../lib/bindings/xmail/test/write_peer.c)覆盖当前 87 个离线函数中尚未映射的 22 个，已接入 `tools/check_xmail_content.py`。每端用源码及安装包默认、动态、静态模式执行 JIT 和独立 AOT。每个函数均测试空指针查询、非空零容量、少一个字节及恰好够用的重试。两次短写都保留所需长度与原缓冲区。另检查空输入、带零字节的正文、缺失 MIME 参数及参数来源视图。

- 17 个文本输出需要为终止零字节额外留一字节，5 个二进制输出可用原始长度。参数查询的短写返回 `XMAIL_NEXT_ERROR`，找不到时返回 `XMAIL_NEXT_END` 且无错误。其余 21 个接口短写返回 `false`。
- 两种短写的错误种类均为 `XERR_RANGE`。在本组输入中，Base64 解码和按 Base64 解码的消息正文返回 `xrt.core` 的错误码 2，其余 20 个返回 `xrt.mail` 的错误码 0。保留原始错误域、错误码和消息是验收条件。
- [双端回执](../dev/release-materials/provenance/xrt-xmail-write-controls-20261215.json)复核本地 `54b6942f`、远端 `d6c5d485` 与锁定版本的四个产品。两种链接模式都拒绝直接布尔投影及未声明所有权的诊断输出。双输出实验的三个调用处均生成失败时清空结果的代码，短写抛出异常而调用者拿不到长度。另以 `c9082e66` 重新核对网络接口，两端仍缺少上文三项宿主查询。语言层仍为 65/89，本轮没有修改编译器或宿主。

[性能对照](../lib/bindings/xmail/bench/mime.xl)用四字节输入测试 Base64 编码和解码。41 对进程各自先调用一次，再执行 1000 次，两个分支均立即消费结果长度。首次调用耗时中位数为手写 C 的 1.014–1.112 倍，预热后为 1.050–1.215 倍。每次调用两边的分配中位数都是一次。另有参数校验、状态与所有权处理，动态包还需要在初始化时解析宿主符号。该结果不涵盖跨调用保留返回值、启动绑定或整封邮件。[原始输入与回执](../dev/release-materials/provenance/xrt-xmail-content-candidate-20261214.json)

[短邮件基准](../lib/bindings/xmail/bench/message.xl)在同一独立程序内调用同一份原生库。每种链接和场景交替执行 21 对进程，分别测首次调用和随后 256 次操作，计时不含进程启动和模块初始化。下表列出静态和动态两个预热中位数的范围，时间单位为微秒。每次解析都校验两个同名字段。分段场景只遍历两段，不取正文。

| 操作 | 手写 C | xlang | 每次分配次数，C / xlang |
| --- | ---: | ---: | ---: |
| 解析并读取字段数 | 0.154–0.170 | 10.244–11.270 | 0 / 3 |
| 解析并取第二个同名字段 | 0.257–0.308 | 11.986–12.667 | 0 / 5 |
| 解析并遍历分段 | 0.305–0.343 | 20.841–23.026 | 0 / 6 |
| 复用消息查找，C 借用字段 | 0.121–0.132 | 4.087–4.450 | 0 / 2.012 |
| 复用消息查找，C 也复制名称和值 | 1.761–2.039 | 3.827–4.238 | 2 / 2.012 |

前三行的 xlang 首次调用耗时为 C 的 5.95–16.22 倍，预热后为 41.10–68.23 倍。C 在栈上保存视图，xlang 每次创建受管视图都要持有输入、登记生命周期、校验访问并关闭。后两行复用消息，创建和关闭成本分摊到 256 次查找。即使两端都复制两个结果，xlang 仍有错误处理、有效性检查和返回值管理等成本，预热耗时为 C 的 2.08–2.17 倍。当前候选未达到零额外开销。[消息接入回执及原始样本索引](../dev/release-materials/provenance/xrt-xmail-message-candidate-20261214.json)

[消息树性能对照](../lib/bindings/xmail/bench/tree.xl)使用同一份 402 字节、4 节点的邮件。每个平台、链接方式和场景各运行 21 对进程，首次调用后重复 128 次。下表为各链接方式耗时中位数与手写 C 的比值，计时不含进程启动和模块初始化。附件测试的两端均把文件名和正文复制为独立字节串并在树释放后读取长度。

| 操作 | Windows 预热 | Linux 预热 | 两端首次调用 | 每次分配次数，C / xlang |
| --- | ---: | ---: | ---: | ---: |
| 解析并统计 | 1.59–1.65 | 1.22–1.50 | 1.69–2.25 | 2 / 5 |
| 读取嵌套节点 | 2.82–3.36 | 1.63–2.84 | 2.50–3.69 | 2 / 15 |
| 保存附件名和正文 | 2.51–2.74 | 1.61–2.04 | 2.01–3.38 | 4 / 14 |

原生 C 的树描述符保存在栈上。xlang 为树分配持有对象，还需要登记根和子视图、查找节点、检查访问、处理错误并释放控制记录。性能目标仍未达成。[双平台回执、输入及样本索引](../dev/release-materials/provenance/xrt-xmail-tree-candidate-20261214.json)

[流式输出](../lib/bindings/xmail/src/stream.xl)为同一个 `xmailwriteproc` 保留两种寿命。`Builder` 持有并跟踪回调，释放时归还引用。其余九个组装操作直接调用上游函数。`DotWriter` 每次调用只使用当次回调。两者都将 `WriteChunk` 限定到回调内，按需复制。上游点号写入器在返回时提交局部状态，适配代码额外拒绝同一对象的递归写入，防止覆盖内层结果。回调内关闭时先使别名失效，退出活动调用再释放。已验证[分段往返](../lib/bindings/xmail/test/stream_contract.xl)、[拒绝、抛错和恢复](../lib/bindings/xmail/test/stream_failures.xl)以及[逐次分配失败](../lib/bindings/xmail/test/stream_allocations.xl)。每个平台每种链接方式的 8 轮检查均覆盖分配预算 0 到 50 的失败与重试，各有 31,576 次分配和等量释放，存活计数与字节数未增长。

[输出性能对照](../lib/bindings/xmail/bench/stream.xl)在同一独立程序中用相同输入，回调只累加输出长度。组装器写一个字段、空行和指定块数的正文。点号写入器处理跨块换行和两处行首点号，再写终止行。每个平台、链接方式和场景交替运行 21 对进程，每个进程计时首次操作及随后 128 次，排除进程启动与模块初始化。下表为静态及动态两种链接下的耗时中位数范围，单位为微秒。

| 操作 | Windows 预热 C / xlang | Linux 预热 C / xlang | 两端首次 C / xlang | 每次分配 C / xlang |
| --- | ---: | ---: | ---: | ---: |
| 组装 1 块正文 | 1.065–1.280 / 30.177–34.049 | 0.430–0.977 / 10.923–27.646 | 5.9–32.2 / 29.5–114.9 | 0 / 11 |
| 组装 32 块正文 | 2.935–4.321 / 147.675–149.285 | 1.376–3.312 / 49.902–116.997 | 6.6–33.3 / 67.9–231.9 | 0 / 11 |
| 点号转义和结束 | 0.126–0.128 / 25.214–27.071 | 0.080–0.117 / 8.815–20.483 | 0.6–5.5 / 25.3–98.0 | 0 / 7 |

手写 C 在栈上保存状态。xlang 还需要分配受管对象、建立捕获环境、登记和检查活动视图、进入和退出回调、传播错误与回收引用。组装器每次输出还会保留和释放回调引用。两端均未复制输出块，未测量 `chunk.copy()` 的成本。地址列表另需固定数组、分配临时记录、遍历并填入各字符串的地址和长度。性能目标仍未达成。[流式输出回执和样本索引](../dev/release-materials/provenance/xrt-xmail-stream-candidate-20261214.json)

[参数查找](../lib/bindings/xmail/examples/read_parameter.xl)用 `Param.find` 调用 `xrtMailParamFind`。缺失返回 `null`，空值保留为零长度字节串，格式错误会抛出原生异常。结果接管上游分配的原始字节，只在字符集或语言标签借用输入时持有它。读取值时保留引用，读取标签时复制对应片段。已验证[乱序分段、回退名称、未知字符集和关闭后的访问](../lib/bindings/xmail/test/param_contract.xl)及[错误和分配回滚](../lib/bindings/xmail/test/param_failures.xl)。每个平台每种链接方式覆盖分配预算 0 到 15 的失败并重试，8 轮共 3,136 次分配与等量释放，存活块数和字节数保持不变。

[参数查找性能](../lib/bindings/xmail/bench/param.xl)使用同一份带普通文件名和两段扩展文件名的输入。每个平台、链接方式和场景交替运行 21 对进程，每个进程先计一次，再计 128 次。表中为耗时中位数相对于手写 C 的倍数，不含进程启动与模块初始化。保存场景中两端均接管解码值并复制两个标签。

| 操作 | Windows 预热 | Linux 预热 | 两端首次调用 | 每次分配 C / xlang |
| --- | ---: | ---: | ---: | ---: |
| 未命中 | 16.03–16.98 | 6.85–14.00 | 2.91–7.29 | 0 / 3 |
| 命中并读取段数和值长度 | 4.91–5.02 | 2.72–4.65 | 3.46–6.12 | 1 / 6 |
| 保存值和两个标签 | 3.06–3.21 | 2.35–3.27 | 2.80–4.75 | 4 / 8 |

生成代码在调用前为可能返回的对象预留根记录。即使未命中也有分配成本，命中还涉及对象存储、字节值管理、输入保活、访问检查、错误处理和释放。[参数查找回执和原始样本索引](../dev/release-materials/provenance/xrt-xmail-param-candidate-20261214.json)

### 整封邮件和输出方式

[`Message`](../lib/bindings/xmail/src/compose.xl) 用 XRT 初始化默认值。[生成工具](../tools/generate_xmail_compose.py)按上游结构顺序展开 34 个输入，三个操作共享同一套字段映射。`valid()` 保留布尔判定。编译器在清理数组时会传播原生错误，方法把邮件诊断保存在 `validationError`。分隔符校验失败时 XRT 可以只返回 `false`。数组形状和分配错误继续抛出。`compose()` 接管完整输出，`composeWrite()` 在成功时返回长度，拒写或回调抛错后可能已输出部分字节。

[整封邮件测试](../lib/bindings/xmail/test/compose_contract.xl)验证七节点 MIME 树、普通和内嵌附件、密送地址不写入报文、自动生成的日期和编号，以及嵌套调用。[回调错误测试](../lib/bindings/xmail/test/compose_failures.xl)检查输出前拒绝、已写前缀、输入固定和分块过期。[分配失败检查](../lib/bindings/xmail/test/compose_allocations.xl)对预算 0 至 71 逐一注入故障并复用原消息重试。两端每种链接方式均执行 8 轮，记录 66,240 次分配和相同数量的释放，存活块数和字节数未增长。

[手写 C](../lib/bindings/xmail/bench/compose_reference.h)和 [xlang](../lib/bindings/xmail/bench/compose.xl) 在同一个程序中组装固定的 1,194 字节邮件，计时后再逐字节比较。每个平台和链接方式交替运行 21 对进程。首次操作包含创建和填写消息，预热一批 128 次共用一份新建消息。流式场景只统计每块的长度。下表列出静态和动态耗时中位数相对 C 的倍数，以及每次操作的分配次数。进程启动和模块加载不在计时内。

| 操作 | Windows 预热 | Linux 预热 | 两端首次调用 | 首次分配 C / xlang | 预热平均分配 C / xlang |
| --- | ---: | ---: | ---: | ---: | ---: |
| 校验 | 7.33–8.02 | 3.80–7.00 | 12.00–21.14 | 0 / 353 | 0 / 20.62 |
| 完整字节 | 2.06–2.08 | 1.57–1.97 | 5.23–7.42 | 8 / 362 | 8 / 29.62 |
| 流式计数 | 3.71–3.80 | 2.48–3.45 | 6.88–8.90 | 7 / 364 | 7 / 31.62 |

生成的 C 每次从对象复制 13 个字符串，持有并固定 13 个输入数组，分配、遍历和释放 5 张临时表。附件字节直接借用。另有字段查找、长度检查、错误作用域、引用计数及回调管理成本。开发对照把相同参数放在局部变量中，仍由编译器映射到同样的 C 结构。该对照消除了字段字符串复制，预热后三种操作每次平均分配分别为 6.47、14.47 和 17.47 次，仍高于手写 C。对照仅用于分析，不增加公共接口。可用以下命令在隔离安装目录复跑，动态链接时把 `static` 换成 `dynamic` 并更换输出目录。[回执与样本索引](../dev/release-materials/provenance/xrt-xmail-compose-candidate-20261214.json)

```powershell
python tools/check_xmail_bench.py --xl $xl --workload locals --linkage static --pairs 21 --warm 128 --out "$out/locals-static"
```

## POP3 离线解析和命令组装

[验收回执](../dev/release-materials/provenance/xrt-xpop3-wire-candidate-20261215.json)复核本地与远端 XRT `fc10b6bd`，其中 XMail 和 XPOP3 产品树、合并头、模块清单及许可证与锁定版本一致。两个候选包一起安装和还原。完整 POP3 产品的独立目标文件含 47 个公开函数、10 种记录和枚举、23 个字段、1 个别名、17 个宏和 10 个枚举值。该文件需要 22 个邮件符号，完整网络客户端仍待接入。

- 离线提供者只启用 `XPOP3_MODULE_POP3`，含 9 个上游入口、5 种记录和 12 个字段。XMail 提供从同版本合并头逐字节提取的内部声明和内联函数。构建时检查 XMail 包名、版本、模块和 3 份头文件，将它们和 XPOP3 实现一起计算绑定摘要。POP3 提供者只需宿主的 `xrtMalloc`、`xrtFree` 和 `xrtSetErrorInfo`。
- [语言接口](../lib/bindings/xpop3/src/wire.xl)用 19 个签名映射 8 个原生函数，提供 16 个常量。两种标记查询直接声明。其余方法投影成功状态、借用区间或接管带显式长度的 XRT 输出。回复中的 `-ERR` 表示服务器拒绝，格式正确时可正常读到状态和正文范围。`CommandWrite` 仍需保留短写长度和诊断。[四个练习](../lib/bindings/xpop3/README.md)依次讲解拆行、邮箱统计、扩展能力与命令拼接。
- 首次动态联测仅声明包依赖，生成代码未初始化 XMail，上游测试调用邮件正文解码时中断。现已在 XPOP3 中显式导入 XMail。[上游测试入口](../tools/check_xpop3_host.py)只导入 XPOP3，覆盖两种链接方式的 JIT 与独立 AOT。4 个测试函数还在 `54b6942f` 的独立 GCC 构建中通过，覆盖 UIDL 的 6 个长度边界和全部 256 个字节值。
- Windows 和 Linux 分别恢复 67 和 66 个文件。每端核对 51 份编译输入。5 个契约和 4 个示例完成 18 次源码执行、57 次安装包执行及 288 次独立进程复跑。10 组共享模块各调用两次，核对模块和动态依赖均已卸载。另有 5 项映射检查、26 项通用检查、9 个错误函数类型、6 个字段或常量反例及 12 个语言反例。

[手写 C](../lib/bindings/xpop3/bench/reference.c)和 [xlang](../lib/bindings/xpop3/bench/wire.xl)共用已安装的提供者。11 对进程交替测试。表中为首次操作 → 1,000 次热态均值的中位数，单位为微秒每次，顺序为 C/xlang。预建输入和启动不计时。计时包括循环、结果检查和必要的释放。

| 操作 | Windows 静态 | Windows 动态 | Linux 静态 | Linux 动态 | 分配 C/xlang |
|---|---|---|---|---|---|
| 状态行 bytes | 1.1/3.1 → 0.014/0.126 | 0.4/2.3 → 0.013/0.128 | 0.3/0.5 → 0.012/0.088 | 0.3/0.7 → 0.016/0.139 | 0/0 |
| 状态行 Buffer | 1/7.5 → 0.016/0.783 | 0.4/8.4 → 0.016/0.809 | 0.3/1.5 → 0.014/0.291 | 0.3/2.7 → 0.019/0.84 | 0/0 |
| 邮箱总量 | 1.3/5.1 → 0.035/0.114 | 0.6/4.8 → 0.033/0.121 | 0.3/0.7 → 0.02/0.078 | 1/1.3 → 0.027/0.121 | 0/0 |
| 邮件大小 | 1.1/5.7 → 0.013/0.111 | 0.5/5.1 → 0.013/0.12 | 0.3/0.6 → 0.013/0.07 | 0.3/0.8 → 0.016/0.111 | 0/0 |
| 唯一标识 | 1.1/6.9 → 0.011/0.108 | 0.4/5.1 → 0.012/0.113 | 0.3/0.7 → 0.011/0.077 | 0.3/0.9 → 0.012/0.12 | 0/0 |
| 能力行 | 1.1/7.3 → 0.011/0.126 | 0.4/7 → 0.011/0.123 | 0.2/0.7 → 0.01/0.092 | 0.3/0.8 → 0.01/0.124 | 0/0 |
| 查询已知能力 | 1.4/8.3 → 0.012/0.021 | 0.4/5.8 → 0.012/0.021 | 0.3/0.6 → 0.011/0.024 | 0.3/0.6 → 0.023/0.029 | 0/0 |
| 组装文本命令 | 1.6/10.1 → 0.374/0.515 | 1.1/9.7 → 0.391/0.505 | 0.4/1 → 0.091/0.184 | 2.1/2.8 → 0.324/0.537 | 1/1 |
| 组装字节命令 | 1.6/10.4 → 0.38/0.503 | 1/10.2 → 0.392/0.505 | 0.5/1 → 0.091/0.188 | 3.3/2.9 → 0.319/0.542 | 1/1 |
| 非法邮件序号 | 6.8/20 → 0.889/2.611 | 6.2/21.4 → 0.851/2.636 | 1/2.8 → 0.227/0.777 | 2.3/5 → 0.934/2.111 | 1/2 |

解析时不复制输入，xlang 还需要处理调用状态、字节范围和结果。Buffer 需要借用与释放。组装时两边均由上游查询长度再写入，xlang 另有所有权移交和释放管理。错误场景两边都检查原生诊断，xlang 捕获异常时观测到一次额外分配。候选尚未达到零额外开销，原有组合包和正式交付保持原状。

## SMTP 离线回复与命令

[双平台回执](../dev/release-materials/provenance/xrt-xsmtp-wire-candidate-20261215.json)核对本地与远端 XRT `fc10b6bd`。XMail 和 XSMTP 两个产品与锁定版本的文件和清单相同。完整 SMTP 目标文件核对 43 个公开函数、10 种记录和枚举、31 个字段、1 个别名、17 个宏及 11 个枚举值，需要 25 个邮件符号。当前安装包只启用 `XSMTP_MODULE_SMTP`。离线提供者有 9 个上游函数、3 种记录、12 个字段，依赖同批 XMail 的头文件和 3 个 XRT 宿主符号。

- [语言接口](../lib/bindings/xsmtp/src/wire.xl)以 18 个签名覆盖 8 个函数和 16 个常量。文本路径校验与名称查表直接声明。其余接口保留字节长度和原生诊断，将借用地址转成字节范围，或移交 XRT 生成的命令。外部缓冲区写入和网络客户端仍待接入。
- [四个示例](../lib/bindings/xsmtp/README.md)从单行状态码到多行回复，再到能力合并和命令组装。每次成功读入一行才返回新状态。换码、超过限制和终止后继续读取均有独立测试。能力合并先核对各区段边界，再借用原始输入。调用者需保证该输入内容没有变化。
- Windows 与 Linux 各复核 57 份编译输入。6 个契约和 4 个示例完成 20 次源码执行、63 次安装包执行和 320 次独立进程复跑。12 组共享模块各调用两次并核对卸载。上游的回复、能力与命令测试在独立 GCC 和两种安装包的 JIT、独立 AOT 下通过。另完成 4 项映射测试、26 项通用检查、9 个错误函数类型、6 个字段或常量反例及 13 个 xlang 反例。
- [共用验收工具](../tools/check_xmail_wire.py)复用 XMail 依赖校验、原生声明探针和安装包核对逻辑。沿用上批 POP3 归档还原的安装包，每端另做 57 次语言程序执行和 4 次原始测试执行，核对导入清单、输出和旧包哈希。

[手写 C](../lib/bindings/xsmtp/bench/reference.c)和 [xlang](../lib/bindings/xsmtp/bench/wire.xl)使用相同的安装包。每项运行 11 对进程。表中为首次操作 → 1,000 次热态均值的中位数，单位为微秒每次，顺序为 C/xlang。启动与输入准备不计时。合并 SIZE 使用预先解析好的能力记录，计入重新借用输入和检查边界的成本。

| 操作 | Windows 静态 | Windows 动态 | Linux 静态 | Linux 动态 | 分配 C/xlang |
|---|---|---|---|---|---|
| 单行 bytes | 0.3/1.7 → 0.013/0.138 | 0.4/1.8 → 0.013/0.14 | 0.3/0.8 → 0.011/0.104 | 0.3/0.9 → 0.016/0.155 | 0/0 |
| 单行 Buffer | 0.3/6.4 → 0.016/0.842 | 0.4/8.7 → 0.014/0.823 | 0.3/2.2 → 0.025/0.358 | 0.3/7.2 → 0.018/0.863 | 0/0 |
| 初始化并读两行 | 0.3/5 → 0.034/0.368 | 0.6/6.2 → 0.035/0.37 | 0.4/1.6 → 0.031/0.32 | 1/2.7 → 0.035/0.413 | 0/0 |
| 拆分 SIZE | 0.2/3.3 → 0.012/0.13 | 0.3/5.2 → 0.012/0.125 | 0.2/1.1 → 0.012/0.106 | 0.3/1.1 → 0.012/0.138 | 0/0 |
| 合并 SIZE | 0.4/5.2 → 0.015/0.133 | 0.4/5.7 → 0.015/0.121 | 0.4/1.4 → 0.018/0.103 | 2.4/2.1 → 0.019/0.142 | 0/0 |
| 路径校验 | 0.2/4.5 → 0.013/0.019 | 0.3/5.5 → 0.015/0.02 | 0.3/1 → 0.018/0.022 | 0.3/1 → 0.019/0.023 | 0/0 |
| 能力查表 | 0.4/5.4 → 0.008/0.016 | 0.4/6.1 → 0.007/0.017 | 0.3/0.9 → 0.009/0.019 | 0.3/0.7 → 0.009/0.026 | 0/0 |
| 组装文本命令 | 1/7.6 → 0.38/0.521 | 1.3/9.6 → 0.379/0.514 | 0.6/2 → 0.119/0.234 | 2.2/3.3 → 0.39/0.538 | 1/1 |
| 组装字节命令 | 1.1/8.8 → 0.381/0.538 | 1.1/9.4 → 0.403/0.54 | 0.6/2.2 → 0.122/0.224 | 2.7/5.1 → 0.492/0.725 | 1/1 |
| 无效状态码 | 5.2/16.1 → 0.874/2.641 | 6/21.7 → 0.837/2.581 | 1.2/4.2 → 0.292/0.753 | 2.8/6 → 0.755/2.027 | 1/2 |

两行回复的 C 版本原地更新栈上的解析器，xlang 还需传递并提交值类型状态、处理结果和错误。成功解析未观察到新增分配，耗时仍有差距。命令输出两侧均分配一次。错误路径两侧都核对错误码，xlang 捕获异常时多分配一次。结果仅适用于隔离候选。

## IMAP 离线响应与命令

[双平台回执](../dev/release-materials/provenance/xrt-ximap-wire-candidate-20261215.json)复核了本地 XRT `d42d5395` 和当时的远端 `fc10b6bd`。两者的 XMail、XIMAP 产品树和合并头都与锁定基线相同。两个平台的独立 GCC 对照使用 `fc10b6bd` 的 XRT 2.1.0，安装包使用 xlang 0.8.0 配套的 XRT 2.0.0。

- 完整目标文件核对 101 个公开函数、41 种记录和枚举、117 个字段、1 个别名、43 个宏和 41 个枚举值，依赖 25 个邮件符号。离线提供者仅启用 `XIMAP_MODULE_IMAP`，导出 13 个上游函数。宿主提供分配、释放和设置错误的 3 个符号。枚举的大小和对齐进入装载契约，逐项数值由声明探针校验。
- [语言接口](../lib/bindings/ximap/src/wire.xl)以 28 个签名覆盖 11 个函数，并提供 41 个常量。文本形式的单词校验、序号集合校验和能力查表直接声明。借用的字段转成字节范围，保留缺失与空文本的区别。游标每步重新借用同一输入，只在成功或到达末尾后返回新状态。外部写入接口 `QuoteWrite` 和 `CommandWrite` 仅在原生层可用。
- [五个示例](../lib/bindings/ximap/README.md)依次练习读取完成响应、提取邮件数、识别 literal、遍历能力和组装命令。测试覆盖 31 种能力、63 位长度和 64 位数字上限、畸形输入、可变缓冲区释放、失败重试以及分配失败恢复。
- Windows 和 Linux 各核对 67 份编译输入。7 个契约和 5 个示例完成 24 次源码执行、75 次安装包执行（含宿主拒绝测试）和 384 次独立进程复跑。14 组共享模块各调用两次并核对卸载。5 组原始测试在独立 GCC 和两种安装包的 JIT、独立 AOT 下通过。另有 4 项映射测试、26 项通用检查、13 个错误函数类型、7 个字段或常量反例和 15 个语言反例。
- [共用工具](../tools/check_xmail_wire.py)改动后，沿用已归档的 POP3 和 SMTP 安装包，每端分别复跑 57、63 次语言程序及各 4 次原始测试，复核包与审计文件哈希、导入清单和输出。

[手写 C](../lib/bindings/ximap/bench/reference.c)和 [xlang](../lib/bindings/ximap/bench/wire.xl)使用同一安装包，每项运行 11 对进程。表格按 C/xlang 列出首次调用 → 1,000 次热态均值的中位数，单位为微秒每次。进程启动和输入准备不计时。计时包含循环、分支、输出检查和结果释放。

| 操作 | Windows 静态 | Windows 动态 | Linux 静态 | Linux 动态 | 分配 C/xlang |
|---|---|---|---|---|---|
| 响应 bytes | 1.3/3.7 → 0.028/0.182 | 0.7/2.5 → 0.028/0.185 | 0.4/0.8 → 0.025/0.135 | 3.7/1.4 → 0.025/0.185 | 0/0 |
| 响应 Buffer | 1.2/7 → 0.029/0.862 | 0.7/8.5 → 0.029/0.842 | 0.4/2 → 0.035/0.418 | 2.6/3 → 0.033/0.756 | 0/0 |
| literal 标记 | 1.2/5 → 0.01/0.168 | 1.5/5.4 → 0.01/0.15 | 0.3/0.8 → 0.01/0.12 | 1.7/1 → 0.009/0.13 | 0/0 |
| 响应码 | 2.1/7.7 → 0.032/0.209 | 1.9/5.8 → 0.032/0.194 | 0.5/0.9 → 0.033/0.147 | 3.1/1.8 → 0.037/0.224 | 0/0 |
| 数字响应 | 1.9/8 → 0.026/0.185 | 1.6/8.6 → 0.027/0.189 | 0.4/1 → 0.026/0.139 | 4.2/1.8 → 0.03/0.193 | 0/0 |
| 无数字响应 | 1.8/10.2 → 0.006/0.182 | 1.7/8.1 → 0.006/0.115 | 0.2/0.6 → 0.004/0.072 | 1.7/0.8 → 0.005/0.101 | 0/0 |
| 两个词与结束 | 1.9/11.7 → 0.029/0.437 | 0.8/12.3 → 0.029/0.457 | 0.5/1.8 → 0.033/0.33 | 2.6/2.8 → 0.035/0.468 | 0/0 |
| 单个词 | 1.3/9.1 → 0.011/0.021 | 0.5/7.5 → 0.01/0.021 | 0.3/0.5 → 0.009/0.023 | 1.9/0.7 → 0.011/0.024 | 0/0 |
| 序号集合 | 1.4/8.7 → 0.015/0.037 | 0.9/9.8 → 0.015/0.038 | 0.3/0.6 → 0.016/0.035 | 2.1/0.8 → 0.018/0.046 | 0/0 |
| 能力查表 | 2.2/9.3 → 0.011/0.021 | 0.8/10 → 0.011/0.023 | 0.4/0.7 → 0.01/0.02 | 2/0.8 → 0.011/0.021 | 0/0 |
| 引用参数 | 2.6/12 → 0.364/0.498 | 3.3/18.3 → 0.412/0.58 | 0.5/1.3 → 0.09/0.19 | 3.1/2.2 → 0.313/0.479 | 1/1 |
| 文本命令 | 2.8/13.1 → 0.415/0.55 | 4/13.4 → 0.414/0.579 | 0.7/1.6 → 0.158/0.284 | 4.9/3.1 → 0.342/0.51 | 1/1 |
| 字节命令 | 2.7/14 → 0.4/0.537 | 2.7/15.7 → 0.408/0.568 | 0.7/1.5 → 0.163/0.255 | 4.2/3.4 → 0.361/0.506 | 1/1 |
| 错误状态 | 9.4/24.2 → 0.851/2.597 | 7.7/23.7 → 0.867/2.587 | 1.3/3.8 → 0.271/0.944 | 4.4/5.9 → 0.798/2.163 | 1/2 |

成功解析未观测到新增分配。xlang 还需处理错误状态、把各字段的地址和长度转为值、在每一步往返传递游标。可变缓冲区有借用和解除借用的成本。命令和引用参数两侧各分配一次，失败时 xlang 捕获异常多分配一次。热态时间仍有差距，不能据此宣称零开销。

## IMAP 结构化数据和正文

[数据与正文回执](../dev/release-materials/provenance/xrt-ximap-data-candidate-20261215.json)在首批离线接口上加入 `XIMAP_MODULE_IMAP_DATA` 和 `XIMAP_MODULE_IMAP_BODY`。上游的 25 个产品树、50 个合并头、清单和许可证在本地 `5310db4a` 及远端 `fc10b6bd` 与基线相同。两个隔离安装包使用 xlang 0.8.0 配套的 XRT 2.0.0。独立 GCC 对照使用 `d42d5395` 的 XRT 2.1.0。

- [语言接口](../lib/bindings/ximap/src/wire.xl)现以 94 个签名映射 33 个函数和 54 个常量。原生离线包覆盖 36 个函数、29 种记录和枚举、85 个字段。另逐一验证 25 种语言记录的大小、对齐、87 个字段的类型与偏移。`StringWrite` 与上批的两个外部写入接口仅在原生层可用。
- [新增六个示例](../lib/bindings/ximap/README.md)展示 NIL 与空串、邮箱状态、序号集合、FETCH 续读、正文参数和多部分邮件。游标记录范围和位置，任一调用失败都可以重新使用原状态。范围检查能发现输入过短，调用者还需保证原始内容不变。FETCH 续读后使用新片段计算位置。
- 每端复核 149 份编译输入。16 个契约和 11 个示例完成 54 次源码执行、165 次安装包执行（含宿主拒绝测试）及 864 次独立进程复跑。32 组共享模块各调用两次，验证实际卸载。另通过 4 项映射检查和 26 项通用测试，拒绝 36 个错误函数类型、11 个布局或常量反例及 21 个语言反例。
- 上游三个测试程序的 16 组测试在独立 GCC、安装后静态与动态 JIT、独立 AOT 下通过。三个故障程序在独立 GCC 下分别核对数据、正文、语义，合计 15 个无分配正例、138 个常规错误及 138 个诊断分配失败用例。语言测试另校验错误信息、失败重试、可变缓冲区释放和分配计数。

[手写 C](../lib/bindings/ximap/bench/reference.c)和 [xlang](../lib/bindings/ximap/bench/wire.xl)使用同一安装包。回执保留全部 24 项，下表列出新增 10 项。每项运行 11 对进程。表格按 C/xlang 列出首次调用 → 1,000 次热态均值的中位数，单位为微秒每次。进程启动和输入准备不计时，包含循环、分支、检查和结果释放。子部分和参数两项包含父节点解析，FETCH 项不计读取正文的时间。

| 操作 | Windows 静态 | Windows 动态 | Linux 静态 | Linux 动态 | 分配 C/xlang |
|---|---|---|---|---|---|
| 一个数据值 | 6.1/25.1 → 0.026/0.347 | 4.5/26.3 → 0.026/0.342 | 0.5/5.1 → 0.025/0.313 | 2/6.5 → 0.025/0.364 | 0/0 |
| STATUS 一对属性 | 7.6/36.1 → 0.183/0.918 | 7.3/29.9 → 0.165/0.724 | 1.3/6.6 → 0.137/0.554 | 5.8/9.1 → 0.171/0.787 | 0/0 |
| SEARCH 一个序号 | 6/28.7 → 0.05/0.337 | 6/29.2 → 0.049/0.331 | 0.8/5.9 → 0.055/0.302 | 3.4/8.1 → 0.049/0.353 | 0/0 |
| ESEARCH 计数 | 8.1/38.4 → 0.147/0.803 | 6.4/32.7 → 0.147/0.664 | 1.1/7 → 0.155/0.603 | 4.1/8.8 → 0.154/0.608 | 0/0 |
| FETCH 跨片段 | 6.8/36.7 → 0.123/1.136 | 6.3/37.6 → 0.122/1.133 | 1.2/10.2 → 0.136/1.014 | 4.5/11.9 → 0.147/1.112 | 0/0 |
| 正文 bytes | 12/34.2 → 0.382/1.07 | 9.7/33.1 → 0.376/1.05 | 3.4/12.1 → 0.454/1.092 | 6.9/14.5 → 0.472/1.176 | 0/0 |
| 正文 Buffer | 11/37.8 → 0.381/1.787 | 9.7/40.2 → 0.39/1.849 | 2.9/14 → 0.401/1.295 | 5.6/16.7 → 0.392/1.608 | 0/0 |
| 两个子部分 | 17/50.9 → 1.942/4.192 | 15.7/46.2 → 1.997/4.067 | 6.5/23 → 2.163/3.749 | 10/32.1 → 2.101/3.956 | 0/0 |
| 一对正文参数 | 12.6/41.3 → 0.486/1.554 | 9.4/41.5 → 0.481/1.519 | 3.7/15.9 → 0.49/1.304 | 6.3/17.7 → 0.487/1.377 | 0/0 |
| 错误正文 | 13.1/44.3 → 0.943/2.85 | 13.5/50.9 → 1.007/2.811 | 7.3/19.3 → 0.351/1.048 | 9.8/22.5 → 1.06/2.295 | 1/2 |

成功路径未观测到新增堆分配。每步仍需重新借用并检查原始范围、传递游标、转换字段和处理错误。两端原生数据值占 64 字节，语言侧的字段记录占 80 字节。正文视图从 848 字节变为 1,064 字节。布局大小不能直接推算实际复制次数。解析两个子部分时 xlang 热态中位数为 3.749 至 4.192 微秒，C 为 1.942 至 2.163 微秒。异常捕获仍多分配一次，尚未达到零开销目标。

## Redis 命令编码

[两个例子](../lib/bindings/xredis/README.md)先测量 PING 的长度，再用现有缓冲区写含零字节和换行的 SET。两者直接接收 `array<bytes>`，不扫描终止符。上游 `xredisCommandSize` 和 `xredisCommandWrite` 失败时均不提交输出，因此允许抛出原生异常。[内联适配](../lib/bindings/xredis/include/xlang_xredis.h)只把布尔状态转成 `@c_output` 所要求的整数状态。用原始布尔签名直接声明时，两端编译器都拒绝不匹配的 ABI。

[检查工具](../tools/check_xredis.py)将完整的 215 个函数、123 个结构或枚举、387 个字段、18 个别名、12 个回调类型、268 个枚举值和 29 个宏与目标平台真实 C 声明比较。完整目标文件在 Windows 和 Linux 分别引用 105 和 107 个已登记的 XRT 符号。Linux 多出 `xrtNetEngineBackendInfo` 和 `xrtNetStreamSendRefs`。首轮的两个候选包仅启用命令模块，只需宿主的 `xrtSetErrorInfo`。两端已在 XRT `9d278380` 的独立源码树运行原版 `test_command`，覆盖 10,000 组随机命令、重叠、溢出和诊断分配失败。另在本地 `94d315dd` 重新生成全部 50 个扩展头，结果与 `9d278380` 一致，`xwork` 仍有两份合并头未同步。

首轮每端 3 个测试和 2 个示例均通过源码 JIT 与独立 AOT。将原生包从压缩包恢复后，每端再通过 33 项检查，含 3 项错误绑定拒绝测试。下游静态与动态共享模块都在同一进程内调用两次并卸载。另有 10 项故意更改签名、类型、布局及常量的 C 负例被拒绝。[分配失败检查](../lib/bindings/xredis/test/command_allocations.xl)中，预算 0 和 1 分别影响连续测量与写入的两次分配。失败时保留原缓冲区，解除数组固定后可重试。每种链接方式下 8 轮分配和释放各 304 次，存活对象与字节数未增长。

[手写 C](../lib/bindings/xredis/bench/reference.c)与 [xlang](../lib/bindings/xredis/bench/command.xl)使用同一份原生实现、同一条 31 字节 SET 命令，输入和输出预先准备好。每个场景交替启动 21 对进程，测量首次操作和随后 1,000 次。每次检查返回长度，写入后在计时外验证所有字节。未计入进程启动、模块初始化和动态符号绑定。下表是静态、动态两种链接的中位数范围，单位为微秒。

| 平台与操作 | C 首次 | xlang 首次 | C 预热 | xlang 预热 |
| --- | ---: | ---: | ---: | ---: |
| Windows 测长 | 0.40–0.50 | 11.70–18.40 | 0.0175–0.0231 | 2.6531–3.1556 |
| Windows 写入 | 0.70–0.80 | 13.60–18.90 | 0.0499–0.0549 | 3.6119–4.2910 |
| Linux 测长 | 0.20–0.30 | 2.40–4.70 | 0.0166–0.0220 | 0.8702–2.5515 |
| Linux 写入 | 0.40–1.20 | 3.00–6.70 | 0.0514–0.0519 | 1.1388–3.2553 |

手写 C 复用栈上视图。xlang 每次都要固定输入、分配和填写一张描述符表、校验边界、处理错误并清理，写入时还需借用可写范围。两端计数均显示每次比 C 多一次分配。写入数据本身只复制一次。当前未达到零额外开销。回执区分了原生候选、源码对照和旧包。旧 `redis` 的文本与二进制编码、动态回复树、完整性判断、TCP 请求及快捷命令仍有调用方，不能移除旧运行包。[完整回执及样本索引](../dev/release-materials/provenance/xrt-xredis-command-candidate-20261214.json)

下面的 `$xl` 指向含匹配 SDK 的独立工具链，`$homeDir` 是它的目录，`$out` 在仓库外。安装需要空的 xredis 包位置，所有检查都使用新输出目录。性能复测时分别选择 `static` 和 `dynamic`。

```powershell
python tools/check_xredis.py --xl $xl --xrt D:/GIT/xrt --source --out "$out/source"
python tools/stage_xredis_native.py --sdk "$homeDir/include" --host-include "$homeDir/include" --xrt D:/GIT/xrt --package-root "$homeDir/extlibs" --out "$out/build"
python tools/check_xredis.py --xl $xl --xrt D:/GIT/xrt --out "$out/native"
python tools/check_xrt_shared_consumer.py --xl $xl --package xredis --case command_contract --expected "xredis binary command and prefix checks passed" --out "$out/shared"
python tools/check_xredis_bench.py --xl $xl --linkage static --pairs 21 --warm 1000 --out "$out/static"
```

## Redis 增量读取与回复树

本轮的 [xredis 候选](../lib/bindings/xredis/README.md)包含命令、事件读取和完整回复三个模块。[映射检查](../tools/check_xredis.py)按模块选择 21 个原生函数、55 个常量、7 组共 55 个字段和一个回调类型。另有 [12 个检查工具测试](../tools/test_check_xredis.py)。上游原版 `test_reader`、`test_reply` 和 `test_command` 均以远端 `9d278380` 的独立源码在两端执行。本地复核到 `7f1d8454` 时，扩展源码和已提交的扩展头与远端相同。运行包使用各自回执指定的宿主 SDK。

[ReplyReader](../lib/bindings/xredis/src/reply.xl) 按调用借用输入，支持从上次未消费的偏移继续读取。原生读取器只在整帧就绪时交付一个独立强引用。适配代码为读取器增加一份状态记录，使抛出原生异常后仍能读取已消费数。未进入原生调用的预留失败保留上次进度。正常等待更多数据与工作预算耗尽返回空值，通过 `status` 区分。已完成的回复可跨读取器重置和关闭继续读取。[跨线程测试](../lib/bindings/xredis/test/reply_handoff.xl)在交接前保留独立引用，工作线程读取后释放。节点查询保留属性链、重复键与顺序，返回指针以外的元数据并复制选中节点的载荷。

[Reader](../lib/bindings/xredis/src/reader.xl) 在创建时持有并登记闭包引用。事件只在回调内有效，调用 `data()` 才复制字节。已验证回调暂停后从零长度输入恢复、已交付事件不重放、回调内读取状态、拒绝重入修改和关闭、原始回调异常与后续终止状态。原生创建和销毁分别映射为 `open` 和 `close`，保留 xlang 的构造与析构语法。`XREDIS_REPLY_NONE` 在本轮的两个 64 位目标均以 `uint64` 表示。

每端 9 个测试与 6 个示例分别通过 30 项源码和 93 项原生包检查。后者从 28 个文件的压缩包还原，含自动、静态、动态选择及 3 项错误绑定检查。两端各有 19 个 ABI 负例被拒绝。回复和事件两种下游共享模块均按两种链接方式连续调用两次，再检查物理卸载。[故障检查](../lib/bindings/xredis/test/reply_allocations.xl)在已有半帧时观察到 3 个调用前预留失败和 2 个原生解析分配失败。前者保留原半帧，后者释放部分存储并保留内存错误。在两端每种链接方式下，完整回复和事件流程的首次成功预算分别为 17 和 12。8 轮逐次故障和重试各有 5,368 次分配和等量释放。

[性能对照](../lib/bindings/xredis/bench/reply.xl)与[手写 C](../lib/bindings/xredis/bench/reference.c)使用同一原生实现和 19 字节的双元素数组。每端每种链接方式和场景交替启动 21 对进程。计时不含进程启动、绑定和输入准备。下表是预热后 256 次操作的每次耗时中位数范围，单位为微秒。每批各创建和销毁一次读取器，单节点场景在计时前已完成解析。

| 场景 | Windows C | Windows xlang | Linux C | Linux xlang |
| --- | ---: | ---: | ---: | ---: |
| 事件回调统计两段数据 | 0.131–0.186 | 17.930–21.029 | 0.147–0.168 | 6.893–17.376 |
| 解析、检查三个节点并释放 | 3.406–3.832 | 13.292–14.152 | 1.101–3.211 | 4.756–9.891 |
| 取单节点并核对四字节 | 0.016–0.0164 | 3.058–3.296 | 0.011–0.015 | 1.107–2.117 |

事件流程每批 C 分配 1 次，xlang 分配 10 次，还有回调进入退出、临时视图有效性检查和闭包管理。整帧首次操作分配 5 次和 10 次，预热后每帧平均分配 3.008 次和 5.020 次，包括回复所有权登记及释放。查询节点时 C 直接借用，xlang 每次还分配一次并复制四字节。当前未达到零额外开销。[首次与预热结果、输入和样本索引](../dev/release-materials/provenance/xrt-xredis-reply-candidate-20261214.json)

复测时沿用上一节的隔离工具链，动态链接的基准将 `static` 换为 `dynamic` 并使用新目录。

```powershell
python tools/check_xrt_shared_consumer.py --xl $xl --package xredis --case reply_contract --expected "xredis owned replies, metadata, scalar forms and lifetimes passed" --out "$out/shared-replies"
python tools/check_xrt_shared_consumer.py --xl $xl --package xredis --case reader_contract --expected "xredis event pause, scoped data and reentry passed" --out "$out/shared-events"
python tools/check_xredis_bench.py --xl $xl --workload reply --linkage static --pairs 21 --warm 256 --out "$out/reply-static"
```

另有一次[固定交接顺序的复验](../dev/release-materials/provenance/xrt-xredis-final-owner-20261214.json)。主线程先保留将交给工作线程的引用，释放自己的引用，再启动工作线程，确保最后一次释放发生在工作线程。两端均通过静态和动态 JIT，每端每种链接方式各运行 32 个独立 AOT 进程。

## Redis 客户端与宿主的兼容性

2026-12-14 复核远端 `cbc49652`。[客户端检查](../tools/check_xredis_client_host.py)从 Git 读取原版 `test_client.c` 和 `test_client_init.c`，核对扩展源码树、单头实现和声明清单，再把测试编入 xlang 进程。两份测试单独编译时合计引用全部 13 个客户端函数。Windows 的客户端对象需要 57 个宿主符号，Linux 需要 59 个。Linux 的 epoll 批量写入路径另用 `xrtNetEngineBackendInfo` 和 `xrtNetStreamSendRefs`。两个平台所需的符号都在宿主清单中。

两端使用上一节同一套工具链。Windows 通过 IOCP、Linux 通过 epoll 访问上游测试自带的本机 TCP 对端。普通连接和初始化两套测试分别通过 JIT 和独立 AOT，覆盖排队、超时、取消、回收、协议协商和分配失败。构建报告中 Windows 的两组输入分别有 116 和 117 项，Linux 有 204 和 205 项，均已核对哈希。[宿主回执](../dev/release-materials/provenance/xrt-xredis-client-host-20261214.json)区分了上游源码与实际宿主 SDK。以上结果仅覆盖原生 C 实现。客户端的 xlang 方法、独立静态和动态提供库、真实服务互通仍待验证，接入数保持 21/215。

```powershell
python tools/check_xredis_client_host.py --xl $xl --xrt D:/GIT/xrt --ref cbc4965287f5ae3db8eb19c8a1529401329060d4 --out "$out/client-host"
```

## Redis TCP 客户端候选

同日将 `xredis_client` 的 13 个函数接入 [Client、Ready、Closed 和 Request](../lib/bindings/xredis/src/client.xl)。扩展源码树和两个合并头与 `cbc49652` 一致。现在覆盖 34/215 个原生函数。除了扩展的 108 个常量和 12 组共 105 个字段，还核对了 Core 的 5 个等待结果和 9 个流配置字段。[两个本机示例](../lib/bindings/xredis/README.md)分别演示普通连接和严格 RESP3 协商。

连接创建按调用借用标准库引擎和地址。初始化配置的三个字节视图在原生编码后即可失效。每个连接增加一个共享计数，独立统计 xlang 所持引用。每次保留和释放都对应上游的引用操作，最后一个 xlang 引用释放时还会请求关闭。`close()` 发起关闭，`closed()` 返回观察对象。卸载模块前必须等待引擎工作线程退出。

同步和异步命令分别直接调用原生 `Call` 和 `CallAsync`。可复用的请求位置独立保存提交错误和已接收请求的 Future。队列满、连接关闭、未完成和完成后的状态均可分辨。对已发送的第一条请求取消后，测试确认排队容量仍受限，迟到回复被丢弃，第二条命令收到它自己的回复。`Request.reply()` 和 `Ready.hello()` 取得独立强引用，`takePush()` 直接转交引用。

两端各运行 13 个测试和 8 个示例，源码包通过 42 项检查。由 33 个文件组成的原生包还原后通过 129 项检查，含 3 次错误绑定拒绝。普通连接和初始化两种下游共享模块按静态、动态链接分别调用两次后均已卸载。每端另有 128 次独立进程复验，GCC 拒绝 29 个 ABI 负例，xl 拒绝 3 个字段宽度错误。Linux 动态库使用系统数学库的 `nextafter`。两种链接方式都显式声明了网络访问和资源作用域所需的 6 个运行时符号。

[分配故障测试](../lib/bindings/xredis/test/client_allocations.xl)中，连接创建、命令提交、保留结果三段的首次成功预算分别为 15、6 和 8。提交阶段有 1 次进入原生代码前失败，5 次在原生调用中失败。关闭引擎后对保留操作重复 8 轮逐次故障和恢复，各有 800 次分配与等量释放，存活数和字节数均未增加。

[xlang 负载](../lib/bindings/xredis/bench/client.xl)和[手写 C](../lib/bindings/xredis/bench/client_reference.c)使用同一候选库，每种链接方式和场景交错启动 21 对独立进程。下表为每次操作的中位数，单位为微秒，每个单元格按 C / xlang 排列。每批使用新的连接，首批 1 次，第二批 128 次。PING 包括连接建立、同步请求、检查 PONG、关闭和等待，含本机对端与调度的影响。状态查询只测连接关闭后的 `info()`。进程启动、模块装入、引擎及监听器创建、准备命令均在计时之外。

| 平台与链接 | 首次 PING | 第二批 PING | 首次查询 | 第二批查询 |
| --- | ---: | ---: | ---: | ---: |
| Windows 静态 | 938.1 / 959.7 | 98.85 / 118.80 | 0.30 / 17.40 | 0.056 / 1.165 |
| Windows 动态 | 890.0 / 854.1 | 96.77 / 115.83 | 1.90 / 20.30 | 0.061 / 1.320 |
| Linux 静态 | 419.6 / 439.2 | 109.40 / 118.42 | 0.20 / 1.90 | 0.024 / 0.420 |
| Linux 动态 | 513.2 / 560.7 | 138.66 / 162.22 | 0.40 / 2.90 | 0.057 / 0.862 |

首次 PING 的进程堆分配中位数为 C 62–85 次、xlang 74–93 次，第二批每次约 14.32–14.40 和 18.38–18.45 次。计数包含对端和异步工作。额外成本包括句柄借用、执行作用域、连接计数和请求位置、参数视图表、Future 状态检查、结果转换、回复引用登记与四字节载荷复制。C 直接读取借用节点。查询阶段双方分配中位数均为零，xlang 仍需检查对象、调用适配函数并返回结构。未达到零额外开销。[回执及样本索引](../dev/release-materials/provenance/xrt-xredis-client-candidate-20261214.json)

此前的宿主回执只运行了原版 C 测试，本次候选包括 xlang 方法。两份回执的测试均使用本机测试对端。旧 `redis` 仍支持已有 `TcpStream`、动态返回值、完整性判断和快捷命令，中央用例与教学示例仍引用它。DNS、TLS、连接池等尚未纳入候选，保留旧包。

```powershell
python -B -m unittest discover -s tools -p test_check_xredis.py
python tools/check_xrt_shared_consumer.py --xl $xl --package xredis --case client_contract --expected "xredis sync, async, pipeline, push and independent references passed" --out "$out/shared-client"
python tools/check_xrt_shared_consumer.py --xl $xl --package xredis --case client_init --expected "xredis managed negotiation, fallback and setup barrier passed" --out "$out/shared-init"
python tools/check_xredis_bench.py --xl $xl --workload client --linkage static --pairs 21 --warm 128 --out "$out/client-static"
python tools/check_xredis_bench.py --xl $xl --workload client --linkage dynamic --pairs 21 --warm 128 --out "$out/client-dynamic"
```

### Redis 8.0.5 互通

随后使用同一批还原包进行[真实服务测试](../lib/bindings/xredis/test/client_interop.xl)。[测试工具](../tools/check_xredis_interop.py)启动独立的 Redis 8.0.5 子进程，只绑定 IPv4 回环地址，保留保护模式并关闭快照与追加日志。服务端检查进程 ID，客户端检查测试前后的实例 ID。Windows 通过 WSL 本机转发、Linux 直接连接 Ubuntu 中各自启动的临时实例。测试结束后只终止自己创建的子进程。

两端各通过静态和动态 JIT、独立 AOT。每次分别建立 RESP2 和严格 RESP3 连接，先异步发送含零字节、非 UTF-8 字节和换行的 ECHO 与 PING，再逆序读取结果。发送缺少参数的 ECHO 后收到明确的服务端错误，在原连接上继续回显空字节串。[互通回执](../dev/release-materials/provenance/xrt-xredis-client-interop-20261214.json)关联了候选提交和原生库哈希。范围仅限 TCP 单节点，未测试 TLS、域名解析、集群或故障转移。

复测需要服务端环境的 PATH 包含 `redis-server`。Windows 客户端搭配 Ubuntu WSL 时使用下面的第一条命令，在 Linux 上直接使用第二条命令。

```powershell
python tools/check_xredis_interop.py --xl $xl --out "$out/live-win" --wsl Ubuntu
python3 tools/check_xredis_interop.py --xl $xl --out "$out/live-linux"
```

## Redis 域名和地址列表拨号

[拨号回执](../dev/release-materials/provenance/xrt-xredis-dial-candidate-20261214.json)记录本地 `64b4e808`、远端 `cbc49652` 和实际使用的两份宿主 SDK。两次上游快照的 Redis 源码树、实现头、声明头、模块清单和许可证都与 `4dec969e` 一致。候选增加 `Client.dialConfigInit`、`Client.dial` 和 `Client.dialAddresses`，覆盖上游 Dial 的 3 个函数、6 个配置字段和 2 个限值。另核对 XRT 的 3 个地址族常量。详见[运行步骤与使用约定](../lib/bindings/xredis/README.md)和[域名示例](../lib/bindings/xredis/examples/dial_localhost.xl)。

- 两个入口各有 8 种配置组合。省略的配置在编译时映射成空指针。没有指定初始化策略时执行严格 HELLO 3。主机名以有界视图传入，上游在返回前复制，显式地址列表由原生库保留引用。
- 解析工作可能在工厂方法返回后才开始。域名入口在提交前增加解析器资源引用，通过原生关闭通知释放，独立于最后一个客户端引用。所有连接完成关闭后才能显式关闭并等待共享解析器，再关闭并等待引擎。提前显式关闭解析器超出支持范围。
- Windows IOCP 和 Linux epoll 都在宿主中运行上游原版 `test_client`、`test_client_init`、`test_dial`。可控解析对端覆盖延迟结果和取消。xlang 测试使用标准库解析器与临时地址列表，检查首地址拒绝后的回退、握手字节、参数错误、超时和最后一个引用释放。
- 每平台还原 34 个包文件，16 个测试和 9 个示例在源码模式执行 50 次，在原生候选的自动、静态、动态模式连同绑定检查执行 153 次。两项共享库用例各在静态和动态模式调用两次后卸载。另对 3 个拨号程序分别复跑两种独立程序各 16 次，共 96 次。每平台复核 114 份编译输入报告。
- 两平台各拒绝 38 项 C 声明或常量错误、7 项 xlang 字段类型错误。对提交线程逐个分配点注入失败，域名路径和地址列表路径分别在预算 18 和 16 时首次成功。预热后再拒绝 32 次非法主机名，每轮观测都分配并释放 192 次，存活数量和字节数不变。
- 在同一批还原包上，真实 Redis 8.0.5 分别通过数字地址、localhost 和显式地址列表连接。两端均覆盖 RESP2 和严格 RESP3、静态与动态链接的 JIT 和独立 AOT。验证二进制回显、流水线、服务端错误与连接复用，范围限单节点回环网络。

### 建立连接的成本

每种场景各 21 对进程交替起跑，表内为手写 C / xlang 的每连接耗时中位数，单位微秒。每个进程先建立一条连接，再复用引擎和解析器建立 32 条新连接。每次包含拨号、HELLO 3、验证协商结果、关闭、等待关闭并释放。双方使用同一原生库和回环测试端。计时不含启动进程、装载模块、创建引擎、监听器、解析器和地址列表，也不含最终线程回收。

| 平台与链接 | 域名首次 | 域名第二批 | 地址列表首次 | 地址列表第二批 |
| --- | ---: | ---: | ---: | ---: |
| Windows 静态 | 5151.1 / 5006.9 | 542.17 / 567.74 | 1141.5 / 1285.5 | 611.94 / 604.64 |
| Windows 动态 | 4166.4 / 4361.9 | 466.23 / 492.61 | 828.9 / 931.9 | 446.62 / 493.40 |
| Linux 静态 | 884.1 / 851.9 | 500.50 / 500.57 | 493.3 / 561.1 | 420.10 / 449.13 |
| Linux 动态 | 995.4 / 1022.4 | 592.48 / 627.06 | 750.5 / 757.6 | 621.45 / 698.95 |

首次连接时进程分配次数的中位数为 C 69–88 次、xlang 76–103 次。第二批中域名路径每次约多 9 次，地址列表路径约多 7 次。计数和耗时都包含测试端及异步调度。C 在计时前借用测试环境的句柄。xlang 每次有句柄借用、执行作用域、连接所有权计数、对象创建和释放、就绪与关闭结果检查等成本。域名路径另有解析器引用、关闭观察对象分配和通知注册。指定初始化配置时还需投影标量与三个字节视图，本次计时使用默认初始化。没有零开销结论。TLS、连接池等 178 个函数及旧包替换仍待完成。

```powershell
python tools/check_xredis_bench.py --xl $xl --workload dial --linkage static --pairs 21 --warm 32 --out "$out/dial-static"
python tools/check_xredis_bench.py --xl $xl --workload dial --linkage dynamic --pairs 21 --warm 32 --out "$out/dial-dynamic"
```

## Redis 事务与 WATCH

[事务回执](../dev/release-materials/provenance/xrt-xredis-transaction-candidate-20261214.json)以 `c15d9793` 为基线，复核本地 `162be935` 时 Redis 产品树、合并头、模块清单和许可证均未变化。事务 3 个函数与 WATCH 11 个函数都已映射。详见[使用步骤与结果语义](../lib/bindings/xredis/README.md)、[执行事务](../lib/bindings/xredis/examples/transaction.xl)与[放弃 WATCH](../lib/bindings/xredis/examples/watch.xl)。

- `TransactionRequest` 与 `WatchRequest` 各有独立类型和生命周期策略。复用上游结果的首个 `Request` 成员，编译时检查偏移。取出的排队错误、EXEC 回复、WATCH 回复及作用域分别增加引用。保留回复不依赖原请求位置继续存在。
- 取消时按 EXEC 是否已送出区分未执行和可能已执行，晚到回复不改写已发布结果。排队失败后验证 DISCARD，保留第一条错误和错误总数。EXEC 数组的单项错误与事务整体执行状态分开。WATCH 冲突对应已中止，不自动重试。启动失败也可以取得作用域，等到 `closed()` 并检查 `Reusable` 才能确认连接可复用。
- 两平台在 xlang 宿主中各执行六份上游原版 C 测试，包含原版 TLS 本地对端，合计覆盖 34 个 Client 和 Watch 原生符号。其中 4 个 TLS 入口只在原生测试中使用，未计入语言层。实际包的原生导出覆盖 51 个公开函数。
- 每平台还原 36 个包文件。20 个测试和 11 个示例在源码模式执行 62 次，在自动、静态和动态链接模式连同绑定测试执行 189 次。两项共享库用例在每种链接下调用两次再卸载。事务、故障、分配与 WATCH 程序另各复跑静态和动态独立程序 16 次，合计 128 次。每平台复核 143 份编译输入报告。
- 两端各拒绝 50 项 C 声明或常量错误、11 项 xlang 字段类型错误及 3 种请求类型误用。九命令事务在提交线程的预算 7 首次成功，前面 1 次在参数准备时报错、6 次通过提交状态及诊断报告失败。引擎退出后重复 16 轮错误回复引用的分配失败与重试，合计分配和释放各 112 次，存活对象与字节数不变。
- 真实 Redis 8.0.5 在两平台的静态、动态 JIT 和独立 AOT 上都覆盖数字地址、域名、显式地址列表，以及 RESP2 和 RESP3。新增验证包括二进制键 WATCH、作用域内查询与提交、复用连接、二进制 EXEC 数组、排队拒绝与后续空事务。

### C 互操作限制

原生事务参数为命令数组，每条命令再指向一组字节视图。当前 `@c_array_group` 支持平面列，无法直接生成这种嵌套的借用范围。本次用 `array<bytes>` 传参数，`array<c_size>` 传每条命令的参数数。适配器检查剩余长度并逐项建立描述符，最多 8 条放在栈上，超过时额外分配一张表。参数正文由原生库在准入时编码，适配器不复制正文。所有指针的借用都在这一轮原生调用内结束。

两平台分别在隔离副本中试验过 `transaction`、`transactionAsync`、`watch` 和 `watchAsync`。保留同一 C 目标名，并分别用 `@c_ref` 和 `@c_null` 表达有配置与省略配置的重载时，四组都会触发物理 ABI 或生命周期声明不一致的语义诊断。现有实现为省略配置的声明使用宏别名，预处理后直接调用相同的 C 入口。若后续改进通用互操作能力，需同时验证嵌套数组借用、计数溢出、失败回滚和带数组投影的重载兼容性。未修改语言或运行时。

### 事务成本

每个场景 21 对进程交替运行手写 C 和 xlang，使用同一候选库与同一个回环对端实现。每个进程先执行一笔，再在另一条已就绪的 RESP2 连接上执行 32 笔。每笔均核对执行状态、排队数量和回复是否存在，WATCH 路径还等到物理关闭并检查可复用性。以下为每笔耗时中位数，单位微秒，每格顺序为 C / xlang。

| 平台与链接 | 一条首次 | 一条第二批 | 九条首次 | 九条第二批 | WATCH 首次 | WATCH 第二批 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Windows 静态 | 489.0 / 473.4 | 314.04 / 310.20 | 683.2 / 738.3 | 369.65 / 394.07 | 698.0 / 730.3 | 463.30 / 449.62 |
| Windows 动态 | 499.9 / 489.2 | 297.60 / 317.57 | 628.9 / 674.2 | 375.82 / 395.90 | 878.5 / 841.4 | 579.77 / 618.91 |
| Linux 静态 | 344.6 / 359.6 | 296.46 / 307.92 | 400.5 / 401.5 | 310.56 / 320.43 | 579.8 / 612.5 | 480.09 / 508.70 |
| Linux 动态 | 544.7 / 530.8 | 409.27 / 430.11 | 609.3 / 645.4 | 420.82 / 435.86 | 763.5 / 821.8 | 642.36 / 658.73 |

首次进程分配中位数相差 3–4、4–5、11–12 次，第二批平均到每笔分别约多 1.1、2.1、6.2 次。包括对端和工作线程的分配与调度。手写 C 复用预先准备好的命令描述符和栈上的 Future 指针，xlang 每次准备参数投影和描述符、检查控制对象、读取并投影类型化结果。两端都保留 WATCH 引用并观察关闭，xlang 为其建立拥有独立生命周期的对象。计时包含创建和复用请求位置，不含进程启动、库装载、连接建立、输入数组构造、连接与引擎关闭。此次不测逐项提取回复及排队错误保留的耗时。未达到零额外开销。

```powershell
python tools/check_xredis_bench.py --xl $xl --workload transaction --linkage static --pairs 21 --warm 32 --out "$out/tx-static"
python tools/check_xredis_bench.py --xl $xl --workload transaction --linkage dynamic --pairs 21 --warm 32 --out "$out/tx-dynamic"
```

## Redis TLS 与客户端证书认证

[TLS 回执](../dev/release-materials/provenance/xrt-xredis-tls-candidate-20261214.json)对应 XRT `c15d9793`。新增 `xredis_tls` 的 4 个函数、`xredis_tls_auth` 的 3 个函数和 7 个 Redis 字段。两个平台的原生包各导出 58 个上游函数及 1 个绑定入口，分别从 Windows 与 Linux 宿主取得 86、88 个 XRT 符号。动态装载时额外核对会话、TLS 流、身份认证和名称视图的字段偏移及宽度。

从[本地 TLS 示例](../lib/bindings/xredis/examples/tls_localhost.xl)开始，先验证证书，再让模拟对端回复 HELLO。三种地址来源与两种认证方式分别支持省略或显式传入连接配置和初始化配置。[接口测试](../lib/bindings/xredis/test/tls_contract.xl)运行全部 24 种组合，让配置、地址列表和身份离开作用域后完成握手与 Redis 初始化。[失败测试](../lib/bindings/xredis/test/tls_failures.xl)校验名称不符、误用仅支持服务端认证的证书作为客户端身份、服务端未请求客户端证书、明文对端、超时与最后一个持有者释放。

- 通过已存在的 `xl6ForeignNetClientVisitV1` 进入引擎并借用 `TlsClientContext`。每个入口直接调用各自的原生函数。名称用带长度的视图传入，TLS 会话负责持有快照与引用。签名身份只在受理期间借用。主机名路径在接收前预留解析器引用，由 `Closed` 观察者释放。使用者负责等待解析器与引擎退出。
- 43 项映射检查通过。每平台另有 60 份错误 C 声明、16 种错误 xlang 字段类型及 3 个请求结果类型混用的负例被拒绝。上游 8 个 C 测试在宿主 JIT 和独立 AOT 中执行，共引用 37 个 Client 和 Watch 符号。原始探针直接编译上游测试。TLS 认证测试自行定义和撤销 `main` 宏，嵌入运行时仅重命名最后的入口。域名推断覆盖 DNS、IPv4、IPv6 和长主机名共 16 组，每组额外通知数为零。
- [内存测试](../lib/bindings/xredis/test/tls_allocations.xl)逐点注入调用线程分配失败。带可选身份的主机名和地址列表入口分别从预算 23、21 开始成功，随后完成 HELLO。预热诊断历史后，32 次拒绝非法写入上限共分配和释放各 288 次，存活对象数与字节数不变。
- 每平台 23 个测试和 12 个示例在源码模式执行 70 次。还原包通过自动、静态、动态 JIT 与独立 AOT，共 213 次，含绑定拒绝测试。共享库的正常、失败路径各连续调用两次后卸载。TLS 接口、失败、分配三个独立程序在每种链接下另重复 16 次。更新教程后重封装 38 个文件，核对除 README 外每个字节均相同，在最终还原目录重新执行 TLS 示例的静态、动态 JIT 与独立 AOT。每平台共复核 167 份编译输入报告。
- [真实 Redis 8.0.5 互通](../tools/check_xredis_interop.py)覆盖明文、单向 TLS 和强制双向 TLS。TLS 服务关闭明文端口。临时 CA 和证书在测试结束后清理，回执只保留公开证书哈希。双向 TLS 服务先拒绝无证书探针，再用 xlang 的临时 RSA 客户端身份执行三种地址来源、RESP2 和 RESP3 的二进制管线、事务、WATCH、错误恢复。两平台静态与动态 JIT 和独立 AOT 均通过。尚未通过语言层验证票据恢复与外部签名器。

服务端环境需要 `redis-server` 和 `openssl`。Windows 上用 Ubuntu WSL 启动服务，Linux 上省略 `--wsl Ubuntu`。每个输出目录应为新目录。

```powershell
python tools/check_xredis_interop.py --xl $xl --wsl Ubuntu --transport tls --out "$out/live-tls"
python tools/check_xredis_interop.py --xl $xl --wsl Ubuntu --transport mtls --out "$out/live-mtls"
python tools/check_xredis_bench.py --xl $xl --workload tls --linkage static --pairs 11 --warm 4 --out "$out/tls-static"
python tools/check_xredis_bench.py --xl $xl --workload tls --linkage dynamic --pairs 11 --warm 4 --out "$out/tls-dynamic"
```

### 新建 TLS 连接的成本

[手写 C](../lib/bindings/xredis/bench/tls_reference.c)与 [xlang](../lib/bindings/xredis/bench/tls.xl)使用同一可执行文件、原生库和回环服务端。每种场景交替运行 11 对独立进程。首轮完成一次连接，第二批重新建连四次。表中为每条连接的中位毫秒数，顺序为 C / xlang。计时包括 TLS 握手、HELLO 3、物理关闭及对端活动，排除进程启动、库装载、引擎启动、证书和身份创建。可选身份场景的本地服务端不请求客户端签名，实际签名由强制双向 TLS 互通验证。

| 平台和链接 | 主机名首轮 | 主机名第二批 | 列表首轮 | 列表第二批 | 列表与可选身份首轮 | 列表与可选身份第二批 |
| --- | --- | --- | --- | --- | --- | --- |
| Windows 静态 | 47.02 / 46.02 | 41.22 / 40.88 | 44.51 / 43.97 | 41.00 / 41.66 | 51.71 / 52.49 | 50.88 / 51.13 |
| Windows 动态 | 46.58 / 48.12 | 42.04 / 40.86 | 42.10 / 38.52 | 40.34 / 38.97 | 49.16 / 45.02 | 44.99 / 47.14 |
| Linux 静态 | 9.00 / 9.43 | 9.18 / 9.28 | 8.95 / 9.29 | 8.88 / 9.03 | 9.99 / 10.51 | 10.58 / 11.50 |
| Linux 动态 | 39.27 / 42.12 | 41.35 / 39.79 | 42.05 / 39.07 | 40.73 / 40.21 | 50.12 / 48.90 | 48.41 / 48.35 |

两平台两种链接方式下，首轮和第二批每条主机名连接的进程分配中位数均比 C 多 11 次，列表和带可选身份的列表均多 9 次。C 在计时前借用公共输入，xlang 每次进入引擎作用域、固定上下文、借用目标及可选身份、映射配置和名称、分配连接与结果视图并追踪释放。主机名另持有解析器并注册关闭观察者。桥接层没有另行复制密钥字节，原生 TLS 仍需保存握手输入。Linux 静态与动态的 C 基线差异也很大，原因尚未隔离。计时受调度与对端影响，不能据此宣称零开销。

## xredis 固定成员连接池

[连接池回执](../dev/release-materials/provenance/xrt-xredis-pool-candidate-20261214.json)新增 27 个函数，覆盖独占池、共享池、租约、租约内的 WATCH 与事务，以及两种模式的 ASKING。两个平台各导出 85 个上游入口和 1 个原生绑定入口。Windows 使用宿主的 90 个 XRT 符号，Linux 使用 92 个。其余 130 个函数的名称列在回执中。自动补建连接所需的工厂与释放回调仍待接入。

先运行[同一条连接借还两次](../lib/bindings/xredis/examples/pool_lease.xl)，再运行[共享连接的两个并发请求](../lib/bindings/xredis/examples/shared_pool.xl)。[用户指南](../lib/bindings/xredis/README.md)说明建池、移交、归还和等待关闭的顺序。独占池创建与共享池创建使用不同的结果位置。建池成功时标记被池接管的成员，避免最后一个语言引用离开作用域时提前关闭连接。失败时 XRT 撤销已取得的成员，调用者保有原引用。尚未取出的池由结果位置负责关闭。最后一个池引用释放时也会请求关闭。租约则需要显式归还或中止。

### 验证范围与失败记录

- [独占测试](../lib/bindings/xredis/test/pool_contract.xl)覆盖 FIFO、取消、超时、过载、保留引用、旧租约失效和成员断开。已发送的 PING 被取消后，测试故意延迟 PONG，验证后一位借用者在收完回复前无法接管连接。
- [共享测试](../lib/bindings/xredis/test/pool_shared.xl)验证分配、总配额和两个独立的 ASKING 结果。[会话测试](../lib/bindings/xredis/test/pool_sessions.xl)在归还时分别延迟 EXEC 与 UNWATCH，确认外层租约等待内层清理。
- [分配失败测试](../lib/bindings/xredis/test/pool_allocations.xl)在调用线程逐点注入失败。建池的 2 次调用前失败和 5 次受理错误均可恢复，预算为 7 时首次成功。异步借用从预算 8 开始成功。重复 32 次拒绝含 9 个重复引用的数组，分配和释放各 192 次，存活数与字节数不变。第二个成员已经入池时，首个成员仍能独立关闭。
- [真实 Redis 互通](../lib/bindings/xredis/test/client_interop.xl)使用 Redis 8.0.5、三种地址来源、RESP2 和 RESP3，分别运行明文、TLS、强制双向 TLS。单机 Redis 拒绝 ASKING 且仍执行后续 PING。两种池都分别读到了错误与 PONG。这里未验证集群重定向。
- [宿主测试](../tools/check_xredis_client_host.py)以 13 组用例覆盖 64 个客户端侧 C 入口。测试驱动为含两个大型夹具的 `test_pool` 提供 8 MiB 线程栈，并补测上游用例未引用的 `PoolRetain`。原始驱动在 Windows 独立 AOT 的小栈上溢出。Linux 上中途断开 TLS AUTH 的对端在 256 轮中有 27 轮等待引擎退出超过 5 秒，释放仍持有的 TLS 流后均能退出。在校验原件哈希后，只在测试副本中将 TLS 流释放移至收到关闭事件之后、停止引擎之前。调整顺序后另 256 轮通过。未修改上游、绑定或 SDK 的实现，保留原断言和超时。
- 每端完成源码模式 82 次、恢复原生包 249 次执行，分别包含 JIT 和独立 AOT。另从仅更新说明文档的最终归档重新解包，以静态和动态两种方式在 JIT 和独立 AOT 复跑租约范例。四组连接池合约的独立程序在两种链接方式下各重复 16 次，每端 128 次。每端拒绝 74 个故意改错的 C 声明或常量、20 个 xlang 记录字段错误和 8 个结果类型误用。两种共享库用例均验证静态和动态提供库的重复调用与卸载。

Windows 首轮宿主和原生包测试分别出现过引擎启动和 JIT 生成中间代码失败。分批重跑时，最后一个范例 `shared_pool` 的静态 JIT 在生成 C 代码时退出，未给出详细诊断。当时系统可提交内存不足，确切原因未确定。恢复后用同一工具链和同一解包目录补编了 4 个缺少的独立程序，逐项校验全部 124 个独立程序的输入、产物哈希和实际导入库，逐个运行，并重新执行全部 125 个 JIT 用例。回执仅统计这组完整的执行结果。

### 连接池与手写 C 对照

[手写 C](../lib/bindings/xredis/bench/pool_reference.c)与 [xlang](../lib/bindings/xredis/bench/pool.xl)使用同一可执行文件、同一提供库和同一个本机回环服务端实现。每个场景交替启动 11 对独立进程。首批池执行一次操作，第二批重新建池执行 32 次。已就绪的单个 RESP2 成员在计时前准备好，计时包含建池、释放调用者的成员引用、整批操作、关闭等待和池引用释放。下表为每次操作的中位微秒数，顺序为 C / xlang。机器上有其他任务并发运行，时间包含工作线程与调度差异。

| 平台与链接 | 纯借还首批 | 纯借还第二批 | 独占 PING 首批 | 独占 PING 第二批 | 共享 PING 首批 | 共享 PING 第二批 |
| --- | --- | --- | --- | --- | --- | --- |
| Windows 静态 | 152.9 / 250.1 | 36.6 / 47.7 | 285.6 / 382.8 | 120.0 / 140.0 | 270.6 / 359.2 | 95.0 / 102.0 |
| Windows 动态 | 163.1 / 261.7 | 37.7 / 48.8 | 342.2 / 431.7 | 130.9 / 165.5 | 317.3 / 397.2 | 108.6 / 127.6 |
| Linux 静态 | 194.6 / 249.6 | 76.0 / 80.5 | 342.4 / 410.7 | 189.3 / 199.8 | 238.2 / 305.8 | 106.2 / 112.1 |
| Linux 动态 | 239.9 / 342.4 | 89.0 / 104.5 | 501.0 / 585.2 | 211.7 / 267.7 | 374.6 / 496.4 | 191.2 / 202.1 |

三种操作首批分配次数中位数的差值分别为 22 至 23、26 至 27、17 至 20，第二批摊到每次操作约为 4.59、5.69、1.59。各组重新分配次数中位数均为 0。统计含网络线程活动，不能由此推断每次桥接的确定成本。xlang 额外借用引擎、进入执行资源作用域、固定客户端数组并复制成员指针。桥接使用 8 个元素的局部表，超过 8 个成员另行分配。建池还会分配结果位置与池持有对象、原子标记成员。请求位置可复用，租约和关闭观察对象仍有引用、状态读取、参数投影和释放成本。PING 参数在桥接中只借用字节视图。此阶段有可测开销。

```powershell
python tools/check_xredis_bench.py --xl $xl --workload pool --linkage static --pairs 11 --warm 32 --out "$out/pool-static"
python tools/check_xredis_bench.py --xl $xl --workload pool --linkage dynamic --pairs 11 --warm 32 --out "$out/pool-dynamic"
```

### 自动补建连接的宿主验证

[宿主回执](../dev/release-materials/provenance/xrt-xredis-pool-connect-host-20261214.json)使用 XRT `cfeac8be` 的测试源码和前一阶段实际使用的 Windows、Linux 工具链。原版 `test_pool_connect` 与 `test_pool_shared_connect` 先分别在 JIT 和独立 AOT 运行，再与原有 13 组用例一起执行。两端各验证 68 个客户端侧 C 入口，新增 `xredisPoolConnectConfigInit`、`xredisPoolConnect`、`xredisPoolConnectInfo` 与 `xredisSharedPoolConnect`。覆盖启动失败、退避、断线后不重放业务请求、并发恢复、内存不足、TLS 替换以及释放上下文之前的物理关闭检查。此回执只证明宿主能够执行这些 C 用例，不增加 xlang 的接口覆盖数。

Windows 的认证测试暴露了一个时间顺序假设。初始化在 30 毫秒到期后已返回 `XREDIS_READY_TIMEOUT`，而 DNS 回调尚未开始，原测试继续等待回调进入，10 秒后失败。独立程序在可提交内存仍有 5501 MiB 时也能复现。驱动保留 30 毫秒测试，允许先超时，另加一轮 1000 毫秒的测试并要求 DNS 回调确实进入。两轮均验证超时结果、业务请求未发送、客户端关闭与身份释放。调整后两端各重复执行了 12 次独立认证测试。改动仅作用于测试驱动，未修改产品、上游测试原件或宿主 SDK。

```powershell
python tools/check_xredis_client_host.py --xl $xl --xrt D:/GIT/xrt --ref cfeac8be96145f51d1982844878803a0ccb560ff --out "$out/pool-connect-host"
```

### xredis 自动补连候选

[双端回执](../dev/release-materials/provenance/xrt-xredis-connect-candidate-20261214.json)覆盖 `Pool.connectConfigInit`、`Pool.connect`、`SharedPool.connect` 和两种池的 `connectInfo`。用户可从[固定池借还](../lib/bindings/xredis/examples/pool_lease.xl)过渡到[单槽位自动补连](../lib/bindings/xredis/examples/pool_refill.xl)。当前映射 89 个原生函数、119 个常量、27 个结构中的 181 个字段和 3 种回调。剩余 126 个函数包括订阅、客户端跟踪、Sentinel 和集群等。旧 `redis` 的迁移与正式交付仍在进行中。

- 建池前为工厂回调和可选清理回调取得一份独立引用，保留引擎句柄。受理失败时只回滚本次持有，用户仍负责自己的上下文。受理后由池在线程上串行调用工厂，允许先于创建函数返回。关闭完成前执行一次清理，释放回调组和引擎句柄。
- `PoolConnectAttempt` 在本次调用期间有效，提供槽位、尝试序号和时限。九种构造方式涵盖数字地址、主机名及预设地址列表，每种都可用明文、TLS 或双向 TLS。只将本次建立的私有客户端交给原生连接池。提前返回会退避。已启动后再次启动会失败，后续抛错也不会撤回已成功的移交。异常由运行时在可接收错误的边界传回。
- [行为用例](../lib/bindings/xredis/test/pool_connect.xl)核对断线前结果未知的 INCR 在新连接上没有重发。独占池可等待补连，共享池在无可用连接时返回过载。[故障用例](../lib/bindings/xredis/test/pool_connect_failures.xl)覆盖配置、取消、超时和关闭。[生命周期用例](../lib/bindings/xredis/test/pool_factory_lifetime.xl)覆盖启动前、启动后和清理时抛错，以及回调退出后的属性读取与建连拒绝。
- 每端 30 个测试、15 个示例分别通过源码 JIT 和独立 AOT，共 90 次执行。解包后以自动、动态、静态模式重复，另有 3 次宿主兼容性检查，共 273 次。新增的生命周期用例单独计入两组总数。各端另有 128 次补连、停机、分配与教学示例复跑，64 次异常场景复跑。两个共享宿主用例均验证重复调用后卸载。
- 各端拒绝 85 种原生声明偏差、24 种字段类型偏差、11 种错误的语言实参。创建时逐次注入分配失败，首次成功的分配预算为 10，前 10 个预算中有 6 次返回原生拒绝状态。真实 Redis 8.0.5 测试用 RESP2 和 RESP3 分别覆盖九种连接方式，主动放弃租约后检查替代连接的 CLIENT GETNAME。
- 实际原生包编译时锁定 `c15d9793`，更新到 `b9bf0c6d` 时复核 ABI 与全部产品输入，仅刷新包内 `upstream.json` 的版本，逐一对比其余文件后从新归档运行示例。后续本地 `8ef7b311` 对 xredis 只改动了事务测试，增加配置初始化断言。另行锁定该版本，在两端重跑 15 组上游 C 用例的 JIT 和独立 AOT，沿用上面的夹具调整。SDK、宿主文件及动态库与静态归档以回执中的实际哈希为准。

[手写 C](../lib/bindings/xredis/bench/connect_reference.c) 和 [xlang](../lib/bindings/xredis/bench/connect.xl) 复用同一可执行程序、同一提供库和 RESP2 回环对端。每种场景交替启动 11 对独立进程。首批各执行一次建池、借还和关闭。第二批分别建 32 个池或在一个池内连续借出 32 次，后者前 31 次中止租约，重试上下限均为 1 毫秒。下表为每次操作耗时中位数，单位微秒，顺序为 C / xlang。

| 平台与链接 | 分别建池首批 | 分别建池第二批 | 同池首批 | 同池补连第二批 |
| --- | --- | --- | --- | --- |
| Windows 静态 | 1175.6 / 1922.2 | 567.4 / 1090.5 | 1018.9 / 1148.3 | 1999.8 / 1903.9 |
| Windows 动态 | 1410.5 / 1932.7 | 798.1 / 1297.7 | 2473.2 / 4290.0 | 4871.2 / 6353.5 |
| Linux 静态 | 361.9 / 421.9 | 277.2 / 306.6 | 350.5 / 424.5 | 1316.1 / 1335.2 |
| Linux 动态 | 426.0 / 501.5 | 338.5 / 398.6 | 442.5 / 528.3 | 1371.5 / 1416.8 |

首批每次操作两侧分配次数中位数相差 21 至 25 次，第二批分别建池时约相差 25 次，同池补连时约相差 7.2 至 7.6 次。重新分配次数中位数均为 0。计时包含配置、工厂创建、连接启动、借还、退避、关闭和释放，排除引擎与对端启动、提供库加载及对端退出等待。手写 C 在计时前借入引擎和地址，工厂上下文位于栈上。xlang 额外固定引擎和地址，持有回调与句柄，分配池与请求位置，进入回调和错误作用域，复制标量配置，借用字节视图，检查私有输出，处理租约、观察对象与结果投影。网络线程和并发调度影响计数与耗时，尤其是 Windows 动态组。未单独计量 DNS 持有、证书验证及失败诊断。当前存在可测开销。

```powershell
python tools/check_xredis_bench.py --xl $xl --workload connect --linkage static --pairs 11 --warm 32 --out "$out/connect-static"
python tools/check_xredis_bench.py --xl $xl --workload connect --linkage dynamic --pairs 11 --warm 32 --out "$out/connect-dynamic"
```

## xredis 发布订阅编解码

这一阶段增加 `PubSub.commandSize`、`commandWrite`、`eventRead` 和 `pongRead`。[订阅天气频道](../lib/bindings/xredis/examples/pubsub_message.xl)先演示构造命令和读取推送，[辨认 PING 回复](../lib/bindings/xredis/examples/pubsub_ping.xl)再说明无参数和空字节串的区别。上游事件的 `Reply` 就是输入对象。标量和节点编号放入 `PubSubEvent`，三个可空的字节串由编译器分别复制。原始属性和结构化载荷仍需从同一份活跃回复读取。上游在没有匹配事件时保留调用方输出，适配器只返回有符号状态、空字节串引用和无效节点编号，不读取未写入的字段。

[双平台验收回执](../dev/release-materials/provenance/xrt-xredis-pubsub-candidate-20261214.json)锁定 XRT `9a169026`。两端均从 48 个文件的独立归档恢复，核对各自的 231 份编译输入报告。现有候选共映射 93 个原生函数、147 个常量、28 个结构的 190 个字段和 3 种回调。

- 每端 33 组测试和 17 个示例通过源码 JIT 和独立 AOT，共执行 100 次。解包后验证自动、动态、静态三种链接方式和宿主不兼容场景，共 303 次。另有 128 次复跑，三个共享模块各验证静态和动态链接下连续调用两次后卸载。16 组上游 C 测试实际引用了客户端及发布订阅的 72 个函数。
- [协议用例](../lib/bindings/xredis/test/pubsub_contract.xl)包括 7 种命令、6 种确认、常规消息、模式消息、分片消息和结构化失效通知。[错误用例](../lib/bindings/xredis/test/pubsub_failures.xl)核对 1024 个名称的上限、缓冲区原子写入、已释放回复和异常格式。[分配失败用例](../lib/bindings/xredis/test/pubsub_allocations.xl)在每个失败点重试。单独扩大到 32 轮后，每端静态和动态各记录 1888 次分配和 1888 次释放。另拒绝 11 种 C 声明偏差、5 种 xlang 字段宽度偏差和 4 种错误实参。
- [真实 Redis 8.0.5](../lib/bindings/xredis/test/client_interop.xl)在明文回环上使用独立 TCP 订阅端和托管发布端，先订阅带零字节的频道，再接收二进制消息并退订。RESP2 检查数组，RESP3 检查推送。明文、TLS 和双向 TLS 均检查普通、空参数及二进制 PING。托管订阅状态、通知和回放另行验收。

[手写 C](../lib/bindings/xredis/bench/reference.c) 与 [xlang](../lib/bindings/xredis/bench/pubsub.xl) 使用同一个独立程序和原生库，交替启动 11 对进程。每个进程先做一次，再执行 512 次。表内是每次操作的耗时中位数，按 C / xlang 排列，单位为微秒。

| 平台与链接 | 编码首次 | 编码重复 | 消息首次 | 消息重复 | PONG 首次 | PONG 重复 |
| --- | --- | --- | --- | --- | --- | --- |
| Windows 静态 | 2.7 / 25.7 | 0.083 / 6.252 | 2.1 / 15.4 | 0.043 / 6.258 | 1.6 / 12.1 | 0.029 / 2.988 |
| Windows 动态 | 5.4 / 27.5 | 0.079 / 6.891 | 3.4 / 17.4 | 0.044 / 6.601 | 3.0 / 10.3 | 0.027 / 3.078 |
| Linux 静态 | 0.6 / 8.0 | 0.076 / 2.356 | 0.4 / 3.3 | 0.034 / 1.882 | 0.4 / 2.2 | 0.026 / 0.920 |
| Linux 动态 | 3.7 / 12.2 | 0.078 / 6.006 | 0.5 / 6.5 | 0.038 / 5.797 | 0.5 / 4.1 | 0.025 / 2.666 |

该组 C 路径借用原生视图，分配中位数均为 0。xlang 每次计量和写入分别固定输入并构造描述符表，合计多分配 2 次。读取模式消息多分配 3 次，复制 2、4、3 个字节。读取 PING 回显多分配 1 次，复制 3 字节。句柄访问、投影、返回值比较和计时边界也影响结果。加载、构造输入、解析原始回复、网络和错误诊断不在计时内。并行编译会影响时延，当前有可测开销。

```powershell
python tools/check_xredis_bench.py --xl $xl --workload pubsub --linkage static --pairs 11 --warm 512 --out "$out/pubsub-static"
python tools/check_xredis_bench.py --xl $xl --workload pubsub --linkage dynamic --pairs 11 --warm 512 --out "$out/pubsub-dynamic"
```

## xredis 托管订阅与批量读取

[天气频道示例](../lib/bindings/xredis/examples/subscriber_weather.xl)将空闲连接交给订阅器，从回环对端收到确认和一条消息，打印 `weather rain`。订阅请求和可读通知分别由 `SubscriberRequest`、`SubscriberReadable` 持有。通知仅表示队列可读或连接已关闭，不为观察者保留消息。[批量读取用例](../lib/bindings/xredis/test/subscriber_contract.xl)演示如何复用 `ReplyBatch`。队列为空时返回 0 并保留原错误，批内有未读回复时拒绝覆盖。`next()` 每次移交一个回复，`clear()` 和 `close()` 只释放未读的部分。

[双平台验收回执](../dev/release-materials/provenance/xrt-xredis-subscriber-candidate-20261215.json)锁定 XRT `9a169026`。本阶段增加 7 个原生函数，累计覆盖 100/215 个函数、147 个常量、31 个结构的 206 个字段和 3 种回调。订阅集合、恢复回放和会话管理仍待接入。

- Windows 和 Linux 各从 51 个文件的归档恢复，逐项核对 249 份编译输入报告。每端 36 组测试和 18 个示例通过源码 JIT 和独立 AOT，共执行 108 次。恢复包的自动、动态、静态链接及不兼容宿主验证共执行 327 次。另有 128 次复跑，三个共享模块分别在静态和动态链接下连续调用两次后卸载。
- [真实 Redis 8.0.5 测试](../lib/bindings/xredis/test/client_interop.xl)在每端执行 12 次，覆盖 RESP2、RESP3，明文、TLS、双向 TLS，以及数字地址、DNS 和地址列表。使用带零字节的名称验证普通、模式、分片订阅，核对发布、全部退订、批量读取和关闭后的状态。
- [分配失败测试](../lib/bindings/xredis/test/subscriber_allocations.xl)覆盖批容器、订阅启动、通知、名称描述符和原生请求。领取回复时若返回对象预分配失败，原有两条回复仍可读取。每端静态和动态各加测 32 轮，各记录 192 次分配和 192 次释放。另拒绝 13 种 C 声明偏差、6 种字段宽度偏差和 8 种错误实参。
- [回滚测试](../lib/bindings/xredis/test/subscriber_failures.xl)最初在收到 `NOT_SENT` 后立即检查注册表，Windows 诊断版 32 次中有 3 次抢在物理清理完成前读取。现在等对端收到下一条 PING 后检查条目数、名称字节和订阅数均已归零，Windows JIT 连续 32 次通过。
- 18 组上游 C 测试实际引用 79 个函数，未启用通知模块的私有探针。Windows 首次完整运行的 `test_dial` 报 `atomic wait expired`。原样单跑时 JIT 4 次均失败，独立 AOT 4 次中失败 1 次。带跟踪的 3 次未复现，原样完整重跑通过 1 次。这个间歇性超时的原因仍待确认。

[手写 C](../lib/bindings/xredis/bench/subscriber_reference.c) 与 [xlang](../lib/bindings/xredis/bench/subscriber.xl) 交替启动 11 对独立进程，每个进程先执行一次，再重复 32 次。收发计时包含建立客户端、启用订阅、确认、可读通知、领取批内消息、比较及关闭。状态查询复用已有连接，分别测量活跃和物理关闭后的查询。表内为每次操作的耗时中位数，按 C / xlang 排列，单位为微秒。

| 平台与链接 | 收发首次 | 收发重复 | 活跃查询重复 | 关闭后查询重复 |
| --- | --- | --- | --- | --- |
| Windows 静态 | 2172.5 / 1581.3 | 344.353 / 197.906 | 0.088 / 1.403 | 0.091 / 1.469 |
| Windows 动态 | 1221.5 / 1672.7 | 177.891 / 244.750 | 0.091 / 1.781 | 0.097 / 1.681 |
| Linux 静态 | 667.4 / 712.1 | 188.991 / 203.038 | 0.047 / 0.531 | 0.047 / 0.556 |
| Linux 动态 | 684.4 / 811.3 | 223.872 / 461.391 | 0.094 / 1.269 | 0.097 / 1.175 |

按各组合的分配中位数相减，xlang 首次收发多 8 至 36 次分配，重复收发平均每次多 5.375 至 5.5 次。计数含对端活动，计时也受并行构建影响。C 使用栈上槽位和借用视图。xlang 另有句柄借用、命令与通知对象、批容器、输入描述符、错误保存和恢复、返回对象预分配及结果转换，并复制 1 字节频道和 3 字节消息。关闭后查询的 xlang 分配中位数为零，仍有调用和状态转换开销。这些数据不足以证明零开销。

```powershell
python tools/check_xredis_bench.py --xl $xl --workload subscriber --linkage static --pairs 11 --warm 32 --out "$out/subscriber-static"
python tools/check_xredis_bench.py --xl $xl --workload subscriber --linkage dynamic --pairs 11 --warm 32 --out "$out/subscriber-dynamic"
```

## xredis 订阅清单、快照与恢复

[第 19 课](../lib/bindings/xredis/examples/subscriptions.xl)用 `Subscriptions` 离线记录期望订阅，演示去重、快照和版本变化。[第 20 课](../lib/bindings/xredis/examples/subscription_replay.xl)在新的回环连接上驱动一次 `SubscriptionReplay`，核对确认数和版本。两课均可独立运行，无需数据库。回放只重新订阅，断开期间丢失的消息无法找回。自动重连会话见下一节。

[双平台回执](../dev/release-materials/provenance/xrt-xredis-subscriptions-candidate-20261215.json)锁定 XRT `0eb65f0e`。本阶段新增 18 个原生函数，累计映射 118/215 个函数、161 个常量、36 个结构的 234 个字段和 3 种回调。其余 97 个函数涉及订阅会话、客户端缓存跟踪、角色、Sentinel 和集群。 验收期间本地 XRT 更新至 `56bbc31e`，相对于基线仅两份 Sentinel 测试脚本改变了端口区间。本批未使用这两份脚本，回执分别记录了版本和差异。

- [集合与恢复测试](../lib/bindings/xredis/test/subscriptions_contract.xl)覆盖重复编辑、按类退订、二进制与空名称、快照引用和分批恢复。快照可以独立于集合存在，`at()` 复制出的名称也可以独立于快照存在。空名称与越界分别返回空字节串和空引用。回放期间连接拒绝其他控制命令。回放完成后可继续使用该连接。
- [失败测试](../lib/bindings/xredis/test/subscriptions_failures.xl)覆盖编辑限额、版本过期、取消、超时、服务端拒绝、错误确认数和提前销毁。复用未清空的观察对象会被拒绝。销毁回放对象后，已取得的观察者和服务端错误回复仍可读。[分配失败测试](../lib/bindings/xredis/test/subscriptions_allocations.xl)核对每个失败预算下的状态和重试。两端静态、动态各做 32 轮离线扫描，均记录 2272 次分配和 2272 次释放，存活数量与字节数不变。另拒绝 15 种 C 声明偏差、7 种字段宽度偏差和 8 种错误实参。
- Windows 和 Linux 各跑 39 组测试、20 个示例，源码 JIT 和独立 AOT 共执行 118 次。各从 56 个文件的独立归档恢复后再验证自动、动态、静态链接和不兼容宿主，共执行 357 次。另有 160 次复跑。三个共享模块各在两种链接方式下调用两次再卸载。每端核对 270 份编译输入报告。
- [真实 Redis 8.0.5](../lib/bindings/xredis/test/client_interop.xl)每端执行 12 次，覆盖 RESP2、RESP3、明文、TLS、双向 TLS、数字地址、DNS 和地址列表。第一条连接逐项订阅，第二条在第一条物理关闭后从清单分三批恢复。两次均核对普通、模式、分片的二进制消息及全部退订。

[上游 C 测试驱动](../tools/check_xredis_client_host.py)增加订阅集合测试，单独补测保留集合、读取集合状态和保留快照，19 组共引用 97 个函数。保留原有 TLS 清理顺序调整与认证超时测试。Windows 的 `test_dial` 诊断两次均观察到 30 毫秒的初始化期限已到、状态为 `XREDIS_READY_TIMEOUT`、DNS 查询仍为零。驱动保留原来的初始化、拨号短期限和结束状态断言，另为两类超时各加一次 1000 毫秒的测试，在长预算下强制等待 DNS 进入阻塞。仅调整测试驱动，原始上游文件和供应方合并头未改。

Windows 通知套件曾在 JIT 和独立 AOT 下超过外层的 150 秒限制。两次单独的 JIT 复跑也超时，带进度记录的一次用时 68.171 秒并完成全部 2048 个分配预算。完整套件的外层限制单独调至 600 秒后两端通过，保留所有单次等待时限。耗时波动的原因仍待确认。Linux 首次跨盘读取源码时 JIT 超过 240 秒，改为逐文件校验的 WSL 本地副本后完成源码回归。

[手写 C](../lib/bindings/xredis/bench/subscriptions_reference.c) 与 [xlang](../lib/bindings/xredis/bench/subscriptions.xl) 交替启动 11 对进程，每个进程先做一次，再重复 32 次。编辑包括创建集合、加入同一名称两次、移除并释放。读取包括从已有集合取得快照、比较一个 3 字节名称并释放。恢复包括建立新连接、恢复一个名称、核对确认和版本、关闭与释放。表内为每次操作的耗时中位数，按 C / xlang 排列，单位为微秒。

| 平台与链接 | 编辑首次 | 编辑重复 | 读取首次 | 读取重复 | 恢复首次 | 恢复重复 |
| --- | --- | --- | --- | --- | --- | --- |
| Windows 静态 | 20.5 / 66.4 | 6.272 / 21.678 | 0.6 / 29.8 | 0.134 / 13.222 | 1158.6 / 1258.1 | 571.003 / 686.581 |
| Windows 动态 | 20.2 / 84.9 | 6.391 / 25.916 | 1.0 / 34.7 | 0.141 / 15.006 | 1667.8 / 2428.1 | 765.606 / 1005.956 |
| Linux 静态 | 10.0 / 29.1 | 2.063 / 8.109 | 0.4 / 14.5 | 0.056 / 4.631 | 614.0 / 619.3 | 729.862 / 773.522 |
| Linux 动态 | 18.9 / 44.3 | 6.734 / 23.022 | 1.2 / 17.9 | 0.150 / 12.022 | 699.7 / 745.9 | 859.444 / 847.528 |

编辑和读取两项的首次与重复分配中位数相同，分别为 C / xlang 的 8 / 13 次与 0 / 3 次。编辑另有集合所有者、三次输入固定与描述符构造，读取另有快照所有者和名称复制。恢复的分配中位数相减，首次多 7 至 22 次，重复平均每次多 12.875 至 12.969 次。差异包括回放槽位、请求持有者、客户端句柄、就绪与关闭观察者、状态转换和错误检查。回放复用上游队列、锁与原生 Future，不创建代理 Future。分配包括对端活动，测试期间也有并行构建，不能据此认定零开销。

```powershell
python tools/check_xredis_bench.py --xl $xl --workload subscriptions --linkage static --pairs 11 --warm 32 --out "$out/subscriptions-static"
python tools/check_xredis_bench.py --xl $xl --workload subscriptions --linkage dynamic --pairs 11 --warm 32 --out "$out/subscriptions-dynamic"
```

## xredis 订阅会话与连接代次

[第 21 课](../lib/bindings/xredis/examples/subscription_session.xl)让本地对端确认订阅后主动断开。会话为同一份清单重建连接，输出 `generation 1 revision 1` 和 `generation 2 revision 1`。前一个数字标识已恢复的连接，后一个数字标识已经应用的订阅版本。断线期间遗漏的消息无法通过重新订阅取回。

[双平台回执](../dev/release-materials/provenance/xrt-xredis-session-candidate-20261215.json)记录 XRT `56bbc31e` 的 9 个新增函数和 3 个新增回调。累计映射 127/215 个函数、169 个常量、40 个结构的 261 个字段和 6 个回调。剩余 88 个函数涉及客户端缓存跟踪、角色、Sentinel 和集群。现有 `redis` 包和用户运行目录保持原样。

- [重连与增量修改](../lib/bindings/xredis/test/session_contract.xl)检查断线、再次订阅、重复编辑、订阅变更、旧队列排空和新旧连接的区分。取得当前连接后可以等待读取、批量接收和观察关闭。释放读取引用不会关闭连接。旧连接内未读的消息仍可取出。
- [资源归属和退出](../lib/bindings/xredis/test/session_failures.xl)检查参数拒绝、独占清单、重试上限、回调借用过期、状态通知内显式保留和释放最后一个所有者。[回调异常](../lib/bindings/xredis/test/session_callbacks.xl)分别验证连接发起前后、通知和最终清理中的异常传递。
- [内存分配失败](../lib/bindings/xredis/test/session_allocations.xl)逐次提高预算。两端的静态和动态检查均在预算 10 时首次受理会话，编辑在预算 5 时成功。额外连续拒绝 32 次错误配置，每组 512 次分配和 512 次释放，存活数量与字节数不变。两端各拒绝 16 项 C 声明偏差、7 项字段宽度偏差和 8 项错误实参。
- [真实 Redis 8.0.5](../lib/bindings/xredis/test/client_interop.xl)覆盖 RESP2、RESP3、数字地址、DNS 和预备地址列表，分别经过明文、TLS 和双向 TLS。自动会话在已验证的服务连接上恢复普通、模式、分片三类二进制订阅，并通过会话修改清单，确认收到全部三条消息。强制断线和代次切换使用可控的回环对端。
- [上游 C 测试驱动](../tools/check_xredis_client_host.py)验证 20 组、106 个客户侧函数。Windows 原始驱动三次诊断在模式 1 等待服务端错误时先触发 60 毫秒超时，随后重试一次。保留模式 0 和 4 的 60 毫秒超时，其他五组使用会话默认的 5000 毫秒，两轮诊断均得到原定状态和重试次数。Linux 七组均保留原始 60 毫秒。仅调整测试驱动，保留所有断言。

每端各运行 43 组测试和 21 个示例，源码 JIT 和独立 AOT 共执行 128 次。分别从含 60 个文件的归档还原后，自动、动态、静态链接和不兼容宿主检查共执行 387 次。四个会话用例与第 21 课另做 160 次复跑。四个共享模块在两种链接下均完成两次调用后卸载。每端核验 293 份编译输入报告。

[手写 C](../lib/bindings/xredis/bench/session_reference.c) 和 [xlang](../lib/bindings/xredis/bench/session.xl) 使用同一连接对端、实现和订阅清单，交替运行 11 对进程。每个进程先执行一次，随后重复 32 次。完整周期包含创建、建连、恢复一个二进制频道、通知上线、读取代次和订阅数量、关闭并等待退出。单独读取使用已经连通的会话，复用调用者准备的结果槽位。表内为每次操作的中位耗时，单位为微秒，按 C / xlang 排列。

| 平台与链接 | 完整周期首次 | 完整周期重复 | 读取首次 | 读取重复 |
| --- | --- | --- | --- | --- |
| Windows 静态 | 8526.0 / 13604.3 | 1189.91 / 1457.14 | 1.3 / 11.6 | 0.247 / 4.669 |
| Windows 动态 | 7051.8 / 13403.1 | 1687.19 / 2668.20 | 2.1 / 14.1 | 0.256 / 5.384 |
| Linux 静态 | 822.9 / 1032.1 | 942.70 / 1257.31 | 0.9 / 4.3 | 0.106 / 2.191 |
| Linux 动态 | 822.0 / 899.6 | 1171.37 / 1453.27 | 2.0 / 7.4 | 0.272 / 3.494 |

两端单独读取均未记录额外堆分配，但 xlang 每次仍有句柄检查、字段读取、状态转换和临时结构复制。完整周期的分配中位数相减，首次多 33 至 35 次，重复时平均每次多 34.78 至 35 次。涉及回调组和引擎句柄持有、会话与读取槽位、设置投影、状态快照、关闭观察以及回调异常检查。沿用上游连接、锁、推送队列和 Future。测试并行运行了其他构建，计数也包括回环对端的活动。当前结果不能证明零开销。

```powershell
python tools/check_xredis_bench.py --xl $xl --workload session --linkage static --pairs 11 --warm 32 --out "$out/session-static"
python tools/check_xredis_bench.py --xl $xl --workload session --linkage dynamic --pairs 11 --warm 32 --out "$out/session-dynamic"
```

## xredis 缓存失效顺序与服务器角色

[第 22 课](../lib/bindings/xredis/examples/tracking_keys.xl)读取含零字节的键和空键。[第 23 课](../lib/bindings/xredis/examples/tracking_sequence.xl)先取出失效推送，再看先到的查询结果。两者在同一连接上的接收序号分别为 2 和 1，旧值不能放回缓存。序号不能跨连接比较。观察接收顺序和要求服务器启用跟踪是两个分开的操作。[第 24 课](../lib/bindings/xredis/examples/role_replicas.xl)从 ROLE 回复逐项读取副本地址与复制偏移。

[双平台回执](../dev/release-materials/provenance/xrt-xredis-tracking-role-candidate-20261215.json)记录 XRT `56bbc31e` 新增的 14 个函数，累计映射 141/215 个函数、200 个常量、50 个结构中的 304 个字段和 6 种回调。此批次余下的 74 个函数由 Sentinel 的 17 个和集群的 57 个组成。旧版 `redis` 和正式运行目录保持原样。两端沿用订阅会话回执锁定的独立编译器和 SDK。验收期间工作区的运行包已有更新，此处结果只覆盖回执中的实测版本。

- `TrackingPush` 接收原队列的引用，调用者只能取走一次回复。相邻的缓存控制和查询共用原生 Future，各自保留执行状态、接收序号、回复和错误。取消与迟到的回复仍遵循上游队列顺序。
- ROLE 解析成功后保留来源，失败时保留上一份有效结果，替换和清空时释放。复制名称失败时原生游标可能已经前移，重试应从保留的输入重新读取。
- 真实 Redis 8.0.5 以明文、TLS 和双向 TLS 验证 RESP2、RESP3、三种寻址路径、身份及显式 ROLE。RESP3 使用第二个客户端修改键并验证 OPTIN 失效通知。RESP2 重定向帧、其他角色、取消、超时和错误注入由本地对端覆盖。
- Linux 原型测试中，64 个逻辑请求均已完成时仍可能剩下一个正在收尾的请求。独占测试连接会先确认已就绪、未关闭且请求数为零，再提交一次 WATCH。另测忙连接返回过载。没有增加自动重试。
- 两端各运行 24 组上游 C 测试，核对 120 个客户端相关导出。每端 121 项映射测试和 39 项共享模块测试通过。20 项 C 声明变动、12 项字段宽度变动和 10 项持有者类型错误均被拒绝。动态及静态路径分别测到 ROLE 的 32 次故障与恢复检查共分配和释放 288 次，活跃分配数不变。
- 每端的 50 项测试和 24 个范例以源码 JIT 和独立 AOT 执行 148 次。分别还原 69 个文件的归档后，自动、动态、静态链接和宿主不兼容检查共执行 447 次。新增的七项测试与三课另复跑 320 次。七个共享模块在两种链接下均完成两次调用后卸载。每端核验 343 份编译输入报告。

[手写 C](../lib/bindings/xredis/bench/tracking_reference.c) 与 [xlang](../lib/bindings/xredis/bench/tracking.xl) 使用同一安装包和本地对端，每种情况交替启动 11 对进程。各进程先执行一次，再连续执行 32 次。下表按 C / xlang 列出每次操作的中位耗时，单位为微秒。

| 平台与链接 | 阶段 | 读取失效键 | 读取副本 | 跟踪 GET | CACHING 与 GET |
| --- | --- | ---: | ---: | ---: | ---: |
| Windows 静态 | 首次 | 2.2 / 23.4 | 4.6 / 14.1 | 614.5 / 232.8 | 391.5 / 443.8 |
| Windows 静态 | 重复 | 0.0500 / 4.2125 | 0.0969 / 3.8656 | 475.79 / 359.44 | 551.14 / 323.77 |
| Windows 动态 | 首次 | 3.7 / 30.0 | 4.3 / 14.2 | 167.8 / 598.6 | 193.3 / 262.1 |
| Windows 动态 | 重复 | 0.0563 / 4.3250 | 0.0906 / 3.9531 | 169.18 / 274.39 | 173.89 / 377.00 |
| Linux 静态 | 首次 | 0.4 / 3.9 | 0.6 / 2.9 | 144.0 / 166.8 | 159.4 / 196.9 |
| Linux 静态 | 重复 | 0.0437 / 1.4812 | 0.0844 / 1.3687 | 129.68 / 148.13 | 132.95 / 176.71 |
| Linux 动态 | 首次 | 0.5 / 6.2 | 1.1 / 4.9 | 173.6 / 185.8 | 187.9 / 224.0 |
| Linux 动态 | 重复 | 0.0469 / 3.4156 | 0.0719 / 3.1687 | 152.99 / 173.43 | 171.18 / 210.37 |

前两列使用已解析的回复。xlang 生成独立的键或主机名字节，每次多一次分配，ROLE 还涉及来源引用和游标错误检查。后两列使用已协商的连接和预先准备的结果槽，计入收发、结果检查、提取失效键和清空槽位。xlang 每次多四次分配，包含句柄检查、参数与返回结构转换、结果管理和字节复制。四项均未观察到重新分配。查询计时含对端活动和调度延迟，同时有其他构建运行，不能据此断言某端更快或桥接零开销。

```powershell
python tools/check_xredis_bench.py --xl $xl --workload tracking --linkage static --pairs 11 --warm 32 --out "$out/tracking-static"
python tools/check_xredis_bench.py --xl $xl --workload tracking --linkage dynamic --pairs 11 --warm 32 --out "$out/tracking-dynamic"
```

## xredis Sentinel 发现与切换

[第 25 课](../lib/bindings/xredis/examples/sentinel_seeds.xl)用三个种子地址说明何时换下一个地址、何时终止发现。[第 26 课](../lib/bindings/xredis/examples/sentinel_handoff.xl)验证主节点身份，移交连接，销毁发现对象后用原连接发送 PING。[第 27 课](../lib/bindings/xredis/examples/sentinel_switch.xl)收到端口 2222 的通知，重新查询后验证端口 6102 的主节点，连接池代次从 1 变为 2。

[双平台回执](../dev/release-materials/provenance/xrt-xredis-sentinel-candidate-20261215.json)记录 XRT `56bbc31e` 的 17 个新增函数和 3 种回调。累计映射 158/215 个函数、222 个常量、57 个结构中的 362 个字段和 9 种回调。两端均从当时的本地交付目录单独提取编译器、运行库与 SDK，逐文件核对了每端 2093 个输入。两份 `xrt.h` 的 SHA-256 均以 `de2141bd` 开头。结果只适用于回执列明的实测版本。正式运行包和旧 `redis` 未替换。

- 发现过程由调用者串行推进。种子和主节点回调使用借用的尝试对象，连接回调中不得重入当前发现对象。只有成功启动专用客户端并返回 OK 时才移交引用。回调启动后又抛出异常会关闭并释放候选。观察者单独持有原生 Future，已验证的客户端只能取走一次。
- 连接池沿用原生维护和订阅机制。通知回调能在外部持有者释放后检查并保留正在关闭的池。通知结束前保留存储，拒绝创建不会调用用户的 Drop。过期的角色结果不能挤掉可用主节点。对端切换时，可能已执行的命令不会重放。
- 每端以真实 Redis 8.0.5 主节点和独立 Sentinel 进程验证 RESP2、RESP3、发现、接管、池内 PING、监听及首次补查。明文、TLS 和双向 TLS 各跑静态和动态 JIT 与独立 AOT。双向 TLS 还验证缺少客户端证书时被拒绝。Windows 首次双向 TLS 运行停在监督程序的服务身份检查，重新建立独立实例后四种组合通过。错误通知、角色过期、切换和未决请求收尾由可控对端验证。真实服务未执行主从切换。
- 每端 27 组上游 C 测试覆盖 137 个客户端相关导出。141 项 Redis 映射测试和 39 项共用检查通过。24 个 C 声明变体、12 个字段宽度变体及 12 个错误类型调用均被拒绝。两端及两种链接下，发现和池创建分别在分配预算 9 和 13 首次成功。客户端移交前注入分配失败仍可重试取走并完成 PING。
- Linux 测试曾把 5000 毫秒当成回调参数的绝对上限。上游用 `nextafter` 向上调整截止时间，再以 `ceil` 计算剩余毫秒数。在相邻两次时钟读数相同的情况下可以得到 5001。测试允许这 1 毫秒的取整差异，绑定原样传递超时。
- 每端 56 个测试与 27 个范例以源码 JIT 和独立 AOT 执行 166 次。76 个文件的归档还原后，自动、动态、静态链接与宿主不兼容检查共执行 501 次。六个新测试和三课另复跑 288 次。六个共享模块在两种链接下各运行两次并卸载。每端核验 380 份编译报告。

[手写 C](../lib/bindings/xredis/bench/sentinel_reference.c) 与 [xlang](../lib/bindings/xredis/bench/sentinel.xl) 使用同一回环对端、安装包、协议和超时。每种情况交替运行 11 对进程。各进程首次执行后再连续执行 32 次。表内为每次操作的中位耗时，单位为微秒，按 C / xlang 排列。

| 平台与链接 | 阶段 | 发现与移交 | 单成员池完整周期 | 读取已上线池的状态 |
| --- | --- | ---: | ---: | ---: |
| Windows 静态 | 首次 | 1784.9 / 3258.0 | 3550.1 / 2535.7 | 0.4 / 3.0 |
| Windows 静态 | 重复 | 1496.86 / 1843.63 | 1488.11 / 1703.44 | 0.1031 / 0.6906 |
| Windows 动态 | 首次 | 25053.4 / 47055.5 | 25909.2 / 25050.1 | 0.9 / 6.4 |
| Windows 动态 | 重复 | 1651.67 / 2250.29 | 1327.62 / 1800.46 | 0.1094 / 0.6969 |
| Linux 静态 | 首次 | 849.0 / 923.1 | 853.4 / 946.8 | 0.4 / 1.7 |
| Linux 静态 | 重复 | 714.01 / 765.30 | 704.81 / 753.37 | 0.0500 / 0.3375 |
| Linux 动态 | 首次 | 1417.7 / 1453.5 | 1184.5 / 1492.4 | 0.9 / 2.4 |
| Linux 动态 | 重复 | 1924.64 / 2052.65 | 1256.58 / 1385.07 | 0.1125 / 0.6094 |

发现包含查询、角色校验、移交、关闭与等待。池周期包含创建、维护、通知、读取与关闭。分配中位数相减，发现首次多 38 至 43 次，重复时每次多 38 次。池周期首次多 43 至 57 次，重复时每次约多 43 次。额外成本包括持有回调和引擎引用、设置与结果转换、端点字节复制、观察者管理和异常检查。最后一个外部池持有者释放时还要更新存储引用计数。读取已上线池的状态没有观察到额外堆分配，仍有句柄检查和结构投影开销。并行构建期间，含网络和调度的计时波动较大，尤其是 Windows 动态链接首次调用。不能据此认定零开销。

```powershell
python tools/check_xredis_bench.py --xl $xl --workload sentinel --linkage static --pairs 11 --warm 32 --out "$out/sentinel-static"
python tools/check_xredis_bench.py --xl $xl --workload sentinel --linkage dynamic --pairs 11 --warm 32 --out "$out/sentinel-dynamic"
```

## xredis 集群拓扑与单次路由

[第 28 课](../lib/bindings/xredis/examples/cluster_tags.xl)从两个键算出同一槽号。[第 29 课](../lib/bindings/xredis/examples/cluster_redirect.xl)区分 MOVED 与 ASK。[第 30 课](../lib/bindings/xredis/examples/cluster_shards.xl)对比已分配和空缺的槽。[第 31 课](../lib/bindings/xredis/examples/cluster_policy.xl)检查目标地址，在发包前拒绝未配置的端点。四课均可离线运行。

[双平台回执](../dev/release-materials/provenance/xrt-xredis-cluster-topology-candidate-20261215.json)记录 XRT `56bbc31e` 的 10 个拓扑与 9 个路由函数。累计映射 177/215 个函数、269 个常量、65 个结构中的 437 个字段和 10 种回调。余下的 38 个函数分为节点池 9 个、刷新与地图快照 17 个、托管客户端与同步调用 12 个。

- 原生拓扑保留解析它的回复。节点按最后一次成功查询保留拓扑，复用同一快照时无需反复增减引用。查不到槽时保持原值。主机名、节点标识等仅在调用对应方法时复制。路由持有选池回调，回调异常或未返回 READY 时释放已选的池引用。路由与 Sentinel 发现均拒绝回调中的递归访问和关闭。
- 每端在独立回环进程启动 Redis 8.0.5 单节点集群，核对进程身份、集群状态和 16,384 个槽。以 RESP2 与 RESP3 读取 SHARDS、SLOTS，按槽取回含零字节的值。明文、TLS 与双向 TLS 各跑静态和动态 JIT、独立 AOT。双向 TLS 另检查缺少客户端证书时连接被拒绝。跨节点 MOVED、ASKING 紧邻业务命令、控制失败、重定向上限、取消后可能已执行的命令不重发，均由可控对端验证。未演练真实多节点故障切换。
- Windows 构建中，MinGW 为拓扑创建函数生成了 `___chkstk_ms` 引用。独立静态消费者首次链接时缺少该符号。打包工具检测到该引用时，编译并归档项目已有的[栈探测实现](../lib/bindings/xmqtt/hosted/win_stack_probe.S)，核对符号及源码和目标文件摘要。保留编译器的栈探测行为。
- 每端 29 组上游 C 测试覆盖 156 个客户端相关导出。156 项 Redis 映射测试和 39 项共用检查通过。GCC 拒绝 29 个错误声明，xlang 拒绝 14 个字段宽度变体及 12 个错误类型调用。静态和动态链接下，拓扑与路由工厂分别在分配预算 1 和 7 首次成功。检查失败后重试和回调所有权。
- 每端 66 个测试和 31 个示例经源码 JIT 和独立 AOT 执行 194 次。Windows 归档还原 87 个文件，Linux 还原 86 个。每端用还原包执行 585 次，覆盖自动选择、静态、动态链接及宿主不兼容检查。新增 10 个测试与 4 课另复跑 448 次。10 个共享模块各在两种链接下运行两次并卸载。每端核验 446 份编译报告。
- Linux 原生回归期间，Windows 报告虚拟内存不足，WSL 进程退出。复核已有编译输入与产物后保留 72 份安装包和 97 份源码结果。两份零字节报告已隔离，对应测试和两项中断的测试均重新执行。最终计数只包含已验证的完整报告。

[手写 C](../lib/bindings/xredis/bench/cluster_reference.c) 和 [xlang](../lib/bindings/xredis/bench/cluster.xl) 使用同一安装包、键和 SLOTS 输入。每种情况交替运行 11 对进程。表中为 C / xlang 每次操作的中位耗时，单位微秒。每个进程先计一次，再计 1,000 次重复操作。回复解析、初始拓扑、参数和回调准备在计时区间外。拓扑列统计新建并释放一份快照，路由列统计选池回调拒绝请求且未发包的完整路径。测量期间有并行构建，耗时含语言循环和调度影响。

| 平台与链接 | 阶段 | 槽号 | 查表并读取端口 | 构建拓扑 | 拒绝路由 |
| --- | --- | ---: | ---: | ---: | ---: |
| Windows 静态 | 首次 | 1 / 2.9 | 0.5 / 11.6 | 72.7 / 91.3 | 17.1 / 80.8 |
| Windows 静态 | 重复 | 0.0244 / 0.1656 | 0.0159 / 2.7457 | 85.1306 / 104.4465 | 2.2943 / 41.8541 |
| Windows 动态 | 首次 | 0.7 / 3.2 | 0.3 / 13 | 76.9 / 94.4 | 12.8 / 74.5 |
| Windows 动态 | 重复 | 0.0255 / 0.1594 | 0.0174 / 2.8365 | 83.8372 / 99.3261 | 1.9891 / 38.745 |
| Linux 静态 | 首次 | 0.5 / 1.3 | 0.3 / 4.3 | 76.3 / 91.7 | 9.1 / 28.8 |
| Linux 静态 | 重复 | 0.0216 / 0.0946 | 0.0171 / 0.9646 | 101.4492 / 96.5484 | 0.703 / 19.0204 |
| Linux 动态 | 首次 | 0.3 / 1 | 0.4 / 5.7 | 77.7 / 95.9 | 13.2 / 52.1 |
| Linux 动态 | 重复 | 0.0223 / 0.1376 | 0.018 / 2.4038 | 97.1107 / 105.2282 | 2.0078 / 55.6651 |

两端首次和重复调用的 XRT 堆分配中位数一致。槽号计算和复用节点查表均为 0 / 0，构建拓扑为 1 / 3，拒绝路由为 1 / 9。四项重分配中位数均为零。查表仍有外部对象访问检查和首次持有快照的成本。构建时输出槽转移所有权并创建句柄。路由还需投影参数与配置、持有和调用回调、检查异常、复制主机名、转换结果并清理句柄。这些结果不能证明零桥接开销。

```powershell
python tools/check_xredis_bench.py --xl $xl --workload cluster --linkage static --pairs 11 --warm 1000 --out "$out/cluster-static"
python tools/check_xredis_bench.py --xl $xl --workload cluster --linkage dynamic --pairs 11 --warm 1000 --out "$out/cluster-dynamic"
```

## xredis 集群节点池与逐次授权

[第 32 课](../lib/bindings/xredis/examples/cluster_permissions.xl)用剩余时间为零和明确拒绝两个例子解释为什么没有建连。[第 33 课](../lib/bindings/xredis/examples/cluster_reuse.xl)在回环地址上用两个槽访问同一端点，观察一次创建和一次命中。两课均无需安装 Redis。[包内指南](../lib/bindings/xredis/README.md)说明连接上限、回调作用域和副本连接的 READONLY 初始化。

[双平台回执](../dev/release-materials/provenance/xrt-xredis-cluster-nodes-candidate-20261215.json)覆盖新增的 9 个节点池函数。累计映射 186/215 个函数、272 个常量、67 个结构中的 473 个字段和 12 种回调。XRT 本机和远端 HEAD 均为 `d6c5d485`，相对锁定的 `56bbc31e` 未改变扩展源码。剩余 17 个刷新与地图快照函数、12 个托管客户端与同步调用函数。旧包退役及正式交付仍待完成。

- 每次查找都按端点重新授权。每个缓存独立记录授权线程，允许并发，拒绝同线程递归。回调期间借用地址，读取主机名时才转换为字节串。原生路由直接使用 `xredisClusterNodesGetPool`，同时持有缓存。
- 成功选池后，输出槽持有原生池引用。`take()` 分配包装对象失败时可以重试，关闭槽时释放尚未取走的引用。调用方释放已经取出的池只归还自己的引用。最后一个缓存持有者触发关闭，原生 Drop 完成后才释放回调资源。
- 两端各执行 71 个测试、33 个教学示例。源码 JIT 和独立 AOT 共 208 次，安装包自动、静态、动态共 627 次，含 3 次绑定拒绝检查。每端另核对 30 组上游 C 测试、168 项映射测试和 39 项公共测试。5 项共享库测试各在静态和动态模式调用两次再验证物理卸载。5 项测试与两课另跑了 224 次独立程序。
- 两端各拒绝 21 处 C ABI 变异、16 处字段宽度变异和 12 种类型误用。逐次注入分配失败时，创建缓存的首次成功预算是 11，路由是 7。真实 Redis 8.0.5 单主节点持有全部 16,384 个槽。明文、TLS、双向 TLS 均实跑 RESP2、RESP3、SHARDS、SLOTS 和二进制键路由。多节点故障转移尚待验证。
- Windows 首轮上游 Sentinel JIT 失败，诊断截断。相同入口独立复跑 4 次及整套重跑通过。另有一次独立拨号分配测试在第 92 行比较进程存活字节和分配数时失败，原程序随后的 24 次运行和重新构建均通过。两项原因均未确定。

同版手写 C / xlang 每次调用的中位耗时，单位为微秒。每种链接方式交替执行 11 对新进程，各测首次和 128 次重复。创建列包含关闭并等待，命中列包含取池和释放，拒绝路由在网络提交前结束。引擎启动、地图解析、命中前预建连接和输出槽准备均在计时外。同期有其他编译和回归任务。

| 平台和链接 | 阶段 | 创建至关闭 | 拒绝查询 | 命中取池 | 拒绝路由 |
| --- | --- | --- | --- | --- | --- |
| Windows 静态 | 首次 | 60.4 / 103.4 | 1 / 26.4 | 3.4 / 39.8 | 16.5 / 69.8 |
| Windows 静态 | 重复 | 74.3219 / 119.3813 | 0.1727 / 7.5844 | 0.3125 / 17.5531 | 2.5195 / 44.1609 |
| Windows 动态 | 首次 | 60.6 / 107.1 | 3 / 27.9 | 3.2 / 46 | 18 / 77.6 |
| Windows 动态 | 重复 | 60.707 / 113.8242 | 0.1813 / 7.4773 | 0.3187 / 16.568 | 2.6383 / 45.0219 |
| Linux 静态 | 首次 | 46.5 / 59.6 | 0.6 / 10.8 | 1.1 / 11.8 | 9.3 / 27 |
| Linux 静态 | 重复 | 72.9906 / 80.9523 | 0.0836 / 2.7109 | 0.1359 / 5.8211 | 0.8477 / 9.1727 |
| Linux 动态 | 首次 | 59.6 / 89.9 | 0.9 / 11.5 | 1.5 / 20.5 | 12.4 / 44.4 |
| Linux 动态 | 重复 | 64.0531 / 94.0922 | 0.1719 / 5.9547 | 0.2617 / 14.1195 | 2.3195 / 25.3922 |

命中路径的 XRT 堆分配中位数为 0 / 4。每种链接方式另用 7 组进程分段测量，首次和重复结果一致。授权中读取主机名占 1 次，`take()` 取得受管池引用占 3 次，释放为 0。仅在诊断中跳过主机名读取后总数降至 3。正常授权仍核对主机名。创建还需打包配置、持有回调、管理关闭观察者和引用。查询包含互斥、重入检查、回调作用域和对象访问检查。路由还需投影参数、结果和主机名。计数器覆盖进程级 XRT 调试堆，可能包含后台活动。完整计数、时间范围和采样摘要见回执。当前实现仍有桥接开销。

```powershell
python tools/check_xredis_bench.py --xl $xl --workload nodes --linkage static --pairs 11 --warm 128 --out "$out/nodes-static"
python tools/check_xredis_bench.py --xl $xl --workload nodes --linkage dynamic --pairs 11 --warm 128 --out "$out/nodes-dynamic"
```

## xredis 刷新集群地图与保留快照

[第 34 课](../lib/bindings/xredis/examples/cluster_coalesce.xl)将两个请求合并为同一次刷新，用零超时观察它们共享的结果。[第 35 课](../lib/bindings/xredis/examples/cluster_snapshot.xl)用本地监听器回答一条 CLUSTER SLOTS 查询，依次释放请求、协调器和地图，最后读取拓扑。两课均无需安装 Redis。[使用说明](../lib/bindings/xredis/README.md)列出驱动刷新、更新种子和释放各类引用的步骤。

[双平台回执](../dev/release-materials/provenance/xrt-xredis-cluster-refresh-candidate-20261215.json)记录新增的 14 个协调器函数与 3 个地图函数。累计映射 203/215 个函数、289 个常量、71 个结构中的 523 个字段和 12 种回调。仍需接入 12 个托管客户端与同步调用函数，核对旧包功能并完成正式交付。

- 种子主机字节、端口和 TLS 设置通过编译期数组映射生成地址描述符。XRT 自行校验、复制种子，并持有节点池。协调器还保留一个语言侧节点池引用，避免调用方释放自己的引用时提前触发关闭。并发调用方各自持有观察结果，只有一个驱动方推进刷新。
- 请求结果记录发布时的状态。更新需求和发布发生交错时，已发布的地图可以同时标记为过期。服务器拒绝或格式错误均保留上一份地图。关闭时原生查询可能仍在结束，后来到达的答复不会改写已发布的结果。地图、拓扑、回复及原生查询脱离原持有者之前分别取得自己的引用。
- 两端各运行 75 个测试和 35 个教学示例。源码 JIT 和独立 AOT 共 220 次。安装包自动、静态和动态链接共 663 次，含 3 次绑定拒绝检查。各核验 488 份编译输入报告。4 项共享库用例在两种链接方式下各执行两次，随后核对实际卸载。新增的 4 项测试与两课各按两种链接方式重复 16 次，每端合计 192 次。
- 每端通过 184 项映射测试和 39 项公共测试，拒绝 31 个 ABI 变异、18 个字段宽度变异和 12 个错误用法。逐次注入分配失败时，创建协调器与发起刷新的首次成功预算分别是 7 和 3。额外覆盖关闭与授权并发、复制种子、输出位置占用、旧版本保留和关闭后的原生查询。
- 上游 31 组 C 测试在宿主 JIT 和独立程序中引用 182 个客户端导出符号。另用 GCC 编译运行 XRT `d6c5d485` 的原始单文件刷新白盒测试，覆盖时钟故障、解析跨越截止时间和重试共用截止时间。该测试使用上游自身的 XRT，单独记录来源与散列。
- 真实 Redis 8.0.5 单主节点持有全部 16,384 个槽。明文、TLS、双向 TLS 下使用 RESP2 和 RESP3 查询 SHARDS 与 SLOTS，核对过期发布、二次刷新、种子发现、结果复用与二进制 GET。多节点故障转移仍待验证。

同版手写 C / xlang 每次调用的中位耗时，单位为微秒。每种链接方式交替运行 11 对新进程，各测首次和 128 次重复。创建包含关闭并等待，加入已有刷新包含释放所获引用，拒绝包括授权和结果检查。引擎、节点池、输入数组、请求对象和供加入的刷新预先准备。测量时其他编译和测试仍在运行。

| 平台和链接 | 阶段 | 创建至关闭 | 加入已有刷新 | 授权拒绝 | 读取状态 |
| --- | --- | --- | --- | --- | --- |
| Windows 静态 | 首次 | 24 / 50.4 | 1.7 / 9.6 | 15.8 / 38.5 | 1.9 / 6.2 |
| Windows 静态 | 重复 | 12.6906 / 34.2641 | 0.2336 / 1.4203 | 5.5156 / 13.9469 | 0.0594 / 0.5219 |
| Windows 动态 | 首次 | 25.6 / 69.7 | 2.1 / 9.9 | 19.2 / 46.7 | 4.1 / 7.2 |
| Windows 动态 | 重复 | 12.9195 / 40.6063 | 0.2398 / 1.4969 | 5.9352 / 15.743 | 0.0625 / 0.5227 |
| Linux 静态 | 首次 | 15.1 / 37.7 | 0.4 / 2.4 | 6.8 / 18.9 | 0.5 / 1.8 |
| Linux 静态 | 重复 | 12.5609 / 22.0023 | 0.0836 / 0.6172 | 2.7313 / 6.7242 | 0.0391 / 0.2867 |
| Linux 动态 | 首次 | 18.2 / 48.9 | 0.5 / 2.7 | 7.5 / 23.3 | 0.3 / 1.7 |
| Linux 动态 | 重复 | 16.9094 / 39.0945 | 0.2484 / 1.2641 | 6.132 / 13.6906 | 0.0711 / 0.5305 |

两端的 XRT 堆分配中位数一致。创建为 3 / 9，授权拒绝为 3 / 5，加入已有刷新和读取状态均为 0 / 0。各项重分配中位数均为 0。创建时有数组检查、临时描述符、协调器包装、节点池持有和关闭通知成本。请求复用减少了分配，仍需检查对象和持有状态。拒绝路径还包括回调、重入保护、读取主机名与转换结果。计数范围是进程级 XRT 调试堆。即使无额外分配，调用耗时仍有差距。

```powershell
python tools/check_xredis_bench.py --xl $xl --workload refresh --linkage static --pairs 11 --warm 128 --out "$out/refresh-static"
python tools/check_xredis_bench.py --xl $xl --workload refresh --linkage dynamic --pairs 11 --warm 128 --out "$out/refresh-dynamic"
```

## xredis 托管集群客户端

[第 36 课](../lib/bindings/xredis/examples/cluster_managed.xl)用零超时解释请求被接受、等待成功和命令超时为何可以同时成立。[第 37 课](../lib/bindings/xredis/examples/cluster_bootstrap.xl)演示在收到首张集群地图前排队的 GET。两课均可离线运行。[使用说明](../lib/bindings/xredis/README.md)介绍工作线程、超时、取消及回复的所有权。

[双平台候选回执](../dev/release-materials/provenance/xrt-xredis-cluster-client-candidate-20261215.json)补齐最后 12 个托管客户端和同步调用入口。累计映射 215 个函数、297 个常量、76 个结构的 568 个字段和 12 种回调。**交付仍受工作线程退出问题阻塞**。旧 `redis` 的动态回复、快捷命令和现有调用方迁移仍待完成，两个运行树都未替换。

- `call` 和 `callSync` 都复用调用方的请求对象。XRT 拷贝需要保留的参数，只有请求被接受后才转移 Future。同步等待出错后原 Future 仍可使用。[等待故障检查](../tools/check_xredis_cluster_wait.py)在独立源码副本中替换一次等待，验证请求仍能取消且只提交一次。该检查没有修改上游头或交付文件。
- 客户端保留节点池和引擎句柄，最后一个语言引用释放时发起关闭。进度引擎和节点池引擎可以不同。两个同步调用方可同时等待，并在关闭时取得明确的关闭结果。读取者可以分别保留已发布地图、业务回复、ASKING 回复和原生操作。
- 两端各运行 79 项常规测试和 37 节教学示例，源码 JIT 与独立 AOT 合计 232 次。单独打包并解包后，以自动、静态和动态链接运行 699 次，含 3 次绑定拒绝检查。两端各核对 525 份编译输入，包含下文失败程序的构建记录。4 项共享模块测试分别在两种链接方式下调用两次并确认实际卸载。4 个新增常规测试和两课在两种链接方式下分别复跑 16 次，每端共 192 次。
- 每端通过 206 项映射检查和 39 项公共检查，分别拒绝 28 处 C 声明或字段错误、18 处 xlang 字段宽度错误和 12 个错误用法。逐次注入故障时，构造、异步提交和同步提交首次成功的分配预算依次为 14、6 和 6。
- 两端各有 33 组上游测试通过宿主 JIT 和独立 AOT，引用 194 个客户端导出符号。语言 SDK 的 XRT 为 2.0.0。另用 GCC 编译并运行上游 `a0bbe95e` 自带的两组单文件测试，覆盖 XRT 2.1.0 下的并发、截止时间、工作线程拒绝、等待失败和内存不足。两组环境使用相同的 xredis 实现头。
- 真实 Redis 8.0.5 主节点持有全部 16,384 个槽。通过明文、TLS 和双向 TLS，在 RESP2 和 RESP3 下分别核对 SHARDS、SLOTS、首次加载、失效刷新以及同步和异步二进制 GET。另用两个受控端点核对 ASK 临时路由和 MOVED 刷新。真实多主节点故障转移待验证。

### 退出限制和首轮失败

[回调复现程序](../lib/bindings/xredis/test/cluster_client_worker.xl)在节点授权期间尝试同步提交。原生库在阻塞之前拒绝该请求。引擎结束，程序打印完成标记后仍不退出。在 Windows 和 Linux 的静态、动态 JIT 和独立 AOT 中均触发 25 秒进程超时。Linux 另用行缓冲确认输出。

[带超时的复查脚本](../tools/check_xredis_cluster_worker.py)在每端运行 16 个组合。回调只查询状态，或在主线程创建并关闭请求时，8 个组合均正常退出。在回调内仅创建再关闭请求，或额外尝试同步提交时，其余 8 个组合均已打印标记并在 18 秒后超时。脚本返回非零。此项独立于常规回归。

```powershell
python tools/check_xredis_cluster_worker.py --xl $xl --out "$env:TEMP/xredis-worker-exit" --timeout 18
```

隔离诊断观察到回调线程留有一条待清理记录。与上文的 HTTP 服务端问题相同，清理必须遵守创建线程限制，且不能在原生回调仍在栈上时释放最后的代码引用。当前候选保留该限制，未在扩展回调中强制清理。

Windows 首轮还出现两项独立失败，原始结果与复跑分开保存在回执中。

- 上游 Sentinel 独立程序未观察到查询，原二进制复跑 12 次和整套重建通过。独立诊断保持单种子 40 毫秒与总计 60 毫秒的期限，32 次正常调度均发出查询。在第一步后额外等待 48 毫秒时，4 次均在查询前超时。该用例受调度延迟影响，首次失败原因仍未确定。
- 静态独立程序的拨号测试在第 92 行比较进程存活字节和分配数时失败，同一程序复跑 24 次及完整重建该用例均通过。首次异常仍待定位。

### 托管客户端的调用成本

下表给出同一安装包中手写 C / xlang 每次操作的中位耗时，单位为微秒。各用 11 对交替启动的新进程，测量首次调用和重复 128 次的均值。创建包含关闭和等待。两种提交都给槽 42 的 PING 设置零预算，检查在路由前超时。引擎、共享节点池、输入数组和可复用请求对象在计时前创建。其他编译和测试同时进行，线程调度会影响结果。

| 平台和链接 | 阶段 | 创建至关闭 | 异步提交和等待 | 同步提交和读取等待状态 | 读取状态 |
| --- | --- | --- | --- | --- | --- |
| Windows 静态 | 首次 | 97.6 / 132 | 97 / 121.6 | 242.4 / 189 | 0.5 / 6.1 |
| Windows 静态 | 重复 | 51.8445 / 97.0938 | 28.2352 / 34.2508 | 32.2367 / 35.3367 | 0.0648 / 0.5508 |
| Windows 动态 | 首次 | 176 / 430.3 | 118.3 / 100 | 2549.4 / 112.6 | 0.7 / 4.8 |
| Windows 动态 | 重复 | 115.8328 / 145.4969 | 30.9719 / 28.4047 | 61.9398 / 82.0867 | 0.0672 / 0.5688 |
| Linux 静态 | 首次 | 90.8 / 97.9 | 77.4 / 89.2 | 80.1 / 87.4 | 0.3 / 1.3 |
| Linux 静态 | 重复 | 76.1172 / 174.7961 | 41.9875 / 51.3297 | 46.5391 / 79.8063 | 0.0375 / 0.2945 |
| Linux 动态 | 首次 | 117.3 / 125 | 88.9 / 105.3 | 88.5 / 107.8 | 0.3 / 1.4 |
| Linux 动态 | 重复 | 191.8383 / 237.1352 | 118.0961 / 113.6945 | 58.8813 / 168.3219 | 0.0742 / 0.5008 |

每次异步、同步提交的分配中位数均为 5 / 6，读取状态为 0 / 0。创建至关闭时 C 侧为 10 次，xlang 在 Windows 首次为 16 至 21 次，重复时平均约 21 次。Linux 首次为 16 次，重复时平均约 16 至 17 次。进程级分配计数包括与关闭并发的工作线程授权，所有重分配中位数均为 0。

编译器为非空参数和种子数组各分配并填充临时描述符，借用原始字节，调用结束后释放。两侧都执行 XRT 的校验、预留和复制。语言侧还要持有引擎和节点池、分配客户端控制记录、维护原子引用和外部视图、检查请求状态、保存等待结果、转换路由字段并释放 Future。授权回调涉及节点池锁、递归检查和主机名转换。数据包含语言循环，不能据此推断网络吞吐量或零开销。

## xrpc 请求 ID 与待处理调用

[首批候选回执](../dev/release-materials/provenance/xrt-xrpc-id-pending-candidate-20261215.json)锁定两端独立构建和还原的包。XRT 本地 `8893b2f8`、远端 `d6c5d485` 与清单 `56bbc31e` 的 xrpc 目录树、两份单头、清单和许可一致。语言 SDK 使用 XRT 2.0.0。另用 `00a69348` 的 XRT 2.1.0 编译运行上游单头测试，二者分别记录。未写入发行树。

- [示例和使用说明](../lib/bindings/xrpc/README.md)从比较 JSON 数字、字符串和转义开始，再添加单条请求、按 ID 取回和批量区分重复项。匹配前由调用方验证响应资格。登记表和批量结果区限创建线程访问，结果按值返回。User 是借用的机器字标记，不保持语言对象存活。
- [源码审计](../tools/check_xrpc.py)编译检查全部 63 项 API、48 项记录及枚举、170 个字段、102 个枚举值、7 个别名、6 个宏、3 个回调及 3 个回调字段。当前映射 ID 和 Pending 的 13 项 API、6 个记录的 20 个字段和 15 个常量。完整实现引用的 39 个 XRT 符号均已登记，本批只用到其中 6 个。消息、响应、分派和双向通信等 50 项 API 仍待接入。
- [打包工具](../tools/stage_xrpc_native.py)按同一份上游头构建静态库和动态库。每端从 22 个文件的 ZIP 还原，6 项契约与 3 个示例在源码下运行 18 次，安装后运行 57 次，含 3 次错误绑定测试。另有 288 次独立程序复跑、12 种共享库组合的各两次调用及卸载核验。每端比对 55 份编译输入报告，核验程序、SDK、链接选择和依赖哈希。
- [原生测试](../tools/check_xrpc_host.py)让上游两组测试直接使用还原包，两种链接方式都跑 JIT 和独立 AOT。覆盖 Unicode、精确十进制、10 万步请求模型、槽位复用、内存不足与失败回滚。两端各通过 29 项映射测试与 19 项辅助测试，另行注入的返回类型、字段宽度、常量和回调限定符偏差均被编译器拒绝。

[性能对照](../tools/check_xrpc_bench.py)对同一安装库交替运行 11 对手写 C 和 xlang 进程。每格按「首次计时 → 热态」列出 C/xlang 中位数，单位为微秒每次，热态每批 512 次。首次计时前已创建初始表、准备缓冲区与结果区并算过键长。最后一列为两端、两种链接方式和两种温度下相同的每次 XRT 堆分配中位数。

| 操作 | Windows 静态 | Windows 动态 | Linux 静态 | Linux 动态 | 分配 C/xlang |
|---|---|---|---|---|---|
| 查询键长 | 0.8/1.9 → 0.308/0.383 | 1.5/2.6 → 0.3/0.362 | 0.5/0.6 → 0.156/0.188 | 0.8/0.9 → 0.319/0.353 | 0/0 |
| 写比较键 | 0.8/4.1 → 0.312/1.142 | 1.6/4.7 → 0.321/1.203 | 0.5/1.3 → 0.165/0.491 | 0.9/2.6 → 0.316/1.029 | 0/0 |
| 建表并关闭 | 2.4/20.8 → 2.402/7.514 | 3/21 → 2.316/7.28 | 4.1/10.5 → 2.692/4.64 | 4/13.2 → 2.689/7.898 | 1/3 |
| 单条匹配 | 1.6/11 → 0.554/1.232 | 3.8/14.5 → 0.588/1.273 | 1.1/2.5 → 0.337/0.707 | 2.2/3.6 → 0.544/1.019 | 0/0 |
| 三项批量匹配 | 2.3/20 → 1.073/5.47 | 3.9/24.1 → 1.091/6.036 | 1.5/6.1 → 0.625/2.611 | 3/9 → 1.042/4.86 | 0/1 |
| 数组取值后匹配 | 1.6/15.5 → 0.559/3.585 | 3.2/15.9 → 0.591/3.615 | 1/3.8 → 0.331/1.512 | 2.2/6.4 → 0.551/3.262 | 0/2 |

两侧都执行原生 ID 扫描和表操作。标量字符串借用数据与长度。xlang 还执行结果投影、状态判断、所有权和边界检查，建表时管理对象与外部资源。批量输入生成临时视图数组，三项结果逐条读取。数组取值与直接用字符串是分开的对照组。计时包括各自循环和校验，堆计数只反映 XRT，未证明零开销。

### xrpc 解码、响应快照和整批接收

[第二批回执](../dev/release-materials/provenance/xrt-xrpc-receive-candidate-20261215.json)沿用上游产品清单，复核时本地 `9c1a5424` 和远端 `d6c5d485` 均与清单的 xrpc 输入一致。新增 8 项 API，累计 21/63，覆盖 13 个结构的 63 个字段、58 个枚举值和 6 个宏。候选库需要 14 个 XRT 符号。编码、分派、方法表、异步调用和双向通信共 42 项待接入。

- [请求与通知](../lib/bindings/xrpc/examples/decode_requests.xl)演示解码，原生借用视图在输入有效时就地转成相对原文的字节范围。协议错误返回可判断的状态，解码器保留原始诊断。配置、容量和内存错误直接抛出。
- [响应快照](../lib/bindings/xrpc/examples/response_snapshot.xl)演示独立引用。上游完整验证并复制一次输入后可跨线程只读。解码器和登记表仍限创建线程。上游测试显式启用线程，并检查 4 个读线程各完成 2 万次访问。
- [整批接收](../lib/bindings/xrpc/examples/receive_reply.xl)演示无效项导致全批拒绝。移除请求后直接保存快照和统计，结果区已预分配。故障注入确认失败前请求不丢，成功后如果创建独立引用失败可单独重试。保留的快照不持有用户标记所代表的对象。
- 每端核对 28 个包文件和 121 份编译输入报告。14 项契约与 6 个示例在源码下运行 40 次，安装包运行 123 次，另复跑 640 次。28 种共享库组合分别执行两次后核对卸载。上游 5 组 C 测试同时覆盖独立 GCC 构建和实际静态、动态包的 JIT 与独立 AOT。66 项映射和 19 项通用测试通过，另有 8 项 C 和 5 项语言反例被拒绝。

[接收性能对照](../lib/bindings/xrpc/bench/receive.xl)沿用上表单位和样本数。两侧提前准备表、消息区和结果区。保留引用和读取文本在已有快照上计时。读取和接收在循环内释放前一份快照，循环后释放最后一份。C 直接比较借用的字节，xlang 读取结果时还会查询元数据、验证范围并取得独立字符串。保留引用时 xlang 还创建外部资源视图和语言对象。即使分配次数相同，描述符转换、资源检查和记录复制仍有耗时。

| 操作 | Windows 静态 | Windows 动态 | Linux 静态 | Linux 动态 | 分配 C/xlang |
|---|---|---|---|---|---|
| 解码并检查结果类型 | 14.2/20.5 → 1.01/2.329 | 13.1/20.4 → 1.045/2.396 | 3.9/5.8 → 0.429/1.115 | 8.1/10.8 → 1.278/2.592 | 0/0 |
| 读取并替换快照 | 15.8/21.5 → 2.283/2.216 | 17/22.6 → 1.888/2.248 | 5.7/5.5 → 0.727/0.931 | 12/13.3 → 2.321/2.751 | 1/1 |
| 保留引用、查询、释放 | 0.6/18.3 → 0.065/5.644 | 0.6/19.8 → 0.048/4.973 | 0.3/3.8 → 0.018/1.822 | 0.5/7.2 → 0.054/5.428 | 0/2 |
| 登记、接收并匹配 | 17.7/40.5 → 2.532/5.064 | 27.1/36.3 → 2.775/5.07 | 7.4/10.4 → 1.209/2.306 | 15.2/19.6 → 3.174/5.334 | 1/1 |
| 读取并比较结果原文 | 0.4/10.8 → 0.016/2.217 | 0.4/10.6 → 0.014/2.276 | 0.2/4.3 → 0.011/0.933 | 0.2/3.8 → 0.013/2.268 | 0/2 |
| 拒绝空数组并保留诊断 | 11.1/21.3 → 1.394/1.64 | 16.9/23.8 → 1.858/1.511 | 5.4/6.5 → 0.452/0.638 | 9.4/9.2 → 1.288/1.621 | 1/1 |

### xrpc 编码

[编码回执](../dev/release-materials/provenance/xrt-xrpc-encode-candidate-20261215.json)在相同上游版本下补齐 3 个编码入口，累计 24/63 项 API 和 15 个记录的 80 个字段。单条输入使用编译期字段映射，批量输入使用八个同序数组。两端还原包均含 32 个文件。原生实现引用 15 个 XRT 符号。工具将内部函数 `xrpcEncodeWriteMeasured` 在静态对象中设为局部符号，解包后逐字节核对并检查归档符号表。动态库导出 24 项公开接口和一个宿主绑定入口。

- [单条请求](../lib/bindings/xrpc/examples/encode_call.xl)区分普通方法名和原始 JSON。[批量请求与通知](../lib/bindings/xrpc/examples/encode_requests.xl)演示读取写入长度、再解码和检查通知。count 为 -1 时各列必须等长，非负值限制共同前缀的长度。
- 19 项契约和 8 个示例每端源码运行 54 次，安装包运行 165 次。另有每端 864 次复跑、38 个共享库调用与卸载组合、6 组上游原生测试、161 份编译输入报告。每端 84 项映射和 19 项通用测试通过，12 个 C 反例和 7 个语言反例均被拒绝。
- [编码对照](../lib/bindings/xrpc/bench/encode.xl)沿用上表单位和样本数。两侧提前准备输入、缓冲区和预期长度。写入时原生层独立验证，原始 JSON 按原文字节复制，普通文本在测量和写入时分别处理转义。C 复用栈上的描述符，xlang 单条调用只填充实际提供的字段，省略字段保持零值，避免默认空字符串分配。批量路径固定各列、检查范围、生成并释放临时数组。容量错误路径分别记录 C 读取并清除诊断与 xlang 抛出并捕获错误的成本。

| 操作 | Windows 静态 | Windows 动态 | Linux 静态 | Linux 动态 | 分配 C/xlang |
|---|---|---|---|---|---|
| 计算单条长度 | 2.2/4.7 → 1.442/1.727 | 2.6/4.7 → 1.349/1.663 | 1/1.2 → 0.475/0.554 | 2/2.6 → 1.41/1.171 | 0/0 |
| 写入单条请求 | 3.5/9.4 → 1.887/2.753 | 4.5/11.5 → 1.94/3.287 | 1.3/2.4 → 0.616/0.999 | 3.3/6.1 → 1.715/2.981 | 0/0 |
| 转义通知方法名 | 2/9.5 → 0.798/2.128 | 3.1/11.3 → 0.443/1.585 | 0.8/1.9 → 0.266/0.63 | 2.3/5 → 0.705/1.803 | 0/0 |
| 计算两条消息长度 | 3.1/21.9 → 1.951/9.507 | 2.7/16.6 → 1.212/6.193 | 1.5/5.5 → 0.639/2.643 | 2.1/11.8 → 1.46/7.616 | 0/1 |
| 写入两条消息 | 4.7/29.1 → 2.84/11.609 | 4.6/25.9 → 1.64/8.311 | 2/6.8 → 0.966/3.105 | 4.5/16.3 → 1.822/8.886 | 0/1 |
| 容量不足并检查错误码 | 6/22.3 → 3.393/7.288 | 4.2/22.3 → 2.298/4.329 | 4.3/8.5 → 0.743/2.441 | 8.1/12.9 → 2.65/4.871 | 1/2 |

### xrpc 同步分派

[分派回执](../dev/release-materials/provenance/xrt-xrpc-dispatch-candidate-20261215.json)复核本地 `9c1a5424` 和远端 `d6c5d485`，xrpc 的单头和源码树仍与清单一致。累计覆盖 29/63 项函数、17 个记录的 94 个字段、69 个上游常量和两种回调。原生实现引用 18 个 XRT 符号。两个安装包各有 37 个文件，均在独立目录还原。

- [单条调用](../lib/bindings/xrpc/examples/dispatch_reply.xl)展示请求、回复和输出三种借用对象。[批次示例](../lib/bindings/xrpc/examples/dispatch_batch.xl)演示通知和普通请求共存、回复数组组装和零输出。三个借用对象在对应回调结束后均失效。
- 原生处理函数的 false 表示方法不存在。直接用布尔回调会把抛出的异常也解释为未找到，导致错误地发送响应。现在用整数区分正常返回和回调失败。栈上适配函数遇到负值立即调用 `xrpcReplyAbort`，由受检调用交付原异常。测试覆盖处理前失败、已经发出一条后失败、接收端抛错、带零字节的诊断、重复回复、重入、跨线程访问和分配失败。
- 每端 25 项契约和 10 个示例共执行 70 次源码检查、213 次安装包运行，另有 1,120 次独立程序复跑、50 种共享库组合的两次调用与实际卸载、209 份编译输入报告。108 项映射和 19 项通用测试通过，16 个 C 反例和 11 个语言反例被拒绝。8 组上游测试通过两种链接方式的 JIT 与独立 AOT，并在 XRT 2.1.0 上独立编译运行。另在原版单头中运行错误槽故障用例，覆盖 56 种写入失败、2 次嵌套和 1 处引用上限。
- [分派对照](../lib/bindings/xrpc/bench/dispatch.xl)每种情形交替运行 11 对进程，按首次计时 → 512 次热态均值列出 C/xlang 的中位数，单位为微秒每次。预先准备输入、回调、解码区和输出缓冲区，最后一项单测申请释放。原生层验证输入并计算回复大小，实际编码时再次检查并写出。xlang 额外检查创建线程与重入，进入受检调用、保护闭包与代码、建立回调视图并使其失效。计时内没有请求文本提取，显式读取会复制。拒收时 C 读取并清除诊断，xlang 还要附加源码位置并捕获异常。单条回复热态耗时约为 C 的 3 倍。

| 操作 | Windows 静态 | Windows 动态 | Linux 静态 | Linux 动态 | 分配 C/xlang |
|---|---|---|---|---|---|
| 无处理函数 | 12.1/20.9 → 1.817/3.723 | 15.3/25.7 → 1.821/3.848 | 4.7/8.1 → 0.899/1.791 | 17.3/18.1 → 2.204/4.218 | 0/0 |
| 收到通知 | 8.9/19.2 → 0.8/3.673 | 10.2/22.4 → 0.851/3.914 | 2.2/5.5 → 0.533/1.596 | 14.3/16.3 → 1.083/4.247 | 0/0 |
| 处理并接收结果 | 11.2/22.4 → 1.546/4.769 | 15/27.5 → 1.558/4.991 | 4.3/7.3 → 0.65/2.08 | 17.1/23.4 → 1.942/6.005 | 0/0 |
| 处理并编码回复 | 15.9/33.5 → 2.308/6.602 | 15.9/30.2 → 2.069/7.228 | 4.5/8.6 → 1.069/2.585 | 23.1/30.5 → 3.215/8.744 | 0/0 |
| 两条请求 | 14.4/27.7 → 2.994/7.372 | 18.1/35.3 → 3.172/8.262 | 6.4/9.6 → 1.519/3.206 | 24.6/31.3 → 4.844/9.83 | 0/0 |
| 拒收并检查错误 | 17.6/36.9 → 3.002/9.753 | 18.6/42.2 → 2.785/9.803 | 8.6/13 → 1.778/3.921 | 26.1/35.4 → 4.27/12.847 | 1/2 |
| 分配和释放两个槽位 | 4.9/17.9 → 0.891/6.142 | 4.9/19.4 → 0.832/6.165 | 2.4/7 → 0.227/2.188 | 5.7/9.6 → 1.612/6.726 | 1/3 |

### xrpc 方法表实验

[实验补丁](../dev/extlibs/xrt-integration/xrpc-methods-20261215/package.patch)基于 `7ba0d2f38`。仅在独立副本使用 `git -c core.autocrlf=false apply`，已将生成的 28 个变更文件与实测输入逐字节比较。[实验回执](../dev/release-materials/provenance/xrt-xrpc-methods-experiment-20261215.json)分别记录基线、补丁、试验文件和实际构建。该版本没有并入候选，也未改变共享运行时。

- XRT 的不可变方法表复制名称，借用处理函数和上下文。原型用单独的 MethodBindings 逐项登记类型化闭包，由其追踪并释放引用。Methods 同时持有回调集合与原生只读索引。关闭索引后，其他引用和已进入的分派仍可用。只读索引不拥有闭包。当前 `THREAD_NEUTRAL_LEAF` 合同禁止直接用含有回调所有权的对象充当跨线程叶节点。
- [复现脚本](../dev/extlibs/xrt-integration/xrpc-methods-20261215/check.py)接收实验包的 `--xl` 和新目录 `--out`。两端静态和动态下直接构造回调数组均缺少 Sequence 实现，普通类中的回调字段传入注册函数时也无法确认调用签名。当前显式登记路径能运行，但 Methods 的两个字段要装箱，查找时生成的 C 仍有字段查询、解箱和视图检查。需要通用的、可以明确追踪引用的只读跨线程支持或等效方案。
- 实验覆盖 36/63 项函数、20 个记录的 107 个字段、77 个常量和 2 种回调。每端 33 项契约和 12 个示例运行 90 次源码、273 次安装包及 1,440 次复跑。66 个共享库组合均连续调用两次并卸载，覆盖回调环、并发查找、跨线程调用及回调内关闭。另有 9 组上游测试，方法表覆盖 1,112,064 个 Unicode 标量、哈希冲突和四线程查找。每端核对 267 份输入报告，132 项映射和 19 项辅助检查通过，20 个 C 反例和 15 个语言反例被拒绝。
- 每种场景交替执行 11 对 C/xlang 进程，表内按首次计时 → 512 次热态均值列出中位数，单位为微秒每次。上游建表分配一块内存，复制并排序名称。语言端临时固定名称数组、生成视图片段和描述符，超过八项额外分配描述符数组。登记还涉及闭包持有和所有权变更。两端分派都使用原生 `xrpcMethodsCall`，只检查结果种类。保留引用一项涵盖独立控制记录和普通类构造，14 次分配尚不能接受。

| 操作 | Windows 静态 | Windows 动态 | Linux 静态 | Linux 动态 | 分配 C/xlang |
|---|---|---|---|---|---|
| 查找命中 | 6.8/13.5 → 0.244/1.499 | 8.3/17.5 → 0.239/2.17 | 1.1/2.4 → 0.106/0.615 | 5.3/6.9 → 0.267/1.609 | 0/0 |
| 转义名称命中 | 9.8/14.9 → 0.383/1.65 | 13.4/21.9 → 0.475/2.304 | 1.4/2.9 → 0.121/0.682 | 6/7.7 → 0.566/2.118 | 0/0 |
| 未命中 | 6.8/16 → 0.243/1.786 | 11.4/20 → 0.357/2.064 | 1/2.4 → 0.104/0.608 | 5.5/6.8 → 0.343/1.877 | 0/0 |
| 分派一次调用 | 14.8/31 → 2.199/7.887 | 26.3/35.9 → 2.414/9.185 | 4.7/9.7 → 0.875/2.965 | 16/23.2 → 2.452/7.899 | 0/0 |
| 保留再释放引用 | 0.4/42.1 → 0.044/20.474 | 0.6/36.5 → 0.054/23.715 | 0.3/13.4 → 0.013/6.345 | 2.3/22.7 → 0.06/27.526 | 0/14 |
| 已注册的两项建表 | 1.7/46.4 → 1.011/27.755 | 1.5/45.3 → 1.063/26.213 | 0.6/13.6 → 0.233/7.61 | 2.9/26.9 → 0.931/28.555 | 1/16 |
| 注册两项并建表 | 1.5/67.7 → 0.841/43.336 | 1.4/53.9 → 0.856/41.798 | 0.5/23.5 → 0.204/12.995 | 3.8/44.7 → 0.853/40.511 | 1/23 |
| 拒绝重名 | 9.3/51.6 → 1.796/19.661 | 11.2/42.1 → 2.053/19.038 | 1.4/14.7 → 0.54/7.323 | 5.1/29 → 2.113/21.366 | 2/16 |

### xrpc 单次与批量调用

[调用回执](../dev/release-materials/provenance/xrt-xrpc-call-candidate-20261215.json)复核本地 `9c1a5424`、远端 `d6c5d485` 与清单。xrpc 实现头、声明头、清单、许可和源码树一致。累计 39/63 个函数、20 个记录的 107 个字段、91 个 XRPC 常量、两类分派回调和两个调用配置回调字段。另校验 11 个 XRT 等待和 Future 常量。原生实现使用 30 个宿主符号，静态库局部化 4 个内部函数。两端各恢复 43 个文件。方法表实验仍未并入。

- [读取结果](../lib/bindings/xrpc/examples/call_reply.xl)、[请求取消](../lib/bindings/xrpc/examples/call_cancel_demo.xl)和[重排批量响应](../lib/bindings/xrpc/examples/call_batch_demo.xl)分别展示生产者与观察者的生命周期、协作取消和通知占位。调用方负责发送和匹配 ID。创建失败归还观察位置，成功后观察者可以跨线程取消和等待。批量结果按创建时写入的类型标记读取，避免越过普通结果尾部。返回响应时另取引用，显式错误可以来自诊断对象或捕获的异常。
- 上游禁止 Wake 内联调用业务逻辑。配置中的 Wake、Drop 和 User 用一个可选的原生事件表示。成功创建才移交一个引用，取消时只置位，最后一个生产者引用退出才释放。这里没有可任意调用的语言回调或裸上下文指针。测试同时覆盖争用同一个观察位置、信号提前关闭、超时优先于取消、已经收到回复却要丢弃载荷、通知发送边界、乱序、重复、缺项、越界、分配失败后重试。关闭生产者不影响独立保留的结果。
- 每端 33 项契约和 13 份教学示例。源码运行 92 次，安装包运行 279 次，独立进程复跑 1,472 次，66 种共享库组合各调用两次再核对实际卸载。每端复核 271 份编译输入报告，137 个映射测试和 19 个通用测试通过，22 个 C 反例和 17 个语言反例被拒绝。9 组上游用例分别在静态、动态下运行 JIT 和独立 AOT。另用上游 XRT 2.1.0 独立 GCC 运行原版，包含可控时钟、结果配额、取消尾部并发、4,096 个分配失败前缀，以及单独的错误槽故障组。候选使用随 xlang 分发的 XRT 2.0.0。
- [性能用例](../lib/bindings/xrpc/bench/call.xl)与[手写 C](../lib/bindings/xrpc/bench/reference.c)每项交替启动 11 对进程。表中为首次操作 → 512 次热态均值的中位数，单位为微秒每次，顺序为 C/xlang。两边预先准备同一批响应、索引表、一个等待中的调用和一个已完成调用。使用无限期配置，不计启动、解码和可选事件。首次操作仍有预热过的运行时。各项均无重新分配。
- 轮询和查询经过额外的视图准入和错误检查。观察者还需读取原子指针，结果只复制元数据。保留响应额外建立一个受检视图。创建路径还需要观察位置、原子预留与发布、配置转换、两个独立控制对象的建立和回收。生成的 C 在批量提交时取得类型化数组的只读访问权，检查长度并借用连续存储，原生发布仍要检查并复制索引。拒绝完成时，两边都检查错误码，xlang 还会记录源码位置和捕获异常。可选事件另有创建、信号、引用计数和释放成本。

| 操作 | Windows 静态 | Windows 动态 | Linux 静态 | Linux 动态 | 分配 C/xlang |
|---|---|---|---|---|---|
| 轮询未完成调用 | 0.3/2.4 → 0.008/0.264 | 0.2/1.6 → 0.009/0.265 | 0.2/0.7 → 0.01/0.136 | 1.9/2.5 → 0.011/0.256 | 0/0 |
| 查询观察者状态 | 0.2/3.2 → 0.031/0.347 | 0.2/2.6 → 0.029/0.334 | 0.2/0.6 → 0.015/0.143 | 1.6/2.7 → 0.037/0.312 | 0/0 |
| 读取结果字段 | 0.3/4.2 → 0.076/0.42 | 0.4/3.9 → 0.078/0.425 | 0.3/0.9 → 0.033/0.155 | 2.2/2.4 → 0.142/0.366 | 0/0 |
| 保留并释放响应 | 0.5/12.9 → 0.136/4.733 | 0.4/12.9 → 0.122/4.552 | 0.3/3.5 → 0.043/1.768 | 2.3/8.5 → 0.196/5.174 | 0/2 |
| 创建后关闭未完成调用 | 4.7/29.9 → 3.37/13.462 | 4.2/29.7 → 3.214/13.11 | 2/9.6 → 1.631/4.743 | 7.5/20.5 → 4.202/13.294 | 4/9 |
| 创建并完成通知 | 4.1/30.6 → 3.33/14.047 | 4.3/32.5 → 3.229/14.524 | 1.8/8 → 1.202/7.196 | 6.8/17.7 → 3.484/13.781 | 4/9 |
| 创建并完成两项批次 | 4.5/38.4 → 3.438/16.054 | 4.7/37.3 → 3.372/15.115 | 2/10.4 → 1.063/5.673 | 11.6/24.5 → 5.512/15.67 | 4/9 |
| 创建、请求取消并轮询 | 5.6/34.5 → 4.039/14.836 | 5.5/31.9 → 3.946/14.441 | 2.5/8.3 → 1.59/5.376 | 7.6/24.5 → 4.93/18.233 | 4/9 |
| 拒绝缺少响应的成功结果 | 4.8/16.6 → 0.868/2.945 | 4.1/14.1 → 0.831/2.843 | 3/8 → 0.379/1.563 | 6.1/9.8 → 0.793/2.617 | 1/2 |

### xrpc 双向通信

[双向通信回执](../dev/release-materials/provenance/xrt-xrpc-duplex-candidate-20261215.json)复核本地 `9c1a5424`、远端 `d6c5d485` 与清单。上游 xrpc 源码树、实现头、声明头、清单和许可一致。新增 17 个函数，累计 56/63 个函数、23 个记录的 157 个字段、100 个 XRPC 常量、3 种回调类型和 3 个回调字段。另校验 11 个 XRT 常量。使用 38 个宿主符号，静态库局部化 15 个内部函数。剩余 7 个方法表接口沿用独立实验结论。每端从归档恢复 49 个扩展文件。

- [发送通知](../lib/bindings/xrpc/examples/duplex_notify.xl)、[双向交换](../lib/bindings/xrpc/examples/duplex_exchange.xl)和[跨线程唤醒](../lib/bindings/xrpc/examples/duplex_wake.xl)逐步引入报文提交、选择、接收、处理和关闭。端点保活语言回调，每次处理只借出一个限时任务。任务过期后可继续使用已独立取得的输入副本、元数据和令牌。出队成功转移一个输出引用，空队列保留最近一次选择令牌。接收非法 JSON 后仍可读取诊断。端点处理完整消息，传输和调度由调用方负责。
- 创建者负责推进和销毁。可选的发送入口在首次申请时创建，提交期间以原子计数阻止销毁，端点销毁后拒绝提交。显式关闭先提出请求，排空后用 `dispose()` 尝试销毁，未成功时允许重试。丢弃最后一个端点引用时自动推进遗留工作。测试包括回调异常、并发关闭、输出和结果超额、分配回滚、拒绝重入、取消、回收及模块卸载。动态最小消费者另验证只使用 ID 接口也能独立加载。
- 每端 45 项契约和 16 份教学示例，源码运行 122 次，安装包运行 369 次，独立进程复跑 1,952 次。90 个共享库组合各调用两次并核对实际卸载。每端核验 357 份编译输入报告。174 项映射测试和 19 项通用测试通过，28 个 C 反例和 23 个语言反例被拒绝。10 组上游 C 测试在静态和动态安装包各运行 JIT 和独立 AOT。另用上游 XRT 2.1.0 独立 GCC 运行，含可控时钟、配额、分配时并发提交与关闭，以及单独的错误槽故障组。候选使用 xlang 自带的 XRT 2.0.0。
- [性能用例](../lib/bindings/xrpc/bench/duplex.xl)和[手写 C](../lib/bindings/xrpc/bench/reference.c)每项交替启动 11 对进程。下表为首次操作 → 512 次热态均值的中位数，单位为微秒每次，顺序为 C/xlang。两端点、待比较的报文、处理器、发送入口和批次已就绪。发送入口的 C 对照直接使用允许并发的通知函数。计时含循环、原生互斥、引用和配额管理，不含网络、可选事件创建或处理器注册。各项均无重新分配。
- 语言侧检查生命周期和调用权限，读取报文时复制文本，保留和取出报文时建立独立视图。发送入口另有原子准入和退出。提交还需预留、发布和回收观察对象，批量提交要建立受检的数组描述。接收路径有回调准入与过期处理，回调仅取令牌并提交空回复。非法关闭记录诊断并捕获异常。创建路径含配置转换、所有者控制、关闭和销毁。未达到零桥接开销。

| 操作 | Windows 静态 | Windows 动态 | Linux 静态 | Linux 动态 | 分配 C/xlang |
|---|---|---|---|---|---|
| 空闲推进 | 0.3/1.5 → 0.096/0.33 | 0.3/1.8 → 0.099/0.352 | 0.2/0.4 → 0.047/0.176 | 0.4/0.7 → 0.128/0.356 | 0/0 |
| 读取统计 | 0.4/2.9 → 0.177/0.474 | 0.5/2.8 → 0.193/0.515 | 0.3/0.7 → 0.102/0.285 | 0.5/1 → 0.225/0.497 | 0/0 |
| 读出报文并比较 | 0.2/6.3 → 0.008/1.203 | 0.3/6.6 → 0.008/1.301 | 0.1/1.1 → 0.007/0.414 | 0.1/2.2 → 0.009/1.362 | 0/2 |
| 保留并释放报文 | 0.3/13.6 → 0.044/4.561 | 0.4/11.2 → 0.043/4.357 | 0.1/2.7 → 0.013/1.587 | 0.2/6.7 → 0.054/6.379 | 0/2 |
| 发送通知 | 7.7/37.8 → 7.154/19.454 | 7.8/37.3 → 6.522/18.672 | 3.4/8.9 → 2.584/6.666 | 11.5/25.8 → 7.812/20.561 | 6/11 |
| 用发送入口发送通知 | 7.6/33.9 → 6.443/18.983 | 7.7/32.4 → 6.68/19.395 | 5/12 → 2.546/6.503 | 11.7/25.8 → 7.219/20.903 | 6/11 |
| 发送两条通知 | 17.3/51.1 → 8.551/23.056 | 15.1/48.5 → 8.596/23.983 | 10.1/18.7 → 3.155/7.297 | 16/38.1 → 9.84/22.801 | 7/13 |
| 接收通知并结束任务 | 3.8/17.2 → 1.896/4.923 | 3.5/14.7 → 1.954/4.975 | 1.6/4.8 → 0.788/2.053 | 3.8/8.8 → 2.336/5.48 | 1/2 |
| 拒绝非法关闭原因 | 2.5/14.6 → 0.867/2.949 | 2/12.5 → 0.944/2.596 | 2.8/4.7 → 0.246/1.004 | 3.5/7.1 → 0.773/2.48 | 1/2 |
| 创建、关闭和销毁 | 8.3/29.3 → 4.955/11.173 | 8.4/34 → 4.864/11.517 | 2.3/6.7 → 2.34/4.709 | 6.7/14 → 6.091/12.236 | 5/8 |

## xrudp 报文、重放窗口与数据报队列

[双平台回执](../dev/release-materials/provenance/xrt-xrudp-wire-candidate-20261215.json)核对本地 `9c1a5424`、远端 `d6c5d485` 与清单。产品源码树、实现头、声明头、清单和两份许可证一致。根目录和产品目录的 LICENSE 字节相同，安装包保留两个来源和一份文件。完整头探针检查 220 个函数、65 个记录的 504 个字段、73 个枚举值、104 个宏、11 个别名、5 种回调和 6 个回调字段。完整对象另有 14 个内部函数和 72 个已登记的宿主依赖。当前只编入 `rudp_wire` 和 `rudp_datagram`，动态提供者导出 25 个上游函数和一个绑定入口，使用 3 个宿主符号。语言映射覆盖 58 个常量、13 个类型的 62 个字段。地址类型待后续传输模块接入。

- [6 份教学示例](../lib/bindings/xrudp/README.md)依次展示单包往返、完整验证后逐帧读取、重放预查与提交、队列发送确认、短读重试和快照过期。报文检查只判断结构。示例使用内存数据，真实应用须在提交序号、处理帧或输入队列前完成认证。
- 报文和帧输出范围，读取时自行保留原输入。重叠写入用同一块受检缓冲区。重放窗口和固定容量池限创建线程访问。按票据确认发送，纯查询只取元数据。要保留载荷时在借用期内复制，允许队列变更或释放后继续访问。测试覆盖固定参考报文、51 个短前缀、65 帧上限、1 至 1,025 位窗口移动、序号边界、替换票据、背压、丢弃、过期、按大小裁剪、失败回滚和别名失效。
- 每端从归档恢复 27 个文件。10 项契约与 6 份示例在源码模式执行 32 次，安装包执行 99 次，独立进程复跑 512 次。20 种共享库组合各调用两次再核对卸载。每端复核 93 份编译输入报告。67 项映射与打包测试和 19 项通用测试通过，12 个 C 反例与 12 个语言反例被拒绝。3 组原版 C 测试分别在两种链接方式下运行 JIT 和独立 AOT，涵盖 10 万步模型及加权调度。候选使用 XRT 2.0.0，独立 GCC 使用上游 2.1.0 做 6 组对照，包括计数和时钟上限、清理、单头及全量编译。
- [语言用例](../lib/bindings/xrudp/bench/wire.xl)与[手写 C](../lib/bindings/xrudp/bench/reference.c)每项交替启动 11 对进程。表中为首次操作 → 512 次热态均值的中位数，单位为微秒每次，顺序为 C/xlang。两侧提前准备一份 51 字节报文、两帧、一个窗口和两个单通道队列，各有一个收发位置，载荷上限 8 字节。计时含循环、结果检查、原生复制和计数，不含网络、认证或进程启动。各项均无重新分配。
- 语言侧每次调用要检查错误、视图生命周期或缓冲区访问，编解码转换连接标识和偏移。提交已初始化窗口无需分配，创建窗口时 C 使用栈记录，xlang 为原位初始化的记录与所有者额外分配 3 次。只取票据无需分配，使用独立载荷副本比 C 借用多 1 次分配。原生队列创建分配 1 次，语言对象另需 2 次分配。未达到零桥接开销。

| 操作 | Windows 静态 | Windows 动态 | Linux 静态 | Linux 动态 | 分配 C/xlang |
|---|---|---|---|---|---|
| 解码 51 字节包 | 0.5/3.2 → 0.016/0.154 | 0.4/1.7 → 0.016/0.155 | 0.2/0.7 → 0.019/0.143 | 1.8/2.4 → 0.02/0.177 | 0/0 |
| 编码到预留空间 | 0.4/5.2 → 0.008/0.835 | 0.4/4.9 → 0.008/0.804 | 0.2/1.2 → 0.01/0.386 | 2.2/4 → 0.01/0.89 | 0/0 |
| 验证两帧 | 0.5/5.2 → 0.02/0.103 | 0.5/3.2 → 0.02/0.106 | 0.3/0.6 → 0.022/0.087 | 2.2/2.6 → 0.024/0.114 | 0/0 |
| 提交新序号 | 0.3/5 → 0.013/0.273 | 0.3/4.5 → 0.013/0.255 | 0.2/0.7 → 0.018/0.149 | 2.1/2.7 → 0.018/0.253 | 0/0 |
| 初始化窗口并提交 | 0.2/15.8 → 0.014/5.571 | 0.2/16.5 → 0.015/5.884 | 0.2/4.3 → 0.028/2.022 | 2.1/10.1 → 0.029/6.394 | 0/3 |
| 查看发送信息 | 0.3/7.5 → 0.005/0.278 | 0.3/6.6 → 0.005/0.263 | 0.2/0.7 → 0.006/0.167 | 1.9/2.6 → 0.007/0.277 | 0/0 |
| 取出并比较待发载荷 | 0.3/9.8 → 0.008/1.637 | 0.3/10.1 → 0.009/1.668 | 0.2/1.8 → 0.01/0.647 | 1.7/4.4 → 0.011/1.773 | 0/1 |
| 写入、选择、确认 | 0.3/11.6 → 0.029/1.357 | 0.5/12.1 → 0.028/1.442 | 0.3/1.7 → 0.031/0.607 | 1.9/3.7 → 0.03/1.111 | 0/0 |
| 输入后读入缓冲区 | 0.8/13.8 → 0.028/1.381 | 0.5/14.9 → 0.029/1.791 | 0.4/2.1 → 0.032/0.601 | 2.3/4.8 → 0.038/1.443 | 0/0 |
| 拒绝队满写入 | 0.4/9.5 → 0.011/0.305 | 0.3/12.6 → 0.012/0.3 | 0.2/1 → 0.014/0.174 | 1.8/2.8 → 0.016/0.303 | 0/0 |
| 拒绝未知协议标识 | 0.3/11.4 → 0.006/0.097 | 0.4/13.5 → 0.006/0.104 | 0.2/0.8 → 0.007/0.086 | 1.8/2.6 → 0.009/0.113 | 0/0 |
| 创建和销毁队列 | 1.4/20.4 → 1.455/6.357 | 1.5/22.2 → 1.462/6.221 | 0.5/3.7 → 0.329/1.784 | 3/9.4 → 1.574/6.036 | 1/3 |

### xrudp 确认、丢包检测与拥塞控制

[发送恢复回执](../dev/release-materials/provenance/xrt-xrudp-recovery-candidate-20261215.json)核对本地 `c9cdf8e1`、远端 `d6c5d485` 与锁定版本。产品树、头文件、清单及许可证一致。新增 29 个函数，累计 54/220 个，80 个常量，23 个类型的 120 个字段。保留 3 个 XRT 依赖。[四个新示例](../lib/bindings/xrudp/README.md)从确认区间、往返时间估计、预查与提交到发送节奏逐步展开。

- `AckSet`、`Ack`、`Rtt` 和 `Congestion` 使用独立的原位记录。解析失败保留上次成功结果。`SentWindow` 管理固定容量的原生窗口。调用方持有 `SentEvents`，每次向剩余空间追加，空间不足保留已存事件和窗口状态。一次确认产生的确认与丢失事件要合并做一次反馈，处理完后清空。测试覆盖未来序号、发送缺口、探测预留、终止、回滚和跨线程访问，核对 New Reno 与 CUBIC 同组丢失后的窗口分别为 6000 和 8400 字节。
- 两端每端从归档恢复 34 个文件。19 项契约与 10 份示例在源码模式执行 58 次，安装包执行 177 次，独立进程复跑 928 次。38 种共享库组合各调用两次并验证卸载。核查 173 份编译输入报告，119 项映射与打包测试及 19 项通用测试通过。C 与 xlang 各拒绝 23 个反例。两种链接方式下以 JIT 和独立 AOT 跑 8 组原版 C 测试，另以 GCC 独立跑 12 组，包括 5 万步发送模型、2 万步拥塞控制模型、1000 轮 MTU 探测退役及迟到确认和分配故障。
- [xlang](../lib/bindings/xrudp/bench/recovery.xl) 与[手写 C](../lib/bindings/xrudp/bench/reference.c)交替启动 11 对进程。表中为首次操作 → 512 次热态均值的中位数，单位为微秒每次，顺序为 C/xlang。预备 28 字节确认帧、确认历史、解码记录、计时器、CUBIC、两个容量为二的窗口和事件区。完整流程含建立区间、编码、解码、发送登记和确认。计时含循环、结果检查、复制和计数，不含网络或进程启动。
- 11 项复用操作两侧均无分配，全部场景均无重新分配。xlang 检查调用、视图及缓冲区，转换整数，复制区间或单个事件，校验剩余容量并维护事件数。C 可直接使用记录、数组和栈上事件。创建窗口时 xlang 额外分配 2 次，初始化四个状态对象额外分配 12 次。完整确认流程热态仍有明显耗时差距。

| 操作 | Windows 静态 | Windows 动态 | Linux 静态 | Linux 动态 | 分配 C/xlang |
|---|---|---|---|---|---|
| 写入确认 | 0.3/3.6 → 0.021/0.99 | 0.3/4 → 0.02/1.012 | 0.3/1.3 → 0.052/0.408 | 2.3/2 → 0.044/1.127 | 0/0 |
| 解码确认 | 0.3/4.9 → 0.028/1.009 | 0.3/5.3 → 0.037/0.996 | 0.3/1.4 → 0.065/0.363 | 2.2/2.1 → 0.06/1.119 | 0/0 |
| 读取区间 | 0.2/4.6 → 0.002/0.687 | 0.2/4.9 → 0.002/0.703 | 0.2/1.2 → 0.003/0.368 | 2.2/1.6 → 0.003/0.704 | 0/0 |
| 采样 | 0.3/5.8 → 0.005/0.672 | 0.2/5.3 → 0.005/0.674 | 0.2/1.2 → 0.008/0.379 | 2.2/1.6 → 0.007/0.654 | 0/0 |
| 探测超时 | 0.2/8.1 → 0.005/0.686 | 0.2/6.5 → 0.006/0.7 | 0.2/1.2 → 0.009/0.369 | 2.2/1.5 → 0.006/0.693 | 0/0 |
| 发送准入 | 0.2/7.6 → 0.008/0.278 | 0.3/6.6 → 0.009/0.279 | 0.2/0.9 → 0.01/0.156 | 2.1/0.9 → 0.011/0.265 | 0/0 |
| 预查确认 | 0.6/9.6 → 0.015/0.479 | 0.4/8.7 → 0.015/0.515 | 0.3/1.5 → 0.025/0.296 | 2.2/1.4 → 0.02/0.474 | 0/0 |
| 事件区不足 | 0.5/11.3 → 0.018/0.664 | 0.4/9.3 → 0.018/0.658 | 0.4/1.6 → 0.023/0.434 | 2.6/2 → 0.023/0.646 | 0/0 |
| 完整确认流程 | 0.8/28 → 0.098/4.552 | 0.8/23.4 → 0.1/4.681 | 0.9/5.5 → 0.272/2.642 | 3.1/9.8 → 0.214/5.818 | 0/0 |
| 发送并退役 | 0.6/15.4 → 0.016/0.568 | 0.5/14.2 → 0.019/0.647 | 0.3/2.1 → 0.016/0.316 | 2.4/1.8 → 0.034/0.547 | 0/0 |
| 发送、退役和 CUBIC 反馈 | 0.7/22 → 0.038/1.809 | 0.8/18.9 → 0.049/1.885 | 0.5/3.4 → 0.098/0.979 | 2.8/4.3 → 0.096/1.829 | 0/0 |
| 创建和销毁发送窗口 | 3.1/27.5 → 2.596/7.787 | 3.3/28.9 → 2.664/7.848 | 3.1/15.2 → 1.09/3.612 | 7.5/14.2 → 2.818/9.267 | 1/3 |
| 初始化四个状态对象 | 0.6/58.1 → 0.053/21.962 | 0.5/49.8 → 0.054/23.449 | 0.4/23.9 → 0.084/9.058 | 2.6/34.8 → 0.098/27.008 | 0/12 |

### xrudp 字节流与消息

[有序流回执](../dev/release-materials/provenance/xrt-xrudp-stream-candidate-20261215.json)核对本地 `c9cdf8e1`、远端 `d6c5d485` 与锁定版本，产品树、头文件、清单和许可证一致。新增 38 个函数，累计 92/220 个，86 个常量，31 个类型的 173 个字段。两种原生提供者依赖相同的 3 个 XRT 符号。`xrudp__transmit_copy` 和 `xrudp__transmit_describe` 仅用于库内，逐一核验归档局部符号与动态导出。

- [第 11 至 14 课](../lib/bindings/xrudp/README.md)展示接收缺口、发送额度、多流原子提交与消息尾部。`Receive`、`Transmit` 和 `Message` 拥有固定容量存储，限创建线程操作。按终点和偏移计费，连接额度与新收字节分开统计。同流重复出现、跨帧重叠、额度不足、已关闭别名和分配失败都检查了提交前后的状态。发送保留部分写入量，分别报告确认字节和可回收空间。消息长度超限仍报告已消费前缀，输出不足保留可重试的完整消息。
- 每端从归档恢复 41 个文件。29 项契约与 14 份示例在源码模式执行 86 次，安装包执行 261 次，独立进程复跑 1376 次。58 种共享库组合各调用两次后验证卸载，核查 257 份编译输入。182 项映射与打包测试及 19 项通用测试通过，C 和 xlang 各拒绝 35 个反例。两种链接方式下以 JIT 和独立 AOT 跑 12 组原版 C 测试，GCC 独立跑 19 组。包括接收重组和发送历史各 10 万步模型、8192 步停止接收统计以及分配失败和数据清理检查。
- [xlang](../lib/bindings/xrudp/bench/stream.xl) 与[手写 C](../lib/bindings/xrudp/bench/reference.c)每项交替启动 11 对进程。表中为首次操作 → 512 次热态均值的中位数，单位为微秒每次，顺序为 C/xlang。预备 256 字节收发环、4 字节消息上限、8 字节输出、4 字节载荷和 64 帧单字节数据。发送并确认包含取帧、登记和确认。计时含循环、检查、复制和计数，排除网络及进程启动。
- 9 项复用操作无分配，全部场景无重新分配。语言检查访问权限、错误与缓冲区，转换计数和帧记录。批量调用按列生成原生帧，逐个保活接收对象，直接借用载荷。每次分配一个帧数组和一组对象访问记录，C 复用栈上描述符。2 帧和 64 帧都多分配两次，时间成本随帧数增加。创建和关闭三个对象比 C 多分配 6 次。测试结果不支持零桥接开销。

| 操作 | Windows 静态 | Windows 动态 | Linux 静态 | Linux 动态 | 分配 C/xlang |
|---|---|---|---|---|---|
| 预查单帧 | 0.3/4.7 → 0.012/0.305 | 0.9/4 → 0.012/0.307 | 0.2/0.8 → 0.012/0.129 | 1.9/1.2 → 0.012/0.234 | 0/0 |
| 接收、读取和重置 | 1.2/10.9 → 0.436/2.041 | 2.4/11.2 → 0.437/1.945 | 0.5/2.3 → 0.109/0.707 | 3.2/4.9 → 0.441/1.782 | 0/0 |
| 预查两帧 | 0.7/13.4 → 0.03/4.216 | 1.4/12.8 → 0.03/4.114 | 1.8/3.2 → 0.029/1.244 | 3.1/6.8 → 0.031/3.86 | 0/2 |
| 预查 64 帧 | 3.2/58.3 → 2.192/48.314 | 3.7/60.6 → 2.198/46.174 | 2.7/22.9 → 2.188/17.639 | 6.4/49.3 → 2.349/45.334 | 0/2 |
| 批量接收两帧、读取和重置 | 1.5/21.3 → 0.463/6.244 | 3.1/19.5 → 0.462/6.055 | 0.9/6.5 → 0.137/2.07 | 5/10.9 → 0.479/5.377 | 0/2 |
| 拒绝超额批次 | 0.8/18.3 → 0.03/5.284 | 1.3/16 → 0.031/4.259 | 1.7/4.7 → 0.031/1.256 | 3/8.7 → 0.039/4.722 | 0/2 |
| 排队、取消和重置 | 1.6/15.2 → 0.884/1.824 | 2.8/13.1 → 0.866/1.71 | 0.6/1.9 → 0.191/0.591 | 3.8/4.3 → 0.876/2 | 0/0 |
| 查看待发字节 | 0.4/10.6 → 0.016/0.976 | 1.2/9.5 → 0.016/1.015 | 0.3/1.5 → 0.017/0.342 | 2.3/2.4 → 0.021/0.935 | 0/0 |
| 发送字节并确认 | 0.8/21.8 → 0.06/2.854 | 2.4/21 → 0.06/3.026 | 0.5/3.6 → 0.059/1.134 | 2.9/6.9 → 0.06/2.54 | 0/0 |
| 发送消息并确认 | 1/21.6 → 0.068/2.856 | 2.2/21.8 → 0.069/2.923 | 0.6/3.7 → 0.067/1.181 | 3.6/8.4 → 0.131/4.054 | 0/0 |
| 接收并读取消息 | 0.6/17.4 → 0.028/1.332 | 1.2/15.8 → 0.022/1.299 | 0.3/2.1 → 0.018/0.491 | 3.3/5.1 → 0.041/1.755 | 0/0 |
| 消息输出空间不足 | 0.4/10.2 → 0.006/0.345 | 1/12.6 → 0.007/0.338 | 0.2/1.1 → 0.007/0.177 | 2.2/1.7 → 0.009/0.263 | 0/0 |
| 超长消息与恢复 | 0.6/14.7 → 0.013/0.607 | 1.3/14.2 → 0.016/0.57 | 0.3/1.5 → 0.013/0.246 | 2/1.8 → 0.015/0.439 | 0/0 |
| 创建和关闭三种对象 | 3.6/38.1 → 3.286/18.205 | 4.3/40.4 → 3.236/19.143 | 1/11.7 → 0.845/5.457 | 5.4/18.4 → 3.617/17.485 | 3/9 |

### xrudp 地址与 STUN

[地址回执](../dev/release-materials/provenance/xrt-xrudp-address-candidate-20261215.json)复核本地 `c9cdf8e1`、远端 `d6c5d485` 与锁定版本，产品树、头文件、清单和许可证一致。新增 17 个函数，累计 109/220 个，101 个常量，38 个类型的 223 个字段。原生提供者增加 `xrtCrc32` 与 `xrtSecureRandom`，合计 5 个宿主符号。动态提供者包含一个独立绑定入口，两种提供者继续隐藏两个内部发送函数。

- [第 15 至 18 课](../lib/bindings/xrudp/README.md)在内存中模拟 STUN 请求、重试与等待、服务端响应及双目标轮流调度。固定数组直接表示地址、事务号、未知属性和候选状态。`Discovery` 与 `Punch` 由创建线程持有，原位记录释放前清零。验证两种地址族的独立向量、短输入、短输出、指纹和完整性属性、来源与事务不符、截止时间、取消、失效别名和分配回滚。未进行外部网络收发。
- 每端从归档恢复 48 个文件。39 项契约与 18 份示例在源码模式执行 114 次，安装包执行 345 次，独立进程复跑 1824 次。78 种共享库组合各调用两次后验证卸载，核查 339 份编译输入报告。226 项映射与打包测试及 19 项通用测试通过，C 和 xlang 各拒绝 47 个反例。两种链接方式下以 JIT 和独立 AOT 跑 15 组原版 C 测试，GCC 独立跑 22 组，包括 4 万次 STUN 报文变化和 512 种候选调度。
- [xlang](../lib/bindings/xrudp/bench/address.xl) 与[手写 C](../lib/bindings/xrudp/bench/reference.c)每项交替启动 11 对进程。表中为首次操作 → 512 次热态均值的中位数，单位为微秒每次，顺序为 C/xlang。预备两个本机地址、12 字节事务号、两个属性编号、40 字节响应与 44 字节输出。计时含循环、结果检查、复制、校验和及计数，初始化含原生随机数生成。两侧关闭新建对象时均清零。排除网络和进程启动。
- 11 项复用操作无分配，全部场景无重新分配。语言仍需检查调用、保活缓冲区、传递固定数组与返回快照。错误响应直接借用标量数组，双目标初始化要把两条地址记录投影到临时数组，C 可复用栈上数组。与 C 栈上状态相比，创建并关闭查询和双目标调度分别多分配 3 次与 4 次。耗时和分配均有差距。

| 操作 | Windows 静态 | Windows 动态 | Linux 静态 | Linux 动态 | 分配 C/xlang |
|---|---|---|---|---|---|
| 请求 | 0.6/3.7 → 0.101/1.199 | 0.5/3.1 → 0.096/0.853 | 0.2/0.8 → 0.079/0.384 | 1.9/2.1 → 0.093/1.21 | 0/0 |
| 单向通知 | 0.6/4 → 0.102/0.952 | 0.6/4.5 → 0.094/0.944 | 0.3/1 → 0.071/0.508 | 1.9/2 → 0.101/1.048 | 0/0 |
| IPv4 响应 | 0.6/5 → 0.166/0.952 | 0.5/5 → 0.143/0.866 | 0.3/1 → 0.131/0.511 | 2.2/2.5 → 0.161/1.143 | 0/0 |
| 带两个属性的错误响应 | 0.5/10.4 → 0.152/1.934 | 0.5/9 → 0.155/1.779 | 0.4/2.1 → 0.151/0.823 | 1.9/3.9 → 0.157/2.388 | 0/0 |
| 解析映射地址 | 0.7/9.2 → 0.144/0.926 | 1.6/8 → 0.143/0.93 | 0.4/1.7 → 0.137/0.647 | 2.2/3.2 → 0.164/1.17 | 0/0 |
| 短报文 | 0.6/7.4 → 0.008/0.803 | 1.1/7.6 → 0.005/0.744 | 0.2/1.3 → 0.011/0.462 | 1.8/2.3 → 0.01/1.009 | 0/0 |
| 再次取得请求 | 0.6/12.1 → 0.01/1.19 | 0.4/12 → 0.007/0.969 | 0.2/2.1 → 0.015/0.596 | 1.7/3.5 → 0.014/1.351 | 0/0 |
| 查询等待时间 | 0.3/8.7 → 0.006/0.952 | 0.3/9.4 → 0.006/0.988 | 0.2/1.5 → 0.012/0.576 | 1.7/2.6 → 0.012/1.397 | 0/0 |
| 读取查询状态 | 0.7/14.7 → 0.005/0.307 | 0.4/15.1 → 0.006/0.298 | 0.3/1.8 → 0.011/0.278 | 1.7/2.3 → 0.011/0.401 | 0/0 |
| 再次取得待发通知 | 0.8/19.1 → 0.097/1.398 | 1.4/15.9 → 0.097/1.239 | 0.3/2.1 → 0.091/0.521 | 2.3/5.1 → 0.111/1.197 | 0/0 |
| 读取候选地址快照 | 0.4/13.6 → 0.01/0.385 | 1.4/15.2 → 0.01/0.354 | 0.3/2 → 0.022/0.314 | 1.9/2.7 → 0.025/0.505 | 0/0 |
| 重新初始化两个目标 | 2.2/25.5 → 1.413/3.863 | 1.8/21.3 → 1.346/3.383 | 1.2/4 → 0.865/1.527 | 3.3/7.5 → 1.521/4.624 | 0/1 |
| 创建和关闭查询 | 1.5/32.4 → 0.622/6.074 | 1.1/27.7 → 0.557/5.892 | 0.6/5.7 → 0.295/3.077 | 2.5/10.5 → 0.579/7.188 | 0/3 |
| 创建和关闭双目标调度 | 3.1/33.1 → 2.635/10.09 | 3.1/31.4 → 2.5/11.232 | 1.7/8.1 → 1.193/3.619 | 4.8/18.6 → 2.715/14.945 | 0/4 |

### xrudp 报文保护与地址校验

[报文保护回执](../dev/release-materials/provenance/xrt-xrudp-cipher-candidate-20261215.json)复核了本地 `c9cdf8e1`、远端 `d6c5d485` 和锁定版本的产品树、清单、头文件和许可证。新增 11 个函数，累计 120/220 个，105 个常量，39 个类型的 230 个字段。候选包依赖 11 个宿主符号，另核对 HMAC 和嵌套摘要状态的布局。

- [第 19 至 21 课](../lib/bindings/xrudp/README.md)依次展示报文预读与接收、密钥轮换、地址校验值的时效。构造时只借用密钥缓冲区，原生对象复制后独立持有，销毁时清零。原地操作只传入一个可写缓冲区，先校验偏移和长度。测试覆盖短输入和输出、重叠、重复、乱序、轮换确认、失效别名、跨线程访问和分配失败。
- 每端从归档恢复 54 个文件。48 项契约与 21 份示例在源码模式执行 138 次，安装包执行 417 次，独立进程复跑 2208 次。96 种共享库组合各调用两次后验证卸载，核查 407 份编译输入报告。264 项映射与打包测试及 19 项通用测试通过，C 和 xlang 各拒绝 59 个反例。两种链接方式下以 JIT 和独立 AOT 跑 16 组原版 C 测试，GCC 独立跑 25 组。需要更换进程分配器的校验值和密钥内存测试仅在独立进程执行。
- [xlang](../lib/bindings/xrudp/bench/cipher.xl) 与[手写 C](../lib/bindings/xrudp/bench/reference.c)每项交替启动 11 对进程。表中为首次操作 → 512 次热态均值的中位数，单位为微秒每次，顺序为 C/xlang。预备双向测试密钥、标识、4 字节 PING、68 字节报文、4 字节输出与 40 字节地址校验值。计时包含循环、状态及长度检查、原生计算与复制、接收窗口和内存计数。排除进程启动和网络。
- 11 项复用操作均未分配，所有场景均未重新分配。创建 Cipher 比手写 C 多分配两次。语言侧还需检查所有权、保活缓冲区、传递固定数组和快照、检查密钥长度与重叠范围。短输出等提前返回路径的时间差仍然明显。

| 操作 | Windows 静态 | Windows 动态 | Linux 静态 | Linux 动态 | 分配 C/xlang |
|---|---|---|---|---|---|
| 状态 | 0.2/3.7 → 0.012/0.305 | 1.2/5.1 → 0.012/0.279 | 0.2/0.9 → 0.015/0.162 | 1.6/2.5 → 0.015/0.271 | 0/0 |
| 封包 | 9.7/15.6 → 5.552/6.966 | 13.5/19.6 → 5.839/6.944 | 2/4.1 → 1.047/1.628 | 12.2/13.9 → 5.439/7.224 | 0/0 |
| 预读 | 10.1/15.9 → 6.066/8.219 | 10.9/18.3 → 6.368/8.155 | 1.6/3.3 → 1.143/2 | 8.7/11.1 → 5.788/7.377 | 0/0 |
| 封包与接收 | 18.5/27 → 11.913/15.779 | 24/34.6 → 12.067/14.658 | 3.6/6.4 → 2.131/3.067 | 17.3/22.2 → 10.613/13.786 | 0/0 |
| 封包与原地接收 | 18.7/28.5 → 11.306/14.307 | 25.1/39 → 11.697/14.653 | 3.7/6.2 → 1.97/3.221 | 18.8/23.1 → 10.705/13.573 | 0/0 |
| 重复包 | 6/14.4 → 5.609/7.526 | 6.3/16 → 5.888/7.675 | 1.3/2.6 → 0.895/1.51 | 6.9/8.6 → 5.21/7.216 | 0/0 |
| 输出过短 | 0.6/10.8 → 0.026/1.036 | 2.7/15.5 → 0.026/1.019 | 1.9/1.9 → 0.047/0.474 | 3.9/6 → 0.05/1.166 | 0/0 |
| 生成地址校验值 | 11.9/21.1 → 8.715/10.364 | 15.6/25.1 → 8.982/10.239 | 2.9/4.2 → 1.787/1.991 | 17.1/17.3 → 8.804/10.197 | 0/0 |
| 验证当前密钥 | 18/27.6 → 17.605/19.079 | 17.9/33.9 → 17.356/19.411 | 3.4/5.4 → 3.158/3.612 | 22.5/21.2 → 17.476/18.705 | 0/0 |
| 验证上轮密钥 | 18.1/30.6 → 17.767/19.961 | 17.8/30.4 → 17.548/19.521 | 3.4/4.8 → 3.267/3.685 | 18.2/22.5 → 17.648/20.104 | 0/0 |
| 校验值过期 | 18.2/29.6 → 17.525/19.053 | 17.8/30 → 17.394/18.824 | 4.5/5.7 → 3.593/3.706 | 22.7/26.2 → 18.496/19.7 | 0/0 |
| 创建与销毁 | 1.4/24.8 → 1.124/7.355 | 1.3/28 → 1.099/7.379 | 0.6/5.1 → 0.357/2.529 | 2.4/12.1 → 1.17/7.969 | 1/3 |
| 创建、更新并销毁 | 8.4/32 → 5.355/12.448 | 12.4/39.4 → 5.84/12.292 | 2.8/7.6 → 1.345/3.024 | 11.3/18.9 → 5.507/11.869 | 1/3 |

### xrudp Noise IK 协商

[Noise 回执](../dev/release-materials/provenance/xrt-xrudp-noise-candidate-20261215.json)复核本地 `c9cdf8e1`、远端 `d6c5d485` 与锁定版本的产品树、清单、头文件和许可证。新增 8 个函数和 1 个授权回调，累计 128/220 个函数、109 个常量，42 个类型的 244 个字段。候选包使用 17 个宿主符号。静态和动态提供者都隐藏了两个内部发送函数和用于确定性测试的 Noise 构造函数。

- [第 22 至 24 课](../lib/bindings/xrudp/README.md)分步演示缓存首包、授权和检查协议参数。固定公钥路径直接持有原生对象，授权路径另行持有并追踪闭包。回调只借用当次已验证的公钥，显式调用 `copy` 才复制。拒绝或抛错均保留原状态，回调内重入和关闭同一对象均受阻。逐次分配失败验证密钥只成功移交给一个独立的 Cipher。另验证持有未完成协商和循环引用的模块能卸载。
- 每端从归档恢复 60 个文件。55 项契约和 24 份示例在源码模式执行 158 次，安装包执行 477 次，独立进程复跑 2528 次。110 种共享库组合各调用两次后验证卸载，核查 461 份编译输入报告。317 项映射与打包测试及 19 项通用测试通过，C 和 xlang 各拒绝 71 个反例。两种链接方式下以 JIT 和独立 AOT 跑 16 组原版 C 测试，GCC 独立跑 26 组。原版 Noise 向量需要内部构造函数，仅在独立对照中运行。
- [xlang](../lib/bindings/xrudp/bench/noise.xl) 与[手写 C](../lib/bindings/xrudp/bench/reference.c)每项交替启动 11 对进程。表中为首次操作 → 32 次热态均值的中位数，单位为微秒每次，顺序为 C/xlang。双方使用同样的测试输入、45 字节上下文、99 和 50 字节报文以及 3 字节参数输出。计时包含循环、状态检查、内存计数、操作中的随机数生成、加密、原生复制和清零。预先准备测试密钥、缓冲区和函数值。注册含保活和销毁，接受首包包含注册，拒绝首包复用已注册对象。
- 固定公钥构造比 C 多分配 2 次，授权构造多 5 次，完整协商多 4 次，协商并移交双方 Cipher 多 8 次。所有场景均无重新分配。相同的短输出调用在循环内写出字节串字面量另有 1 次分配。语言还要保活缓冲区、检查长度、传递快照、维护回调有效期、检查重入和管理所有权。耗时受并行构建与原生计算波动影响，未证实零开销。

| 操作 | Windows 静态 | Windows 动态 | Linux 静态 | Linux 动态 | 分配 C/xlang |
|---|---|---|---|---|---|
| 状态快照 | 0.4/7.8 → 0.025/0.531 | 0.5/9.6 → 0.025/0.528 | 0.2/1 → 0.013/0.147 | 3.4/2.1 → 0.022/0.431 | 0/0 |
| 短输出，复用输入 | 0.4/16.7 → 0.025/1.75 | 4.8/22.2 → 0.028/1.969 | 0.2/2.4 → 0.012/0.378 | 3.2/4.4 → 0.016/1.381 | 0/0 |
| 截断首包 | 0.6/18.1 → 0.022/1.75 | 0.7/19.9 → 0.031/1.719 | 0.2/2 → 0.009/0.575 | 3.1/4.4 → 0.019/0.909 | 0/0 |
| 读取参数 | 0.5/19.1 → 0.031/1.887 | 0.7/15.5 → 0.037/1.794 | 0.2/1.9 → 0.016/0.597 | 9.1/12.5 → 0.028/1.606 | 0/0 |
| 推导公钥 | 2131/2204.8 → 2257.747/2337.866 | 2137.1/2061.1 → 2265.313/2304.716 | 237.4/213.8 → 310.519/246.059 | 2003.8/1913.1 → 1912.469/1882.575 | 0/0 |
| 固定公钥创建与销毁 | 4014.8/4315.4 → 4688.962/4550.462 | 4352.9/4484.7 → 4492.587/4606.247 | 432.9/705.9 → 529.791/648.534 | 3940.8/3623.2 → 3939.609/3759.669 | 1/3 |
| 注册回调与销毁 | 4112.3/4244.2 → 4324.144/4511.444 | 4231.4/4661 → 4349.141/4497.466 | 691.5/715.1 → 606.862/627.241 | 3617.5/2915.9 → 3386.775/3273.341 | 1/6 |
| 拒绝首包 | 4206.9/4247.3 → 4289.031/4370.059 | 4236.7/4403.7 → 4397.444/4336.106 | 706.7/725.6 → 685.228/655.719 | 2824.7/2899.3 → 3039.278/3259.728 | 0/0 |
| 双方协商 | 27072.3/24576.7 → 25689.131/25249.597 | 24084.3/24366.7 → 24259.534/23487.059 | 4018.8/3566.3 → 3762.7/3799.478 | 18351.9/18628.2 → 19619.409/20494.344 | 2/6 |
| 协商并移交双方 Cipher | 24967.8/26351.8 → 25262.397/24754.287 | 26647.8/25805.5 → 24756.119/24887.628 | 4299.4/4357.3 → 3780.309/3719.338 | 22156/20161.401 → 20694.919/20707.175 | 4/12 |
| 注册并接受首包 | 8602.7/8768.1 → 8262.756/8344.422 | 8011.2/7853.7 → 7295.506/7341.959 | 1137.2/1130 → 1328.359/1090.991 | 6028.9/6082.7 → 6811.213/6720.156 | 1/6 |
| 短输出，循环内写字节串 | 0.4/21.3 → 0.022/3.131 | 3.2/16.8 → 0.019/1.831 | 0.2/3.7 → 0.012/0.944 | 3.7/8.1 → 0.019/2.672 | 0/1 |

### xrudp 参数与握手驱动

[握手回执](../dev/release-materials/provenance/xrt-xrudp-handshake-candidate-20261215.json)核对本地 `8311bda1`、远端 `d6c5d485` 和锁定版本。产品树、单头、清单和许可证相同。新增 12 个函数，累计 140/220 个函数、119 个常量、46 个记录的 272 个字段及 1 个回调。宿主依赖增至 18 个，含 `xrtSha256`。两端恢复包使用 XRT 2.0.0 SDK，独立 C 对照用 `c9cdf8e1` 的 XRT 2.1.0。

- [第 25 至 27 课](../lib/bindings/xrudp/README.md)演示传输参数、重试时间和完整握手。先预留带可选授权回调的握手槽，再处理输入。固定公钥和回调可单独或同时使用。空指针与空缓冲区分开验证。地址挑战与不匹配来源的拒绝路径在预留后均未分配。逐次分配失败后验证已认证进度、截止时间与唯一密钥移交。业务包号从 2 开始，响应方移交后仍可重发缓存的确认。
- 每端从归档恢复 66 个文件。63 项契约和 27 份示例在源码模式执行 180 次，安装包执行 543 次，独立进程复跑 2880 次。126 种共享库组合各调用两次后验证卸载，核查 525 份编译输入报告。共享测试入口只转换主函数末尾的成功返回，保留线程和辅助函数的返回类型。372 项映射与打包测试及 21 项通用测试通过，C 和 xlang 各拒绝 89 个反例。两种链接方式下以 JIT 和独立 AOT 跑 18 组上游 C 测试，GCC 独立跑 28 组。
- [xlang](../lib/bindings/xrudp/bench/handshake.xl) 与[手写 C](../lib/bindings/xrudp/bench/reference.c)每项交替启动 11 对进程。表中为首次操作 → 32 次热态均值的中位数，单位为微秒每次，顺序为 C/xlang。双方使用相同的地址、模拟时间、合成测试密钥和 144、136、312、128、76、104 字节报文。预先准备密钥、缓冲区和函数值，构造类场景计入预留槽和关闭，完整交换包含原生随机数、加密、复制和清零。
- 启动及固定公钥接收分别比 C 多分配 3 次，授权接收多 5 次，完整握手多 6 次，连同两端移交多 10 次。所有场景均无重新分配。语言端另有所有权、长度检查、配置和快照传递、回调保活及重入检查。时间包含循环和结果检查，受并行构建影响，未证实零开销。

| 操作 | Windows 静态 | Windows 动态 | Linux 静态 | Linux 动态 | 分配 C/xlang |
|---|---|---|---|---|---|
| 默认参数 | 0.4/2.4 → 0.013/0.138 | 0.6/2.2 → 0.019/0.134 | 0.3/1 → 0.006/0.084 | 3.3/0.9 → 0.019/0.116 | 0/0 |
| 编码参数 | 0.5/7 → 0.025/1.319 | 0.6/6.7 → 0.028/1.278 | 0.3/2.2 → 0.022/0.45 | 3.8/2.8 → 0.028/1.022 | 0/0 |
| 解码参数 | 0.6/8 → 0.05/1.338 | 0.6/8.6 → 0.044/1.325 | 0.4/2.3 → 0.031/0.494 | 3.6/3.3 → 0.044/1.131 | 0/0 |
| 状态 | 0.6/8.3 → 0.025/0.672 | 0.7/7.8 → 0.028/0.663 | 0.3/2.5 → 0.019/0.347 | 3.9/3.5 → 0.028/0.556 | 0/0 |
| 未到期 | 0.5/11.1 → 0.016/1.831 | 0.6/11.8 → 0.022/1.863 | 0.3/3.7 → 0.016/0.687 | 3.2/4.1 → 0.025/1.519 | 0/0 |
| 输出过短 | 0.5/14.9 → 0.022/1.747 | 1.8/14.8 → 0.022/1.859 | 0.3/3.7 → 0.016/0.678 | 3.4/5.1 → 0.025/1.547 | 0/0 |
| 生成地址挑战 | 29.7/55 → 29.238/33.506 | 39.7/57.8 → 26.184/31.6 | 7.1/12.4 → 5.266/6.813 | 38.9/45.9 → 24.847/30.422 | 0/0 |
| 拒绝错误来源 | 36.5/67.6 → 35.391/43.172 | 36.6/63 → 33.928/42.737 | 8.2/15.3 → 7.331/9.687 | 42.9/51.7 → 31.322/38.475 | 0/0 |
| 启动并销毁 | 6.2/50.8 → 4.306/17.966 | 5.9/55.1 → 4.216/18.091 | 2.2/15.8 → 2.019/6.472 | 7/24.8 → 3.425/15.431 | 1/4 |
| 固定公钥接收 | 13108.5/13286.4 → 14938.875/15357.069 | 14201.3/14049.1 → 16253.944/15562.153 | 2088.9/2064.899 → 2216.334/2288.505 | 12653.703/12440.303 → 12959.394/12443.753 | 3/6 |
| 回调接收 | 13428.2/13568.8 → 16153.809/17009.516 | 14225.3/14117.4 → 16413.572/16959.075 | 2042/2107.7 → 2401.809/2355.256 | 12793.4/13598.512 → 13143.197/14583.973 | 3/8 |
| 完整握手 | 50287.9/34005.5 → 32439.516/36016.041 | 32523.8/32226.4 → 32721.306/31486.628 | 4038.598/4381.2 → 4281.074/4340.358 | 25393.6/28551.198 → 26987.201/26869.108 | 6/12 |
| 握手并移交两个 Cipher | 31693.7/29040.5 → 31793.525/31528.131 | 33956.5/32677.8 → 31751.7/33054.741 | 4167.599/4479.199 → 4273.705/4434.986 | 26428.402/29027.101 → 26502/26931.616 | 6/16 |

### xrudp 会话与 Cipher 移交

[会话回执](../dev/release-materials/provenance/xrt-xrudp-session-candidate-20261215.json)复核本地 `bf2f6563`、远端 `d6c5d485` 和锁定版本。产品树、实现头、声明头、清单和许可证相同。新增 34 个函数，累计 174/220 个函数、133 个常量、54 个记录的 412 个字段及 3 个回调。上游独立对照使用 `c9cdf8e1` 的 XRT 2.1.0，恢复包仍用 XRT 2.0.0 SDK。端点和异步操作另行验收。

- [第 28 至 31 课](../lib/bindings/xrudp/README.md)从内存预算开始，逐步演示握手后建立会话、暂时无法发送时重试、整条消息的读取。先预留会话槽并保活发送回调。创建成功才移交 Cipher，同一对象的所有别名随即失效。失败后可用原对象重试。会话只在创建线程使用，回调中的报文和目的地址只在当前调用有效。测试覆盖重入关闭、回调抛错、分配失败、路径切换、停止与排空。
- Windows 和 Linux 分别从归档恢复 75 和 74 个文件。Windows 另核对静态库里的栈探测目标文件。每端将 73 项契约和 31 份示例在源码模式执行 208 次、安装包执行 627 次，独立进程复跑 3328 次。146 种共享库组合各调用两次并检查卸载。Windows 的 `cipher_owner` 有一次共享测试未生成完整报告，原因未定。原静态、动态程序各重放 30 次并重新构建，均通过。
- 每端核验 627 份编译输入报告，通过 445 项映射与打包测试、21 项通用测试。C 和 xlang 分别拒绝 129 和 111 个反例。GCC 独立跑 38 组上游测试，其中 28 组另在两种链接方式下通过 JIT 和独立 AOT。7 组包含嵌套入口，保留原文件并核对仅改动入口名的测试副本。
- [xlang](../lib/bindings/xrudp/bench/session.xl) 与[手写 C](../lib/bindings/xrudp/bench/reference.c)交替运行 11 对进程。下表为首次操作 → 32 次热态均值的中位数，单位为微秒每次，顺序为 C/xlang。双方使用相同的密钥、连接标识、模拟时间和三字节载荷。准备输入和启动进程不计时。创建场景包含两个 Cipher、首包确认和关闭，双端传输增加第二个会话、发送回调、一次报文复制及读取。稳态场景预先准备会话和函数值。所有场景均无重新分配。
- 保留回调一行比较 C 的借用函数指针与 xlang 的会话槽、闭包保活和释放。还要计入跨度和别名检查、快照、回调转换、重入检查及缓冲区长度调整。复用上一阶段完全相同的静态基准源码，Cipher 构造由 3 次分配增至 4 次，手写 C 为 1 次。Noise 双端移交由 12 增至 14，握手双端移交由 16 增至 18。额外的指针槽也影响从未建立会话的调用者。通用条件移交仍待确认，未证实零开销。

| 操作 | Windows 静态 | Windows 动态 | Linux 静态 | Linux 动态 | 分配 C/xlang |
|---|---|---|---|---|---|
| 默认参数 | 0.3/1.9 → 0.009/0.094 | 0.3/2.1 → 0.013/0.094 | 0.2/0.5 → 0.016/0.075 | 1.9/0.5 → 0.016/0.103 | 0/0 |
| 原生预算 | 0.5/4.2 → 0.066/0.181 | 0.7/4.1 → 0.066/0.144 | 0.3/2.4 → 0.062/0.122 | 2/1 → 0.066/0.119 | 0/0 |
| 会话快照 | 2.7/8.3 → 0.134/0.884 | 3.7/10.8 → 0.15/0.597 | 0.6/3.7 → 0.147/0.437 | 3.9/6.4 → 0.163/0.591 | 0/0 |
| 流快照 | 1/7.9 → 0.047/0.441 | 1/6.5 → 0.05/0.65 | 0.5/4 → 0.056/0.259 | 3/4.7 → 0.053/0.428 | 0/0 |
| 暂无事件 | 0.6/7.2 → 0.016/0.372 | 1/7.4 → 0.013/0.378 | 0.3/4.5 → 0.013/0.2 | 1.8/4 → 0.013/0.359 | 0/0 |
| 暂无数据 | 1.4/14.7 → 0.025/1.606 | 2.2/14.2 → 0.019/1.356 | 0.4/4.4 → 0.016/0.409 | 2.8/7.7 → 0.019/0.975 | 0/0 |
| 空闲调度 | 23.5/34.7 → 5.625/6.491 | 20.4/30.8 → 5.253/5.619 | 6.8/10.4 → 1.575/1.831 | 14.5/17.6 → 4.937/5.775 | 0/0 |
| 写入字节 | 2.4/14.6 → 0.063/0.694 | 1.4/11 → 0.041/0.487 | 0.6/5.5 → 0.041/0.244 | 3.9/6.5 → 0.047/0.375 | 0/0 |
| 写入消息 | 2.1/16.1 → 0.063/0.694 | 1.4/11.7 → 0.069/0.481 | 0.5/5.2 → 0.056/0.306 | 3/5.7 → 0.066/0.391 | 0/0 |
| 通道快照 | 0.5/16 → 0.022/0.631 | 0.4/12.4 → 0.019/0.522 | 0.3/6.1 → 0.019/0.341 | 2.2/5 → 0.016/0.388 | 0/0 |
| 发送队列暂满 | 34.4/41.5 → 13.281/16.725 | 28/43.9 → 11.053/13.128 | 9.3/16.2 → 2.831/5.853 | 23.8/24.5 → 12.394/13.731 | 0/0 |
| 保留与释放发送回调 | 0.7/38.9 → 0.013/12.825 | 0.3/27.2 → 0.009/8.063 | 0.3/9.6 → 0.013/2.325 | 1.8/14.9 → 0.009/7.712 | 0/5 |
| 首包确认并创建单端 | 528.3/660.8 → 574.45/597.578 | 535.4/613.4 → 555.634/580.831 | 215/244.701 → 200.119/239.888 | 604.9/697.3 → 544.738/566.875 | 6/17 |
| 首包确认并完成双端传输 | 1219.7/1376.9 → 1157.075/1202.344 | 1110.8/1226.8 → 1110.419/1178.619 | 474.3/494.4 → 384.713/397.931 | 1206.3/1165.4 → 1082.469/1088.459 | 10/26 |

### xrudp 端点和异步操作

[端点回执摘要](../dev/release-materials/xrudp-endpoint-20261215-index.json)核对本地 `7ffda61d`、远端 `d6c5d485` 与锁定版本的产品树、实现头、声明头、清单和许可证。新接入 46 个函数，累计 220 个函数、177 个 XRUDP 常量、10 个依赖常量、65 个记录的 504 个字段、11 个别名、5 种回调及 6 个回调字段。两端安装包使用 XRT 2.0.0 SDK，独立原生对照使用 `bf2f6563` 的 XRT 2.1.0。原生包校验 72 个宿主符号，静态归档将 14 个内部辅助函数限制在目标文件内。

- [第 32 至 35 个示例](../lib/bindings/xrudp/README.md)依次演示绑定和关闭、回环收发一个字节、分块读到结尾，以及关闭后读取 Future 结果。端点的 I/O 生命周期延续到最终关闭回调。`close()` 请求关闭，`release()` 释放所持引用。回调里的临时视图在返回后失效，`retain()` 取得单独引用。活动操作仍遵守 Worker 归属。异步提交在返回前复制载荷，结果由观察者和完成流程共同管理。
- Windows 和 Linux 从归档分别恢复 86 和 85 个包文件。每端有 84 个契约和 35 个示例，源码执行 238 次，安装包执行 717 次，独立进程复跑 3,808 次。168 组共享模块组合均完成两次调用和实际卸载。每端通过 566 个映射与打包测试、21 个通用测试，C 和 xlang 分别拒绝 183 和 137 个反例。
- 每端以 GCC 独立执行 77 组上游测试，含原生 IOCP 或 epoll 用例。另有 41 组通过安装包的静态、动态 JIT 和独立 AOT 验证。保留上游原文件，7 组嵌套入口另在副本中更名，2 组传入仅含程序名的参数表。
- Windows 第一次执行 `cipher_owner` 动态共享测试时已输出两次成功消息，未输出卸载确认。原工具没有保存该子进程的退出码。保留两份原始 DLL 和日志，原静态、动态消费模块各在 128 个独立进程回放成功，重建后也通过。与上一批相同的未决现象仍需追踪。Windows 的 731 份输入报告包含这两份现场报告，Linux 核对 729 份。
- [xlang](../lib/bindings/xrudp/bench/endpoint.xl) 与[手写 C](../lib/bindings/xrudp/bench/reference.c)交替执行 11 对进程。下表给出首次调用 → 32 次热态均值的中位数，单位为微秒每次，顺序为 C/xlang。双方在已确认连接的发起端 Worker 内操作，计入循环、状态检查、借用与引用管理、原生复制和队列处理。引擎启动、连接建立、进入回调、网络传输、延后完成和拆除均在计时区间外。

| 操作 | Windows 静态 | Windows 动态 | Linux 静态 | Linux 动态 | 分配 C/xlang |
|---|---|---|---|---|---|
| 端点默认配置 | 0.2/2.2 → 0.009/0.309 | 0.3/1.7 → 0.009/0.241 | 0.1/0.5 → 0.031/0.163 | 0.4/1 → 0.041/0.238 | 0/0 |
| 异步读默认值 | 0.2/3.3 → 0.006/0.278 | 0.2/2.4 → 0.006/0.212 | 0.2/0.5 → 0.009/0.113 | 0.2/0.9 → 0.009/0.278 | 0/0 |
| 端点状态 | 0.2/2.8 → 0.013/0.209 | 0.3/2.5 → 0.016/0.206 | 0.1/0.8 → 0.006/0.097 | 0.2/1.2 → 0.019/0.281 | 0/0 |
| 端点快照 | 0.5/4.3 → 0.072/0.328 | 0.4/3.9 → 0.072/0.322 | 0.4/1.7 → 0.031/0.172 | 0.7/2.4 → 0.094/0.469 | 0/0 |
| 保留及释放端点 | 0.2/9.9 → 0.034/2.503 | 0.5/12.5 → 0.037/3.256 | 0.1/3.5 → 0.009/1.363 | 0.3/8.3 → 0.053/3.234 | 0/1 |
| 路径检查快照 | 0.4/6.3 → 0.047/0.331 | 0.4/5.7 → 0.05/0.331 | 0.2/1.4 → 0.041/0.281 | 0.6/2.3 → 0.084/0.475 | 0/0 |
| 异步配额快照 | 0.2/7.7 → 0.034/0.294 | 0.5/6.6 → 0.038/0.303 | 0.2/1.4 → 0.022/0.159 | 0.5/2.5 → 0.062/0.422 | 0/0 |
| 对端状态 | 0.2/7.3 → 0.016/0.313 | 1.4/8.3 → 0.019/0.216 | 0.1/1 → 0.009/0.103 | 0.2/2.7 → 0.022/0.284 | 0/0 |
| 握手与地址 | 0.2/9.9 → 0.044/0.287 | 0.3/7.9 → 0.044/0.291 | 0.2/1 → 0.019/0.15 | 0.4/2.6 → 0.081/0.303 | 0/0 |
| 会话快照 | 1.1/11.5 → 0.144/0.572 | 1.8/9.7 → 0.144/0.441 | 0.3/2 → 0.087/0.284 | 0.6/3.2 → 0.209/0.406 | 0/0 |
| 保留及释放 Peer | 0.2/13.6 → 0.037/2.378 | 0.5/17.4 → 0.041/2.475 | 0.3/3.5 → 0.013/1.325 | 0.3/8.1 → 0.034/2.831 | 0/1 |
| 空读 | 1.1/15.4 → 0.144/1.178 | 1.2/15.9 → 0.125/1.45 | 0.6/2.6 → 0.034/0.406 | 2.4/7.2 → 0.113/1.644 | 0/0 |
| 复用 bytes | 3.5/23.2 → 0.562/1.078 | 5.3/19.4 → 0.469/0.937 | 1.8/3.5 → 0.278/0.425 | 5.2/9.7 → 0.413/0.875 | 0/0 |
| 提交读并请求取消 | 18.5/39.2 → 4.006/7.603 | 24.3/39 → 3.941/7.847 | 7.9/13.3 → 1.941/3.659 | 18/33.8 → 4.409/11.475 | 4/6 |
| 拒绝发现任务 | 0.5/20.2 → 0.078/2.919 | 0.5/20.8 → 0.047/3.75 | 0.3/4.5 → 0.025/1.472 | 0.7/10.1 → 0.05/4.241 | 0/2 |
| 字节字面量 | 3.4/17 → 0.428/1.466 | 5.7/22.1 → 0.575/2.153 | 1.7/5.2 → 0.281/0.656 | 4.9/9.1 → 0.413/1.378 | 0/1 |
| 复用 Buffer | 3.5/23.4 → 0.503/1.553 | 5.2/23.7 → 0.587/2.184 | 1.9/4.6 → 0.472/0.684 | 4.3/10.6 → 0.406/1.734 | 0/0 |

复用三字节输入的写入未增加堆分配，仍计入借用、调用和状态检查。端点和 Peer 各创建一个独立的语言引用时多分配一次。异步读提交、请求取消并释放观察者合计多两次，拒绝端口为零的发现任务也多两次。会话移交所需的 Cipher 指针槽仍有一次额外分配。上述结果不能证明零开销。

### Windows 共享模块的工作线程退出诊断

[复验回执](../dev/release-materials/provenance/xrt-shared-worker-exit-20261215.json)记录了 `cipher_owner` 两次卸载中断后的复查。常规[验收工具](../tools/check_xrt_shared_consumer.py)继续使用原用例，在 Windows 和 Linux 各运行 11 个 xrudp 和 7 个 xssh 用例。每种链接方式连续调用两次，合计 72 种组合均实际卸载。失败时在对应链接目录保留 `loader-failure.json`，包含退出码、十六进制状态、超时标志、输出、错误流、装载脚本和模块哈希。验收不自动重试。

[单独的 Windows 诊断](../tools/check_xrudp_worker_exit.py)只在用例副本内获取当前工作线程的同步句柄。表中数字是在各采样点用零超时检查时，Windows 还没有发出线程退出信号的次数。每种链接模式运行 100 批，每批 100 次。最后一列在宿主重新进入模块时取样，给出导出函数返回时尚未退出的次数下界。

| 链接方式 | 总调用 | wait 和 exitCode 返回后 | 导出函数返回前 | 宿主再次进入时 |
|---|---:|---:|---:|---:|
| 静态 | 10,000 | 9,739 | 311 | 204 |
| 动态 | 10,000 | 9,947 | 21 | 9 |

只有诊断程序在每次采样后等待操作系统线程真正退出，再释放句柄。早期独立试验中，最后一列在相同调用次数下分别为 29 和 192，说明调度差异会影响结果。SDK 的 `__xrtThreadWaitDeadline` 在观察到 `XTHREAD_FINISHED` 后可以返回，此时操作系统退出清理可能还在进行。两次历史中断缺少退出码，尚不能据此归因。这次没有改动线程等待语义或运行时。

```powershell
python tools/check_xrudp_worker_exit.py --xl $xl --out "$env:TEMP/xrudp-worker-exit"
```

## xtp 编解码、增量读取、会话与传输

[双平台回执](../dev/release-materials/provenance/xrt-xtp-codec-candidate-20261216.json)记录 XRT `56bbc31e` 中仍在开发的 XTP 3.0。包版本 3.0.0 和包 ABI 1 由 xlang 指定。线上协议版本来自 `XTP_WIRE_VERSION`。Windows 和 Linux x64 各用原版 Core 和 xlang SDK 核对 42 个函数、10 个内联函数、47 个结构或枚举、2 个前置声明、2 个回调类型、5 个回调字段、64 个枚举值和 8 个宏。另用六处故意改坏的声明验证检查器能发现不同的 ABI。

| 编译范围 | 公开函数 | 隐藏的内部函数 | 依赖 |
| --- | ---: | ---: | --- |
| 编解码 | 8 | 2 | 只需 C 运行库 |
| 核心模块 | 34 | 12 | 3 个宿主符号 |
| 全部模块 | 42 | 12 | 11 个宿主符号、2 个 xws 函数、3 个 xrudp 函数 |

[二十五个独立示例](../lib/bindings/xtp/README.md)从单帧读写、参数遍历逐步过渡到增量读取、批量编解码、会话、请求应答和传输适配。前二十四课使用基础依赖，最后一课选修。语言层已接入 41 个公开函数、6 个内联函数和全部 72 个常量。读取器和会话使用 XRT 默认分配器，没有开放用户指针。`xtpTlsWrite` 仍缺可供扩展使用的受检查 TLS 流借用接口。

### TCP 字节流写入

[第二十四课](../lib/bindings/xtp/examples/tcp_stream.xl)在本机回环发送一帧。`Session.drainTcp` 在一次同步调用内借用流，原生 `xtpDrain` 直接使用 `xtpTcpWrite`。自定义回调可调用 `OutputView.writeTcp` 并传回原有接收计数对象。两条路径均复用既有的 `xl6ForeignTcpVisitV1`，检查真实流类型并在访问期间保留所有者，调用结束后退出作用域。适配代码不保留流指针，不复制帧。底层发送和接收仍会有自己的存储成本。

- [分段写入测试](../lib/bindings/xtp/test/tcp.xl)把含零字节的 35 字节帧先写入 15 字节，再写余下 20 字节。直接路径和回调路径都与单独编码的帧逐字节相等。检查记录通道拒绝、过期回调、关闭后重试和更换连接。
- [分配失败测试](../lib/bindings/xtp/test/tcp_allocations.xl)每轮使用新引擎，避免复用缓冲区跳过分配。两条路径各试 0 至 3 的预算，首次分配失败时发送进度为零。重试后核对帧和紧随其后的标记。运行 `python tools/check_xtp_tcp_allocations.py --xl $xl --out "$root/tcp-allocations"` 可检查源码、安装包、独立程序和共享模块。
- [双平台回执](../dev/release-materials/provenance/xrt-xtp-tcp-candidate-20261216.json)锁定原始实现、依赖、构建输入及恢复的安装包。每端常规及 WebSocket 验证包含 198 次 JIT、197 次独立程序运行、144 次复跑和 48 个共享库组合。分配失败专项另有 4 次 JIT、4 次独立运行、24 次复跑和两个共享库组合。每个共享模块连续调用两次并卸载，每端核对 257 份编译输入报告。仅为开发候选。

每种链接方式测量 41 项负载。TCP 另可用 `python tools/check_xtp_bench.py --xl $xl --workload tcp --linkage static --pairs 11 --warm 1000 --out "$root/tcp-static"` 复测。下表给出 11 对交替启动进程的静态热路径中位数，每次计时单位为微秒，完整首次调用和动态结果见回执。

| 操作 | Windows C | Windows xlang | Linux C | Linux xlang |
| --- | ---: | ---: | ---: | ---: |
| 提交通知并直接排空 | 4.4050 | 7.0066 | 2.0177 | 3.0358 |
| 提交通知并经回调发送 | 4.5155 | 9.7605 | 2.0392 | 4.2632 |
| 直接拒绝记录 | 0.5693 | 2.4608 | 0.3469 | 1.0407 |
| 经回调拒绝记录 | 0.5957 | 4.7407 | 0.3286 | 1.9742 |

手写 C 在计时前取得原生流，直接调用上游写入函数。语言端每次排空或回调都会获取句柄、检查作用域、保留和释放所有者，另有进度投影与错误处理。回调路径还要管理临时视图。发送测试每次提交并排空 34 字节，循环后检查对端接收总量。计时不含连接初始化、接收等待、会话构造及最终清理。进程级 XRT 分配计数受后台网络活动影响。拒绝测试不发送字节，两端静态热路径均未观察到新增堆分配，仍有调用和作用域成本。

### 批量编码与混合参数

[一次编码两帧](../lib/bindings/xtp/examples/codec_batch.xl)用 `encodeSizeBatch` 计算总长度后调用 `encodeBatch`，得到连续的 71 字节。读取器依次打印 `hi` 和 `hello`。[同批提交两种参数](../lib/bindings/xtp/examples/mixed_batch.xl)用 `submitBatchParams` 同时提交位置参数和键值表，按发送顺序读回天气与城市。带参数的批量测量和写入分别用 `encodeSizeBatchParams` 和 `encodeBatchParams`。

每个 `ParamRange` 选择位置参数列或键值表两列，偏移和长度都以条目数计。范围相对于该列选中的前缀。进入原生实现前先检查范围，整批只调用一次原生函数。[编码测试](../lib/bindings/xtp/test/batch_params.xl)覆盖 0、64 和 65 条记录、较低上限、空列、部分列、偏移与长度溢出、参数非法和容量不足。两帧混合批次与逐帧编码后拼接的 94 字节逐字节相等。[提交与分配故障测试](../lib/bindings/xtp/test/batch_allocations.xl)同时核对回调内提交、列变动、分配失败后的原缓冲区与队列、原子重试、令牌及释放。

[双平台回执](../dev/release-materials/provenance/xrt-xtp-batch-candidate-20261216.json)记录 Windows 和 Linux x64 的隔离验收。每端 190 次 JIT、189 次独立 AOT、144 次独立程序复跑，46 个共享库组合分别调用两次并确认卸载。加上四个常规性能映像和两个适配函数对照映像，每端复核 241 份编译输入。

[语言负载](../lib/bindings/xtp/bench/workload.xl)和[手写 C](../lib/bindings/xtp/bench/reference.c)各测 37 项。每端静态和动态分别交替运行 11 对进程，记录首次及连续 1000 次调用。下表为静态链接连续调用的单次中位数，单位为微秒。最后一列为四种组合首次与连续调用相对 C 的每次 XRT 堆分配中位数差值。

| 两帧负载 | Windows C | Windows xlang | Linux C | Linux xlang | 额外分配 |
| --- | ---: | ---: | ---: | ---: | ---: |
| 测量 68 字节 | 0.0444 | 3.8362 | 0.0457 | 1.4747 | 1 |
| 编码 68 字节 | 0.0715 | 4.9444 | 0.0681 | 1.9745 | 1 |
| 测量带参数的 89 字节 | 0.0617 | 8.0923 | 0.0630 | 3.4314 | 3 |
| 编码带参数的 89 字节 | 0.1140 | 9.0503 | 0.1089 | 3.3348 | 3 |
| 提交带参数的 89 字节并同步写出 | 3.1193 | 15.9005 | 2.1787 | 7.4948 | 3 |

普通批次为每帧生成 64 字节的临时描述符。带参数时每行 88 字节，另外生成位置参数和键值表两组描述符。上表中的混合批次各用一项，分别占 16 和 32 字节。编码适配函数还声明了 5632 字节的栈上原生帧数组，提交路径的原生消息与选项数组合计 6144 字节。这些数值仅代表声明容量。输出校验与准备输入不计时，写入回调只接受并统计长度。

另用 C 直接调用四个批量编码适配函数，复用准备好的行描述符。每组仍测 11 对进程。以普通批量长度为例，静态链接下 Windows 的 C 适配函数和语言调用分别为 0.2074 和 3.8300 微秒，Linux 分别为 0.1723 和 1.3889 微秒。四项对照中，C 适配函数均未在 XRT 堆上分配，语言端仍需准备列、检查范围并分配临时描述符。回执保留了对照源码差异。各组独立计时，受并行调度影响，无法从中位数精确拆出单个步骤的耗时。

### 单条消息的参数与回复

[按位置发送通知](../lib/bindings/xtp/examples/notify_params.xl)用 `submitArray` 发送两个值。接收端读出城市名，再看到第二项存在且长度为零，第三项缺失。[按键请求和应答](../lib/bindings/xtp/examples/reply_params.xl)在两个内存会话间传递请求。发起方使用 `submitTable`，接收方在回调中使用 `replyTable` 返回正文与单位。发起方在完成回调中读取单位并打印温度。

`Session` 和回调的 `SessionView` 都能提交或回复数组和键值表。键值表默认使用两列等长的数据。显式指定非负上限时取两列的共同前缀。提交和回复返回成功后可以改动源数组。消息与完成视图的 `paramAt`、`paramFind` 和 `params` 直接使用原生已验证的参数。访问范围以当前帧为基准。只需保留一个值时，在回调内用 `slice` 复制该项。

[参数测试](../lib/bindings/xtp/test/session_params.xl)覆盖两种形式、立即与延迟回复、重复键、越界、错误查找方式、输入改动、嵌套游标和回调结束后访问。[分配失败测试](../lib/bindings/xtp/test/session_allocations.xl)逐次注入提交失败，核对发送队列与计数未变。在回复时注入首次分配失败，原请求仍可重试。循环后核对存活分配数、字节数和堆错误计数。

[双平台回执](../dev/release-materials/provenance/xrt-xtp-parameters-candidate-20261216.json)记录隔离恢复后的 Windows 和 Linux x64 验收。每端共 174 次 JIT、173 次独立 AOT 和 144 次独立程序复跑。42 个共享库组合各调用两次并验证卸载，加上四个性能映像共核对 219 份编译输入。

[语言负载](../lib/bindings/xtp/bench/workload.xl)与[手写 C](../lib/bindings/xtp/bench/reference.c)在同一个独立映像中运行。每端静态和动态各 32 项，分别交替运行 11 对进程。下表为静态链接时连续运行 1000 次的单次耗时中位数，单位为微秒。最后一列为四组首次与连续调用相对 C 的每次 XRT 堆分配中位数差值。并行运行其他测试会影响计时。

| 负载 | Windows C | Windows xlang | Linux C | Linux xlang | 额外分配 |
| --- | ---: | ---: | ---: | ---: | ---: |
| 提交数组并写出 47 字节 | 1.4964 | 7.0442 | 1.8333 | 4.3829 | 1 |
| 提交键值表并写出 54 字节 | 1.6582 | 8.1628 | 1.7860 | 4.9747 | 1 |
| 输入 58 字节并查找一个键 | 0.5019 | 3.5325 | 0.8277 | 2.1595 | 0 |
| 编码并送入 32 字节请求，回复并写出 54 字节 | 14.1977 | 26.6990 | 14.7825 | 20.5681 | 1 |

提交与回复各有两个参数。手写 C 复用预先准备的描述符。语言端每次检查列长度、借用字节范围并生成描述符。数组的两项合计占 32 字节，键值表占 64 字节。按键查找只检查值的长度，返回的相对范围占 16 字节。回复回调还要读取含请求令牌的 72 字节消息信息。写入端只接受并统计长度，未进行网络传输。最初的回复试跑重复使用了同一消息编号，触发去重。正式测量时两端每轮都编码新编号，并把编码计入耗时。

### WebSocket 写入与跨包验收

[WebSocket 写入](../lib/bindings/xtp/examples/interop/ws_write.xl)在本机建立连接，协商 `xtp.v3` 后发送一条可靠记录。对端打印命令号和写入字节数 `11 34`。本课另需 `xws-client`、`xhttp-client`、`xhttp-policy` 和 `xhttp`。运行 `check_xtp.py` 时使用 `--ws-client` 单独检查。原来的基础依赖不变。

1. 在创建会话的线程调用 `output()`，保留发送凭据。把同一次返回的元数据和独立字节副本交给工作线程。
2. 在连接回调内调用 `Session.wsWrite(connection, info, data)`。连接视图随回调结束而失效。把返回码和实际接受的字节数传回创建线程。
3. 在创建线程上调用 `advance`。在这之前保持会话不变。[写入契约](../lib/bindings/xtp/test/ws_writer.xl)验证了错误子协议下写入零字节，推进零字节后重取相同记录，再次连接后完整发送，最终只完成一次。原生队列接受数据后仍要由对端核对实际内容。

联用时，HTTP 和 XRUDP 使用各自的类型描述来释放原生 Future。为 XRUDP 的私有释放声明添加编译期别名后，两端仍直接调用同一个 `xrtFutureDestroy`。另一个实验把 XTP 会话的创建和发送都放在连接回调中。Windows 和 Linux 上的独立程序各复跑三次，均在引擎等待成功并打印结束消息后超过 18 秒仍未退出。分开线程的对照各三次均正常退出。该实验接口没有纳入候选包，退出原因仍待确认。

[双平台回执](../dev/release-materials/provenance/xrt-xtp-ws-candidate-20261216.json)含 XTP 基础、选修和 XRUDP Future 三组。每端共运行 172 次 JIT、170 次独立 AOT、90 次独立程序复跑，40 个静态或动态链接的共享库用例各调用两次并核对卸载。计入四个性能映像后，每端复核 214 份编译输入。

[写入性能程序](../lib/bindings/xtp/bench/ws_workload.xl)与[手写 C](../lib/bindings/xtp/bench/reference.c)都在连接建立后把预先编码的 34 字节记录交给同一原生写入函数。每组交替运行 11 对进程，计时后逐帧比对。下表单位为微秒，首次和连续 1000 次的单次耗时分别取中位数。并行测试的调度开销会影响计时。

| 平台与链接 | 首次 C | 首次 xlang | 连续 C | 连续 xlang |
| --- | ---: | ---: | ---: | ---: |
| Windows x64 静态 | 42.9 | 48.1 | 15.9688 | 15.0235 |
| Windows x64 动态 | 39.8 | 44.5 | 14.4271 | 14.8966 |
| Linux x64 静态 | 16.6 | 16.8 | 2.8053 | 2.7021 |
| Linux x64 动态 | 28.7 | 31.8 | 9.0767 | 9.7580 |

两侧首次和连续写入的 XRT 堆分配中位数均为每条两次。语言端还需检查连接视图、传入字节范围、组装原生记录和接收两个返回值。表中未计握手、进入回调、`output()` 复制、跨线程同步、推进凭据及对端读取。

### 传输适配

[WebSocket 分片](../lib/bindings/xtp/examples/ws_fragments.xl)从两个数据片段恢复一条二进制消息。调用方要保存 `wsBegin` 和 `wsEnd` 返回的游标。每个游标只与当前会话的相应通道配套使用。遇到暂停或本轮预算用尽时，保留未消费的后缀，推迟消息结束。[输入契约](../lib/bindings/xtp/test/ws_input.xl)单独重现了提前结束的后果。暂停时传入结束标记会留下待处理的记录边界，恢复后再送入非空后缀，会触发 `XTP_E_STATE` 故障。在此用例中，会话随即关闭，最外层调用返回 `XTP_CLOSED`。

[TLS 偏好](../lib/bindings/xtp/examples/tls_preferences.xl)将原生静态列表投影成标准库枚举。每组列表按实际计数取值。[策略契约](../lib/bindings/xtp/test/tls_policy.xl)逐项核对默认和单套件两种配置，检查修改源数组后已构造的策略仍然独立。配置一致时，可在多次使用中复用已建好的策略。这两项均未发起 TLS 握手。

[XRUDP 字节流](../lib/bindings/xtp/examples/rudp_stream.xl)通过已有的内存握手练习建立两个会话。先将 XTP 输出排入 XRUDP，再用 `poll` 产生报文。接收端读回 34 字节并解码命令号。[写入契约](../lib/bindings/xtp/test/rudp_writer.xl)另测了数据报通道选错后重试、过大通知单独丢弃、字节流按 9 和 25 字节两次推进、关闭后拒绝使用。传输对象仍由宿主管理。

[双平台传输回执](../dev/release-materials/provenance/xrt-xtp-transport-candidate-20261216.json)记录 Windows 和 Linux x64 的隔离安装。每端 154 次 JIT、153 次独立 AOT、108 次独立程序复跑，36 个共享库组合各调用两次并验证卸载，合计核对 193 份编译输入。另将原生测试与原版 Core、xlang SDK 分别编译运行。传输测试使用上游原生编译入口，在其末尾包含 `test_transport.c`。XRUDP 使用上游单文件测试入口在本机 UDP 回环上覆盖四种模拟丢包率和三种往返延迟。这些 C 测试与 xlang 内存传输分别记录。

[手写 C](../lib/bindings/xtp/bench/reference.c)和[语言程序](../lib/bindings/xtp/bench/workload.xl)在同一独立映像中运行。每端静态和动态链接分别比较 27 项负载，每项交替运行 11 对进程。下表为 Windows 静态链接每次热调用耗时中位数。额外分配是相对手写 C 的 XRT 堆分配中位数差，首次和热循环在四个组合中一致。并行验收期间的耗时只供参考。

| 负载 | xlang（微秒） | C（微秒） | 额外分配次数 |
| --- | ---: | ---: | ---: |
| WebSocket 开始、送入 58 字节并结束 | 4.7326 | 0.4615 | 0 |
| 读取 TLS 偏好并检查首选项 | 0.0963 | 0.0048 | 0 |
| 读取偏好、创建并检查策略 | 57.7174 | 1.1009 | 46 |
| 直接将 34 字节排入 XRUDP 字节流 | 2.3124 | 1.1498 | 0 |
| 通过预先准备的写入回调排入同一字节流 | 4.1718 | 1.0273 | 0 |

WebSocket 游标在语言侧占 16 字节，每次调用时重新关联受检查的会话。原生游标为 24 字节。偏好记录为 88 字节。单独编译的分配对照显示，构造四个枚举数组占 26 次分配，复用数组创建并查看策略占 21 次，C 创建并查看上下文占 1 次。数组转换和对象管理等其余成本仍需细分。XRUDP 两项均不计握手和报文发送，C 均直接使用原生写入函数。直接调用仍有传输对象生命周期检查、24 字节写入参数和进度记录，回调方式还要进入语言回调并再次调用原生接口。

### 会话、批量提交与发送

按[通道绑定](../lib/bindings/xtp/examples/lanes.xl)、[部分发送](../lib/bindings/xtp/examples/offer.xl)和[批量提交](../lib/bindings/xtp/examples/batch.xl)的顺序练习。重绑会换一个绑定编号。发送凭据还包含当时的偏移量，确认过部分字节后需再次取出剩余部分。`output` 会复制可发送的字节，底层只接收一部分时按实际长度调用 `advance`。批量提交要么全部成功，要么全部失败。一次提交多条和一次合并输出多帧由不同设置控制。

[请求应答](../lib/bindings/xtp/examples/answer.xl)展示如何在回调内使用请求令牌。[同步写入](../lib/bindings/xtp/examples/writer.xl)用 `drain` 直接处理本轮输出。回调报告已接收的前缀后，即使抛错也要用 `lastWrite()` 核对进度，防止重发。[操作期限](../lib/bindings/xtp/examples/operation_deadline.xl)展示如何在没有新输入时处理到期操作。关闭仍可能触发完成回调，逐轮处理到 `XTP_CLOSED` 后再释放。

[双向会话](../lib/bindings/xtp/test/duplex.xl)、[背压和关闭](../lib/bindings/xtp/test/session_pressure.xl)、[失败路径](../lib/bindings/xtp/test/session_failures.xl)、[分配故障](../lib/bindings/xtp/test/session_allocations.xl)、[批量回滚](../lib/bindings/xtp/test/submit_batch.xl)、[重绑投递](../lib/bindings/xtp/test/session_delivery.xl)和[写入契约](../lib/bindings/xtp/test/drain.xl)独立运行。投递测试使用内存中的模拟证明，实际宿主仍需对连接和投递身份进行验证。

[会话回执](../dev/release-materials/provenance/xrt-xtp-session-candidate-20261216.json)保留两次被淘汰的构建。首次将视图释放逻辑放进通用原生对象，导致仅编解码的独立程序也需要视图运行时符号。改成头文件内联后又暴露出声明顺序问题。最终版内联调用 `xtpInfo` 检查关闭状态。Windows 和 Linux x64 每端各通过 130 次 JIT、129 次独立 AOT 和 234 次独立程序复跑。30 个共享库组合分别调用两次并验证卸载。每端核对 161 份编译输入。全部使用隔离恢复的候选包，未替换发行目录。

[语言负载](../lib/bindings/xtp/bench/workload.xl)和[手写 C](../lib/bindings/xtp/bench/reference.c)在同一映像中测量首次调用和千次循环。两端静态和动态链接各有 22 项负载，每项交替运行 11 对进程。下表取 Windows 静态链接的热调用中位数。额外分配按相对 C 的 XRT 堆分配中位数计算，四种组合一致。并行验收期间的耗时只供参考。

| 负载 | xlang（微秒） | C（微秒） | 额外分配次数 |
| --- | ---: | ---: | ---: |
| 已备好配置和回调，创建、关闭并释放 | 27.4951 | 12.2826 | 6 |
| 绑定和解绑一个通道 | 4.4137 | 2.1083 | 1 |
| 查询会话状态 | 0.6363 | 0.1628 | 0 |
| 接收 58 字节通知，回调检查消息类型 | 3.0926 | 0.3926 | 0 |
| 提交、取出 34 字节并确认 | 4.0384 | 0.8626 | 1 |
| 提交、按长度接受 34 字节 | 4.1201 | 1.2231 | 0 |
| 批量提交两条通知并发送给计数回调 | 9.3045 | 1.9958 | 1 |

会话保存并追踪回调组。释放前查询状态，析构时还会执行一次幂等关闭。同步写入的计数回调只读长度，调用 `data()` 另有字节复制。读写进度各保存 32 字节。批量提交临时记录每项 64 字节，两个原生描述符数组声明共 6144 字节，固定容量操作令牌结果占 1032 字节。两端均从安装包头文件实测类型大小，优化后的实际栈占用可能不同。表中的零仅表示该负载没有额外的 XRT 堆分配，仍有参数转换、回调检查和进度记录等成本。

### 增量读取

先看[分片拼帧](../lib/bindings/xtp/examples/stream.xl)，再对比[暂停后重送](../lib/bindings/xtp/examples/pause.xl)。同样返回 `XTP_PAUSED`，如果完整帧仍在调用方的输入中，应在 `resume()` 后从本轮 `Used` 指定的位置重送后缀。如果完整帧已经由读取器内部拼好，`Used` 会包含最后一段，恢复后直接调用 `drive`。分片的正文应从回调中的 `frame.slice` 取出。把整帧的偏移量用于最后一次送入的分片会读错数据。

接着查看[丢弃损坏的记录](../lib/bindings/xtp/examples/records.xl)和[驱动截止时间](../lib/bindings/xtp/examples/deadline.xl)。[读取器契约](../lib/bindings/xtp/test/reader.xl)用同一份 58 字节的报文覆盖全部 59 个切分位置、逐字节送入、合并帧预算、两种暂停路径、单调时间和结束输入。[异常用例](../lib/bindings/xtp/test/reader_failures.xl)检查回调重入、关闭拒绝、视图过期、无效配置和回调抛错。

[内存故障测试](../lib/bindings/xtp/test/reader_allocations.xl)先送入 1 字节。第二次调用再消费 31 字节，随后扩容失败。异常使调用方无法取得普通返回元组。此时 `lastProgress().Used` 等于 31，`info()` 报告已缓存 32 字节。适配层为此保存了最近一次通过参数检查的输入进度，每次复制四个 `size_t` 字段。发生回调异常时，应分别核对消费进度和业务结果。

[双平台读取器回执](../dev/release-materials/provenance/xrt-xtp-reader-candidate-20261216.json)记录每端 78 次 JIT、77 次独立 AOT、额外 126 次独立程序复跑和 95 份编译输入记录。16 个共享库组合各调用两次后检查实际卸载。另用四个独立的静态程序核对回调内分配。候选归档只在隔离目录恢复。

[语言负载](../lib/bindings/xtp/bench/workload.xl)与[手写 C](../lib/bindings/xtp/bench/reference.c)在同一独立程序中使用同版实现。每端静态和动态各测 15 项负载，每项交替运行 11 对进程。下表给出 Windows 静态链接每次热调用耗时中位数，以及两端两种链接下相对 C 的 XRT 堆分配中位数差值。

| 负载 | xlang（微秒） | C（微秒） | 额外分配次数 |
| --- | ---: | ---: | ---: |
| 创建并关闭，使用已有回调 | 11.0642 | 0.9981 | 6 |
| 准备命令名与闭包，创建并关闭 | 16.9178 | 0.8863 | 12 |
| 完整帧，在回调里使用字符串字面量 | 3.1153 | 0.0563 | 1 |
| 完整帧，使用已捕获的命令名 | 2.4518 | 0.1021 | 0 |
| 两段输入，在回调里使用字符串字面量 | 6.2911 | 0.1512 | 1 |
| 两段输入，使用已捕获的命令名 | 5.4206 | 0.1239 | 0 |
| 空闲时调用 drive | 0.3575 | 0.0157 | 0 |

长期复用读取器时，可以参考 `matchCommand` 在打开前准备命令名。Windows 生成的 C 显示，字面量写法在回调内调用 `xlir_string_from_utf8`，提前捕获则直接读取闭包字段。后者仍有一次性准备成本。分片测试的首帧在两种语言中都需要原生缓冲区，1,000 次热调用共用一次扩容。首次调用、每组计时范围和分配次数见回执。并行验收会影响计时。

### 一次解码与参数遍历

只查一两个位置时，可以直接调用 `Codec.paramAt`。已知键名可用 `Codec.paramFind`。两者都会重新解码。看[顺序读取示例](../lib/bindings/xtp/examples/iterate.xl)时，先找到 `Codec.visit`，它只在整帧解码成功后进入回调。在回调中多次调用 `frame.paramAt` 会复用这一次解码，按索引直接取值。按键查询仍需顺序比较。

如果需要每个键的名字或发送顺序，用 `frame.params` 获取游标。示例中第二项的值为空，`next()` 仍返回 `XTP_PARAM_FOUND`。再调用一次才会得到 `XTP_PARAM_MISSING`。内层回调结束时游标失效，此时仍可读取外层帧。帧视图也只能在自己的回调里使用。输入为 `Buffer` 时，访问期间禁止写入和调整大小。回调后继续使用相对范围需要保留未修改的原始帧。要独立保存内容，可以用 `Codec.slice` 检查范围并复制指定字节。

[遍历验收回执](../dev/release-materials/provenance/xrt-xtp-visit-candidate-20261216.json)记录 Windows 和 Linux x64 的源码、隔离归档恢复、静态与动态链接验收。每端执行 50 次 JIT、49 次独立 AOT，另复跑 72 次独立程序。10 个共享库组合各调用两次后核对实际卸载。每端核对 61 份编译输入记录。[失败用例](../lib/bindings/xtp/test/visit_failures.xl)覆盖借用过期、回调异常与恢复、访问期间修改输入等情况。

在同一份 58 字节、两个键的报文上，Windows 静态链接热调用的每次耗时中位数如下。两种语言使用同版 XTP。手写 C 直接读取借用视图。

| 操作 | xlang（微秒） | C（微秒） |
| --- | ---: | ---: |
| 分两次解码，各查一个索引 | 1.1691 | 0.1018 |
| 一次解码，在帧回调中查两个索引 | 2.6376 | 0.0568 |
| 从 Buffer 借用一帧，在回调中查两个索引 | 5.3157 | 0.0704 |
| 遍历两个条目并检查结束状态 | 3.7707 | 0.0897 |

在这个短报文上，省下一次解码抵不过进入回调的成本。其余报文长度和访问次数应按实际负载测量。两端、两种链接方式各测八项负载，每项交替运行 11 对进程，分别记录首次与 1,000 次热调用。准备输入、缓冲区和闭包的工作在计时前完成。表编码多分配一次临时描述符数组，其余七项的 XRT 堆分配中位数与 C 相同。检查、转换、借用和回调的开销仍然存在。

### 前一批单帧验收

每端先对原版 Core 和配套 SDK 各执行上游五组离线测试。批次与投递测试也会运行部分会话用例。另在 xlang 中运行示例、三个契约和一个独立 C 对照。每端源码 JIT 与独立 AOT 共 18 次，安装版含宿主拒绝用例共 57 次，静态与动态独立程序另复跑 288 次。六个共享库组合各调用两次后确认实际卸载。每端包含 45 份编译输入记录。三个包均从隔离归档恢复，尚未正式发布。

[基准](../lib/bindings/xtp/bench/workload.xl)与[手写 C](../lib/bindings/xtp/bench/reference.c)在同一独立程序内调用同版实现。四项负载分别测量单帧长度、表编码、解码及解码后查找。每项、每种链接方式交替运行 11 对进程，每个进程测首次和 1,000 次热调用。首调不含加载、宿主绑定与准备输入。编码两项键值表时，手写 C 已准备好描述符，xlang 会固定两列输入，逐项读取并组装临时描述符，额外分配并释放一次。其他三项的 XRT 堆分配计数均为零。外部错误检查、结构转换和缓冲区访问仍有成本。

在全新的隔离安装目录运行以下检查。`$root` 指向其中的 `extlibs`，`$sdk` 为配套头文件目录，`$sourceXl` 指向未安装三个包的同版编译器。

```powershell
New-Item -ItemType Directory -Path $root -Force | Out-Null
python -B tools/stage_xws_native.py --sdk $sdk --package-root $root --out "$out/build-xws"
foreach ($name in "xrudp", "xtp") {
    python -B "tools/stage_${name}_native.py" --sdk $sdk --host-include $sdk --xrt D:/GIT/xrt --package-root $root --out "$out/build-$name"
}
python -B tools/check_xtp.py --source --xl $sourceXl --out "$out/source-xtp"
python -B tools/check_xtp.py --xl $xl --out "$out/installed-xtp"
foreach ($linkage in "static", "dynamic") {
    python -B tools/check_xtp_bench.py --xl $xl --linkage $linkage --pairs 11 --warm 1000 --out "$out/bench-xtp-$linkage"
}
python -B -m unittest discover -s tools -p test_check_xtp.py
```

## xssh 原生接口和线格式

[线格式回执](../dev/release-materials/provenance/xrt-xssh-wire-candidate-20261215.json)核对本地 `248ccbf0`、远端 `d6c5d485` 和锁定版本的产品树、声明头、实现头、清单及许可证。Windows 和 Linux 使用各自的 XRT 2.0.0 SDK，另用 `7ffda61d` 的 XRT 2.1.0 做独立对照。仓库中的[候选包](../lib/bindings/xssh/README.md)保留上游实现原始字节。Windows 本机原有包仍在生成目录里，仓库内使用旧 API 的 4 个学习示例和 1 个用例随包替换迁移。

- 两端两种核心头均校验 586 个函数、148 个记录和枚举、669 个字段、4 个别名、7 个回调、26 个回调字段、188 个宏名和 263 个枚举值。两个分支分别声明了 `XSSH_MSG_USERAUTH_SUCCESS`，逐一核对条件和值。静态归档将 2 个内部函数限制在目标文件内。动态库导出 586 个上游函数和 1 个绑定入口，要求 102 个宿主符号。
- `WireReader`、`WireWriter`、`NameList` 和 `Banner` 以 42 个方法签名映射 31 个函数，另有 12 个常量。5 个名称校验和查询直接调用原函数。其余接口在栈上重建当次借用状态或将返回视图转成范围。输入所有权留在调用者一侧，游标随结果返回。读取失败可从原位置重试。4 个示例依次演示名称匹配、标识行补齐、带 NUL 的字段往返和负整数编码。
- 每端从归档恢复 21 个文件并核对 63 份编译输入。7 个契约和 4 个示例完成 22 次源码执行、69 次安装包执行及 352 次独立进程复跑。14 组共享模块各调用两次并检查卸载。上游线格式测试含 10 个测试函数，通过独立 GCC 及两种链接模式的 JIT 和独立 AOT。每端通过 74 项绑定与打包检查、21 项通用检查。编译器逐项拒绝 586 个错误返回类型和 5 个字段、回调或常量反例。15 个 xlang 反例中，14 个在语义检查时拒绝，访问标量游标的 `Source` 成员在生成中间表示时报错。
- [xlang](../lib/bindings/xssh/bench/wire.xl) 与[手写 C](../lib/bindings/xssh/bench/reference.c)使用相同的已安装提供者。交替运行 11 对独立进程。表中为首次操作 → 1,000 次热态均值的中位数，单位为微秒每次，顺序为 C/xlang。进程启动和准备固定输入在计时外。计入循环、状态和结果检查、借用、字段投影和实际原生操作。

| 操作 | Windows 静态 | Windows 动态 | Linux 静态 | Linux 动态 | 分配 C/xlang |
|---|---|---|---|---|---|
| 从 bytes 读字段 | 0.5/2.7 → 0.014/0.174 | 2.9/5.5 → 0.014/0.165 | 0.2/0.6 → 0.016/0.115 | 1.8/1.3 → 0.017/0.155 | 0/0 |
| 从 Buffer 读字段 | 0.5/5.5 → 0.014/1.225 | 3.4/8.6 → 0.015/1.184 | 0.2/1.2 → 0.017/0.461 | 1.2/2.9 → 0.017/1.203 | 0/0 |
| 复用 bytes 写字段 | 0.9/6.6 → 0.021/1.186 | 3.1/9.3 → 0.022/1.218 | 0.3/1.2 → 0.02/0.465 | 3.6/2.3 → 0.022/1.133 | 0/0 |
| 字面量写字段 | 0.6/12.7 → 0.02/2.527 | 3/13.2 → 0.021/2.385 | 0.3/1.8 → 0.02/0.794 | 2.2/5.2 → 0.022/2.291 | 0/1 |
| 截断读取 | 0.7/6.2 → 0.014/0.172 | 3.1/11.3 → 0.014/0.17 | 0.2/0.7 → 0.015/0.118 | 2.5/1.3 → 0.011/0.097 | 0/0 |
| 名称首选匹配 | 1.3/8.2 → 0.135/0.284 | 3.8/13 → 0.107/0.281 | 0.6/1.1 → 0.115/0.19 | 2.2/2.5 → 0.144/0.264 | 0/0 |
| 读取标识行 | 0.7/8.9 → 0.039/0.214 | 4.2/15.2 → 0.039/0.234 | 0.3/0.9 → 0.034/0.147 | 0.4/1.2 → 0.039/0.173 | 0/0 |
| 两个输入的预检 | 0.7/14.6 → 0.019/3.018 | 3/17.2 → 0.021/2.963 | 0.3/2.3 → 0.022/1.019 | 1.4/4.6 → 0.025/2.491 | 0/1 |
| 写负整数 | 1/16.6 → 0.023/1.279 | 3.4/16.1 → 0.024/1.314 | 0.3/1.4 → 0.024/0.267 | 1.4/1.7 → 0.023/0.882 | 0/0 |
| 初始化 Reader | 0.7/12 → 0.011/0.178 | 3.6/17.6 → 0.011/0.174 | 0.2/0.8 → 0.005/0.067 | 0.3/1 → 0.006/0.105 | 0/0 |

复用输入的读写没有增加堆分配。热态下 `Buffer` 读取用时仍明显高于手写 C，调用期间的缓冲区借用和释放需要单独分析。字节字面量构造、两个输入的描述数组各多一次分配。这里没有测量其余 555 个函数的语言开销。

### xssh 普通报文和随机填充

[普通报文回执](../dev/release-materials/provenance/xrt-xssh-packet-candidate-20261215.json)核对本地 `c9082e66` 和远端 `d6c5d485`。产品树、两个合并头、清单及许可证与锁定基线相同。独立 GCC 对照使用 `f01fa3c5` 的核心头。两端隔离候选现有 36 个函数、48 个方法签名、16 个常量、4 种记录或枚举和一个回调。7 个签名直接调用原生函数。

- [报文示例](../lib/bindings/xssh/examples/packet_dimensions.xl)从计量开始，再演示分段读取与同步填充。报文长度不含开头四字节。读取结果给出正文和填充相对原输入的偏移，不复制正文。失败时保留游标和序列号，成功时可选择按 32 位回绕或向原生函数传空指针禁用计数。
- [同步回调](../lib/bindings/xssh/include/xlang_xssh_packet.h)向原生栈上的填充区连续写入，累计写满后才能提交。传给回调的对象只能在当次调用中使用。验证短写、越界、拒绝、抛错、重入调整容量、借用释放与分配失败。普通报文的随机填充不提供加密和身份认证。
- 每端从归档恢复 26 个文件，复核 115 份编译输入。13 个契约与 7 个示例完成 40 次源码执行、123 次安装包执行和 640 次独立进程复跑。26 组共享模块各调用两次并卸载。上游三组测试共 16 个测试函数，在独立 GCC 与安装包静态和动态模式下通过。每端完成 82 项绑定检查和 26 项通用检查，拒绝 586 个错误函数类型、8 个其他 C 反例和 25 个 xlang 反例。
- [报文基准](../lib/bindings/xssh/bench/packet.xl)与[手写 C](../lib/bindings/xssh/bench/reference.c)共用同一安装包。11 对进程交替执行。表中为首次操作 → 1,000 次热态均值的中位数，单位为微秒每次，顺序为 C/xlang。进程启动及固定输入准备在计时外。

| 操作 | Windows 静态 | Windows 动态 | Linux 静态 | Linux 动态 | 分配 C/xlang |
|---|---|---|---|---|---|
| 报文尺寸 | 0.4/1.6 → 0.005/0.059 | 1.5/2.5 → 0.004/0.061 | 0.2/0.4 → 0.006/0.069 | 1.9/0.5 → 0.005/0.074 | 0/0 |
| 读取 bytes | 0.7/3.9 → 0.029/0.244 | 2.5/6.4 → 0.028/0.178 | 0.3/0.7 → 0.035/0.134 | 3.5/2.5 → 0.041/0.237 | 0/0 |
| 读取 Buffer | 0.6/8.3 → 0.03/0.909 | 3.6/14.7 → 0.03/1.171 | 0.3/1.8 → 0.035/0.52 | 4.7/4.2 → 0.044/1.028 | 0/0 |
| 复用填充回调 | 0.7/17.6 → 0.029/3.577 | 5.4/32.9 → 0.049/3.257 | 0.5/4 → 0.048/1.256 | 5.8/9.3 → 0.057/2.468 | 0/0 |
| 每次创建捕获闭包 | 0.9/25.5 → 0.054/6.387 | 4.5/36.3 → 0.03/7.724 | 0.5/5 → 0.048/1.836 | 5.4/12 → 0.057/4.703 | 0/3 |
| 写入空间不足 | 0.7/15.6 → 0.028/2.581 | 3.2/27 → 0.016/2.787 | 0.3/2.8 → 0.018/0.716 | 4.6/6.3 → 0.021/2.136 | 0/0 |
| 回调拒绝 | 0.7/18.1 → 0.036/2.336 | 5.4/33.2 → 0.035/2.969 | 0.3/3.6 → 0.021/0.954 | 3.6/6.9 → 0.025/2.439 | 0/0 |
| 系统填充 16 字节 | 587.5/595.1 → 0.107/1.304 | 523.4/501.4 → 0.065/0.822 | 17.4/20.8 → 0.042/0.374 | 21.9/22.8 → 0.057/0.851 | 0/0 |
| 系统填充写报文 | 589.9/615.4 → 0.14/1.366 | 575.7/537.9 → 0.143/0.903 | 17.1/19.8 → 0.057/0.392 | 25.3/26.4 → 0.086/0.992 | 0/0 |
| 不跟踪序列号 | 1.1/26.6 → 0.051/3.606 | 4.6/35.3 → 0.029/3.202 | 0.3/5.4 → 0.038/0.891 | 5.8/8.3 → 0.046/2.152 | 0/0 |

复用回调时两侧都将 8 字节填充复制到原生临时区，再由上游写入报文。xlang 还要借用输出、进入语言回调、检查追加边界和最终长度、转换结果并释放借用。每次新建捕获闭包增加 3 次分配。读取 Buffer 和进入回调在未观察到新增分配时仍有耗时差距。以上结果仅适用于隔离候选。

## XLLM 逐事件应答与工具循环

[双平台回执](../dev/release-materials/provenance/xrt-xllm-stream-events-candidate-20261216.json)覆盖模型 71 个函数和 103 个常量、会话 97 个独立函数和 69 个常量。[模型第 38 至 43 课](../lib/bindings/xllm/README.md#逐个读取应答事件)从离线正文过渡到本机 SSE。[会话第 57 课](../lib/bindings/xllm-session/README.md#观察多轮模型应答)复用本机服务，在执行工具前后各收到一次模型完成事件。

- `Client.start` 和 `Client.complete` 可订阅一次调用。会话的 `dispatchRequest`、`complete`、`send` 和两种 `runWithTools` 均可订阅。测试驱动转发请求时传递同一张回调表。省略订阅时保留原有行为。
- 读取事件先检查种类。过期视图和不匹配的联合体成员均被拒绝。文字按字节长度读取。实测两项工具可以共用同一块，依靠工具编号分别还原参数。当前回环样例中，响应头和增量在工作线程分发，完成事件由等待线程处理。注册应答正文钩子后，响应头仍在工作线程，解析推迟到等待线程。
- 回调返回 `false` 后，四种情形都得到取消诊断。离线 JSON 解析中途停止返回通用错误，离线完成及实时 SSE 的文字和完成事件停止返回取消。异步启动前三处原生分配逐一注入失败，在同一客户端重试，原生存活计数回到基线。额外压力测试覆盖提前关闭、回调环、实时交付、事件取消和网络请求取消，三种链接选择下各跑四项程序，每项 48 次。
- 两端分别验证 7 组新测试和 7 个新示例。模型和会话两包合计每端 772 次 JIT、770 次独立 AOT、2,628 次重跑和 89 组共享模块验证。独立分配测试各跑一次 JIT 和六次独立程序。XWORK 六包联验复用同一对模型产物，每端另有 30 次 JIT、29 次独立 AOT、18 次重跑和 3 组共享模块验证。当前为隔离验收，外部引擎、证书存储、完整 Future 访问、批量工具执行和正式交付仍待处理。

### 订阅模型事件的成本

两种链接方式下分别运行 111 项模型和 174 项会话场景。每项 11 对进程，交替运行手写 C 和 xlang。前九项使用相同固定正文，重复 1,000 次。后四项包含本机网络、工作线程和 SSE 解析，重复 5 次，最后一项含两轮请求。表格给出各平台和链接方式的单次耗时中位数范围，单位为微秒。额外分配是从 xlang 的 XRT 分配中位数减去配对的 C 中位数，合并首次及重复范围。网络项含调度波动。

| 场景 | 首次 C | 首次 xlang | 重复 C | 重复 xlang | 额外分配 |
| --- | ---: | ---: | ---: | ---: | ---: |
| 接收但不读字段 | 62.7000 至 180.8000 | 85.3000 至 221.2000 | 16.4635 至 58.9308 | 23.9247 至 91.6527 | 6 |
| 读取字节长度 | 53.7000 至 154.9000 | 82.3000 至 230.0000 | 14.7749 至 52.2893 | 22.8810 至 85.6070 | 6 |
| 读取正文 | 57.5000 至 167.6000 | 84.6000 至 199.9000 | 13.4980 至 55.4748 | 26.9963 至 93.6367 | 8 |
| 读取用量 | 56.9000 至 176.7000 | 87.5000 至 200.0000 | 16.0292 至 54.3086 | 26.7546 至 89.9546 | 6 |
| 读取两项工具参数 | 92.8000 至 195.0000 | 109.3000 至 264.3000 | 24.8789 至 80.5728 | 37.1775 至 116.1843 | 10 |
| 异步启动并等待 | 64.6000 至 135.9000 | 81.1000 至 181.4000 | 14.8902 至 54.6154 | 31.1027 至 94.2816 | 9 |
| 解析中停止 | 68.5000 至 150.3000 | 99.7000 至 204.3000 | 16.7784 至 55.8927 | 25.1629 至 81.8883 | 6 |
| 完成时停止 | 68.5000 至 160.6000 | 87.3000 至 222.9000 | 16.9811 至 56.2775 | 28.6113 至 88.2322 | 6 |
| 启动后直接关闭 | 21.5000 至 45.1000 | 40.1000 至 73.9000 | 2.6893 至 6.4740 | 9.4016 至 20.6388 | 6 |
| 会话分派请求 | 1649.8000 至 15019.6000 | 1689.8000 至 15822.8000 | 1492.1200 至 14971.7000 | 1504.0800 至 14936.5400 | 7 |
| 会话补全 | 1646.9000 至 15328.8000 | 1693.7000 至 16187.8000 | 1453.3400 至 14920.7800 | 1496.6000 至 14975.8000 | 7 |
| 会话发送并记录 | 1677.0000 至 14888.2000 | 1677.6000 至 16197.3000 | 1495.5800 至 15156.3200 | 1516.4600 至 14953.6000 | 8 至 15 |
| 两轮工具调用 | 3135.3000 至 19644.7000 | 3213.4000 至 31708.8000 | 2943.6602 至 30873.7200 | 2994.4200 至 30982.4200 | 20 |

- 事件占 56 字节，回调期间借用。回调表占 16 字节。普通异步调用管理记录为 32 字节，订阅时为 64 字节。增加的记录在启动前保留一份回调引用，由对象跟踪。启动失败回滚，成功时在原生销毁并等待传输结束后释放。同步调用借用编译器管理的回调到本次调用返回。
- 还要计入回调和捕获状态管理、切入工作线程、视图检查和失效、错误保存、文字校验与复制、工具参数的字符串扫描。用量按值复制 48 字节。固定应答的回放还包含正文钩子成本。未达到零额外开销。
- 两边的私有分配计数对照覆盖 99 项模型和 163 项会话场景。成功的固定正文回放在有无事件、读取长度、文字或用量以及等待完成时，每次模型库内累计申请字节数在 Windows 为 10,437，在 Linux 为 10,597，各自与手写 C 一致。原生调用结构在两端为 9,104 和 9,264 字节。独立核验按平台记录所用分配库、头文件、编译器和实际装入的模块。

## XLLM 单次调用钩子

[双平台回执](../dev/release-materials/provenance/xrt-xllm-client-hooks-candidate-20261216.json)覆盖模型库 71 个函数和 96 个常量，以及会话库 97 个独立函数和 69 个常量。[第 33 至 37 课](../lib/bindings/xllm/README.md#单次模型调用的钩子)演示发送前回放、请求副本、工具过滤、拒绝应答和默认设置。函数计数只表示有语言入口。逐事件回调、外部引擎、证书存储、完整的 Future 访问和会话批量工具执行等仍待覆盖。

- 新程序用 `Request.setHooks`。客户端的兼容入口遵守上游弃用标记。请求指定表时整张覆盖默认表。六种回调分别接收请求副本、请求正文、重试诊断、应答正文、工具或最终应答。回调视图返回后失效。请求读写期间拒绝通过捕获的原对象重新进入。
- 允许调用期间替换默认设置。正在执行的调用持续使用原表，重试保持同一组回调，已启动的异步调用在等待时仍持有自己的表。分支和接收转交的会话分别持有客户端。活动的会话分派期间禁止替换该会话的客户端。快照成功重建请求时释放旧表。
- 本机 HTTP 429 分别验证继续重试和拒绝。拒绝后仍返回限流诊断。工具回调拒绝当前条目后其余工具重新编号。拒绝请求、请求正文、应答正文和最终应答分别验证钩子错误。多次替换正文时由模型库分配，旧输入交给上游处理，中间版本由适配代码释放。应答汇总文字和已经生成的块可以不同。
- 两端各验证 9 组新合同和 5 个新范例。双回调注册在请求和客户端各验证 9 处分配失败后旧表可用。另覆盖部分保留失败、嵌套改绑、正文及工具和汇总文字写入失败后重试、引用环卸载。私有分配器程序各跑 1 次 JIT 和 6 次独立程序。

模型及会话候选在两端各通过 716 次 JIT、714 次独立 AOT、2,376 次额外重跑和 82 组共享模块静态与动态链接验证。XWORK 使用相同模型产物重建六包环境，另有 30 次 JIT、29 次独立 AOT、18 次重跑和 3 组共享模块。均为隔离运行树，尚未正式交付。

### 调用钩子的成本

共 102 项模型、170 项会话场景。每种链接模式各跑 11 对交替进程，每个新场景记录首次以及重复 1,000 次的单次中位数。下表列出两平台和两种链接方式下中位数的范围，单位为微秒。额外分配按同组 xlang 与手写 C 的 XRT 分配中位数之差计算，合并首次和重复的范围。

| 场景 | 首次 C | 首次 xlang | 重复 C | 重复 xlang | 额外分配 |
| --- | ---: | ---: | ---: | ---: | ---: |
| 请求装卸正文钩子 | 0.1000 至 0.2000 | 8.2000 至 34.3000 | 0.0033 至 0.0038 | 3.2425 至 12.7833 | 6 |
| 客户端装卸正文钩子 | 0.2000 至 0.5000 | 9.8000 至 36.3000 | 0.0382 至 0.1208 | 3.3227 至 12.6927 | 6 |
| 请求装卸全部六种 | 0.1000 至 0.2000 | 20.4000 至 71.1000 | 0.0032 至 0.0035 | 9.6377 至 35.3838 | 21 |
| 拒绝请求副本 | 3.2000 至 13.2000 | 16.8000 至 57.4000 | 0.3739 至 0.8044 | 4.6455 至 14.2120 | 3 |
| 拒绝请求正文 | 7.1000 至 19.7000 | 24.0000 至 53.8000 | 0.5846 至 1.0760 | 5.7629 至 14.6858 | 3 |
| 发送前拒绝 | 18.4000 至 37.0000 | 35.3000 至 71.1000 | 1.9509 至 3.9962 | 6.3404 至 17.7580 | 3 |
| 同步回放 | 51.4000 至 163.9000 | 78.7000 至 190.8000 | 14.4011 至 58.0419 | 19.8093 至 71.0887 | 4 |
| 异步启动并等待 | 61.6000 至 151.0000 | 79.1000 至 194.7000 | 14.4023 至 53.3887 | 24.1105 至 80.8925 | 7 |
| 丢弃一项工具 | 77.2000 至 215.0000 | 89.4000 至 254.5000 | 23.5086 至 88.0405 | 30.8549 至 109.5908 | 4 |
| 改写请求和应答 | 58.7000 至 154.7000 | 100.8000 至 207.2000 | 15.2729 至 52.9654 | 25.9272 至 78.3059 | 6 |
| 客户端默认回放 | 58.6000 至 152.5000 | 77.8000 至 180.7000 | 14.1080 至 53.3828 | 19.2599 至 72.5369 | 4 |
| 在回调中清空默认表 | 59.4000 至 170.6000 | 88.8000 至 261.6000 | 15.1628 至 55.1196 | 27.7150 至 92.1918 | 14 |

独立计数覆盖模型库 90 项和会话库 163 项。模型库同步和异步回放每次累计申请的字节数在 Windows 为 10,437，在 Linux 为 10,597，各自与手写 C 一致。七项涉及原生调用的场景相差 160 字节。两端通过 JIT 和独立程序实测，原生调用结构占 9,104 和 9,264 字节，均与分配记录吻合。两个互斥量合计相差 144 字节，其余 16 字节来自两组 C 的 `long` 字段及对齐。C 对照在计时区外准备静态表，测请求注册时强制保留两次指针写入。计时版 C 使用上游范例同样的正文分配方式。核对了两种链接方式的程序和动态库在 Windows 都从 msvcrt 导入分配与释放，Linux 都使用相同的 glibc 符号版本。私有计数版把手写 C 的两处分配改为同版本上游分配入口。

- 原生表占 72 字节。适配层保留普通表的记录共 120 字节，含正文钩子的记录共 192 字节，另有编译器管理的回调组和捕获对象。普通表直接调用回调。涉及正文时，全表共享一个用户指针，保留原表并转发已注册的各个阶段。正文回调使用 56 字节栈记录，两次复制 48 字节字段。写入替换文本另有长度检查、NUL 检查和内容复制。
- 客户端和调用的管理记录分别从 16 和 24 字节增至 32 字节。同步分派使用 32 字节栈记录，未安装钩子时也有登记和清理。每个客户端持有者独立保留并追踪一份默认回调引用，更换默认值时工作量随持有者数增长。活动调用保留被换下的引用至最外层返回，异步调用另存快照至销毁。还需计算上游配置锁、引用变更、视图检查、借用文本转独立字符串和清理时的错误保存。未达到零额外开销。

## XLLM Session 离线测试驱动

[双平台回执](../dev/release-materials/provenance/xrt-xllm-session-test-call-candidate-20261216.json)覆盖 97/97 个会话函数和 69 个常量。[第 53 至 56 课](../lib/bindings/xllm-session/README.md#不依赖模型服务的测试)演示固定回答、超时重试、转交驱动和两轮工具调用。函数计数只表示提供了语言入口。会话调用暂不订阅模型流事件，工具执行保持串行，测试应答构造器只接受文字、推理文字和普通助手工具调用。模型客户端的默认钩子另计。

- `openForTest` 及 `setTestCall` 使用原签名顺序的类型化回调。测试驱动优先，移除后恢复已绑定的客户端。分支和驱动转交各保留所需的客户端及回调。改绑共享记录中的客户端时单独复制一份记录。确认父会话被回调改绑、移除测试驱动并关闭后，子会话还能用原测试函数和原客户端。检查点不保存这两项。
- 回调只能在执行期间访问请求、流回调表、应答槽和诊断。可以按需复制输入消息。成功时由调用方接收上游应答。模型库分配和销毁合成应答，使用精确的工具槽数。写入失败时保留旧值。也可以把请求转发到现有客户端。验证了本机回环、独立脚本驱动的工具循环、异常清理、失效视图和回调捕获环。
- 创建阶段逐项测试一次会话库和七次 XRT 分配失败，注册替换五次，分支改绑一次，输入消息复制一次，带两个工具的应答构造十次，文字替换一次。调度阶段另测两次模型库和八次 XRT 分配失败。检查重试结果、客户端引用及两库最终存活数。
- 每端双包 660 次 JIT、658 次独立验证和 2124 次复跑。六包联验另有 30 次 JIT、29 次独立验证和 18 次复跑。76 组共享库程序各验证静态和动态链接、重复调用及卸载。另有八组上游测试、两组故障程序各一次 JIT 和六次独立验证，以及 144 次取消演练。

### 测试驱动的注册和调度成本

每端 170 项会话和 90 项模型场景各测两种链接，每项交替运行 11 对进程。表中为静态链接热路径中位数，单位为微秒。每轮 1000 次，本机回环为 5 次。最后一列汇总两端两种链接首次和重复调用的分配次数差。回环含工作线程和网络波动。合成应答两行的 C 代码也使用模型库的应答构造器，下面另列独立 C 对照。

| 操作 | Windows C | Windows xlang | Linux C | Linux xlang | 每次额外 XRT 分配 |
| --- | ---: | ---: | ---: | ---: | ---: |
| 创建并关闭 | 0.3538 | 12.8527 | 0.2495 | 5.4940 | 7 |
| 安装和移除 | 0.0078 | 7.7230 | 0.0060 | 2.7365 | 5 |
| 交替替换 | 0.0072 | 8.2848 | 0.0067 | 1.8579 | 5 |
| 转发和移除 | 0.0106 | 1.3623 | 0.0083 | 0.7911 | 0 |
| 继承驱动的分支 | 0.4006 | 7.8935 | 0.3094 | 2.3507 | 2 |
| 分支改绑客户端 | 0.4501 | 11.1112 | 0.2563 | 2.9591 | 3 |
| 忙时拒绝更换 | 0.0084 | 7.0411 | 0.0074 | 1.5112 | 5 |
| 返回超时 | 0.1076 | 12.0343 | 0.1220 | 3.9642 | 3 |
| 读取问题并写诊断 | 0.1281 | 16.8901 | 0.1280 | 5.0464 | 6 |
| 根据历史调用后超时 | 0.4908 | 12.2057 | 0.2998 | 4.0643 | 3 |
| 写问题后超时并清空 | 0.7849 | 13.3657 | 0.6983 | 5.1867 | 4 |
| 合成普通应答 | 0.3229 | 20.6513 | 0.1780 | 8.0312 | 8 |
| 合成工具调用 | 0.4324 | 22.5677 | 0.2289 | 6.9289 | 7 |
| 转发到本机客户端 | 15114.1400 | 15158.7200 | 1473.7202 | 1480.8600 | 6.8 至 7 |

独立计数覆盖 163 项会话和 78 项模型场景。另在同版本模型库的私有测试程序中，以手写 C 直接分配应答和复制字段。两端每种应答各测 11 对进程。下表为每次调用的时间中位数，单位为微秒，包含测试计数器的影响。

| 系统和应答 | 首次 C | 首次 xlang | 重复 C | 重复 xlang |
| --- | ---: | ---: | ---: | ---: |
| Windows 文字 | 5.0000 | 87.8000 | 0.4751 | 28.3614 |
| Windows 工具 | 7.4000 | 81.9000 | 0.8045 | 27.3277 |
| Linux 文字 | 1.4000 | 28.1000 | 0.2258 | 8.4485 |
| Linux 工具 | 1.9000 | 25.0000 | 0.3157 | 8.6342 |

两端合成文字和工具应答分别申请 558 和 587 字节模型内存，与独立手写 C 的分配、扩容、释放和存活块变化相同。应答结构占 552 字节。语言侧分别另有 8 和 7 次 XRT 分配。驱动记录占 64 字节，分支暂存的引用从 24 字节增到 32 字节。按需复制记录、保留回调快照、追踪引用、检查视图、保存错误、读取文字和写入诊断也有成本。未达到零额外开销。

## XLLM Session 压缩策略

[双平台回执](../dev/release-materials/provenance/xrt-xllm-session-strategy-candidate-20261216.json)覆盖 95/97 个会话函数和 69 个常量。[第 49 至 52 课](../lib/bindings/xllm-session/README.md#定制压缩策略)依次演示暂缓压缩、选择完整轮次、改写提示和离线生成摘要。待接的两个会话函数为 `xllmSessionCreateForTest` 与 `xllmSessionSetTestCall`。已公开的串行工具循环仍有限制。

- `Session.setCompactionOps` 一次替换整组策略，七个回调共用一份环境。可以在回调内通过 `CompactionDefaults.get()` 调用上游默认实现。决策只在压力达标后发生。规划器决定完整轮次的范围及拆分前缀。序列化和提示阶段由原生库分配输出。没有自定义生成器时，自动压缩需要已绑定的客户端。自定义评估前清空质量记录。提交通知只做观察。
- 上游 C 与语言侧都复现了两个细节。规划返回 `false` 却留下合法切点时仍可能生成计划。评估返回 `false` 时提交失败，诊断码可以为 0。检查操作结果、诊断及实际摘要代数。另测第二代摘要、空字节拒绝后旧值保留、输出更换、回调视图失效、捕获环、分支继承和回调重绑父会话。
- 两端曾在关闭带静态 C 摘要回调的会话时崩溃。接入层误把原生表当作带所有权的语言回调组。现在通过私有评估入口辨认接入层构造的表，另用带独立用户数据的 C 表验证关闭。注册阶段向内联闭包逐次注入 28 个 XRT 分配故障，每次均保留原回调。自动压缩阶段注入八个会话分配故障和七个 XRT 分配故障。提交通知分配失败时摘要已生效，其余故障清理后重试成功。
- 每端双包 612 次 JIT、610 次独立验证和 1908 次复跑。六包联验另有 30 次 JIT、29 次独立验证和 18 次复跑。68 组共享库程序各验证静态和动态链接、重复调用及卸载。另有八组上游测试、两组故障程序各一次 JIT 和六次独立验证，以及 144 次取消演练。

### 压缩策略的注册和执行成本

每端 156 项会话和 90 项模型场景各测两种链接，每项交替运行 11 对进程。表中为静态链接每轮 1000 次的热路径中位数，单位为微秒。最后一列汇总两端两种链接首次和重复调用的分配次数差。注册测试使用已定义的函数和提前创建的观察闭包。交替替换从一项开始，随后切换到七项。触发测试在计时前安装策略。手动提交和自动压缩都包含分支创建和关闭。自动压缩用同一原生序列化器产生确定的离线摘要，不含外部服务和自定义字符串写入。

| 操作 | Windows C | Windows xlang | Linux C | Linux xlang | 每次额外 XRT 分配 |
| --- | ---: | ---: | ---: | ---: | ---: |
| 读取默认表和两个空槽 | 0.0048 | 0.0066 | 0.0044 | 0.0067 | 0 |
| 移除空组 | 0.0051 | 1.2851 | 0.0037 | 0.6293 | 0 |
| 安装和移除规划回调 | 0.0092 | 11.5770 | 0.0111 | 4.0287 | 6 |
| 安装和移除七项 | 0.0055 | 30.2577 | 0.0121 | 9.5247 | 22 |
| 交替替换 | 0.0039 | 21.7579 | 0.0045 | 5.1708 | 6 至 14 |
| 压力达标后暂缓 | 0.0517 | 3.9915 | 0.0530 | 1.4657 | 1 |
| 指定完整轮次 | 0.9750 | 11.8062 | 1.0051 | 3.8770 | 2 |
| 委托默认序列化 | 1.1335 | 11.0983 | 0.9004 | 4.5640 | 2 |
| 委托默认提示 | 1.6711 | 10.9018 | 1.2076 | 5.3860 | 2 |
| 拒绝切点 | 0.2328 | 6.2452 | 0.2847 | 2.6452 | 2 |
| 手动评估和提交 | 3.2771 | 31.6923 | 1.7411 | 10.0129 | 6 |
| 自动压缩七阶段 | 3.0954 | 26.5516 | 3.5032 | 13.1207 | 3 |

独立计数覆盖 150 项会话和 78 项模型场景。两原生库在首次与重复调用中的分配、扩容、释放、累计申请字节和存活块变化与同版本手写 C 相同。一次自动压缩分支累计申请 10084 字节会话内存和 50 字节模型内存，均未计入 XRT。

C 借用栈上的策略表。语言侧每个策略组保留 144 字节，含 80 字节上游表、三个函数指针、32 字节所有权信息和共享计数。分支调用暂存的引用从 16 增至 24 字节。还有回调环境、持有和追踪、所有权更新、视图检查、输出清理与评估调用。自定义评估清空 64 字节报告。计算原生文字长度要扫描终止符，复制输入和读取输出还会分配并复制。写入自定义文字要检查内嵌零字节，在会话库申请正文长度加一字节，复制后释放旧值。未达到零额外开销。

## XLLM Session 渲染和事件钩子

[双平台回执](../dev/release-materials/provenance/xrt-xllm-session-hooks-candidate-20261216.json)覆盖 93/97 个会话函数和 67 个常量。[第 45 至 48 课](../lib/bindings/xllm-session/README.md#观察事件和调整请求)演示观察记录、改写工作消息、追加临时要求和分支继承。压缩策略和测试驱动还有四个函数。此处的钩子只针对会话，模型客户端的钩子仍待接入。

- `Session.setHooks` 一次替换整组，全部为空时移除。上游在 `fork` 返回之前就向子会话通知分支创建。提前保留原客户端和回调组，允许回调重新绑定父会话，失败时释放预留引用。每个会话跟踪一份回调所有权。另测回调捕获所属会话形成的引用环、子会话继承与独立移除，以及重复加载和卸载。
- 消息回调收到工作副本。摘要回调返回 `false` 只会省略这次摘要。末尾回调可以追加临时要求，不能通过捕获的请求对象重入。压缩事务在显式中止和销毁时都可能触发会话事件。回调期间拒绝关闭所属会话和重入关联事务。回调视图过期后不可读取。
- 同一会话连续三次生成不同摘要，原生序列化缓存使后两次请求沿用了首份摘要，两端均已复现。接入层在借用请求及工具循环中清除自定义摘要对应的前缀标记。用同一客户端检查三次 JSON 构造和两次本机回环请求，服务端收到的文字均为本次生成的内容。普通单一来源仍使用上游缓存。
- 安装回调时逐次注入 13 次 XRT 分配失败，渲染时向两库及 XRT 共注入六次故障，另逐次测试分支创建失败。上游配对检查分配失败时报告协议错误，保留已写入的一条消息。验证原回调仍可使用、返回码、部分结果、释放和重试。
- 每端双包 568 次 JIT、566 次独立验证和 1710 次复跑。六包联验另有 30 次 JIT、29 次独立验证和 18 次复跑。61 组共享库程序各测静态与动态链接、重复调用和卸载。另有八组上游测试、两组私有程序各一次 JIT 和六次独立验证，以及 144 次取消演练。

### 注册和触发钩子的成本

每端 144 项会话和 90 项模型场景各测两种链接，每项交替运行 11 对进程。表中为静态链接每轮 1000 次的热路径中位数，单位为微秒。最后一列汇总两端两种链接首次和重复调用的分配次数差。替换场景首次安装一个事件回调，之后交替安装一项或四项。触发场景提前安装好钩子。事件测试计入开启轮次、追加和清空，渲染测试计入请求构造和关闭。

| 操作 | Windows C | Windows xlang | Linux C | Linux xlang | 每次额外 XRT 分配 |
| --- | ---: | ---: | ---: | ---: | ---: |
| 移除空组 | 0.0028 | 1.0791 | 0.0071 | 0.3458 | 0 |
| 安装和移除事件钩子 | 0.0068 | 6.5853 | 0.0131 | 2.9626 | 4 |
| 安装和移除全部四项 | 0.0053 | 19.8407 | 0.0128 | 6.2535 | 13 |
| 交替替换 | 0.0051 | 11.8173 | 0.0098 | 4.6403 | 4 至 8.5 |
| 统计新增条目 | 0.4146 | 10.5220 | 0.3328 | 3.3330 | 2 |
| 读取事件统计快照 | 0.3681 | 12.2071 | 0.3800 | 5.4905 | 2 |
| 保留工作消息 | 0.6151 | 14.6388 | 0.3032 | 4.4890 | 4 |
| 跳过工作消息 | 0.4544 | 14.9604 | 0.2983 | 3.8032 | 4 |
| 改写工作消息 | 0.5155 | 14.6562 | 0.4356 | 5.5295 | 5 |
| 追加临时消息 | 0.3707 | 15.3343 | 0.3513 | 6.2463 | 5 |
| 拒绝最终请求 | 0.3597 | 12.1995 | 0.2264 | 4.7263 | 4 |
| 创建和关闭继承钩子的分支 | 0.6539 | 10.6885 | 0.6945 | 4.2900 | 2 |

独立计数覆盖 138 项会话和 78 项模型场景。两个原生库的分配、扩容、释放、累计申请字节与存活块变化均和同版本手写 C 相同。保留一条工作消息时，会话库累计申请 385 字节，模型库申请 714 字节。改写后分别为 385 和 723 字节。这些数字未计入 XRT 分配。

手写 C 直接借用栈上的回调表。语言侧保留一份 96 字节记录，包含 56 字节回调表、32 字节所有权信息和共享计数。分支另暂存 16 字节引用。还有分组回调环境、引用增减、所有权跟踪和更新、回调视图、状态检查及文字复制成本。事件统计按需复制 176 字节，C 可直接读原快照。请求管理结构从 256 增至 264 字节，每次调用的临时存储从 1 增至 8 字节。压缩事务每次调用也有 1 字节临时存储和重入检查。自定义摘要可能增加重新序列化成本，表中渲染测试未计入发送。没有达到零额外开销。

## XLLM Session 工具循环

[双平台回执](../dev/release-materials/provenance/xrt-xllm-session-rounds-candidate-20261216.json)覆盖 92/97 个会话函数、45 个常量及同批模型包的 70/71 个函数和 96 个常量。[第 41 至 44 课](../lib/bindings/xllm-session/README.md#用工具完成多轮请求)从过期策略和工具声明失败开始，再演示回环模型请求工具、暂停及继续。当前只支持串行执行。批量工具执行和逐事件流回调有待验证。五个未接入的会话函数涉及压缩策略、钩子及测试驱动。

- `Session.runWithTools` 直接调用上游循环。问题为 `null` 时先处理待执行调用，再检查下一轮的取消和截止时间。工具有外部影响时先检查上下文。轮次回调可以在执行前暂停，恢复后只统计后半段。达到轮数上限时已完成的工具会留在历史中，恢复无需重做。
- 原生 C 对照复现了一个容易漏掉的返回组合。工具列表回调返回 `false` 时，结果码为 0，诊断码为 9，已提交的问题仍在历史中。语言侧保留这三个值。传输中断时另存底层诊断。执行回调返回 `false` 会保留待处理项。返回 `true` 并设置 `success = false` 会把失败结果交给模型。
- 验证六种回调视图过期、回调中写入受限、空串与空指针、取消、提前断开、文本与图片替换、二进制零字节和重试。另向待处理数组、模型分配和 XRT 分配共注入 30 次故障。共享库验收最初拒绝引用同级测试，四个测试已改为复用随包安装的课程函数。只统计修正后通过的结果。
- 每端双包 520 次 JIT、518 次独立验证和 1494 次复跑，六包联验另有 30 次 JIT、29 次独立验证和 18 次复跑。53 组共享库程序各测静态与动态链接、重复调用和卸载。另有八组上游测试、两组私有程序各一次 JIT 和六次独立验证，以及 144 次取消演练。

### 工具回调的成本

每端 132 项会话和 90 项模型场景各测两种链接，每项交替运行 11 对进程。表中列出静态链接的热路径中位数，单位为微秒。最后一列汇总两端两种链接首次及重复调用的分配次数差。前八项每轮重复 1000 次。最后两项每轮重复五次，包含本机回环通信与调度。预建客户端和会话，计入本次提交、结果检查、关闭和清空。待处理场景先写入一次工具调用，再用已过期的截止时间阻止下一次模型请求。

| 操作 | Windows C | Windows xlang | Linux C | Linux xlang | 每次额外 XRT 分配 |
| --- | ---: | ---: | ---: | ---: | ---: |
| 默认策略 | 0.0024 | 7.5650 | 0.0021 | 2.0801 | 3 |
| 没有驱动 | 0.1661 | 15.1811 | 0.1537 | 5.0023 | 7 |
| 恢复空历史 | 0.1987 | 13.6695 | 0.2002 | 4.4441 | 6 |
| 提交后到期 | 0.4568 | 17.0843 | 0.4337 | 6.2714 | 7 |
| 工具列表失败 | 0.7546 | 18.9154 | 0.5270 | 5.6065 | 7 |
| 工具拒绝执行 | 0.8647 | 18.1517 | 0.5263 | 6.6587 | 7 |
| 处理待执行项并返回文本 | 1.1441 | 20.8804 | 0.7811 | 8.4432 | 9 |
| 附加图片 | 1.7465 | 22.7631 | 1.0118 | 9.0889 | 12 |
| 两轮模型请求 | 30881.4200 | 30735.7600 | 3067.4400 | 3084.7400 | 15.8 至 23 |
| 暂停后继续 | 30819.3200 | 30714.3200 | 3117.3400 | 3157.2800 | 25 |

独立计数覆盖 126 项会话和 78 项模型场景。两个原生库的分配、扩容、释放、累计申请字节与存活块变化均和同版本手写 C 相同。待执行项用到 24 字节临时记录，首次提交保留 3840 字节的历史容量。文本和附图场景的模型库分别累计申请 142 和 703 字节。以上未计入 XRT 分配。

策略占 64 字节，原生汇总占 88 字节，附加状态和传输诊断后的管理结构占 104 字节。接入层传入 64 字节参数记录，栈上保存 32 字节临时状态并初始化 56 字节执行器，按需复制策略或初始化默认值。桥接另有受检查的对象和回调作用域、回调前后的会话保护、参数视图、诊断和清理成本。手写 C 可直接返回长期有效的字面量。语言回调需要确保结果在回调结束后仍有效，会扫描并复制文本，复制图片和媒体类型，替换、再次执行或循环退出时释放。没有达到零额外开销。

## XLLM Session 借用请求

[双平台回执](../dev/release-materials/provenance/xrt-xllm-session-borrow-candidate-20261216.json)记录 89/97 个会话函数、45 个常量及同批模型包。[第 38 至 40 课](../lib/bindings/xllm-session/README.md#借用还是复制)对比借用、复制与快照替换。自定义回调、测试驱动和工具循环还有八个函数待接入。

- `buildRequestView` 在已初始化的请求后追加消息。普通消息借用正文，摘要和裁剪结果可能由请求独立持有。保持所有来源会话存活且不变。每次访问先在创建线程检查来源、渲染代数、轮次和条目数。普通同轮追加只改变条目数，单独检查渲染代数会漏掉这种情况。这些检查无法覆盖全部状态变化，今后提供可重入回调时还需复核。
- 同一会话连续序列化不同的请求前缀时，两端都复现了前置消息丢失。上游缓存键只描述会话。向非空请求成功追加视图时接入层会清除组合请求上的三个缓存字段，之后重新序列化完整消息。空请求直接借用单个会话仍可使用上游缓存。保留上游文件原样。
- 分别让借用记录、首次消息数组和位图、两次扩容分配失败。扩容失败时保留前八条消息，逐项比较正文地址、借用标志和诊断，失效后可直接关闭。快照替换成功才释放借用，替换失败保留原请求。另测多来源及重复借用、关闭、清空、截断、同轮追加、文件记录、请求别名、同步调度和异步启动后关闭来源。
- 只使用文本估算时，独立编译和共享库加载最初缺少外部对象管理符号。包清单现列出五项运行时依赖，并在两个链接变体中检查。中断或失败的候选未计入。每端双包 476 次 JIT、474 次独立验证和 1296 次复跑，六包联验另有 30 次 JIT、29 次独立验证和 18 次复跑。46 组共享库程序各测静态和动态链接、重复调用与卸载。另有八组上游测试、两组私有程序各一次 JIT 和六次独立验证，以及 144 次取消演练。

### 借用与复制的成本

每端 122 项会话场景和 90 项模型场景各测两种链接，每项交替启动 11 对进程。以下为静态链接每轮 1000 次的热路径中位数，单位为微秒。最后一列汇总两端两种链接首次和热路径的分配次数差。准备来源和快照后开始计时，构造场景包含请求初始化、检查及关闭，读取场景复用已构造的请求。

| 操作 | Windows C | Windows xlang | Linux C | Linux xlang | 每次额外 XRT 分配 |
| --- | ---: | ---: | ---: | ---: | ---: |
| 借用一条短消息 | 0.1954 | 9.8243 | 0.1624 | 3.0038 | 4 |
| 复制一条短消息 | 0.3911 | 9.1056 | 0.1681 | 2.5228 | 3 |
| 借用九条长消息 | 0.4826 | 12.3483 | 0.2777 | 2.7803 | 4 |
| 复制九条长消息 | 33.9058 | 43.1962 | 27.4324 | 30.1967 | 3 |
| 两次借用同一会话 | 0.4146 | 13.7382 | 0.2106 | 3.2664 | 4 |
| 分别借用两个会话 | 0.2579 | 11.8914 | 0.1898 | 3.3744 | 5 |
| 超出预算未能构造 | 0.2147 | 13.0641 | 0.2127 | 3.0193 | 4 |
| 借用后用快照替换 | 0.5043 | 10.5390 | 0.3255 | 3.5826 | 4 |
| 读取普通请求的记录数 | 0.0031 | 0.8543 | 0.0017 | 0.3070 | 0 |
| 读取单来源请求的记录数 | 0.0034 | 1.3856 | 0.0017 | 0.3926 | 0 |
| 读取双来源请求的记录数 | 0.0029 | 1.5333 | 0.0017 | 0.4719 | 0 |

独立计数覆盖 118 项会话及 78 项模型场景。两库的首次和热路径分配、扩容、释放、累计申请字节与存活块变化均和手写 C 相同。九条各 4096 字节的消息，借用时原生消息数组及位图累计申请 2136 字节，复制时为 38985 字节。只有一条短消息时分别为 712 和 708 字节。这里未计入 XRT 分配。

原生请求仍为 232 字节。语言侧的管理结构由 248 增至 256 字节。普通请求也会进入受检查的调用作用域。每个不同来源另需一条 64 字节记录、一次控制块固定与解除，以及所有权跟踪。建立借用时按来源查重，检查和释放成本随来源数增加。读取文字仍需扫描和复制。组合请求还可能重新序列化完整消息，上表的构造计时未计入序列化。桥接仍有额外开销。

## XLLM Session 客户端绑定和模型调度

[双平台回执](../dev/release-materials/provenance/xrt-xllm-session-driver-candidate-20261216.json)记录 88/97 个会话函数和 45 个常量。[第 32 至 37 课](../lib/bindings/xllm-session/README.md)演示未绑定时的失败、换绑、转发以及三种模型调用。流回调参数目前传空，已验证流式内容的最终组装。借用式请求、回调、测试驱动和工具循环还有九个函数待接入。

- 本机服务分别检查每个请求的模型名。换绑不影响先前的分支和已转发的目标。模型调用中拒绝换绑，失败时保留原客户端。验证不同预算的会话、持久化后恢复、再次绑定及过期截止时间。三个调用都返回模型库原有的 `Completion`。成功的应答可以在关闭会话和客户端后读取。
- 未绑定时 `send` 先写入用户消息，随后才报告缺少驱动。一次回环调用返回有效应答，但随后的自动摘要未通过质量检查。这时结果为成功，诊断保留摘要错误，历史仍有四条记录。单独重试压缩后只新增一代摘要，摘要用量为 193 个输入词元和 90 个输出词元。
- 逐项拒绝绑定时的一次原生分配和两次 XRT 分配、分支的两次原生分配、发送前的三次 XRT 分配。核对引用数、两库的存活块和重试。私有程序另测自动压缩的完整日志写入遇到刷新失败，关闭时保留待恢复状态，重放只有一代摘要。
- 本批使用当前上游在无测试回调时闲置的驱动数据指针保存客户端所有者。核对该字段的六处声明和使用。上游分支复制这个指针，转发会清掉它，转发成功后需重新关联。接入非空测试回调前必须复核这项依赖。恢复会话时不恢复驱动。
- 每端双包 440 次 JIT、438 次独立验证和 1134 次复跑。六包联验另有 30 次 JIT、29 次独立验证和 18 次复跑。40 组共享库程序验证静态及动态链接、两次调用和卸载。另有八组上游测试、两组私有程序各一次 JIT 和六次独立验证，以及 144 次模型调用取消。均为隔离的开发候选。

### 模型调度成本

每端 111 项会话场景和 90 项模型场景分别测两种链接，每项交替启动 11 对进程。下表为静态链接热路径中位数，单位为微秒。前 11 项每轮 1000 次，后三项使用回环服务，每轮 5 次。最后一列为两端两种链接首次和热路径的 XRT 分配次数差范围。

| 操作 | Windows C | Windows xlang | Linux C | Linux xlang | 每次额外 XRT 分配 |
| --- | ---: | ---: | ---: | ---: | ---: |
| 建立绑定会话并关闭 | 0.4018 | 6.3642 | 0.2238 | 2.5459 | 2 |
| 重复绑定同一客户端 | 0.0044 | 0.4564 | 0.0051 | 0.1803 | 0 |
| 换绑再切回 | 0.0048 | 0.8460 | 0.0062 | 0.3654 | 0 |
| 转发驱动再切回 | 0.0058 | 0.8696 | 0.0081 | 0.4006 | 0 |
| 拒绝转发未绑定的驱动 | 0.0043 | 0.4311 | 0.0062 | 0.2431 | 0 |
| 模型调用期间拒绝换绑 | 0.0040 | 0.4292 | 0.0040 | 0.2088 | 0 |
| 创建含一条消息的分支并关闭 | 0.6896 | 6.8840 | 0.5763 | 2.3876 | 2 |
| 无驱动时调度请求 | 0.1580 | 8.1031 | 0.1313 | 2.9416 | 3 |
| 无驱动时调用模型 | 0.2102 | 7.9755 | 0.1366 | 2.6096 | 3 |
| 无驱动时发送并清空 | 0.4427 | 8.8491 | 0.4477 | 3.2638 | 4 |
| 已过期的请求 | 0.3067 | 7.6995 | 0.3184 | 2.6708 | 3 |
| 本机调度调用者请求 | 14985.1600 | 15011.0000 | 1464.7600 | 1485.0800 | 3 至 11 |
| 本机渲染并调用 | 14936.1600 | 14955.1400 | 1473.8200 | 1470.2800 | 3 至 4 |
| 本机发送并清空 | 14976.4200 | 14972.1200 | 1470.2200 | 1486.8000 | 4 |

计时前创建客户端和请求。两侧都释放应答，发送后清空会话。独立单线程计数覆盖 107 个会话场景和 78 个模型场景。原生分配、扩容、释放、累计字节与存活块变化均与手写 C 一致。无驱动时发送并清空会保留一次 3840 字节的历史数组分配，关闭时释放。网络场景的时间与 XRT 分配统计包含服务线程和调度波动。

客户端的引用计数在创建线程上更新，分支和关闭需要读取驱动所有者。每次请求需要检查对象和状态，发送时需要检查字符串中的零字节。即使上游拒绝请求，语言侧仍要准备 24 字节的结果记录及其所有者。自动压缩路径额外检查活动事务和恢复状态，不能据此认定桥接成本为零。

## XLLM Session 压缩事务和摘要

[双平台回执](../dev/release-materials/provenance/xrt-xllm-session-compact-candidate-20261216.json)覆盖会话库的 82/97 个函数和 45 个常量。本批新增 14 个函数及一个字符串常量。[第 26 至 31 课](../lib/bindings/xllm-session/README.md)用两轮对话演示范围、预算、中止、评估、规范化和提交。剩余 15 个函数涉及借用式请求、模型驱动、回调和工具循环。有驱动时自动生成摘要的成功路径另验。

- 复核低于阈值、强制准备时没有安全范围、预算不足、错误的写入者、重复开始、中止及提交后的失效状态。没有驱动时，达到阈值可能触发钩子错误。缩短活跃历史后，代数可增加而摘要覆盖序号不变。
- 评估调用的返回值与报告中的通过标志分别检查。默认策略下源词元数字段为零。检查质量报告的十个字段以及不同输入长度。规范化返回的文本由分配它的原生模块释放。对已经通过、过短和分配失败的输入，上游都可能不返回文本且诊断码为零。
- 测试两个关闭顺序，核对先前的只读快照及提交后恢复的用量。短写回滚后再次提交，模拟完整写入但刷新失败。此时普通中止无法恢复旧状态，关闭事务时由扩展先解除活动关联，写入者保持待恢复。两种关闭顺序下重放都只生成一代摘要。
- 私有程序逐次拒绝计划的三处分配、规范化的两次扩容、提交时的一次文本复制以及两种工厂各两次 XRT 分配。核对原生存活计数及重试。原生清理辅助函数单独记录，不计入上游接口。
- 每端双包 400 次 JIT、398 次独立验证和 954 次复跑。六包联验另有 30 次 JIT、29 次独立验证和 18 次复跑。36 组共享库程序验证静态及动态链接、两次调用和卸载。另有八组上游测试、两组私有程序各一次 JIT 和六次独立验证，以及 144 次模型调用取消。开发候选均从隔离归档恢复。

### 压缩成本

每端 97 项会话场景和 90 项模型场景分别测两种链接，每项交替启动 11 对进程。新增 18 项每轮预备四条消息及另一分支的计划和规范化结果，计时包含首次及 1000 次热调用。下表列出静态链接的热路径中位数，单位为微秒。最后一列为两端两种链接首次和热路径的 XRT 分配次数差范围。

| 操作 | Windows C | Windows xlang | Linux C | Linux xlang | 每次额外 XRT 分配 |
| --- | ---: | ---: | ---: | ---: | ---: |
| 检查阈值并跳过 | 0.0567 | 0.6616 | 0.0607 | 0.2906 | 0 |
| 拒绝低于阈值的计划 | 0.1728 | 5.6606 | 0.1459 | 1.4535 | 2 |
| 拒绝超预算提示 | 1.4119 | 6.1989 | 0.7639 | 2.5162 | 2 |
| 准备并关闭计划 | 1.1975 | 9.1401 | 0.7678 | 2.7565 | 2 |
| 准备、开始并主动中止 | 1.7409 | 10.0019 | 1.1343 | 3.4983 | 2 |
| 读取估算词元数 | 0.0040 | 0.9433 | 0.0069 | 0.3552 | 0 |
| 读取提示并计字符 | 0.5058 | 3.5376 | 0.2906 | 1.3494 | 1 |
| 记录输入和输出用量 | 0.0049 | 0.3326 | 0.0086 | 0.1788 | 0 |
| 创建、读并关闭质量报告 | 0.0143 | 8.4407 | 0.0055 | 2.2548 | 3 |
| 评估缺少章节的草稿 | 1.9177 | 3.9475 | 0.4316 | 0.9546 | 0 |
| 补齐章节并关闭缓冲区 | 5.2036 | 13.6806 | 2.1049 | 5.0077 | 2 |
| 拒绝规范化短文本 | 0.2448 | 4.3687 | 0.2545 | 2.0147 | 3 |
| 读取规范化文本并计字符 | 1.1355 | 3.9336 | 0.4535 | 1.5429 | 1 |
| 直接评估规范化缓冲区 | 2.4727 | 4.5132 | 0.9719 | 1.7520 | 0 |
| 拒绝不合格的提交 | 1.9882 | 3.4461 | 0.5637 | 1.4442 | 0 |
| 分支、准备并提交缓冲区 | 6.1334 | 23.2926 | 2.7957 | 6.7905 | 4 |
| 分支、准备并提交已有字符串 | 4.8391 | 19.7454 | 2.6692 | 6.3889 | 4 |
| 分支并缩短活跃历史 | 1.4448 | 9.1643 | 0.9763 | 4.4955 | 2 |

私有计数覆盖 96 项会话场景，两端的原生申请、扩容、释放、累计字节和存活块变化均与手写 C 一致。计划和质量结构各占 64 字节。规范化经过两次扩容，累计请求 1536 字节。分支、准备、提交与关闭共在会话库申请 10546 字节，在模型库申请 50 字节。两种提交复用相同的原生内容，已有语言字符串在计时前取得。手写 C 同样把规范化缓冲区还给原分配模块，事务直接由上游销毁。

读提示或规范化文本时要复制字符串，传入语言字符串要检查内嵌零字节。直接传入规范化缓冲区省去这两个步骤，提交成功时会话仍会复制文本。创建所有者需要登记和失败回滚，关闭仍关联的事务要检查会话状态，调用也有检查、同步和诊断成本。

## XLLM Session 检查点、日志和内存恢复

[双平台回执](../dev/release-materials/provenance/xrt-xllm-session-store-candidate-20261216.json)记录会话库的 68/97 个函数和 44 个常量。本批新增 11 个接口，覆盖持久化格式 4 及恢复选项 ABI 1。[第 20 至 25 课](../lib/bindings/xllm-session/README.md)从保存与加载开始，再学习日志续写、增量恢复、字节输入、限制和取消。剩余 29 个函数，包括压缩、借用式请求、模型调度、回调和自动工具循环。

- 测试使用独立临时目录和真实文件。先只重放日志，再用检查点和后续记录恢复。文件入口会修剪不完整的日志尾部。内存入口拒绝相同输入，保持源字节不变。另测字节数、记录数、值数量、嵌套深度、内嵌零字节、过期截止时间和取消。初始配置和令牌只在调用期间借用。
- 在私有程序分别触发十个存储故障点。核对错误域、步骤、操作名、运行时错误码及系统码。短写后原日志和内存均未增加记录。完整写入后刷新失败，写入者进入待恢复状态。重新加载得到一条消息。检查点已成功保存但删除旧日志失败时，再次恢复仍只有一条消息。内存入口重放一条记录后取消，逐项确认它没有调用存储接口。
- 在同一输入逐次拒绝会话库 5 处和模型库 4 处分配，核对原生错误码和消息。前者返回内存不足，后者在手写 C 及语言侧均返回解析错误。语言工厂有两次前置 XRT 分配，失败时尚无模型诊断。对齐后逐项比较另外 177 个 XRT 故障位置，检查存活计数和重试。
- 每端双包 360 次 JIT、358 次独立验证和 774 次复跑，六包联验另有 30 次 JIT、29 次独立验证和 18 次复跑。32 组共享库程序验证静态与动态链接、两次调用和卸载。另有八组上游测试、两组私有分配程序各一次 JIT 和六次独立验证，以及 144 次模型调用取消。两端均从隔离归档解包验证。

### 持久化成本

每端 79 项会话场景和 90 项模型场景分别测两种链接，每项交替启动 11 对进程。表中为新增场景的静态链接热路径中位数，单位为微秒。前 11 项每轮 1000 次，后 6 项实测文件操作，每轮 5 次。最后一列为两端两种链接首次和热路径的 XRT 分配次数差范围。

| 操作 | Windows C | Windows xlang | Linux C | Linux xlang | 每次额外 XRT 分配 |
| --- | ---: | ---: | ---: | ---: | ---: |
| 创建选项并读默认深度 | 0.0038 | 6.6922 | 0.0053 | 2.7356 | 3 |
| 从空字节创建并关闭 | 0.4939 | 7.4199 | 0.3850 | 3.3765 | 2 |
| 从初始配置创建并关闭 | 0.5834 | 8.4572 | 0.3857 | 4.3442 | 2 |
| 从快照字节恢复并关闭 | 131.2962 | 152.1210 | 49.7149 | 56.1594 | 2 |
| 从快照和增量字节恢复并关闭 | 215.6946 | 225.4465 | 69.3923 | 83.8128 | 2 |
| 拒绝过大的输入 | 0.2714 | 5.2974 | 0.2212 | 2.6967 | 2 |
| 拒绝过期的截止时间 | 0.2843 | 5.5015 | 0.2583 | 2.4155 | 2 |
| 响应预先取消的令牌 | 0.2339 | 6.3204 | 0.2310 | 3.0164 | 2 |
| 拒绝不完整的日志尾部 | 0.8251 | 6.6267 | 0.5254 | 3.1399 | 2 |
| 读取日志路径并计字符 | 0.0673 | 1.5887 | 0.0408 | 0.7159 | 1 |
| 检查最近的持久化错误 | 0.0069 | 0.5857 | 0.0098 | 0.3269 | 0 |
| 保存到文件 | 59932.3400 | 65670.0200 | 118285.4378 | 120121.0402 | 0 |
| 从文件加载并关闭 | 194.8800 | 214.4200 | 57.1800 | 64.9600 | 2 |
| 从检查点及日志文件恢复并关闭 | 370.1400 | 387.9200 | 92.4600 | 90.1200 | 2 |
| 启用再关闭日志 | 17.1800 | 20.4800 | 4.4598 | 6.2400 | 0 |
| 请求稳定存储 | 13038.4000 | 11976.2000 | 43379.0790 | 51480.4386 | 0 |
| 追加一条消息再写检查点 | 116640.8600 | 112413.7200 | 281685.7026 | 252565.8820 | 0 |

计时前准备路径、字节输入、令牌和已有记录。追加并写检查点的循环每次多保存一条消息。文件耗时包含系统缓存与真实写盘延迟。独立计数覆盖 78 项会话场景，两端原生分配与手写 C 一致。恢复快照及两条增量记录时会话库共申请 8064 字节，模型库申请 26 字节。检查点循环中的五个新增消息存活块随会话关闭释放。

恢复选项占 72 字节。传入配置或取消令牌时需要局部配置副本，令牌还需受检查的句柄访问。路径传入需要检查零字节，取回的路径要复制。原生状态与 XRT 错误同时存在时，保留已填写的诊断。通过写入方法间接触发日志错误时，失败路径还会提取 3416 字节的诊断核对错误来源。对象登记、检查、同步、调用和回滚仍有成本。

## XLLM Session 只读快照

[双平台回执](../dev/release-materials/provenance/xrt-xllm-session-snapshot-candidate-20261216.json)记录会话库的 57/97 个函数及 43 个常量，含上游全部 14 个快照接口。[第 16 至 19 课](../lib/bindings/xllm-session/README.md)讲解状态固定、独立引用、请求替换和跨线程读取。剩余 40 项包括持久化、压缩、借用式请求、模型调度和自动工具循环。带内容的摘要仍需随压缩一起验证。

- 原会话只在创建线程上使用。快照持有独立数据，复用运行时现有的跨线程只读对象支持。两个工作线程先各自保留引用，主线程再关闭初始引用并允许它们读取。每个线程循环 64 次，独立保留、读取预算与统计、生成请求并释放。原会话随后追加和关闭。写入其他线程创建的统计对象会失败。
- 会话的 `buildRequest` 追加消息。快照的同名方法在成功时整体替换原请求，解除旧消息、工具和取消令牌的引用。预算溢出时仍可查看统计，两次请求失败都保留原文和错误，换用新快照后可正常替换。
- 私有测试逐一拒绝创建快照的会话库 11 处、模型库 6 处和 XRT 2 处分配，并检查原会话和存活块。单独模拟引用数饱和，验证返回空值并立即恢复原计数。另拒绝保留引用和复制配置各两处分配。替换请求时逐一拒绝模型库六处分配，核对原消息、工具、令牌、借用标记及引用计数，重试成功后再检查它们。
- 每端双包 324 次 JIT、322 次独立验证和 612 次复跑，六包联验另有 30 次 JIT、29 次独立验证和 18 次复跑。29 组共享库程序验证静态与动态链接、两次调用和卸载。另有八组上游测试、两组私有分配程序各一次 JIT 和六次独立验证，以及 144 次模型调用取消。两端均从隔离归档解包验证。

### 快照操作成本

每端 62 项会话场景和 90 项模型场景分别测两种链接，每项交替启动 11 对进程。下表列新增场景的静态链接热路径中位数，每轮 1000 次，单位为微秒。最后一列为两端两种链接、首次和热路径的 XRT 分配次数差范围。

| 操作 | Windows C | Windows xlang | Linux C | Linux xlang | 每次额外 XRT 分配 |
| --- | ---: | ---: | ---: | ---: | ---: |
| 创建快照并释放 | 2.4171 | 7.8667 | 1.0456 | 3.8228 | 2 |
| 保留一个引用并释放 | 0.0629 | 6.3821 | 0.0191 | 2.4966 | 2 |
| 读状态和轮次 | 0.0041 | 1.9265 | 0.0072 | 0.7397 | 0 |
| 填写预算 | 0.0035 | 0.6420 | 0.0039 | 0.3206 | 0 |
| 填写统计 | 0.0067 | 0.6465 | 0.0084 | 0.2983 | 0 |
| 取配置，C 借用两项文本 | 0.0079 | 1.8128 | 0.0076 | 0.6044 | 2 |
| 取配置，C 也复制文本 | 0.7355 | 1.4308 | 0.2824 | 0.6104 | 0 |
| 取末条消息角色 | 0.0049 | 0.2988 | 0.0088 | 0.2179 | 0 |
| 读空摘要 | 0.0089 | 1.2309 | 0.0111 | 0.4715 | 0 |
| 读待处理工具数 | 0.0080 | 0.9373 | 0.0087 | 0.3074 | 0 |
| 读工具名称并计字符 | 0.0312 | 0.9766 | 0.0195 | 0.4078 | 1 |
| 读文件路径并计字符 | 0.0270 | 0.8101 | 0.0126 | 0.4317 | 1 |
| 创建请求、替换内容并关闭 | 1.3209 | 11.4264 | 0.4990 | 4.4443 | 3 |
| 复用请求并替换内容 | 0.7581 | 2.6737 | 0.4543 | 1.3388 | 0 |
| 读取预算溢出的错误 | 0.1294 | 3.0806 | 0.1290 | 1.3363 | 0 |

首次和热路径各自准备三条消息、两项配置文本、一个待处理调用和两条路径。复用请求从一条已有消息开始，首次替换后持有三条消息，多出的五个原生存活块会在关闭目标时释放。该计时未附带旧借用或取消令牌，若有还需分别释放借用和更新所有权。按字段取回文本需要扫描和复制，检查对象、同步、调用、失败回滚和关闭均有成本。

独立单线程计数覆盖 61 项会话场景，首次与循环的两库原生分配与手写 C 一致。快照结构为 4184 字节。上述创建场景中会话库申请 11 次共 4276 字节，模型库申请 822 字节，含两次重分配。保留引用时上游只更新原子计数，语言侧需登记独立的所有权，仍有额外分配。

## XLLM Session 历史、分支和请求

[双平台回执](../dev/release-materials/provenance/xrt-xllm-session-ledger-candidate-20261216.json)记录会话库的 43/97 个函数和 43 个常量。[第 10 至 15 课](../lib/bindings/xllm-session/README.md)依次介绍替换系统提示、添加引用、记录文件、从一条消息分支、提交工具结果和反馈用量。仍缺 54 个函数，包括快照、持久化、压缩、模型调度和自动工具循环。摘要仅读取了尚未生成摘要时的返回值。

- 每次读取在同一次原生调用内检查位置并取回所需字段。文本和二进制结果可在关闭后使用。另核对末条消息、条目、摘要、文件记录和待处理调用五个结构的类型及顺序。测试区分原始历史和发给模型的内容，验证去重、按序号保留文件记录、回退和分支，拒绝拆开已完成的工具调用与结果。
- 本机回环返回输入 3、输出 2。接收响应后关闭原结果，再核对历史和用量。显式改为输入 423、输出 9、缓存命中 21，合计为 432。超出预算时检查构造失败和诊断。图文结果以三个字节验证中间的零字节未被截断。
- 复制两条用户消息及文件记录时逐次拒绝会话库八处、模型库两处及 XRT 两处分配。每次验证存活计数、原会话和重试。请求追加的第三处分配失败时目标已有一条消息，关闭后换新请求即可重试。源会话关闭后再次读取目标。
- 每端双包 296 次 JIT、294 次独立验证和 486 次复跑，六包联验另有 30 次 JIT、29 次独立验证和 18 次复跑。26 组共享库程序验证静态与动态链接、两次调用和卸载。另有八组上游测试、两组私有分配程序各一次 JIT 和六次独立验证，以及 144 次模型调用取消。候选均在隔离目录解包验证。

### 历史操作成本

每端 47 项会话场景和 90 项模型场景分别测两种链接，每项交替启动 11 对进程。下表列新增场景的静态链接热路径中位数，每轮 1000 次，单位为微秒。最后一列为两端两种链接首次和热路径的 XRT 分配次数差范围。

| 操作 | Windows C | Windows xlang | Linux C | Linux xlang | 每次额外 XRT 分配 |
| --- | ---: | ---: | ---: | ---: | ---: |
| 读条目序号 | 0.0128 | 0.4036 | 0.0125 | 0.2130 | 0 |
| 读文本并计字符 | 0.0392 | 1.0722 | 0.0132 | 0.2338 | 1 |
| 查不存在的条目 | 0.0126 | 1.0772 | 0.0133 | 0.4098 | 0 |
| 读工具参数并计字符 | 0.0346 | 1.0385 | 0.0233 | 0.3025 | 1 |
| 读系统提示并计字符 | 0.0352 | 1.7569 | 0.0202 | 0.6713 | 1 |
| 重复设置提示 | 0.0724 | 0.7247 | 0.0765 | 0.3768 | 0 |
| 读路径并计字符 | 0.0359 | 1.0412 | 0.0176 | 0.3764 | 1 |
| 重复登记两条路径 | 0.0363 | 0.8236 | 0.0316 | 0.4393 | 0 |
| 取末条角色 | 0.0105 | 0.4084 | 0.0124 | 0.1697 | 0 |
| 查空摘要 | 0.0106 | 1.0630 | 0.0099 | 0.3368 | 0 |
| 读待处理工具数 | 0.0194 | 1.0242 | 0.0196 | 0.4189 | 0 |
| 取工具名并计字符 | 0.0424 | 1.0546 | 0.0338 | 0.4143 | 1 |
| 更新用量 | 0.2172 | 0.6351 | 0.2107 | 0.2978 | 0 |
| 复制全部历史并关闭 | 2.0406 | 9.7037 | 0.7567 | 3.1198 | 2 |
| 复制至序号 2 并关闭 | 1.7415 | 9.9227 | 0.6744 | 3.5780 | 2 |
| 拒绝无效分支 | 0.2504 | 6.0768 | 0.1988 | 2.2129 | 2 |
| 追加再回退 | 0.6511 | 2.2178 | 0.3251 | 0.9578 | 0 |
| 创建请求、填入三条消息并关闭 | 0.8911 | 10.0911 | 0.4897 | 3.4604 | 3 |
| 追加引用再清空 | 1.5649 | 3.3753 | 1.5318 | 2.0692 | 0 |
| 写入工具调用及文本结果再清空 | 1.0427 | 3.3475 | 0.4821 | 1.7933 | 0 |
| 写入工具调用及图文结果再清空 | 1.8587 | 4.3880 | 0.8676 | 2.1537 | 0 |
| 开始调用、追加响应并清空 | 0.6165 | 2.9166 | 0.5689 | 1.8373 | 0 |

首次与循环分别准备输入。历史读取从系统提示、用户消息、两个文件路径和一条带工具调用的助手消息开始。最后一项在计时前通过本机回环生成响应。C 直接读借用指针，语言侧复制字符串和字节。按字段读取会重复查找，另有下标和空值检查、字符串扫描、所有权登记、调用、同步、异常及释放成本。

独立的单线程分配检查覆盖其余 46 项会话场景。两库的首次与循环原生计数、请求字节和存活块变化都与手写 C 一致。完整分支和保留前两条时会话库各申请 8199 字节，模型库分别申请 118 和 12 字节。生成三条消息的请求时，模型库申请 822 字节，含两次重分配。该统计不包含语言侧管理开销，不支持零开销结论。

## XLLM Session 预算、配置和轮次

[双平台回执](../dev/release-materials/provenance/xrt-xllm-session-budget-candidate-20261216.json)记录 xllm-session 3.0.0-dev、ABI 2 的 24/97 个函数和 43 个常量。预算结构的 ABI 单独为 1。模型库提供两项估算。自定义和内置配置均可初始化、创建和切换。[第 4 至 9 课](../lib/bindings/xllm-session/README.md)从默认预算开始，逐步学习独立窗口、追加、中止、模型切换和收窄配置。仍需接入 73 项会话函数，包括快照、持久化、压缩、工具循环和回调。

- 原有 `Session` 静态方法保持可用。新增的会话、配置、预算和统计各有创建线程与关闭检查。`copyConfig` 在同一次调用内复制借用的摘要样式和快照路径。取出的结果可在会话关闭后使用。预算、统计直接写入复用对象。检查配置 22 个字段、预算 10 个公开字段及两处保留区域、统计 27 个字段的类型和顺序。
- 测试覆盖配置冲突、内嵌 NUL、超限输入、未通过验证的模型、失效别名和跨线程访问。模型调用中切换会失败，原有窗口不变。中止后切换，原有两条消息保留。分别测试共享窗口和独立输入输出窗口。绝对上限与预留值各自核对。
- 单独拒绝两个文本的设置及复制，逐次拒绝所有者分配直至成功。隔离程序开启会话库自带故障注入，逐一拒绝创建和切换各三处分配以及首次追加的条目存储。另用模型库专用分配器拒绝构造和复制消息。第二次失败时，条目存储已经保留，但没有已提交的条目，重试从序号 1 开始。关闭后两套计数均归零。
- 每端双包 260 次 JIT、258 次独立程序验证和 324 次复跑，六包联验另有 30 次 JIT、29 次独立程序验证和 18 次复跑。23 组共享库程序都验证静态与动态链接、两次调用和卸载。另有八组上游测试、两组私有分配程序各一次 JIT 和六次独立验证，以及 144 次模型调用取消。候选均在隔离目录解包后验证。

### 会话成本

每端 25 项会话场景和 90 项模型场景各测两种链接，每项交替启动 11 对进程。下表列会话的静态链接热路径中位数，每轮 1000 次，单位为微秒。最后一列为两端两种链接、首次和热路径的 XRT 分配次数差范围。

| 操作 | Windows C | Windows xlang | Linux C | Linux xlang | 每次额外 XRT 分配 |
| --- | ---: | ---: | ---: | ---: | ---: |
| 创建配置、读上限、关闭 | 0.0059 | 8.8297 | 0.0133 | 1.9042 | 3 |
| 创建预算、读版本、关闭 | 0.0046 | 7.1246 | 0.0046 | 2.2174 | 3 |
| 创建统计、读条目数、关闭 | 0.0100 | 6.8900 | 0.0052 | 2.1403 | 3 |
| 创建并销毁默认会话 | 0.4394 | 7.4785 | 0.1991 | 2.2283 | 2 |
| 创建并销毁带两项文本的会话 | 0.5917 | 9.2130 | 0.2168 | 2.2211 | 2 |
| 拒绝零窗口并读错误码 | 0.2389 | 6.5961 | 0.1667 | 1.7804 | 2 |
| 取回无文本的配置 | 0.0091 | 0.7205 | 0.0050 | 0.2423 | 0 |
| 取回两项文本，C 借用 | 0.0106 | 1.7270 | 0.0051 | 0.3711 | 2 |
| 取回两项文本，C 也复制 | 0.9609 | 1.7943 | 0.2025 | 0.4873 | 0 |
| 替换样式，C 赋字面量 | 0.0075 | 0.9674 | 0.0060 | 0.2579 | 1 |
| 读取样式长度 | 0.0204 | 1.7816 | 0.0126 | 0.3994 | 1 |
| 填写预算 | 0.0103 | 0.6699 | 0.0162 | 0.2387 | 0 |
| 读输入预算 | 0.0049 | 0.9065 | 0.0042 | 0.2491 | 0 |
| 填写统计 | 0.0144 | 0.4881 | 0.0086 | 0.2707 | 0 |
| 读状态、驱动状态、轮次、序号和数量 | 0.0108 | 3.6672 | 0.0103 | 1.0794 | 0 |
| 用内置模型初始化配置 | 0.1229 | 0.8215 | 0.1294 | 0.4490 | 0 |
| 从内置模型创建会话并销毁 | 0.6674 | 8.6491 | 0.4563 | 2.1249 | 2 |
| 应用内置模型 | 0.8417 | 1.8884 | 0.5750 | 1.1669 | 0 |
| 开始轮次并清空 | 0.1065 | 1.2551 | 0.1009 | 0.4669 | 0 |
| 开始轮次、追加文本并清空 | 0.3657 | 1.8877 | 0.2423 | 0.7238 | 0 |
| 开始轮次、追加已有消息并清空 | 0.2516 | 2.0878 | 0.1875 | 0.7875 | 0 |
| 开始轮次、标记调用、中止并清空 | 0.2286 | 2.4976 | 0.2062 | 0.9124 | 0 |

计时前准备记录、消息和空会话，首次和循环分别准备。C 使用栈记录与局部指针，常量赋值和读已知初值可能被编译器消去。配置、预算、统计分别为 128、72、176 字节，语言侧原位初始化还需管理所有权。取回含两项文本的配置需要扫描长度、申请存储、复制、替换并释放。两种 C 对照分别保留借用指针和用 XRT 分配器独立复制。检查、调用、同步、异常和回滚都有成本。

另在两个库分别统计原生分配，25 项首次与热路径的计数、申请字节和存活块变化与手写 C 一致。默认会话申请 4088 字节，带两项文本时共三次、4107 字节。应用内置模型时上游用一个 4088 字节的临时会话验证限制。追加 `hello` 并清空的循环中，首次追加保留 3840 字节的条目存储，循环结束关闭会话才释放。直接传文本每次由模型库申请两次共 12 字节，复用已有消息只申请一次 6 字节。以上统计不支持零开销结论。

## XLLM 请求借用消息与工具

[双平台回执](../dev/release-materials/provenance/xrt-xllm-views-candidate-20261216.json)新增 `xllmRequestAddMessageView` 和 `xllmRequestSetToolsView`，累计 70/71 个函数有语言入口，另有 94 个常量。[第 30 至 32 课](../lib/bindings/xllm/README.md)从重用消息到共享工具，再到两个请求独立关闭。尚缺 `xllmClientSetHooks`，逐事件回调、完整 Future、外部引擎和证书存储仍未覆盖。

- `moveToShared` 移交内容，原消息保留角色。`moveTools` 只允许移交自有工具表，混有借用项会失败。请求持有只读对象的独立引用，先释放原生请求再释放引用。上游复制外层消息和工具记录，专用程序逐项核对附件、推理文本、工具调用及工具名称、描述、参数的地址。
- 首次借用、第九次借用和替换工具各注入两处上游分配失败。另测试移交失败、引用表首次分配和扩容失败、重试、重复设置、跨线程和关闭后的访问。失败时内容和引用数不变，已扩大的容量可能保留。已测试关闭来源后序列化和混合追加。
- 每端双包 224 次 JIT、222 次独立程序验证及 162 次复跑，六包联验另有 30 次 JIT、29 次独立程序验证和 18 次复跑。20 组共享库程序覆盖静态和动态链接、重复调用及卸载。每端另复跑 144 次传输中取消，验证八组上游测试和专用分配失败程序。均为还原后的候选包。

### 课堂中的取消与接收错误

上一批第 29 课预期输出 `-3 5`。本批第一次 Linux 默认链接复跑中有 1/48 次返回 `-1 3` 并正常退出。补充的 xlang 诊断实验在服务端收到完整请求后立即取消并等待，每端运行 500 次，Windows 观察到 2 次、Linux 观察到 1 次接收错误。

两端各用手写 C 做 800 次直接取消并等待，都得到取消。再做 800 次取消后先等传输就绪再调用 `xllmCallWait`，全部得到网络错误 `-1 3`，诊断阶段和错误均为 `receive`。xlang 同样各 500 次得到该结果。取消会中止传输，完成的接收错误可能先于取消状态被读取。新范例显示请求取消是否成功和响应是否为空，另检查原生状态及诊断。异步测试还单独验证传输已结束时的返回值。包内保留上游错误语义。

### 4 KiB 附件与一个工具的对照

每端对 90 个 XLLM 场景及 3 个会话场景分别测试静态和动态链接。每个场景交替启动 11 对进程，保留首次及后续测量。下面列出本批九项静态链接热路径的每次耗时中位数，单位为微秒，每轮 1000 次。XRT 列是相对手写 C 的分配计数差和其中观察到的重分配计数差，两项不相加。末列为上游分配器累计申请的字节数，包含重分配的完整请求大小。

| 操作 | Windows C | Windows xlang | Linux C | Linux xlang | XRT 分配 / 重分配 | 上游字节 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 追加附件、移交消息并释放 | 0.6280 | 9.5726 | 0.1803 | 3.3554 | 3 / 0 | 4,377 |
| 添加工具、移交工具表并释放 | 0.3363 | 9.1275 | 0.1258 | 2.1385 | 3 / 0 | 298 |
| 复制消息一次 | 0.8512 | 10.0110 | 0.2644 | 3.3739 | 3 / 0 | 5,081 |
| 借用消息一次 | 0.2276 | 10.4263 | 0.0910 | 3.1363 | 4 / 0 | 712 |
| 复制消息九次 | 3.7600 | 16.7889 | 1.3857 | 6.5730 | 3 / 0 | 41,505 |
| 借用消息九次 | 0.6475 | 16.4309 | 0.2377 | 5.0342 | 5 / 1 | 2,136 |
| 借用一条消息和一张表 | 0.4873 | 10.9352 | 0.1293 | 3.1647 | 4 / 0 | 745 |
| 替换一张表 | 0.1936 | 0.7067 | 0.0343 | 0.3299 | 0 / 0 | 33 |
| 设置再清空一张表 | 0.1469 | 1.2721 | 0.0417 | 0.5606 | 0 / 0 | 33 |

复制与借用的计时都包含新建和关闭请求。附件和单个工具提前备好。移交测试含重建原内容，替换和清空测试复用请求。上游分配器对照覆盖 78 个单线程场景，各自与同版手写 C 的申请、重分配、释放、累计字节和存活块变化一致。12 项本机监听场景保留原库计时和 XRT 计数。

手写 C 用局部变量保活。两端 JIT 和独立程序量得原生请求 232 字节，语言侧同一块内存多两个指针，共增加 16 字节。移交消息会复制 88 字节的外层记录，含计数的只读消息为 96 字节，工具表持有记录为 24 字节。每个请求首次借用消息另申请 80 字节，借用第九条时扩至 144 字节。上游还会复制每条消息记录、每个 32 字节的工具记录并维护借用标记。语言侧另有线程和状态检查、对象接管、引用计数、释放时遍历以及失败回滚，不能据此宣称零开销。

## XLLM 异步调用和取消令牌

[双平台回执](../dev/release-materials/provenance/xrt-xllm-async-candidate-20261216.json)覆盖设置令牌、启动、查询 Future 是否就绪、等待、取消和销毁 6 个函数的语言入口，累计 68/71 和 94 个常量。[第 26 至 29 课](../lib/bindings/xllm/README.md)演示预先取消、启动被拒绝、本机异步应答和传输中取消。

- `Request.setCancel` 检查标准库令牌句柄，独立保留并追踪 XRT 引用。替换、清除和关闭都会释放旧引用。源码和两个原生变体都检查三项宿主符号。启动后可以释放请求，原生调用保留自己的子令牌。关闭客户端时，尚未结束的调用仍持有原生客户端。最后一次释放在销毁调用之后。
- `Call.futureDone()` 只在等待前短暂借用 Future，检查传输是否就绪。尚未提供完整的 Future 对象或逐事件回调。两端测试覆盖多个在途调用、跨线程拒绝、取消、重复等待、关闭后访问，以及在结果分配失败后重新等待。另逐一拒绝启动阶段的前三次上游分配。
- `wait` 或 `complete` 超时或取消时，XRT 还可能报告底层中断。结果保留模型状态、可空响应和附加错误，调用方另持有模型诊断。专用测试分别注入底层取消、超时和无关参数错误，确认前两者可读取，第三种仍沿用异常路径。直接丢弃未应答调用时，原生关闭可能报告 TCP 等待取消，调用已失效。建议先取消，再等待并关闭。
- 每端双包 208 次 JIT、206 次独立程序验证和 162 次复跑，六包联验另有 30 次 JIT、29 次独立程序验证及 18 次复跑。19 组共享库程序均验证两种链接、重复调用和卸载。另跑八组上游测试和专用故障程序。仍未映射请求中的消息和工具借用，以及客户端默认生命周期钩子。

### 取消后的私有引擎关闭

Windows 初版取消范例先输出预期的 `-3 5`，最后一个调用释放客户端时偶发网络对象仍存活。独立复现中默认链接 1/12、静态 6/12、动态 1/12 失败。XRT 的关闭事件不保证原生回调已经释放最后一个引用。

[包内原生入口](../lib/bindings/xllm/native/xllm.c)只对私有引擎的唯一停止调用使用 `xrtNetEngineTryStop`。引擎仍在运行且报告忙时，每隔 1 毫秒重试，最多等待 5 秒。已开始停止时使用原有的阻塞收尾，真正的错误仍然上报。等待窗口耗尽后原停止和销毁仍可能失败。上游头文件保持原样。新包在每端按默认、静态、动态各追加 48 次取消复跑，检查原输出、零退出码与空错误流。手写 C 和语言侧计时使用相同的包内入口。

### 取消和等待的成本

每端 81 个 XLLM 场景和 3 个会话场景，分别测静态和动态链接。每组交替启动 11 对进程，记录首次和后续调用。下表为静态热路径中位数，单位为微秒。前两行和最后两行每轮 5 次，其他各行每轮 1000 次。末列取两端两种链接的进程级 XRT 分配差值范围。网络场景会计入并发服务端和异步清理。重复取消只测已完成调用上的重复请求，首次传输中取消单独验证行为。

| 操作 | Windows C | Windows xlang | Linux C | Linux xlang | 每次额外 XRT 分配 |
| --- | ---: | ---: | ---: | ---: | ---: |
| 创建普通客户端并关闭 | 1541.5600 | 1557.8800 | 1978.7600 | 2039.8600 | 3 |
| 使用内置配置创建并关闭 | 1620.5800 | 1557.1400 | 1995.8000 | 1991.6600 | 3 |
| 设置并清除已有令牌 | 0.0043 | 1.4719 | 0.0054 | 0.5660 | 0 |
| 令牌已取消时同步调用并关闭结果 | 0.2589 | 7.7373 | 0.3047 | 2.7157 | 3 |
| 拒绝超限的启动请求 | 0.3349 | 6.7866 | 0.3084 | 1.9684 | 3 |
| 查询已经就绪的 Future | 0.0517 | 0.3942 | 0.0182 | 0.2127 | 0 |
| 再次等待并关闭错误结果 | 0.0962 | 7.8651 | 0.1063 | 3.4718 | 3 |
| 重复取消已完成且取消过的调用 | 0.1134 | 0.4181 | 0.0271 | 0.2259 | 0 |
| 本机同步请求并关闭结果 | 547.8400 | 561.3400 | 588.0000 | 594.8200 | 3 |
| 本机启动、等待、关闭结果和调用 | 550.6000 | 598.5800 | 457.5800 | 453.4800 | 6 |

两端 JIT 和独立程序均测得客户端引用记录 16 字节、调用记录 24 字节、完成结果 24 字节。同步创建也新增一次客户端记录分配。创建线程以普通计数维护调用对客户端的引用。手写 C 使用局部指针和外部已保活的令牌。语言侧另有线程和状态检查、所有者控制、令牌保留与释放、同步、失败回滚和诊断读取时的文本复制。

单线程专用分配器与手写 C 核对 69 个场景。设置并清除令牌、已取消的同步请求和拒绝超限启动三项，在首次及 1000 次循环内均无上游分配。涉及监听器的 12 个场景仅参加原库计时和 XRT 计数。完整调用的时间差包含并发调度，不据此宣称零开销。

## XLLM 兼容历史记录

[双平台回执](../dev/release-materials/provenance/xrt-xllm-history-candidate-20261216.json)覆盖上游已标记弃用的 10 个历史记录接口，累计 62/71 和 94 个常量。[第 23 至 25 课](../lib/bindings/xllm/README.md)供旧项目迁移时查阅。上游推荐新项目使用 xllm-session，当前会话包仅有 3 个语言入口。原生编译检查另行验证启用弃用警告时的提示。

- `History.open` 保留上游分配失败时的空值。消息写入、移除、计数和追加直接调用上游。读取使用 `xllmHistoryAt` 判断索引是否存在，另有 19 个字段读取方法。上游借用只持续到下一次修改，语言侧只在当前调用中读取标量或复制目标字段。已验证扩容、删除、二进制附件、工具参数、空值、跨线程与关闭后访问。
- 向已有 16 条消息的历史追加普通消息、文本、工具结果和带签名推理的响应，分别逐一触发 2、3、5 和 21 处分配失败。向已有 7 条消息的请求追加 3 条历史时，逐一拒绝 14 处分配。每次检查原前缀、源消息和存活块，重试成功后检查全部 10 条的数量和追加内容。
- 每端双包 188 次 JIT、186 次独立程序验证和 126 次复跑，与 XWORK 联验另有 30 次 JIT、29 次独立程序验证和 18 次复跑。18 组共享库程序各测两种链接、重复调用和卸载。另跑八组上游测试和专用故障程序。剩余 9 个函数包括请求借用、取消令牌、默认钩子和异步调用。

### 历史记录成本

每端 74 个 XLLM 场景和 3 个会话场景，分别测静态与动态链接。11 对进程交替比较首次和连续操作。下表为静态热路径中位数，单位为微秒，每轮 1000 次。末列取两端两种链接的 XRT 分配差值范围。每轮写入并移除的循环从空历史开始，包含一次数组增长。使用已有响应的场景在计时前完成本机请求。

| 操作 | Windows C | Windows xlang | Linux C | Linux xlang | 每次额外 XRT 分配 |
| --- | ---: | ---: | ---: | ---: | ---: |
| 创建空历史并关闭 | 0.1552 | 7.3256 | 0.0127 | 1.9948 | 2 |
| 写入文本常量后移除 | 0.2311 | 3.1750 | 0.1568 | 0.9884 | 1 |
| 写入预先准备的文本后移除 | 0.2263 | 2.6718 | 0.1529 | 0.9762 | 0 |
| 复制含附件的消息后移除 | 0.4479 | 3.0585 | 0.1277 | 0.7932 | 0 |
| 写入工具结果常量后移除 | 0.3618 | 4.0763 | 0.1960 | 0.9210 | 2 |
| 写入预先准备的工具结果后移除 | 0.3706 | 3.0049 | 0.1902 | 1.0649 | 0 |
| 读取消息数 | 0.0063 | 0.3670 | 0.0039 | 0.1772 | 0 |
| 查询不存在的消息 | 0.0072 | 0.6997 | 0.0078 | 0.3699 | 0 |
| 读取首条角色 | 0.0074 | 1.1264 | 0.0051 | 0.4150 | 0 |
| 读取文本并检查长度 | 0.0347 | 1.9588 | 0.0212 | 0.5902 | 1 |
| 读取附件并检查零字节 | 0.0100 | 3.3110 | 0.0116 | 0.7134 | 1 |
| 新建请求、追加两条消息并关闭 | 0.4766 | 11.3060 | 0.2589 | 3.8303 | 3 |
| 新建历史、写入已取得的响应并关闭 | 0.5335 | 7.4967 | 0.2277 | 3.2576 | 2 |

两边都由原生库深拷贝消息。专用分配器核对了 66 个场景，8 个含监听器的场景仅参加原库计时。追加两条消息到新请求并释放，1000 次累计调用分配 3000 次、重新分配 2000 次（含空指针首次分配）、释放 5000 次，累计申请 994000 字节，净存活块为零。写入再移除时，数组容量保留到关闭历史。两种写法的原生分配数相同。

语言侧还要检查线程、对象和 C 字符串，管理引用、同步和清理。写入相同常量时可把字符串准备移到循环外。读取文本和附件分别产生一个独立副本，C 使用借用字段。访问标量仍有检查成本。原生分配计数相同不能证明桥接零开销。

## XLLM 同步请求与响应

[双平台回执](../dev/release-materials/provenance/xrt-xllm-response-candidate-20261216.json)覆盖同步调用、销毁响应与转换消息 3 个入口，累计 52/71 和 94 个常量。[第 19 至 22 课](../lib/bindings/xllm/README.md)从零截止时间起步，在本机临时端口演示发送请求、读取用量和复制助理消息。无需外部服务或密钥。

- `Client.complete` 按上游接口分别返回结果码和可空响应，诊断由调用方持有。实测普通 JSON、SSE 中的推理与正文顺序、两项分片工具调用、HTTP 429 和绝对截止时间已过。同步收集 SSE 时没有设置逐事件回调。
- `Completion` 拥有原生响应。请求及客户端释放后仍可读取。关闭结果即终止所有响应视图的借用。实测别名、跨线程、越界和关闭后访问。已复制的文本、用量、统计与消息可以独立保留。
- `Response.copyTo` 检查目标中的既有存储。针对含签名的推理、原生块、正文及工具调用，逐一拒绝消息转换的 10 处分配。每次都核实目标为空、原响应可读、存活块数未变，最后重试并在关闭结果后读取消息。另对所有者、视图及文本的 XRT 分配逐步注入故障。测试专用分配器独立运行 JIT 和六次独立程序。
- 每端双包 172 次 JIT、170 次独立程序验证和 126 次复跑。复用这两包与 XWORK 联验，另有 30 次 JIT、29 次独立程序验证及 18 次复跑。17 组共享库程序各测两种链接、重复调用和卸载。另跑八组上游测试。仍有 19 个函数未映射，包括异步调用、生命周期钩子、保留借用和旧历史接口。

### 取得和保留响应的成本

每端 61 个 XLLM 场景和 3 个会话场景，均测静态和动态链接。每组交替启动 11 对进程，分别统计首次操作和热路径。下表列静态热路径中位数，单位为微秒。最后一行每轮 5 次，其他各行 1000 次。末列给出两个平台两种链接的进程级 XRT 分配差值范围。连接和收发仅在最后一行计入时间，服务器活动及异步清理可能影响进程统计。

| 操作 | Windows C | Windows xlang | Linux C | Linux xlang | 每次额外 XRT 分配 |
| --- | ---: | ---: | ---: | ---: | ---: |
| 零截止时间、读状态与错误码并释放 | 0.3238 | 9.2995 | 0.2371 | 3.8416 | 3 |
| 读取超时结果的空响应 | 0.0035 | 1.5138 | 0.0035 | 0.5692 | 0 |
| 反复取得并丢弃视图、读状态码 | 0.0027 | 8.7270 | 0.0034 | 3.0453 | 3.001 |
| 已有视图时再取别名并比较状态码 | 0.0077 | 4.0687 | 0.0078 | 1.2979 | 0 |
| 按值读取统计并检查总用量 | 0.0057 | 1.1106 | 0.0039 | 0.4573 | 0 |
| 读取全文并检查长度 | 0.0340 | 1.9506 | 0.0189 | 0.6893 | 1 |
| 读取首块并检查长度 | 0.0355 | 1.6127 | 0.0123 | 0.7006 | 1 |
| 复制到助理消息、检查角色并关闭 | 0.0699 | 7.8092 | 0.0890 | 2.7192 | 3 |
| 本机请求、读状态与错误码并释放 | 590.1600 | 620.2800 | 463.0800 | 660.5802 | 3 |

建议在一次处理期间保留首个视图。重新获取已经释放的视图需要重新建立控制记录。活跃别名仍要执行借用和线程检查。读取字符串会扫描并复制，统计按值复制。两边的消息转换都执行原生深拷贝。C 直接读取指针和字段，编译器可能消除重复读取。完整请求还包含连接、服务端收发及清理，不能用其差值推算单次桥接开销。

测试专用上游分配器限单线程使用。它与手写 C 对照 54 个场景，含零截止时间和空响应。涉及监听器的其余 7 个场景仅记录原库计时和 XRT 计数。执行方式沿用下方双包步骤，完整请求使用 `tools/check_xllm_bench.py --workload xllm-lifetime --warm 5`。

## XLLM 客户端配置与离线请求正文

[双平台回执](../dev/release-materials/provenance/xrt-xllm-client-candidate-20261216.json)覆盖 7 个上游函数的语言入口和 3 个代理枚举值，累计 49/71 和 87 个常量。客户端使用私有网络引擎，不保留外部证书存储。共享引擎和外部存储仍待验证。[第 15 至 18 课](../lib/bindings/xllm/README.md)演示配置默认值、生成请求正文、复制配置与修正模型名。测试只生成请求，不连接模型服务。

- `ClientConfig.open` 原位执行上游初始化，15 个标量由属性直接读写。创建调用在栈上整理 10 个文本参数，借用内置或自定义模型配置。创建失败保留原生诊断，返回空值。配置、客户端与诊断分别管理生命周期。
- `copyModelProfile` 的目标有独立的名称存储。即使复制失败，原生读取成功也已锁定客户端。测试同时检查原目标值、锁定状态和重试。兼容设置接口沿用上游废弃标注，推荐在创建时提供配置。
- `Llm.buildRequestJson` 使用 `cstring.take` 和上游的 `xllmFree`。四种格式均与独立 C 对照逐字节一致。测试专用分配器核对原文与别名指向的实际存储，在关闭请求及客户端后再次检查，最后一个引用释放后确认存活块归零。故障注入覆盖带内置配置创建时的 11 个分配点、更新配置与生成正文，还覆盖原生成功后接管字符串时失败。
- 每端双包 152 次 JIT、150 次独立程序验证、144 次复跑。复用两包与 XWORK 进行六包联验，另有 30 次 JIT、29 次独立程序验证和 18 次复跑。16 组共享库程序均验证静态和动态两种链接、重复调用和卸载。另跑八组上游测试及测试专用分配器程序。剩余 22 项包括在线请求、响应、异步操作、钩子、取消令牌、保留借用和兼容历史记录。

### 客户端成本

每端 52 个 XLLM 场景、3 个会话场景，均比较静态与动态链接。11 对交替进程分别测首次操作与随后多次调用的均值。下表列静态热路径中位数，单位为微秒。末两行含私有引擎启动及销毁，每轮 5 次，其余行每轮 1000 次。可复用设置、请求及客户端在相应循环外准备。执行方式沿用下方双包步骤，完整创建与关闭单独使用 `tools/check_xllm_bench.py --workload xllm-lifetime --warm 5`。

| 操作 | Windows C | Windows xlang | Linux C | Linux xlang | 每次额外 XRT 分配 |
| --- | ---: | ---: | ---: | ---: | ---: |
| 创建配置、读超时并关闭 | 0.0076 | 9.0465 | 0.0164 | 2.4534 | 3 |
| 拒绝缺少地址的客户端 | 0.0966 | 6.5492 | 0.0923 | 1.8459 | 2 |
| 读取模型配置并检查输出上限 | 0.0517 | 2.4880 | 0.0175 | 0.5183 | 1 |
| 查询未配置的模型 | 0.0496 | 0.7211 | 0.0251 | 0.2436 | 0 |
| 首次使用前设置模型配置 | 0.2321 | 0.9265 | 0.1398 | 0.3591 | 0 |
| 生成正文、取长度并释放 | 1.3081 | 3.7757 | 0.5083 | 1.2561 | 1 |
| 生成正文、读取别名和原文长度并释放 | 1.3724 | 4.0301 | 0.7325 | 1.8265 | 1 |
| 拒绝超限请求并读错误码 | 0.2547 | 2.5897 | 0.1855 | 0.7866 | 0 |
| 创建普通客户端并关闭 | 1872.7200 | 1969.9400 | 1984.4398 | 2039.2998 | 2 |
| 使用内置配置创建客户端并关闭 | 1736.8000 | 1725.1400 | 2012.4598 | 2045.8598 | 2 |

C 使用栈上记录、借用的配置名称和原始正文。语言路径增加生命周期与线程检查、错误处理、同步和清理。创建时会检查字符串中的 NUL、准备栈上文本描述并复制一次配置结构。获取配置时要扫描和复制两项名称。接管正文时扫描一次长度，另有独立所有者和引用计数。引擎内部并发活动可能影响进程级 XRT 计数。

在 JIT 和独立程序中测得，首次上游分配均等于原生客户端结构大小。Windows 为 528 字节，Linux 为 600 字节。两端的内嵌互斥量都从偏移 296 开始，大小分别为 24 和 96 字节，下一个字段的偏移分别为 320 和 392。每次创建客户端的 72 字节跨平台差额与此完全一致。两端在各自平台上与手写 C 逐项一致。

测试专用上游分配器分别核对全部 52 个场景。生成普通正文 1000 次，两端语言与 C 均调用 2000 次重新分配（含首次空指针分配），累计申请 512000 字节，释放 2000 次，净存活为零。这里统计的是累计请求的容量。正式计时使用另一组无测试钩子的库，未据此推断零开销。

## XLLM 模型配置与诊断

[Windows 和 Linux 回执](../dev/release-materials/provenance/xrt-xllm-profile-candidate-20261216.json)新增 5 个模型配置函数、2 个错误函数和 20 个常量。累计映射 42/71 个函数和 84 个常量。[第 11 至 14 课](../lib/bindings/xllm/README.md)依次演示查找、输出上限、错误复用和自定义能力，均可离线运行。

- `BuiltinProfile.find` 直接借用上游静态只读记录。查找区分找不到和文本内嵌 NUL。两端均用真实编译器验证不能直接构造、读取私有指针或写入字段。
- `ModelProfile.open()` 和 `ModelError.open()` 使用 `@c_inplace` 直接初始化。自定义配置的 C 字段只借用 ID 和模型名，`setIdentityCopy` 将两项复制到一个 XRT 分配块，成功后才释放旧值。测试覆盖名称替换失败、重试、跨线程、关闭、自动清理和读取副本时的分配失败。归还后检查存活块数和字节数。
- `validate` 和 `validateRequest` 可直接传空错误指针，或传入可复用的诊断对象。两个签名在编译期使用不同名字匹配各自的生命周期约束。顶层标量直接读取，内嵌结构与固定字符数组通过逐字段内联函数读取，按需复制文本。独立 C 对照逐个切换标志，检查 64 位数值、各个文本字段以及禁止重试的分支。
- 每端双包 128 次 JIT、126 次独立程序验证和 144 次复跑。复用还原后的双包与 XWORK 等六包联验，另有 30 次 JIT、29 次独立程序验证和 18 次复跑。15 组共享库程序均验动态与静态链接、两次调用和卸载。两端另跑独立故障程序及八组上游测试。其余 29 个 XLLM 接口包括兼容历史记录、客户端、响应和异步调用。以上为本机候选验收。

### 配置与诊断的成本

42 个 XLLM 场景和 3 个会话场景分别测试静态、动态链接。同一上游、同一安装包、每组 11 对进程交替运行，记录首次操作和随后 1000 次的均值。表内为静态链接热路径的中位数，单位为微秒。计时包含循环、语言调用与结果检查。进程启动、库装载、预备输入及复用对象的最终释放在计时外。前两项包含创建和关闭。

| 操作 | Windows C | Windows xlang | Linux C | Linux xlang | 每次额外 XRT 分配 |
| --- | ---: | ---: | ---: | ---: | ---: |
| 创建配置、读窗口模式并关闭 | 0.0047 | 8.8016 | 0.0055 | 2.8862 | 3 |
| 创建诊断、读错误码并关闭 | 0.0535 | 9.5867 | 0.0537 | 3.6959 | 3 |
| 查找内置配置并读输出上限 | 0.0732 | 0.1734 | 0.0560 | 0.1090 | 0 |
| 查询输出能力 | 0.0064 | 0.0059 | 0.0058 | 0.0057 | 0 |
| 校验内置配置，不传诊断 | 0.0092 | 0.0106 | 0.0062 | 0.0116 | 0 |
| 校验请求，不传诊断 | 0.0163 | 0.4157 | 0.0192 | 0.2030 | 0 |
| 校验请求并写入诊断 | 0.1180 | 0.7898 | 0.1356 | 0.4505 | 0 |
| 拒绝超限请求并写入诊断 | 0.1566 | 0.8648 | 0.1870 | 0.3890 | 0 |
| 读取诊断原文并取长度 | 0.0851 | 1.9842 | 0.0447 | 0.6942 | 1 |
| 读取错误码 | 0.0076 | 0.9747 | 0.0089 | 0.3682 | 0 |
| 判断是否适合重试 | 0.0161 | 0.4025 | 0.0173 | 0.2045 | 0 |
| 设置 ID 和模型名后校验 | 0.0131 | 1.3320 | 0.0064 | 0.5103 | 1 |
| 重置诊断并读错误码 | 0.0599 | 1.4375 | 0.0572 | 0.4716 | 0 |
| 读取错误原因中的阶段 | 0.0088 | 1.0206 | 0.0116 | 0.3915 | 0 |
| 读取内置模型名并取长度 | 0.0415 | 0.7362 | 0.0225 | 0.2661 | 1 |

手写 C 使用栈上记录，编译器可能消去不变的字段读取。语言对象额外持有原生存储和控制状态，承担线程检查、错误处理、同步、失败回滚与释放成本。查找需要检查输入中的 NUL。写入两项名称时，C 直接借用仍有效的字符串常量，语言端要检查两个输入、分配一次并复制两个字节序列和结尾。读取文本还会扫描并复制。两端的独立上游分配器对照覆盖全部 42 组，首次及 1000 次的五项计数均和手写 C 一致，最终存活块数均为零。XRT 堆的额外分配单列，不能据此推断零开销。

## XLLM 离线请求构造

[双平台回执](../dev/release-materials/provenance/xrt-xllm-request-candidate-20261216.json)覆盖新增的 13 个原生函数、4 个工具选择枚举值和 2 个 JSON 模式。当前累计映射 35/71 和 64 个常量。请求对象使用 `@c_inplace` 直接调用 `xllmRequestInit`，标量属性用 `@c_field` 读写。已加入[四个范例](../lib/bindings/xllm/README.md)，从组成对话到设置选项、时间限制和工具。全部离线运行。

- `Request.addMessage` 按上游语义深复制。测试在添加后修改并关闭原对象，消息和工具数组分别增长到 17 项和 9 项，再读取副本。不能在数组扩容后继续持有旧元素指针。分配失败检查覆盖第九条复杂消息的 10 个分配点和第九个工具的 4 个分配点，以及纯文本、工具结果和选项替换。失败后核对原值并重试，关闭后核对存活块数。
- `setTimeout` 使用相对毫秒，`setDeadline` 使用单调时钟绝对微秒，后一次设置会清除另一项。检查了 0、64 位边界和缺省值。设置温度或 `topP` 不会隐式修改对应开关。省略工具参数模式时传入空指针，显式空串仍为空串。原生额外正文设置函数只检查 JSON 语法，缺省与空串都清除该字段。
- 每端双包 104 次 JIT、102 次独立程序验证和 126 次复跑。复用还原后的两个包进行 XWORK 六包联验，另有 30 次 JIT、29 次独立程序验证和 18 次复跑。14 组共享库程序都验证静态和动态链接、两次调用和卸载。两端另跑独立分配故障程序和上游八组测试。命令沿用下方双包步骤。
- 仍缺的 36 项包括借用消息和工具表、取消令牌、客户端、响应与流事件。保留借用需要证明原对象在整个请求期间有效且不被修改。实际发起外部模型调用及正式发布均未验收。

### 请求构造的成本

每端测量 27 个模型场景和 3 个会话场景，各有动态、静态两种链接。每种场景交替运行 11 对进程，首次调用和随后 1000 次均值分别统计。表中为静态链接热路径的中位数，单位为微秒。时间包括循环、调用和结果校验，进程启动、库装载、公共输入准备及复用对象的最终清理在计时区间外。创建并关闭一行包括生命周期清理。

| 操作 | Windows C | Windows xlang | Linux C | Linux xlang | 每次额外 XRT 分配 |
| --- | ---: | ---: | ---: | ---: | ---: |
| 创建请求、读流式标志并关闭 | 0.0455 | 8.4247 | 0.0744 | 3.1332 | 3 |
| 设置相对和绝对时间，读取超时 | 0.0085 | 1.1823 | 0.0159 | 0.6934 | 0 |
| 写入并读取输出上限 | 0.0130 | 2.5325 | 0.0132 | 0.9454 | 0 |
| 设置模型名 | 0.0554 | 0.4896 | 0.0337 | 0.2189 | 0 |
| 追加文本消息 | 0.2014 | 0.6835 | 0.2299 | 0.4431 | 0 |
| 追加含文件片段的消息 | 0.4479 | 1.0293 | 0.3646 | 0.5459 | 0 |
| 添加缺省参数模式的工具 | 0.2296 | 0.6260 | 0.1673 | 0.3744 | 0 |
| 指定工具 | 0.0830 | 0.4501 | 0.0389 | 0.2027 | 0 |
| 读取工具名并取长度 | 0.0362 | 1.7312 | 0.0287 | 0.6468 | 1 |
| 追加工具结果 | 0.3131 | 0.8576 | 0.2907 | 0.5240 | 0 |

原生请求结构在两端均为 232 字节。C 直接使用栈上记录，编译器可能消去可推断的字段读取。语言层仍需对象持有、线程检查、错误管理、同步和销毁。字符串输入额外检查 NUL，工具名读取需要扫描并复制。仅比较 XRT 分配不足以判断总成本。

独立上游分配器对照中，27 项的申请、扩容、释放、请求字节数和存活块变化与同版手写 C 逐项一致。连续追加 1000 个含三字节文件的消息时，两者都调用 2000 次分配、1008 次重新分配（含首次空指针分配），累计请求 463520 字节。请求持有这些副本直至关闭，清理后存活块为零。该数字包含数组增长时重复申请的容量，不表示峰值内存。

## XLLM 消息和片段

[本批回执](../dev/release-materials/provenance/xrt-xllm-data-candidate-20261216.json)记录 3.2.0 的 22/71 项函数、58 个常量和仍缺少的 49 项。四个新[离线范例](../lib/bindings/xllm/README.md)从消息预算讲到片段复制、二进制文件和工具参数。没有连接模型服务。会话包仍覆盖 3/97，XWORK 仍覆盖 2/198。

`Part` 与 `Message` 按创建线程管理。上游结构在两端分别为 64 和 88 字节，分配在 XRT 堆上。构造后未能交给语言层时走同一销毁路径，先由原生 `Unit` 释放内部存储，再释放外层结构。写入和估算直接声明上游接口。索引读取在同一调用内检查范围并复制字段，不保留指向可扩容数组的指针。

- `addPart` 深复制后清除正文，`setContent` 替换正文后清空片段。失败时原有逻辑值保留，数组容量可能已增加。文本、字节副本在所属对象关闭后仍有效。短形式的图片 URL 和工具调用传入空指针，分别保留媒体类型和使用缺省参数 `{}`。
- 两端分别在隔离目录恢复双包和六包归档。双包每端执行 84 次 JIT、82 次独立程序验证及 126 次复跑。XWORK 与同一对原生包及三个 HTTP 依赖联验，每端另执行 30 次 JIT、29 次独立程序验证和 18 次复跑。13 个测试程序各按两种链接方式构建共享库，连续调用两次后检查实际卸载。独立运行同版上游八组测试。
- 常规测试注入 XRT 分配失败，覆盖构造回滚、文本和字节读取、跨线程拒绝、关闭后访问和自动清理。另运行 `python tools/check_xllm_allocations.py --xl $xl --out "$root/model-allocations"`，在独立源码副本启用上游测试分配器，验证替换、克隆、扩容失败及重试。此组 JIT 一次和独立程序六次另计。安装包不含测试钩子。

### 与手写 C 的开销对照

每端对模型库 17 项和会话包 3 项分别测量静态、动态链接，每项交替运行 11 对进程。表中为预先准备输入后静态链接的热路径中位数，单位为微秒。每个进程先测一次，再测 1000 次均值。首次调用、动态链接和循环内构造字符串的对照数据见回执。计时包括循环与结果检查，不含启动、装载、宿主绑定和准备可复用对象。

| 操作 | Windows C | Windows xlang | Linux C | Linux xlang | 每次额外 XRT 分配 |
| --- | ---: | ---: | ---: | ---: | ---: |
| 创建消息、读角色并关闭 | 0.0270 | 8.5451 | 0.0425 | 3.0977 | 3 |
| 创建片段、读种类并关闭 | 0.0247 | 9.0397 | 0.0303 | 2.4562 | 3 |
| 创建消息、加工具调用并关闭 | 0.4680 | 9.5931 | 0.1120 | 3.3671 | 3 |
| 读取角色 | 0.0109 | 0.9964 | 0.0110 | 0.3754 | 0 |
| 估算已有消息 | 0.0161 | 0.3871 | 0.0210 | 0.1934 | 0 |
| 写入正文 | 0.0935 | 0.4920 | 0.0298 | 0.2373 | 0 |
| 读取正文并取长度 | 0.0360 | 1.9131 | 0.0194 | 0.6511 | 1 |
| 读取三个字节的片段并取长度 | 0.0097 | 2.5143 | 0.0083 | 0.7627 | 1 |
| 深复制文件片段再改回正文 | 0.3888 | 1.6179 | 0.0663 | 0.6151 | 0 |
| 替换二进制文件 | 0.2591 | 0.8088 | 0.0343 | 0.1633 | 0 |
| 写入原生 JSON | 0.6509 | 1.1739 | 0.1372 | 0.2490 | 0 |

C 端对象位于栈上，读取时可直接使用借用字段。语言端有持有对象、线程和生命周期检查、错误管理、同步与清理成本。文本输入增加 NUL 检查，读出的文本还需扫描和复制，二进制按长度复制。循环内写字面量会增加临时字符串分配，正文、文件和 JSON 各多一次，工具调用多两次。预先准备输入后仍有调用开销。

上游分配器的独立对照在 17 项模型操作中逐项核对申请、扩容、释放、请求字节和存活块变化。两端首次和连续 1000 次均与手写 C 相同。写入 `hello` 本身申请 6 字节，三字节文件和媒体类型合计申请 28 字节。首次加入文件片段再改回正文还会保留 256 字节的数组容量，对象关闭后释放。上述数字只描述上游分配器，XRT 分配另列。

## xllm 与 xllm-session 首批离线候选

[双平台回执](../dev/release-materials/provenance/xrt-xllm-pair-candidate-20261216.json)锁定 XRT `56bbc31e`。2026-12-16 复核本地 `f69f5f92` 与远端 `fc10b6bd`，25 棵扩展源码树和 78 个输入文件均相同。Windows 和 Linux 的 xlang 0.8.0 及上游原生对照均用随编译器提供的 Core 2.0.0 SDK。两个候选包只在独立目录验收，尚未发布。

| 包 | 上游版本 | 声明与实现 | 本批 xlang 接口 | 尚未映射的自身定义 |
| --- | --- | --- | --- | ---: |
| [xllm](../lib/bindings/xllm/README.md) | 3.2.0，包 ABI 1 | 71 项声明，71 项定义 | `Llm` 的文本估算、错误码、域、阶段和结束原因名称，48 个常量 | 66 |
| [xllm-session](../lib/bindings/xllm-session/README.md) | 3.0.0-dev，ABI 2 | 99 项声明，97 项定义 | `Session` 的安全余量、输出预留和状态名称，17 个常量 | 94 |

会话包引用模型库 33 个符号，其中 `xllmEstimateTextTokens`、`xllmEstimateMessageTokens` 在两份头文件都有声明，定义只计入模型库。两包各需 116 和 43 个常驻 XRT 符号。构建时分别隐藏 67 和 84 个内部函数，核对嵌套成员、回调、枚举底层类型、弃用开关与内联初始化器。会话内联使用的 `xllm_time.h` 与同版模型库合并头中的原文一致。

先构建模型库，再构建会话包。以下命令使用编译器副本所在的全新验收目录，包根目录最初为空。Linux 使用同样的脚本和对应平台的 `xl`。两个 `--out` 目录及每组测试输出目录都应使用新路径。

```powershell
$root = "F:/accept/models"
$sdk = "$root/include"
$xl = "$root/xl.exe"
$xrt = "D:/GIT/xrt"
python tools/stage_xllm_native.py --xrt $xrt --sdk $sdk --host-include $sdk --package-root "$root/extlibs" --out "$root/build-model"
python tools/stage_xllm_session_native.py --xrt $xrt --sdk $sdk --host-include $sdk --package-root "$root/extlibs" --out "$root/build-session"
foreach ($name in "xllm", "xllm-session") {
    python tools/check_xllm.py $name --xl $xl --source --out "$root/source-$name"
    python tools/check_xllm.py $name --xl $xl --out "$root/installed-$name"
    foreach ($link in "static", "dynamic") {
        python tools/check_xllm_bench.py --xl $xl --workload $name --linkage $link --pairs 11 --warm 1000 --out "$root/bench-$name-$link"
    }
}
python tools/check_xllm_upstream.py --xrt $xrt --sdk $sdk --out "$root/upstream"
```

- 动态会话库直接链接匹配的模型库。JIT 先从 `links` 打开模型库，随后从 `loadlibs` 打开会话库。Windows 的 TCC 会按程序引用符号的次序装载 DLL，动态宿主头先引用模型绑定函数的地址。静态头避开这项重定位。Windows 静态对象若引用 `__mingw_snprintf`，构建脚本映射到最终编译器提供的 `snprintf`，核对其余导入和变换前后哈希。原始实现头保持不变。
- 每个平台从压缩包恢复后执行 28 次源码、90 次安装版 JIT 或独立程序运行，另有 448 次独立静态与动态复跑。8 个契约分别编成静态和动态依赖的共享库，每个调用两次并检查实际卸载。共核对 78 份构建输入报告。单独导入会话库、只导入不调用、两个包联合使用及不兼容宿主均有专门用例。
- 原生对照在本地序列化请求，检查小数和转义字符，创建会话并检查错误、回滚与清空。上游四个单头测试程序使用独立 GCC 进程和测试专用钩子，覆盖回环、内存耗尽、持久化故障和历史格式恢复。未连接外部模型。客户端、流事件、执行器和会话对象等仍需语言接口及独立生命周期验收。

两端各测 9 种场景、2 种链接方式，每种交替运行 11 对独立进程。冷数据取运行时和库初始化后的首次调用，热数据取随后 1000 次的单次均值，再对各进程取中位数。下表为静态热路径，单位为纳秒，包含循环与结果检查。

| 场景 | Windows C | Windows xlang | Linux C | Linux xlang |
| --- | ---: | ---: | ---: | ---: |
| 短文本估算 | 7.3 | 96.8 | 7.4 | 55.0 |
| 1024 字节估算 | 474.1 | 782.7 | 297.9 | 351.9 |
| 错误名长度 | 17.5 | 505.0 | 12.2 | 188.6 |
| 安全余量 | 3.2 | 3.9 | 3.7 | 5.2 |

预算计算直接传标量。估算入口另做内嵌 NUL 扫描和外部调用错误管理，两类操作均未观测到新增 XRT 堆分配。名称是上游借用指针，语言层检查错误、扫描长度、复制内容并释放结果，每次新增一次 XRT 分配。对照两端均计算 UTF-8 字符数，内容由契约另验。统计不含 libc 堆。宿主初始化的符号解析、布局校验、绑定同步和动态装载在计时区间外。当前数据不足以认定零开销。

## xwork 原生接口与依赖

[接口检查回执](../dev/release-materials/provenance/xrt-xwork-abi-64b4e808-20261214.json)采用 XRT `64b4e808`，复核 `c15d9793` 时 25 个产品的源码树与头文件均相同。此前远端 `cbc49652` 的两个 xwork 合并头缺少新传输方式。此次本地提交中的实现头和声明头均与重新生成的结果一致，所有 50 个产品头可逐字节复现。

xwork 3.11.0 的 ABI 版本为 10。Windows 和 Linux 各自用上游 Core 与 xlang SDK 编译，核对 198 个公开函数、72 个结构或枚举、605 个字段、23 项别名或前置声明、137 个枚举值、11 个宏和 17 个回调类型。两端的 SDK 都拒绝了错误的输出指针、回调返回类型、SSE 枚举值、消息数组长度和版本文本。目标文件中另有 116 个 `xwork__` 内部定义，打包时需限制可见性。

| 直接依赖 | 符号数 | 核对依据 |
| --- | ---: | --- |
| XRT Core | 165 | xlang 宿主登记表 |
| xhttp | 15 | 两端原生候选动态导出和静态归档 |
| xhttp-client | 10 | 两端原生候选动态导出和静态归档 |
| xllm | 17 | 单独编译的上游目标文件 |
| xllm-session | 38 | 单独编译的上游目标文件 |

编译单独的 xwork 目标文件时，与上游多文件构建一样包含同版本的 `xllm_time.h`。检查工具先比对该文件与 xllm 合并头内的时间函数。两个模型库同时声明了 `xllmEstimateMessageTokens` 和 `xllmEstimateTextTokens`，只有 xllm 定义，故只计入 xllm。系统与 C 运行库导入另列。此阶段仅检查声明、目标文件和依赖符号，仍需实际链接、语言层绑定、执行与交付。

```powershell
python tools/check_xwork_host.py --xrt D:/GIT/xrt --ref 64b4e808b0e75c970b023dd17cd950c0d57395db --sdk $sdk --out "$out/xwork-abi"
python -B -m unittest discover -s tools -p test_xrt_declaration_probe.py
```

### xwork 六包离线联验

[本批回执](../dev/release-materials/provenance/xrt-xwork-stack-candidate-20261216.json)记录了 Windows 和 Linux x64 的隔离候选。XRT `56bbc31e` 的 xwork 3.11.0 保留 198 个公开函数。相较上次检查，新增内部函数 `xwork__resolve_artifact_path`，本次隐藏全部 117 个内部定义。宿主仍提供 165 个符号。其余 80 个引用按上表从四个包链接，名字以 `xrtHttp` 开头的扩展函数也按实际定义方归类。`xhttp-policy` 是传递依赖。

[三个练习](../lib/bindings/xwork/README.md)依次学习错误码、默认上限和配置副本。已映射 21 个常量和两个方法。`Work.errorCodeName` 覆盖 13 个错误码与未知值。`Work.runtimeConfigInit` 写入一个含十个字段、占 56 字节的 `RuntimeConfig`。其余 196 个函数仍待语言层验证。[独立 C 对照](../lib/bindings/xwork/test/runtime_peer.c)检查嵌套模型错误初始化、四种无效配置和失败后重试。它保留空运行时的引用，再验证释放运行时后空任务快照和事件快照的引用、读取与释放。测试没有发起模型调用、运行工具或启动后台任务。

SDK 先于宿主宏定义内联函数 `__xrtWaitAfter`，包内用私有 `xrtTimer` 转发到宿主。Windows 静态归档重定位 MinGW 的两种格式化调用，静态头与动态预加载头使用独立路径。Linux 在延迟加载模型库时先解析同目录的会话库。构建核对依赖文件的摘要和实际导入。

每个平台运行三个示例、三组语言契约和一组 C 对照。源码 JIT 和独立 AOT 共 14 次，安装版自动、静态和动态选择共 45 次，独立程序另复跑 224 次。六个共享库组合各调用两次后验证实际卸载。另有 57 次会话包回归和 17 项工具测试。每端复核 65 份编译输入记录，含会话包和基准。尚未纳入正式发布。

两个负载均与同版本手写 C 交替测量 11 对进程，每组另跑 1,000 次热调用。首次调用计时从绑定完成后开始，未含依赖加载、ABI 校验和绑定同步。配置初始化两端均无 XRT 堆分配，xlang 仍有外部错误作用域和检查。查询错误名时两端都统计 UTF-8 字符，xlang 还要检查并扫描终止符，分配、复制和释放一次字符串。回执中的计时包含结果校验，受同期负载影响，不能据此认定零开销。

使用与候选编译器配套的 SDK，在新目录中按顺序构建。`$root` 为隔离安装目录的 `extlibs`，`$xl` 为该目录同级的编译器，`$sourceXl` 指向未安装这六个包的同版编译器。

```powershell
foreach ($name in "xhttp", "xhttp_policy", "xhttp_client") {
    python -B "tools/stage_${name}_native.py" --sdk $sdk --package-root $root --out "$out/build-$name"
}
foreach ($name in "xllm", "xllm_session", "xwork") {
    python -B "tools/stage_${name}_native.py" --sdk $sdk --host-include $sdk --xrt D:/GIT/xrt --package-root $root --out "$out/build-$name"
}
python -B tools/check_xwork.py --source --xl $sourceXl --out "$out/source-xwork"
python -B tools/check_xwork.py --xl $xl --out "$out/installed-xwork"
foreach ($linkage in "static", "dynamic") {
    python -B tools/check_xwork_bench.py --xl $xl --linkage $linkage --pairs 11 --warm 1000 --out "$out/bench-xwork-$linkage"
}
python -B -m unittest discover -s tools -p test_check_xwork.py
```

## 2026-12-22 核对 25 个安装包的函数入口

[安装目录核对表](../dev/release-materials/provenance/xrt-surface-audit-20261222.json)按包统计了 3,331 项公开函数声明。去掉 XLLM 和 XLLM-Session 共同声明的两个令牌估算函数后，共有 3,329 个函数名。每项只计入下表的一列。计数表示可以追溯到声明的依据，不能证明支持所有参数组合、平台、生命周期或零桥接开销。

| Windows x64 安装方式 | 包内路径 | 其他包提供 | 等价实现 | 内置 XACME | 未追到 | 通过检查的程序和配套文件 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 源码 | 3126 | 4 | 8 | 43 | 150 | 726 + 8 |
| 源码加 XMQTT 原生库 | 3275 | 4 | 9 | 43 | 0 | 748 + 10 |
| 全部原生库及内置 XACME | 3275 | 4 | 9 | 43 | 0 | 748 + 10 |

需要完整 XMQTT 时，组装工具选用 `--mqtt-sdk` 或 `--native-sdk`。源码套件中 XMQTT 只有 78 项可追溯，另两种套件能追到 227 项及 1 项会话重置的等价实现。四项跨包路径是两个令牌估算函数和 XWS-Client 提供的两种连接接管。XHTTP-Server 的八项等价实现使用带释放通知的注册入口。每个安装目录都从各包选了三个程序，75 个程序分别通过 JIT 和独立 AOT。

在带有 GCC 的环境运行 [check_xrt_surfaces.py](../tools/check_xrt_surfaces.py)，把安装套件和 SDK 头目录指向同一平台。脚本核对锁定的声明清单，根据安装清单读取 xlang 源码和按需编译的 C 文件，逐个编译单元读取 GCC 优化前的调用及引用。提供者内部的适配函数使用对应的源码重新编译，内置 XACME 单独核对已审查的映射表。输出记录每条最短路径和未追到的名称。检查源码套件时可省略 `--require-all`。启用此选项后，有遗漏会在写出报告后返回失败。

```powershell
python tools/check_xrt_surfaces.py --xrt D:/git/xrt --sdk $sdkInclude --kit $kit --out $newReport --require-all
```

### 从包说明运行范例

组装完整套件时，[说明生成工具](../tools/xrt_runtime_readme.py)在每个包的 `README.md` 开头写入一条可从 SDK 根目录运行的命令。点击本包指南可查看预期输出、后两道练习和全部范例源码。包间链接保留相对路径，源码仓库中的测试、基准和验收记录改用编号及路径列出。只装源码版 XMQTT 时，原生包专用的命令会换成版本提示。源码仓库的说明保留原链接。

[离线说明核对](../dev/release-materials/provenance/xrt-runtime-guides-20261222.json)覆盖含后续 XWORK 和路由练习的独立源码套件、旧包升级演练及四份既有套件的副本。在 Windows 上检查新源码套件的 70 份文档，1,567 个本地文件链接和 408 处 SDK 范例命令都找到了目标。重放安装步骤还检查了 Windows 三种配置与一份解出的 Linux 原生套件，只有 25 个包的说明正文发生改变。此项不验证网页、章节锚点或程序运行结果。

[Linux 分步练习回执](../dev/release-materials/provenance/xrt-linux-guided-practice-20261222.json)对两份不同时间组装的安装目录进行了验证。源码版的 723 个程序和 8 个辅助文件、原生版的 748 个程序和 10 个辅助文件分别通过静态检查。在两份安装目录中都为每个包运行了三项练习，JIT 与独立 AOT 的 75 组结果均符合预期。原生版另核对每个适用程序链接的归档和安装包摘要。结果对应所列版本，使用 Linux x86_64 虚拟机。

### 先检查所有扩展包能否同时导入

[范例检查工具](../tools/check_xrt_examples.py)会先生成一份只导入安装目录中 25 个包的 `combined-imports.xl`，再逐个检查范例。前一步失败时会保留生成的文件并报告编译器诊断。成功时 `report.json` 的 `combinedImports` 单独记录包名和文件摘要，不增加范例计数。

[Windows 实测](../dev/release-materials/provenance/xrt-combined-guard-20261222.json)中，早期候选套件的 771 个文件各自都能通过检查，合在一起时 HTTP 客户端和服务端的工作线程统计类型却会冲突。给服务端的原生类型增加独立别名后，源码套件和原生套件都通过了联合导入与逐文件检查，分别覆盖 748 和 772 个文件。另用[跨包用例](../test/cases/xlir_extlib_xrt25_imports.xl)验证原生套件的 JIT 和独立运行，核对编译输入中的 25 个包清单和 24 份静态归档。两次测试均使用隔离目录。

### 从 SDK 根目录运行练习

[统一命令后的 Windows 源码套件](../dev/release-materials/provenance/xrt-sdk-commands-20261222.json)将 20 个包原先从仓库或包内运行的范例改为从 SDK 根目录运行。25 份包说明里有 500 处命令，指向 474 个不同的程序。734 个入口和 8 个配套文件全部通过 `xl check`。75 个入门练习通过 JIT 和独立 AOT。[邮件练习](../lib/bindings/xmail/README.md#在本机练习发信与收信)列出的 SMTP 提交、POP3 收信和 IMAP 只读打开、分段保存、监听通知也分别核对了两种运行方式的输出。练习组之间可能重叠。

### 逐个运行已登记的程序

执行 `check_xrt_examples.py` 后，把它的输出目录作为 `--stage` 传给 [范例运行工具](../tools/check_xrt_sample_runs.py)。`--reviewed` 从各包测试中读取预期输出，核对登记项目和安装目录中的程序是否一致。缺少程序或出现未登记的入口时会在运行前报错。只复查某个库可以加 `--package xmail`。原来的入门练习仍可用 `--practice` 运行。

```powershell
python tools/check_xrt_sample_runs.py --stage $checked --out $newRuns --reviewed --jobs 2 --timeout 900
```

[Windows 原生套件运行记录](../dev/release-materials/provenance/xrt-reviewed-lessons-20261222.json)覆盖修改服务端工作线程类型别名前的 25 个包中的全部 761 个程序，另有 10 个辅助文件参与静态检查。每个程序都核对 JIT 和独立运行输出、编译输入及产物摘要。其中 753 个核对了所属包的静态归档。XACME 使用宿主实现，读取账户的范例仅使用新建目录中的演示文本。测试使用离线数据和本机回环，外部服务另验。源码版 XMQTT 有 22 个程序，原生版有 44 个，工具根据所装版本核对。

### 用范例检查原生函数调用

[调用计数工具](../tools/check_xrt_calls.py)需要匹配的 GCC 和 gcov。构建与运行分别使用两个新的目录。下面的 `$xl` 指配套编译器，`$sdk` 指包含 `xrt.h` 的目录，Windows 的 MQTT 静态归档还需要指定 Clang。只看一个包的范例时可在第二条命令末尾加 `--package xhttp`。

```powershell
python tools/check_xrt_calls.py build --xrt $xrt --xl $xl --sdk $sdk --static-clang $clang --out $counterKit
python tools/check_xrt_calls.py run --xrt $xrt --stage $counterKit --out $counterRuns --jobs 3 --timeout 900
```

在 `report.json` 中，`hits` 按提供函数的库、函数名和调用它的范例组分别计数，包含库内转调。`zero` 表示存在计数器但没有观察到函数入口，编译器内联也可能造成这种结果。`noCounter` 表示该库没有对应计数器。各组原始数据单独存放，避免把构建期间的调用混进结果。

[Windows 调用统计](../dev/release-materials/provenance/xrt-example-calls-20261222.json)使用增加调度轮询、上传统计和握手拒绝范例之前的快照。24 个外部库的 754 个范例通过动态链接 JIT 和预期输出检查。复算 59 份原始数据后，3,331 条声明中有 2,248 条被本库范例触发，112 条仅被其他包范例触发，926 条计数为零。XACME 的 43 条和 XLLM-Session 与 XLLM 共用的 2 条无独立计数器。计数结果用于选取后续教学和测试场景，不能证明桥接成本或完整行为。

### 清理构建目录后复核调用计数

[归档回放工具](../tools/check_xrt_profile_archives.py)读取带有 `profiles`、`stageReport`、`evidenceSha256` 和 `replay` 的回执。机器上需要有与计数文件格式匹配的 `gcov`。保留回执指向的归档和 JSON 文件即可。整组材料移到其他位置后，可用 `--root` 指定新的材料根目录，保留各文件的相对路径。

回放时对每个函数重新区分本包范例命中、仅其他包范例命中、计数为零和没有计数器。即使两个函数交换分类后总数相同，也会报错。第 2 版回执还核对输入摘要、程序数量、专项清单和范例分类汇总。共享实现与等效入口用 `包名/函数名` 标识，以保留不同包的同名声明。旧版简要回执仍可使用。

```powershell
python -B tools/check_xrt_profile_archives.py --receipt $receipt
```

工具先核对归档、分包汇总和输入摘要，逐组检查范例和契约程序的源码及标准输出摘要，再把每组 `.gcda` 和对应的 `.gcno` 交给 `gcov`。每次回放仅使用临时目录。结果按包和函数名去重，区分范例、契约测试和专项测试，保留共享实现的调用来源。等价入口不会因为目标函数被调用而自动计为命中。

回放检查已有运行记录。它不会重新执行程序或重测耗时。XACME 常驻组件使用单独的计数记录。

### 安装包的原生接口核对

[check_xrt_kit_abi.py](../tools/check_xrt_kit_abi.py)逐包读取安装目录，使用当前平台的 GCC 对照锁定的 XRT 声明，检查函数和回调类型、字段类型与偏移、结构体大小与对齐、枚举值、宏和内联函数。对含原生库的包，还会核对动态库的导出名称和静态归档的全局函数定义。报告列出各包核对到的名称及当前配置排除的声明。建议在源码版检查时省略 `--require-all`。

```powershell
python tools/check_xrt_kit_abi.py --xrt D:/git/xrt --sdk $sdkInclude --kit $kit --out $newAbiReport --require-all
```

[Windows x64 核验记录](../dev/release-materials/provenance/xrt-kit-abi-20261222.json)与上表使用相同的三个安装目录。原生版和混合版按包累计核对 3,331 个函数、42 个内联函数、1,166 个记录及枚举类型、5,204 个字段、117 个回调类型、87 个回调字段、160 个别名、2,344 个枚举项和 691 个宏。源码版未启用的 150 个 MQTT 函数与入口检查的缺项逐一一致。原生版 24 对动态库和静态归档都包含预期的 3,286 个独立函数名。两项重复声明均由直接依赖 XLLM 提供，43 项内置 XACME 单独核对。此处只核对原生声明和符号，语言层参数转换、实际调用和资源清理需结合运行回执判断。

### 核对安装包导出的常量

在上述命令加 `--require-constants`，检查每个启用的原生枚举项和对象式宏是否都有对应的 xlang 公开常量。检查器只读取包清单列出的语言文件。报告 `languageConstants` 分开列出已匹配的入口、缺失项、函数式宏和其他导出。XHTTP 中的十个 `URL_*` 名称按现有别名匹配。GCC 逐项核对整数值、符号和字符串内容，值不符时即使未指定该选项也会失败。当前检查范围为无条件导出的字面量，实际程序仍需另行运行。

[Windows 三种安装包的缺项复验](../dev/release-materials/provenance/xrt-kit-constants-20261222.json)沿用原生接口核对时冻结的版本。原生版和混合版均匹配 2,950 项，缺 82 项。源码版按其启用的 MQTT 模块匹配 2,854 项，缺 74 项。三种配置均如期触发严格检查失败。此处记录旧安装包上的检测结果，后续版本按各自清单重新核对。

[Linux x86_64 虚拟机核验记录](../dev/release-materials/provenance/xrt-linux-kit-abi-20261222.json)使用目标平台的 GCC 检查原生版、源码版和混合版。按包比对三种配置下已核对和排除的名称列表、依赖供给关系以及原生符号数量，均与 Windows 对应配置一致。对保留的 Linux 原生安装包逐一核对 25 个包的摘要及 24 对原生库文件。源码版仍排除 150 个 XMQTT 函数，混合版用原生 XMQTT 补齐。两端的结构布局均在各自目标平台上核对。

### 升级前检查运行库

[升级组装工具](../tools/stage_xrt_upgrade.py)在报告中记录每个原生包的目标平台与 XRT 头文件摘要。运行 [升级验收](../tools/check_xrt_upgrade.py) 时，工具会先检查这两项，并比对默认包和静态变体所用的运行时符号。只检查兼容性可以使用以下命令，输出目录须为新目录。旧报告缺少原生包的 SDK 信息时，用配套的组装工具重新生成副本。

```powershell
python tools/check_xrt_upgrade.py --xl $xl --upgrade $upgrade --out $newResult --host-only
```

去掉 `--host-only` 进行完整验收时，工具在隔离副本中先对[联合导入程序](../test/cases/xlir_extlib_xrt25_imports.xl)做静态检查、JIT 和独立编译运行。工具核对实际参与编译的包清单、静态归档和源码，结果写入 `combined.json`。失败时可查看输出目录下 `combined/` 中对应阶段的标准输出和错误记录。未通过时不会开始逐课验收。

[Windows 升级复验](../dev/release-materials/provenance/xrt-combined-upgrade-20261222.json)使用两份各有 224 个全局包的隔离副本。早期候选在静态检查阶段报告工作线程统计类型冲突。修复版通过联合运行和 24 份静态归档核对，随后通过 55 节课、4 对 MQTT 与 Redis 范例、6 个 HTTP 应用及 4 个 C 范例。只检查宿主的模式仍然不运行范例。

[Windows 兼容性复验](../dev/release-materials/provenance/xrt-host-preflight-20261222.json)覆盖源码、混合与原生三份套件。原生套件使用 39 个运行时符号和 24 对原生库。复验时保留的旧版运行库缺少 `xl6NetRefFromBytesV1` 和 `xl6ForeignNetDeferViewsV1`，涉及 HTTP 服务端、WebSocket 和 WebSocket 分组。五个范例在旧版副本中均通过静态检查，其中两个在 JIT 链接时报错。请按同一份交付记录选择编译器、运行库、头文件和扩展。

[Windows 常量核验](../dev/release-materials/provenance/xrt-language-constants-20261222.json)覆盖 25 个产品。Windows x64 源码版匹配 2,928 项，原生版与混合版各匹配 3,032 项，启用范围内均无缺项。另有 3 个函数式宏由 C 探针验证。[Linux x86_64 虚拟机复验](../dev/release-materials/provenance/xrt-language-constants-linux-20261222.json)通过相同三种配置，逐包核对声明、常量值与生成的范例摘要。

```powershell
python tools/check_xrt_kit_abi.py --xrt D:/git/xrt --sdk $sdkInclude --kit $kit --out $newAbiReport --require-constants --xl $xl
```

传入 `--xl` 后，检查器按包生成程序，逐项检查 xlang 读取的结果，同时核对独立程序的编译输入。每种配置各运行 25 个 JIT 程序和 25 个独立程序。原生函数可达性和实际运行需要另行验证。

## 验收

每个产品沿用 [XGE3 验收状态](xge3-xui3-full-coverage-plan.md) 从合同审查、声明、ABI 和运行验证推进到实际交付。候选包和已有版本分别记录。只有更新到基线并通过适用验收的包计入交付。

1. 逐项比对权威头文件。覆盖函数、类型和结构布局、字段、常量、回调，以及可选模块和平台声明。保留空指针、空值、错误、时限单位以及所有权约定。
2. 接入复用权威实现并与宿主共用一份 XRT Core。优先直接声明和编译期映射。决定公开类型、对象方法、释放方式及旧包的对应关系后，再切换默认发布包和文档。
3. 用相同版本、工作负载和运行条件的手写 C 比较冷热路径。核对额外分配、拷贝、扫描、函数调用、同步、所有权记账和失败清理。签名通过或数据未拷贝只证明对应路径。
4. 用实际 Windows 和 Linux 编译器分别验证 JIT 与独立 AOT、适用的静态或动态链接、错误和资源生命周期。记录测试二进制、来源与哈希。每个扩展提供由浅入深的可运行示例，错误、分配失败和性能测试放在独立目录。
5. 默认运行树的交付证据写入 `dev/release-materials/provenance/`。候选验证在独立目录执行。旧包的更新、移除或名称迁移随对应产品验收一起进行。

服务端 `listenWs` 和 `listenWss` 使用原生 `xmqttServerAttachWs` 与 `xmqttServerAttachWss` 接管通过 Upgrade 验证的连接。Windows 和 Linux 均通过独立客户端检验 Upgrade 后紧跟首帧、分片 MQTT、`mqtt` 子协议、拒收文本、QoS 1/2、会话抢占、48 条排队投递和未完成 Upgrade 的关停。默认和显式动态 JIT、三种独立 AOT 联接模式，以及静态和动态下游共享模块均已运行。相同 AOT 产物内的手写 C 对照共用原生归档、XRT 和 TLS 策略。四组已连接 PING 吞吐是 C 的 0.99–1.05 倍，新建连接至 CONNACK 的中位耗时是 C 的 0.93–1.08 倍。桥接仍有冷路径成本。[WS/WSS 候选回执](../dev/release-materials/provenance/xrt-xmqtt-server-ws-candidate-20261205.json)

WS/WSS 监听的待升级容量由实际 TCP 与 TLS 对端填满后验证拒接。存量连接升级后保持在线，同时新客户端复用释放的槽位。Windows 和 Linux 在三种独立 AOT 联接模式均通过。使用独立的内存诊断构建，在原生 Worker 的请求分配、计时器、TLS 创建和最终原生交接处注入分配失败。每种故障都拒接本次连接，随后同一监听器按原容量重试并清退。教程中原来依赖旧 `mqtt` 的三课已切换到 `xmqtt`，保留二进制载荷、前缀测帧长和回环 PUBACK 的教学顺序。[接入验收回执](../dev/release-materials/provenance/xrt-xmqtt-server-ws-admission-candidate-20261205.json)

## XWORK 任务状态与两类游标

[本批回执](../dev/release-materials/provenance/xrt-xwork-runtime-candidate-20261216.json)覆盖 xwork 3.11.0、ABI 10 的 44/198 个函数和 73 个常量。[13 个练习](../lib/bindings/xwork/README.md)从错误名称和配置开始，逐步加入运行时、任务状态、只读快照、等待和恢复。单次计划任务由调用者推进，不启动外部程序。计划定义、代理执行、工具登记、制品与 MCP 等剩余 154 个函数在回执中逐项列出。

- 任务修订号只在本任务内有效，原生环形缓冲最多保留 16 条。运行时事件号跨任务递增，分批取样用 `nextCursor`。任务已登记而观察记录分配失败时，后者会报告丢失。可从任务快照重新同步。
- 快照保留不可变数据。首次成功读取或切换快照时，行对象持有一份新引用，释放旧引用。同一快照可以直接重用，查找失败保留原行。使用多线程时给每个线程单独的输出对象。
- Linux 源码版最初在双线程读取后报告堆错误。TinyCC 走到了上游用普通自增、自减维护引用的分支。现在仅在实现文件内预先包含系统头，并在载入原版实现时临时选择六处编译器原子分支，映射到宿主已有的顺序一致原子操作，随后撤销所有临时宏。GCC 编译的安装包继续使用其内建原子指令。两端各用源码 JIT 和独立 AOT 重跑 64 次，另测负数、64 位进位及锁占用。
- [故障测试](../tools/check_xwork_allocations.py)独立替换测试包的分配入口，验证创建、元数据复制、任务及事件快照、完成结果、读取窗口的回滚和重试。三把互斥锁的分配失败会留下 XWORK 诊断并触发 xlang 异常。每端 JIT 一次，独立 AOT 六次，核对堆存活量和错误计数。安装包不含注入器。

Windows x64 和 Linux x64 各从六包归档还原，完成源码和安装包共 102 次 JIT、101 次独立 AOT 及 534 次独立程序复跑。11 个共享消费者分别验证静态及动态链接、重复调用和卸载。计数不含另列的故障、并发专项及性能测试。正式运行目录未改动。

### 同一原生实现的任务成本

[性能脚本](../tools/check_xwork_bench.py)在每端的静态及动态独立程序中交替运行九对新进程。表中是四种组合的中位数范围，单位为微秒。冷调用测进程启动后的第一次操作，热调用测接下来 160 次的每次均值。每次都重新创建并清理所需对象。等待场景用已经完成的任务，结果窗口场景检查长度和偏移。计时包含断言和调用者准备工作，机器同时运行其他验收，耗时只作本次观测。

| 场景 | C 冷 | xlang 冷 | C 热 | xlang 热 | 额外 XRT 分配 | XWORK 申请次数 | 申请字节 Windows / Linux |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 错误名 | 0.4000 至 5.4000 | 1.3000 至 5.9000 | 0.0119 至 0.0269 | 0.2156 至 0.6331 | 1 | 0 | 0 / 0 |
| 初始化配置 | 2.3000 至 5.4000 | 2.6000 至 5.5000 | 0.0044 至 0.0063 | 0.0769 至 0.1200 | 0 | 0 | 0 / 0 |
| 打开并关闭运行时 | 32.6000 至 46.6000 | 62.3000 至 102.9000 | 1.4788 至 3.0581 | 9.1444 至 42.9000 | 5 | 4 | 65904 / 65904 |
| 单次任务 | 44.0000 至 69.4000 | 67.8000 至 147.8000 | 3.0000 至 6.7763 | 12.3344 至 62.9087 | 10 | 15 | 69519 / 69527 |
| 任务与事件快照 | 43.6000 至 65.5000 | 94.1000 至 203.9000 | 3.9450 至 8.0356 | 23.5125 至 88.7225 | 21 | 20 | 69788 / 69796 |
| 读取结果窗口 | 42.6000 至 62.1000 | 78.5000 至 143.1000 | 3.6394 至 7.3438 | 16.3938 至 61.4487 | 13 | 16 | 69523 / 69531 |
| 等待终态 | 42.3000 至 64.0000 | 78.5000 至 157.5000 | 3.6938 至 6.9469 | 15.7487 至 74.0881 | 16 | 15 | 69519 / 69527 |
| 恢复中断任务 | 49.9000 至 67.7000 | 79.3000 至 141.1000 | 5.5494 至 11.0681 | 18.3450 至 98.7288 | 16 | 27 | 137429 / 137445 |

单独给源码实现的 `malloc`、`calloc` 和 `realloc` 加计数。两条路径按相同输入各运行 161 次，各场景的库内请求数、字节和结束时存活块数在同平台一致。Linux 单个任务记录占 864 字节，Windows 占 856 字节，恢复场景涉及两个记录。表中 XRT 分配使用安装包的堆计数，包含句柄、数组、语言字符串及生命周期管理。

生成的 C 会为非空文本扫描内嵌零字节，登记任务时在栈上组合四个借用指针。上游自行复制元数据和结果。读取标签还要构造语言字符串。等待时会构造 ID 数组、检查类型并固定底层存储，随后直接借用连续数据，传入取消令牌时还要借用及归还令牌句柄。每次访问原生视图都涉及有效性检查、调用登记和清理。原位错误记录仍需分配 4456 字节，任务行占 160 字节，事件行占 880 字节。以上实测存在额外开销。

## XWORK 重复计划与到期领取

[计划回执](../dev/release-materials/provenance/xrt-xwork-schedules-candidate-20261216.json)记录了新增的 14 个函数和 15 个常量。加上已有任务接口，xwork 3.11.0、ABI 10 现覆盖 58/198 个函数和 88 个常量。其余 140 个函数见回执中的逐项清单。[第 14 至 21 个练习](../lib/bindings/xwork/README.md#从单次任务到重复计划)用给定时间演示计算、登记、领取、错过执行、回滚与恢复。调用者推进时钟并处理任务，例程不会启动外部进程。

- 下一次执行按 Unix 纪元微秒计算。单次计划可以成功返回且没有后续时间。停用后自动领取会跳过它，仍可显式触发。已替换或注销的历史定义继续占用名额。
- 查询行和领取记录通过保留运行时来保持借用文本有效。查询失败时，原行继续可读。跨运行时切换成功后释放旧引用，领取记录清空时也归还相应引用。恢复时把原生行直接传给目标运行时，由上游复制定义。
- [独立故障测试](../lib/bindings/xwork/test/allocator/failures.xl)逐次使登记的 8 处、替换的 7 处和恢复的 8 处分配失败，检查存活块及重试。领取时前 7 处失败必须保留原到期时间，之后 4 处事件分配失败仍保留任务。两端各执行一次 JIT 和六次独立 AOT，安装包不带故障注入代码。

Windows x64 和 Linux x64 均从六包归档还原，使用该提交对应的 XRT Core 2.0.0。工作区另行更新的 Core 2.1.0 仍需单独复测。每端通过源码和安装包共 162 次 JIT、161 次独立 AOT 及 804 次独立程序复跑。18 个共享消费者分别验证静态和动态链接、重复调用与卸载。以上计数不含故障与性能专项。正式运行目录未改动。

### 计划操作与手写 C 的成本

[基准](../lib/bindings/xwork/bench/reference.c)使用同一上游实现。每个平台按静态和动态链接分别交替启动九对进程，重测此前八项和下列六项。表中为四种组合的中位数范围，单位为微秒。冷调用取第一次，热调用取随后 160 次的每次均值。包含对象准备、检查与释放，排除进程启动。测试机同时运行其他验收，耗时只作本次观测。

| 场景 | C 冷 | xlang 冷 | C 热 | xlang 热 | 额外 XRT 分配 | XWORK 申请次数 | 申请字节 Windows / Linux |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 下次执行时间 | 3.9000 至 9.6000 | 28.8000 至 100.1000 | 0.2087 至 0.3050 | 10.3387 至 29.4106 | 8 | 0 | 0 / 0 |
| 登记计划 | 40.8000 至 65.6000 | 81.5000 至 163.2000 | 2.5419 至 5.3450 | 15.8756 至 81.1188 | 10 | 8 | 66355 / 66355 |
| 未到期轮询 | 35.9000 至 72.2000 | 67.9000 至 192.0000 | 2.7763 至 5.5938 | 17.6319 至 98.9731 | 13 | 8 | 66355 / 66355 |
| 到期领取并完成 | 46.9000 至 104.3000 | 76.9000 至 251.3000 | 5.2694 至 10.3987 | 17.8000 至 114.0744 | 13 | 19 | 69970 / 69978 |
| 替换并回滚 | 41.0000 至 75.4000 | 78.2000 至 240.1000 | 3.5244 至 6.8044 | 18.1869 至 115.0200 | 17 | 11 | 66745 / 66745 |
| 恢复到另一运行时 | 71.9000 至 129.3000 | 98.3000 至 273.8000 | 3.9400 至 70.3544 | 30.3750 至 194.2788 | 16 | 16 | 132710 / 132710 |

另用私有测试包对两条路径各计数 161 次。同平台每个场景的 XWORK 申请次数和字节数一致，清理后存活块为零。到期领取会创建一个任务，对应记录在 Linux 多 8 字节。表中额外 XRT 分配取安装包实测。

计划配置占 136 字节，错误记录占 4456 字节。调用前创建语言字符串，检查内嵌零字节，用 48 字节栈空间组合六个借用指针，用毕清空。时间结果和领取状态各按值返回 16 字节。查询行和领取记录在上游的 192 字节和 64 字节之外各保存一个 8 字节指针。每次访问都有视图检查和清理登记，跨运行时还涉及引用计数。原生库内部的加锁与文本复制仍然存在。读取文本属性还要创建语言字符串，以上六个场景没有计入该操作。

## XWORK 工具结果与进程输出

[输出回执](../dev/release-materials/provenance/xrt-xwork-output-candidate-20261216.json)记录 xwork 3.11.0、ABI 10 新增的 20 个入口，累计覆盖 78/198 个函数、88 个常量。[第 22 至 28 个练习](../lib/bindings/xwork/README.md#记录工具结果和进程输出)从可复用的文本和二进制结果开始，依次介绍文件作用域、制品存储引用、分流、合流、配额与清理。示例直接提供输入字节，不启动外部程序。代理、工具注册和制品内容访问等 120 个入口另列。

- 工具文本和图像独立更新。写入失败保留原值，读取时得到独立副本。Windows 的部分格式化路径在 MIME 名称过长时没有写入末尾零字节，现于成功设置后补齐。上限为 31 字节，截断后可读原始字节。
- 传入目录时按标准库的 `FileRoot` 策略检查句柄，只在调用期间借用。上游自行取得目录引用。内存和显式路径入口独立编译，避免要求独立程序额外链接目录策略。显式路径创建失败时已存在的文件内容保持不变。
- `write` 可能在保存失败后继续接收数据。测试验证合并、截断、跨过预览上限时转写、写入中拒绝清理及结束后清理。快照直接保留上游对象，按需读取类型明确的属性。首次创建子目录、检查可选结束标记和解析有符号 JSON 计数时，XRT 会保留探测错误。适配只在相关操作中处理指定错误种类，保留内存不足和 I/O 等诊断。
- [故障测试](../lib/bindings/xwork/test/allocator/failures.xl)覆盖替换失败、目录和输出对象创建、写入缓冲、快照与重试。单独探测时，快照前 43 次分配逐个失败，调用前后存活块数相同。首次结束输出后，上游保留一把全局互斥锁，Windows 增加 24 字节，Linux 增加 96 字节。之后两次没有增加。库没有公开的对应清理入口，模块卸载后该分配是否回收仍待确认。

每端使用固定的 XRT Core 2.0.0 和实际编译器，从六包归档还原。Windows x64 和 Linux x64 各完成 222 次 JIT、221 次独立 AOT，以及 1152 次独立程序复跑。26 个共享消费者分别验证静态、动态链接、两次调用和物理卸载。虚拟内存不足和 WSL 中断影响的分组已在独立目录重跑，计数只含完整通过的结果。正式运行目录未修改，另行更新的 Core 2.1.0 尚需复测。此批产物基于工具批次规划分配失败修复前的上游，未调用该规划接口。上游后续修复 `3c6b7c93` 的结果单独记录。

### 输出成本与手写 C 对照

[手写 C](../lib/bindings/xwork/bench/reference.c)与 [xlang](../lib/bindings/xwork/bench/workload.xl)使用同一版本的原生库。每个平台分别选取静态和动态链接，交替启动九对进程。表中为四种组合的中位数范围，单位为微秒。冷调用测第一次操作，热调用测后续 160 次的每次均值。计入对象准备、核对及清理，排除进程启动。机器上同时运行其他工作，耗时只作本次观测。写盘与清理另作功能测试。

| 场景 | C 冷 | xlang 冷 | C 热 | xlang 热 | 额外 XRT 分配 | XWORK 申请次数 | 申请字节 Windows / Linux |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 写入并读回工具文本 | 1.1000 至 7.4000 | 24.7000 至 65.1000 | 0.0481 至 0.1606 | 4.4044 至 13.0162 | 5 | 1 | 5 / 5 |
| 设置并读回图像字节 | 5.2000 至 9.2000 | 35.2000 至 67.3000 | 0.0838 至 0.2275 | 5.2975 至 13.8219 | 6 | 1 | 3 / 3 |
| 共享文件作用域 | 0.8000 至 4.6000 | 27.0000 至 65.9000 | 0.0275 至 0.1269 | 5.0569 至 15.3038 | 4 | 1 | 8 / 16 |
| 打开目录并保留制品存储 | 30.7000 至 123.3000 | 85.6000 至 268.3000 | 10.5550 至 48.9537 | 71.9700 至 103.3894 | 19 | 1 | 24 / 24 |
| 写两条流并结束 | 10.3000 至 20.7000 | 57.3000 至 104.2000 | 0.7762 至 2.0931 | 13.7406 至 37.1106 | 10 | 3 | 880 / 880 |
| 再取计数快照 | 36.1000 至 76.8000 | 78.5000 至 170.2000 | 12.1487 至 45.7644 | 59.4356 至 118.1481 | 12 | 3 | 880 / 880 |
| 再取含文本的快照并读预览 | 35.7000 至 97.3000 | 76.9000 至 194.0000 | 35.8862 至 83.9594 | 67.1706 至 107.7606 | 13 | 5 | 1392 / 1392 |

另用私有源码包对每条路径计数 161 次。各场景同平台库内申请次数和字节数一致，结束时存活块均为零。文件作用域含两个原生 `long`，Windows 各占 4 字节，Linux 各占 8 字节。进程输出对象占 368 字节，两条流各分配 256 字节缓冲，读取文本预览时再分配两份缓冲。

工具输出和进程选项分别占 64 和 56 字节。C 对照使用栈记录，xlang 使用带生命周期管理的堆记录。文本入口有内嵌零字节检查。写入直接借用字节，读取工具结果和预览会生成独立的字符串或字节。制品存储场景还包括打开当前目录、查找句柄、88 字节的受检查借用记录及保留和释放存储引用。输入路径用 16 字节指针组合传递。访问快照时查询指定字段，创建视图、调用前后检查、处理错误和释放引用都有成本。

## XWORK 代理与工具目录

[代理回执](../dev/release-materials/provenance/xrt-xwork-agent-candidate-20261216.json)使用 XRT `3c6b7c93` 的 XWORK 3.11.0，ABI 10。新增 30 个入口，累计可调用 108/198 个函数并提供 95 个常量。两种代理配置初始化及两种创建方式共四个入口只提供原生默认回调配置，自定义回调及调用方持有的上下文仍待接入。另有 90 个入口尚未映射。[第 29 至 35 个练习](../lib/bindings/xwork/README.md#从创建代理到观察任务)依次演示默认值、定义、离线创建、工具目录、配置更新、运行循环和任务监视，均无需联网。

- 代理使用原生运行时、定义、存储和子取消令牌。会话由代理保留，客户端按需另持引用。代理限创建线程使用，每次调用检查会话写入权。显式关闭会话后，代理的普通调用会失败，此时仍可正常关闭代理。运行循环的进入和退出要配对。
- 工具信息保留对应世代的目录，按索引查找失败时旧行仍可读。并发配置更改成功后，新行能看到新配置，旧行保留原值。直接通过代理读取一行会额外获取一次目录快照并保留引用。
- [分配失败测试](../lib/bindings/xwork/test/allocator/failures.xl)逐个覆盖使用已有运行时创建代理的十处原生分配，再逐项触发宿主分配失败至创建成功。更新工具并发策略时逐个触发前十九处分配失败，检查目录世代和存活块计数，随后重试。进程输出首次结束时保留的互斥锁仍按前一回执单独跟踪。

Windows 和 Linux x64 各从六包归档还原，分别完成 274 次 JIT、273 次独立 AOT、1386 次独立程序复跑。32 个共享消费者验证静态与动态链接、两次调用和物理卸载。中断的 Linux 共享库测试 `snapshot_threads` 和 `task_reject` 重新执行，只计完整结果。两端均使用固定 Core 2.0.0。另行更新的 Core 2.1.0 仍需复验。正式运行目录未变。后续子代理目录修复 `12c4ab09` 不在本批产物内。

### 代理成本与手写 C 对照

[手写 C](../lib/bindings/xwork/bench/reference.c)和 [xlang](../lib/bindings/xwork/bench/workload.xl)使用同一安装包，按平台和链接方式分别交替启动九对进程。表中是四种组合的中位数范围，单位为微秒。冷调用测第一次操作，热调用测后续 160 次的每次均值。包括准备、检查和清理，排除进程启动。主机同时运行其他任务。每个包含代理的场景都从新会话开始，双方均有一次 XRT 重新分配。

| 场景 | C 冷 | xlang 冷 | C 热 | xlang 热 | 额外 XRT 分配 | XWORK 申请次数 | 申请字节 Windows / Linux |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 创建并保留代理定义 | 7.1000 至 10.3000 | 42.1000 至 98.4000 | 0.2381 至 0.6756 | 10.8981 至 34.9519 | 12 | 3 | 123 / 123 |
| 使用独立配置创建代理 | 74.3000 至 286.2000 | 125.5000 至 448.9000 | 7.9262 至 140.5619 | 30.4887 至 220.5331 | 16 | 14 | 67298 / 67312 |
| 使用运行时和定义创建代理 | 72.5000 至 279.5000 | 140.7000 至 485.2000 | 9.0719 至 146.1975 | 39.4963 至 216.7344 | 24 | 14 | 67296 / 67310 |
| 进入并退出运行循环 | 66.7000 至 306.0000 | 129.2000 至 495.1000 | 6.4994 至 163.3856 | 40.6887 至 251.7544 | 24 | 14 | 67296 / 67310 |
| 读取目录中的工具名 | 79.9000 至 336.5000 | 148.5000 至 542.0000 | 13.9781 至 135.3787 | 45.9575 至 264.1594 | 30 | 109 | 82444 / 82458 |
| 变更并发策略后读取串行组 | 83.8000 至 363.8000 | 146.6000 至 479.2000 | 14.1694 至 120.7600 | 41.7994 至 245.0581 | 33 | 128 | 85612 / 85626 |
| 检查任务监视摘要 | 73.2000 至 302.2000 | 149.2000 至 405.1000 | 6.5644 至 149.0400 | 38.5600 至 213.7994 | 24 | 14 | 67296 / 67310 |

另用私有源码包对每条路径计数 161 次。同平台两侧的库内申请次数和字节数相同，结束时存活块均为零。原生代理对象在 Windows 占 1040 字节、Linux 占 1056 字节，工作目录路径长度也会影响申请量。

C 对照在栈上保存配置和诊断，由调用者保留会话。xlang 为这些对象分配受管理的记录，检查字符串内嵌零字节，通过指针组合借用文本。创建代理时复制 296 字节配置或 192 字节选项到栈上，避免重入时改写调用者的配置。代理额外持有 32 字节记录，方法调用用 80 字节的作用域检查会话与活动状态。工具信息记录占 96 字节，包含原生字段和目录引用。读取工具名、串行组会复制字符串。任务监视将返回状态与原生摘要合并为一个 40 字节值。两侧都承担上游的路径解析、锁、目录复制和任务扫描成本。

## XWORK 批次规划、子智能体目录与恢复

2026-12-18 继续从 108/198 个函数和 95 个常量推进。当前锁定本地 XRT `cf0573f9`，包含子智能体技能复制失败时释放工具名称的修复。各阶段数字按原生函数签名去重，重载不另计。覆盖数字只表示语言入口已接通，未通过的场景仍列在下方。

| 累计函数 | 新增 | 练习 | 主要验证点 |
| --- | --- | --- | --- |
| 115/198 | 7 | 36–39 | 消息和响应中的工具批次规划、调度约束、行持有规划对象 |
| 127/198 | 12 | 40–44 | 目录替换、技能与工具复制、旧接口兼容、目录快照寿命 |
| 133/198 | 6 | 45–47 | 中断工具调用、可重试性、代理忙碌与工具目录换代 |
| 145/198 | 12 | 48–51 | 同步运行、恢复决策、独立结果、上下文压缩、只读子代理限制与运行时目录错误 |
| 146/198 | 1 | 52 | 通知只领取一次、复用缓冲区、释放任务后文本仍有效 |
| 152/198 | 6 | 53 | 制品元数据、分块读取、边界值、与磁盘文件逐字节比对 |

[教学范例](../lib/bindings/xwork/README.md#离线运行和恢复)使用本地会话回调。未决调用会整批预检，测试覆盖部分决定、重复 ID、写后验证、忙碌时拒绝新运行和结果复用。运行时工具注册尚未接入，配置恢复策略与注销目前只核对了缺失工具。只读子代理的独立会话、主动压缩、扩展恢复回调均需补成功路径。原有默认回调限制仍在，不能由映射数推断所有回调形态可用。

[候选验证回执](../dev/release-materials/provenance/xrt-xwork-run-candidate-20261218.json)记录了各批次的输入和结果摘要。Windows 在 133 个入口处完成全量源码和隔离安装包验证，145 和 152 两批只对新增用例验证。下表按不同快照分别统计，独立程序的重复执行另计。每个共享模块测试分别验证静态、动态两种链接，各调用两次后检查实际卸载。

| 快照 | Windows JIT | Windows 独立编译 | 追加执行 | 共享模块测试数 |
| --- | ---: | ---: | ---: | ---: |
| 133，完整回归 | 366 | 365 | 1,825 | 11 |
| 145，新增 8 项 | 32 | 32 | 160 | 4 |
| 152，新增 5 项 | 20 | 20 | 100 | 3 |

Linux 在隔离的 Debian x86-64 虚拟机中验证。133 批新增的 23 个源码用例分别通过 JIT 与独立编译运行，共 46 项。[后续 13 个源码用例](../dev/release-materials/provenance/xrt-xwork-run-linux-20261218.json)也分别通过这两种模式，共 26 项。Linux 测试采用 152 快照，Windows 独立安装包在此基础上为制品头补齐了显式依赖。此处尚不包含 Linux 安装包、共享模块和性能验收。

### 构建与性能检查

私有 SDK 的旧 XRT 头与公共声明布局不一致，导致回环调用中 TCP 拨号配置读取错位。构建时 `tools/stage_xrt_sdk_headers.py` 按快照核对源文件，并更新已有私有副本。独立编译 HTTP 适配器也会检查声明一致性。部分 MinGW 工具链默认产生 BigObj，静态归档使用临时标准 COFF 成员并复核节数与外部符号，保留原始对象用于生成动态库。

133 个入口的 Windows 对照以相同的原生提供程序分别运行手写 C 和 xlang。每个场景测量 5 对样本，每次热测 100 轮。静态和动态的分配中位数一致。时间测量受到并行编译与虚拟机负载影响，不作为性能达标证据。

| 场景 | C 的 XRT 分配 | xlang 的 XRT 分配 | 差值 | 两端 XWORK 内部分配次数 | 两端 XWORK 内部申请字节 |
| --- | ---: | ---: | ---: | ---: | ---: |
| 工具批次 | 68 | 106 | +38 | 123 | 83,438 |
| 子智能体目录 | 12 | 47 | +35 | 28 | 68,969 |
| 恢复快照 | 12 | 47 | +35 | 19 | 67,374 |

三项均含运行时、会话与代理初始化。XWORK 内部计数来自独立的分配器测试，31 项场景各 161 轮，C 和 xlang 对应申请次数、字节数一致，结束时无存活分配。全流程的 XRT 分配差值仍需定位，不能把差值全部归给新增接口，也未满足零桥接开销。以上均为隔离候选包，未迁移旧包或更新正式交付索引。

后续 145 和 152 批也完成了 Windows 静态及动态对照。模型调用和恢复使用相同的 XLLM 本地回答构造器，制品查询测量的是空目录路径。152 批共 35 个场景的 XWORK 分配器对照一致。

| 场景 | C 的 XRT 分配 | xlang 的 XRT 分配 | 差值 | 两端 XWORK 内部分配次数 | 两端 XWORK 内部申请字节 |
| --- | ---: | ---: | ---: | ---: | ---: |
| 本地模型运行 | 12 | 48 | +36 | 23 | 70,839 |
| 恢复已保存的用户消息 | 12 | 51 | +39 | 25 | 70,912 |
| 领取任务通知 | 14 | 50 | +36 | 27 | 71,757 |
| 查询缺失的制品 | 3 | 14 | +11 | 4 | 65,904 |

## XWORK 的 MCP 服务和客户端

[候选回执](../dev/release-materials/provenance/xrt-xwork-mcp-candidate-20261218.json)记录了从 152 增至 173 个函数的验证结果。[第 54 至 57 个练习](../lib/bindings/xwork/README.md#管理-mcp-服务)无需外部服务。服务配置支持标准输入输出、HTTP、工具名单、环境项和协议选择。代理的工具目录借用客户端持有的工具代理，刷新成功后会保留对应客户端，直到代理销毁。

- Windows 对 4 个范例和 4 个测试完成 32 项 JIT、32 项独立编译和 160 次追加执行。4 个测试均验证静态及动态共享模块的重复调用与卸载。Linux 同组源码 JIT 和独立编译各 8 项。
- 另用 `tools/check_xwork_mcp.py` 启动本地 Python 标准输入输出服务。Windows 的源码、静态和动态模式与 Linux 源码模式分别通过 JIT 及独立程序。测试核对握手、工具清单、资源读取与每次实际调用，覆盖关闭客户端后由代理发起调用，以及缺少必填参数时在本地拒绝请求。
- 上游在两个位置对可能缺失的 JSON 字段 `required` 调用 `xrtValueCount`。缺失时返回零，但在 XRT 留下参数错误，足以让成功的 MCP 调用抛出异常。当前只在编译 XWORK 实现时将空指针的计数直接视为零，保留非空输入的原函数及错误。未修改锁定头文件。待上游加空值检查后移除此兼容处理。
- Windows 静态和动态对照中，服务登记和未连接客户端场景每轮 XRT 分配均为 C 4 次、xlang 21 次。XWORK 内部分别为 11 次、67,070 字节和 9 次、67,000 字节，37 个场景的原生分配统计全部一致。授权回调、取消令牌和 HTTP 系列传输仍需独立验收。

## XWORK 异步运行

新增 9 个原生入口、6 个状态常量，累计 182/198 个函数，125 个常量。[第 58 至 60 个范例](../lib/bindings/xwork/README.md#启动异步任务)分别介绍创建、等待超时和恢复。支持普通提示和图文消息创建、取消、重复等待、查询状态和运行中关闭。工作线程独占会话，结束后由创建线程收回。后台运行不支持语言回调、授权提供器或外部取消令牌，恢复决定由原生库复制。运行时协议没有改动，XLLM、XLLM-Session 和 XWORK 的会话访问约定发生变化，需要配套使用。

## XWORK 会话执行器

绑定和解绑使已接入的函数达到 184/198 个。执行器持有代理并使用该代理的会话，保留 XWORK 原生的批量执行、权限和结果所有权。[练习 61](../lib/bindings/xwork/README.md#让会话驱动工具调用)演示会话驱动。专项测试由本地回调请求一次内置 read，核对临时文件内容、两轮模型调用、一次工具执行、代理忙碌状态、解绑顺序和会话关闭后的拒绝行为。

[异步与执行器回执](../dev/release-materials/provenance/xrt-xwork-async-candidate-20261218.json)覆盖这两批新增的 13 个程序。Windows 源码和候选包三种链接方式合计通过 52 次 JIT、52 次独立编译运行，独立程序额外运行 260 次。9 项共享模块测试分别以静态和动态依赖连续调用两次后卸载。Linux 在仅开放回环的 Debian 虚拟机完成相同 13 项源码 JIT 和独立编译运行，另复验 3 项会话用例。执行器改动前，Windows 还通过 XLLM 的 69 项、XLLM-Session 的 123 项源码回归，改动后重跑了会话分配失败和 MCP 子进程验证。

40 组提供者分配计数与 C 一致且无残留。静态和动态包的整段场景仍有差距，异步创建、等待和绑定执行器的 XRT 分配中位数分别为 C 的 15、16、12 次和 xlang 的 49、53、39 次。此处没有给出耗时或零开销结论。

### XWORK 自定义工具

[候选回执](../dev/release-materials/provenance/xrt-xwork-tools-candidate-20261219.json)覆盖从 184 到 196 个函数的 12 个入口。可在运行时和代理上注册工具、按来源原子替换，V2 回调可声明资源、准备请求标识、写入文本和图片、保存制品。[第 62 和 63 个练习](../lib/bindings/xwork/README.md#注册自己的工具)分别演示注册和两轮模型调用。

原生目录保留线程安全的引用，语言回调由处理器持有。关闭处理器不影响目录说明和已取得的行。旧条目和非创建线程的调用均会在进入语言回调之前被拒绝。已验证回调内关闭、过期视图、重复名称回滚、描述时路径不存在、图文结果逐字节回读和制品读取。原生路径探测发现目标不存在时，适配层只处理本次探测产生的 XERR_NOT_FOUND，保留查找结果及工具自己的失败分支。检查脚本锁定上游 7 个调用位置。当前没有开放原生内存转移形式的旧版工具回调。

Windows 6 个新增程序经源码和三种候选包链接方式累计通过 24 次 JIT 和 24 次独立编译运行，额外运行 120 次。4 项共享模块测试分别通过两种链接及卸载。Linux 虚拟机通过同批 6 项源码 JIT 和独立编译运行。42 个场景的提供者分配与 C 一致，注册和替换的完整场景仍分别多 36、42 次 XRT 分配。

### XWORK 进程额度和 MCP 授权

新增进程所有者、运行时授权提供器，函数名核对达到 198/198。上游都是借用型回调。[第 64 和 65 个练习](../lib/bindings/xwork/README.md#管理进程额度和-mcp-授权)介绍绑定和解绑。进程采用原生额度计数和独立引用，支持在代理销毁后归还额度。授权提供器由调用方持有，不接受工作线程进入语言回调。运行时发布前先设置稳定的原生回调和上下文，授权对象通过运行时地址查找。继续保留代理配置回调和工具执行方式的范围限制。详细范围见检查工具生成的 mapping.scope。

Windows 和 Linux 源码各通过这批 6 项 JIT 及独立编译运行。两端都通过独立的标准输入输出和 HTTP 回环验证，HTTP 对端在首次发现请求时返回 401，验证一次刷新和后续工具目录请求。Windows 自动、静态、动态链接的候选包通过这一批 6 项测试及范例。Linux 使用 Debian x86-64 虚拟机，只有回环接口。

Windows 共享模块测试 owner_authorization 连续两次返回预期值，卸载后宿主发生 0xC0000005。独立诊断中 50 次有 6 次在卸载后的工作线程记录到同一模块偏移 0xe8223。旧编译器完整回归中 async_drop 的自动链接独立程序另有一次 420 秒超时，单独运行同一文件 24 次均通过。原始记录保留在本机 build/xrt25 下。两项均须保留单独的复验结论。

## 2026-12-19 联合检查

[候选回执](../dev/release-materials/provenance/xrt-extension-candidates-20261219.json)记录上游版本、配套编译器、分包结果和本机原始报告摘要。XRT 基线为 `cf0573f965b6b836d25bdbe43e543fcbe6e1dfca`。所有产物位于 `build/xrt25/resume19`，未替换 `release`、旧包或现行交付索引。

### 25 个源码包与范例

[打包与检查工具](../tools/check_xrt_examples.py)先核对上游、声明清单、包依赖与输入摘要，再把 25 个包安装在同一份配套工具旁。XACME 从 `upstream` 目录核对声明、实现和许可证，沿用编译器内置的原生提供者。Windows 的 `all2/report.json` 记录 469/469 个范例目录下的 `.xl` 文件通过 `xl check`，其中包含公共辅助文件。[运行检查工具](../tools/check_xrt_sample_runs.py)按包各选一个离线或本机回环范例，清除包路径覆盖，检查 JIT 输出、独立程序输出和实际编译输入。`runs2/report.json` 中 25/25 通过。XMQTT 原生包增加的课程单独计数。

复验时选择用当前源码构建、带有新时钟符号和共享模块退出检查的编译器。`$xl` 指向其可执行文件，`$stamp` 指向同次构建生成的 TCC 资源戳，`$out` 选择新目录。

```powershell
python tools/check_xrt_examples.py --xl $xl --xrt D:/git/xrt --compiler-stamp $stamp --out "$out/packages" --jobs 4
python tools/check_xrt_sample_runs.py --stage "$out/packages" --out "$out/runs" --jobs 4
```

本机可直接运行本次候选目录中的课程。

```powershell
$bin = 'build/xrt25/resume19/all2/win_x64'
& "$bin/xl.exe" run "$bin/extlibs/xcron/examples/schedule_job.xl"
& "$bin/xl.exe" run "$bin/extlibs/xredis/examples/client_ping.xl"
```

### XWORK 共享模块与异步退出

重新逐名核对 198 个语言入口和 125 个常量，10 个入口仍有回调或所有权限制。Windows 完整 XRT 预编译对象现与裁剪构建共用线程退出检查。[退出测试](../tools/check_shared_worker_retirement.py)让工作线程停在退出清理阶段，确认这时无法卸载，清理完成后可重试并卸载。前后两个候选编译器均通过此检查。

73 项共享模块用例各以静态和动态方式链接，每个模块连续调用两次再卸载。`owner_authorization` 和 `async_drop` 还按每个用例、每种链接方式各重复装卸 50 次，合计 200 次。`async_drop` 自动、静态、动态三种独立程序各追加运行 50 次，最长 0.125 秒。未复现上次卸载崩溃或超时，异步超时的触发原因仍未确定。以上仅覆盖本次 Windows 候选。

### XCRON 调度器

7 个调度器入口合入源码包及原生变体，连同表达式与日历共 16/16。补入 `__xrtNowWithSubMs` 和 `__xrtEventWaiterWaitUntil` 的签名检查和链接清单。调度器保留任务闭包，显式移除、最后一次触发和关闭时释放。跨线程唤醒只需持有独立句柄。新课包括[按秒执行](../lib/bindings/xcron/examples/schedule_job.xl)和[跨线程唤醒](../lib/bindings/xcron/examples/wake_scheduler.xl)。

Windows 源码包的 9 个示例和 3 项测试均通过 JIT 与独立 AOT。原生变体通过 38 次 JIT、37 次独立 AOT、6 次共享模块验收。Linux x86-64 虚拟机中的源码包通过相同 12 个程序的 JIT 与独立 AOT。Linux 原生变体仍需复验。Windows 成对基准中，128 次调度器创建、注册、移除、轮询和销毁分别记录 C 的 384 次和 xlang 的 1280 次分配，均已释放。每轮多 7 次，未达到零额外分配要求。旧 `crontab` 的时区、描述能力也仍需迁移。

### XREDIS 与 XMQTT

首轮联合运行有 24/25 包通过。XREDIS 的 `binary_set.xl` 在生成 C 时发现结构大小与 SDK 不一致。更新 XREDIS 和 XMQTT 的 `xnetstreamconfig` 声明，按顺序补入 `SendBuffer` 和 `ReceiveBuffer`。两个字段都以字节计，零值让对应方向沿用引擎设置。[PING](../lib/bindings/xredis/examples/client_ping.xl) 和 [MQTT 转发](../lib/bindings/xmqtt/hosted/examples/forward_a_local_mqtt_message.xl)均检查默认值，并配置不同的发送和接收缓冲区。

XREDIS 在 Windows 重新核对 215 个函数、297 个常量、568 个上游记录字段和 12 种回调。37 个可执行范例和 79 项测试均通过源码 JIT 与独立 AOT。范例目录另有一份共用的 TLS 身份材料。`binary_set.xl` 输出 `SET 31`，`client_ping.xl` 输出 `PING -> PONG`。

XMQTT 原生包单独安装在 `mqttwin4`。本机 GCC 15.2 为静态归档生成了 `__emutls_get_address` 依赖。现在打包时会拒绝该输入，允许通过 `--static-clang` 指定 Clang 为归档提供者生成 Windows 原生 TLS，并保留按函数裁剪。动态库仍用 GCC 构建。标准库 WebSocket 升级与 MQTT 升级流同时启用时，压缩协商也要求压缩流实现。已补足该依赖并复验 [WebSocket 发布](../lib/bindings/xmqtt/hosted/examples/publish_over_websocket.xl)。

Windows 原生包的 22 个附加课程文件中，21 个程序通过 JIT 和静态 AOT，输出一致。`ws_loopback_peer.xl` 是辅助模块，只检查语言和在范例中的使用。TCP 转发还通过动态 AOT。日志工作线程覆盖自动、静态和动态独立程序，以及静态和动态两种下游共享模块。JIT 使用动态库，强制静态 JIT 仍按预期拒绝需要加载器处理的线程局部存储。

下一步继续推进 XSSH、邮件和 HTTP 的语言层缺口，复验 Linux 原生变体和跨回调生命周期，完成逐库成本对照与旧包迁移。上述结果不能替代 25 库的最终双平台验收。

## 2026-12-19 邮件四库写入调用方缓冲区

[候选回执](../dev/release-materials/provenance/xrt-mail-writers-candidate-20261219.json)记录了四库映射、实际受测文件、宿主、原生包、测试报告和性能样本的哈希。上游为 `cf0573f9`。本次增加 27 个公开函数的语言映射，四库合计从 114/280 增至 141/280（50.4%）。42 个范例均可在离线环境运行。

- XMAIL 增加 22 个写入入口。示例覆盖[附件缓冲区复用](../lib/bindings/xmail/examples/reuse_attachment_buffer.xl)、[合并文件名](../lib/bindings/xmail/examples/write_filename.xl)和[短写后重试](../lib/bindings/xmail/examples/retry_short_write.xl)。
- XIMAP 增加 3 个入口，示例演示[写入命令](../lib/bindings/ximap/examples/write_command.xl)和[还原邮箱名](../lib/bindings/ximap/examples/unquote_mailbox.xl)。[POP3](../lib/bindings/xpop3/examples/write_command.xl) 和 [SMTP](../lib/bindings/xsmtp/examples/write_command.xl) 各新增 1 个命令写入入口。

省略输出缓冲区只查询长度。写入使用 `Buffer.length` 作为可写上限。文本额外预留一个结尾零字节，二进制结果按长度分配。调用方可传入 `xmail.WriteReport`。原生写入函数返回时，先保存状态和有效长度，再由语言层抛出原始错误。格式错误未给出长度时，`hasSize` 为假。调用在进入原生函数前失败时报告不会更新。报告不持有输入和输出，关闭后别名失效。详见[使用说明](../lib/bindings/xmail/README.md)、[容量边界](../lib/bindings/xmail/test/write_buffer.xl)和[故障注入与重试](../lib/bindings/xmail/test/write_report.xl)。

| 平台和范围 | 用例 | JIT | 独立 AOT |
| --- | ---: | ---: | ---: |
| Windows x64 四库源码 | 90 | 90 | 90 |
| Windows x64 四库原生包 | 94 | 278 | 274 |
| Linux x64 写入专项源码 | 13 | 13 | 13 |
| Linux x64 写入专项原生包 | 17 | 47 | 43 |

普通原生用例覆盖自动、静态和动态三种选择。四项额外用例验证拒绝错误的 ABI 和符号，每项运行两种 JIT 和一种动态 AOT。Windows 还检查了 5 个用例的静态与动态共享模块，每个调用两次，10 个模块均实际卸载。Linux 在无外网的 QEMU 客户机中使用 Debian GCC 12.2 构建原生包。首轮缺少 `libxl.so`，补齐匹配运行库后 30 项通过。Linux 尚未重跑四库全套用例和共享模块。Windows 联合复验覆盖 25 包、476 个范例目录文件（含辅助源文件）的 `xl check`，每包各选 1 个程序运行 JIT 和独立 AOT。

Windows 写入性能对照使用四库 `bench/write.xl` 和手写 C，分别运行静态、动态两种链接。每组交替先后顺序运行 9 对进程，首次调用后重复 1,000 次。表中为各组预热后单次调用中位数的范围，单位为微秒。

| 场景 | C | xlang |
| --- | ---: | ---: |
| 查询所需长度 | 0.0125–0.0470 | 1.1723–2.1315 |
| 复用输出缓冲区 | 0.0346–0.0966 | 2.2543–3.2862 |

16 组首次及预热调用的 XRT 分配计数均为零，不含准备工作。计时期间还有其他任务运行，结果用于定位开销。隔离实验中，为省略报告的 POP3 调用单设入口后，静态查询从 1.1904 降至 0.8861 微秒，动态从 1.1723 降至 0.9586 微秒。该实验尚未合入。仍需降低调用耗时并补测 Linux。

本轮原生包未启用联网。隔离生成的 4,055 个宿主符号通过声明检查，对 448 个模块根的预处理确认 `__xrtNetConnect` 属于 `XRT_MODULE_NET_TCP_DIAL_SYNC`，`__xrtNetStreamRecv` 和 `__xrtNetStreamWait` 属于 `XRT_MODULE_NET_TCP_SYNC`。下节记录匹配宿主的构建和验证。

## 2026-12-19 邮件传输宿主

[双平台回执](../dev/release-materials/provenance/xrt-mail-transport-host-candidate-20261219.json) · [复验命令和错误定位](../dev/extlibs/xrt-integration/xmail-transport-20261219/README.md) · [检查脚本](../tools/check_xmail_transport.py)

在编译器中登记上述 3 个接收绝对截止时间的入口。生成符号表前核对 XRT 原型，独立程序按实际启用的同步 TCP 模块提供函数。四库完整目标文件检查中，缺失宿主符号从 3 个降为 0 个。Windows 的 `xl.dll`、`xlc.dll` 和 Linux 的 `libxl.so`、`libxlc.so` 均逐项验证 4,055 个导出。Linux 在 QEMU 客户机中只启用回环接口。交叉编译 TCC 时缺少生成头 `tccdefs_.h`，核对 TCC 源码一致后沿用同版生成头，重新构建成功。

[原查询程序](../dev/extlibs/xrt-integration/xmail-transport-link-20261214/main.xl)在旧 Windows 候选上查询三项均返回假。新宿主在 Windows 和 Linux 上的 JIT、独立 AOT 均返回真，未知符号仍查询失败。两端还各运行了一次 JIT 和一次独立程序的真实回环收发。使用内置 `NetEngine` 和 `NetResolver`，先检查无效端口与已过期的截止时间，再分段接收欢迎语，发送 `EHLO test`，核对回复和对端收到的字节，关闭并等待资源退出。通信限定在本机明文 TCP。

新 Windows 宿主重新检查 25 包范例，476/476 个文件通过 `xl check`。每包选取 1 个范例，25/25 均通过 JIT 和独立 AOT。按 `lib/bindings/<包名>` 下各目录递归统计，25 包现有 476 个范例、692 个测试、123 个性能对照和 129 个语言绑定 `.xl` 文件。文件数包含共用代码，不等于实测程序数。

本轮宿主验证使用测试专用的原生适配代码。尚未将网络配置或联网客户端计入语言映射。下一步要接入网络配置、连接与关闭过程，复验引擎和解析器的借用期、TLS 与取消行为，再迁移旧组合包。以上候选均未覆盖 `release/` 运行目录。

## 2026-12-19 XMAIL 网络配置

[候选回执](../dev/release-materials/provenance/xrt-mail-network-config-candidate-20261219.json)记录了上游 `cf0573f9` 下的映射、构建输入、测试结果和性能样本。本轮新增两个公开函数，XMAIL 的语言映射达到 89/89，配有 21 个独立范例。邮件四库合计 143/280（51.1%），共 44 个范例。其余 137 个接口分布在 XIMAP（65）、XPOP3（38）和 XSMTP（34）。

[网络参数](../lib/bindings/xmail/examples/check_mail_settings.xl)示范初始化拨号、分片与写入上限。[TLS 与 STARTTLS](../lib/bindings/xmail/examples/check_mail_tls.xl)示范传入受管的 TLS 校验上下文。`NetConfig` 保存可复制的配置值，校验时借用引擎和解析器，只在调用期间使用主机名与 TLS 参数。测试覆盖嵌入零字节、主机名长度边界、已关闭的资源、无效配置和恢复重试。此前一次失败的诊断会干扰下一次有效校验，现已为每次校验单独保存和清理错误。

| 平台 | 包类型 | 用例 | JIT | 独立 AOT |
| --- | --- | ---: | ---: | ---: |
| Windows | 源码 | 93 | 93 | 93 |
| Windows | 原生 | 97 | 287 | 283 |
| Linux | 源码选测 | 7 | 7 | 7 |
| Linux | 原生选测 | 11 | 29 | 25 |

Windows 另通过 47 项工具测试。网络校验、写入报告和 MIME 树三组共享模块均覆盖静态和动态两种选择，连续调用两次后确认 6 个模块实际卸载。Linux 在禁用外部网络的 QEMU 客户机中用 Debian GCC 12.2 构建四库。初版先通过 24 项，表中只列按需编译版的结果。Windows 联合复验检查了 25 包的 478 个范例文件，每包另选一个程序，25/25 通过 JIT 和独立 AOT。按目录递归统计另有 693 个测试、124 个性能对照和 130 个绑定源码 `.xl` 文件，均含公共代码。

`network.c` 按校验调用选入。Windows 核对 39 份源码和 117 份原生编译记录，3 个需要网络校验的程序均选入该文件，其余 36 个均未选入。以离线 `compose_header` 为例，初版静态和动态独立程序分别为 730,624 和 2,340,864 字节，本次全量回归的产物降至 601,088 和 2,233,856 字节。和接入网络前同一宿主的 308,736 和 745,984 字节相比，体积仍需优化。

| 预热操作 | 静态 C（μs） | 静态 xlang（μs） | 动态 C（μs） | 动态 xlang（μs） |
| --- | ---: | ---: | ---: | ---: |
| 初始化 | 0.0563 | 0.2970 | 0.0593 | 0.2678 |
| 校验 | 0.0221 | 3.3485 | 0.0253 | 3.2599 |

Windows 并发负载下各做 9 对交替测量，每轮预热段 1,000 次，列出每次操作的耗时中位数。两侧预热段均未新增 XRT 分配。校验包含受管资源借用和诊断处理，耗时差距明显，零桥接开销仍待验证。

另用两个隔离的 XSMTP 源码原型做 Windows 本机明文回环，JIT 和独立 AOT 均通过。服务端逐字节检查 EHLO、跨片段 DATA 点号转义、BDAT 二进制传输和退出，另测无效超时后的续写。原型未计入上表或语言映射。尚未验证真实 TLS 握手、外部邮箱和 Linux 共享模块，未替换旧包或安装到正式运行目录。

## 2026-12-19 原生包首项依赖

XSMTP 的首个强未定义引用是 `__xrtMailAuthEncode`。`nm -u` 的第一行在读取时失去了前导空格，打包工具却要求每一行都以空白开头，导致误报缺少这个引用。通用原生包构建和 XLLM 依赖检查现在逐行识别 `U`，跳过弱引用、定义和不完整行。可用 `python -m unittest discover -s tools -p test_xrt_undefined_symbols.py` 复验。

在 `build/xrt25/config19/smtp2/trial2` 中用同一份 Windows 目标文件重新验证。XSMTP 的 25 个 XMAIL 依赖已全部识别，其中 17 个是库间私有入口。隔离实验只在测试用 XMAIL 动态库导出这些私有入口。静态、动态、自动选择分别通过一次 JIT 和一次独立 AOT，服务端每次核对 16 段实际输入。三份编译记录确认自动与静态选择了两个归档，动态选择了两个 DLL。尚需明确跨包的私有接口约束，实验产物未安装。

## 2026-12-19 邮件库间版本检查

XMAIL 的 17 个 SMTP 私有依赖在源码、静态归档和动态库中采用带版本的同一组符号。符号名含上游 `xmail.h` 的 SHA-256 前 20 个十六进制字符。打包时核对完整的上游文件、XRT 头文件、依赖清单和目标文件实际定义，动态库只在原有 89 个公开函数和绑定入口之外导出这组带版本的私有符号。私有符号不计入语言映射。共享声明从锁定头文件原样抽取，涵盖传输、文本和认证。

Windows 在 `build/xrt25/smtp19/v1` 隔离构建四库。48 项工具测试、5 项源码用例及 9 项原生用例通过。检查包括依赖增减、错误版本的拒绝、网络参数、写入与四库的原生绑定诊断。该轮仅验证依赖准备和既有行为。

## 2026-12-19 XSMTP 会话与提交

[候选回执](../dev/release-materials/provenance/xrt-smtp-session-candidate-20261219.json)对应 XRT `cf0573f9`。新增 34 个会话和提交入口，连同 9 个离线函数共覆盖 43 个函数和 28 个常量及枚举值。四个邮件库合计 177/280，含 XMAIL 89/89、XIMAP 36/101、XPOP3 9/47、XSMTP 43/43。25 包的范例、测试、性能和绑定源码目录分别有 481、700、125、132 个 `.xl` 文件，含辅助文件。Windows 上重新核对了 25 包的源码输入。481 个范例文件通过 `xl check`，每包另抽一个程序通过 JIT 和独立 AOT。

从[配置检查](../lib/bindings/xsmtp/examples/client_settings.xl)、[认证选项](../lib/bindings/xsmtp/examples/auth_settings.xl)到[本机发送](../lib/bindings/xsmtp/examples/send_local_message.xl)都可单独运行。会话保留网络引擎，打开后即可释放解析器。回复保存最后一行的独立字节副本，覆盖非 UTF-8、连续命令和分配失败后重试。XMAIL 消息按 34 个参数生成提交声明，支持独立信封、密送收件人和拒收后重置事务。回环端核对跨片段的 DATA 点号转义、二进制 BDAT、取消、HELO 回退、TLS 下的 PLAIN 拒绝与重试。

XSMTP 原生库向宿主请求 10 个 XRT 入口，向同版本 XMAIL 请求 8 个公开入口和 17 个带版本的私有入口。24 个 XSMTP 内部符号仅在库内使用。Windows 的 22 份源码与 66 份原生编译输入记录表明，10 个使用会话的程序引入适配器，12 个离线程序均未引入。可按[开发验收说明](../lib/bindings/xsmtp/README.md#开发验收)重建。另用 `tools/generate_xsmtp_submit.py` 检查提交声明，用 `tools/check_xrt_shared_consumer.py` 检查卸载。

Windows 在 `build/xrt25/smtp19/w4` 通过 86 项工具测试、上游静态和动态协议测试。22 项源码用例通过 22 次 JIT 和 22 次独立 AOT。安装包另含一项绑定诊断，共 23 项、68 次 JIT 和 67 次独立 AOT。6 个会话测试的静态和动态独立程序各重复 20 次，240/240 通过。8 个共享模块用例分别以静态和动态方式连续调用两次，16 次实际卸载通过。

STARTTLS 的早期 Linux 回环失败记录保存在 `v2/linux` 和 `v3/linux`。先为隔离系统补齐本机名称解析，修正测试端过早关闭连接的时序。随后复现了握手末尾与首条加密 EHLO 同时到达时，测试端仍在等待新的 TCP 输入的问题。现在阻塞读取前会先推进已收到的 TLS 数据。[回归测试](../lib/bindings/xsmtp/test/session_starttls.xl)既运行普通交换，又主动合并两条记录，检查升级后重发 EHLO 和替换能力位。

Linux 在无外部网卡的 Debian x86_64 虚拟机内重建两库。`v4/linux` 的 12 项源码与 14 项原生用例全部通过，共 52 次 JIT、50 次独立 AOT。包括 XMAIL 网络配置、两库的绑定诊断、XSMTP 新增的 7 项测试和 3 个新范例，另回归离线缓冲区写入。`v5/linux` 的共享模块首轮通过 7/8 项。动态 STARTTLS 连续调用中有一次测试端接收失败，原始日志已保留。

`v6/linux` 使用相同宿主和两库的静态、动态产物哈希，原始共享测试保持不变。将并行任务数从 3 降到 2 后，8/8 项通过，覆盖 16 次实际卸载。再单独验证动态 STARTTLS 和直接 TLS，每项追加 4 轮，每轮连续调用两次并卸载，全部通过。独立的诊断程序另跑了 8 次，记录了握手与首条加密命令分开和合并到达时的处理进度。首轮动态模块偶发失败的根因仍未确定，保留为稳定性待验项。

Windows 同库手写 C 对照中，省略授权标识曾让每次校验额外分配一次。现在短参数重载直接传空视图，静态和动态两组的额外分配均降到零。下表为 13 对测量、每轮 1,000 次的预热后中位数，单位为微秒。

| 操作 | 静态 C | 静态 xlang | 动态 C | 动态 xlang |
| --- | ---: | ---: | ---: | ---: |
| 客户端配置初始化 | 0.0819 | 0.2951 | 0.0880 | 0.3207 |
| 认证参数校验 | 0.0209 | 0.1575 | 0.0243 | 0.1596 |
| 本机 NOOP | 99.8540 | 99.2361 | 427.1667 | 395.3465 |

初始化和认证校验的两侧均无分配或重分配，耗时差距仍在。NOOP 包含同一个 xlang 回环服务端和网络队列，测试机同时有其他负载，不能据此判定桥接成本。还复跑了 12 项离线对照。未验证外部邮箱，LOGIN、XOAUTH2 和 OAUTHBEARER 仅验证配置。尚未通过全部性能门槛、替换旧包或安装到正式运行目录。

## 2026-12-19 XPOP3 会话与收信

[候选回执](../dev/release-materials/provenance/xrt-pop3-session-candidate-20261219.json)对应 XRT `cf0573f9`。新增 38 个入口，连同离线功能覆盖 47 个函数、27 个常量与枚举值。邮件四库共映射 215/280 个函数，含 XMAIL 89/89、XSMTP 43/43、XPOP3 47/47 和 XIMAP 36/101。四库共有 50 个范例文件。25 包的范例、测试、性能和绑定源码目录分别有 484、706、126、133 个 `.xl` 文件，含辅助文件。Windows 重新核对 25 包的源码输入，484 个范例文件通过 `xl check`，每包选取一个程序通过 JIT 和独立 AOT。

新增[配置校验](../lib/bindings/xpop3/examples/client_settings.xl)、[认证方法](../lib/bindings/xpop3/examples/auth_settings.xl)和[本机收信](../lib/bindings/xpop3/examples/read_local_message.xl)三个独立范例。客户端按需借用解析器、证书和取消令牌，保留网络引擎。直接 TLS 和 STLS 升级使用本机教学证书，升级后重新协商能力。明文 USER/PASS 只用于回环测试并显式开启，默认策略拒绝明文认证。

[多行协议测试](../lib/bindings/xpop3/test/session_wire.xl)用真实回环连接核对邮箱统计、列表、唯一标识、手工认证交换、删除标记与重置。多行读取区分空行和结束标记，恢复转义点和 CRLF。字节、同步写入回调和独立 XMAIL MIME 树三种收信方式分别验证。另测回调拒收、大小超限、中止后释放、二进制状态行和分配失败重试。打包检查 17 个宿主入口、6 个 XMAIL 公开入口和 16 个带版本的私有入口。30 个内部符号仅在库内使用。源码和三种原生链接的 80 份输入记录确认 9 项会话程序选中适配器，11 项离线程序未引入。

Windows 在 `build/xrt25/pop19/v3` 通过 93 项工具测试，原始 UIDL 测试覆盖边界长度和全部 256 种字节。20 项源码用例通过 20 次 JIT 和 20 次独立 AOT。21 项原生用例包括绑定诊断，通过 62 次 JIT 和 61 次独立 AOT。6 项会话测试以自动、静态、动态三种方式分别重复运行独立程序 20 次，360/360 通过。7 项共享模块用例覆盖静态和动态两种方式，每项连续调用两次，14 次实际卸载通过。

Linux 在禁用外部网卡的 Debian x86_64 虚拟机内分两轮验证。`build/xrt25/pop19/v2/linux` 用隔离候选重建原生包，9 项源码和 11 项原生用例通过。直接 TLS、STLS、多行收信和失败恢复这 4 项还通过静态、动态共享模块的连续调用和 8 次实际卸载。`v3/linux` 从仓库取其余 12 项源码用例，覆盖补充的配置和回复所有权测试。两轮合计通过 52 次 JIT 和 50 次独立 AOT，包含全部 20 项 XPOP3 源码用例以及 XMAIL 配置和绑定诊断。包内实现、清单与实际执行的各项测试输入均已逐字节核对。Linux 原生和共享测试只覆盖选定用例。

[同库手写 C 对照](../lib/bindings/xpop3/README.md#开发验收)在 Windows 运行 13 对样本，每轮 1,000 次。预热后每次操作的中位耗时如下，单位为微秒。

| 操作 | 静态 C | 静态 xlang | 动态 C | 动态 xlang |
| --- | ---: | ---: | ---: | ---: |
| 客户端配置初始化 | 0.0816 | 0.2774 | 0.0836 | 0.2764 |
| 认证参数校验 | 0.0180 | 0.1526 | 0.0245 | 0.1612 |
| 本机 STAT | 83.8619 | 102.0169 | 79.6555 | 79.1752 |

前两项均无分配和重分配，调用仍有额外耗时。STAT 包含同一 xlang 回环服务端和网络队列，机器同时有其他负载。另复跑 12 项离线对照。尚未通过零桥接开销验收。未连接外部邮箱，XOAUTH2 和 OAUTHBEARER 仅测配置。未替换旧包或安装到正式运行目录。

### 2026-12-19 · XMAIL 的三个协议依赖

XMAIL 公开入口仍为 89 个。对同一份锁定源码，SMTP、POP3、IMAP 分别引用 17、16、20 个带版本标识的内部符号，合并后为 21 个。新增的传输读写、启用压缩和压缩状态查询仅供 IMAP 使用。构建时分别核对三种协议实际引用的符号，防止某个协议误用同包内其他协议的专用入口。

Windows 隔离试验 `build/xrt25/imap19/checkpoint.json` 验证完整 IMAP 原生提供方可承载原有的 36 个语言入口。随后从仓库重建 XMAIL、XSMTP 和 XPOP3，93 项工具测试通过。三包的绑定诊断、网络配置和两项本机收发范例合计通过 15 次 JIT 与 12 次独立 AOT，见 `build/xrt25/imap19/v2/run/combined.json`。本次不增加 IMAP 语言覆盖计数。

### 2026-12-19 XIMAP 会话与邮箱

[XIMAP](../lib/bindings/ximap/README.md) 在 36 个离线函数基础上增加 65 个会话函数，覆盖锁定上游 101 个公开函数与 84 个常量和枚举值。四个邮件包的函数映射共 280/280。新增范例分别演示[配置](../lib/bindings/ximap/examples/client_settings.xl)、[只读收信](../lib/bindings/ximap/examples/read_local_message.xl)、[保存草稿](../lib/bindings/ximap/examples/append_local_message.xl)和[监听邮箱变化](../lib/bindings/ximap/examples/watch_local_mailbox.xl)。

`next()` 和 `receive()` 一起返回事件与原始字节，事件里的偏移对应同一份字节。逐次读取或销毁会话后仍能解析旧回复。分段上传按剩余长度限制写入，一次上传校验调用方声明的非零长度。正文回调拒收和上限错误会中止会话，调用方仍能取得原始诊断。TLS 验收使用本机教学证书，未连接外部服务商。认证覆盖本机 LOGIN 和 TLS 上的 PLAIN，令牌认证只测配置。

Windows x64 在 `build/xrt25/imap19/v3` 隔离构建。98 项工具测试通过。17 个范例和 26 项测试合计通过源码 JIT、独立 AOT 各 43 次。原生包包括绑定诊断，通过 131 次 JIT 和 130 次独立 AOT。每个会话测试的自动、静态和动态独立程序各复跑 20 次，另复跑 20 次源码 STARTTLS 程序，560/560 通过。10 项共享模块用例分别在静态与动态模式连续调用两次，验证 20 次实际卸载。上游命令、数据和正文原始测试在静态与动态包上都通过 JIT 和独立 AOT。

[手写 C 对照](../lib/bindings/ximap/bench/reference.c)在两种链接方式分别运行 13 对样本，每轮 1,000 次。下表显示预热后每次操作的中位耗时，单位为微秒。

| 操作 | 静态 C | 静态 xlang | 动态 C | 动态 xlang |
| --- | ---: | ---: | ---: | ---: |
| 客户端配置初始化 | 0.0807 | 0.2846 | 0.0859 | 0.2929 |
| 认证参数校验 | 0.0203 | 0.1572 | 0.0245 | 0.1690 |
| 本机 NOOP | 290.1609 | 197.3303 | 301.2446 | 256.31 |

前两项均无 XRT 分配和重分配，仍有调用成本。NOOP 包含同一回环服务端和网络队列，xlang 还持有返回字节副本。测试期间主机同时运行其他构建和虚拟机，不能据此判定网络性能优势。另复跑了 26 项离线对照。尚未完成零桥接开销、旧包退役和正式交付验收。

### XIMAP 双平台复核

[候选验收记录](../dev/release-materials/provenance/xrt-imap-session-candidate-20261219.json)收录源码、构建输入、逐项报告和原始日志的 SHA-256，原始材料保存在 `build/xrt25/imap19/`。Windows 组装后补写了使用说明，复核时将说明文件单独比对，运行所用源码保持一致。

Linux x64 首次运行有 1 个源码 STARTTLS 用例失败。客户端主动断开时，回环服务端仍在处理数据。用例改为先等待服务端完成，再主动断开。重建后 31/31 项通过。按最终输入去重，覆盖全部 43 项 XIMAP 源码用例、14 项原生用例、绑定检查和 XMAIL 网络回归，合计 JIT 93 次、独立程序 91 次。STARTTLS 的源码、自动、静态、动态四种模式各追加 6 次均通过。6 项共享模块测试在两种链接方式下各调用两次，确认 12 次物理卸载。Linux 原生用例为抽测，性能数据来自 Windows。

## 2026-12-19 XTP 的 TLS 写入

[独立范例](../lib/bindings/xtp/examples/tls_stream.xl)在本机建立 TLS 1.3 连接，协商 `xtp/3` 并分五次写入一帧。`Session.drainTls` 可选写入预算，`OutputView.writeTls` 只在当前写回调内生效。适配器临时借用受管流，在所属网络线程调用 `xtpTlsWrite`。会话和用户回调留在调用线程。编译器仅在调用上述接口时引入 TLS 适配器。测试会检查源码、自动、静态、动态各变体的实际输入和哈希，同时确认 TCP 及仅配置 TLS 偏好的程序未引入此文件。

[候选验收记录](../dev/release-materials/provenance/xrt-xtp-tls-candidate-20261219.json)对应 `build/xrt25/tp19/`，包含上游版本、代码及工具链摘要、测试结果和性能原始记录的哈希。Windows 的 XTP、XRUDP、头文件重建和源码包工具测试共 588 项通过。打包器已统一解析 Windows 短路径，并验证按需源组内的文件。修复后再次组装 25 包，489/489 个范例通过 `xl check`，25/25 包通过抽样 JIT 和独立 AOT。

| 平台与范围 | 用例数 | JIT | 独立 AOT |
| --- | ---: | ---: | ---: |
| Windows 源码 | 49 | 49 | 49 |
| Windows 原生包及绑定检查 | 50 | 149 | 148 |
| Linux 源码抽测 | 4 | 4 | 4 |
| Linux 原生抽测及绑定检查 | 5 | 14 | 13 |

Windows 对新范例和 TLS 契约测试的四种独立程序各追加 12 次运行，96/96 通过。两平台的 TLS 契约共享模块均分别按静态和动态链接调用两次并确认物理卸载。覆盖分段发送、记录通道拒绝、回调过期、已关闭流、ALPN 不匹配和零进度换流重试。Linux 原生构建使用已同步的 XRUDP 状态检查修复。选修 WebSocket 客户端联测本轮未重跑。

Windows 首轮静态拒绝路径有一次超时。现在先检查通道类型，再决定是否切换工作线程。最终静态、动态各跑 6 组手写 C 对照，每组 9 对样本，每次预热计时 128 轮。无效通道在两侧均无 XRT 分配。使用相同工作线程调度的成功写入中，双方每轮分配中位数约为 2.008 次。手写 C 在工作线程直接写入时约为 18 至 19 微秒。经同步投递的计时在多项构建和虚拟机并行时大幅波动，需要独占负载复测。未认定零开销，未迁移旧包或安装到正式运行目录。

## 2026-12-19 XRPC 方法表

新增[方法查找](../lib/bindings/xrpc/examples/methods_lookup.xl)和[按方法分派](../lib/bindings/xrpc/examples/methods_dispatch.xl)。方法表保存解码后的名称及对应的原始下标。查找接受 JSON 字符串原文，支持转义、代理对和内嵌零字节，按 UTF-8 字节精确比较。未找到返回 `-1`，格式错误或超限抛出异常。

`Methods.retain()` 产生独立的只读索引引用。`Methods.dispatch` 在本次调用中传入处理器和输出回调。分派结束时释放借用，表中没有指向 xlang 闭包的长期引用。嵌套分派使用独立的 `Dispatcher`。适配器依赖上游 `xrpcMethodsCall` 直接传递请求指针，[绑定检查](../tools/check_xrpc.py)会在这一约定发生变化时要求复核。

[验收记录](../dev/release-materials/provenance/xrt-rpc-methods-candidate-20261219.json)对应 `build/xrt25/rpc19/`。Windows 通过 178 项工具测试。66 项源码用例各执行一次 JIT 和独立 AOT。67 项原生包用例共执行 JIT 200 次、独立 AOT 199 次。5 个新程序在四种模式下各重复 6 次，120/120 通过。另用原始 XRT 的 11 套测试覆盖静态与动态包，分别通过 22 次 JIT 和 22 次独立 AOT，含 Unicode、并发读取、限额与故障回滚。

Linux x64 抽测 13 项，JIT 26 次、独立 AOT 25 次。两平台均验证了静态、动态共享模块重复分派和物理卸载。25 个包的 491 个范例通过 Windows 源码检查，逐包抽样的 25 个程序通过 JIT 和独立 AOT。

[Windows 性能对照](../lib/bindings/xrpc/bench/methods.xl)在同一独立程序中运行手写 C 和 xlang，每种链接方式 9 对样本，每次预热计时 1,000 轮。下列为每次操作中位耗时，单位为微秒。最后一列为每次操作的 XRT 分配次数中位数，两种链接方式读数相同。

| 操作 | 静态 C | 静态 xlang | 动态 C | 动态 xlang | C / xlang 分配 |
| --- | ---: | ---: | ---: | ---: | ---: |
| 创建并关闭 | 1.170 | 10.949 | 1.107 | 10.287 | 1 / 4 |
| 带转义命中 | 0.605 | 1.203 | 0.653 | 1.227 | 0 / 0 |
| 未命中 | 0.411 | 0.971 | 0.430 | 1.008 | 0 / 0 |
| 保留并关闭 | 0.071 | 7.987 | 0.076 | 7.656 | 0 / 2 |
| 分派并回复 | 3.719 | 9.797 | 3.588 | 9.594 | 0 / 0 |
| 读取信息 | 0.015 | 0.453 | 0.016 | 0.495 | 0 / 0 |

查找和分派未观察到额外的 XRT 分配，仍有时间差。创建和保留引用分别多出 3 次和 2 次分配。测试时存在并行构建和虚拟机负载，数据仅供定位成本。零开销、旧包替换和正式交付仍待验收。

## 2026-12-19 XSSH 编解码复核

`b43f04101` 已包含 `AesGcm`、`PacketCodec`、两个范例和四个测试。此前验收工具仍要求旧版包清单，连基线测试也会报错。现已将 21 个相关函数加入核对范围，检查句柄作用域、回调和读写重载对应的原生操作。共核对 57 个原生入口、72 个语言签名和 22 个常量。见[准备与提交](../lib/bindings/xssh/examples/codec_commit.xl)、[本机往返](../lib/bindings/xssh/examples/codec_roundtrip.xl)。

[验收记录](../dev/release-materials/provenance/xrt-ssh-codec-candidate-20261219.json)对应 `build/xrt25/ssh19/v1/`。Windows 86 项工具测试通过，源码包 26 项，原生包及绑定检查 27 项，合计 JIT 106 次、独立 AOT 105 次。6 个编解码程序各在 4 种模式重复 6 次，144/144 通过。上游 6 套测试分别在静态、动态包的 JIT 和独立 AOT 运行。2 个共享模块用例确认 4 次物理卸载。Linux x64 专项 13 项，合计 JIT 26 次、独立 AOT 25 次。回调重入用例完成两种链接方式各调用两次并卸载。范围仅为离线报文。

[普通模式性能对照](../lib/bindings/xssh/bench/codec.xl)在 Windows 运行 9 对样本，每次预热计时 1,000 轮。创建对象时，手写 C 使用栈上状态，xlang 观察到 3 次 XRT 分配。复用对象后，测量、检查、读取、准备后提交和准备后撤销均未观察到额外分配。以下为每轮中位耗时，单位为微秒。

| 操作 | 静态 C | 静态 xlang | 动态 C | 动态 xlang |
| --- | ---: | ---: | ---: | ---: |
| 创建并关闭 | 2.615 | 13.601 | 2.637 | 13.082 |
| 测量 | 0.015 | 0.589 | 0.017 | 0.583 |
| 检查 | 0.020 | 0.663 | 0.021 | 0.662 |
| 读取 | 0.038 | 2.068 | 0.040 | 2.051 |
| 准备并提交 | 0.079 | 5.205 | 0.083 | 5.077 |
| 准备并撤销 | 0.079 | 5.160 | 0.082 | 5.207 |

## 2026-12-19 XSSH 通道窗口与关闭

新增 20 个原生入口，累计 77/586，核对 92 个语言签名。[窗口范例](../lib/bindings/xssh/examples/channel_window.xl)展示发送上限、消费和返还额度。[关闭范例](../lib/bindings/xssh/examples/channel_close.xl)区分单向 EOF、收到关闭消息和双方关闭。提交操作接收值副本，返回状态码与新值。失败不改变原状态。仅处理本机状态，不建立 SSH 连接。

[验收记录](../dev/release-materials/provenance/xrt-ssh-channel-candidate-20261219.json)对应 `build/xrt25/ssh19/v2/`。Windows 90 项工具测试通过，完整 XSSH 源码包 30 项、原生包及绑定检查 31 项，合计 JIT 122 次、独立 AOT 121 次。4 个新增程序按 4 种模式各重复 6 次，96/96 通过。上游窗口、状态两套测试在静态和动态包分别运行 JIT 及独立 AOT。25 个包的 493 个范例全部通过检查，每包抽取一个范例运行 JIT 和独立 AOT。

Linux x64 首次在模拟器里构建原生包时 GCC 超过 120 秒，日志保留于 `v2/linux/`。在 `v2b/linux/` 使用新虚拟机将原生包构建等待时间调整为 900 秒，沿用原编译选项，11 项全部通过，合计 JIT 22 次、独立 AOT 21 次。两个平台均验证关闭状态用例在静态、动态共享模块内各调用两次后物理卸载。

[手写 C 对照](../lib/bindings/xssh/bench/channel.xl)在 Windows 并行构建期间运行，每项 9 对样本，每次预热计时 1,000 轮。五组均未观察到额外 XRT 分配。多次提交产生的值复制及调用耗时仍需分析，尚未满足零开销标准。下表为每轮中位耗时，单位为微秒。

| 操作 | 静态 C | 静态 xlang | 动态 C | 动态 xlang |
| --- | ---: | ---: | ---: | ---: |
| 发送上限 | 0.014 | 0.014 | 0.014 | 0.014 |
| 发送并恢复窗口 | 0.016 | 0.288 | 0.019 | 0.287 |
| 接收、消费并返还额度 | 0.021 | 0.405 | 0.022 | 0.406 |
| EOF 与双方关闭 | 0.020 | 0.311 | 0.023 | 0.317 |
| 拒绝超限发送 | 0.016 | 0.163 | 0.017 | 0.163 |

## 2026-12-19 XSSH 回复队列

此批原始 JSON 的部分映射统计沿用了通道窗口批次的数字。见[计数更正](../dev/release-materials/provenance/xrt-ssh-binding-corrections-20261219.json)。保留原始报告，使用 `python tools/check_xssh_evidence.py` 从暂存、源码包和原生包三份审计复核下列数字。

新增 6 个原生入口，累计 83/586，核对 98 个语言签名。[按序匹配](../lib/bindings/xssh/examples/reply_queue.xl)演示查看与消费请求编号，[扩容重试](../lib/bindings/xssh/examples/reply_resize.xl)演示容量用尽后的处理。队列拥有可替换的存储，只供创建线程使用，关闭后所有别名失效。覆盖零容量、64 位最大编号、重复编号、环形回绕、缩小容量、分配失败和恢复顺序。扩容失败抛出 `MemoryError` 后仍能取出原编号。重复故障注入未观察到存活分配增长。

[验收记录](../dev/release-materials/provenance/xrt-ssh-reply-queue-candidate-20261219.json)对应 `build/xrt25/ssh19/v3/`。Windows 95 项工具测试通过，完整 XSSH 源码包 35 项、原生包及绑定检查 36 项，合计 JIT 142 次、独立 AOT 141 次。5 个新增程序按 4 种模式各重复 6 次，120/120 通过。上游回复队列测试分别在静态和动态包的 JIT 与独立 AOT 运行。25 个包共 495 个范例全部通过检查，每包抽取一个范例运行 JIT 和独立 AOT。Linux x64 专项 11 项，合计 JIT 22 次、独立 AOT 21 次。两平台均在静态、动态共享模块内各运行两次线程及生命周期检查，确认物理卸载。

[手写 C 对照](../lib/bindings/xssh/bench/reply_queue.xl)采用相同的堆上队列和独立编号存储。Windows 并行构建期间每项 9 对样本，每次预热计时 1,000 轮。创建并关闭一轮，C 有 2 次 XRT 分配，xlang 有 4 次。扩容再缩回各 2 次。其余三项均为 0。持有对象的调用开销和额外分配仍需优化。下表为每轮中位耗时，单位为微秒。

| 操作 | 静态 C | 静态 xlang | 动态 C | 动态 xlang |
| --- | ---: | ---: | ---: | ---: |
| 创建并关闭 | 1.352 | 10.148 | 1.255 | 9.854 |
| 查看队首 | 0.009 | 0.456 | 0.011 | 0.460 |
| 入队并取出 | 0.017 | 0.950 | 0.017 | 0.809 |
| 扩容再缩回 | 1.373 | 2.817 | 1.630 | 3.081 |
| 空队列取出 | 0.021 | 0.664 | 0.012 | 0.426 |

## 2026-12-19 XSSH 单通道管理

此批原始 JSON 的部分映射统计沿用了通道窗口批次的数字。见[计数更正](../dev/release-materials/provenance/xrt-ssh-binding-corrections-20261219.json)。保留原始报告，使用 `python tools/check_xssh_evidence.py` 从暂存、源码包和原生包三份审计复核下列数字。

新增 26 个原生入口和 5 个阶段常量，累计 109/586，核对 124 个语言签名。[本端发起](../lib/bindings/xssh/examples/core_open.xl)区分本端和对端通道编号，[接收请求](../lib/bindings/xssh/examples/core_accept.xl)展示按消费量返还额度，[关闭后取走数据](../lib/bindings/xssh/examples/core_drain.xl)保留关闭前已接收的字节计数。`ChannelCore` 以值记录持有窗口和状态，只接收已解析消息中需要的编号、额度和原因，不持有网络或应用缓冲区。

[验收记录](../dev/release-materials/provenance/xrt-ssh-channel-core-candidate-20261219.json)对应 `build/xrt25/ssh19/v4/`。Windows 100 项工具测试通过，完整 XSSH 源码包 41 项、原生包及绑定检查 42 项，合计 JIT 166 次、独立 AOT 165 次。6 个新增程序按 4 种模式各重复 6 次，144/144 通过。另将含新增单通道测试在内的 10 套上游原始测试分别在静态和动态包运行，JIT 和独立 AOT 各 20 次。Linux x64 专项 13 项，合计 JIT 26 次、独立 AOT 25 次。两个平台各在静态、动态共享模块内验证两次调用和物理卸载。

本次范例检查第一次误用上一次的目录，在创建目录时退出，覆盖了 `v3/final-examples.log` 的控制台摘要。已重新核对 `v3` 记录的全部 42 个证据哈希，包含上次 495 个范例的 JSON 报告。改用新目录后，25 个包共 498 个范例全部通过检查，每包抽取一个范例运行 JIT 和独立 AOT。

[手写 C 对照](../lib/bindings/xssh/bench/channel_core.xl)在 Windows 并行构建期间运行，每项 9 对样本，每次预热计时 1,000 轮。五项均未观察到额外 XRT 分配。用 `xl cgen` 检查生成代码，接收、消费和返还额度分别产生一次 `xl6ForeignCallBegin` 和对应的错误检查，并传递通道值副本。各部分耗时尚未分离。下表为每轮中位耗时，单位为微秒。

| 操作 | 静态 C | 静态 xlang | 动态 C | 动态 xlang |
| --- | ---: | ---: | ---: | ---: |
| 初始化并确认 | 0.023 | 0.173 | 0.018 | 0.315 |
| 发送上限 | 0.010 | 0.012 | 0.017 | 0.020 |
| 接收、消费和返还额度 | 0.016 | 0.314 | 0.026 | 0.407 |
| 拒绝错误编号 | 0.015 | 0.164 | 0.015 | 0.174 |
| 双方关闭 | 0.013 | 0.175 | 0.025 | 0.297 |

## 2026-12-19 XSSH 通道与全局消息

新增 28 个原生入口、19 个常量和 8 种记录，累计 137/586，核对 194 个语言签名。`ChannelMessage` 和 `GlobalMessage` 分别处理通道消息与全局请求回复。[开通确认](../lib/bindings/xssh/examples/message_open.xl)与[失败说明](../lib/bindings/xssh/examples/message_failure.xl)演示开通流程。[连续消息](../lib/bindings/xssh/examples/message_data.xl)与[报文内读取](../lib/bindings/xssh/examples/message_packet.xl)展示如何使用 `WireRange`，结果相对原始输入计算，保留嵌入零字节。[按序回复](../lib/bindings/xssh/examples/message_reply.xl)与[全局请求](../lib/bindings/xssh/examples/message_global.xl)演示两类回复。均为内存中的消息处理。

[验收记录](../dev/release-materials/provenance/xrt-ssh-messages-candidate-20261219.json)对应 `build/xrt25/ssh19/v5/`。Windows 108 项工具测试通过，完整 XSSH 源码包 54 项、原生包及绑定检查 55 项，合计 JIT 218 次、独立 AOT 217 次。13 个新增程序按 4 种模式各重复 6 次，312/312 通过。12 套上游原始测试分别使用静态和动态包，JIT 和独立 AOT 各 24 次。Linux x64 专项 27 项，合计 JIT 54 次、独立 AOT 53 次。两个平台均在静态、动态共享模块内验证两次调用和物理卸载。Windows 对全部 504 个范例执行编译检查，并从每包抽取一个程序运行 JIT 和独立 AOT。

[手写 C 对照](../lib/bindings/xssh/bench/messages.xl)在 Windows 并行构建期间运行，每项 9 对样本，每次预热计时 1,000 轮。最初 6 项对照保留在 `bench/`。下表来自补齐交叉对照后的 `bench-paired/`，列出每轮中位耗时，单位为微秒。8 项均未观察到额外 XRT 分配。预先准备输入后，故障注入也未触发分配。

| 操作 | 静态 C | 静态 xlang | 动态 C | 动态 xlang |
| --- | ---: | ---: | ---: | ---: |
| 整段 bytes | 0.025 | 0.249 | 0.026 | 0.237 |
| bytes 指定范围 | 0.031 | 0.239 | 0.029 | 0.254 |
| 整段 Buffer | 0.026 | 1.418 | 0.026 | 1.500 |
| Buffer 指定范围 | 0.031 | 1.369 | 0.032 | 1.487 |
| 写入数据消息 | 0.040 | 1.506 | 0.041 | 1.499 |
| 全局请求写入并读取 | 0.091 | 2.946 | 0.086 | 3.103 |
| 错误类型 | 0.014 | 0.180 | 0.014 | 0.191 |
| 全局失败回复 | 0.013 | 0.162 | 0.012 | 0.163 |

本次测量中，输入类型对应的耗时差异大于指定范围带来的差异。`xl cgen` 输出保存在 `cgen/messages.c`。四条读取路径都有外部错误处理。`bytes` 调用 `xrtValueGetBytes`，`Buffer` 还需要保留对象、查询句柄、开始并结束对底层存储的受保护访问。各步骤还需单独测量，尚未达到零桥接开销标准。

## 2026-12-19 XSSH 通道收发

新增 21 个原生函数、6 个常量，累计 158/586，核对 220 个语言签名。`ChannelIo` 独立保存通道状态。在[分段发送](../lib/bindings/xssh/examples/io_send.xl)和[接收与返还额度](../lib/bindings/xssh/examples/io_receive_window.xl)中，准备完成后再提交或取消。[查看输入](../lib/bindings/xssh/examples/io_inspect.xl)展示只读回调，返回后视图失效，回调期间禁止重入同一队列。[引用与移动](../lib/bindings/xssh/examples/io_blocks.xl)和[共享池](../lib/bindings/xssh/examples/io_pool.xl)展示数据和缓冲区归属。`ChannelBlock.copy` 创建块时复制输入。`writeBorrow` 按流记录归还进度，`writeRef` 使用包内释放回调，`writeTake` 在独占时移交非空块。未向语言层开放任意释放函数和原始指针。

[验收记录](../dev/release-materials/provenance/xrt-ssh-channel-io-candidate-20261219.json)对应 `build/xrt25/ssh19/v6/`。Windows 122 项工具测试通过。全量源码包 68 项，安装包及绑定检查 69 项，合计 JIT 274 次、独立 AOT 273 次。新增 5 个范例和 9 个测试，按源码、静态、自动、动态各重复运行 6 次，336/336 通过。13 套上游测试在静态和动态包上分别执行，JIT 与独立 AOT 各 26 次。全部 509 个范例通过编译检查，每包抽取一个程序运行 JIT 和独立 AOT，25/25 通过。Linux x64 专项 29 项，合计 JIT 58 次、独立 AOT 57 次。两个平台均在静态和动态共享模块中各运行两次检查回调有效期，随后验证物理卸载。

[收发对照](../lib/bindings/xssh/bench/channel_io.xl)在 Windows 并行构建期间运行，每项 9 对样本，每次预热计时 1,000 轮。表中为每轮中位耗时，单位为微秒。分配列给出手写 C 和 xlang 的每轮 XRT 分配次数，两种链接模式结果一致。输入块在计时前准备。

| 操作 | 静态 C | 静态 xlang | 动态 C | 动态 xlang | 分配 C / xlang |
| --- | ---: | ---: | ---: | ---: | ---: |
| 创建并关闭 | 0.205 | 10.541 | 0.217 | 10.789 | 0 / 3 |
| 查询可写空间 | 0.014 | 1.255 | 0.018 | 1.264 | 0 / 0 |
| 接收、消费、返还额度 | 1.065 | 3.580 | 1.121 | 3.585 | 1 / 1 |
| 准备后取消发送 | 0.116 | 2.671 | 0.117 | 2.557 | 0 / 0 |
| 复制写入并发送 | 1.143 | 5.241 | 1.162 | 4.794 | 1 / 1 |
| 借用写入并发送 | 1.080 | 6.167 | 1.108 | 6.140 | 1 / 2 |
| 引用写入并发送 | 1.096 | 5.455 | 1.140 | 5.513 | 1 / 1 |

手写 C 的队列使用栈上存储，xlang 的队列和受管理句柄需要独立生命周期。当前创建并关闭多分配 3 次。借用写入需记录每块的最后一个字节何时提交，本批每次非空借用多分配 1 次。即使分配次数相同，耗时差异仍需分析。未达到零桥接开销，未安装到正式运行目录。

## 2026-12-19 XSSH 终端参数和借用记录复用

新增 6 个原生函数、58 个常量，累计 164/586，核对 233 个语言签名。`ChannelPty` 读写伪终端请求，`TerminalModes` 检查模式表并用无指针游标逐项读取。[模式列表](../lib/bindings/xssh/examples/pty_modes.xl)、[窗口尺寸](../lib/bindings/xssh/examples/pty_size.xl)、[从消息读取模式](../lib/bindings/xssh/examples/pty_nested.xl)均在内存中运行。测试包含 321 项模式、无效游标、截断、未知操作码、写入回滚和禁止新增 XRT 分配时的读写。

`ChannelIo` 每条流现在自带一个可复用的借用记录。该记录释放后可以重新加入队尾。还有多条借用未完成时，超出的记录仍按需分配。[复用测试](../lib/bindings/xssh/test/io_borrow_reuse.xl)覆盖追加失败、队首复用、准备取消、顺序归还、关闭以及内存统计。下表的借用写入场景中，两种链接模式的每轮 XRT 分配均由上批的 2 次降到 1 次，与 C 相同。创建并关闭队列仍多 3 次。分配次数不表示总耗时，零桥接开销仍未达标。

[验收记录](../dev/release-materials/provenance/xrt-ssh-pty-candidate-20261219.json)对应 `build/xrt25/ssh19/v7/`。Windows 133 项工具测试通过。完整源码包 76 项，安装包及绑定检查 77 项，合计 JIT 306 次、独立 AOT 305 次。12 个专项程序按 4 种模式各重复 6 次，288/288 通过。14 套上游测试覆盖静态与动态，JIT 和独立 AOT 各 28 次。全部 512 个范例通过编译检查，每包抽取一个程序运行 JIT 和独立 AOT，25/25 通过。Linux x64 专项 25 项，合计 JIT 50 次、独立 AOT 49 次。两个平台分别用终端请求和借用复用测试验证静态与动态共享模块各调用两次并物理卸载。

[终端参数](../lib/bindings/xssh/bench/pty.xl)与[通道收发](../lib/bindings/xssh/bench/channel_io.xl)的手写 C 对照均在 Windows 并行构建期间运行，每项 9 对样本，每次预热计时 1,000 轮。6 项终端操作均未观察到 XRT 分配。表中为每轮中位耗时，单位为微秒。

| 操作 | 静态 C | 静态 xlang | 动态 C | 动态 xlang |
| --- | ---: | ---: | ---: | ---: |
| 验证并读取一项 | 0.029 | 0.443 | 0.029 | 0.439 |
| 写入一项及结束标记 | 0.036 | 2.664 | 0.035 | 2.643 |
| 写入终端请求 | 0.102 | 1.582 | 0.099 | 1.557 |
| 从 Buffer 读取请求 | 0.100 | 1.545 | 0.095 | 1.556 |
| 拒绝缺少结束标记的输入 | 0.025 | 0.198 | 0.024 | 0.201 |
| 验证并遍历 32 项 | 0.677 | 8.811 | 0.668 | 9.059 |
| 借用写入并发送 | 1.087 | 5.398 | 1.123 | 5.356 |
| 创建并关闭队列 | 0.200 | 10.653 | 0.208 | 11.064 |

## 2026-12-19 XSSH 通道请求

新增 21 个原生入口和 10 个常量，累计 185/586，核对 284 个语言签名。`ChannelRequest` 读写 10 种请求，并直接调用原生信号名检查。输入使用整条请求或指定范围，返回的文本和二进制字段从原始输入起点计算。`tools/check_xssh_requests.py` 从上游声明配对读写函数，逐项核对字段顺序、数据宽度、视图范围和回复标志。范例包括[变量字段](../lib/bindings/xssh/examples/request_env.xl)、[窗口与流量控制](../lib/bindings/xssh/examples/request_window.xl)、[退出说明](../lib/bindings/xssh/examples/request_exit.xl)、[子系统名称](../lib/bindings/xssh/examples/request_subsystem.xl)和[中断时长](../lib/bindings/xssh/examples/request_break.xl)，均为离线消息编解码。

[验收记录](../dev/release-materials/provenance/xrt-ssh-requests-candidate-20261219.json)对应 `build/xrt25/ssh19/v8/`。Windows 143 项工具测试通过。完整源码包 87 项，安装包及绑定检查 88 项，合计 JIT 350 次、独立 AOT 349 次。11 个新增程序按 4 种模式各重复 6 次，264/264 通过。15 套上游测试覆盖静态与动态，JIT 和独立 AOT 各 30 次。全部 517 个范例通过编译检查，每包抽取一个程序运行 JIT 和独立 AOT，25/25 通过。Linux x64 专项 23 项，合计 JIT 46 次、独立 AOT 45 次。两平台分别用二进制字段和退出通知验证静态、动态共享模块各调用两次并物理卸载。

[手写 C 对照](../lib/bindings/xssh/bench/requests.xl)在 Windows 并行构建期间运行，每项 9 对样本，每次预热计时 1,000 轮。表中为每轮中位耗时，单位为微秒。6 项均未观察到额外 XRT 分配。

| 操作 | 静态 C | 静态 xlang | 动态 C | 动态 xlang |
| --- | ---: | ---: | ---: | ---: |
| 信号名检查 | 0.017 | 0.016 | 0.018 | 0.016 |
| 写入变量字段 | 0.076 | 1.452 | 0.077 | 1.539 |
| 从 bytes 读取 | 0.070 | 0.329 | 0.070 | 0.325 |
| 从 Buffer 读取 | 0.070 | 1.539 | 0.075 | 1.546 |
| 退出说明写入与读取 | 0.258 | 3.143 | 0.243 | 3.165 |
| 拒绝截断输入 | 0.065 | 0.245 | 0.071 | 0.263 |

信号名检查在当前测量精度下接近直接调用，涉及缓冲区的读写仍有可见开销。未达到完整零桥接开销标准，未安装到正式运行目录。

## 2026-12-19 XSSH 多通道管理

新增 16 个原生入口和 5 个常量，累计 201/586，核对 305 个语言签名。`Channels` 按需持有内存池。查询和遍历返回快照，修改通道用 `visit`，可变通道引用和迭代器都只在同步回调内有效。移除通知在删除后执行，回调抛错也保留删除结果。测试覆盖回调替换和取消、跨线程拒绝、过期别名、异常退出、内存分配失败及回复队列排空。独立范例包括[开通](../lib/bindings/xssh/examples/channels_open.xl)、[接收开通消息](../lib/bindings/xssh/examples/channels_accept.xl)、[回复队列](../lib/bindings/xssh/examples/channels_tokens.xl)、[按编号遍历](../lib/bindings/xssh/examples/channels_iterate.xl)和[移除通知](../lib/bindings/xssh/examples/channels_removed.xl)。

[验收记录](../dev/release-materials/provenance/xrt-ssh-channels-candidate-20261219.json)对应 `build/xrt25/ssh19/v9/`。Windows 157 项工具测试通过。完整源码包 101 项，安装包及绑定检查 102 项，合计 JIT 406 次、独立 AOT 405 次。14 个新增程序和 2 个内存池回归程序按 4 种模式各重复 6 次，384/384 通过。16 套上游测试覆盖静态与动态，JIT 和独立 AOT 各 32 次。全部 522 个范例通过编译检查，每包抽取一个程序运行 JIT 和独立 AOT，25/25 通过。Linux x64 专项 33 项，合计 JIT 66 次、独立 AOT 65 次。两平台都验证了观察器所有权和临时引用过期，静态、动态共享模块各调用两次并物理卸载。

[手写 C 对照](../lib/bindings/xssh/bench/channels.xl)在 Windows 并行构建期间运行，每项 9 对样本，每次预热计时 1,000 轮。表中为每轮中位耗时，单位为微秒。

| 操作 | 静态 C | 静态 xlang | 动态 C | 动态 xlang |
| --- | ---: | ---: | ---: | ---: |
| 读取数量 | 0.029 | 1.265 | 0.033 | 1.295 |
| 查询通道快照 | 0.037 | 0.684 | 0.042 | 0.742 |
| 读取状态及回复数 | 0.050 | 0.651 | 0.057 | 0.667 |
| 访问通道 | 0.044 | 2.898 | 0.052 | 3.025 |
| 遍历一个通道 | 0.316 | 3.409 | 0.321 | 3.774 |
| 开通后丢弃 | 0.890 | 2.201 | 0.927 | 2.221 |
| 移除时更新对象字段 | 0.881 | 7.213 | 0.938 | 7.089 |
| 移除时更新原生计数器 | 0.898 | 4.392 | 0.977 | 4.627 |
| 单独更新计数 | 0.006 | 2.251 | 0.005 | 2.404 |

第一次对照发现，移除时更新 xlang 对象字段每轮多一次 XRT 分配。追加两个对照后，单独更新对象字段也多一次，观察器改为调用原生计数器后不再增加分配。生成代码 `v9/cgen/split.c` 显示字段更新先将整数装箱，再写回对象。其余路径没有新增 XRT 分配，但调用和回调耗时仍高于手写 C，未达到零桥接开销标准，未安装到正式运行目录。

## 2026-12-19 XSSH 传输层消息

本地上游更新至 `fe5fd6d1` 后，复核了 25 个扩展目录的 Git 树和 79 份锁定输入，其中包含 50 份实现头与声明头。它们都与 `0f39bb93` 一致。变更涉及 Android 进程服务及相应核心合并头和测试。本批运行证据仍按原工具链与扩展锁定版本记录。

新增 20 个原生入口和 24 个常量，累计 221/586，核对 356 个语言签名。`TransportMessage` 提供消息类型查看及 8 组读写。`ExtensionInfo` 通过成对的名称和值数组写入列表，默认要求等长。显式的非负数量表示上限。读取时先验证完整载荷，然后用不持有指针的游标逐项访问原始输入。独立范例包括[调试信息](../lib/bindings/xssh/examples/transport_debug.xl)、[服务请求和确认](../lib/bindings/xssh/examples/transport_service.xl)、[断开通知](../lib/bindings/xssh/examples/transport_disconnect.xl)、[序列号](../lib/bindings/xssh/examples/transport_sequence.xl)和[扩展列表](../lib/bindings/xssh/examples/transport_extensions.xl)。

[验收记录](../dev/release-materials/provenance/xrt-ssh-transport-candidate-20261219.json)对应 `build/xrt25/ssh19/v10/`。Windows 172 项工具测试通过。完整源码包 113 项，安装包及绑定检查 114 项，合计 JIT 454 次、独立 AOT 453 次。12 个新增程序按 4 种模式各重复 6 次，288/288 通过。17 套上游测试覆盖静态与动态，JIT 和独立 AOT 各 34 次。全部 527 个范例通过编译检查，每包抽取一个程序运行 JIT 和独立 AOT，25/25 通过。Linux x64 专项 25 项，合计 JIT 50 次、独立 AOT 49 次。两平台分别用消息字段和扩展游标验证静态、动态共享模块各调用两次并物理卸载。

[手写 C 对照](../lib/bindings/xssh/bench/transport.xl)在 Windows 并行构建期间运行，每项 9 对样本，每次预热计时 1,000 轮。表中为每轮中位耗时，单位为微秒。

| 操作 | 静态 C | 静态 xlang | 动态 C | 动态 xlang |
| --- | ---: | ---: | ---: | ---: |
| 查看消息类型 | 0.012 | 0.149 | 0.012 | 0.154 |
| 写入调试信息 | 0.055 | 1.407 | 0.055 | 1.358 |
| 从 bytes 读取 | 0.026 | 0.267 | 0.027 | 0.280 |
| 从 Buffer 读取 | 0.026 | 1.434 | 0.026 | 1.467 |
| 写入两项扩展 | 0.085 | 4.215 | 0.085 | 4.286 |
| 校验并遍历两项扩展 | 0.082 | 0.787 | 0.081 | 0.775 |

写入两项扩展时每轮比 C 多一次 XRT 分配。生成代码 `v10/cgen/transport.c` 确认 `@c_array_group` 为非空输入调用 `xrtCalloc` 构造临时记录数组。Windows 的 `v10/cgen/transport_oom.xl` 在静态、动态和自动三种模式下分别通过 JIT 和独立 AOT，分配失败时输出和存活内存不变，解除故障后可以重试。其余 5 项没有新增 XRT 分配。尚未达到零桥接开销标准，未安装到正式运行目录。

## 2026-12-19 XSSH 协商消息

新增 KEXINIT 和 KEXINIT_RANDOM 的 8 个原生入口、17 个常量，累计 229/586，核对 378 个语言签名。`KexInit` 支持默认及自定义列表，随机标识由 XRT 生成，也可传入固定字节进行离线复验。匹配后的名称指向客户端消息中的范围，未使用的独立 MAC 返回空范围。`features` 和 `guessSkip` 按角色解释双方偏好。范例仅在内存中演示[默认值](../lib/bindings/xssh/examples/kex_defaults.xl)、[构造与解析](../lib/bindings/xssh/examples/kex_proposal.xl)、[偏好匹配](../lib/bindings/xssh/examples/kex_selection.xl)和[扩展标记](../lib/bindings/xssh/examples/kex_features.xl)，不执行密钥交换或网络操作。

[验收记录](../dev/release-materials/provenance/xrt-ssh-kexinit-candidate-20261219.json)对应 `build/xrt25/ssh19/v11/`。Windows 185 项工具测试通过。完整源码包 124 项，安装包及绑定检查 125 项，合计 JIT 498 次、独立 AOT 497 次。11 个新增程序按 4 种模式各重复 6 次，264/264 通过。19 套上游测试覆盖静态与动态，JIT 和独立 AOT 各 38 次。全部 531 个范例通过编译检查，每包抽取一个程序运行 JIT 和独立 AOT，25/25 通过。Linux x64 专项 23 项，合计 JIT 46 次、独立 AOT 45 次。两平台分别用默认字符串和双向偏好匹配验证静态、动态共享模块各调用两次并物理卸载。

[手写 C 对照](../lib/bindings/xssh/bench/kexinit.xl)在 Windows 并行构建期间运行，每项 9 对样本，每次预热计时 1,000 轮。表中为每轮中位耗时，单位为微秒。

| 操作 | 静态 C | 静态 xlang | 动态 C | 动态 xlang |
| --- | ---: | ---: | ---: | ---: |
| 读取五个默认列表 | 0.057 | 4.290 | 0.056 | 4.643 |
| 生成默认消息 | 1.598 | 3.032 | 1.496 | 2.928 |
| 从 bytes 读取 | 0.601 | 1.019 | 0.515 | 0.944 |
| 从 Buffer 读取 | 0.625 | 2.226 | 0.549 | 2.167 |
| 解析两条消息并匹配偏好 | 2.725 | 3.248 | 2.430 | 2.914 |
| 解析两条消息并检查扩展 | 4.362 | 4.751 | 3.873 | 4.091 |

`defaults` 返回 5 个独立字符串，每轮比 C 多 5 次 XRT 分配。生成代码 `v11/cgen/kexinit.c` 中的 5 处 `xlir_string_copy` 与测量吻合。Windows 的 `v11/cgen/kex_oom.xl` 在静态、动态和自动三种模式下分别通过 JIT 和独立 AOT，逐个模拟复制失败后，存活内存和无效释放、重复释放计数保持稳定，可正常重试。另用 `v11/defaults-control/xssh/test/defaults_control.xl` 核对 5 个返回值并比较语言层字面量对照，100 次调用均分配 500 次，存活对象数变化均为 0。只需生成默认消息时，直接使用写入方法就能避免这 5 次转换。其余 5 项没有新增 XRT 分配。尚未达到零桥接开销标准，未安装到正式运行目录。

## 2026-12-19 XSSH 传输状态

新增 17 个原生入口和 15 个常量，累计 246/586，核对 398 个语言签名。`Transport` 以值返回独立快照，6 个只读查询直接调用原生函数。配置时把每个协商结果限定在原始客户端消息内，允许双方消息使用同一缓冲区的不同范围。测试覆盖发送和接收额度、双向角色、后续协商、扩展信息顺序和状态回滚。独立范例包括[标识确认](../lib/bindings/xssh/examples/state_identification.xl)、[消息额度](../lib/bindings/xssh/examples/state_rules.xl)、[双向状态推进](../lib/bindings/xssh/examples/state_prepare.xl)和[关闭清理](../lib/bindings/xssh/examples/state_close.xl)。只验证内存中的状态变化。

[验收记录](../dev/release-materials/provenance/xrt-ssh-state-candidate-20261219.json)对应 `build/xrt25/ssh19/v12/`。Windows 200 项工具测试通过。完整源码包 135 项，安装包及绑定检查 136 项，合计 JIT 542 次、独立 AOT 541 次。11 个新增程序按 4 种模式各重复 6 次，264/264 通过。20 套上游测试覆盖静态与动态，JIT 和独立 AOT 各 40 次。全部 535 个范例通过编译检查，每包抽取一个程序运行 JIT 和独立 AOT，25/25 通过。Linux x64 专项 23 项，合计 JIT 46 次、独立 AOT 45 次。两平台分别用状态推进和输入范围测试验证静态、动态共享模块各调用两次并物理卸载。

[手写 C 对照](../lib/bindings/xssh/bench/state.xl)在 Windows 并行构建期间运行，每项 9 对样本，每次预热计时 1,000 轮。表中为每轮中位耗时，单位为微秒。

| 操作 | 静态 C | 静态 xlang | 动态 C | 动态 xlang |
| --- | ---: | ---: | ---: | ---: |
| 初始化 | 0.020 | 0.186 | 0.020 | 0.190 |
| 设置单向额度 | 0.014 | 0.158 | 0.015 | 0.160 |
| 检查协商阶段 | 0.010 | 0.027 | 0.010 | 0.027 |
| 提交协商消息 | 0.024 | 0.197 | 0.024 | 0.201 |
| 拒绝过早的状态变化 | 0.025 | 0.190 | 0.026 | 0.198 |
| 关闭状态 | 0.018 | 0.172 | 0.020 | 0.172 |

6 项均未观察到额外 XRT 分配。预建输入后禁止 XRT 分配，双向状态推进仍能完成。快照返回等路径还有耗时差异，未达到完整零桥接开销标准，未安装到正式运行目录。

## 2026-12-19 XSSH 更新策略

新增 10 个原生入口和 9 个常量，累计 256/586，核对 409 个语言签名。`Rekey` 管理发送与接收两个方向的计数和单调时钟起点。上游 `docs/api/ssh_transport_rekey.md` 开头的时钟单位与头文件不一致。按 `ssh_transport_rekey.h`、实现及原始测试，`timerSeconds` 为秒，`TimeLimitMs` 为毫秒。范例分别验证[到期时刻](../lib/bindings/xssh/examples/rekey_time.xl)、[最后一个允许的包](../lib/bindings/xssh/examples/rekey_budget.xl)、[方向独立计数](../lib/bindings/xssh/examples/rekey_directions.xl)和[请求及完成](../lib/bindings/xssh/examples/rekey_request.xl)。调用者须同时检查状态码和决策。即使状态码正常，返回 `XSSH_REKEY_REQUIRED` 时也没有登记当前包。

[验收记录](../dev/release-materials/provenance/xrt-ssh-rekey-candidate-20261219.json)对应 `build/xrt25/ssh19/v13/`。Windows 212 项工具测试通过。完整源码包 146 项，安装包及绑定检查 147 项，合计 JIT 586 次、独立 AOT 585 次。11 个新增程序按 4 种模式各重复 6 次，264/264 通过。21 套上游测试覆盖静态与动态，JIT 和独立 AOT 各 42 次。全部 539 个范例通过编译检查，每包抽取一个程序运行 JIT 和独立 AOT，25/25 通过。Linux x64 专项 23 项，合计 JIT 46 次、独立 AOT 45 次。两平台分别用计时和包额度测试验证静态、动态共享模块各调用两次并物理卸载。

[手写 C 对照](../lib/bindings/xssh/bench/rekey.xl)在 Windows 并行构建期间运行，每项 9 对样本，每次预热计时 1,000 轮。表中为每轮中位耗时，单位为微秒。

| 操作 | 静态 C | 静态 xlang | 动态 C | 动态 xlang |
| --- | ---: | ---: | ---: | ---: |
| 默认策略 | 0.004 | 0.128 | 0.006 | 0.118 |
| 初始化 | 0.011 | 0.195 | 0.012 | 0.178 |
| 检查时间阈值 | 0.012 | 0.142 | 0.013 | 0.124 |
| 登记发送 | 0.036 | 0.227 | 0.038 | 0.204 |
| 登记接收 | 0.038 | 0.217 | 0.038 | 0.234 |
| 更新发送方向 | 0.022 | 0.234 | 0.023 | 0.236 |

6 项均未观察到额外 XRT 分配。禁止 XRT 分配后，登记、请求和切换计数操作仍能完成。快照返回等路径还有耗时差异，未达到完整零桥接开销标准，未安装到正式运行目录。

## 2026-12-19 XSSH 传输对象

新增 21 个原生入口和 4 个常量，累计 277/586，核对 437 个语言签名。`TransportCore` 持有传输状态、编解码器与计数器，调用者控制提交时机并能读取独立快照。范例覆盖[入队前撤销与重试](../lib/bindings/xssh/examples/transport_retry.xl)、[读取有前缀的输入](../lib/bindings/xssh/examples/transport_read.xl)、[时限和关闭](../lib/bindings/xssh/examples/transport_policy.xl)与[两端交换初始提案](../lib/bindings/xssh/examples/transport_exchange.xl)。测试还覆盖跨线程访问、关闭后的别名、回调重入、逐次分配失败清理、切换读写模式与工作区偏移。双端测试使用本地固定数据，未连接外部主机或执行实际密钥交换。

[验收记录](../dev/release-materials/provenance/xrt-ssh-flow-candidate-20261219.json)对应 `build/xrt25/ssh19/v14/`。Windows 228 项工具测试通过。完整源码包 159 项，安装包及绑定检查 160 项，合计 JIT 638 次、独立 AOT 637 次。9 个新测试、4 个新范例与 2 个传输状态回归程序按 4 种模式各重复 6 次，360/360 通过。22 套上游测试覆盖静态与动态，JIT 和独立 AOT 各 44 次。全部 543 个范例通过编译检查，每包抽取一个程序运行 JIT 和独立 AOT，25/25 通过。Linux x64 专项 31 项，合计 JIT 62 次、独立 AOT 61 次。两平台分别用回调和双端测试验证静态、动态共享模块各调用两次并物理卸载。

[手写 C 对照](../lib/bindings/xssh/bench/transport_core.xl)在 Windows 并行构建期间运行，每项 9 对样本，每次预热计时 1,000 轮。表中为每轮中位耗时，单位为微秒。

| 操作 | 静态 C | 静态 xlang | 动态 C | 动态 xlang |
| --- | ---: | ---: | ---: | ---: |
| 创建与释放 | 5.253 | 14.719 | 5.588 | 17.457 |
| 应用消息许可 | 0.004 | 0.495 | 0.010 | 0.533 |
| 更新时间阈值检查 | 0.007 | 0.315 | 0.017 | 0.575 |
| 读取传输状态 | 0.013 | 0.464 | 0.018 | 0.609 |
| 输入不足 | 0.021 | 1.790 | 0.023 | 1.878 |
| 拒绝无待发包的提交 | 0.010 | 0.525 | 0.011 | 0.551 |

创建与释放一项中，手写 C 在栈上初始化原生结构，xlang 创建独立持有的对象，每轮多 3 次 XRT 分配。预建对象后的 5 项操作没有额外 XRT 分配，耗时仍有差异。尚未满足完整零桥接开销标准，未安装到正式运行目录。

## 2026-12-20 XSSH 公钥与指纹

新增 13 个原生入口和 4 个常量，累计 290/586，核对 467 个语言签名。`HostKey` 提供[公钥封装](../lib/bindings/xssh/examples/hostkey_blob.xl)、[OpenSSH 文本解码和比对](../lib/bindings/xssh/examples/hostkey_text.xl)、[公钥验签](../lib/bindings/xssh/examples/hostkey_verify.xl)与[指纹输出](../lib/bindings/xssh/examples/hostkey_fingerprint.xl)。使用上游原始测试中的公开向量，覆盖全部短前缀、算法与长度不匹配、带引号的选项、字段越界以及指纹结尾零字节。应用需要独立判断公钥是否可信。

早期候选 `v15` 中，签名与消息不匹配时 XRT 已返回认证失败状态，同时保留了密码库诊断。Windows 共享模块两次调用均正确返回，随后 `xl_script_module_unit_checked` 返回 0。分别隔离成功、签名不匹配、空输入和未知算法，仅不匹配路径复现。现在只将本次验签对应的签名或公钥拒绝诊断归入 SSH 状态。原生回归还验证调用方已有的错误对象得以保留。原始失败与对照记录按哈希保留。

[验收记录](../dev/release-materials/provenance/xrt-ssh-hostkey-candidate-20261220.json)对应 `build/xrt25/ssh19/v15b/`。Windows 246 项工具测试通过。完整源码包 171 项，安装包及绑定检查 172 项，合计 JIT 686 次、独立 AOT 685 次。8 个新测试与 4 个新范例按 4 种模式各重复 6 次，288/288 通过。26 套上游测试覆盖静态与动态，JIT 和独立 AOT 各 52 次。全部 547 个范例通过编译检查，每包抽取一个程序运行 JIT 和独立 AOT，25/25 通过。Linux x64 专项 25 项，合计 JIT 50 次、独立 AOT 49 次。两平台分别用验签和指纹测试验证静态、动态共享模块各调用两次并物理卸载。

[手写 C 对照](../lib/bindings/xssh/bench/hostkey.xl)在 Windows 并行构建期间运行，每项 9 对样本，每次预热计时 1,000 轮。表中为每轮中位耗时，单位为微秒。

| 操作 | 静态 C | 静态 xlang | 动态 C | 动态 xlang |
| --- | ---: | ---: | ---: | ---: |
| 读取公钥 | 0.039 | 0.228 | 0.039 | 0.225 |
| 读取文本行 | 1.449 | 1.759 | 1.482 | 1.722 |
| 解码公钥 | 3.013 | 4.663 | 2.992 | 4.836 |
| 比对公钥 | 1.247 | 1.561 | 1.183 | 1.480 |
| 输出指纹 | 3.275 | 4.925 | 3.242 | 4.552 |
| 验签成功 | 13609.089 | 13650.968 | 15109.345 | 13749.445 |

预建输入和工作区后，6 项均未观察到额外 XRT 分配。禁止 XRT 分配时仍可读取、解码、比对和输出指纹。调用耗时仍有差异，未达到完整零桥接开销标准，未安装到正式运行目录。

## 2026-12-20 XSSH 主机记录

新增 12 个原生入口和 18 个常量，累计 302/586，核对 482 个语言签名。`KnownHosts` 提供[单行解析](../lib/bindings/xssh/examples/known_hosts_line.xl)、[主机名及端口匹配](../lib/bindings/xssh/examples/known_hosts_patterns.xl)、[游标遍历](../lib/bindings/xssh/examples/known_hosts_cursor.xl)、[整份文本的信任判断](../lib/bindings/xssh/examples/known_hosts_trust.xl)和[哈希记录匹配](../lib/bindings/xssh/examples/known_hosts_hashed.xl)。测试使用内存中的固定文本和上游公开向量。默认采用严格模式，坏行和未知标记可定位。检查完整数据时会考虑后续撤销记录，证书机构候选不能直接视为匹配。字段和游标都不保存原始文本的地址。

[验收记录](../dev/release-materials/provenance/xrt-ssh-known-hosts-candidate-20261220.json)对应 `build/xrt25/ssh19/v16/`。Windows 265 项工具测试通过。完整源码包 185 项，安装包及绑定检查 186 项，合计 JIT 742 次、独立 AOT 741 次。9 个新测试与 5 个新范例按 4 种模式各重复 6 次，336/336 通过。29 套上游测试覆盖静态与动态，JIT 和独立 AOT 各 58 次。全部 552 个范例通过编译检查，每包抽取一个程序运行 JIT 和独立 AOT，25/25 通过。Linux x64 专项 29 项，合计 JIT 58 次、独立 AOT 57 次。两平台分别用信任判断和输出边界测试验证静态、动态共享模块各调用两次并物理卸载。

[手写 C 对照](../lib/bindings/xssh/bench/known_hosts.xl)在 Windows 并行构建期间运行，每项 9 对样本，每次预热计时 1,000 轮。表中为每轮中位耗时，单位为微秒。

| 操作 | 静态 C | 静态 xlang | 动态 C | 动态 xlang |
| --- | ---: | ---: | ---: | ---: |
| 读取单行 | 1.359 | 1.720 | 1.408 | 1.725 |
| 匹配主机名 | 0.156 | 0.266 | 0.155 | 0.264 |
| 比较公钥 | 1.152 | 1.469 | 1.175 | 1.461 |
| 跳过注释并读取条目 | 1.532 | 1.911 | 1.503 | 1.958 |
| 核对完整文本 | 2.961 | 3.555 | 2.925 | 3.489 |
| 拒绝无效端口 | 0.028 | 0.254 | 0.026 | 0.259 |

预建输入后，6 项均未观察到额外 XRT 分配。禁止 XRT 分配时仍可读取、比对和检查完整文本。调用耗时仍有差异，未达到完整零桥接开销标准，未安装到正式运行目录。

## 2026-12-20 XSSH 密钥交换基础操作

新增 12 个原生入口和 6 个常量，累计 314/586，核对 501 个语言签名。`KexMethod` 提供[初始消息](../lib/bindings/xssh/examples/method_init.xl)、[回复](../lib/bindings/xssh/examples/method_reply.xl)、[版本与提案记录](../lib/bindings/xssh/examples/method_transcript.xl)、[临时密钥对](../lib/bindings/xssh/examples/method_pair.xl)及[摘要与输出空间](../lib/bindings/xssh/examples/method_digest.xl)范例。固定输入在传入 XRT 前校验长度，可变缓冲区可通过 `wipe` 清零。测试核对上游的固定向量以及两个本机端点所得的交换摘要。此批只覆盖基础操作，尚未完成完整密钥交换会话和网络连接。

[验收记录](../dev/release-materials/provenance/xrt-ssh-kex-method-candidate-20261220.json)对应 `build/xrt25/ssh19/v17/`。Windows 285 项工具测试通过。完整源码包 199 项，安装包及绑定检查 200 项，合计 JIT 798 次、独立 AOT 797 次。9 个新测试与 5 个新范例按 4 种模式各重复 6 次，336/336 通过。33 套上游测试覆盖静态与动态，JIT 和独立 AOT 各 66 次。全部 557 个范例通过编译检查，每包抽取一个程序运行 JIT 和独立 AOT，25/25 通过。Windows 安装包全量回归初次在动态构建 `packet_padding` 时报告 XLIR 内存分配失败。保留失败记录，核对工具链和源码后逐例完整重跑，仅统计完整通过的复验。Linux x64 首轮在安装包审计时 GCC 编译超过 240 秒。保留初次日志，以相同编译选项和 900 秒的虚拟机时限完整复跑。专项 29 项，合计 JIT 58 次、独立 AOT 57 次。两平台分别用双端和固定向量测试验证静态、动态共享模块各调用两次并物理卸载。

[手写 C 对照](../lib/bindings/xssh/bench/kex_method.xl)在 Windows 并行构建期间运行，每项 9 对样本，每次预热计时 1,000 轮。表中为每轮中位耗时，单位为微秒。

| 操作 | 静态 C | 静态 xlang | 动态 C | 动态 xlang |
| --- | ---: | ---: | ---: | ---: |
| 读取初始消息 | 0.012 | 0.193 | 0.012 | 0.184 |
| 写入回复 | 0.063 | 1.475 | 0.063 | 1.574 |
| 计算记录长度 | 0.112 | 0.373 | 0.136 | 0.388 |
| 写入记录 | 0.256 | 1.849 | 0.289 | 1.983 |
| 生成交换摘要 | 7.340 | 10.156 | 7.521 | 10.277 |
| 派生输出 | 10.000 | 13.394 | 9.883 | 12.591 |

预建输入和工作区后，6 项均未观察到额外 XRT 分配。禁止 XRT 分配时仍可读写消息和保存记录。调用耗时仍有差异，未达到完整零桥接开销标准，未安装到正式运行目录。

## 2026-12-20 XSSH 密钥交换会话

新增 22 个原生入口和 24 个常量，累计 336/586，核对 526 个语言签名。`KexSession` 提供[会话事件](../lib/bindings/xssh/examples/session_events.xl)、[协商结果](../lib/bindings/xssh/examples/session_proposal.xl)、[客户端准备与撤销](../lib/bindings/xssh/examples/session_client.xl)、[短缓冲区重试与事务提交](../lib/bindings/xssh/examples/session_retry.xl)和[服务端摘要](../lib/bindings/xssh/examples/session_server.xl)。

[双端测试](../lib/bindings/xssh/test/kex_duplex.xl)使用上游公开测试向量，验证首次交换和重新协商的摘要、会话标识保持、签名不匹配后重试、客户端信任确认以及双向密钥切换。传输对象作为参数进入 xlang 的调用保护范围，回调重入会被拒绝。会话持有自己的提案副本，使用交替存储区确保失败时原有记录有效。超出内联空间的长记录另行分配，已验证失败后可重试、重复清理和存活分配数稳定。

[验收记录](../dev/release-materials/provenance/xrt-ssh-kex-session-candidate-20261220.json)对应 `build/xrt25/ssh19/v18/`。Windows 初次候选的 307 项工具测试通过。该轮回归覆盖源码包 212 项，安装包及绑定检查 213 项，合计 JIT 850 次、独立 AOT 849 次。9 个新测试与 5 个新范例按 4 种模式各重复 6 次，336/336 通过。35 套上游测试覆盖静态与动态，JIT 和独立 AOT 各 70 次。全部 562 个范例通过编译检查，每包抽取一个程序运行 JIT 和独立 AOT，25/25 通过。Windows 源码全量回归初次在构建 `io_inspect` 时报告 `xrt_decl.h` 变化。复查隔离工具链与原始副本一致，保留原日志并逐例完整重跑，仅统计完整通过的复验。Linux x64 专项 29 项，合计 JIT 58 次、独立 AOT 57 次。两平台分别用双端和长记录测试验证静态、动态共享模块各调用两次并物理卸载。

核对清单时发现，初次会话工厂测试沿用了提案分配测试的文件名 `kex_memory`，导致早期隔离回归只跑了新用例。仓库保留原文件，新用例改用 `session_memory`。原始记录中的 `kex_memory` 指会话工厂。已补充声明重名和文件完整性检查，308 项工具测试通过。Windows 使用相同的绑定和安装包，以源码、静态、动态和自动链接重新运行两个用例，另通过 JIT 和独立 AOT 各 8 次。这些补测未重复计入上面的次数。

[手写 C 对照](../lib/bindings/xssh/bench/kex_session.xl)在 Windows 并行构建期间运行，每项 9 对样本，每次预热计时 1,000 轮。表中为每轮中位耗时，单位为微秒。

| 操作 | 静态 C | 静态 xlang | 动态 C | 动态 xlang |
| --- | ---: | ---: | ---: | ---: |
| 创建与释放 | 2.151 | 12.460 | 2.177 | 12.215 |
| 下一事件 | 0.007 | 0.398 | 0.008 | 0.398 |
| 协商结果 | 0.009 | 0.577 | 0.010 | 0.607 |
| 准备与撤销 | 0.040 | 2.180 | 0.042 | 2.235 |
| 完成检查 | 0.011 | 0.830 | 0.011 | 0.849 |
| 拒绝无效撤销 | 0.009 | 0.402 | 0.010 | 0.397 |

创建与释放相对 C 栈对象每轮多 3 次 XRT 分配。预建对象后其余 5 项均未观察到额外 XRT 分配。内联存储区从原型的 512 字节调整到每个 768 字节，覆盖实测的 672 字节默认提案记录及服务端公钥。禁止 XRT 分配时仍可开始默认交换并反复撤销准备好的消息。调用耗时仍有差异，未达到完整零桥接开销标准，未安装到正式运行目录。

## 2026-12-20 XSSH 连接级交换

新增 16 个原生入口和 9 个常量，累计 352/586，核对 547 个语言签名。`KexExchange` 提供[版本事务](../lib/bindings/xssh/examples/exchange_version.xl)、[缓冲池](../lib/bindings/xssh/examples/exchange_pool.xl)、[复制记录](../lib/bindings/xssh/examples/exchange_record.xl)、[只读访问](../lib/bindings/xssh/examples/exchange_inspect.xl)和[准备消息](../lib/bindings/xssh/examples/exchange_prepare.xl)。内部会话复用独立会话的操作，不重复计入映射。`inspectSession` 仅提供只读访问。`withSession` 可推进事务，不能重建或销毁内部对象。

[双端测试](../lib/bindings/xssh/test/exchange_duplex.xl)验证首次交换和重新协商。两个独立回调之间保留主机公钥，回调返回后之前取得的视图失效。关闭池句柄不会破坏交换对象持有的引用。回调内重入清理会被拒绝，显式关闭会延迟到退出回调后再归还底层资源。另有 4 个反向编译样例确认只读视图无法写入，借用对象无法清除或关闭。

[验收记录](../dev/release-materials/provenance/xrt-ssh-kex-exchange-candidate-20261220.json)对应 `build/xrt25/ssh19/v19/`。Windows 初次 331 项工具测试通过。继承会话用例更名和清单检查后，332 项工具测试通过，两个内存用例分别在四种模式补测。完整源码包 227 项，安装包及绑定检查 228 项，合计 JIT 910 次、独立 AOT 909 次。9 个新测试与 5 个新范例按 4 种模式各重复 6 次，336/336 通过。37 套上游测试覆盖静态与动态，JIT 和独立 AOT 各 74 次。全部 567 个范例通过编译检查，每包抽取一个程序运行 JIT 和独立 AOT，25/25 通过。Linux x64 专项 29 项，合计 JIT 58 次、独立 AOT 57 次。两平台分别用双端和回调重入测试验证静态、动态共享模块各调用两次并物理卸载。

[手写 C 对照](../lib/bindings/xssh/bench/kex_exchange.xl)在 Windows 并行构建期间运行，每项 9 对样本，每次预热计时 1,000 轮。表中为每轮中位耗时，单位为微秒。

| 操作 | 静态 C | 静态 xlang | 动态 C | 动态 xlang |
| --- | ---: | ---: | ---: | ---: |
| 创建与释放 | 2.469 | 12.483 | 2.510 | 12.161 |
| 就绪检查 | 0.014 | 0.915 | 0.016 | 0.989 |
| 读取阶段 | 0.004 | 1.226 | 0.005 | 1.242 |
| 准备与撤销提案 | 2.549 | 6.227 | 2.424 | 5.825 |
| 拒绝过早借用 | 0.014 | 2.208 | 0.015 | 2.252 |
| 拒绝未准备的提交 | 0.012 | 0.901 | 0.013 | 0.923 |

创建与释放相对 C 栈对象每轮多 3 次 XRT 分配。准备与撤销提案时，双方每轮均分配 1 次。其余 4 项未观察到 XRT 分配。调用耗时仍有差异，未达到完整零桥接开销标准，未安装到正式运行目录。

## 2026-12-20 XSSH 认证消息

新增 25 个原生入口和 29 个常量，累计 377/586，核对 599 个语言签名。`AuthMessage` 提供[公告](../lib/bindings/xssh/examples/auth_notice.xl)、[请求](../lib/bindings/xssh/examples/auth_request.xl)、[交互提示](../lib/bindings/xssh/examples/auth_prompts.xl)和[响应列表](../lib/bindings/xssh/examples/auth_choices.xl)范例。`AuthGuard` 的[配额范例](../lib/bindings/xssh/examples/auth_budget.xl)展示如何保存每次调用返回的新状态。消息只在内存内使用合成数据编解码，没有连接外部服务。

验证消息截断、非零起始位置、空列表、257 项长列表、无效游标、提示和回显数组不等长。限制策略核对四种配额、时间单位、完成状态及达到限制后继续调用的决策。禁止 XRT 分配后，仍能读取挑战、取出提示并更新配额。

[验收记录](../dev/release-materials/provenance/xrt-ssh-auth-candidate-20261220.json)对应 `build/xrt25/ssh19/v20/`。Windows 356 项工具测试通过。完整源码包 243 项，安装包及绑定检查 244 项，合计 JIT 974 次、独立 AOT 973 次。11 个新测试和 5 个新范例按 4 种模式各重复 6 次，384/384 通过。40 套上游测试覆盖静态与动态，JIT 和独立 AOT 各 80 次。全部 572 个范例通过编译检查，每包抽取一个程序运行 JIT 和独立 AOT，25/25 通过。Linux x64 专项 33 项，合计 JIT 66 次、独立 AOT 65 次。两平台分别用长列表和配额边界测试验证静态、动态共享模块各调用两次并物理卸载。

[手写 C 对照](../lib/bindings/xssh/bench/auth.xl)在 Windows 并行构建期间运行，每项 9 对样本，每次预热计时 1,000 轮。表中为每轮中位耗时，单位为微秒。

| 操作 | 静态 C | 静态 xlang | 动态 C | 动态 xlang |
| --- | ---: | ---: | ---: | ---: |
| 写入请求 | 0.115 | 1.477 | 0.121 | 1.454 |
| 写入两项提示 | 0.170 | 4.373 | 0.166 | 3.993 |
| 解析挑战 | 0.136 | 1.531 | 0.108 | 1.622 |
| 读取一项提示 | 0.049 | 1.430 | 0.050 | 1.447 |
| 写入两项响应 | 0.111 | 3.292 | 0.112 | 4.180 |
| 更新配额 | 0.041 | 0.193 | 0.041 | 0.189 |

写入提示和响应列表时，每轮比手写 C 多 1 次 XRT 分配。其余 4 项未观察到 XRT 分配。调用耗时仍有差异，未达到完整零桥接开销标准，未安装到正式运行目录。

## 2026-12-20 XSSH 认证方法

新增 15 个原生入口和 3 个常量，累计 392/586，核对 629 个语言签名。`AuthMethod` 负责密码、公钥和基于主机的报文编解码。范例包括[更改提示](../lib/bindings/xssh/examples/methods_notice.xl)、[清理明文](../lib/bindings/xssh/examples/methods_cleanup.xl)、[公钥回复](../lib/bindings/xssh/examples/methods_reply.xl)、[检查名称](../lib/bindings/xssh/examples/methods_identity.xl)和[提取主机字段](../lib/bindings/xssh/examples/methods_fields.xl)。均使用内存中的合成数据。解析成功仅表示格式合法。

密码参数使用可擦除的 `Buffer`。上游对缺失的新密码和签名分别提供空字符串常量和空指针。绑定先检查存在标记，缺失时返回全零区间，避免对不属于原始输入的指针做减法。测试覆盖区间、截断、消息号复用、标签和主机名长度边界、签名原文拼接和失败回滚。

[验收记录](../dev/release-materials/provenance/xrt-ssh-auth-methods-candidate-20261220.json)对应 `build/xrt25/ssh19/v21/`。Windows 368 项工具测试通过。完整源码包 258 项，安装包及绑定检查 259 项，合计 JIT 1,034 次、独立 AOT 1,033 次。10 个新测试和 5 个新范例按 4 种模式各重复 6 次，360/360 通过。43 套上游测试覆盖静态与动态，JIT 和独立 AOT 各 86 次。全部 577 个范例通过编译检查，每包抽取一个程序运行 JIT 和独立 AOT，25/25 通过。Linux x64 专项 31 项，合计 JIT 62 次、独立 AOT 61 次。两平台分别用可选字段和禁止分配测试验证静态、动态共享模块各调用两次并物理卸载。

[手写 C 对照](../lib/bindings/xssh/bench/methods.xl)在 Windows 并行构建期间运行，每项 9 对样本，每次预热计时 1,000 轮。表中为每轮中位耗时，单位为微秒。

| 操作 | 静态 C | 静态 xlang | 动态 C | 动态 xlang |
| --- | ---: | ---: | ---: | ---: |
| 检查主机名 | 0.026 | 0.024 | 0.028 | 0.025 |
| 写入更改提示 | 0.073 | 1.465 | 0.069 | 1.532 |
| 写入公钥回复 | 0.083 | 1.511 | 0.090 | 1.527 |
| 写入带签名请求 | 0.299 | 1.820 | 0.312 | 1.884 |
| 解析公钥请求 | 0.178 | 1.712 | 0.162 | 1.686 |
| 写入主机字段 | 0.370 | 1.900 | 0.371 | 1.943 |

预建输入和工作区后，6 项均未观察到 XRT 分配。耗时仍有差异，未达到完整零桥接开销标准，未安装到正式运行目录。

## 2026-12-20 XSSH 认证会话

新增 18 个原生入口和 24 个常量，累计 410/586，核对 656 个语言签名。`AuthSession` 协调服务协商、认证事件、报文事务和配额。`TransportCore.writePrepare` 新增可变缓冲区及其区间重载，允许直接传入可擦除的工作区。范例包括[握手前置条件](../lib/bindings/xssh/examples/login_start.xl)、[服务协商报文](../lib/bindings/xssh/examples/login_service.xl)、[区间写入与取消](../lib/bindings/xssh/examples/login_payload.xl)和[超时策略](../lib/bindings/xssh/examples/login_limit.xl)。

[双端流程](../lib/bindings/xssh/test/exchange_duplex.xl)在原有握手和重新协商测试中加入认证。使用本机内存端点及合成数据，检查消息次序、传输提交前的拒绝、写入取消不计费、重新协商后继续、读取放弃后终止、消息预算和超时边界。认证会话在参数有效期间读取原生字段、转换为区间并清除借用指针。事务结束后不能再查询旧字段。原文仍由调用者管理。

[验收记录](../dev/release-materials/provenance/xrt-ssh-auth-session-candidate-20261220.json)对应 `build/xrt25/ssh19/v22/`。Windows 396 项工具测试通过。完整源码包 270 项，安装包及绑定检查 271 项，合计 JIT 1,082 次、独立 AOT 1,081 次。8 个新测试、1 个扩充的双端测试和 4 个新范例按 4 种模式各重复 6 次，312/312 通过。上游认证会话测试首轮输出多出结构大小、消息数和字节数，已保留原始日志。按锁定源码补齐这行预期值后，44 套上游测试覆盖静态与动态，JIT 和独立 AOT 各 88 次。全部 581 个范例通过编译检查，每包抽取一个程序运行 JIT 和独立 AOT，25/25 通过。Linux x64 专项 27 项，合计 JIT 54 次、独立 AOT 53 次。两平台分别用双端和跨线程测试验证静态、动态共享模块各调用两次并物理卸载。

[手写 C 对照](../lib/bindings/xssh/bench/login.xl)在 Windows 并行构建期间运行，每项 9 对样本，每次预热计时 1,000 轮。测量创建、状态和拒绝分支，不含网络通信。表中为每轮中位耗时，单位为微秒。

| 操作 | 静态 C | 静态 xlang | 动态 C | 动态 xlang |
| --- | ---: | ---: | ---: | ---: |
| 创建与释放 | 0.064 | 10.381 | 0.078 | 10.319 |
| 读取事件 | 0.006 | 0.422 | 0.007 | 0.407 |
| 读取阶段 | 0.004 | 1.117 | 0.004 | 1.159 |
| 拒绝提前开始 | 0.016 | 0.931 | 0.017 | 0.883 |
| 拒绝事务外读取 | 0.020 | 0.508 | 0.020 | 0.489 |
| 拒绝提前写入 | 0.020 | 2.193 | 0.019 | 2.139 |

创建与释放相对 C 栈对象每轮多 3 次 XRT 分配。其余 5 项未观察到 XRT 分配。调用耗时仍有差异，未达到完整零桥接开销标准，未安装到正式运行目录。

## 2026-12-20 XSSH 转发报文

新增 10 个原生入口和 4 个常量，累计 420/586，核对 681 个语言签名。`ForwardMessage` 提供[请求](../lib/bindings/xssh/examples/forward_request.xl)、[取消](../lib/bindings/xssh/examples/forward_cancel.xl)、[成功回复](../lib/bindings/xssh/examples/forward_result.xl)及[通道字段](../lib/bindings/xssh/examples/forward_envelope.xl)范例。只使用本机内存中的合成报文，没有打开监听器或连接。

全局请求和通道打开报文先解析公共字段，再检查具体类型和剩余长度。地址保留原始二进制数据，以相对输入区开头的偏移和长度返回。测试覆盖空地址、嵌入零字节、端口 0、65535、65536、输入区间、回复标志、所有短前缀、尾随字节和写入失败回滚。

[验收记录](../dev/release-materials/provenance/xrt-ssh-forward-candidate-20261220.json)对应 `build/xrt25/ssh19/v23/`。Windows 410 项工具测试通过。源码专项 11 项，安装包专项及绑定检查 12 项，合计 JIT 46 次、独立 AOT 45 次。另有完整源码包 281 项通过 JIT 和独立 AOT。7 个新测试和 4 个新范例按 4 种模式各重复 6 次，264/264 通过。45 套上游测试覆盖静态与动态，JIT 和独立 AOT 各 90 次。全部 585 个范例通过编译检查，每包抽取一个程序运行 JIT 和独立 AOT，25/25 通过。Linux x64 专项 23 项，合计 JIT 46 次、独立 AOT 45 次。两平台分别用截断和禁止分配测试验证静态、动态共享模块各调用两次并物理卸载。

[手写 C 对照](../lib/bindings/xssh/bench/forward.xl)在 Windows 并行构建期间运行，每项 9 对样本，每次预热计时 1,000 轮。表中为每轮中位耗时，单位为微秒。

| 操作 | 静态 C | 静态 xlang | 动态 C | 动态 xlang |
| --- | ---: | ---: | ---: | ---: |
| 写入请求 | 0.068 | 1.452 | 0.067 | 1.470 |
| 解析请求 | 0.078 | 1.494 | 0.078 | 1.452 |
| 写入成功回复 | 0.023 | 1.377 | 0.027 | 1.303 |
| 写入通道头和字段 | 0.099 | 1.572 | 0.096 | 1.549 |
| 解析通道头和字段 | 0.095 | 1.499 | 0.094 | 1.470 |
| 拒绝无效端口 | 0.018 | 1.386 | 0.020 | 1.365 |

预建输入和工作区后，6 项均未观察到 XRT 分配。调用耗时仍有差异，未达到完整零桥接开销标准，未安装到正式运行目录。

## 2026-12-20 XSSH 连接会话

新增 11 个原生入口和 18 个常量，累计 431/586，核对 699 个语言签名。`ConnectionSession` 负责认证后的连接层事务。提供[启动条件](../lib/bindings/xssh/examples/connection_start.xl)、[开通参数](../lib/bindings/xssh/examples/connection_open.xl)、[应答顺序](../lib/bindings/xssh/examples/connection_tokens.xl)及[窗口恢复](../lib/bindings/xssh/examples/connection_window.xl)范例。后三个使用独立组件分别演示流程。

[完整双端测试](../lib/bindings/xssh/test/exchange_duplex.xl)在本机内存中交换 14 种连接报文。读写事务提交前不能更换通道和队列存储，写入取消后可以重试，读取取消会结束会话。开通请求提交后，禁止再次发送或撤销原分配。应用消费普通和扩展数据后，显式提交窗口调整。全局与各通道独立维护应答顺序。会话使用私有通道表和原生解析函数，没有开放自定义解析回调。为选择应答队列，通道请求会额外解析一次。

[验收记录](../dev/release-materials/provenance/xrt-ssh-connection-candidate-20261220.json)对应 `build/xrt25/ssh19/v24/`。Windows 441 项工具测试通过。源码专项 11 项，安装包专项及绑定检查 12 项，合计 JIT 46 次、独立 AOT 45 次。6 个新测试、1 个扩展的双端测试和 4 个新范例按 4 种模式各重复 6 次，264/264 通过。46 套上游测试覆盖静态与动态，JIT 和独立 AOT 各 92 次。全部 589 个范例通过编译检查，每包抽取一个程序运行 JIT 和独立 AOT，25/25 通过。Linux x64 专项 23 项，合计 JIT 46 次、独立 AOT 45 次。两平台分别用双端和跨线程测试验证静态、动态共享模块各调用两次并物理卸载。

[手写 C 对照](../lib/bindings/xssh/bench/connection.xl)在 Windows 并行构建期间运行，每项 9 对样本，每次预热计时 1,000 轮。表中为每轮中位耗时，单位为微秒。

| 操作 | 静态 C | 静态 xlang | 动态 C | 动态 xlang |
| --- | ---: | ---: | ---: | ---: |
| 创建与释放 | 0.413 | 11.778 | 0.402 | 11.312 |
| 活动状态 | 0.006 | 1.036 | 0.008 | 1.081 |
| 全局应答数 | 0.008 | 1.148 | 0.008 | 1.033 |
| 拒绝过早启动 | 0.017 | 0.835 | 0.018 | 0.871 |
| 通道计数 | 0.033 | 1.167 | 0.036 | 1.191 |
| 拒绝空读事务撤销 | 0.007 | 0.419 | 0.010 | 0.403 |

相对 C 栈对象，创建和释放每轮多 3 次 XRT 分配。其余 5 项未观察到 XRT 分配。对照只覆盖初始化、空闲查询及状态检查，尚未覆盖认证后的通道收发成本。未达到完整零桥接开销标准，未安装到正式运行目录。

## 2026-12-20 XSSH 统一会话核心

新增 24 个原生入口和 50 个常量，累计 455/586，核对 732 个语言签名。`SessionCore` 配合独立的 `TransportCore` 组织版本交换、密钥协商、认证和连接事务。提供[驱动动作](../lib/bindings/xssh/examples/session_core_actions.xl)、[合并写入](../lib/bindings/xssh/examples/session_core_proposal.xl)、[分步重试](../lib/bindings/xssh/examples/session_core_retry.xl)和[双端收发](../lib/bindings/xssh/examples/session_core_pair.xl)范例。

[双端测试](../lib/bindings/xssh/test/session_core_duplex.xl)使用 XRT 公开协议向量和本机合成数据，验证双向密钥激活、主机信任确认、认证、全局请求等待期间重新协商、通道应答、数据消费、关闭和读事务中止。访问子对象时使用受限回调或快照。会话复用连接层的通道表和应答队列适配，暂未开放外部解析回调。分步写入暂存副本，绑定成功、撤销或释放时擦除。合并写入在本次调用内完成绑定，不留存原输入地址。

[验收记录](../dev/release-materials/provenance/xrt-ssh-session-core-candidate-20261220.json)对应 `build/xrt25/ssh19/v25/`。Windows 481 项工具测试通过。源码专项 15 项，安装包专项及绑定检查 16 项，合计 JIT 62 次、独立 AOT 61 次。11 个新测试和 4 个新范例按 4 种模式各重复 6 次，360/360 通过。48 套上游测试覆盖静态与动态，JIT 和独立 AOT 各 96 次。全部 593 个范例通过编译检查，每包抽取一个程序运行 JIT 和独立 AOT，25/25 通过。Linux x64 专项 31 项，合计 JIT 62 次、独立 AOT 61 次。两平台分别用双端和回调重入测试验证静态、动态共享模块各调用两次并物理卸载。

[手写 C 对照](../lib/bindings/xssh/bench/session_core.xl)在 Windows 并行构建期间运行，每项 9 对样本，每次预热计时 1,000 轮。表中为每轮中位耗时，单位为微秒。

| 操作 | 静态 C | 静态 xlang | 动态 C | 动态 xlang |
| --- | ---: | ---: | ---: | ---: |
| 创建与释放 | 3.139 | 13.338 | 3.046 | 12.952 |
| 查询动作 | 0.013 | 0.905 | 0.015 | 0.897 |
| 查询阶段 | 0.011 | 0.907 | 0.012 | 0.956 |
| 分步写入并撤销 | 3.700 | 12.548 | 3.446 | 12.280 |
| 合并写入并撤销 | 3.536 | 8.905 | 3.430 | 8.841 |
| 拒绝空写事务撤销 | 0.009 | 0.943 | 0.011 | 0.924 |

创建和释放比 C 栈对象每轮多 3 次 XRT 分配。写入并撤销 KEXINIT 时，手写 C 保持输入有效，每轮分配 1 次。xlang 合并写入同为 1 次，分步写入因保留副本多 1 次。其他 3 项均未观察到 XRT 分配。耗时尚有差距，未达到完整零桥接开销标准，未安装到正式运行目录。

## 2026-12-20 XSSH TCP 传输

新增 16 个原生入口和 4 个常量，累计 471/586，核对 752 个语言签名。`TransportTcp` 持有传输和有界输入。提供[配置与撤销](../lib/bindings/xssh/examples/transport_tcp_start.xl)、[分段接收](../lib/bindings/xssh/examples/transport_tcp_banner.xl)、[空间不足时重试](../lib/bindings/xssh/examples/transport_tcp_limit.xl)和[本机回环](../lib/bindings/xssh/examples/transport_tcp_loopback.xl)范例。

[回环测试](../lib/bindings/xssh/test/transport_tcp_duplex.xl)运行在两个网络工作线程上。`writeSubmit` 在同步调用中借用 `TcpStream`。发送队列可接管普通堆缓冲区，已关闭的流和无效时间不能消费待发数据。`readPrepare` 返回的偏移由明文工作区标志区分来源。提交前可按区间复制输入。`readAbort` 也会消费当前区段并终止传输。测试使用固定协议向量和模拟方法标签，范围止于传输层。

[验收记录](../dev/release-materials/provenance/xrt-ssh-transport-tcp-candidate-20261220.json)对应 `build/xrt25/ssh19/v26/` 和 `v26fix/linux/`。首次构建缺少 `XRT_MODULE_VALUE_CONTAINER`，已补齐清单并重建。原生回环测试使用锁定版本的 `include/xrt/detail/wait.h`。Windows 514 项工具测试通过。源码专项 12 项，安装包专项及绑定检查 13 项，合计 JIT 50 次、独立 AOT 49 次。8 个测试和 4 个范例按 4 种模式各重复 6 次，288/288 通过。50 套上游测试覆盖静态与动态，JIT 和独立 AOT 各 100 次。全部 597 个范例通过编译检查，每包抽取一个程序运行 JIT 和独立 AOT，25/25 通过。Linux x64 专项 25 项，JIT 50 次、独立 AOT 49 次。两平台分别用双端和回调测试验证静态、动态共享模块各调用两次并物理卸载。

[手写 C 对照](../lib/bindings/xssh/bench/transport_tcp.xl)在 Windows 并行构建期间运行，每项 9 对样本，每次预热计时 1,000 轮。表中为每轮中位耗时，单位为微秒。并行负载影响耗时，保留每组的观测范围。

| 操作 | 静态 C | 静态 xlang | 动态 C | 动态 xlang |
| --- | ---: | ---: | ---: | ---: |
| 创建与释放 | 9.740 | 101.294 | 9.828 | 19.078 |
| 查询输入大小 | 0.006 | 1.215 | 0.006 | 1.204 |
| 追加一个字节 | 0.533 | 1.338 | 0.576 | 1.205 |
| 复制版本行 | 0.025 | 1.890 | 0.025 | 1.799 |
| 准备版本行并撤销 | 1.018 | 3.592 | 0.983 | 3.538 |
| 拒绝空事务撤销 | 0.012 | 0.538 | 0.015 | 0.546 |

首次对照在循环内部构造版本字符串，每轮比 C 多一次 XRT 分配。移到循环外后静态和动态两种链接模式均为每轮一次，与 C 一致。创建和释放仍比栈上 C 对象多 3 次 XRT 分配。其余操作未观察到额外 XRT 分配，耗时仍有差距。没有计入网络延迟，未达到完整零桥接开销标准，未安装到正式运行目录。

## 2026-12-20 XSSH TCP 会话

新增 23 个原生入口，累计 494/586，核对 781 个语言签名。`SessionTcp` 组合传输和会话状态，复用统一会话核心的受限协商访问和通道表。提供[下一动作](../lib/bindings/xssh/examples/session_tcp_actions.xl)、[接收版本](../lib/bindings/xssh/examples/session_tcp_receive.xl)、[回环连接](../lib/bindings/xssh/examples/session_tcp_pair.xl)和[提交提案](../lib/bindings/xssh/examples/session_tcp_offer.xl)范例。

[双端测试](../lib/bindings/xssh/test/session_tcp_duplex.xl)在回环地址上使用固定协议向量及合成认证，验证方向密钥激活、主机确认、认证、重新协商、请求与应答、通道关闭和读取中止。工作区由会话持有，完整报文到达后才按需分配。分配失败不消费线路输入，读事务完成后擦除已用明文。会话与流分别释放。原生测试的两个 TCP 会话文件自带断言，对它们按实际引用的头文件校验。

[验收记录](../dev/release-materials/provenance/xrt-ssh-session-tcp-candidate-20261220.json)对应 `build/xrt25/ssh19/v27/`。Windows 565 项工具测试通过。完整源码包 331 项，安装包及绑定检查 332 项，合计 JIT 1,326 次、独立 AOT 1,325 次。9 个测试和 4 个范例按 4 种模式各重复 6 次，312/312 通过。52 套上游测试覆盖静态与动态，JIT 和独立 AOT 各 104 次。全部 601 个范例通过编译检查，每包抽取一个程序运行 JIT 和独立 AOT，25/25 通过。Linux x64 专项 27 项，JIT 54 次、独立 AOT 53 次。两平台分别用双端和回调测试验证静态、动态共享模块各调用两次并物理卸载。

[手写 C 对照](../lib/bindings/xssh/bench/session_tcp.xl)在 Windows 并行构建期间运行，每项 9 对样本，每次预热计时 1,000 轮。表中为每轮中位耗时，单位为微秒。并行负载影响耗时，保留每组的观测范围。

| 操作 | 静态 C | 静态 xlang | 动态 C | 动态 xlang |
| --- | ---: | ---: | ---: | ---: |
| 创建与释放 | 24.068 | 125.156 | 24.494 | 111.529 |
| 查询下一动作 | 0.020 | 0.502 | 0.021 | 0.517 |
| 追加一个字节 | 0.581 | 1.189 | 0.561 | 1.311 |
| 复制版本行 | 0.026 | 1.834 | 0.026 | 1.801 |
| 准备版本行并撤销 | 1.932 | 4.394 | 2.144 | 4.660 |
| 拒绝空事务撤销 | 0.017 | 0.513 | 0.019 | 0.526 |

创建和释放比 C 栈对象多 3 次 XRT 分配。准备版本行并撤销时，两种实现每轮各分配 2 次。其余操作未观察到额外 XRT 分配。耗时仍有差距，未计入网络延迟，未达到完整零桥接开销标准，未安装到正式运行目录。

## 2026-12-20 XSSH 会话读取器

新增 9 个入口和 5 个常量，累计 503/586，核对 790 个语言签名。`SessionTcp` 直接持有可选读取器，提供[启用和释放](../lib/bindings/xssh/examples/reader_start.xl)、[等待完整输入](../lib/bindings/xssh/examples/reader_input.xl)和[提交提案](../lib/bindings/xssh/examples/reader_offer.xl)范例。接口通过会话提供，不向调用方导出内部指针。

[同一双端测试](../lib/bindings/xssh/test/session_tcp_duplex.xl)分别执行会话直接读包和动态读取器两条路径。测试验证读写阶段、输入分片、明文工作区分配失败后重试、无效提交保留载荷、主机公钥在重新协商后的保留、通道事务和终止。读取器使用期间不能从普通路径提交同一输入。有未决事务或保留的主机公钥时禁止单独释放读取器，释放会话时一起清理。

[验收记录](../dev/release-materials/provenance/xrt-ssh-session-reader-candidate-20261220.json)对应 `build/xrt25/ssh19/v28/`。Windows 587 项工具测试通过。源码专项 8 项，安装包专项及绑定检查 9 项，合计 JIT 34 次、独立 AOT 33 次。4 个新测试、1 个扩展测试和 3 个范例按 4 种模式各重复 6 次，192/192 通过。53 套上游测试覆盖静态与动态，JIT 和独立 AOT 各 106 次。全部 604 个范例通过编译检查，每包抽取一个程序运行 JIT 和独立 AOT，25/25 通过。Linux x64 专项 17 项，JIT 34 次、独立 AOT 33 次。两平台使用双端和释放测试验证静态、动态共享模块各调用两次并物理卸载。

[手写 C 对照](../lib/bindings/xssh/bench/reader.xl)在 Windows 并行构建期间运行，每项 9 对样本，每次预热计时 1,000 轮。表中为每轮中位耗时，单位为微秒。并行负载影响耗时，保留每组的观测范围。

| 操作 | 静态 C | 静态 xlang | 动态 C | 动态 xlang |
| --- | ---: | ---: | ---: | ---: |
| 启用与停用 | 0.096 | 1.152 | 0.099 | 1.148 |
| 读取状态 | 0.016 | 1.178 | 0.016 | 1.242 |
| 查看会话阶段 | 0.030 | 0.574 | 0.033 | 0.548 |
| 尚未收到主机公钥 | 0.023 | 1.686 | 0.024 | 1.834 |
| 等待报文 | 0.048 | 0.676 | 0.050 | 0.706 |
| 拒绝空读事务撤销 | 0.020 | 0.517 | 0.022 | 0.493 |

会话已构建的条件下，这六组操作未观察到 XRT 分配。数据包、主机公钥和明文工作区的完整路径另需对照。未达到完整零桥接开销标准，未安装到正式运行目录。

## 2026-12-20 XSSH 密钥容器

新增 8 个入口和 4 个常量，累计 511/586，核对 800 个语言签名。`PrivateKey` 直接使用调用方的可擦除缓冲区。[解码范例](../lib/bindings/xssh/examples/identity_size.xl)先查询所需大小，[公钥遍历](../lib/bindings/xssh/examples/identity_list.xl)展示可重试的游标，[离线签名](../lib/bindings/xssh/examples/identity_sign.xl)演示使用现有 XRT 接口并独立验签。范例和测试使用上游公开样本。支持识别加密容器、解析未加密的单个 Ed25519 身份。

解析结果只保留偏移和长度。每次调用检查范围，输出与输入不得重叠。密钥缓冲区由调用方在 `finally` 中清理。解码后容器无效会擦除目标区，空间不足保留原内容。测试覆盖全部 250 种截断长度、双公钥、独立签名向量、异常路径清理和分配故障。初次检查发现 PEM 标签缺失的诊断会穿透返回码，现仅清除本次格式错误或查找失败对应的诊断。原调用方的错误保留，静态和动态宿主均检查这一行为。

[验收记录](../dev/release-materials/provenance/xrt-ssh-identity-candidate-20261220.json)对应 `build/xrt25/ssh19/v29/`。Windows 612 项工具测试通过。源码专项 10 项，安装包专项及绑定检查 11 项，合计 JIT 42 次、独立 AOT 41 次。7 个测试和 3 个范例按 4 种模式各重复 6 次，240/240 通过。56 套上游测试覆盖静态与动态，JIT 和独立 AOT 各 112 次。全部 607 个范例通过编译检查，每包抽取一个程序运行 JIT 和独立 AOT，25/25 通过。Linux x64 专项 21 项，JIT 42 次、独立 AOT 41 次。两平台使用签名和错误处理测试验证静态、动态共享模块各调用两次并物理卸载。

[手写 C 对照](../lib/bindings/xssh/bench/identity.xl)在 Windows 并行构建期间运行，每项 9 对样本，每次预热计时 1,000 轮。表中为每轮中位耗时，单位为微秒。并行负载影响耗时，保留每组的观测范围。

| 操作 | 静态 C | 静态 xlang | 动态 C | 动态 xlang |
| --- | ---: | ---: | ---: | ---: |
| 查询 PEM 大小 | 8.950 | 11.010 | 8.859 | 10.523 |
| 解码 PEM | 18.085 | 21.635 | 17.730 | 20.627 |
| 读取容器 | 0.083 | 1.678 | 0.087 | 1.655 |
| 检查加密标记 | 0.087 | 1.559 | 0.085 | 1.429 |
| 创建游标 | 0.082 | 1.490 | 0.080 | 1.516 |
| 读取公钥 | 0.049 | 1.393 | 0.051 | 1.431 |

使用预分配缓冲区时，这六组容器和游标操作未观察到 XRT 分配。签名和验签的成本未计入。未达到完整零桥接开销标准，未安装到正式运行目录。

## 2026-12-20 XSSH 客户端核心

新增 10 个入口和 14 个常量，累计 521/586，核对 811 个语言签名。`SessionTcp` 可启用客户端状态机，继续复用读取器和 TCP 写事务。三个范例分别演示[配置](../lib/bindings/xssh/examples/client_core_config.xl)、[版本行准备与回滚](../lib/bindings/xssh/examples/client_core_start.xl)和[准备首个协商报文](../lib/bindings/xssh/examples/client_core_offer.xl)。

[双端回环测试](../lib/bindings/xssh/test/client_core_duplex.xl)使用 XRT 公开样本和合成数据。客户端等候应用核对公钥，分别验证拒绝、接受、认证方法列表、部分成功标记、两种认证报文及进入连接阶段。用户名和版本号按会话保存。密码和身份输入仅在同步构造时使用，构造完成立即断开临时引用并清零客户端输出工作区。读取器在提交前保存方法列表。注入分配失败后保留读事务并重试，首次协商报文分配失败也可重试。上游 `client_core_oom` 要求进程启动前安装全局分配器，未计入宿主测试，以上故障注入使用运行时内存诊断接口。

[验收记录](../dev/release-materials/provenance/xrt-ssh-client-core-candidate-20261220.json)对应 `build/xrt25/ssh19/v30/`。Windows 647 项工具测试通过。源码专项 9 项，安装包专项及绑定检查 10 项，合计 JIT 38 次、独立 AOT 37 次。6 个测试和 3 个范例按 4 种模式各重复 6 次，216/216 通过。59 套上游测试覆盖静态与动态，JIT 和独立 AOT 各 118 次。全部 610 个范例通过编译检查，每包抽取一个程序运行 JIT 和独立 AOT，25/25 通过。Linux x64 专项 19 项，JIT 38 次、独立 AOT 37 次。两平台使用双端和内存测试验证静态、动态共享模块各调用两次并物理卸载。

[手写 C 对照](../lib/bindings/xssh/bench/client_core.xl)在 Windows 并行构建期间运行，每项 9 对样本，每次预热计时 1,000 轮。表中为每轮中位耗时，单位为微秒。并行负载影响耗时，保留每组的观测范围。

| 操作 | 静态 C | 静态 xlang | 动态 C | 动态 xlang |
| --- | ---: | ---: | ---: | ---: |
| 默认配置 | 0.091 | 0.234 | 0.085 | 0.240 |
| 创建与清理客户端 | 0.670 | 3.355 | 0.669 | 3.292 |
| 查询空方法列表 | 0.007 | 1.810 | 0.010 | 1.720 |
| 版本行准备与撤销 | 1.986 | 3.211 | 1.858 | 3.098 |
| 查询未决事务 | 0.033 | 0.531 | 0.035 | 0.521 |
| 拒绝错误阶段的主机确认 | 0.027 | 0.539 | 0.026 | 0.540 |

两边都预先创建会话和读取器。创建客户端时 xlang 额外分配一次，保存核心、用户名和版本号。版本行准备与回滚两边各分配两次，其余操作未观察到 XRT 分配。未测量完整认证链路的耗时。未达到完整零桥接开销标准，未安装到正式运行目录。

## 2026-12-20 XSSH 流式会话

新增 13 个原生入口和 11 个常量，累计 534/586。833 条签名映射按原生入口计数，初始化和安装网络事件表共用同一个 `SessionStream.connect`。当前只包含主动建立连接，接收连接时的 `Attach` 单独验收。三个范例分别演示[连接和停止](../lib/bindings/xssh/examples/stream_open.xl)、[读取版本](../lib/bindings/xssh/examples/stream_version.xl)及[暂停后投递通知](../lib/bindings/xssh/examples/stream_hold.xl)。

驱动把 11 种原生通知分发到回调。版本和报文默认暂停，跨线程只投递通知，由所属工作线程接受、拒绝或重试。网络注册、语言句柄和待执行的唤醒任务分别持有引用。测试覆盖[回调中关闭](../lib/bindings/xssh/test/stream_race.xl)、已关闭引擎、无效输入、截断、分配失败和[显式核对主机公钥后开始认证](../lib/bindings/xssh/test/stream_duplex.xl)。均使用本进程回环连接和公开样本。

[验收记录](../dev/release-materials/provenance/xrt-ssh-session-stream-candidate-20261220.json)对应 `build/xrt25/ssh19/v31/` 和 `v31fix/linux/`。首轮函数清单误计服务端接收。原生构建还发现，精简 SDK 中只前置声明了 `struct xtlsclientconfig`。已改用事件接口声明的结构体指针。初次和重复失败的构建材料独立保留。上游回环测试曾在工作线程先触发 Open 时读取尚未赋值的连接指针。仅此测试使用 XRT `9bae69fc` 的修正，工作线程在通知前记录连接，主线程收到通知后核对。扩展库代码及其他输入沿用 `0f39bb93`。

Windows 681 项工具测试通过。源码专项 11 项，安装包专项及绑定检查 12 项，合计 JIT 46 次、独立 AOT 45 次。8 个测试和 3 个范例按 4 种模式各重复 6 次，264/264 通过。60 套上游测试覆盖静态和动态，JIT 和独立 AOT 各 120 次。全部 613 个范例通过编译检查，每包抽取一个程序运行 JIT 和独立 AOT，25/25 通过。Linux x64 专项 23 项，JIT 46 次、独立 AOT 45 次。两平台分别用双端和回调期间关闭测试验证静态、动态共享模块各调用两次并物理卸载。

[手写 C 对照](../lib/bindings/xssh/bench/stream.xl)在 Windows 并行构建期间运行，每项 9 对样本，每次预热计时 1,000 轮。两侧都在工作线程的版本行回调内计时。表中为每轮中位耗时，单位为微秒。

| 操作 | 静态 C | 静态 xlang | 动态 C | 动态 xlang |
| --- | ---: | ---: | ---: | ---: |
| 查询状态 | 0.005 | 0.342 | 0.006 | 0.325 |
| 查询连接 | 0.006 | 0.326 | 0.008 | 0.324 |
| 会话阶段 | 0.019 | 0.352 | 0.023 | 0.357 |
| 读取器状态 | 0.018 | 0.357 | 0.022 | 0.345 |
| 复制版本行 | 0.010 | 1.335 | 0.010 | 1.366 |
| 无待读报文 | 0.007 | 1.340 | 0.009 | 1.437 |

六项均未观察到额外 XRT 分配。未计入连接、回调调度和跨线程投递的开销，尚未达到完整零桥接开销标准，未安装到正式运行目录。

## 2026-12-20 XSSH 接收连接

新增 `xrtSshSessionStreamAttach`，流式会话已覆盖 14/14。累计 535/586，核对 835 条签名映射。`SessionStream.listenOnce` 在连接所属工作线程内同步挂接 SSH 驱动。每个监听器只接收一条连接，之后停止监听。两个范例演示[回环接收](../lib/bindings/xssh/examples/stream_server.xl)和[流式两端互发版本行](../lib/bindings/xssh/examples/stream_pair.xl)。

接管完成后由独立事件注册持有回调。测试覆盖接收前取消、指定端口与地址校验、单次 Open、[接收时关闭句柄](../lib/bindings/xssh/test/stream_accept_race.xl)和[安装受管回调失败](../lib/bindings/xssh/test/stream_attach_oom.xl)。接管失败时，网络层会丢弃事件表，驱动需先在原工作线程完成关闭。跨线程唤醒使用实际接收连接的工作线程。

固定先触发 Open 再返回 Connect 的顺序，原上游测试在 Windows 静态、动态 JIT 和 Linux 静态、动态 JIT 与独立 AOT 均复现同一个断言。XRT `9bae69fc` 修正测试后，Windows 常规和固定顺序分别通过两种链接模式的 JIT 及每种 8 次独立运行，Linux 固定顺序通过两种链接模式的 JIT 和独立 AOT。运行库与 SDK 未因测试修正而换版。

[验收记录](../dev/release-materials/provenance/xrt-ssh-listener-candidate-20261220.json)对应 `build/xrt25/ssh19/v32/`，该路径指向 `%LOCALAPPDATA%/xlang-dev-materials/xrt25/ssh19/v32/`。复核工具从 `build/xrt25/ssh19/listener-evidence/` 读取按原相对路径保存的日志和报告副本，逐项核对原件的 SHA-256。Windows 702 项工具测试通过。源码专项 18 项，安装包专项及绑定检查 19 项，合计 JIT 74 次、独立 AOT 73 次。13 个测试和 5 个范例按 4 种模式各重复 6 次，432/432 通过。60 套上游测试覆盖静态与动态，JIT 和独立 AOT 各 120 次。全部 615 个范例通过编译检查，每包抽取一个程序运行 JIT 和独立 AOT，25/25 通过。Linux x64 专项 37 项，JIT 74 次、独立 AOT 73 次。两平台分别用接收和接收期间关闭测试验证静态、动态共享模块各调用两次并物理卸载。

[手写 C 对照](../lib/bindings/xssh/bench/listener.xl)在 Windows 并行构建期间运行，每项 9 对样本，每次预热计时 1,000 轮。两侧都在接收方工作线程的版本行回调内计时。表中为每轮中位耗时，单位为微秒。

| 操作 | 静态 C | 静态 xlang | 动态 C | 动态 xlang |
| --- | ---: | ---: | ---: | ---: |
| 查询状态 | 0.005 | 0.324 | 0.006 | 0.320 |
| 查询连接 | 0.006 | 0.294 | 0.007 | 0.315 |
| 会话阶段 | 0.020 | 0.345 | 0.023 | 0.343 |
| 读取器状态 | 0.019 | 0.343 | 0.022 | 0.344 |
| 复制版本行 | 0.009 | 1.383 | 0.009 | 1.380 |
| 无待读报文 | 0.008 | 1.341 | 0.008 | 1.356 |

六项均未观察到额外 XRT 分配。未计入连接、回调调度和跨线程投递的开销，尚未达到完整零桥接开销标准，未安装到正式运行目录。

## 2026-12-20 XSSH 事件驱动客户端

新增 20 个原生入口，累计 555/586，核对 856 条映射签名。`Client.connect` 和 `SessionStream` 共用工作线程、事件注册和生命周期管理。15 种原生通知及额外的唤醒通知使用 `ClientEvent`。客户端复制用户名和版本行。主机公钥交由调用方核对，认证输入仅在一次继续调用中使用。范例演示[配置](../lib/bindings/xssh/examples/client_config.xl)、[客户端自动发送版本行](../lib/bindings/xssh/examples/client_banner.xl)和[预留回复容量](../lib/bindings/xssh/examples/client_budget.xl)。

[回环双端测试](../lib/bindings/xssh/test/client_duplex.xl)用独立的服务端会话检查暂停与继续、拒绝报文、拒绝主机公钥、两种合成认证输入和就绪通知。覆盖[握手超时](../lib/bindings/xssh/test/client_timeout.xl)、[排队唤醒期间关闭](../lib/bindings/xssh/test/client_race.xl)、[分配失败后重新预留](../lib/bindings/xssh/test/client_reserve.xl)。此批保留通道和转发操作、接管、拨号、Future 等 31 个入口。上游依赖私有实现的客户端运行测试未计入公开包验收。

[验收记录](../dev/release-materials/provenance/xrt-ssh-managed-client-candidate-20261220.json)对应 `build/xrt25/ssh19/v33/`。Windows 730 项工具测试通过。源码专项 28 项，安装包专项及绑定检查 29 项，合计 JIT 114 次、独立 AOT 113 次。20 个测试和 8 个范例按 4 种模式各重复 6 次，672/672 通过。61 套上游测试覆盖静态与动态，JIT 和独立 AOT 各 122 次。全部 618 个范例通过编译检查，每包抽取一个程序运行 JIT 和独立 AOT，25/25 通过。Linux x64 专项 57 项，JIT 114 次、独立 AOT 113 次。两平台分别用双端和关闭竞态测试验证静态、动态共享模块各调用两次并物理卸载。

[手写 C 对照](../lib/bindings/xssh/bench/client.xl)在 Windows 并行构建期间运行，每项 9 对样本，每次预热后计时 1,000 轮。两侧都在客户端连接回调内计时。表中为每轮中位耗时，单位为微秒。

| 操作 | 静态 C | 静态 xlang | 动态 C | 动态 xlang |
| --- | ---: | ---: | ---: | ---: |
| 查询状态 | 0.006 | 0.318 | 0.006 | 0.319 |
| 工作线程检查 | 0.028 | 0.348 | 0.031 | 0.374 |
| 会话阶段 | 0.020 | 0.353 | 0.022 | 0.351 |
| 通道数 | 0.033 | 0.373 | 0.036 | 0.372 |
| 待回复数量 | 0.011 | 0.341 | 0.013 | 0.349 |
| 重复预留容量 | 0.035 | 0.170 | 0.040 | 0.186 |

动态链接下，状态查询每 1,000 次的分配中位数为 C 0 次、xlang 4 次，工作线程检查两侧各 4 次，其余为零。进程级计数会包含其他线程的分配。对这两个查询分别以 1,000、10,000、100,000 次循环、两种链接、每种 9 对样本复测。原程序 216 个样本中 C 有 28 个、xlang 有 33 个出现非零分配。另用同版程序把计时推迟到对端读完版本行后的工作线程唤醒事件，216 个样本均未记录 XRT 分配或重分配。复验源码和结果保留在 `v33/gated/`。原始差异与连接期间的并发活动有关。稳定后仍有调用耗时差异，未计入建连、认证和调度成本，尚未达到完整零桥接开销标准，未安装到正式运行目录。

## 2026-12-20 XSSH 客户端通道

新增 10 个原生入口和两个构造回调，累计 565/586，核对 867 条映射签名。`ClientEvent` 用当前连接的本地编号查找通道。通知中的令牌、编号和拒绝原因在回调前复制。`ClientWriter` 仅能用于当前同步调用，构造失败时不发布部分内容。范例演示[请求长度与空间不足](../lib/bindings/xssh/examples/client_message.xl)和[使用通道窗口构造打开请求](../lib/bindings/xssh/examples/client_open.xl)。

[通道双端测试](../lib/bindings/xssh/test/client_channels.xl)覆盖构造回调失败回滚、主动打开、收发、窗口补充、EOF 和关闭。[回复与入站测试](../lib/bindings/xssh/test/client_replies.xl)检查全局回复令牌、空间不足时重新构造、接收通道和延后拒绝。全局请求的队列已由会话持有，只有通道请求需要显式选择通道队列。还覆盖[未就绪调用](../lib/bindings/xssh/test/client_guards.xl)和[离线试写边界](../lib/bindings/xssh/test/client_writer.xl)。

[验收记录](../dev/release-materials/provenance/xrt-ssh-client-channels-candidate-20261220.json)对应 `build/xrt25/ssh19/v34/`。Windows 756 项工具测试通过。源码专项 13 项，安装包专项及绑定检查 14 项，合计 JIT 54 次、独立 AOT 53 次。11 个测试和 2 个范例按 4 种模式各重复 6 次，312/312 通过。61 套上游公开包测试覆盖静态与动态，JIT 和独立 AOT 各 122 次。全部 620 个范例通过编译检查，每包抽取一个程序运行 JIT 和独立 AOT，25/25 通过。Linux x64 专项 27 项，JIT 54 次、独立 AOT 53 次。两平台分别用通道和回复测试验证静态、动态共享模块各调用两次并物理卸载。

[客户端测试](../lib/bindings/xssh/bench/client.xl)在对端收到完整版本行后唤醒测量。另加[写入回调测试](../lib/bindings/xssh/bench/client_writer.xl)，两侧使用相同的原生写入操作和擦除长度。Windows 并行构建期间每项取 9 对样本，每次预热后计时 1,000 轮。下表为单次耗时中位数，单位为微秒。

| 操作 | 静态 C | 静态 xlang | 动态 C | 动态 xlang |
| --- | ---: | ---: | ---: | ---: |
| 查询状态 | 0.005 | 0.333 | 0.006 | 0.366 |
| 工作线程检查 | 0.030 | 0.441 | 0.031 | 0.369 |
| 会话阶段 | 0.020 | 0.384 | 0.023 | 0.390 |
| 通道数 | 0.036 | 0.484 | 0.039 | 0.425 |
| 待回复数量 | 0.013 | 0.549 | 0.013 | 0.356 |
| 重复预留容量 | 0.036 | 0.195 | 0.039 | 0.171 |
| 请求恰好写满 | 0.075 | 11.113 | 0.077 | 10.401 |
| 窗口少一个字节 | 0.069 | 11.090 | 0.075 | 11.043 |
| 打开通道 | 0.113 | 8.492 | 0.124 | 8.639 |
| 默认窗口 | 5.771 | 16.036 | 5.588 | 16.825 |

前六项 XRT 分配中位数均为零。后四项的同步构造回调每次在 xlang 一侧记录 4 次分配，手写 C 为 0 次。两种链接均复现，需继续分析。未计入实际网络收发成本，尚未达到完整零桥接开销标准，未安装到正式运行目录。

## 2026-12-20 XSSH 客户端会话请求

新增会话 8 项、终端 2 项和转发消息 4 项，累计 579/586，核对 881 条映射签名。独立范例展示[申请终端和核对令牌](../lib/bindings/xssh/examples/client_terminal.xl)及[读取入站请求地址](../lib/bindings/xssh/examples/client_forward_check.xl)。[会话双端测试](../lib/bindings/xssh/test/client_session.xl)检查未就绪、无效通道、请求成功和失败、无需回复的请求以及令牌匹配。[转发消息测试](../lib/bindings/xssh/test/client_forward.xl)检查请求与取消、拒绝打开、入站确认和字段范围。端口超出 65535 时在进入原生调用前返回参数错误。只在本机解析和回答协议消息，未执行外部命令或向目标地址建立实际转发连接。

[验收记录](../dev/release-materials/provenance/xrt-ssh-client-requests-candidate-20261220.json)对应 `build/xrt25/ssh19/v35/`。Windows 774 项工具测试通过。源码专项 10 项，安装包专项及绑定检查 11 项，合计 JIT 42 次、独立 AOT 41 次。8 个测试和 2 个范例按 4 种模式各重复 6 次，240/240 通过。64 套上游公开包测试覆盖静态与动态，JIT 和独立 AOT 各 128 次。全部 622 个范例通过编译检查，每包抽取一个程序运行 JIT 和独立 AOT，25/25 通过。Linux x64 专项 21 项，JIT 42 次、独立 AOT 41 次。两平台分别用会话和转发消息测试验证静态、动态共享模块各调用两次并物理卸载。

[已连接通道的请求对照](../lib/bindings/xssh/bench/client_session.xl)在工作线程唤醒后运行。双方均执行通道查找与所有权检查，然后提交请求并由另一端在计时结束后逐条读回。Windows 并行构建期间每项取 9 对样本，每次预热后计时 1,000 轮。下表为每次提交的中位耗时，单位为微秒。

| 操作 | 静态 C | 静态 xlang | 动态 C | 动态 xlang |
| --- | ---: | ---: | ---: | ---: |
| 调整终端尺寸 | 39.056 | 114.886 | 123.551 | 116.113 |
| 发送中断请求 | 105.057 | 85.761 | 131.646 | 128.477 |
| 循环内写入字面量 | 110.233 | 108.368 | 114.126 | 115.556 |
| 复用名称和字节参数 | 118.432 | 121.401 | 85.320 | 74.143 |

每千次提交，调整尺寸和发送中断两侧均记录 2,998 次 XRT 分配。通用请求使用字面量时，xlang 记录 4,998 次，手写 C 为 2,998 次。循环外准备并复用请求参数后，两侧均为 2,998 次。分配计数是进程级数据，包含并发活动。网络任务受调度影响明显，尚未达到完整零桥接开销标准，未安装到正式运行目录。

## 2026-12-20 XSSH 异步等待

新增客户端状态、通道状态、通道可读、通道回复和全局回复五项异步等待，累计 584/586，核对 886 条映射签名。[等待关闭](../lib/bindings/xssh/examples/client_wait_close.xl)和[取消等待](../lib/bindings/xssh/examples/client_wait_cancel.xl)演示通过信号量把登记号交给应用线程。登记号限本客户端一次使用，领取后由调用线程持有 Future。登记失败返回 0，回调可显式放弃登记。客户端释放时清理未领取的结果。[故障注入](../lib/bindings/xssh/test/client_wait_oom.xl)覆盖原生登记和扩容失败后的重试。通道及会话测试覆盖可读通知、成功和失败回复。

[并发领取测试](../lib/bindings/xssh/test/client_wait_race.xl)中，最初 Windows 动态链接重复运行有一次等待发布超时。对端接受连接时，客户端工作线程可能尚未执行打开回调。测试现先等待打开通知，再发出唤醒，依次验证放弃优先、领取优先和并发竞争。保留 `build/xrt25/ssh19/v36/` 首轮记录。

[验收记录](../dev/release-materials/provenance/xrt-ssh-client-future-candidate-20261220.json)对应 `build/xrt25/ssh19/v36r/`。Windows 798 项工具测试通过。源码专项 12 项，安装包专项及绑定检查 13 项，合计 JIT 50 次、独立 AOT 49 次。10 个测试和 2 个范例按 4 种模式各重复 6 次，288/288 通过。65 套上游公开包测试覆盖静态与动态，JIT 和独立 AOT 各 130 次。全部 624 个范例通过编译检查，每包抽取一个程序运行 JIT 和独立 AOT，25/25 通过。Linux x64 专项 25 项，JIT 50 次、独立 AOT 49 次。两平台分别用等待和并发领取测试验证静态、动态共享模块各调用两次并物理卸载。

[登记和放弃等待的对照](../lib/bindings/xssh/bench/client_future.xl)在工作线程唤醒后运行。Windows 并行构建期间每项取 9 对样本，每次预热后计时 1,000 轮。下表为每轮中位耗时，单位为微秒。

| 操作 | 静态 C | 静态 xlang | 动态 C | 动态 xlang |
| --- | ---: | ---: | ---: | ---: |
| 就绪 | 8.492 | 9.726 | 8.752 | 9.392 |
| 排空 | 6.499 | 8.314 | 6.858 | 7.479 |
| 关闭 | 8.545 | 9.419 | 9.286 | 9.910 |
| 全局回复 | 8.932 | 9.633 | 8.818 | 10.109 |

四项每轮两侧均记录 4 次 XRT 分配，重分配为 0。测量不包含跨线程领取、并发等待扩容和应用调度。尚未达到完整零桥接开销标准，未安装到正式运行目录。

## 2026-12-20 XSSH 客户端接收连接

[Client.listenOnce](../lib/bindings/xssh/examples/client_listen_once.xl) 只接管第一条入站连接并保持 SSH 客户端角色。累计覆盖 585/586，核对 890 条签名。[双向建连测试](../lib/bindings/xssh/test/client_duplex.xl)沿用同一套客户端回调，验证协议报文暂存、拒绝、主机身份核对和认证。覆盖监听前取消、接管期间关闭、排队唤醒和分配失败。早期工具检查中一项反例仍在匹配旧的关闭调用，现已改为验证实际使用的公共关闭路径。

[验收记录](../dev/release-materials/provenance/xrt-ssh-client-attach-candidate-20261220.json)对应 `build/xrt25/ssh19/v37/`。Windows 809 项工具测试通过。源码专项 12 项，安装包专项及绑定检查 13 项，合计 JIT 50 次、独立 AOT 49 次。11 个测试和 1 个范例按 4 种模式各重复 6 次，288/288 通过。65 套上游公开包测试覆盖静态与动态，JIT 和独立 AOT 各 130 次。全部 625 个范例通过编译检查，每包抽取一个程序运行 JIT 和独立 AOT，25/25 通过。Linux x64 专项 25 项，JIT 50 次、独立 AOT 49 次。两平台分别用接管期间关闭和分配失败测试验证静态、动态共享模块各调用两次并物理卸载。

[客户端性能对照](../lib/bindings/xssh/bench/client.xl)新增接管入站连接后查询客户端状态及工作线程的测试。Windows 并行构建期间每项取 9 对样本，每次预热后计时 1,000 轮。下表为每轮中位耗时，单位为微秒。

| 操作 | 静态 C | 静态 xlang | 动态 C | 动态 xlang |
| --- | ---: | ---: | ---: | ---: |
| 客户端状态 | 0.005 | 0.340 | 0.006 | 0.341 |
| 工作线程 | 0.029 | 0.365 | 0.032 | 0.378 |

两项查询的 XRT 分配和重分配中位数均为 0。未计入接管连接和调度回调的时间。尚未达到完整零桥接开销标准，未安装到正式运行目录。

## 2026-12-20 XSSH 客户端拨号

[按主机名连接](../lib/bindings/xssh/examples/client_dial_local.xl)和[取消拨号](../lib/bindings/xssh/examples/client_dial_cancel.xl)补齐最后一个原生入口。按锁定的 XSSH 声明核对了 586/586 个函数、898 个语言签名和 451 个常量。`Client.dial` 在应用线程等待 TCP 交接，同一引擎工作线程发起的同步等待会被拒绝。解析器只参与建连，握手、主机身份核对和认证随后由客户端回调处理。测试覆盖解析器提前退役、取消边界、非法名称、连接拒绝、迅速断开、交接期间分配失败及双端握手。

快速断开曾导致拨号永远等不到完成通知。在打开回调里同步写失败时，XRT 可能在发布拨号结果之前清理连接。Windows Select、IOCP 和 Linux 均用原生测试复现。XRT 修复将关闭推迟到打开回调返回并发布结果后。隔离源码版本 `e7e1c81d` 与上游本地主线 `b6d49bf6` 包含相同修复，xlang 于 `6953dcd50` 更新基础库快照，扩展库声明仍按原锁定版本。Windows 两种后端各复验 16 次，Linux 复验边界、常规、同步、Future、所有权、压力和分配失败。修复前后结果的本地副本在 `build/xrt25/ssh19/core38-evidence/`。

[验收记录](../dev/release-materials/provenance/xrt-ssh-client-dial-candidate-20261220.json)对应 `build/xrt25/ssh19/v38/`。Windows 829 项工具测试通过。源码专项 14 项，安装包专项及绑定检查 15 项，合计 JIT 58 次、独立 AOT 57 次。12 个测试和 2 个范例按 4 种模式各重复 6 次，336/336 通过。全量源码及安装包回归分别通过 410、411 项，合计 JIT 1,642 次、独立 AOT 1,641 次。66 套上游公开包测试覆盖静态与动态，JIT 和独立 AOT 各 132 次。全部 627 个范例通过编译检查，每包抽取一个程序运行 JIT 和独立 AOT，25/25 通过。Linux x64 专项 29 项，JIT 58 次、独立 AOT 57 次。两平台分别用快速断开、非法参数和取消用例验证静态、动态共享模块各调用两次并物理卸载。

[手写 C 对照](../lib/bindings/xssh/bench/client.xl)在主机名解析、TCP 交接、解析器关闭和读取版本行后开始计时。Windows 并行构建期间每项取 9 对样本，每次预热后计时 1,000 轮。表中为每轮中位耗时，单位为微秒。

| 操作 | 静态 C | 静态 xlang | 动态 C | 动态 xlang |
| --- | ---: | ---: | ---: | ---: |
| 客户端状态 | 0.005 | 0.344 | 0.006 | 0.324 |
| 工作线程 | 0.027 | 0.362 | 0.032 | 0.383 |

两项查询的 XRT 分配和重分配中位数均为 0。查询仍有耗时差距，且未计入拨号和调度回调的时间。尚未达到完整零桥接开销标准，未安装到正式运行目录。

## 2026-12-20 XOAUTH2 独立传输和回调

[复用 HTTP 传输](../lib/bindings/xoauth2/examples/reuse_transport.xl)、[借用网络引擎](../lib/bindings/xoauth2/examples/borrow_engine.xl)、[模拟服务商](../lib/bindings/xoauth2/examples/mock_provider.xl)和[读取模拟微信资料](../lib/bindings/xoauth2/examples/wechat_profile.xl)可离线运行。独立传输支持指定 CA 和保留外部网络引擎的使用权。回调内的请求仅在本次调用期间有效。同一客户端拒绝回调重入，在回调中关闭会延后销毁。已核对 27 个函数的 34 条语言签名，另有 9 组辅助方法和 14 个常量。

[验收记录](../dev/release-materials/provenance/xrt-xoauth2-transport-candidate-20261220.json)对应 `build/xrt25/oauth20/v2/`。Windows 和 Linux x64 各通过 18 个源码用例和 19 个原生包用例，合计 JIT 74 次、独立 AOT 73 次。另以本机回环验证静态和动态登录流程。9 个契约各以静态和动态共享模块调用两次，每平台实际卸载 18 次。Windows 的 631 个范例全部通过编译检查，25 个包各抽取 1 个程序运行 JIT 和独立 AOT，全部通过。未连接真实服务商，未安装到正式运行目录。

[同进程性能对照](../lib/bindings/xoauth2/bench/workload.xl)在 JIT 和独立 AOT 中交换执行顺序，分别验证静态和动态包。下表为两平台各模式每 128 次热调用的 XRT 分配次数。Linux 使用 QEMU，不能将其耗时与原生 Windows 直接比较。

| 操作 | 手写 C | xlang | 差额 |
| --- | ---: | ---: | ---: |
| 配置初始化 | 0 | 0 | 0 |
| 自定义客户端创建与关闭 | 0 | 384 | 384 |
| 复用 GitHub 预设 | 0 | 0 | 0 |
| Microsoft 预设创建与关闭 | 384 | 896 | 512 |
| 查询挂起清理 | 0 | 0 | 0 |
| 自定义回调 GET | 128 | 512 | 384 |

客户端构造、回调请求仍有额外分配。三项分配次数相同的操作仍须比较实际耗时和其他资源成本。

## 2026-12-20 XHTTP 消息和正文

新增 23 个独立范例。可从[解析结构化字典](../lib/bindings/xhttp/examples/structured_dictionary.xl)、[读取下一页链接](../lib/bindings/xhttp/examples/link_next.xl)、[组装 Cookie](../lib/bindings/xhttp/examples/cookie_pairs.xl)、[配置 SSE](../lib/bindings/xhttp/examples/sse_options.xl)和[在背压后重试移交](../lib/bindings/xhttp/examples/stream_transfer.xl)入手。字段和解析器批次保存在 `build/xrt25/http20/v5/`，正文及线路数据移交批次在 `v6/`。

[验收记录](../dev/release-materials/provenance/xrt-xhttp-message-candidate-20261220.json)包含 Windows 两批 37 个源码用例与 54 个原生包用例，共 145 次 JIT 和 199 次独立 AOT。在同一份最终静态包上又用 JIT 运行 37 个新增用例。完整原生包回归单独运行 142 个用例，含 284 次 JIT、424 次独立 AOT，与上述分批用例有重叠。Linux x64 QEMU 两批分别运行 37 个源码用例、37 个原生包用例，共 148 次 JIT 和 148 次独立 AOT。每平台 14 个契约各生成静态与动态共享模块，分别调用两次并物理卸载。Windows 25 包联检通过 654 个范例编译检查，每包抽取一个用例，全部通过 JIT 和独立 AOT。

[静态检查](../tools/check_xhttp_surface.py)从公开 xlang 入口沿外部函数、适配函数、回调表和清理路径追踪到 719 个公开原生函数，原生导出较前次增加 114 个。检查不证明每个分支都已执行，也不能证明所有用户自定义回调均已开放。任意来源回调和自定义流填充仍有限制。

[性能对照](../lib/bindings/xhttp/bench/structured_workload.xl)在同一进程轮换手写 C 和 xlang 的执行顺序。下表列出静态和动态的 JIT、AOT 每 128 次预热调用的 XRT 分配次数，原始耗时范围保存在回执。QEMU 耗时不能直接与本机 Windows 比较。

| 操作 | 手写 C | xlang | 差额 |
| --- | ---: | ---: | ---: |
| Priority | 0 | 0 | 0 |
| 创建字典读取器 | 0 | 384 | 384 |
| 复用字典读取器 | 0 | 0 | 0 |
| 写出字典 | 0 | 0 | 0 |
| 代理别名数组 | 0 | 128 | 128 |

表格使用本批次锁定的编译器。字典资源创建与别名数组仍有额外分配，其他操作仍需核对耗时。未完成零开销验收或正式运行包安装。

## 2026-12-20 小型外部记录数组的临时存储

[实现与测量](../dev/release-materials/provenance/xrt-array-records-candidate-20261220.json)覆盖 XHTTP 在内的 9 个包。单次调用给所有数组组共分配 64 字节局部存储预算。原生记录尺寸与数量均满足限制时使用有类型的局部数组，较大记录继续走带溢出检查的堆分配。更新了 7 个分配失败测试，保留大输入的失败路径，并验证小输入在零分配预算下成功。

Windows 隔离环境重新编译 1,536 个 GCC 优化目标文件，核对编译前后 8,704 份输入。正式数组切片与描述符数组两组验收分别通过 34 和 45 项，包含预期失败的声明、ABI 检查和 C11、C++11、C++17 公开头验证。Windows 与 Linux x64 QEMU 分别跑通 35 项跨包回归。Linux 另通过 6 项 XHTTP 源码、6 项原生包和 6 次共享模块卸载。

复用 XHTTP 的代理别名负载，静态、动态、JIT 和独立 AOT 中，每 128 次热调用的 xlang 额外 XRT 分配均从 128 次降至 0。Windows 以更新后的同一版 XHTTP 再次核验。耗时仍高于手写 C，三个 32 字节记录的切片用例仍每次分配一次。详见[数组投影](foreign-array-projections.md)。优化仅在独立编译器中验证，未改动正式运行目录。

## 2026-12-20 XHTTP-Policy 策略和只读缓存

在原有 94 个原生导出上增加 40 个。新增 5 个教学范例，演示[选择认证策略](../lib/bindings/xhttp-policy/examples/choose_digest_policy.xl)、[准备请求](../lib/bindings/xhttp-policy/examples/prepare_digest_request.xl)、[核对 nonce](../lib/bindings/xhttp-policy/examples/verify_nonce.xl)、[清理过期记录](../lib/bindings/xhttp-policy/examples/expire_guard_entries.xl)和[只读缓存](../lib/bindings/xhttp-policy/examples/read_only_cache.xl)。只读句柄使用原生存储回调，能看到写入端的后续更新，关闭写入句柄不影响已有读者。任意 xlang 存储回调、公共后缀回调和跨包行为仍有待验证。

初次构建的原生 XHTTP 未启用配套 SHA-2 能力，在两平台都出现协商失败。现已对齐源码包和原生包的功能选择，并在构建策略包时核对配套的 XHTTP。两包静态追踪分别覆盖 719 和 134 个函数，含清理和回调路径。

[验收记录](../dev/release-materials/provenance/xrt-xhttp-policy-digest-candidate-20261220.json)对应 `build/xrt25/policy20/`。本次锁定的 Core 为 `e7e1c81d`，与后续 `a0423366` 的复验分开记录。Windows 第一批有 9 个源码和 35 个原生用例，共 113 次 JIT、112 次独立 AOT。加入只读缓存后，第二批有 2 个源码和 37 个原生用例，共 112 次 JIT、111 次独立 AOT，原生用例包含上批回归。Linux x64 QEMU 对 11 个新增程序运行 44 次 JIT 和 44 次独立 AOT。每个平台均有 6 个契约通过静态、动态共享模块的两次调用和物理卸载。Windows 25 包联检通过 659 个范例检查和 25 个程序的 JIT、独立 AOT。

[性能对照](../lib/bindings/xhttp-policy/bench/guard_workload.xl)在同进程交替运行手写 C 和 xlang。最初在 xlang 循环内构造两个字节值，重放键每 128 次调用多 256 次 XRT 分配。双方都预先准备输入后，默认策略、重放统计、重放键、正文摘要和缓存统计五组操作，预热后每 128 次调用的 XRT 分配、释放和重分配计数均为零。计数不含系统堆。两种执行顺序下的耗时中位数范围见回执。未通过全部零开销验收，尚未安装到正式运行包。

## 2026-12-20 XHTTP-Client 资源借用和流调用

新增 4 个教学范例。[观察引擎](../lib/bindings/xhttp-client/examples/inspect_http_engine.xl)和[先查看再取走响应](../lib/bindings/xhttp-client/examples/inspect_before_take.xl)演示回调作用域内的只读借用。[共享解析器](../lib/bindings/xhttp-client/examples/share_resolver.xl)演示在同一线程借出解析器、排空临时客户端和归还资源。[沿用隧道发送请求](../lib/bindings/xhttp-client/examples/request_over_tunnel.xl)从 101 升级留下的 TCP 流发起第二次 HTTP/1 调用。TLS 复用、暂停、继续、取消、回调重入、分配失败和传输归还见[流调用测试](../lib/bindings/xhttp-client/test/stream_call_contract.xl)。入口只接受升级槽中的流。

[验收记录](../dev/release-materials/provenance/xrt-xhttp-client-stream-candidate-20261220.json)对应 `build/xrt25/client20/`，使用 XRT Core `e7e1c81d`。Windows 有 7 个新增源码用例和 32 个原生用例，共 102 次 JIT 和 101 次独立 AOT。Linux x64 QEMU 分三批执行 7 个不同的新增程序，其中借用契约重复一次，共 32 次 JIT 和 32 次独立 AOT。首轮 Linux 共享测试因缺少同目录辅助文件失败，修正测试工具后与解析器用例一同复验。Linux 解析器和流调用的动态共享模块编译超出 360 秒，将模拟器内的工具进程时限调整为 2700 秒后单独重跑，程序内的时限保持不变。两个平台各有 3 个契约通过静态和动态共享模块的两次调用及物理卸载。Windows 25 包联检通过 663 个范例检查和 25 个程序的 JIT、独立 AOT。

另用 Core `a0423366` 从头构建 Windows 工具链，再配套编译 XHTTP、XHTTP-Policy 和 XHTTP-Client。11 个策略和 7 个客户端新增程序在源码、自动、静态及动态链接下共通过 72 次 JIT 和 72 次独立 AOT。三包 19 组成本对照复验的分配计数见回执 `windowsCoreRefresh`，包括小数组、字典、只读缓存和回调复用。

[性能对照](../lib/bindings/xhttp-client/bench/borrow_workload.xl)比较直接调用 C 与 xlang 通过回调读取 Worker 数、引擎统计、响应状态码和字段数的成本。每轮都把函数名转换为回调时，四组在两平台每 128 次调用均多 256 次 XRT 分配。两平台将回调预先绑定后，四组额外 XRT 分配均降至零。读取默认配置也没有额外分配。堆计数不含系统分配，计时仍有差距。尚未通过全部零开销验收或安装至正式运行包。

## 2026-12-20 XWS-Client 握手和 Future

新增 [HTTP 升级校验](../lib/bindings/xws-client/examples/verify_upgrade.xl)、[Future 连接](../lib/bindings/xws-client/examples/connect_with_future.xl)和[同步连接](../lib/bindings/xws-client/examples/connect_synchronously.xl)。握手检查结果只能在本次访问内读取。连接和响应可以分别移交一次，所有保留的结果引用共享移交状态。同步和 Future 构造入口支持 URL 与自定义请求，需要消息事件时使用 `Client.connect`。

[验收记录](../dev/release-materials/provenance/xrt-xws-client-future-candidate-20261220.json)对应 `build/xrt25/ws20/v3/`，使用 XRT Core `a0423366`。Windows 11 个源码用例、12 个原生用例共通过 46 次 JIT 和 45 次独立 AOT。Linux x64 QEMU 验证 3 个新增范例及 2 个契约，共 20 次 JIT 和 20 次独立 AOT。两个平台各有 2 个契约在静态和动态共享模块内调用两次并卸载。Windows 25 包联检检查 666 个范例文件，各包另选一个程序通过 JIT 和独立 AOT。

[性能对照](../lib/bindings/xws-client/bench/future_workload.xl)在引擎停止后比较六组操作。两平台每 128 次获取或保留结果句柄均比手写 C 多 256 次 XRT 分配。仅需要状态时可以使用 `future.info()`。读取 Future 状态、结果快照、Future 快照和默认配置均未观察到额外 XRT 分配。计数不含系统分配，仍待完整性能验收和正式交付。

## 2026-12-20 XWS 引用发送和升级接管

新增 [Ping](../lib/bindings/xws/examples/send_ping.xl)、[暂停和恢复](../lib/bindings/xws/examples/pause_and_resume.xl)、[压缩消息](../lib/bindings/xws/examples/send_compressed.xl)、[不可变字节发送](../lib/bindings/xws/examples/send_immutable.xl)、[组广播](../lib/bindings/xws-group/examples/broadcast_immutable.xl)和[沿用 HTTP 升级连接](../lib/bindings/xws-client/examples/attach_upgraded_stream.xl)。提交失败撤销字节引用，成功后由常驻运行时释放。接管前由调用方验证握手和角色，接管失败可继续使用原升级槽。写入器和传输观察视图仅在各自的回调内有效。

[验收记录](../dev/release-materials/provenance/xrt-xws-transport-candidate-20261220.json)分两轮统计，含跨轮重复用例。Windows 通过 90 次 JIT、89 次独立 AOT 和 20 次共享模块卸载。第一轮 Windows 共享消费者遗漏间接导入的范例文件，修正后 6 个契约均以两种链接方式调用两次并卸载。Linux x64 QEMU 通过 72 次 JIT、72 次独立 AOT 和 18 次共享模块卸载。第一轮 Linux 中有 2 个组广播共享用例未通过，已在第二轮随修正的范例依赖收集器重跑通过。Windows 检查了 672 个范例文件，每个包各选一个程序通过 JIT 和独立 AOT。静态追踪含回调和析构路径，仅反映函数可达性。

[性能对照](../lib/bindings/xws-group/bench/ownership_workload.xl)覆盖静态和动态包、JIT 和独立 AOT、两种运行顺序。两平台每 128 次读取连接状态、压缩选项和组成员数，均未观察到额外 XRT 分配。保留连接、保留组、创建快照以及向空组提交引用或复制广播各多 256 次。该对照隔离了提交成本，仍需测量实际扇出和传输编码。

## 2026-12-20 XHTTP-Server 分段响应和 SSE

[分段响应](../lib/bindings/xhttp-server/examples/send_response_parts.xl) 演示发送多段不可变字节。[SSE 回环](../lib/bindings/xhttp-server/examples/send_server_events.xl) 演示将回复权交给队列、发送心跳和具名事件、读回结果并关停。发送失败会撤销字节引用，移交缓冲区只在成功时清空。连接观察槽可保留状态，无法从槽中给原请求再次回复。

[验收记录](../dev/release-materials/provenance/xrt-xhttp-server-wire-candidate-20261220.json)包含 Windows 110 次 JIT、109 次独立 AOT、4 次共享模块卸载和 Linux x64 QEMU 16 次 JIT、16 次独立 AOT、6 次共享模块卸载。Linux 本轮覆盖响应契约、离线 SSE、流式路由和分段范例。Windows 检查 674 个范例，每个包各选一个程序通过 JIT 和独立 AOT。静态追踪覆盖 85/141 个入口，含 38 个受限和 4 个内部调用。

此前在 Worker 中创建并关闭正文或响应时，JIT 可能打印成功后仍无法退出。这些超时记录保留且不计通过。`023038f7a` 将清理安排到回调返回后，双平台的 O0、O2 回归分别验证了停止前释放 64 个视图和记录 5 个析构错误。

[Windows 性能对照](../lib/bindings/xhttp-server/bench/sse_workload.xl)按静态和动态链接分别测量注释、简短数据、具名事件。每个场景交替运行 8 对独立进程，每次热循环发送 128 条。两端每条都产生 1 次 XRT 分配，xlang 每条耗时的中位数比手写 C 高约 0.46 至 0.80 微秒。

## 2026-12-20 XHTTP-Server 虚拟主机与中间件

[离线选择站点](../lib/bindings/xhttp-server/examples/select_virtual_host.xl) 和 [HTTPS 站点](../lib/bindings/xhttp-server/examples/serve_virtual_host_tls.xl) 展示按 Host 选择路由表和默认回退。新请求可以切换到新路由，已开始执行的中间件继续使用旧路由。`HttpNext.proceed()` 仅在本次同步回调内有效。允许提前回复或继续分发当前请求，`connection.respond` 可提交最终的 `HttpReply`。

[验收记录](../dev/release-materials/provenance/xrt-xhttp-server-mux-candidate-20261220.json)包含 Windows 130 次 JIT、129 次独立 AOT，Linux x64 QEMU 24 次 JIT、24 次独立 AOT。两平台分别通过 6 次共享模块卸载。Linux 同时复验了上批的本机 SSE 范例。Windows 检查了 676 个范例，每个包各选一个程序通过 JIT 和独立 AOT。

直接追踪到 100/141 个原生入口，其中公开映射 55 个、受限 42 个、内部 3 个。注册路由、中间件和六个方法快捷入口共 8 项采用具备释放回调的等价实现，独立核对上游转发定义。剩余 33 项待接入。

[性能对照](../lib/bindings/xhttp-server/bench/mux_workload.xl)覆盖静态和动态链接。两平台均未观察到普通查找和读取统计增加 XRT 分配，带访问函数的查找和保留站点表分别比手写 C 多 2 次分配。SSE 三项对照的 Linux 分配数也与 Windows 一致。QEMU 耗时不用于推算实际服务器性能。

## 2026-12-21 XHTTP-Server 响应压缩和范围响应

[协商压缩](../lib/bindings/xhttp-server/examples/compress_reply.xl)展示如何根据客户端偏好生成新响应。编解码选项支持 gzip、deflate、保持原编码、跳过和没有可接受表示。[范围响应](../lib/bindings/xhttp-server/examples/build_range_reply.xl)展示如何保留匹配长度的正文，并在静态响应视图失效后读取副本。静态追踪覆盖 104/141 个原生入口，另有 8 个等价实现，余 29 个未映射。

[验收记录](../dev/release-materials/provenance/xrt-xhttp-server-compress-candidate-20261221.json)包含 Windows 146 次 JIT、145 次独立 AOT，Linux x64 QEMU 16 次 JIT、16 次独立 AOT。两平台分别通过 4 次共享模块卸载。Windows 检查全部 678 个范例文件，并从 25 个包各选一个程序通过 JIT 和独立 AOT。最早一轮的基准参数类型错误已修正，原始失败结果未计入通过数。

[分配对照](../lib/bindings/xhttp-server/bench/compress_workload.xl)中，对 64 字节的正文执行一次 gzip 编码，手写 C、复用状态缓冲区、同时返回状态和新响应分别需要 7、9、13 次 XRT 分配。Windows 上，双返回方法改用同步回调后，相对复用缓冲区的额外分配从 13 次降至 4 次。跳过和未压缩副本的复用接口仍各比 C 多 2 次。

## 2026-12-21 XHTTP-Server 静态文件和正文所有权

[打开静态文件](../lib/bindings/xhttp-server/examples/open_static_file.xl)使用标准库的 `TaskPool` 和 `FileRoot` 限定打开范围。[正文读取](../lib/bindings/xhttp-server/examples/read_file_body.xl)展示如何读取异步文件正文。可查询文件信息和验证器，按完整文件、单范围或多范围生成正文，也可以交给静态响应。文件只能移交一次，保留的别名共享移交状态。静态追踪覆盖 119/141 个原生入口，另有 8 个等价实现，余 14 个未映射。

[验收记录](../dev/release-materials/provenance/xrt-xhttp-server-files-candidate-20261221.json)包含 Windows 158 次 JIT、157 次独立 AOT，Linux x64 QEMU 12 次 JIT、12 次独立 AOT。两平台分别通过 4 次共享模块卸载。Windows 检查全部 680 个范例文件，并从 25 个包各选一个程序通过 JIT 和独立 AOT。

[分配对照](../lib/bindings/xhttp-server/bench/file_workload.xl)在文件打开后开始计时。读取大小和元数据没有额外 XRT 分配，读取验证器时复制标签多 1 次，保留并释放资源多 2 次。文件读写和操作系统分配不在测量范围内。

## 2026-12-21 XHTTP-Server 异步文件和回环发送

[异步读取正文](../lib/bindings/xhttp-server/examples/read_file_future.xl)展示从文件和指定字节区间创建 Future，在完成后取得独立引用。[回环发送](../lib/bindings/xhttp-server/examples/send_file_over_loopback.xl)使用当前请求的连接提交文件响应。已覆盖文件缺失、范围越界、排队取消、提前取值、关闭 Future 后继续使用结果，以及完整和部分正文的回环传输。静态追踪覆盖 125/141 个原生入口，另有 8 个等价实现，余 8 个未映射。

[验收记录](../dev/release-materials/provenance/xrt-xhttp-server-future-candidate-20261221.json)包含 Windows 174 次 JIT、173 次独立 AOT，Linux x64 QEMU 16 次 JIT、16 次独立 AOT。两平台分别通过 4 次共享模块卸载。Windows 检查全部 682 个范例文件，并从 25 个包各选一个程序通过 JIT 和独立 AOT。

[分配对照](../lib/bindings/xhttp-server/bench/future_workload.xl)使用已完成的正文 Future，读取状态和零超时等待没有额外 XRT 分配，保留并释放正文引用比 C 多 2 次。计时不含任务调度、磁盘读取和首次等待。

## 2026-12-21 退出时重试原生资源清理

XHTTP-Server 静态站点测试曾在回环请求成功后卡在 JIT 模块卸载。任务池的工作线程已退出，最后一次关闭仍等待创建线程重试。另一个[最小用例](../test/cases/cli_retry_close.xl)显示，仅使用原生资源的独立程序也可能在析构完成前返回成功。现在显式卸载时会在创建线程上重试，每轮执行一批，执行清理时不持有 API 锁。需要原生视图的独立程序会生成管理模块生命周期的入口。

[验收记录](../dev/release-materials/provenance/xrt-foreign-view-retirement-20261221.json)区分首次卸载修复和随后补齐独立入口的两次构建。Windows 与 Linux x64 QEMU 均验证最小用例完成第 32 次清理，保留异常退出时的首个错误。Windows 还检查了 80 个静态模块构建和执行步骤，覆盖重入、活动回调、分配失败、可重试快照及只执行一次的析构。运行 `tools/check_foreign_views.py` 时可用 `--retirement-cli` 指定匹配的 xl 程序复验 JIT 和独立入口。隔离构建尚未安装到发布目录。

## 2026-12-21 XHTTP-Server 静态站点

[回环站点](../lib/bindings/xhttp-server/examples/serve_static_site.xl)用临时目录提供默认首页。[自定义首页](../lib/bindings/xhttp-server/examples/open_site_index.xl)演示挂载前缀、按顺序查找索引文件和范围请求。挂载对象持有独立的目录根和任务池，停止后拒绝新提交。已打开的文件、响应正文和关闭任务可以继续使用任务池，释放完毕后才销毁。静态追踪覆盖 129/141 个入口，另有 8 个等价实现，余 4 个未映射。

[验收记录](../dev/release-materials/provenance/xrt-xhttp-server-mount-candidate-20261221.json)包含 Windows 190 次 JIT、189 次独立 AOT，Linux x64 QEMU 16 次 JIT、16 次独立 AOT。两平台分别通过 4 次共享模块卸载。Windows 检查全部 684 个范例文件，并从 25 个包各选一个程序通过 JIT 和独立 AOT。本批使用上节首次补齐退出重试的运行时。调整独立程序入口选择后另行复测了静态站点，结果见[退出重试记录](../dev/release-materials/provenance/xrt-foreign-view-retirement-20261221.json)。

[分配对照](../lib/bindings/xhttp-server/bench/mount_workload.xl)使用已完成的文件打开任务，读取状态和零超时等待没有额外 XRT 分配，保留并释放文件比 C 多 2 次。

## 2026-12-21 XHTTP-Server 协议升级

[TCP 回显](../lib/bindings/xhttp-server/examples/upgrade_echo.xl)和 [TLS 回显](../lib/bindings/xhttp-server/examples/upgrade_echo_tls.xl)演示收到 101 后切换协议。可用 HttpReply、原始字节或已知长度的报文正文提交响应。回调在连接所属的 Worker 上收发，能读取升级前已到达的数据。测试覆盖拒绝升级、重复中止、HTTP 服务停机后继续 TLS 通信及仅一次关闭通知。客户端和服务端使用不同的升级头文件，同一程序导入二者通过 JIT 和独立 AOT。

[验收记录](../dev/release-materials/provenance/xrt-xhttp-server-tunnel-candidate-20261221.json)按 141 个原生函数统计，77 个已映射，53 个有使用限制，3 个仅供内部调用，另有 8 个通过等价路径实现。Windows 覆盖 51 个程序和原生绑定探针，共 206 次 JIT、205 次独立 AOT。Linux x64 QEMU 复验两份契约和两份范例，合计 16 次 JIT、16 次独立 AOT。两平台各通过 4 次共享模块卸载。Windows 检查 686 个范例文件，25 个包各取一个程序通过 JIT 和独立 AOT。

[对照测试](../lib/bindings/xhttp-server/bench/tunnel_workload.xl)在已升级的空闲 TCP 流上读取可用字节数及尝试空读取。预热后两项均无额外 XRT 分配。Windows 静态和动态链接下，空读取耗时中位数比手写 C 每次多约 2.7～2.9 微秒。计时不含升级、事件派发或 TLS 握手。

## 2026-12-21 XMQTT 客户端接管已升级的连接

[本机 WS 和 WSS 范例](../lib/bindings/xmqtt/hosted/examples/attach_after_upgrade.xl)演示标准库握手、检查响应、移交流及预读数据，再等待 MQTT 代理的 CONNACK。原生候选包的 hosted/examples 另有 22 个独立程序和 1 个辅助文件，单独统计。拒绝接管后可重试，接管成功后原流的所有别名失效。[契约](../lib/bindings/xmqtt/test/ws_handoff_contract.xl)同时检查会话、错误配置和回调。接管适配器按需编译，旧程序无需引入该单元。

[回执](../dev/release-materials/provenance/xrt-xmqtt-handoff-candidate-20261221.json)核对 228 个原生函数。227 个可从语言入口追踪，CompleteSessionReset 由上游等价转发到 CompleteSessionCommit。Windows 上 38 个程序及 1 项原生 ABI 检查共通过 77 次 JIT 和 114 次独立 AOT。Linux x64 QEMU 上两份新程序和原有消息转发范例通过 6 次 JIT、12 次独立 AOT。两平台的移交契约均在静态和动态链接下连续调用两次并卸载。

另行检查旧服务端会话事务程序时，Windows 动态模块未通过回收检查。导出函数异常返回时也给出 0，诊断确认进入回收前就有错误。140 次带行号的运行中，23 次在等待关闭时与 Worker 同时读取计数器数组而失败。该批次保留失败记录。后续[会话事务回归](../dev/release-materials/provenance/xrt-xmqtt-transactions-20261221.json)已通过。

[性能对照](../lib/bindings/xmqtt/bench/handoff_workload.xl)仅测两份默认配置的初始化。预热后 128 次调用两侧均无 XRT 分配。Windows JIT 每次比 C 多约 0.44～0.47 微秒，独立 AOT 多约 1.08～1.09 微秒。握手、移交和通知开销仍需另外测量。

## 2026-12-21 XREDIS 工作线程退出

在[授权回调](../lib/bindings/xredis/test/cluster_client_worker.xl)中创建并关闭请求，确认负责推进客户端的线程不能同步等待自身。命令在受理前被拒绝，随后两个引擎正常退出。这项测试现已列入日常验收。早期版本会在打印成功后挂起，因此[独立检查](../tools/check_xredis_cluster_worker.py)还逐项核对退出码、超时、输出与构建输入。

[回执](../dev/release-materials/provenance/xrt-xredis-worker-20261221.json)涵盖 Windows 和 Linux x64 QEMU 各 16 种组合与 2 种共享模块卸载。Windows 另外重复 20 次 JIT 和 120 次独立程序，Linux 另跑 48 次独立程序。Windows 的 117 个源码程序各通过一次 JIT 和独立 AOT。原生包增加绑定检查后为 118 个程序，共通过 353 次 JIT 和 352 次独立 AOT。Linux 另复核工作线程、并发调用和受理规则。

单元素数组已使用内联描述符。原来的故障注入测试仍要求它在投影时申请堆内存，首次重跑在订阅测试失败。现在[普通命令](../lib/bindings/xredis/test/client_allocations.xl)和[订阅命令](../lib/bindings/xredis/test/subscriber_allocations.xl)先用九个参数验证进原生调用前的失败，再从零预算开始验证单参数命令在原生受理阶段的回滚。两端的 JIT 和独立程序均通过这两个用例。

Windows 的托管集群对照使用 9 对进程和每轮 128 次预热调用。同步、异步和查询状态的 XRT 分配中位数与 C 相同，创建客户端每次多约 10 次分配、20 微秒。该结果限于本机对照环境。

## 2026-12-21 XMQTT 会话事务回归

原[事务测试](../lib/bindings/xmqtt/test/server_session_hooks_contract.xl)把 14 个原子计数器放在同一个数组中。获取元素仍会访问数组本身，可能和工作线程的回调冲突。先把两个用于等待的计数器取出后，160 次对照都能完成。现在用两个独立原子计数器等待关闭与遗嘱发布，另外用原子位图验证全部 14 种回调。

[共享模块检查](../tools/check_xmqtt_tcp_client.py)要求导出函数显式返回 1。调用失败时立即打印语言层错误，避免误报为模块回收失败。

[回执](../dev/release-materials/provenance/xrt-xmqtt-transactions-20261221.json)记录 Windows 38 个程序和一次 ABI 拒绝检查，共 77 次 JIT、114 次独立 AOT。会话事务模块再按静态和动态链接各运行 100 个独立进程，全部成功卸载。Linux x64 QEMU 通过两种链接方式的 JIT、10 次独立程序运行和 10 次模块卸载。首次 Linux 检查因宿主和模块的输出缓冲顺序不同失败，复验同时要求退出成功、两行内容及出现次数完全匹配。此次变更限于测试与验收工具。

## 2026-12-21 XRUDP 工作线程退出与卸载

[Windows 检查](../tools/check_xrudp_worker_exit.py)增加 `--retirement` 模式。宿主保留线程句柄，在第一次运行时回收返回成功后，以零超时逐个验证退出信号，再复查回收的幂等性并卸载动态库。诊断副本只观察线程，宿主不会提前等待线程退出。默认模式仍保留逐个等待的对照。

[回执](../dev/release-materials/provenance/xrt-xrudp-retirement-20261221.json)记录两种链接方式各 100 批，每批 100 次调用。静态和动态模式分别有 1 次、18 次回到宿主时线程仍未退出。运行时回收成功后，全部 20,000 个退出信号均已就绪，200 次卸载成功。另用[延迟线程清理测试](../tools/check_shared_worker_retirement.py)验证退出前阻止回收和释放后的重试。早期两次中断未留存足够的退出信息，无法据此确认当时原因。

常规回归继续使用未插桩的原始用例。Windows 完成 119 个源码程序和 120 个原生包程序，共 478 次 JIT 和 477 次独立 AOT。Linux x64 QEMU 完成 5 个源码程序和 6 个原生包程序，共 22 次 JIT 和 21 次独立 AOT。两端各核对 5 个用例的两种共享模块链接方式，共 20 次卸载。

Cipher 的 13 项对照在 Windows 使用 9 对进程，Linux QEMU 使用 3 对。每轮预热调用 128 次。两端静态和动态版本创建及更新每次均比手写 C 多 3 次 XRT 分配，其余 11 项的分配次数中位数相同。虚拟机耗时只作为回归记录。

## 2026-12-21 XHTTP-Server 多地址监听

[两个回环地址](../lib/bindings/xhttp-server/examples/serve_two_addresses.xl)共用一个系统分配的端口，请求处理器按端点编号返回不同内容。`HttpServer`、冻结路由表和虚拟主机都支持 `startMany` 和 `startManyTls`，原来的单地址入口继续可用。配置增加接受队列上限、共享端口和原生端口复用选项。

[测试](../lib/bindings/xhttp-server/test/endpoints_contract.xl)用五个地址覆盖临时数组的堆分配路径，验证第 5 个地址的端口与请求归属，分别跑通直接处理、路由和虚拟主机的 HTTP 与 HTTPS。第二个地址已占用时整次启动失败，解除占用后在同一端口重新绑定两个地址成功。

[回执](../dev/release-materials/provenance/xrt-xhttp-server-endpoints-20261221.json)涵盖 23 项接口和适配器测试。Windows 的 53 个源码程序与 54 个原生包程序共通过 214 次 JIT 和 213 次独立 AOT。Linux x64 QEMU 复验多地址与协议升级的 6 个程序，共 24 次 JIT 和 24 次独立 AOT。两端各验证 6 次共享模块卸载。Linux 的额外性能对照只覆盖升级后读取，不代表监听启动成本。

## 2026-12-21 XHTTP-Server 服务级事件和自定义回退

直接启动服务、路由器和虚拟主机均可传入 `HttpServerEvents`。在请求头回调中选择缓冲或流式处理，路由缺少对应回调时可沿用服务级处理。连接通知和关停通知随服务保活。`stream_upload.xl` 演示逐块读取上传数据，`default_route.xl` 演示首页和未匹配路径的不同响应。

[验收回执](../dev/release-materials/provenance/xrt-xhttp-server-events-20261221.json)记录了 Windows 的 57 个源码用例和 58 个原生包用例，共 230 次 JIT、229 次独立 AOT、4 次共享模块卸载。Linux x64 虚拟机运行两个范例和两项契约，共 16 次 JIT、16 次独立 AOT、4 次卸载。覆盖正文过大、回调异常、作用域过期、启动失败后重用和分配失败回滚。静态追踪分类为完整 77、受限 53、内部 3、等价 8。回调分发开销仍需单独对照。

## 2026-12-21 XHTTP-Server 跨线程恢复上传和连接控制

`resume_upload.xl` 将连接保存在 `HttpConnectionSlot` 中，在处理线程之外检查暂停状态并恢复正文接收。`closeConnection()` 请求正常关闭，`abortConnection()` 中止连接，`close()` 只释放槽引用。服务和控制句柄都可通过 `withLocal` 在回调中查看实际监听地址。

[验收回执](../dev/release-materials/provenance/xrt-xhttp-server-resume-20261221.json)记录了 Windows 的 59 个源码用例和 60 个原生包用例，共 238 次 JIT、237 次独立 AOT、2 次共享模块卸载。Linux x64 虚拟机复验范例、连接控制契约及保留引用对照，完成 8 次 JIT、8 次独立 AOT、2 次卸载。完整映射增至 82 项，受限 48 项。Windows 静态和动态两种链接各做 9 对进程测量，每轮热测 128 次。保留连接的暂停状态查询未增加 XRT 分配，监听地址回调比手写 C 每次多 2 次分配。

## 2026-12-21 XHTTP-Server 地址值和地址回调对照

`listener_address.xl` 展示如何取得动态分配的监听端口。`HttpAddress` 按值保存地址族、端口、作用域和 16 个地址字节。服务、控制句柄、活动连接、保留的连接信息均可读本地地址，后两者也可读对端地址。测试覆盖 IPv4、IPv6、越界下标以及服务关闭后的地址副本。

[验收回执](../dev/release-materials/provenance/xrt-xhttp-server-address-20261221.json)记录了 Windows 的 61 个源码用例和 62 个原生包用例，共 246 次 JIT、245 次独立 AOT、2 次模块卸载。Linux x64 虚拟机复验范例、地址契约和三组保留引用对照，完成 8 次 JIT、8 次独立 AOT、2 次卸载。完整映射 84 项，受限 46 项。Windows 静态和动态链接中，按值读取每次比手写 C 多 0 次 XRT 分配，地址回调多 2 次。按值读取的耗时仍高于手写 C，尚未达到零桥接开销。

## 2026-12-21 XHTTP-Policy 自定义缓存后端

`Cache.custom(handler)` 接收查询、写入、条件插入与替换、按版本删除、按键或 URI 删除、清空、统计和关闭通知。`Cache.custom(storage, handler)` 独立保留底层缓存，可用 `forward()` 转发原子操作。[分区写入范例](../lib/bindings/xhttp-policy/examples/custom_cache.xl) 允许公开页面入库，拒绝私有页面。关闭原句柄后，HTTP 客户端仍可从工作线程读写缓存。

[验收回执](../dev/release-materials/provenance/xrt-xhttp-policy-custom-cache-20261221.json)覆盖记录身份、过期的操作视图、错误应答、分配失败、两个线程替换同一版本及客户端本机回环。Windows 和 Linux x64 虚拟机各运行 5 个专项程序，各计 20 次 JIT、20 次独立 AOT、6 次共享模块卸载。Windows 另跑策略包 40 项回归，共 119 次 JIT 和 118 次独立 AOT。首轮联合抽测发现使用外置 SDK 的头文件路径在精简运行目录失效，切换到编译器内置头文件后重新验证全部 25 包。

用相同的内存存储比较自定义统计回调和手写 C 只读转发，分别检查静态、动态链接和两种先后顺序。Windows 每 128 次热调用两侧都没有新增 XRT 分配。独立 AOT 下 xlang 中位耗时约 3.4～3.7 微秒，仍高于手写 C。并行负载和 Linux 模拟环境下的时间仅用于定位成本。

## 2026-12-21 XJWT 教学范例和独立程序验收

[范例表](../lib/bindings/xjwt/README.md)增加验证后读取头部、重现过期边界、读入定长缓冲区和复用声明模板。验收脚本核对安装目录中的范例与源码是否一致，每个范例都检查、运行 JIT、生成 C、构建独立程序并在单独目录运行。Windows 旧验收脚本直接打包 MinGW BigObj 后 TCC 无法链接。改为沿用正式提供库的归档工具，转换时核对节数量和外部符号。

[回执](../dev/release-materials/provenance/xrt-xjwt-lessons-20261221.json)记录了 Windows 和 Linux x64 虚拟机各 44 次 JIT 和 44 次独立 AOT，另有静动态选择、共享模块和手写 C 对照。Windows 8 组测量中，每 128 次签名多 1 次 XRT 分配，每次解析并关闭一个公钥多 2 次。验证和读取头部未测到额外分配，仍需评估时间差。

## 2026-12-21 XCRON 本地五字段规则迁移

[迁移说明](../lib/bindings/xcron/README.md)中的 `import xcron as crontab` 保留原有调用名称。包级 `isValid`、`matches`、`next` 和 `describe` 按旧包的 Unix 秒、本地时区和数字字段工作。新适配代码复用 XRT 表达式编译和民用日历匹配，保留了旧步长写法、前导星号规则及描述原文。原有 UTC 毫秒和民用日历接口保持不变。

[双平台回执](../dev/release-materials/provenance/xrt-xcron-local-20261221.json)记录了 38 条规则的旧包对照、分配失败和时间边界。Linux 虚拟机用 UTC、纽约和豪勋爵岛检验重复分钟、缺失分钟、半小时转换和历史秒级偏移。Windows 常规套件完成 62 次 JIT、61 次独立 AOT、8 次共享模块卸载。Linux 复用已核对的上游声明清单，重新构建库并运行本地规则专项。Windows 静态、动态包的本地搜索和描述都未测到比同一 C 接口更多的 XRT 分配。现有运行目录的 `crontab` 仍保留。

## 2026-12-21 XREDIS 旧程序迁移

使用 `import xredis as redis` 可以保留旧程序的编码、解码、完整性检查、`command` 和 5 个快捷命令。[混合参数](../lib/bindings/xredis/examples/compat_arguments.xl)、[流水线余量](../lib/bindings/xredis/examples/compat_replies.xl)和[回环 GET](../lib/bindings/xredis/examples/compat_stream.xl)都可单独运行。编码和增量解析分别复用原生命令写入器和 RESP2 事件读取器。流在等待期间只保存偏移量，回复完整后直接交出已构建的值。

[验收回执](../dev/release-materials/provenance/xrt-xredis-compat-20261221.json)记录 Windows 上 83 项测试和 40 个可运行范例的源码、自动、静态及动态四种模式，共 492 次 JIT 和 492 次独立 AOT。另把旧包 6 个测试和 4 节课程分别按原导入与新导入运行，覆盖参数错误、分段读取、500 次连接复用、服务端错误、超时和失同步中止。Linux x64 虚拟机复验新增的 6 个程序。两平台分别完成 6 次共享模块卸载，并用旧包的独立 Python 判据核对 957 个输入、16549 个前缀与 3 项反向检查。原有包和中央课程继续保留。

静态与动态对照中，完整性检查两侧每次都分配 1 次。相比已有参数视图的手写 C，从动态数组生成文本和 Buffer 时，每次分别多 7 次和 16 次 XRT 分配（热调用中位数）。Windows 对照也复验了 `Command.size` 与 `Command.write`，复用字节数组和缓冲区时两侧都未新增分配，但仍有耗时差距。

## 2026-12-21 XMQTT 旧程序迁移

改用 `import xmqtt as mqtt` 后可以继续构造与解析 MQTT 3.1.1 报文。三个独立范例分别演示[二进制发布与应答](../lib/bindings/xmqtt/examples/compat_publish.xl)、[订阅与授权结果](../lib/bindings/xmqtt/examples/compat_subscribe.xl)、[在已有 TCP 连接上握手](../lib/bindings/xmqtt/examples/compat_handshake.xl)。这一组兼容函数处理 QoS 0 和 1，QoS 2 和 MQTT 5 仍用 `Packet`。可选取消参数接收 `CancellationToken`。使用裸指针创建 `TcpStream` 的旧测试无法按原样编译，改用受管回环端点复验握手、分段收发、取消、超时和连接中止。旧包保留。

[验收回执](../dev/release-materials/provenance/xrt-xmqtt-compat-20261221.json)覆盖 Windows 的 18 项源码测试和 18 个范例。另将旧包边界测试仅改导入，与已迁移的三节中央课程分别跑通 JIT 和独立 AOT。双平台专项有 4 项测试和 3 个范例，Windows 验证 21 次 JIT、28 次独立 AOT，Linux x64 虚拟机各 28 次。两平台分别完成 8 次共享模块卸载。Windows 强制将含线程局部存储的静态归档用于 JIT 时，加载器拒绝该组合。自动和动态选择通过，静态归档可用于独立 AOT。Linux 本次也通过了静态 JIT。

手写 C 与 xlang 对照中，读取帧长两侧都未分配。生成发布帧和复制载荷每次分别多 12 次和 10 次 XRT 分配（热调用中位数）。网络往返耗时、旧包退役及正式交付待验收。

## 2026-12-21 XHTTP 流式正文填充

`HttpBodyStream.build` 先预约一个定长分块，有空间时才调用用户函数。`HttpBodyOutput` 只在回调期间有效，支持写入单字节、UTF-8 文本和二进制片段。少写、越界、返回 false、抛出异常或提交前关闭都会取消预约。两个范例展示[填充采样记录](../lib/bindings/xhttp/examples/build_a_binary_record.xl)和[队列满后按原编号继续](../lib/bindings/xhttp/examples/resume_body_fill.xl)。

[验收回执](../dev/release-materials/provenance/xrt-xhttp-body-fill-20261221.json)记录 Windows 源码套件的 70 项测试和 80 个范例，共 150 次 JIT 和 145 次独立 AOT。另选其中 10 个程序在 Windows 和 Linux x64 虚拟机验证源码和原生包，每个平台执行 30 次 JIT、40 次独立 AOT 和 4 次共享模块卸载。JIT 覆盖源码、自动和动态选择，独立 AOT 还覆盖强制静态归档。

同进程对照中，复用回调和固定输入时，写入 5 字节分块和直接复制两侧都分配 1 次，队列满时均不分配。每次重建回调和输入的写法比 C 多 4 次 XRT 分配。即使分配数相同，调用仍有耗时差距。原始测试时间包含其他并行任务的影响。

## 2026-12-21 XHTTP 自定义正文来源

`HttpBody.generate` 支持按实际读取请求生成正文。每个读取器维护独立的偏移量。回调用 `supplyBodyBytes` 提供字节，或用 `supplyBodySlice` 提供一段有效数据。分块持有独立引用，在正文和读取器关闭后仍然有效。参见[生成三个采样标记](../lib/bindings/xhttp/examples/generate_body.xl)和[两个读取器分段读取同一条记录](../lib/bindings/xhttp/examples/replay_body_slices.xl)。来源同步响应，异步等待数据继续使用 `openBodyStream`。

[验收回执](../dev/release-materials/provenance/xrt-xhttp-body-source-20261221.json)覆盖失效引用、重入、提前结束、重复应答、长度错误和内存分配失败。XHTTP 的 6 个程序与客户端的回环 PUT 在 Windows 和 Linux x64 虚拟机分别完成 22 次 JIT、28 次独立 AOT 及 10 次共享模块卸载。客户端在发起请求后立即释放调用方的请求和正文。收到 503 后，可重放的二进制正文重新发送一次，单次正文保留第一次响应。

Windows 还复验了原生包的 152 个程序，含上述 6 个 XHTTP 专项程序。自动和动态选择共 304 次 JIT。独立 AOT 共 454 次，其中宿主绑定检查只用动态包，其余程序均覆盖自动、静态、动态三种选择。

复用读取器时，手写 C 和 xlang 读取并释放下一块均未发生 XRT 分配。创建来源和打开读取器的每次额外分配分别为 4 次和 2 次，时间开销仍需优化。尚未替换旧包或安装到正式运行目录。

## 2026-12-21 XHTTP-Server 可配置的事件流响应

`openEventReply(config)` 同时返回响应和可写的正文流。应用可以先设置响应头，再提交给连接。生产者和响应各自持有引用，关闭其中一个不会提前释放另一个。延迟响应也可以调用 `ReplyJob.events(config)`。参见[配置队列并读取首个事件](../lib/bindings/xhttp-server/examples/configure_event_reply.xl)。

[验收回执](../dev/release-materials/provenance/xrt-xhttp-server-event-reply-20261221.json)覆盖队列写满、创建失败回滚、引用独立释放和延迟响应重试。Windows 和 Linux x64 虚拟机各运行 7 个程序，完成 28 次 JIT、28 次独立 AOT 和 8 次共享模块卸载。发送注释、简单消息和带字段的事件均与手写 C 一样每次分配 1 次。创建响应和生产者时，xlang 分配 14 次，C 分配 7 次。

服务端的 141 个上游入口中，133 个可以从源码追踪到原生调用。另 8 个快捷入口经由带所有权的中间件或路由事件实现。静态检查只证明路径存在，完整行为、桥接开销和正式交付仍需验收。

## 2026-12-21 XHTTP-Server 监听选项

`HttpServer.defaults().Listen` 继承平台默认值，提供监听队列、工作线程分发、地址和端口选项。`Listen.Stream` 控制 TCP 读取模式、读写限制、缓冲区、延迟和保活。[指定处理线程](../lib/bindings/xhttp-server/examples/listener_options.xl)演示由第二个工作线程接受和处理本机请求。地址列表共享同一份监听配置，尚不能单独覆盖某个端点。

[验收回执](../dev/release-materials/provenance/xrt-xhttp-server-listen-20261221.json)覆盖九种无效选项、修正后重新启动，以及五端点直连服务、路由和虚拟主机的 HTTP、HTTPS 回环请求。Windows 和 Linux x64 虚拟机各完成 28 次 JIT、28 次独立 AOT 和 8 次共享模块卸载。初版性能程序多要求了一个参数，修正后已重新运行静态和动态对照。

构造默认值并修改配置时，两种语言均无额外 XRT 分配。Windows 两种链接方式下，预热后 xlang 每次约 1.4 微秒，手写 C 约 0.12 微秒。该测量不含套接字、请求分发和回调。时间成本和正式交付仍待验收。

## 2026-12-21 XLLM 传输等待、共享引擎与信任库

`call.future()` 返回独立的 `CallFuture` 引用。可以查询 `state` 和 `done`，用 `waitFor(ms)` 限时等待，或另传一个 `CancellationToken` 中断本次等待。需要停止模型请求时使用 `call.cancel()`。首次 `call.wait(issue)` 会解析模型结果，此后无法再从调用对象取得新信号。已经取得的引用可以在调用关闭后继续查询。参见[等待本机模拟响应](../lib/bindings/xllm/examples/wait_transport.xl)。

`ClientConfig.openClientOn` 和 `openBuiltinOn` 可以复用已启动的 `NetEngine`。每个客户端、异步调用和绑定会话分别持有引擎引用。配置对象仍可创建带私有引擎的客户端。参见[同一组工作线程服务两个客户端](../lib/bindings/xllm/examples/shared_engine.xl)。

`ClientConfig.openTrustedClient` 和 `openTrustedBuiltin` 接受不可变的 `TrustStoreSnapshot`。复用外部引擎时用 `openTrustedClientOn` 和 `openTrustedBuiltinOn`。显式快照优先于 `caPem`，不修改后续调用的默认设置。参见[加载教学 CA](../lib/bindings/xllm/examples/trust_model.xl)。

### 关闭时的两个问题

Linux 回环测试曾在关闭调用时报告引擎仍有网络对象，另一次在接下来的 TCP 等待中收到上次关闭留下的取消错误。上游 `d429ad28` 隔离了关闭诊断，并在销毁私有引擎前等待占用者退出。之后重复取消又暴露了连接接管前的空档。若连接已成功但回调尚未取走套接字，仅释放拨号 Future 会留下打开的连接。`c9c871d6` 让调用跟踪尚未接管的拨号结果。关闭时先等通知退出，再终止遗留连接。流式测试也改为异步启动返回后才发送响应，避免把同步完成误判为工作线程调度错误。

[本批回执](../dev/release-materials/provenance/xrt-xllm-transport-20261221.json)包含 Windows 和 Linux x64 虚拟机的原生反例与修复验证。最终两端各通过 272 项原生检查。四个源码模式程序在 Windows 各完成 48 次独立运行和 48 次共享模块卸载，在 Linux 各完成 12 次独立运行和 12 次卸载。

重新锁定版本后，核对 XLLM 的 71 个入口和 XLLM-Session 的 97 个入口。17 个程序分别使用源码、自动选择、静态和动态包，每端完成 68 次 JIT、68 次独立 AOT。另有 10 个程序每端合计完成 48 次共享模块卸载，每次都调用两遍。包括借用回滚、会话分支持有客户端、空信任库、域名不匹配与本机 HTTPS。未访问外部模型服务。

### 手写 C 对照

对比静态和动态包，Windows 每项交替运行 6 对进程，Linux 每项 3 对。下表列出 Windows 静态包热调用耗时中位数，单位为微秒。最后一列为两平台、两种链接下每次调用的 XRT 分配次数差。虚拟机和并行构建会影响计时。

| 操作 | C | xlang | 增加的分配 |
| --- | ---: | ---: | ---: |
| 查询调用是否完成 | 0.062 | 0.483 | 0 |
| 查询已保留信号的状态 | 0.057 | 1.100 | 0 |
| 等待已完成的信号 | 0.326 | 0.824 | 0 |
| 取得并释放独立信号 | 0.196 | 9.448 | 2 |
| 使用共享引擎创建并关闭客户端 | 158307.175 | 152746.466 | 4 |
| 同时指定信任库快照 | 126745.800 | 120903.569 | 4 |
| 共享引擎拒绝空地址 | 0.759 | 11.475 | 3 |
| 同时指定快照并拒绝空地址 | 0.759 | 13.247 | 3 |

独立信号和创建客户端仍有额外开销。快照类型依赖配套 SDK，跨版本兼容性、外部服务和正式交付仍待验证。

## 2026-12-21 XACME 回调与本地存储

[七个离线范例](../lib/bindings/xacme/examples/README.md)覆盖服务商枚举、配置、内存回调、传播结果检查、证书来源、成对更新证书材料和按目录保存账户。存储练习只写入各自的临时目录，使用普通演示文字，最后清理目录。第八课读取已有账户，需要预先准备测试存储。

[回归记录](../dev/release-materials/provenance/xrt-xacme-offline-20261221.json)覆盖七个离线范例和三个测试。包括回调抛出异常和返回 false 后重试、通配符域名往返、枚举容量不足与旧版本保留。检查器从包内运行范例，从仓库读取测试，再按编译输入核对实际使用的包。Windows 和 Linux x64 虚拟机分别完成 20 次 JIT、20 次独立 AOT 和 8 次共享模块卸载。

服务商数量与标识两项对照分别在 Windows 运行 6 对进程，Linux 运行 3 对。每个进程先测一次，再测 1000 次。查询数量没有额外分配，读取标识仍比手写 C 多一次 XRT 分配。两端均使用宿主内置的 XACME，未验证单独的原生静态库和动态库，也未访问外部 DNS 或证书服务。

## 2026-12-21 公共 SDK 的 HTTP 用例迁移

[可移植包清单](../dev/extlibs/portable.lock.json)把 HTTP 用例直接指向 `xhttp`，移除 8 个旧的点号子包。HTTP、策略、客户端、WebSocket、WebSocket 客户端与组管理 6 个包的源码摘要已刷新，版本和依赖关系均未变。[升级记录](../dev/release-materials/provenance/xrt-xhttp-portable-20261221.json)从旧清单的 SDK 副本开始，重复组装两次，校验完整目录和移动端组件的摘要。

[HTTP 用例](../test/eco/http.xl)检查 Cookie、gzip、两个同名表单字段、流背压及异步可读通知。连同网络回环、下载和传输，4 个程序均在 Windows TCC、Windows Clang 和 Linux x64 虚拟机运行通过。Android arm64 仅核对链接及依赖图。实际运行目录与旧版原生 ABI 测试仍保留，不计作正式退役。

## 2026-12-21 公共 SDK 的 MQTT 和 Redis 用例迁移

[报文测试](../test/eco/wire.xl)改为导入 `xmqtt`，检查主题、报文编号，以及清空原帧后仍能读取含零字节的负载。[服务测试](../test/eco/services.xl)改为导入 `xredis`，覆盖不完整回复、带零字节的数据和下一条整数回复。

[升级记录](../dev/release-materials/provenance/xrt-xmqtt-xredis-portable-20261221.json)核对隔离副本中的公共包清单，原有 `mqtt` 和 `redis` 分别由 `xmqtt` 和 `xredis` 替换。其余 77 个包与移动端组件保持一致。Windows TCC、Windows Clang 和 Linux x64 虚拟机均运行通过，Android arm64 已核对链接及依赖图。未更改本地已安装的运行包。

## 2026-12-21 公共 SDK 覆盖全部 25 个 XRT 扩展包

[本次升级](../dev/release-materials/provenance/xrt-all-portable-20261221.json)在隔离副本中新增 17 个包，原有 79 个包及移动端组件保持不变。连续两次升级后目录摘要一致。公共清单现有 91 个公开包和 5 个内部依赖。[包管理测试](../tools/test_eco.py)逐名核对 25 个上游产品，排除宿主专用的 `xruntime`。

第一次为三个 Clang 目标构建身份认证用例时，`xl6_xacme.c` 找不到直接包含的 `xacme_impl.c`。[SDK 组装工具](../tools/stage_clang_headers.py)现在按编译器源码中的相对路径放置常驻实现、上游头文件和 XRT 头文件。只更新公共包无法补齐旧 SDK 的上述文件。开发树构建会执行该步骤，也可用 `python tools/stage_clang_headers.py <SDK>/include --check` 检查配套文件。

新增[身份认证](../test/eco/identity.xl)、[邮件](../test/eco/mail.xl)、[日程和 RPC](../test/eco/dispatch.xl)、[服务端](../test/eco/servers.xl)、[传输](../test/eco/transport.xl)和[会话与智能体](../test/eco/agents.xl)六组离线程序。连同 HTTP、回环网络、下载、文件传输、报文和服务共 12 组，Windows TCC、Windows Clang 和 Linux x64 虚拟机均运行通过。三种目标的 36 份 Clang 构建计划逐项核对包路径、版本、ABI 和依赖。Android arm64 验证了 Activity 共享库链接及格式，尚未上设备。

同版编译器在 Windows 隔离安装 25 个源码包，717 个范例文件通过 `xl check`，每包另选一例通过 JIT 和独立 AOT 运行。此处只验证列明的行为，未替换用户运行目录、退役全部旧包或完成逐接口性能验收。

## 2026-12-21 公共包跨平台组装复现

在同一提交 `13a25ae06` 上分别检出 LF 和 CRLF 版本，比较了 29 个仓库绑定的 3,074 个文件。两份源码除了换行没有差异。原锁文件在 LF 版本上有 25 个包不匹配，在 CRLF 版本上有 27 个包不匹配。

[组装验证](../dev/release-materials/provenance/xrt-portable-lines-20261221.json)确认修复后两份检出和工作区产生相同的 96 包公共目录。连续升级保留了移动端组件。新锁文件只刷新 25 个 XRT 产品的目录摘要。安装与升级仍检查落盘文件的实际内容。14 项回归测试包括拒绝覆盖已改动的安装目录。

用这份公共目录重新构建的 12 组用例通过 Windows TCC、Windows Clang、Linux x64 虚拟机运行及 Android arm64 链接检查。

## 2026-12-21 XHTTP 文本正文与临时字符串

[组装请求](../lib/bindings/xhttp/examples/text_body.xl)演示 `HttpBodyBuilder.appendText`、`prependText` 和 `takeBody`。单段文本可用 `HttpBody.fromText`。对应旧版正文写入的[临时字符串测试](../lib/bindings/xhttp/test/body_text_owned.xl)确认返回时已释放临时 C 输入，正文仍可独立读取。[内存回归](../lib/bindings/xhttp/test/body_text_contract.xl)检查 UTF-8、内嵌零字节、请求替换、构建与扩容失败、恢复写入。

[专项记录](../dev/release-materials/provenance/xrt-xhttp-body-text-20261221.json)在 Windows 和 Linux x64 虚拟机各验证 12 次 JIT、16 次独立 AOT 和 4 次共享模块物理卸载，涵盖源码、静态与动态提供方。公共锁文件仅更新 `xhttp`。[手写 C 对照](../lib/bindings/xhttp/bench/body_text_reference.c)中，预留容量以后清空、追加、前插和读长度，两侧每轮均为 0 次分配。创建独立正文、读长度并关闭时，C 为 1 次，xlang 为 3 次。两组操作都仍有耗时差异。旧运行目录与历史 ABI 测试保留。

## 2026-12-21 XHTTP 请求直接写入文本

[请求正文范例](../lib/bindings/xhttp/examples/request_text.xl)用 `request.setBody(text)` 设置 UTF-8 纯文本。第二个参数可指定类型，传空字符串时保留原有类型。`request.setBody("")` 写入空正文，`request.setBody()` 清除正文。传入已有的 `HttpBody` 仍保留引用。[回归测试](../lib/bindings/xhttp/test/request_text_contract.xl)验证内嵌零字节、非法头字段与分配失败后原正文和类型不变。[临时输入测试](../lib/bindings/xhttp/test/request_text_owned.xl)覆盖正文和类型的释放、替换以及请求关闭后继续读取旧正文。

[验收记录](../dev/release-materials/provenance/xrt-xhttp-request-text-20261221.json)覆盖 Windows 和 Linux x64 虚拟机各 15 次 JIT、20 次独立 AOT、6 次共享模块物理卸载。Windows 还按更新后的公共包锁核验 25 个包，719 个范例文件全部通过 `xl check`，每包运行一个 JIT 与独立 AOT 范例。候选共含 1,061 个测试、186 个性能测试、183 个语言源码文件，均按目录下的 `.xl` 文件计数。

[手写 C 对照](../lib/bindings/xhttp/bench/request_text_reference.c)在同一请求上多次替换三个字节。默认类型改为独立重载后，Windows 每轮少一次字符串分配。两个平台的静态、动态模式下，默认类型与复用空类型变量两种写法都与 C 的分配次数相同。循环里直接传空字符串仍多一次分配，单独创建正文再设置并关闭则多两次。耗时仍有差异，模拟器计时仅供诊断。本批继续保留旧包和默认运行目录。

## 2026-12-21 XHTTP 输出归属与 XREDIS 回环迁移

[迁移检查](../tools/check_xrt_migration.py)使用源码包。执行 `python tools/check_xrt_migration.py --xl <编译器路径> --out <新目录>` 默认读取编译器旁的 `extlibs`，可用 `--packages` 指定候选包目录。脚本检查编译输入中的实际路径与文件摘要，在临时副本中把旧 Redis 回环测试的导入换成 `import xredis as redis`，保留原来的分片、零字节、协议错误、连接复用与超时断言。HTTP 另有两组临时文本释放检查。原有 ABI 用例保留。

[输出检查](../test/xrt/http_output.xl)覆盖头字段、Cookie、Set-Cookie、媒体类型、查询参数和表单。生成的 C 中逐处检查 13 次返回缓冲区、长度和错误状态的传递，其中包含两处测量调用。[测试辅助头](../test/xrt/http_output_peer.h)在构建头字段和查询参数时记录返回地址与长度，关闭原对象后与 xlang 的字节串、字符串比对。仅这两处直接验证了地址一致。原生中间对象和调用开销仍需分别衡量。

[验收记录](../dev/release-materials/provenance/xrt-owned-migration-20261221.json)包含 7 项检查器测试。Windows 上分别使用指定目录和编译器旁的安装目录，共 8 次 JIT、8 次独立 AOT。Linux x64 虚拟机使用安装目录，4 次 JIT、4 次独立 AOT。

## 2026-12-21 邮件四包学习课程

[邮件八课](../examples/learn/extlibs/xmail/README.md)保留原路径、练习与预期输出。`xmail` 的五课用 `Message` 和 `Tree` 验证地址、组装邮件、解码正文、读回二进制附件和限制原文长度。其余三课在本机回环上使用 `xsmtp`、`xpop3`、`ximap`，分别检查多写一个点、区分空行与结束标记、分两次读完六字节 literal。课程清单记录实际导入的包，协议包依赖同一份 `xmail`。

[课程验收](../dev/release-materials/provenance/xrt-learn-mail-20261221.json)使用隔离的八课清单，逐条对照仓库课程、同目录辅助文件、原有输出和包摘要。Windows 与 Linux x64 虚拟机均通过 8 次检查、8 次 JIT 和 8 次独立 AOT。运行时使用配套候选包，未连接外部邮件服务。

## 2026-12-21 定时任务、Redis、MQTT、XACME 和 XSSH 课程

[学习目录](../examples/learn/extlibs/README.md)中的 17 节课保留原路径与输出。3 节定时课导入 `xcron as crontab`，4 节 Redis 课导入 `xredis as redis`。3 节 MQTT 课的清单改为实际使用的 `xmqtt`。3 节 XACME 课验证本地记录和内存回调，4 节 XSSH 课使用新的字节范围和游标接口，[字符串读写](../examples/learn/extlibs/xssh/01_write_and_read_a_length_prefixed_string.xl)单独提取正文后再解码。

[双平台记录](../dev/release-materials/provenance/xrt-learn-utilities-20261221.json)核对每课的导入、包清单、索引链接、原预期输出与源码摘要。Windows 和 Linux x64 虚拟机各通过 17 次检查、17 次 JIT 和 17 次独立 AOT。只运行选定的课程。全目录检查另外报告 XUI 绘制课程第 16 至 18 课的文件名与总清单不一致，本批保留这些文件。

## 2026-12-21 HTTP 学习目录

[HTTP 路线](../examples/learn/extlibs/xhttp/README.md)的 21 节课统一使用 `xhttp`。17 节课完成迁移，保留原路径与输出。URL、字段、媒体类型、正文、编码和流式生产端使用独立的释放操作。[异步读取](../examples/learn/extlibs/xhttp-body-async/01_await_body_chunks.xl)在同一工作任务内创建、读取和关闭正文，只通过通道传递独立字节串，避免将原生游标转移到其他线程。[流式课程](../examples/learn/extlibs/xhttp-body-stream/01_drain_full_stream.xl)在消费和释放分块后重试未入队的写入。

[课程记录](../dev/release-materials/provenance/xrt-learn-http-20261221.json)同时复核四节既有表单和 multipart 课。Windows 与 Linux x64 虚拟机各通过 21 次检查、21 次 JIT 和 21 次独立 AOT。此处只统计选定的课程，使用配套候选运行包。

## 2026-12-21 复跑 15 个章节的 46 节 XRT 课

[学习检查工具](../tools/check_learning_examples.py)的 `--chapter` 参数按完整的“路线/章节”名称选择课程，保留同目录辅助文件、跨章节索引、编译结果和原输出的核对。默认仍检查整个目录。`--install` 会复制全部课程，所以即使指定章节也会先检查整个目录。

将下面的 SDK 路径换成含有配套编译器和源码包的目录。从仓库根目录执行即可复跑同一组课程。

```powershell
$chapters = @(
    "extlibs/crontab", "extlibs/mqtt", "extlibs/redis", "extlibs/xacme",
    "extlibs/xhttp", "extlibs/xhttp-body", "extlibs/xhttp-body-async",
    "extlibs/xhttp-body-codec", "extlibs/xhttp-body-decode", "extlibs/xhttp-body-stream",
    "extlibs/xhttp-form-data", "extlibs/xhttp-multipart", "extlibs/xhttp-protocol",
    "extlibs/xmail", "extlibs/xssh"
)
python tools/check_learning_examples.py --runtime ./sdk/win_x64 --aot --chapter @chapters
```

[统一复验](../dev/release-materials/provenance/xrt-learn-chapters-20261221.json)使用包含其他章节的完整学习目录。Windows 和 Linux x64 虚拟机各通过 8 项工具测试，以及 46 次源码检查、46 次 JIT、46 次独立 AOT。这组课程使用 10 个包，独立于 25 个包内的范例目录。

## 2026-12-21 发布检查与 IDE 索引

[发布检查器](../tools/check_release_extlibs.ps1)同时识别旧版和新版公开、私有源码包。分类目录和包内教学范例都能提供导入证据，含连字符的包名支持带引号的导入形式。私有包仍须使用下划线前缀。测试夹具可包含盘符样本，发布范例和普通源码仍检查绝对路径。Windows 下用 `python tools/test_check_release_extlibs.py` 复跑 4 项工具测试。

[隔离验收](../dev/release-materials/provenance/xrt-release-catalog-20261221.json)使用配套编译器和 31 个包，包括 25 个 XRT 包与 6 个旧格式包。检查通过 734 个包内范例文件和 8 个分类范例，其中 719 个包内文件属于 XRT。IDE 实际导出的 14,467 条 XRT 记录有唯一 ID，198 个源码或清单文件都存在，记录的行号均在文件范围内。方法重载分别保留。此处统计目录和静态检查结果，未启动 IDE 界面。

同一快照用 IDE 生成的 25 条导入语句做组合编译，发现 XHTTP 与 XREDIS 对 `xrtFutureDestroy` 的类型声明冲突。现有运行目录另有 15 条诊断，涉及路径样本、图形库依赖和 IDE 前端快照。该目录未被覆盖，不能据此认定安装验收通过。

## 2026-12-21 在同一程序里导入全部 25 个包

[组合回归程序](../test/cases/xlir_extlib_xrt25_imports.xl)沿用 IDE 导出的 25 条导入语句。在装有相应源码包的 SDK 下执行 `xl run test/cases/xlir_extlib_xrt25_imports.xl`。程序会读取不同模块的网络配置，检查 MQTT 帧、RUDP 本机地址、HTTP 正文和资源关闭，成功时输出 `xrt import check`。

XHTTP 的就绪通知使用独立的释放函数名，C 预处理后仍直接调用 `xrtFutureDestroy`。XMAIL、XREDIS、XHTTP-Server 和原生版 XMQTT 对共享的 XRT 配置或地址使用各自的 C 类型别名。这样同一个 XLIR 类型池能区分不同模块的记录，底层沿用原布局，公开 xlang 类型和调用方法保持不变。编译器的类型检查未改动。

[组合验收](../dev/release-materials/provenance/xrt-combined-imports-20261221.json)在 Windows 与 Linux x64 虚拟机上分别通过源码检查、JIT 与独立 AOT。Windows 又用带原生客户端的 XMQTT 运行一轮，读取了客户端流配置。HTTP、HTTP Server、MQTT、邮件和 Redis 的静态检查通过，另有 258 项检查工具测试通过。此项验证覆盖包共存和选定调用，逐接口行为与开销仍按各包记录判定。

## 2026-12-21 CookieJar 公共后缀回调

XRT 本地提交 `e6823b6d` 新增 `xrtCookieJarCreateOwned`，原有创建入口和配置结构保持兼容。新入口只在成功创建时接管回调上下文，最后一个引用释放时在锁外调用一次清理函数。已重新锁定 25 个产品并逐字节核对 50 个生成头。本次仅 XHTTP-Policy 的上游头有变化，公开函数从 134 增至 135。声明清单的摘要还包含仓库版本号。

[教学范例](../lib/bindings/xhttp-policy/examples/public_suffix.xl)演示 `CookieJar.open(config, isPublicSuffix)`。闭包跟随 Jar，包括通过客户端取得的引用。回调抛出异常时会拒绝设置该域的 Cookie。域名视图只在回调期间有效。应用负责提供公共后缀规则，教学用的保留域名仅用于离线测试。

[验收记录](../dev/release-materials/provenance/xrt-cookie-jar-owned-20261221.json)包含原生分配失败、工作线程释放最后一个引用、旧入口继续借用、回调过期和关闭客户端后继续使用 Jar 的结果。Windows 和 Linux x64 各通过 5 组原生测试、12 次 JIT、12 次独立 AOT，以及 4 次共享模块卸载。Windows 还复跑了完整的 42 个策略库用例，共 125 次 JIT、124 次独立 AOT，与专项有重叠。桥接开销另行对照。

## 2026-12-21 公共后缀回调中的域名比较

`xhttp-policy/examples/public_suffix.xl` 演示在回调内用 `CookieDomain.equals(string)` 比较完整域名。比较按字节区分大小写，直接读取当前视图，不需要先分配字符串。测试包含前缀、内嵌零字节、空值和失效视图。Windows 和 Linux x64 客体各通过 8 次 JIT、8 次独立 AOT、4 次共享调用和 2 次卸载。

`tools/check_xhttp_policy_guard_bench.py` 在静态和动态链接、JIT 和 AOT、两种执行顺序下对照 9 个工作负载，每个平台各 1,152 个计时样本和 144 个堆样本。每次拒绝域名时，直接比较捕获的字符串与手写 C 均分配 1 次，先取 `text()` 再比较则为 3 次。创建并释放带回调的 CookieJar 仍为 6 次，对照 C 为 1 次。Windows 上直接比较路径的耗时中位数仍为 C 的 2.24 至 3.51 倍，创建路径为 11.97 至 14.59 倍。这些数字来自并发负载下的观测，虚拟机只核查行为和分配，仍需优化回调保活与分派。原始记录索引见 [域名比较验收](../dev/release-materials/provenance/xrt-cookie-domain-20261221.json)。

## 2026-12-21 旧版运行包中的 7 个 xlang 范例

可用 `python tools/stage_xrt_examples.py --runtime release/win_x64 --out build/xrt-examples/examples/extlibs` 将 7 个脚本输出到新目录。输入支持平铺和分类两种布局。Redis、MQTT 和定时任务的 5 个脚本用导入别名保留原调用。邮件和 SSH 分别改用 `xmail/examples/roundtrip_text.xl` 和 `xssh/examples/service_packet.xl`，遇到本地修改过的旧脚本会停止并提示核对。工具不会改动运行包或合并到已有目录。

Windows 和 Linux x64 虚拟机各通过 5 项迁移测试、7 次编译检查、7 次 JIT 和 7 次独立 AOT。逐项比对旧版 Windows 的输出，定时任务统一为东八区。Redis 联机脚本通过本机临时端口逐字节核对 9 条 RESP 请求，真实服务验收仍待执行。此处尚未迁移旧 C 范例和批处理入口，也未安装到用户运行包。详见[迁移记录](../dev/release-materials/provenance/xrt-release-examples-20261221.json)。

## 2026-12-21 重新组装全部 25 个源码包

上游基线为 `e6823b6d`。XACME 的快照和 API 映射、XMQTT 的检查点头文件记录已经对齐同一提交。重新核对头文件后确认这两包的上游内容没有变化。

在 Windows 从空目录运行 `tools/check_xrt_examples.py` 后，再用 `tools/check_xrt_sample_runs.py` 运行每包一个指定范例。第一次 722 个文件都能通过编译检查，但有 4 个包在 JIT 编译 CookieJar 回调时找不到 `xl_foreign_error.h`。验收工具现从同一编译器目录复制并记录 XRT、网络及异常接口的 3 个公共头文件。修复后 722/722 个范例目录下的 `.xl` 文件通过检查，25/25 个包各有一个范例通过 JIT 和独立 AOT，对照预期输出并核验实际使用的包清单。文件数包括配套辅助代码。详见[逐包清单和原始记录索引](../dev/release-materials/provenance/xrt-sdk-examples-20261221.json)。

## 2026-12-21 恢复 HTTP 应用范例

[6 个独立程序](../examples/http_apps/README.md)沿用旧版 `http_apps` 中的文件名。离线范例演示 URL 端口、查询参数和批量生成链接。回环范例演示客户端流式接收、路径和表单路由、运行中切换站点及移除后的默认分发。原版脚本中较长的上传、取消和升级流程另有包内独立练习，旧 C 对照仍待整理。

`python tools/check_xrt_http_apps.py --xl <配套编译器> --out <新目录>` 在 Windows 和 Linux x64 虚拟机上各通过 6 次编译检查、6 次 JIT 和 6 次独立 AOT，核对实际使用的 SDK 包清单和独立程序的动态库导入。测试只使用本机临时端口，详见[应用验收记录](../dev/release-materials/provenance/xrt-http-apps-20261221.json)。

## 2026-12-21 组装可复验的 XRT 源码包和教学目录

在仓库根目录运行下列命令，输出目录须为新目录。若没有旧版 SDK，省略 `--legacy-sdk release/win_x64`，只跳过 7 个旧脚本的迁移。

```powershell
python tools/stage_xrt_distribution.py --xrt D:/git/xrt --out build/xrt-kit --legacy-sdk release/win_x64
```

`runtime/extlibs` 包含 25 个扩展和 722 个包内范例文件。`runtime/examples/README.md` 汇总 46 节课、6 个 HTTP 应用及可选的迁移脚本。这个独立练习目录需要配套编译器，内含的课程索引仅收录 XRT 课程，请勿覆盖完整版 SDK 的教学目录。哈希报告位于输出根目录的 `report.json`。

组装前核对上游 Git 快照和便携包锁，保留依赖方原始文件。Windows 工作区和 LF 源码副本组装出的整个树逐字节一致。25 个包的哈希与前次 722 个文件检查一致。Windows 上再从组装结果运行 46 节课、6 个 HTTP 应用和 7 个迁移脚本，59 项全部通过编译检查、JIT 和独立 AOT。Redis 联机脚本使用本地 RESP 测试端。详见[源码包和试用目录记录](../dev/release-materials/provenance/xrt-source-kit-20261221.json)。

## 2026-12-21 修复仅导入 XHTTP-Client 时的 HTTPS 启动失败

迁移旧版客户端时复现独立程序报错 `HTTPS transport could not start`。客户端清单声明了 TLS 拨号和证书验证，遗漏记录层、密钥派生和交换所需的 7 个现有 XRT 模块。原来的回环验收在同一程序内创建 TLS 服务端，引入了这些依赖。现在 `xhttp-client` 自己声明全部依赖，同步更新便携包锁。

新增 [client_only_https.xl](../lib/bindings/xhttp-client/test/client_only_https.xl) 只导入客户端。独立构建记录仅有 XHTTP、XHTTP-Policy 和 XHTTP-Client 三个扩展包。旧清单在 Windows 上等待接入超时。修复后 Windows 和 Linux x64 QEMU 均通过检查和 JIT，独立运行分别通过 12 次和 1 次。测试观察回环端收到首个 TLS 握手记录字节，随后检查取消、排空与引擎退出。完整 HTTPS 收发另行验证。详见[单独导入记录](../dev/release-materials/provenance/xrt-https-runtime-20261221.json)。

## 2026-12-21 独立 SDK 的 25 个扩展范例指南

使用前面的 `stage_xrt_distribution.py` 组装命令，打开 `runtime/examples/README.md`。每个包的指南包含一个可以直接运行的起步范例、预期输出、直接依赖和分步练习。范例列表也标出了相对导入的文件，包含跨包复用的回环辅助代码。8 个只供其他范例导入的文件单列。部分 xlang 脚本直接执行顶层语句，没有 `main` 也能运行。

在 HTTPS 修复后的源码包上，Windows 重新通过 722 个文件检查、25 个起步范例的 JIT 和独立 AOT。再从试用目录按指南中的相对路径运行 25 个起步范例，输出与说明逐项一致。另有 46 节课、6 个 HTTP 应用和 7 个迁移脚本通过编译检查、JIT 和独立 AOT。Redis 联机脚本仍用本机 RESP 测试端。

[验收记录](../dev/release-materials/provenance/xrt-example-guides-20261221.json)保存了两个源码目录组装结果的对比与运行输入。练习目录中的 1,046 个本地链接均能解析，覆盖 722 个包内范例文件。原包的 README 保留开发仓库引用，独立使用时请从练习目录进入。XMQTT 源码版只包含报文、会话和日志等功能，联网范例属于原生版。

## 2026-12-21 把旧版 Volc 三包迁到 XHTTP-Client

以下命令从已有 SDK 读取 `volc.core`、`volc.phone` 和 `volc.sts`，并在新目录中一同放入 XHTTP、XHTTP-Policy 和 XHTTP-Client。输出目录必须不存在。原包里的开发测试仍保留在原 SDK 中。

```powershell
python tools/stage_xrt_volc.py --legacy-sdk release/win_x64 --out build/volc-trial/extlibs
```

同步请求返回后，网络线程可能仍在释放连接。旧代码立即停止引擎，在本机测试中报告引擎仍有活跃对象。现在等待最后的网络对象退出，随后完成引擎销毁。迁移工具同时核对包版本和 ABI，遇到自行修改过的 HTTP 引用或清理代码会停止。

将匹配的编译器、动态库和 SDK 头文件放在新 `extlibs` 旁，用 `python tools/check_xrt_volc_transport.py --xl build/volc-trial/xl.exe --out build/volc-check` 运行回环测试。可用 `--openssl` 指定生成临时测试证书的程序。只使用测试数据，不访问外部服务。Windows 在独立副本中使用临时验证器，Linux 在子进程中指定临时信任文件。两端都未改动系统信任库。

[迁移验收记录](../dev/release-materials/provenance/xrt-volc-transport-20261221.json)包含 6 项工具测试、两端各 9 节离线课程的检查、JIT 和独立 AOT。TLS 1.3 回环测试在 Windows 完成 26 次请求，在 Linux x64 QEMU 完成 10 次请求。每轮检查请求字段、正文和 200、400 两种响应。真实云服务授权尚未验证。

## 2026-12-21 复跑指定包的独立程序

`check_xrt_sample_runs.py` 默认仍检查全部 25 个包，每条命令最多 240 秒。已有 `check_xrt_examples.py` 生成的完整安装目录后，可以指定包名复跑，重复传入 `--package` 可选择多个包。复跑报告单独记录实际包数和时限，`allPackages` 标明本次是否覆盖所有包。

```powershell
python tools/check_xrt_sample_runs.py --stage build/xrt-checked --out build/xrt-reruns --jobs 1 --timeout 1200 --package xwork --package xws-client --package xws-server
```

修复 HTTPS 清单前，Linux x64 QEMU 首轮通过 722 个文件检查和 25 个代表程序的 JIT。23 个独立程序通过，XWORK 与 XWS-Client 在构建时超过 240 秒。保留首次超时记录，在同一版本上串行复跑上述三包，JIT 和独立 AOT 全部通过。更新清单后，Windows 和 Linux 也各通过这三个包的专项复跑。详见[复跑结果](../dev/release-materials/provenance/xrt-example-reruns-20261221.json)。

## 2026-12-21 给源码安装包选配 MQTT 原生库

需要 MQTT 客户端和转发功能时，给装配命令传入配套 SDK 的头文件目录。Windows 的静态归档需要 Clang 编译线程局部存储。下面的命令将新安装目录写到 `build/xrt-mqtt/runtime`。将其中的 `extlibs` 和 `examples` 放进用于验收的空白 SDK 副本，再用这个副本的 xl 运行检查。

```powershell
python tools/stage_xrt_distribution.py --xrt D:/git/xrt --out build/xrt-mqtt --mqtt-sdk "$sdk/include" --static-clang "$sdk/toolchains/llvm/bin/clang.exe"
python tools/check_xrt_mqtt_kit.py --xl "$trial/xl.exe" --out build/xrt-mqtt-runs
```

这次装配保留其余 24 包的源码，MQTT 目录由 22 个文件增加到 46 个，包含 23 个附加范例和一个 TLS 辅助文件。Windows 对照原安装包，确认其余包摘要一致，25 包同程序导入也通过了 JIT 和独立 AOT。Linux x64 QEMU 在相同源码上重建 MQTT 原生库。两边各检查 46 个文件，各通过 3 次 JIT 和 9 次独立 AOT，覆盖本地 TCP、带证书校验的 TLS 和 WebSocket 升级转发，并核对自动、静态和动态链接实际使用的文件。详见[装配与回环验收记录](../dev/release-materials/provenance/xrt-mqtt-kit-20261221.json)。

## 2026-12-21 在原生 SDK 中验收 HTTP 应用

`check_xrt_http_apps.py` 现在同时支持源码包与带静态归档的原生包。每个应用都要从安装目录读取预期的依赖清单。自动链接选取静态变体时，验收程序还会核对变体版本、ABI、依赖、归档文件和 xl 记录的输入摘要。

在 Windows 的两套隔离 SDK 上，6 个应用分别通过检查、JIT 和独立 AOT。原生包这一轮共核对 13 次归档引用，涉及 XHTTP、XHTTP-Client、XHTTP-Policy 和 XHTTP-Server。4 项单元测试覆盖多余清单、构建输入漂移、归档替换和变体不兼容。详见[两套 SDK 的实测记录](../dev/release-materials/provenance/xrt-http-app-archives-20261221.json)。

## 2026-12-21 XWORK 子智能体的只读策略值

[子智能体策略范例](../lib/bindings/xwork/examples/subagent_policy.xl) 通过默认配置重载替换整个目录，再用 `agent.subagentPolicyAt(index)` 读取标量。若要观察同一代目录的多行，先取目录快照，再用 `catalog.policyAt(index)`。返回值只含数字和布尔字段，关闭代理和快照后仍有效。读取失败时 `ok` 为假，其余字段清零。名称、说明和工具列表仍通过完整定义读取。

Windows 与 Linux x64 QEMU 均通过范例、契约、分配失败回滚和重试检查。198 个上游函数仍全部映射。两边的 46 项底层分配对照都与手写 C 一致。其中重复编辑子智能体目录时，两边每次操作均请求 14 次、合计 1,721 字节，结束后没有存活分配。初始化单独计数。

Windows 原生库另测整个程序的 XRT 堆分配。两种链接方式各有 2 项的分配中位数与 C 相同，其余 44 项仍有差额。下表给出复用输入字符串、排除固定初始化的热运行结果，每组 9 对，每对重复 48 次。

| 链接方式 | xlang 完整定义 | xlang 策略值 | 手写 C 策略值 |
| --- | ---: | ---: | ---: |
| 静态 | 36.42 µs / 8 次 | 7.14 µs / 0 次 | 3.02 µs / 0 次 |
| 动态 | 37.57 µs / 8 次 | 7.11 µs / 0 次 | 3.46 µs / 0 次 |

若在循环中重新构造三个输入字符串，源码版策略值路径仍有三次分配。上述结果仅说明复用输入后的标量路径消除了实测额外堆分配，耗时仍高于 C。详见[源码与原生库对照记录](../dev/release-materials/provenance/xrt-subagent-policy-20261221.json)。

## 2026-12-21 HTTPS 清单修订后的 25 包源码回归

本轮锁定新增 XWORK 策略范例前的 722 个范例文件。Windows 和 Linux x64 QEMU 各通过 722 次检查、25 个起步程序的 JIT 和独立 AOT。Windows 首轮通过。Linux 首轮并行运行时有 21 个独立程序通过，XHTTP-Client、XHTTP-Server、XWORK、XWS-Client 在构建阶段超过 240 秒。

两次串行测试分别选取 3 包和 5 包，覆盖上述 4 项超时。逐项核对了 Linux 编译器、安装报告、25 个目录摘要及程序输出，串行结果与首轮使用相同输入。详见[首次运行与串行验收记录](../dev/release-materials/provenance/xrt-source-sdk-replay-20261221.json)。

## 2026-12-21 按依赖顺序装配原生扩展包

`stage_xrt_distribution.py` 默认生成源码版。只需要原生 MQTT 时用 `--mqtt-sdk`，需要全套本机原生库时用 `--native-sdk`，两者互斥。下面的 Windows 示例中，`$sdk` 指向与编译器匹配的 SDK 根目录，包含完整的 `include/__xl_runtime`。构建机还需要 Python、Git、GCC 及其配套工具和支持原生 TLS 的 Clang。

```powershell
python tools/stage_xrt_distribution.py --xrt D:/git/xrt --out build/xrt-native --native-sdk "$sdk/include" --static-clang "$sdk/toolchains/llvm/bin/clang.exe" --legacy-sdk release/win_x64
```

装配程序先核对上游版本和包锁，再按依赖关系调用各包已有的构建工具。XACME 由编译器提供，其余 24 包均生成动态库和静态归档。每一对产物必须匹配同一套头文件、版本、ABI、依赖和构建摘要。只有全部检查通过，才会生成指定目录。将 `runtime` 下的 `extlibs` 和 `examples` 用于配套 SDK，`report.json` 留作验收。

Windows 已分别从空目录装配 25 包源码版和原生版，含 723 和 747 个范例文件，另有 46 课练习、6 个 HTTP 应用与 7 个迁移脚本。已逐项验证指南链接和 24 对二进制摘要。详见[装配记录](../dev/release-materials/provenance/xrt-native-kit-20261221.json)。本次没有覆盖现用的发布目录。

## 2026-12-21 从装配目录复验教学范例

给 `check_xrt_examples.py` 传入 `--kit` 后，工具会核对上游版本、完整目录摘要、包清单、范例来源及原生库的 SDK 头文件摘要。再把目录复制到新的检查位置，连同指定编译器执行检查。随后运行起步程序时，再次校验整个扩展目录，并从编译器输入记录确认自动链接选中的归档。

```powershell
python tools/check_xrt_examples.py --xrt D:/git/xrt --xl "$sdk/xl.exe" --kit build/xrt-native --out build/xrt-native-checked --jobs 3 --timeout 600
python tools/check_xrt_sample_runs.py --stage build/xrt-native-checked --out build/xrt-native-runs --jobs 2 --timeout 900
```

只做范例类型检查时，可以在第一条命令后加 `--report-only`，并省略第二条命令。该模式只留下 `report.json`。继续运行范例或生成手册时，用默认模式保留检查通过的组包目录，在最后一项验证结束后删除该临时目录。

| Windows 安装目录 | 检查的范例文件（含辅助文件） | 起步程序 JIT | 起步程序独立 AOT | 自动选中原生归档 |
| --- | ---: | ---: | ---: | ---: |
| 源码版 | 723 | 25 | 25 | 0 |
| 原生版 | 747 | 25 | 25 | 24 |

原生版还按 25 份指南里的相对路径执行了 26 条命令，其中 MQTT 有两条。46 课练习、6 个 HTTP 应用和 7 个迁移脚本分别通过检查、JIT 和独立 AOT。Redis 实时脚本连接的是本机模拟端。详见[完整目录检查与程序运行记录](../dev/release-materials/provenance/xrt-installed-examples-20261221.json)。

## 2026-12-21 核对原生包的显式链接与独立运行

完成原生版的 `--kit` 检查后，在同一个检查目录上运行下面的命令。可重复传入 `--package` 复跑指定包。

```powershell
python tools/check_xrt_native_runs.py --stage build/xrt-native-checked --out build/xrt-native-linkage --jobs 3 --timeout 900
```

Windows 的 25 个起步程序通过了动态 JIT 和两种独立 AOT，共 75 次运行。测试根据包清单推导直接、间接依赖，核对编译器输入和独立程序导入表。动态程序只复制它用到的共享库。静态程序无需扩展 DLL。XACME 使用内置实现。

另在同一绑定版本的首轮试装目录中运行了 25 包合并程序。首次自动构建超过 720 秒，延长时限后，自动、显式静态和显式动态三种独立程序都已通过。前两者各使用 24 个归档，后者使用 24 个配套 DLL。详见[逐包和合并程序验收记录](../dev/release-materials/provenance/xrt-native-runs-20261221.json)。

## 2026-12-21 加速原生编译输入快照

25 包合并编译会反复探测同一批头文件。编译器为一次构建建立精确路径索引，缓存已读文件的位置和未命中记录。新路径仍按原有平台规则判断文件是否相同，无法建立索引时回退到逐项比较。构建结束前照常验证磁盘状态。测试覆盖数组扩容、禁用索引、非 ASCII 路径、大小写差异和首次观察后的文件变动。

Windows 在同一原生试装版本上各测一次带输入报告的自动链接 AOT。优化前 878.39 秒，优化后 77.14 秒。916 个已读文件和摘要、6,946 条未命中路径及 71 条语言探测记录顺序一致。统一等长目录前缀并清零 PE 校验和后，程序字节相同。该结果只反映这组构建。另有 305 项输入检查、129 项包检查及 33,433 项快照断言通过。

Linux x86_64 在 QEMU 上使用同一版编译器验证源码包。25 包合并程序和 XWORK 子智能体策略范例各通过检查、JIT、AOT 及三次独立运行。合并程序的首轮脚本另有一项单元测试误编入 Windows 专用源文件，因缺少 io.h 导致整轮退出码为 1。移除该文件后独立复跑，33,420 项快照断言通过。详见[构建对照和两次 Linux 记录](../dev/release-materials/provenance/xrt-input-paths-20261221.json)。

## 2026-12-21 在同一安装目录对照 MQTT 和 Redis 的 xlang 与 C 范例

使用 `--legacy-sdk` 组装的范例目录新增四个 C 程序和两个配套头文件。它们通过相对路径使用包内的 `xmqtt.h` 和 `xredis.h`。迁移工具遇到用户修改过的旧版 C 文件会中止，保留原始目录。范例索引可以从每个 xlang 脚本跳转到对应的 C 文件。

在包含这组范例的配套 SDK 上运行以下检查。它会为每次 Redis 实时演示在回环地址启动一次性的 RESP 应答端，逐字节核对九条命令，包括两次清理操作。手动运行两个实时范例前请先将 `REDIS_LIVE_PORT` 指向本机独立测试实例。程序会写入和删除测试键。

```powershell
python tools/check_xrt_companions.py --xl build/xrt-native-checked/win_x64/xl.exe --out build/xrt-example-pairs
```

Windows 原生版和 Linux x86_64 源码版各完成 8 次 JIT 和 8 次独立 AOT。四组程序分别演示 MQTT 编解码、TCP 回环、Redis 二进制与增量解码、Redis 单连接命令。归一换行后，所有输出均与原 xlang 范例一致。详见[双方源码、程序及输入报告记录](../dev/release-materials/provenance/xrt-example-pairs-20261221.json)。

## 2026-12-21 复验 25 个包的共享模块卸载

在经过 `check_xrt_examples.py --kit` 检查的原生安装目录上执行以下命令。测试把起步程序改写为导出入口，保留原来的辅助函数与相对导入。编译后核对实际使用的归档、动态库和程序导入表，再在独立进程中调用入口两次。只有两次输出顺序正确、清理成功且模块和对应的提供库都已卸载才算通过。

```powershell
python tools/check_xrt_native_runs.py --stage build/xrt-native-checked --shared --out build/xrt-shared --jobs 3 --timeout 1200
```

Windows 首轮漏复制了 XWS-Client 的回环辅助文件，24 包通过。补齐文件并核对输入摘要后，复跑全部 25 包，静态和动态两种链接共 50 个模块、100 次调用、50 次卸载通过。此结果覆盖起步程序，跨线程的长期任务和异步回调仍需专项检查。

Linux 首次组装原生包时，校验器在 XWORK 构建完成后拒绝了包含依赖预加载的清单。Linux 生成器会把需要先加载的依赖放在自身动态库之前。校验器现在从已声明的同级包推导路径，检查版本、平台、顺序和构建记录里的动态库摘要。本批 42 项工具测试通过，Linux 全量组装另行复验。详见[共享模块和清单校验记录](../dev/release-materials/provenance/xrt-shared-starters-20261221.json)。

## 2026-12-21 XJWT 公钥复用和生命周期

[第七个离线范例](../lib/bindings/xjwt/examples/reuse_public_key.xl)只用测试公钥验证两份样本，关闭公钥后读取声明并输出 `maple cedar`。样本通过仓库测试密钥生成，示例显式指定测试时间。Windows 和 Linux x86_64 的源码、自动选择、静态和动态包均通过检查、JIT 及独立 AOT。Windows 四种模式还复验了全部 7 个范例和 5 项契约测试。25 包源码版现在包含 724 个范例文件，包括辅助源码。

```powershell
python tools/check_xjwt_bench.py --reuse --xl release/win_x64/xl.exe --out build/xjwt-reuse
```

对照同一进程中的手写 C，分别运行源码、静态和动态三种模式，每种都包含 JIT 与独立 AOT，并交换首次执行顺序。以下为每 128 次热调用的 XRT 分配次数和耗时中位数之比。Linux 使用 QEMU，时间只供同一环境内比较。

| 操作 | 手写 C 与 xlang 各自分配次数 | Windows 耗时比 | Linux 耗时比 |
| --- | ---: | ---: | ---: |
| 用预先准备的可空参数签发 | 3968 | 0.942–1.355 | 0.979–1.071 |
| 复用公钥验签 | 2304 | 0.919–1.060 | 0.966–1.040 |
| 复用密钥集验签 | 2304 | 0.918–1.026 | 0.963–1.084 |

创建公钥或密钥集时，受管对象各多分配 2 次，存活内存多 528 字节。关闭时释放原生对象，离开作用域后释放剩余两块。原有每次创建和关闭公钥的 Windows 基准仍比 C 多 256 次分配。上述结果只适用于列出的调用方式。详见[双平台计数、时间和输入记录](../dev/release-materials/provenance/xrt-xjwt-reuse-20261221.json)。

## 2026-12-21 Volc 动态调用初始化

旧版 Volc 只在清单中声明 HTTP 依赖。迁移后的静态程序能发请求，默认和动态 JIT 却在请求抵达前以 `0xC0000005` 退出。编译输入缺少三个 HTTP 包的初始化源码。现在 [迁移工具](../tools/stage_xrt_volc.py) 会在 `volc.core` 显式导入 `xhttp-client`，触发客户端、策略和基础包的初始化。重复迁移不会重复导入，遇到自定义导入时会要求检查。

`python tools/check_xrt_volc_transport.py --xl <已迁移的编译器> --out <新目录>` 在本机临时端口验证成功与拒绝两种响应。在 Windows 上使用隔离副本和一次性测试证书。源码版覆盖 JIT 和 5 次独立运行。原生版覆盖默认、静态、动态 JIT 和两种链接各 5 次独立运行。共 38 个 TLS 1.3 请求，逐次检查 200 和 400、请求内容和响应体。脚本还检查实际载入的初始化源码、清单和库文件摘要。13 项工具测试通过，详见[Windows 回归记录](../dev/release-materials/provenance/xrt-volc-initialization-20261221.json)。

## 2026-12-21 全局扩展包升级演练

先用 `stage_xrt_distribution.py` 和 `--legacy-sdk` 组装完整包。下面两步把旧 SDK 的全局扩展包和范例移到新目录，再用与 XRT 核心匹配的编译器验证独立安装副本。各个输出目录需事先不存在。

```powershell
python tools/stage_xrt_upgrade.py --legacy-sdk release/win_x64 --kit build/xrt-kit --out build/xrt-upgrade
python tools/check_xrt_upgrade.py --xl <配套工具链>/xl.exe --upgrade build/xrt-upgrade --out build/xrt-check
```

本次 Windows 副本从 218 个全局包升级到 224 个。退役 13 个旧包，6 个同名包替换，新增 19 个，迁移 3 个 Volc 包，另有 196 个包按目录摘要核对保持一致。工具会拒绝新增的依赖缺口和涉及迁移包的依赖冲突。本机原有 `xge_shape_ex` 依赖 `_xge_native` 2.0.0 ABI 1，现有包是 3.0.0 ABI 2，此项保留在报告中。未修改原 SDK、工具链公共包或项目私有锁定版本。

- 源码版和原生版各保留 1,805 条课程记录，涉及本轮包的 46 课及 Volc 的 9 课全部通过检查、JIT 和独立运行。原生版逐项核对 73 次静态库选择。两套副本各通过 MQTT 和 Redis 四组 C 与 xlang 对照以及六个 HTTP 应用。旧 HTTP 配套 C 程序另行验证。
- 单独验证原生包内 748 个范例源码文件（含辅助文件）的编译检查。每包一个起步程序通过动态 JIT 及静态和动态独立运行。50 个共享模块各调用两次，确认模块与所加载的扩展动态库均已卸载。XACME 由编译器常驻提供。

可查阅[包清单、工具链及两种安装副本的验收记录](../dev/release-materials/provenance/xrt-global-upgrade-20261221.json)。本次演练未切换日常运行目录。

## 2026-12-21 迁移 HTTP 的四个配套 C 范例

新组装的 SDK 在 [HTTP 应用目录](../examples/http_apps/README.md) 同时提供六个 xlang 程序和四个 C 程序。C 范例通过包内公开头文件选择模块。组装完成后可运行 `./xl run examples/http_apps/stdlib_http_client_c.c`，核对最后一行 `engine_close=ok`。再次升级时如遇改动过的旧 C 范例或同名辅助头，工具会在生成输出前报出文件名。

旧示例在客户端和服务端的关闭通知都到达后，立即销毁引擎仍可能失败。现在主线程保留创建者引用，在 `xrtNetEngineTryDestroy` 返回忙时限次重试。四个程序合计逐项核对 45 条输出，覆盖 URL、查询串、取消、分块响应、上传和关闭。Windows 直接复验 4 次 JIT、48 次独立运行，Linux x86_64 虚拟机复验 4 次 JIT、20 次独立运行。重新组装 Windows 源码版和原生版，两套全局升级副本各通过 55 个课程、8 个 MQTT 和 Redis 对照程序、6 个 HTTP 应用和 4 个新 C 范例。详见[构建及运行记录](../dev/release-materials/provenance/xrt-http-c-examples-20261221.json)。

## 2026-12-21 Linux HTTP 迁移和双平台工作线程退出复验

Linux x86_64 虚拟机使用迁移后的三个 Volc 包。源码版的 9 课均通过检查、JIT 和独立运行。源码和原生两套回环环境合计 38 个 TLS 1.3 请求，成功和拒绝各半。原生版重新构建 XHTTP、XHTTP-Policy 和 XHTTP-Client，逐一比对归档、动态库和编译输入。测试只使用临时签发的本地证书。

在 Windows 和 Linux 原生安装包中运行[原始退出复现程序](../dev/extlibs/xrt-integration/xhttp-server-reply-20261214/check.py)。不创建 Reply、主线程创建后关闭、请求回调内创建后关闭三组各运行静态和动态 JIT、静态和动态独立程序。24 次均输出 `worker and engine complete` 并以 0 退出。详见[两端工具链、结果及日志摘要](../dev/release-materials/provenance/xrt-linux-http-20261221.json)。

## 2026-12-21 Linux 安装包入口范例与共享模块卸载

在 Linux x86_64 虚拟机生成并回读一套 25 包的原生安装材料，逐一核对 24 组静态和动态库的摘要及依赖，XACME 使用常驻实现。三次独立启动均核验相同的安装树和编译器。安装树包含 748 个包内范例，本轮选取每包 1 个入口执行。

25 个入口各通过检查、自动 JIT 和独立运行、显式动态 JIT、静态与动态独立运行。另将这些入口编成 50 个共享模块，每个调用两次，比对输出，检查消费者和动态依赖从进程中卸载。静态与动态编译均核对实际链接输入及导入表。测试所用安装树早于后续 XWS-Server 连接预览改动，详见[范例清单和验收材料摘要](../dev/release-materials/provenance/xrt-linux-native-starters-20261221.json)。

## 2026-12-21 直接读取原生托管视图的属性

编译器对单个接收者、只读借用且返回普通值的直接 C getter 省去一次多余的引用复制和释放。保留原生调用前后的检查。索引、写入、捕获对象和临时对象仍按各自的生命周期处理。[回归检查](../tools/check_foreign_getter_borrow.py)同时核对生成代码、JIT 及独立程序，覆盖索引计算中换掉接收者、别名关闭、调用准入失败后重试。旧编译器未通过新增的复制检查。

Windows 完整源码驱动由 1,530 个编译单元生成。属性选择 60 项、托管视图 26 项和原生 getter 78 项均通过。原先 4 个属性测试超时，测试中的 Future 等待已按毫秒修正。测试脚本从当前工具路径选择编译器和二进制检查工具，Windows 使用平台 SDK 目录。新用例另通过完整驱动的模块运行，Linux x86_64 虚拟机通过生成代码检查、JIT 和独立运行。

使用 XWS-Server 连接预览候选对照，每组预热后读 1,000 次。Windows 静态和动态版本的 `hasConnection` 中位耗时从 1.30–1.36 降至 0.55–0.57 微秒，手写 C 约 0.022 微秒。Linux 虚拟机内从 23.2–25.7 降至 7.0–8.4 微秒。两端该属性的稳态分配中位数均为零。Linux 动态组的 C 和 xlang 采样中都出现过每千次一次分配。详见[工具链、回归及基准回执](../dev/release-materials/provenance/xrt-managed-getter-20261221.json)。

## 2026-12-21 XWS-Server 连接预览与移交

[等待升级](../lib/bindings/xws-server/examples/await_upgrade.xl)演示先读取 `UpgradeResult.info()` 的连接状态和角色，再用 `withConnection` 查看协议，最后 `takeConnection()`。取走后再次预览会收到空值，已取得的快照保持原值。预览会在持锁期间取得连接引用，释放锁后才调用用户代码。验收覆盖回调内通过另一个结果引用取走连接、异常退出、失效视图和重复移交。

Windows 的源码、自动、动态和静态组合共通过 54 次 JIT、53 次独立运行，含 ABI 拒绝对照。Linux x86_64 虚拟机分别运行 Future 契约和升级范例，共通过 8 次 JIT 和 8 次独立运行。异步升级后接收消息的事件仍待处理。

[手写 C 对照](../dev/release-materials/provenance/xrt-xws-preview-20261221.json)使用同一个已完成的回环升级结果。每组 1,000 次读取，Windows 9 对，Linux 虚拟机 5 对。读取连接是否存在和读取状态快照均无额外稳态分配，回调式观察每次多 2 次分配。此回执使用优化前的编译器，优化后的数据见[托管视图属性回执](../dev/release-materials/provenance/xrt-managed-getter-20261221.json)。

## 2026-12-22 在请求线程提交 HTTP 文件响应 Future

[异步文件响应范例](../lib/bindings/xhttp-server/examples/submit_file_reply.xl)在完整请求回调里调用 `connection.respondFuture(pending)`。由连接持有 Future 的独立引用，应用随即关闭自己的句柄。普通文件、文件片段和静态站点均可用。已关闭的 Future 和重复提交会抛错，缺失文件由 XRT 返回 500，之后的新请求仍然成功。

Windows 和 Linux x86_64 虚拟机各 8 次 JIT、8 次独立运行，包含源码、自动、动态和静态配置。另有 23 个映射单元测试与 17 个声明拒绝对照。接口只接受返回 Reply 的文件和站点任务，通用 Promise 仍受限制。

手写 C 和 xlang 使用同一个回环客户端、服务回调和任务池入口。Windows 9 对、Linux 5 对。复用内容类型字符串时，直接发送和显式移交 Future 在 Windows 的额外分配中位数分别约为 0 次和 1 次。使用字面量时两条路径均多约 1 次。Linux 的直接发送复用组中位数差为 0 至 0.375 次，回环耗时仍有波动。详见[逐组请求、分配和工具链记录](../dev/release-materials/provenance/xrt-http-submit-20261222.json)。

## 2026-12-22 为只读文本参数借用字符串字面量

外部 C 函数和方法用 `@c_text_view` 声明借用字符串时，编译器可以直接传入显式字面量的静态数据与字节长度。需要类型转换、来自变量或需要转移所有权的参数继续使用原有处理。返回的文本仍复制为独立的 xlang 字符串。

[文本视图回归](../test/cases/foreign_text_view.xl)检查空字符串长度、内嵌零字节、中文和实例方法。Windows 的完整源码驱动通过 25 项检查，两档优化各验证 41 项非法 IR 修改均被拒绝。另验证了后续参数抛错和等待 Future 的场景。Linux x86_64 虚拟机通过生成代码检查、JIT 和独立运行。

重跑上一节文件响应回环。在 Windows 上直接传内容类型字面量时，`sendFile` 和手写 C 的稳态分配中位数每请求相差不到 0.1 次，显式创建并移交 Future 仍多约 0.6–1 次。Linux 虚拟机同样观察到字面量分配减少。时延受文件和网络调度影响，详见[编译输入与单组采样结果](../dev/release-materials/provenance/xrt-borrow-text-20261222.json)。

## 2026-12-22 静态路径和响应的短缓冲区重试

[路径写入](../lib/bindings/xhttp-server/examples/static_buffer.xl)使用 `tryWriteInto`，传入空间不足时返回匹配状态、路径字节数、尾斜杠和写入结果。重试时给路径末尾的零字节留一个位置。[响应字段](../lib/bindings/xhttp-server/examples/static_response.xl)使用 `tryBuild`，空间不足会返回所需长度，保留原缓冲区并跳过回调。两条接口仍会抛出无效参数和回调异常。原有 `writeInto` 和 `build` 继续在短缓冲区上抛错。

Windows 和 Linux x86_64 虚拟机各通过 12 次 JIT 和 12 次独立运行，包括源码、自动、动态和静态选择。另有 23 个单元测试和 17 个错误声明对照。更新前使用字面量借用优化的 Windows 工具链完成了 70 个原生用例、209 次 JIT 和 208 次独立运行，统计与本次专项分开。

[静态资源性能记录](../dev/release-materials/provenance/xrt-http-static-retry-20261222.json)包含六组手写 C 与 xlang 对照。Windows 9 对、Linux 5 对，每轮预热后计量 1000 次。两个新接口在复用足够空间的情况下均无额外 XRT 分配。Windows 上响应构建的 xlang 中位耗时为 6.52 至 7.38 微秒，C 为 0.28 至 0.29 微秒，回调路径仍需优化。

## 2026-12-22 每个 HTTP 监听地址使用独立配置

[两个地址使用不同工作线程](../lib/bindings/xhttp-server/examples/serve_worker_addresses.xl)从默认值取得监听配置。每次 `HttpListenerList.add` 复制当时的地址与选项，启动后即可关闭列表。原有 `NetAddressList` 继续使用共用模板。直接服务、冻结路由、虚拟主机都提供同名重载，覆盖 HTTP、HTTPS、TLS 流选项和服务事件。

Windows 和 Linux x86_64 虚拟机各通过 8 次 JIT 和 8 次独立运行。测试包括空列表、关闭后的别名、第五项扩容失败重试、关闭列表后收发以及五个端点共享端口。24 个单元测试和 17 个错误声明对照通过。

[双平台配置性能](../dev/release-materials/provenance/xrt-http-listeners-20261222.json)分别比较默认值、两项和五项监听配置。地址预先准备，未计网络收发。相对手写 C 的栈数组，列表创建至关闭的额外分配中位数分别是 3 次和 4 次。默认值组没有额外分配。

## 2026-12-22 省略服务级请求回调

[只观察连接](../lib/bindings/xhttp-server/examples/observe_default_reply.xl)使用 `HttpServerEvents.open(notice=...)` 保留 XRT 的默认响应。可以只监听关闭、打开、错误等事件，也可以传空事件集。仍可用 `request` 自定义未命中响应。绑定仅在收到请求回调时安装原生处理函数，关闭事件组后已启动的服务继续持有其回调。

Windows 和 Linux x86_64 虚拟机各通过 8 次 JIT 和 8 次独立运行。直接服务、路由表和虚拟主机在 HTTP 和 HTTPS 下分别验证 404、带 Allow 的 405 和 421，复验分块上传、自定义回退和关闭通知。另有 25 个映射单元测试和 17 个错误声明对照。[测试记录](../dev/release-materials/provenance/xrt-http-default-events-20261222.json)仅记录功能覆盖。

## 2026-12-22 独立保留 HTTP 连接

[连接保留范例](../lib/bindings/xhttp-server/examples/retain_connection.xl)在网络引擎关闭后读取连接状态与地址。回调中的连接、已发布的槽、已有引用均支持 `retain()`。每次保留独立计数，`close()` 释放该引用，`closeConnection()` 和 `abortConnection()` 操作连接。请求及其传输视图仍受回调作用域限制。

Windows 和 Linux x86_64 虚拟机各通过 8 次 JIT 和 8 次独立运行。测试覆盖空槽、重复发布、别名关闭、跨线程查询、恢复上传、关闭和中止，以及关闭槽和服务后再次独立保留。26 个映射单元测试和 17 个错误声明对照通过。

[保留连接对照](../dev/release-materials/provenance/xrt-http-connection-ref-20261222.json)把建立连接和排空排除在计时区间外。Windows 9 对、Linux 5 对。两个平台直接读取已持有的状态没有额外 XRT 分配，反复保留、查询和关闭时每轮多 2 次分配。

## 2026-12-22 在回调中直接保留完整 HTTP 请求和服务

[请求保留范例](../lib/bindings/xhttp-server/examples/retain_request.xl)使用 `request.retain()` 取得完整的 `xhttp.HttpServerRequest`。工作线程仍会推进未完成的请求，跨线程读取要等待请求完成并同步发布。原来的 `retainInto` 和 `take` 保留。服务控制对象也支持 `retain()`，保留的连接可通过 `retainServer()` 取得独立服务引用。

Windows 和 Linux x86_64 虚拟机各通过 8 次 JIT 和 8 次独立运行。测试在复用连接上先发 GET，再发带二进制正文的 POST。原回调视图过期后不能再调用，第一条请求的独立引用仍读到原来的请求头和路径。27 个单元测试及 17 个错误声明对照通过。

[两种引用交接方式对照](../dev/release-materials/provenance/xrt-http-request-ref-20261222.json)在同一请求回调里计量保留、查询头数量和释放。Windows 9 对、Linux 5 对。两端直接保留每轮分配 1 次，创建槽并发布和取出每轮 3 次。Windows 静态链接下两条路径的中位耗时分别约 5.72 和 11.33 微秒，C 对照分别约 0.05 和 0.09 微秒。

## 2026-12-22 区分包内范例入口和配套源码

[离线指南生成器](../tools/xrt_example_guide.py)按复核过的辅助文件清单和实际导入关系统计。顶层脚本和带主函数的程序都可以作为入口。导出工具供其他文件调用的完整程序仍只计一次。游离的辅助文件和仅在辅助文件之间循环的导入会被拒绝。总目录与各包指南同时显示入口数和配套源码数。[检查工具](../tools/check_xrt_examples.py)核对清单，并在报告中为每个文件标识用途。

| Windows x64 候选 | 范例入口 | 配套源码 | 通过 xl check 的文件 |
| --- | ---: | ---: | ---: |
| 25 个源码包 | 721 | 8 | 729 |
| 25 个原生发行包 | 743 | 10 | 753 |

原生发行包在 MQTT 下增加 22 个程序和 2 个辅助文件。源码包检查先于指南刷新，原生包检查使用新指南。两套目录分别只有总页和 25 份包指南变化，包内字节一致。文件检查通过不能代替运行。这里不计独立课程、迁移脚本、测试和性能对照。

更新指南前的两套安装树还分别完成 218 至 224 个全局包的升级演练。每套通过 55 个课程用例、4 组 MQTT 和 Redis 的 xlang 与 C 对照、6 个 HTTP 应用及 4 个配套 C 范例。原有 `xge_shape_ex` 要求的 `_xge_native` 版本与安装版本不一致，保持原样并单独列出。详见[分包统计和升级验收](../dev/release-materials/provenance/xrt-example-roles-20261222.json)。

## 2026-12-22 XCRON 批量日历搜索

[复用游标](../lib/bindings/xcron/examples/reset_cursor.xl)先分配一个稳定地址的游标，对每个搜索窗口重设后推进，最后统一关闭。[性能对照](../dev/release-materials/provenance/xrt-cron-cursor-reuse-20261222.json)在同一进程内测量栈上的手写 C 游标与 xlang 的资源对象。搜索窗口、步数、预期结果和错误检查一致。每轮 5000 次，交替先后顺序，另取 128 次热调用核对分配与归还。

Windows x64 和 Linux x86_64 虚拟机各验证源码、静态和动态模式，每种模式包含 JIT 和 AOT，各自先运行 C 和先运行 xlang。每次搜索都创建并关闭游标时，128 次搜索累计多出 384 次分配和 384 次释放。把一次性创建和关闭移到循环外以后，重复搜索的额外分配和重分配均为 0。Windows 各组耗时中位数仍为对应 C 路径的 2.23 至 9.78 倍，Linux 为 4.36 至 6.80 倍。计时受并行负载与虚拟机影响。

## 2026-12-22 Windows 安装树与 HTTP 服务回归

[隔离安装复验](../dev/release-materials/provenance/xrt-installed-recheck-20261222.json)使用上文 729 和 753 个文件对应的两套运行树。每包各选一个入门程序。在源码安装树和原生安装树自动选择链接方式时，每套均通过 25 次 JIT 和 25 次独立 AOT。在原生安装树显式选择动态链接时，额外通过 25 次 JIT 和 25 次独立 AOT，显式选择静态链接时通过 25 次独立 AOT。两种链接方式生成的 50 个下游共享模块都调用两遍，核对结果并验证卸载。XACME 使用宿主常驻组件，其余 24 个包按依赖核对所选提供库。

同一编译器下单独复验支持直接保留请求的 XHTTP-Server。74 个用例共通过 221 次 JIT 和 220 次独立运行。此批不包括之后的路由查询优化。

## 2026-12-22 HTTP 路由按编号查询

[路由索引](../lib/bindings/xhttp-server/examples/route_index.xl)可用 `probe` 查询状态、捕获数、标志与编号。只需要路由编号时可以跳过文本复制和捕获回调。有参数的命中返回 `MORE`，此时编号和标志已经可用。零是合法的编号。需要读取参数、方法名或模板时使用原来的 `lookup`。

[索引对照](../dev/release-materials/provenance/xrt-http-router-probe-20261222.json)包括 7 个场景，覆盖静态和动态链接。对同一个 HEAD 回退查询，Windows x64 和 Linux x86_64 虚拟机上 `lookup` 每轮有 6 次分配，`probe` 为 0。Windows 静态链接的中位耗时从 6.94 降到 2.18 微秒，同组只取数字的 C 对照为 0.13 微秒。两端分别通过 12 次 JIT 和 12 次独立运行，另通过 33 个单元测试与 17 个错误声明对照。

## 2026-12-22 读取 HTTP 服务和连接的结构化错误

[观察 413 响应](../lib/bindings/xhttp-server/examples/inspect_failure.xl)用本机服务区分客户端状态、连接错误和服务本身的错误。使用 `event.error`、回调中的 `error()` 或独立对象的 `withError` 检查错误域、操作、错误码和深层原因。离开各自的回调后，根错误和深层原因的视图都不可再用，可以保存已读出的值。原有 `raiseCause` 保留。

Windows x64 和 Linux x86_64 虚拟机各通过 8 次 JIT 和 8 次独立运行，包括访问函数抛异常、访问中关闭连接、重新读取错误以及已经过期的视图。另通过 34 个单元测试与 17 个错误声明对照。[结构化错误验收](../dev/release-materials/provenance/xrt-http-service-errors-20261222.json)中，健康服务的空查询和失败连接的错误码、原因存在性查询均无额外 XRT 分配。Windows 静态链接下两项中位耗时分别为 2.22 和 3.76 微秒。计时不含文本复制。

## 2026-12-22 一次读取 URL 的协议和端口信息

[按值检查 URL](../lib/bindings/xhttp/examples/inspect_url.xl)用 `Url.inspect` 返回合法性、协议安全标志、有效端口、默认端口标志和原始标志位。不保留借用文本，无需关闭。端口为 0 时可通过 `PortKnown` 区分显式零与没有已知端口。无效转义或不完整的 IPv6 主机均返回无效。探测函数隔离底层主机解析可能写入的错误，保留调用前的错误。

[URL 性能验收](../dev/release-materials/provenance/xrt-http-url-inspect-20261222.json)核对 719 个可追溯的上游声明。Windows x64 和 Linux x86_64 虚拟机各通过 12 次 JIT 与 12 次独立运行。只读取上述字段时，每次持有、查询和关闭 URL 有 3 次 XRT 分配，按值返回和手写 C 都没有分配。Windows 静态链接的中位耗时分别为 13.05、1.37 和 0.46 微秒。两端静态和动态对照均验证了调用前没有错误及已有错误两种状态。

## 2026-12-22 每个安装包三项可运行练习

25 份包内指南各选一个入门程序和两个延伸练习，标出用途与预期输出。用 [check_xrt_sample_runs.py](../tools/check_xrt_sample_runs.py) 的 `--practice` 选项可从安装目录运行这 75 个程序。练习使用离线数据或本机回环，不要求外部服务。原有单个入门程序的检查方式继续可用。

[Windows 验收](../dev/release-materials/provenance/xrt-guided-practice-20261222.json)通过 66 个工具测试。源码安装目录检查了 723 个程序和 8 个配套文件，原生安装目录检查了 745 个程序和 10 个配套文件。两个目录各有 75 个程序通过 JIT 和独立 AOT，输出与指南一致。另核对编译读取的范例源码、依赖的配套文件和默认链接选项选中的静态库。XACME 仍由运行时提供。

## 2026-12-22 HTTP 查询参数的快照迭代

[遍历独立快照](../lib/bindings/xhttp/examples/query_snapshot.xl)使用 `for field in xhttp.QueryParamsIter(query)`。建立快照后可以继续改写或关闭原容器。提前跳出后继续同一个迭代器会从下一项开始。旧包的 `query[i]` 改为 `xhttp.QueryParam.read(query, i)`。文本接口校验 UTF-8，任意字节仍使用 `query.at`。测试区分重复键、无等号项、空字符串、空键和内嵌零字节。

[快照验收](../dev/release-materials/provenance/xrt-http-query-snapshot-20261222.json)在 Windows x64 和 Linux x86_64 虚拟机各通过 16 次 JIT 和 16 次独立运行，包含克隆、文本复制的分配失败和失败后重试。四个参数的快照遍历每轮分配 123 次，手写 C 克隆后访问借用字段为 3 次。直接使用 `textAt` 读取并校验同一批字段为 21 次，C 为 0 次。这两条路径仍有额外开销。

## 2026-12-22 按需读取 HTTP 参数字段

[筛选没有等号的参数](../lib/bindings/xhttp/examples/query_fields.xl)恢复旧包的 `length`、`nameAt`、`valueAt` 和 `hasValueAt`。下标越界仍抛出 `IndexError`。名称和值分别校验 UTF-8，未读字段可含任意字节。需要文本表示时调用 `url.toString()` 或 `query.toString()`。

[字段验收](../dev/release-materials/provenance/xrt-http-query-fields-20261222.json)在 Windows x64 和 Linux x86_64 虚拟机各通过 20 次 JIT 和 20 次独立运行。对四项参数中的无值项计数，Windows 静态链接下读取文本的每轮中位耗时为 12.23 微秒，改用 `hasValueAt` 是 2.07 微秒，XRT 分配由 7 次降至 0 次。手写 C 为 0.04 微秒。

## 2026-12-22 访问 HTTP 路由参数

[按名检查捕获值](../lib/bindings/xhttp-server/examples/route_parameters.xl)通过 `routes.visit` 在一次查询中读取编号和捕获参数。只比较值时调用 `params.matches`。读取多个属性时用 `params.withParam`，可访问原始名称、值和长度。访问函数返回时单个参数的视图即失效。Windows x64 与 Linux x86_64 虚拟机各通过 12 次 JIT 和 12 次独立运行，覆盖回调中关闭路由、回调抛错、容量不足后重试、分配失败与过期访问。另通过 35 项工具测试和 17 项错误声明对照。

[路由分发对照](../dev/release-materials/provenance/xrt-http-route-captures-20261222.json)在一个捕获值的 HEAD 回退中，对照完整查询后比较字节和仅使用编号及捕获值的分发。两端静态和动态链接每次分别分配 7 次和 0 次。Windows 静态链接的两种 xlang 路径分别为 12.52 和 5.80 微秒，手写 C 对照分别为 0.29 和 0.24 微秒。大容量的临时存储和返回副本另计。

## 2026-12-22 读取和复用静态站点配置

[配置静态站点](../lib/bindings/xhttp-server/examples/static_defaults.xl)从上游初始化挂载路径、路径标志、范围策略、响应参数及首页列表。修改 `HttpStaticServeConfig` 后在启动前调用 `apply(mount)`。成功时安装独立快照，失败时保留原配置。仅用默认值的站点调用 `HttpStaticMount.open` 即可。

[配置和读取成本](../dev/release-materials/provenance/xrt-http-mount-defaults-20261222.json)覆盖 Windows x64 和 Linux x86_64 虚拟机各 12 次 JIT、12 次独立运行，另有 36 项工具测试与 17 项错误声明对照。性能测试计入默认配置的全部字段及首页。Windows 静态链接中，直接读取字段分配 4 次，构造可复用配置对象分配 49 次，手写 C 借用默认值无分配。该成本发生在配置阶段。

## 2026-12-22 Linux 安装包范例清点

[逐文件清单与校验](../dev/release-materials/provenance/xrt-linux-lesson-inventory-20261222.json)使用 Linux x86_64 虚拟机。25 个包的源码版通过 729 项 `xl check`，包括 721 个程序和 8 个辅助文件。带原生库的版本通过 753 项，包括 743 个程序和 10 个辅助文件。逐项核对了程序内容、包清单、工具链和安装树的摘要，并核验了 24 对原生库的文件。XACME 使用常驻形式。

这两个安装包在保留 HTTP 请求的改动后生成。此记录仅覆盖该批次的静态检查。后续新增的示例和 JIT、独立程序运行另行记录。

## 2026-12-22 HTTP 响应按字节区间提交

[固定区间 206 响应](../lib/bindings/xhttp-server/examples/send_response_range.xl)用 `respondRawParts` 一次提交响应头和正文区间。已有完整报文时可用 `respondRawRange`。两种调用都保留原字节对象到发送结束，无需复制切片。两个原生入口仍列为受限，调用者不能自定义原生释放函数。

[回环与性能验收](../dev/release-materials/provenance/xrt-http-wire-ranges-20261222.json)覆盖非法偏移、长度、标志、分配失败后重试和提交后替换变量。Windows x64 和 Linux x86_64 虚拟机各通过 12 次 JIT 和 12 次独立运行。Windows 静态链接时，提交响应头和正文区间的中位耗时为 23.99 微秒，手写 C 使用静态数据为 22.78 微秒。分配计数中位数均为每次 2 次。计时仅覆盖提交，内存计数为进程范围，可能包含并发客户端活动。

## 2026-12-22 HTTP 路由表关联业务值

[登记页面对象](../lib/bindings/xhttp-server/examples/route_values.xl)使用 `HttpRouteTable::<Page>`。表持有业务值，向 XRT 传递编号。查询和捕获访问都返回登记值。容量不足时保留命中信息，未匹配和方法不允许时返回空值。只需要数字编号时使用 `HttpRouter`。

[泛型路由验收](../dev/release-materials/provenance/xrt-http-route-values-20261222.json)在 Windows x64 和 Linux x86_64 虚拟机各通过 12 次 JIT 和 12 次独立运行。测试覆盖弱引用、关闭表、拒绝重复注册、分配失败重试以及回调内关闭。Windows 静态链接中，用 HEAD 回退到 GET 取得对象的中位耗时为 8.49 微秒，另检查一个捕获值为 12.07 微秒。手写 C 使用静态对象分别为 0.15 和 0.24 微秒。两端的静态和动态测试均单独计量查询阶段。

## 2026-12-22 检查 HTTP 原始路径与允许的方法

[检查外部路径](../lib/bindings/xhttp-server/examples/route_input.xl)使用 `HttpRoute.tryLookupBytes` 直接判断原始路径。单个模板或路径格式错误返回错误状态，合法路径未命中、容量不足均有各自的状态。访问方法列表时用 `matches` 按下标直接比较，回调结束后视图失效。

[路径验收](../dev/release-materials/provenance/xrt-http-route-input-20261222.json)在 Windows x64 与 Linux x86_64 虚拟机各完成 12 次 JIT、12 次独立运行，覆盖格式、回调异常、分配失败后重试和关闭路由。Windows 静态链接下比较两个方法名的分配从 2 次降为 0 次，中位耗时从 9.08 微秒降至 4.95 微秒。手写 C 为 0.13 微秒。

## 2026-12-22 观察 XWORK 智能体事件

[读取实时事件与用量](../lib/bindings/xwork/examples/agent_events.xl)演示通过 `Agent.openObserved` 创建智能体。已有运行时和定义时使用 `openObservedWithRuntime`。两者均支持可选取消令牌。观察器返回假可以取消本次运行。事件只在当前回调有效，带观察器的智能体拒绝异步启动。回调内不要重入该智能体。

[事件验收](../dev/release-materials/provenance/xrt-work-agent-events-20261222.json)覆盖事件顺序、异常、取消、重入、过期访问、创建失败以及闭包释放。Windows x64 通过 24 次 JIT 和 24 次独立运行，Linux x86_64 虚拟机各通过 12 次。两端各加载 4 个共享模块，每个调用两次再卸载。Windows 静态链接下包含创建和关闭的一次本地回合分配从 38 次增至 43 次，手写 C 为 12 次。6 组分段计数把新增分配定位在创建代理时。XWORK 原生入口计数保持在 198 个。

## 2026-12-22 XWORK 权限检查和工具钩子

[核对资源并观察工具执行](../lib/bindings/xwork/examples/tool_permissions.xl)用 `AgentCallbacks.open` 准备一组可复用回调。权限检查可以交给原有审批规则。执行前拒绝可以拦下工具，执行后拒绝只能标记结果失败。关闭回调组句柄不影响已经创建的代理。

[权限和生命周期验收](../dev/release-materials/provenance/xrt-work-tool-policy-20261222.json)包含 12 种模拟调用、3 个代理复用一组回调、分配失败、过期访问和最后一次释放。Windows x64 的 JIT 和独立运行各 32 次，Linux x86_64 虚拟机各 12 次，两端各验证 4 次共享模块卸载。XWORK 的 198 项原生映射保持不变，常量增至 136 个。Windows 静态和动态链接下，预先准备回调组后，每回合分配从 43 次降至 38 次，与不观察事件时相同。计时包含会话和智能体的创建、一次本地模型回合和关闭，手写 C 每回合仍只有 12 次分配。

## 2026-12-22 省去已知范围内的 C 整数字面量转换

`c_size(1)`、`c_uint(0)` 等直接传入非负整数字面量的显式转换，若所有目标平台都能容纳该值，编译器会直接生成带目标类型的常量。判断范围不依赖编译器所在机器的长整型宽度。变量、负数表达式、可能越界的数值、浮点、布尔和宽字符等仍走原检查路径。[回归范例](../test/cases/stdlib_native_scalar_literals.xl)检查字面量、异常分支和装箱后的类型。

[标量回归与 HTTP 路由对照](../dev/release-materials/provenance/xrt-c-integer-literals-20261222.json)覆盖 Windows 的 36 个用例及 Linux x86_64 虚拟机的 8 个原生标量用例，均运行 JIT 和独立 AOT。Windows 用新编译器检查源码套件的 742 个文件，75 个分步练习输出与原版一致。两端另测路由值的错误处理和回调内关闭。

Windows 静态链接用同一程序对照 11 组，每组预热后执行 5,000 次。取回路由关联对象的中位耗时从 8.54 微秒降至 5.99 微秒，另检查一个捕获值从 12.72 降至 9.25 微秒。计时包含程序中的断言与参数准备。两条路径的手写 C 对照约为 0.15 和 0.23 微秒，仍有差距。

## 2026-12-22 HTTP 服务的底层监听统计

[监听统计范例](../lib/bindings/xhttp-server/examples/listener_stats.xl)保留一个 `HttpNetworkRef`，在 HTTP 服务与网络引擎退出后检查监听器关闭数量。调用 `retainNetwork()` 取得的是底层 TCP 服务的计数引用。它允许观察地址和统计，不能接管接受队列。只需当前统计值时，调用 `networkStats()` 即可。

[网络引用验收](../dev/release-materials/provenance/xrt-http-network-reference-20261222.json)在 Windows 和 Linux x86_64 虚拟机各运行 12 次 JIT、12 次独立程序和 4 次共享模块调用，检查了模块卸载。测试覆盖内存分配失败后的重试、超出端点范围、关闭后的访问、回调内取引用以及独立释放。Windows 静态链接下重复取引用、读取统计和释放的中位耗时为 10.58 微秒，每次分配两次。直接取统计值为 2.58 微秒，复用引用为 2.24 微秒，两者均无分配。手写 C 对照分别约为 0.37 和 0.16 微秒。

## 2026-12-22 HTTP 请求的传输与工作线程统计

[请求统计范例](../lib/bindings/xhttp-server/examples/request_transport.xl)展示如何在处理请求时采样 TCP 和工作线程统计，等引擎停止后读取结果。流视图与错误视图只能在所属回调内使用。工作线程、TCP 和 TLS 三个入口仍归入受限映射，HTTP 保留传输控制权。

[传输统计验收](../dev/release-materials/provenance/xrt-http-transport-stats-20261222.json)覆盖明文请求、直连和路由 HTTPS、视图失效与模块卸载。Windows 和 Linux x86_64 虚拟机各运行 12 次 JIT、12 次独立程序和 4 次共享模块调用。Windows 静态链接下，先获得视图再读 TCP 和工作线程统计的中位耗时分别为 0.90 和 1.02 微秒，直接读取为 0.49 和 0.63 微秒，手写 C 为 0.30 和 0.42 微秒。各组每次调用的 XRT 分配中位数均为零。

上述测量使用最初的统计类型声明。提交前发现与客户端共同导入会导致类型冲突，已给服务端的 `xnetworkerstats` 增加独立 C 别名 `XL6HttpServerWorkerStats`。结构布局和 xlang 名称不变。修订后再次检查了服务端接口和全部 25 个包的联合导入。

## 2026-12-22 XWORK 智能体级模型和阶段检查

[本地模型](../lib/bindings/xwork/examples/agent_model.xl)演示只给一个代理配置应答。代理模型优先于会话驱动，不修改会话原有绑定。[检查请求和应答](../lib/bindings/xwork/examples/agent_phases.xl)演示读取消息数并限制输入。阶段上下文和从中取得的视图都在本次回调结束时失效。原生释放阶段只负责清理引用。暂未开放替换默认运行循环和改写委派指针。

[模型与阶段验收](../dev/release-materials/provenance/xrt-work-model-phases-20261222.json)包括模型回调失败后丢弃应答、工具调用阶段、恢复等待、历史压缩以及六个回调同时工作。Windows x64 的 JIT 和独立运行各 52 次，Linux x86_64 虚拟机各 20 次，两端各验证 4 次共享模块卸载。Windows 静态链接下，预先准备代理模型后，完整离线回合的分配由 38 次降至 33 次，增加请求和应答检查后仍是 33 次，手写 C 为 12 次。XWORK 共登记 198 个函数、147 个常量、70 个范例和 81 项常规测试。

## 2026-12-22 XWS 发送 NetBytes 区间

[回环范例](../lib/bindings/xws/examples/send_net_bytes.xl)从五个字节中取出三个字节发送，接收方检查中间的零字节。普通和压缩消息、工作线程和异步发送、分片写入和结束共增加十个重载。偏移和最大长度沿用 `NetBytes.toBytes` 的规则。原始数据只在提交时被借用，异步排队和掩码处理可能复制数据。引用发送仍只接受非空 `bytes`。

[NetBytes 验收](../dev/release-materials/provenance/xrt-ws-net-bytes-20261222.json)覆盖区间越界、空消息、内存不足后重试、跨分片 UTF-8、提前关闭 Future 和压缩。Windows 九个用例各运行四种 JIT 与独立程序，Linux x86_64 虚拟机复跑三个相关用例。两端各验证四次共享模块调用和卸载。Windows 静态链接下，先转 `bytes` 再发送的中位耗时为 18.14 微秒，每条分配三次。直接提交为 17.33 微秒，每条分配两次，同一程序中的 C 为 15.69 微秒和两次分配。

## 2026-12-22 为动态库单独构建调用计数版本

原生包构建脚本接受可选的 `--gcov`。只在隔离的测试目录使用这项参数，运行结果不能用作性能对照。默认构建参数保持不变。计数版本使用 GCC 的原子计数，XRUDP 单独关闭内联。构建记录包含 `gcov: true`，整套构建会拒绝混用普通版和计数版报告。

[Windows 构建检查](../dev/release-materials/provenance/xrt-coverage-build-20261222.json)覆盖 37 项工具测试，并以 `nm -u` 检查候选套件的 24 对产物。动态库的目标文件全部引用了计数符号，静态归档均未引用计数符号。XACME 由宿主提供，未改动宿主。

## 2026-12-22 补齐十个包中的 60 个常量

XWORK 与 XLLM-Session 增加版本字符串，XMAIL 补齐长度、行宽和参数分段上限。无分段时 `XMAIL_PARAM_SECTION_NONE` 与本机 `SIZE_MAX` 相同，使用 `~c_size(0)` 表示，以便与第零段区分。XMQTT 增加 WebSocket 连接限制，XWS 与 XWS-Client 增加连接、结果错误码和关闭标志。HTTP 四包补齐正文分片、服务模式、摘要算法标志、调用错误和响应默认值。算法掩码只表示上游定义的位值，默认策略不变。

## 2026-12-22 Windows 安装包联合回归

[安装包回执](../dev/release-materials/provenance/xrt-windows-kit-sweep-20261222.json)对应 25 个包、24 对原生库和使用宿主实现的 XACME。该批次使用整数常量优化后的编译器和补齐公开常量后的独立安装目录。全部 769 个范例文件通过静态检查，包含 759 个程序和 10 个辅助文件。

- 每包三项练习，共 75 项，分别运行 JIT 和独立程序。
- 对其中每包的入门程序另做显式链接检查，包含 25 次动态 JIT、50 次静态或动态独立运行。将同一批入门程序编成 50 个共享模块，每个调用两次，随后验证模块和所选原生依赖已卸载。
- 使用编译输入、归档、可执行文件和共享模块的摘要核对结果。XACME 仅验证宿主实现。原生包的其余范例仍需另行实跑。

## 2026-12-22 WebSocket 关闭状态

[关闭握手范例](../lib/bindings/xws/examples/close_handshake.xl)演示由对端发起关闭，在释放连接后读取两端状态码。连接和回调视图均可调用 `closeStatus()`，快照里只含标志、传输结果和两个状态码。关闭原因字符串仍通过 `withCloseInfo` 读取。判断握手是否完整请检查 `XWS_CONN_CLOSE_CLEAN`。仅凭 TCP 成功结束无法确定收到了对端的关闭帧。

[关闭状态验收](../dev/release-materials/provenance/xrt-ws-close-status-20261222.json)覆盖本端和对端发起的关闭握手、中止、直接断开 TCP 和视图过期。Windows x64 运行 12 次 JIT、12 次独立程序和 4 次共享模块调用。[Linux x86_64 虚拟机复验](../dev/release-materials/provenance/xrt-ws-close-status-linux-20261222.json)另通过 12 次 JIT、12 次独立程序和 4 次共享模块调用，核对快照、回调和 C 对照。Windows 静态链接下按值读取三个字段的中位耗时为 1.42 微秒，无额外堆分配。使用回调读取为 8.68 微秒、两次分配。同一程序中的手写 C 对照约 0.12 微秒。

## 2026-12-22 按名字读取邮件字段

[提取邮件字符集](../lib/bindings/xmail/examples/select_fields.xl)演示如何使用 `HeaderCursor.nameIs` 和 `ParamCursor.nameIs`。匹配时忽略 ASCII 大小写，保留长度边界。分段文件名使用参数的基本名称。两种方法均无需为字段名创建独立字节串。

[邮件游标验收](../dev/release-materials/provenance/xrt-mail-name-match-20261222.json)覆盖重复字段、空字节、带引号的值、分段参数、遍历末尾和过期游标。Windows 和 Linux x86_64 虚拟机各通过 12 次 JIT、12 次独立程序和 4 次共享模块调用。Windows 静态链接下，每轮匹配邮件头和参数各一个，直接匹配耗时中位数为 0.90 微秒，零次分配。对大小写完全一致的输入，先复制再比较为 4.34 微秒、两次分配。手写 C 为 0.19 微秒。

## 2026-12-22 从网络字节块发送 HTTP 原始响应

[两次发送同一段二进制响应](../lib/bindings/xhttp-server/examples/send_prepared_response.xl)使用 `HttpConnection.respondRaw(NetBytes)`。该重载允许指定偏移和长度。在调用内借用网络字节块，返回前由 XRT 复制选定范围。调用者可以继续使用同一个对象。

[网络响应验收](../dev/release-materials/provenance/xrt-http-net-response-20261222.json)覆盖范围裁剪、零字节、空范围、无效标志、分配失败和重试。Windows x64 验证 16 次 JIT、16 次独立运行和 4 次共享模块调用。[Linux x86_64 虚拟机复验](../dev/release-materials/provenance/xrt-http-net-response-linux-20261222.json)另通过 16 次 JIT、16 次独立程序和 4 次共享模块调用，核对二进制响应、范围裁剪和 C 对照。Windows 静态链接下，直接传入网络字节块的提交耗时中位数为 28.21 微秒，先转为普通字节串为 28.86 微秒，手写 C 为 25.84 微秒。对应的进程分配中位数为 4、5、4 次，其中可能包含本机客户端活动。

Windows 源码模式下，HTTPS 用例首次执行没有返回预期输出，原脚本未报告退出码。保留首次日志后，完整复跑和另加的 10 次源码 JIT 均通过。首次异常原因未确定。

## 2026-12-22 复验 HTTP 客户端和服务端共同导入

[升级演练和双平台回归](../dev/release-materials/provenance/xrt-http-worker-alias-20261222.json)使用带服务端工作线程统计别名的绑定。Windows 隔离副本从 218 个全局包迁到 224 个，保留 196 个包，更新 6 个，移除 13 个旧包，增加 19 个，迁移 3 个 Volc 包。匹配工具链通过全部 39 个运行时符号和 24 份原生 SDK 检查，涉及此次升级的 55 节课和 4 对 MQTT、Redis 的 xlang 与 C 范例运行通过。原有的 `xge_shape_ex` 依赖版本差异仍在。

Windows 和 Linux x86_64 虚拟机分别运行 6 个 HTTP 应用的 JIT 和独立程序，另运行 4 个配套 C 范例的 JIT 及各 5 次独立程序。先前在 `stdlib_http_client.xl` 出现的类型冲突未再出现。Linux 验证使用四个 HTTP 包。原有 Windows 运行目录仍需要配套的新版宿主，未将隔离副本安装到 `release/`。

## 2026-12-22 复验带二进制回复范例的 Windows 套件

[全套运行记录](../dev/release-materials/provenance/xrt-reviewed-update-20261222.json)对应修订工作线程类型别名并增加二进制回复范例后的 Windows 候选包。全部 25 个包一起导入通过，772 个文件通过静态检查，其中 762 个独立程序逐一核对了 JIT 和独立运行结果，754 个核对了所属包的静态归档。其余 10 个文件是辅助代码。初次启动误用了缺少输出表的旧版 XJWT 检查脚本，程序尚未执行就已停止。换用与这批范例匹配的检查脚本后完成全量复跑。当前运行目录保持原状。

## 2026-12-22 HTTP 升级后直接发送缓冲区

[明文回显](../lib/bindings/xhttp-server/examples/upgrade_echo.xl)和 [TLS 回显](../lib/bindings/xhttp-server/examples/upgrade_echo_tls.xl)把读入的缓冲区及实际读取量直接传给 `HttpTunnelEvent.send`。也可以给出字节偏移。缓冲区只在调用期间借用，返回值包含状态和实际接收的字节数。TLS 写入可能只接收一部分，后续重试需跳过已发送的前缀。

[回显与发送性能记录](../dev/release-materials/provenance/xrt-http-tunnel-buffer-20261222.json)覆盖范围检查、空尾段、内嵌零字节、关闭后发送和缓冲区复用。Windows 和 Linux x86_64 虚拟机各验证 16 次 JIT、16 次独立运行和 4 次共享模块调用。Windows 静态链接下每次向 TCP 提交 16 字节，直接传缓冲区的耗时中位数为 15.25 微秒，先调用 `toBytes()` 为 16.87 微秒，前一组的手写 C 为 13.28 微秒。直接传入时 XRT 分配中位数由 1 次降到 0 次。底层 TCP 仍会复制内容。

## 2026-12-22 在现有事件循环中轮询 XCRON

[轮询范例](../lib/bindings/xcron/examples/poll_scheduler.xl)演示有任务时读取下一次触发时间、移除任务后轮询空队列，以及同一队列上的零时限等待。原生包的 [验收工具](../tools/check_xcron.py) 从安装目录核对静态归档及编译输入。替换时钟的 C 测试单独使用匹配版本的实现源码。

[调度器验收记录](../dev/release-materials/provenance/xrt-cron-poll-20261222.json)包括 Windows 和 Linux x86_64 虚拟机上的 4 个安装包契约和 12 个范例。轮询范例与调度契约在每个平台另用源码、自动、动态、静态四种配置完成 8 次 JIT 和 8 次独立运行。Windows 另用 GCC 计数，在这组范例里观察到的公开函数由 15 个增至全部 16 个，新增两次 `xcronSchedulerPoll` 调用。计数包含库内转调，不能衡量分支覆盖或桥接开销。

## 2026-12-22 XHTTP 只读同名上传项的长度和标志

[上传统计范例](../lib/bindings/xhttp/examples/upload_sizes.xl)使用 `FormData.findInfo` 遍历同名字段，返回下一次查找的起始位置、长度、标志和状态。字段名可以用文本或原始字节。需要读取正文、文件名或媒体类型时仍使用 `find`，并在使用后关闭正文。

[双平台运行和性能记录](../dev/release-materials/provenance/xrt-http-upload-sizes-20261222.json)包括 Windows 与 Linux x86_64 虚拟机各 8 次 JIT、8 次独立运行和 4 次共享模块调用。Windows 静态链接下，每轮查找两项再确认结束，复用字节键时 `find` 和 `findInfo` 的中位耗时分别为 29.57 和 1.68 微秒，XRT 分配中位数由 10 次降至 0 次。传入字符串字面量为 1.56 微秒、0 次分配，手写 C 约为 0.16 微秒。早期对照把字节字面量放在循环内，每轮额外分配 3 次。

## 2026-12-22 XWS-Server 的版本协商和握手拒绝

[回环范例](../lib/bindings/xws-server/examples/version_required.xl)发送旧版本的请求，在握手错误回调内把原因交给 `Server.reject`，从 426 响应读出支持的协议和版本。契约另检查 405 中的 `Allow` 以及拒绝响应没有成功握手的确认字段。

[双平台记录](../dev/release-materials/provenance/xrt-ws-version-required-20261222.json)包括 Windows 和 Linux x86_64 虚拟机各 8 次 JIT、8 次独立运行与 4 次共享模块调用，并核对卸载。Windows 下这组范例观察到的原生函数从 13 个增至 14 个，包含库内转调。异步升级失败时的回调释放约定仍需单独处理。

## 2026-12-22 XTP 流式通道的暂停与结束

[会话范例](../lib/bindings/xtp/examples/resume_lane.xl)将两帧一次交给接收通道，收下一帧后暂停。用 `resume` 恢复原通道后，从第一次返回的 `Used` 继续投递。当传输层读到流末尾时，用 `finish` 检查残缺的帧。契约另验证错误通道、过期绑定、截断时只通知一次故障且不会交付半帧。

[验收记录](../dev/release-materials/provenance/xrt-tp-lane-resume-20261222.json)包括 Windows x64 的 8 次 JIT、8 次独立运行与 4 次共享模块调用，并核对卸载。[Linux x86_64 虚拟机复验](../dev/release-materials/provenance/xrt-linux-lanes-groups-literals-20261225.json)另通过 8 次 JIT、8 次独立运行及 4 次共享模块调用和卸载。Windows 计数版运行了 27 个范例，其中包括 WebSocket 互操作。观察到的 XTP 函数由 40 个增至 42 个，包含库内转调。

## 2026-12-22 XMAIL 从邮件头到 SMTP DATA

新增[读取主题和消息标识](../lib/bindings/xmail/examples/read_identity.xl)、[规范化正文行尾](../lib/bindings/xmail/examples/normalize_lines.xl)和[准备 SMTP DATA](../lib/bindings/xmail/examples/prepare_data.xl)。三个范例均可离线执行。[限制解析深度](../lib/bindings/xmail/examples/limit_tree.xl)另示范配置合法时，过深的邮件仍会触发限制。

[验收记录](../dev/release-materials/provenance/xrt-mail-wire-examples-20261222.json)包括 Windows x64 的 32 次 JIT、32 次独立运行及 4 次共享模块调用与卸载检查。[Linux x86_64 虚拟机复验](../dev/release-materials/provenance/xrt-mail-wire-examples-linux-20261222.json)另通过 32 次 JIT、32 次独立程序和 4 次共享模块调用，检查输出和卸载。早期统计中 XMAIL 自己的范例触达 80 个公开函数，另有两个只在 XIMAP 与 XSMTP 组中出现。现在单独运行 26 个 XMAIL 范例可观察到全部 89 个函数，含库内转调。

## 2026-12-22 XWS-Client 取出握手响应和连接

[本机回环范例](../lib/bindings/xws-client/examples/inspect_result.xl)使用 URL 同步握手。第一次取出响应后再次读取会得到空值，连接仍可取出。关闭结果后，读取 HTTP 状态码、检查子协议并发送消息。

[验收记录](../dev/release-materials/provenance/xrt-ws-sync-response-20261222.json)覆盖 Windows x64 的 8 次 JIT、8 次独立运行和 4 次共享模块调用及卸载检查，包含 Future 取消和失败分支。[Linux x86_64 虚拟机复验](../dev/release-materials/provenance/xrt-linux-lanes-groups-literals-20261225.json)另通过 8 次 JIT、8 次独立运行及 4 次共享模块调用和卸载。Windows 计数版的 7 个独立范例触达 17 个公开函数，含库内转调。

## 2026-12-22 XRPC 请求收尾、错误与乱序响应

[截止时间](../lib/bindings/xrpc/examples/pending_deadlines.xl)演示到期取出和未到期时清理请求。[错误分派](../lib/bindings/xrpc/examples/dispatch_errors.xl)分别演示将业务错误回复给对端、仅在本地捕获诊断。[批量响应](../lib/bindings/xrpc/examples/duplex_batch_order.xl)用原调用下标查找逆序返回的响应。通知没有响应位置。

[验收记录](../dev/release-materials/provenance/xrt-rpc-dispatch-examples-20261222.json)覆盖 Windows x64 的 32 次 JIT、32 次独立运行和 4 次共享模块调用及卸载检查。此批尚待 Linux 复验。Windows 计数版运行 21 个独立范例，观察到的公开函数从 57 个增加到 63 个，含库内转调。

## 2026-12-22 在同步 C 调用中借用字节字面量

直接写在 `@c_bytes_view` 实参位置的字节字面量可以借用静态数据，传递原始长度，保留内嵌零字节。IR 核对原始调用、参数位置和字面量来源。普通表达式和转换仍按原有方式管理生命周期。此优化没有给原生函数增加跨调用保留视图的权限。

[编译和对照记录](../dev/release-materials/provenance/xrt-byte-view-literals-20261222.json)中，每轮查找两个同名上传字段并确认结束，字节键写在循环内部。Windows 静态链接下，`findInfo` 的 XRT 分配从 3 次降到 0 次，耗时中位数由 5.55 微秒降至 1.54 微秒，手写 C 为 0.16 微秒。返回完整结果的 `find` 从 13 次降至 10 次。这两项仍有时间成本。[Linux x86_64 虚拟机复验](../dev/release-materials/provenance/xrt-linux-lanes-groups-literals-20261225.json)另通过字节视图程序的 C 生成、JIT 和独立运行，以及 8 次上传相关 JIT 和 8 次独立运行。静态与动态查找信息均无 XRT 分配。

第一次完整契约检查在持久化计划断言处失败。直接桥接表仍保存增加七个文件系统操作之前的编号。修复生成器后按枚举名编译，逐项核对 3,715 条声明。两次完整构建分别使用校正编号和枚举名，每次编译 1,530 份源码。O0 和 O2 各拒绝 99 个字节视图变更，持久化计划原断言保留。

后续重复执行发现异步调用后的进程级内存计数会受到其他释放操作影响。原测试在 5 个程序共 400 次运行中触发 14 次断言。隔离诊断记录到同步检查期间分配为零，释放计数却在增加。把精确计数移到启动异步调用之前，所有原有断言和等待结果检查保留。初次调整遗漏了模块宿主所需的入口，已恢复。两个 TCC 独立程序和 GCC 的 O0、O2 程序各重复 500 次，全部通过。

## 2026-12-22 借用字节字面量后的安装包复验

[Windows 隔离复验](../dev/release-materials/provenance/xrt-byte-view-examples-20261222.json)覆盖包含调度轮询、上传统计和版本协商的快照，时间早于追加的 XTP、XMAIL、XWS-Client 和 XRPC 范例。25 个包联合导入和 775 份文件检查通过，包括 10 份辅助代码。765 个程序逐个核对 JIT 输出、独立运行输出与构建输入。757 个程序核对了归档选择，XACME 的 8 个程序使用宿主实现。

## 2026-12-22 XLLM 离线请求和媒体片段

[第 47 至 51 课](../lib/bindings/xllm/README.md#离线检查请求和消息)在本机组装图像和音频、绑定部署名与能力描述、设置可选参数、配对工具结果和保留提供方附加字段。不使用模型密钥或远程推理。

[验收记录](../dev/release-materials/provenance/xrt-llm-offline-fields-20261222.json)覆盖 Windows x64 的 36 次 JIT、36 次独立运行和 4 次共享模块调用及卸载检查。[Linux x86_64 虚拟机复验](../dev/release-materials/provenance/xrt-llm-offline-fields-linux-20261222.json)另通过 36 次 JIT、36 次独立程序和 4 次共享模块调用，核对模型配置与卸载。Windows 计数版单独运行 51 个程序，观察到的 XLLM 函数从 56 个增至全部 71 个，含库内转调。

## 2026-12-22 XLLM-Session 快照和恢复

[第 58 至 61 课](../lib/bindings/xllm-session/README.md#离线检查会话快照和恢复)演示工具返回图片前后对比快照与会话状态、关闭会话后读取预算、停用日志后恢复和超出窗口时降级。压缩计划范例还检查估算用量。

[验收记录](../dev/release-materials/provenance/xrt-session-snapshot-lessons-20261222.json)覆盖 Windows x64 的 36 次 JIT、36 次独立运行和 4 次共享模块调用及卸载检查。此批尚待 Linux 复验。Windows 计数版运行 61 个程序，观察到的独立函数从 84 个增至 97 个，含库内转调。另有 2 个估算函数由 XLLM 提供，在会话库中没有独立计数器。

## 2026-12-22 XWS-Group 回环连接与取消

[4 个回环范例](../lib/bindings/xws-group/README.md#检查成员发送和关闭)演示保留组引用、从快照取回已移除的连接、区分批量完成和单项拒绝、分开取消等待与操作，并在两端检查控制帧和关闭握手。

[验收记录](../dev/release-materials/provenance/xrt-ws-group-lessons-20261222.json)覆盖 Windows x64 的 32 次 JIT、32 次独立运行和 4 次共享模块调用及卸载检查。[Linux x86_64 虚拟机复验](../dev/release-materials/provenance/xrt-linux-lanes-groups-literals-20261225.json)另通过 32 次 JIT、32 次独立运行及 4 次共享模块调用和卸载。Windows 计数版运行 7 个范例，观察到的函数从 19 个增至全部 38 个，含库内转调。

## 2026-12-22 Cookie 快照、字段写入和缓存验证

[6 个新范例和区间命中检查](../lib/bindings/xhttp-policy/README.md#离线检查-cookie-和缓存)使用虚构的站点和固定字段。保留引用后关闭原 CookieJar 句柄，仍可调用域名回调。快照在最后一个句柄关闭后仍然可读。其余范例演示缓冲区复用、分段缓存、移除记录、条件请求和 HEAD 字段更新。

[验收记录](../dev/release-materials/provenance/xrt-policy-cache-lessons-20261222.json)覆盖 Windows x64 的 48 次 JIT、48 次独立运行和 4 次共享模块调用及卸载检查。此批尚待 Linux 复验。Windows 计数版运行 25 个范例，本包观察到的函数从 75 个增至 100 个，含库内转调。另有 15 个函数仅在之前的其他包范例中观察到，本轮未单独复验。

## 2026-12-22 25 个扩展包的 782 个范例复验

[Windows 隔离复验](../dev/release-materials/provenance/xrt-combined-782-20261222.json)使用截至 `2a598e290` 的 25 个扩展包，联合导入和 792 份源文件检查通过，含 10 份辅助代码。782 个程序均核对 JIT 和独立运行输出、构建输入与二进制摘要。774 个程序还核对了静态归档选择，XACME 的 8 个程序使用宿主实现。

## 2026-12-22 XWS-Group 逐项结果按值读取

[GroupOperation.resultStatus](../lib/bindings/xws-group/README.md#按值保存单项结果)只带回状态与错误标记，关闭操作或组之后仍可读。错误详情和连接仍由同步回调借出。测试覆盖等待中、取消、发送成功、同步拒收、下标越界和关闭后访问。

[Windows x64 验收](../dev/release-materials/provenance/xrt-ws-group-status-20261222.json)通过 24 次 JIT、24 次独立运行和 4 次共享模块调用及卸载检查。此批尚待 Linux 复验。静态与动态各测 9 对进程，使用同一独立程序里的手写 C 对照。静态链接下，重复检查两个已完成的槽位，回调、按值读取、C 三种方式的单轮中位数分别是 12.97、1.07、0.17 微秒，XRT 分配为 2、0、0 次。包含实际双端广播时，三者分别是 105.93、87.08、77.53 微秒，分配约 28、24、22 次。对端在计时后逐帧检查。并发构建期间的计时仅作观测，完整发送仍有额外开销。

## 2026-12-22 逐项对照语言映射、ABI 和范例调用

[Windows x64 验收](../dev/release-materials/provenance/xrt-api-evidence-20261222.json)对应 `840188b6c` 的安装包。3,331 个函数声明中，3,275 个有包内静态路径，4 个由其他包提供语言入口，9 个采用等价实现，43 个由宿主提供。ABI 核对还包括 5,204 个字段、117 个回调类型和 87 个回调字段。3,032 个公开常量都经过 JIT 和独立运行验证，另有 3 个函数式宏。

792 个范例中，784 个通过带计数器的动态库运行，XACME 的 8 个程序依赖宿主。重放原始计数后，2,342 个函数在本包范例中有调用，112 个仅在其他包的范例中有调用，832 个计数为零。XACME 的 43 个函数以及 XLLM-Session 共享的 2 个估算函数没有本包计数器。库内转调会计入，不能从计数推导出行为覆盖率、性能或正式交付状态。

### 按函数检查

在仓库根目录使用同一批源码、编译器和 SDK。先通过 `stage_xrt_distribution.py --native-sdk` 生成原生安装包，分别使用 `check_xrt_kit_abi.py --xl` 和 `check_xrt_surfaces.py` 导出完整报告。另用 `check_xrt_calls.py build` 和 `run` 运行全部非宿主范例，保留原始计数。以下命令中的路径对应各次输出。

```sh
python tools/check_xrt_evidence.py --kit kit --abi abi.json --surfaces paths.json --stage instrumented --calls hits --out evidence.json
```

在报告的 `packages` 中按包名查找 `functions`，以原生函数名查询声明、条件宏、语言入口、实现提供方和分包调用次数。例如 `xws` 的 `xrtWsConnAttach` 由 `xws` 提供原生符号，通过 `xws-client` 的 `Client.attachTcp` 调用。未观测、没有独立计数器和只被其他包调用分别记录。工具校验头文件、编译器、清单和范例内容，使用 gcov 在临时目录重读原始记录。不同构建的动态库和静态库分别核对各自摘要。

## 2026-12-22 Windows 配套运行库与旧包迁移

[隔离升级验收](../dev/release-materials/provenance/xrt-coordinated-upgrade-20261222.json)从 218 个包开始，移除 13 个旧包，替换 6 个同名包，增加 19 个包，迁移 3 个依赖方。196 个无关包摘要保持不变。新目录共 224 个包，保留原有的 `xge_shape_ex` 依赖问题。配套运行库满足 39 个运行时符号和 24 个原生包的 SDK 要求。55 个教程、4 对 xlang/C 程序、6 个 HTTP 应用及其 4 个 C 对照通过。

同一批产物与本机此前的运行目录对比，旧运行库缺少 `xl6ForeignNetDeferViewsV1` 和 `xl6NetRefFromBytesV1`，XRT 头文件也不匹配。本次未覆盖正在使用的目录。

## 2026-12-22 HTTP 静态目录复用应用任务池

[共享任务池](../lib/bindings/xhttp-server/README.md#复用应用任务池)为 `HttpStaticMount` 新增文件打开、响应提交和回收接口。挂载对象只在提交时借用标准库任务池，另行保留目录和已受理任务。在应用等待任务池退出前，需要先释放文件、响应和 Future，并在挂载对象上调用 `drain()`。测试让唯一工作线程等待，填满 32 个排队位置，验证拒绝、取消、迟到提交和终态回收。应用任务池还可供另一个挂载对象继续使用。

[Windows x64 验收](../dev/release-materials/provenance/xrt-http-static-pool-20261222.json)通过 28 次 JIT、28 次独立运行、4 次共享模块调用及卸载检查和 43 项工具测试。XHTTP-Server 的 141 个入口复核为完整映射 114、受限 16、等效 8、内部 3。此批尚待 Linux 复验。静态与动态各测 9 对进程，每轮预热后提交 48 次。静态链接下，打开文件的 xlang 和 C 中位耗时分别为 70.47 和 47.54 微秒，XRT 分配为 17 和 12 次。创建范围响应分别为 108.10 和 83.42 微秒，分配为 38 和 34 次。并发构建期间的时间只作参考，两项仍有额外分配。

## 2026-12-22 HTTP 文件任务按值读取大小和状态

[共享任务池示例](../lib/bindings/xhttp-server/examples/share_static_pool.xl)直接使用 `resultSize()` 和 `resultStatus()`。两者只在成功时返回数值。失败或取消、尚未完成的任务仍按原错误通道处理。测试还检查了正常 404 和修改响应副本后的原始状态。

[Windows x64 验收](../dev/release-materials/provenance/xrt-http-future-values-20261222.json)通过 20 次 JIT、20 次独立运行和 4 次共享模块调用及卸载检查。此批尚待 Linux 复验。静态和动态各测 9 对进程，每轮预热后重复 48 次。两种链接下，重复读取已完成任务的数值时 xlang 和 C 的 XRT 分配中位数均为零。包含提交和等待时，文件大小按值读取将 xlang 分配从 17 次降至 15 次，响应状态从 38 次降至 32 次。同样按值读取的 C 对照分别为 12 和 30 次。静态链接下两项按值读取的 xlang 与 C 耗时中位数分别为 56.07 与 51.21 微秒、91.31 与 76.27 微秒。时间受并行构建影响。

## 2026-12-22 XWS-Group 结果读取和 HTTP 缓存范例加入后的全包复验

[Windows 隔离复验](../dev/release-materials/provenance/xrt-combined-792-20261222.json)使用截至 `4ad0a8bed` 的 25 个扩展包，联合导入和 802 份源文件检查通过，含 10 份辅助代码。792 个程序均核对 JIT 和独立运行输出、构建输入与二进制摘要。784 个程序还核对了静态归档选择，XACME 的 8 个程序使用宿主实现。

## 2026-12-22 XWORK 子智能体目录字面量开销

[新增 subagent 对照](../dev/release-materials/provenance/xrt-work-literal-cost-20261222.json)把默认配置下的三个输入字符串直接写在调用位置，同时保留复用字符串和读取完整定义两组。使用相同的 Windows SDK、扩展包和手写 C，每种链接各比较 9 对进程，预热后重复 48 次。

采用静态字符串借用的候选编译器后，字面量路径每轮 XRT 分配从 3 次降到 0 次。静态链接的耗时中位数从 8.46 降至 6.06 微秒，C 为 3.34 微秒。动态链接从 8.53 降至 6.21 微秒，C 为 3.64 微秒。复用字符串路径仍为零分配，读取完整定义仍有 8 次分配。计时受并行构建影响。

## 2026-12-22 XWORK 快照按值查询

[状态回放范例](../lib/bindings/xwork/examples/task_progress.xl)按编号查询任务，并用最后一个事件的任务修订号核对快照。`statusAt`、`statusOf`、`summaryAt` 返回的字段在快照关闭后仍有效，无记录时检查 `ok`。完整记录保留原有用法。两名读者分别保留任务和事件快照，在运行时关闭后查询。

[Windows x64 验收](../dev/release-materials/provenance/xrt-work-snapshot-values-20261222.json)核对上游 198 个入口、148 个常量，包含版本文本。15 项工具测试、24 次 JIT、24 次独立运行和 4 次共享模块调用与卸载检查通过。此批尚待 Linux 复验。每轮分别按位置和编号读取同一任务，再读取对应事件。静态链接下，复用完整记录、按值读取和 C 对照的耗时中位数为 5.47、1.38 和 0.07 微秒，动态链接为 5.25、1.57 和 0.07 微秒。三种方式的 XRT 分配中位数均为零，耗时仍有差距。

## 2026-12-22 C 字符串字面量借用

对直接传入非空 C 字符串参数的字面量，编译器复用带结尾零字节的静态存储。调用仍会检查内部零字节，变量、转换和可空参数沿用原有逻辑。没有更改运行时或 ABI。

[Windows x64 复验](../dev/release-materials/provenance/xrt-cstr-literals-20261222.json)从源码全新构建 1,530 个编译单元，20 项专项检查通过，含 4 项语义拒绝。另核对空串、中文、内嵌零字节、方法调用及四组互操作程序生成的 C、JIT 和各 10 次独立运行。[Linux x86_64 虚拟机复验](../dev/release-materials/provenance/xrt-linux-lanes-groups-literals-20261225.json)另核对 4 个程序的 C 生成、JIT 和独立运行，静态与动态链接各测 6 个文件池场景。Windows 的 XHTTP-Server 静态和动态链接各测 9 对进程，每轮预热后执行 48 次。打开文件并返回句柄的 xlang 分配中位数从 17 降至 16 次，只读大小从 15 降至 14 次。两种 C 对照均为 12 次。

## 2026-12-22 调度器和 HTTP 表单的 Linux 调用计数

[Linux x86_64 虚拟机计数](../dev/release-materials/provenance/xrt-cron-form-counters-linux-20261222.json)使用上传大小查询接入时的源码，核对了 15 个范例的输入与输出。12 个 XCRON 范例触达 16 个公开函数，其中 `xcronSchedulerPoll` 执行两次。3 个 XHTTP 表单范例触达 52 个公开函数，其中 `xrtFormDataFind` 执行三次。各库分别计数，包含库内转调。该结果只说明特定范例实际执行过的函数。

## 2026-12-22 共享任务池和 C 字符串字面量优化后的全包复验

[Windows 隔离复验](../dev/release-materials/provenance/xrt-combined-793-20261222.json)使用截至 `94af6e76b` 的 25 个扩展包，联合导入和 803 份源文件检查通过，含 10 份辅助代码。793 个程序均核对 JIT 和独立运行输出、构建输入与二进制摘要。785 个程序还核对了静态归档选择，XACME 的 8 个程序使用宿主实现。

## 2026-12-22 HTTP 静态站点在回调中复用应用任务池

[共享站点](../lib/bindings/xhttp-server/examples/serve_shared_site.xl)在挂载线程调用 `startShared()` 固定配置，在网络回调里用 `site.serve(pool, connection)` 提交最终响应。也可分别调用 `site.reply(pool, request)` 和 `site.openFile(pool, path)`。挂载对象跟踪已提交任务，停止后立即拒绝新提交，应用仍管理池。测试阻塞文件 Worker，先接收 24 个排队请求再停止入口，恢复后检查正常首页、范围请求、缺失文件和取消。

[Windows x64 验收](../dev/release-materials/provenance/xrt-http-shared-site-20261222.json)包括 40 次 JIT、40 次独立运行、4 次共享模块调用及卸载、44 项工具测试。XHTTP-Server 的 141 个原生入口中 115 个已映射、15 个受限、8 个有等价入口、3 个内部使用。此批尚待 Linux 复验。静态和动态链接各测 9 对进程，每轮预热后执行 48 次。通过站点提交再读取文件大小、响应状态的分配中位数分别为 14 和 32 次，与所属线程直接提交一致。手写 C 分别为 12 和 30 次。静态链接下两种操作的 xlang 与 C 耗时中位数分别为 57.70 与 46.15 微秒、84.44 与 66.00 微秒。计时不包含网络收发。

## 2026-12-22 直接用普通文件准备 HTTP 正文

[多段正文](../lib/bindings/xhttp-server/examples/adopt_file_body.xl)演示从受约束的目录打开文件，经 `HttpFileSource` 直接移交给正文。也支持应用指定路径、整文件和单段。同步打开后在同一文件句柄上读取长度，采用成功后由正文负责异步关闭。仅允许移交专用来源，已有通用异步文件句柄的所有权转移仍未开放，两个采用接口继续计作受限。

[Windows x64 验收](../dev/release-materials/provenance/xrt-http-file-source-20261222.json)通过 28 次 JIT、28 次独立运行、4 次共享模块调用及卸载和 45 项工具测试，另记录打开时 10 个分配失败点。此批尚待 Linux 复验。静态和动态链接各测 9 对进程，每轮预热后执行 48 次。单段和两段的 xlang 分配中位数从经静态文件移交的 17 次降至直接打开的 14 次，C 对照为 9 次。静态链接时两种直接打开的 xlang 与 C 耗时中位数分别为 56.80 与 25.51 微秒、67.96 与 28.09 微秒。计时不含正文读取和等待池退出。

## 2026-12-22 一步生成受目录约束的 HTTP 文件正文

[单段读取](../lib/bindings/xhttp-server/examples/read_root_range.xl)使用 `HttpFileSource.openBody(pool, root, path, offset, length)` 直接生成正文，省略区间可读取整个文件。多段入口为 `openMultipart`。中间来源只在调用期间存在，采用失败时直接关闭。覆盖目录提前关闭、清空区间数组、空文件及越界，单段和多段各核对了 11 个分配失败点。

[Windows x64 验收](../dev/release-materials/provenance/xrt-http-root-bodies-20261222.json)包括 28 次 JIT、28 次独立运行、4 次共享模块调用与卸载和 45 项工具测试。此批尚待 Linux 复验。静态和动态链接各测 9 对进程，预热后每轮执行 48 次。单段与两段准备的 xlang 分配中位数分别由经静态文件移交的 17 次、经独立文件来源的 14 次降至 11 次，C 均为 9 次。静态链接下一步生成单段、两段的 xlang 与 C 耗时中位数分别为 50.58 与 30.02 微秒、48.24 与 31.84 微秒。不计正文读取和等待任务池退出。

## 2026-12-22 XJWT 离线配置、签发与公钥集

新增[读取默认配置](../lib/bindings/xjwt/examples/use_config_defaults.xl)、[签发两种 HMAC 样本](../lib/bindings/xjwt/examples/sign_hmac_variants.xl)和[按编号选择公钥](../lib/bindings/xjwt/examples/verify_key_set.xl)。最后一个范例只带公开测试数据，在固定时点重放。测试另核对过期、继续使用同一公钥集，以及关闭后读取独立声明。

[Windows x64 验收](../dev/release-materials/provenance/xrt-jwt-offline-lessons-20261222.json)包括 10 个范例和 6 个测试，源码、自动、静态和动态四种配置共 64 次检查、64 次 JIT、64 次独立运行，另有 4 次共享模块调用及卸载。此批尚待 Linux 复验。GCC 计数器在本库范例中观察到的公开函数从 12 个增至 20 个。其余 4 个 PEM 签发函数由仓库内独立测试覆盖。计数包含库内转调。

## 2026-12-22 XOAUTH2 预设、刷新与独立传输

[Google 预设](../lib/bindings/xoauth2/examples/google_login_options.xl)只生成授权地址。[离线刷新](../lib/bindings/xoauth2/examples/refresh_with_callback.xl)在内存中模拟响应，用两种提前量判断是否需要刷新。[独立传输](../lib/bindings/xoauth2/examples/request_over_loopback.xl)在本机临时端口收发，释放传输后仍能读取响应。另有测试确认停止回调并关闭第二份结果后，第一份结果仍独立有效。

[Windows x64 验收](../dev/release-materials/provenance/xrt-oauth-local-lessons-20261222.json)的 11 个范例和 11 个测试在源码、自动、静态和动态四种配置运行。计入本机登录和原生绑定检查后，共 92 次 JIT、91 次独立运行。另有 40 次共享模块调用和 20 次物理卸载。此批尚待 Linux 复验。范例实测触达的公开函数从 21 个增至 26 个，另一个 `xoauth2NonceConsume` 在仓库内的本机登录测试中执行。计数包含库内转调。

## 2026-12-22 共享静态站点、文件来源和直接正文的全包复验

[Windows 隔离复验](../dev/release-materials/provenance/xrt-combined-797-20261222.json)使用截至 `6beb03929` 的 25 个扩展包，联合导入和 807 份源文件检查通过，含 10 份辅助代码。797 个程序均核对 JIT 和独立运行输出、构建输入与二进制摘要。789 个程序还核对了静态归档选择，XACME 的 8 个程序使用宿主实现。

## 2026-12-22 XWORK 文件范围与工具目录

[工作区](../lib/bindings/xwork/examples/workspace_scope.xl)演示文件范围、挂载别名和路径检查。[按来源移除工具](../lib/bindings/xwork/examples/catalog_sources.xl)对照 `builtin` 和 `builtin-explore`，再切换到空的运行时目录。[批量替换](../lib/bindings/xwork/examples/replace_runtime_tools.xl)展示旧快照、新名称、串行组与只读重试配置。原有两课增加了计划注销与子智能体目录代次检查。

[Windows x64 验收](../dev/release-materials/provenance/xrt-work-catalog-lessons-20261222.json)包括 5 个范例和 5 个测试，共 40 次 JIT、40 次独立运行和 4 次共享模块调用及卸载。此批尚待 Linux 复验。本包 74 个范例实测触达 179 个公开函数。相比早期 156 个的记录，增量同时包含任务快照相关改动，计数包括库内转调。

## 2026-12-22 XPOP3 本机回环课程

[清单](../lib/bindings/xpop3/examples/list_local_mailbox.xl)按序号读取大小，用唯一标识核对同一封信。[预览](../lib/bindings/xpop3/examples/preview_local_message.xl)区分空行与结束标记。[流式读取](../lib/bindings/xpop3/examples/stream_local_message.xl)用回调计数，并在退出会话后复查 MIME 树。[撤销](../lib/bindings/xpop3/examples/reset_local_mailbox.xl)只操作本机合成信箱。[取消协商](../lib/bindings/xpop3/examples/cancel_local_auth.xl)保留两次独立回复。

[Windows x64 验收](../dev/release-materials/provenance/xrt-pop-local-lessons-20261222.json)包括 13 个范例、12 个测试和原生绑定拒绝检查，共 102 次 JIT、101 次独立运行、100 次会话适配代码选择核对，另有 4 次共享模块调用及卸载和 40 项工具测试。此批尚待 Linux 复验。本包范例实测触达的公开函数由 18 个增至 47 个，包含库内转调。

## 2026-12-22 XSMTP 本机回复和邮件提交

[多行回复](../lib/bindings/xsmtp/examples/read_local_replies.xl)展示状态行的生命周期。[DATA](../lib/bindings/xsmtp/examples/stream_local_data.xl)和 [BDAT](../lib/bindings/xsmtp/examples/chunk_local_data.xl)由教学服务逐字节核对换行、点转义与块长度。[投递信封](../lib/bindings/xsmtp/examples/submit_local_envelope.xl)验证密送地址进入默认信封，邮件头不包含 Bcc，复用同一封邮件时还可单独指定投递地址。另有[明文限制](../lib/bindings/xsmtp/examples/check_local_policy.xl)和[取消协商](../lib/bindings/xsmtp/examples/cancel_local_auth.xl)两课。

[Windows x64 验收](../dev/release-materials/provenance/xrt-smtp-local-lessons-20261222.json)包括 14 个范例、14 个测试和原生绑定拒绝检查，共 114 次 JIT、113 次独立运行、112 次会话适配代码选择核对，另有 4 次共享模块调用及卸载和 39 项工具测试。此批尚待 Linux 复验。本包范例实测触达的公开函数由 21 个增至 43 个，包含库内转调。

## 2026-12-22 XIMAP 信箱管理、分段读取与压缩

新增 11 个[独立范例](../lib/bindings/ximap/README.md)，均使用本机合成数据。[搜索与标志](../lib/bindings/ximap/examples/search_local_flags.xl)区分 UID 与序号。[分段读取](../lib/bindings/ximap/examples/read_local_literal.xl)展示如何处理零字节、非 UTF-8 数据与续行。[邮件头](../lib/bindings/ximap/examples/stream_local_header.xl)对照一次性读取与回调。另有目录操作、追加、继续提示、能力刷新和[压缩连接](../lib/bindings/ximap/examples/compress_local_session.xl)。

[Windows x64 验收](../dev/release-materials/provenance/xrt-imap-local-lessons-20261222.json)包括 28 个范例、26 个测试和原生绑定拒绝检查，共 218 次 JIT、217 次独立运行、216 次会话适配代码选择核对，另有 4 次共享模块调用及卸载和 39 项工具测试。此批尚待 Linux 复验。本包范例实测触达的公开函数由 51 个增至 101 个，包含库内转调。

## 2026-12-22 803 个程序版本的接口与调用复核

[Windows x64 分包明细](../dev/release-materials/provenance/xrt-api-803-20261222.json)取自 `ae3a945ec`，包括 XJWT 和 XOAUTH2 新课，早于后续的目录和邮件课程。25 包的 3,331 个公开函数均已核对声明、ABI 和静态路径，另核对 3,032 个语言常量。静态路径中 3,275 个为直接或适配入口，9 个为等效实现，4 个共用入口，43 个由宿主提供。

排除 XACME 的 8 个宿主程序后，795 个范例在计数版提供方上运行。2,362 个公开函数在所属包的范例中执行，112 个只在其他包范例中执行，812 个计数为零，45 个没有独立计数器。计数包含库内调用，未覆盖的行为、失败分支、分配及生命周期仍需各自的专项测试。

## 2026-12-22 XIMAP 响应摘要与邮件会话性能

新增 [lastSummary、receiveSummary、nextSummary](../lib/bindings/ximap/examples/inspect_local_status.xl)。三者只返回状态和长度等数值。调用方需要响应内容时，继续使用完整读取接口。出现 literal 要先读取指定字节数，命令完成后要单独检查服务器状态。[回环测试](../lib/bindings/ximap/test/session_summary.xl)覆盖无活动命令、取消令牌借用、非文本字节、片段、拒绝和退出后的值。

[Windows x64 验收及手写 C 对照](../dev/release-materials/provenance/xrt-imap-event-summary-20261222.json)包括 36 次 JIT、36 次独立运行、4 次共享模块调用及卸载和 39 项工具测试。此批尚待 Linux 复验。退出会话并等待教学服务线程结束后，按静态、动态两种链接各测 9 组，每组重复 192 次。每次读取最后响应的 XRT 分配从 1 次降至 0 次。静态下完整读取、摘要、C 对照的热路径中位数依次为 2.267、0.568、0.070 微秒，动态下为 2.264、0.540、0.078 微秒。仍有调用成本。记录同时保留三种邮件客户端的初始配置、认证参数校验及回环请求数据。回环计时受调度影响，进程分配包含对端活动。

## 2026-12-22 XWORK 工具返回值与任务隔离

[保存制品](../lib/bindings/xwork/examples/save_tool_artifact.xl)按工具调用编号找回文件内容。[返回图片](../lib/bindings/xwork/examples/return_tool_image.xl)检验会话关闭后保存的图片字节。[只读子任务](../lib/bindings/xwork/examples/read_only_child.xl)、[历史压缩](../lib/bindings/xwork/examples/compact_history.xl)和[恢复策略](../lib/bindings/xwork/examples/limit_recovery.xl)使用本地回调，分别检查父会话、摘要代次和取消行为。已有范例补充事件保活和 MCP 目录查询。

[Windows x64 验收](../dev/release-materials/provenance/xrt-work-result-lessons-20261222.json)包括 7 个范例和 6 个测试，共 52 次 JIT、52 次独立运行和 4 次共享模块调用及卸载。此批尚待 Linux 复验。此批尚待 Linux 复验。Windows 计数版单独执行全部 79 个范例，观察到 192/198 个公开函数。另用 [MCP 标准输入输出测试](../lib/bindings/xwork/test/mcp/stdio.xl)与仓库内的本机进程核对 11 条消息，补足 6 个函数。合计触达 198 个，包含库内转调，不能据此推断所有行为与性能均已验证。

## 2026-12-22 Windows 合包复验至 829 个程序

[合包验收](../dev/release-materials/provenance/xrt-combined-829-20261222.json)固定在 `8b982ef83`，包含邮件会话和 XWORK 目录范例。联合导入 25 个包成功，829 个程序和 10 个配套文件均通过编译检查。829 个程序分别通过 JIT 和独立程序运行，逐项核对预期输出、编译输入与映像摘要。821 个程序同时核对静态库，另 8 个 XACME 程序使用内置实现。结果来自隔离的 Windows x64 目录，后续新增范例另行记录。

## 2026-12-22 XWS 回环发送与接管

[拆分 UTF-8](../lib/bindings/xws/examples/split_utf8.xl)在续帧到达后再解码。[移交缓冲区](../lib/bindings/xws/examples/move_buffers.xl)和[失败后重试](../lib/bindings/xws/examples/retry_buffer.xl)分别验证接管成功后的别名和发送失败后的原数据。[传输观察](../lib/bindings/xws/examples/watch_transport.xl)、[队列排空](../lib/bindings/xws/examples/drain_queue.xl)和[压缩记录](../lib/bindings/xws/examples/compress_records.xl)在本机对端核对帧。回环辅助源码单列。目录测试改用可同时导入的两个包名，验证联合导入及每个文件的角色。

[Windows x64 验收](../dev/release-materials/provenance/xrt-ws-frame-lessons-20261222.json)覆盖 6 个范例、3 个测试和 25 个工具单测，36 次 JIT、36 次独立运行及 4 次共享模块调用和卸载。此批尚待 Linux 复验。14 个 XWS 范例实测触达 53/68 个函数。将先前记录中源码未变的 XTP、XWS 客户端、服务端及组范例计入后共 63 个。另在压缩、Writer 与 TCP/TLS 接管测试中观察到 5 个，合计 68/68，包含库内转调。

## 2026-12-25 统一手写 C 对照

在含全部原生扩展的隔离 SDK 中运行 [性能对照工具](../tools/check_xrt_bench.py)。可重复指定 `--package` 只测部分包。XACME 使用内置实现，其余包默认分别构建静态和动态独立程序。以 `--linkage static` 或 `--linkage dynamic` 选择单一链接方式。每对进程运行同一映像中的两份实现，相邻两对交换启动顺序。首次调用在场景初始化后测量，另记录随后多次调用的均值。报告保留样本范围及中位数。复核会重新计算原始输出，检查编译器、输入与映像摘要。已有报告可用 [`--verify-only` 只读复核](#2026-12-25-已有-xrt-性能报告的只读复核)。

```powershell
python tools/check_xrt_bench.py --xl SDK/win_x64/xl.exe --out build/xrt-pairs --pairs 7 --warm 128
```

[Windows x64 记录](../dev/release-materials/provenance/xrt-paired-samples-20261225.json)包含 25 个包、49 个映像、96 个场景与链接方式组合，共 1,344 次独立进程运行。67 组预热后的每轮分配与重分配中位数和 C 一致，29 组仍有额外分配。测量期间另有虚拟机构建任务，耗时供定位使用。这些是选定工作负载，不能从中推断整个包零开销。

XHTTP-Client 的首次试验在计时区内比较场景名称，引入了每批 2 次分配。将场景选择和输入准备提前后重新运行全部组合。统计读取两边均为 0 次，打开、排空并释放客户端每轮仍多 2 次。XHTTP 的四个查询字段直接读取比 C 多 21 次，遍历独立快照多 120 次。快照和返回文本允许脱离原始容器，使用时应按实际生命周期选择。

## 2026-12-25 XHTTP 按位置比较查询字段

[按位置匹配](../lib/bindings/xhttp/examples/match_query_fields.xl)演示 `matchesAt` 的文本和字节重载。两参数调用检查裸键，三参数调用要求有等号。比较期间直接读取原容器，按长度处理内嵌零字节，不会把底层地址保留到调用结束后。文本模式校验整个字段，字节模式可比较任意内容。

[Windows x64 验收](../dev/release-materials/provenance/xrt-http-query-matches-20261225.json)包括 20 次 JIT、20 次独立运行和 4 次共享模块调用及卸载。覆盖越界、无效 UTF-8、重复键、裸键、空值、改写以及清空后复用。此批尚待 Linux 复验。

每轮按顺序核对四项，静态链接下读取文本再比较分配 21 次，耗时中位数 23.63 微秒。直接匹配无分配，耗时 2.60 微秒，手写 C 为 0.25 微秒。动态链接下直接匹配也无分配。数据来自各 7 对进程，预热后每个进程执行 128 轮。需要保留文本或在修改原容器时遍历旧内容，仍使用原有读取或快照接口。

## 2026-12-25 XMQTT 复用发布缓冲区

[连续发布范例](../lib/bindings/xmqtt/examples/reuse_publish_frame.xl)先用 `publishFrameSize` 计算字节数，再用 `publishFrameInto` 写入已有缓冲区。两者都可接收文本和不可变字节串。返回的长度只覆盖有效报文，调用方在上一帧使用完后才可覆盖它。保留原有 `publishFrame` 及其返回独立缓冲区的行为。

[Windows x64 验收](../dev/release-materials/provenance/xrt-mqtt-publish-reuse-20261225.json)包括 4 个范例和 4 组测试，24 次 JIT、32 次独立运行、4 次共享模块调用和卸载、41 个工具测试。另核对原生包强制静态 JIT 的拒绝诊断。覆盖短缓冲区、无效主题和标识、内嵌零字节、剩余长度 127 到 128 的编码变化及失败后内容不变。此批尚待 Linux 复验。

对 10 字节 QoS 1 报文，静态链接下每帧独立构造的 XRT 分配中位数为 14 次，手写 C 为 2 次。复用缓冲区时两者都为 0 次，动态链接结果相同。静态链接下 xlang 两种路径耗时中位数分别为 17.98 和 1.54 微秒，C 复用路径为 0.12 微秒。每组使用 7 对进程，预热后各执行 128 次。耗时受同机任务影响。

## 2026-12-25 上游产品目录和增量

[增量核查](../dev/release-materials/provenance/xrt-product-trees-20261225.json)从 `e6823b6d` 比较至 `140bd179`。新目录 `xcp936` 提供独立头文件，没有产品模块清单，不计入原定 25 个包。快照工具继续检查其他新增或缺失的产品目录，11 个工具测试通过。原基线可重现，目标版本 50 个头文件与重新生成的结果逐字节一致。XLLM、XLLM-Session、XWORK 各增加一个函数，另有字段、枚举和宏变化。XWORK ABI 从 10 变为 11。本次仅记录上游差异，语言绑定及验收版本另行记录。

## 2026-12-25 Windows 25 包联合回归

[Windows x64 验收](../dev/release-materials/provenance/xrt-combined-841-20261225.json)固定在 xlang `642bf13b7`、XRT `e6823b6d`。25 个包联合导入成功，841 个程序和 11 个辅助文件均通过编译检查。先从中断前的日志核实 727 条 JIT 及独立程序输出匹配记录，再从剩余 5 个包的独立报告核实 114 条。两组无重叠，已逐个复核 841 个独立程序的编译输入、映像摘要及 833 个静态库选择。另 8 个 XACME 范例采用内置实现。前一组保留逐例通过结论，原始标准输出未写入汇总文件。后续新增的 XMQTT 发布缓冲区及上游变动另行验收。

## 2026-12-25 XRT 三个 AI 包同步至 140bd179

25 个产品的上游清单、声明清单和包锁同步至 `140bd17993ee17779da9618e9357fd234bc01e61`。XLLM、XLLM-Session 和 XWORK 包 ABI 分别为 2、3、11，按依赖顺序一起替换。XLLM 请求与响应增加字段，XLLM-Session 依赖新布局，XWORK 3.12.0 增加字符集检测依赖。其余产品的实现与声明头不变。XACME 和 XMQTT 同步来源标记。

- XLLM 新增 [回放标记识别](../lib/bindings/xllm/examples/replay_history.xl)，覆盖 72 个函数。三个格式前缀含转义引号，检查工具逐字节核对。测试覆盖错误角色、非匹配元数据、64 字节身份标记、超长和内嵌零字节。
- XLLM-Session 增加[独占写入时的检查点判断](../lib/bindings/xllm-session/examples/defer_checkpoint.xl)，覆盖 98 个独立函数。另有 2 个估算函数由 XLLM 共用。测试核对快照路径、追加日志、重写检查点和恢复。
- XWORK 新增 [输出预览](../lib/bindings/xwork/examples/preview_streams.xl)和[进程限额](../lib/bindings/xwork/examples/process_limits.xl)，覆盖 199 个函数。调整可选文件检查的错误清理时机，实测在临时目录中创建新文件和按原 CRLF 覆盖文件。新结构 `ReadRecovery` 的字符串借用周期还需单独适配。

[Windows x64 专项验收](../dev/release-materials/provenance/xrt-ai-upstream-20261225.json)记录 88 个工具测试、84 次 JIT、84 次独立运行、16 次共享模块调用及 8 次物理卸载。会话和工作包的运行使用加入三个公开前缀常量前的同版依赖，三个包均按最终清单重新构建，XLLM 的前缀常量另用源码、原生和共享模块复验。独立范例增至 846 个。此批尚待 Linux 复验。

## 2026-12-25 Windows 25 包 ABI 与语言入口复核

[逐包结果](../dev/release-materials/provenance/xrt-abi-paths-20261225.json)使用 xlang `8d81f75e6` 与 XRT `140bd179` 的独立候选目录。24 个扩展包核对了动态库导出和静态库符号，另有 XACME 内置实现。C 声明核对覆盖 3,334 个函数、5,225 个字段、117 个回调类型和 87 个回调字段。3,040 个常量逐值通过 JIT 和独立程序验证，另有 3 个函数式宏单独计数。

按每个产品的声明分别统计，3,278 项可由调用或引用关系追踪到，9 项由等价实现提供，4 项跨包共用，43 项由内置实现提供。静态分析未发现缺口。这里统计的是声明和调用关系，实际执行范围、性能、Linux 复验和正式安装另记。

## 2026-12-25 XMAIL 按字节定位字段

[收件队列范例](../lib/bindings/xmail/examples/inspect_message.xl)使用 `messageInfo` 和 `messageHeaderInfo` 读取字段数量、正文范围和指定字段的位置。重复查询同一封邮件可用 `MessageView.headerInfo`。这些结果只包含数值。已有的 `header` 仍可取出独立字节串。测试覆盖重复字段、大小写、空值和缺项、折行、二进制正文、损坏的后续字段、限额与关闭后的访问。

[Windows x64 验收](../dev/release-materials/provenance/xrt-mail-message-info-20261225.json)包括 27 个独立范例。源码版 47 次 JIT、47 次独立程序运行，原生版 143 次 JIT、142 次独立程序运行。静态和动态共享模块各调用两次并卸载。42 项工具测试通过。25 包上游清单复核通过，独立范例目录合计 847 个程序。新增范例已加入全量运行清单，Linux 专项待复验。

同一封邮件上，原有的持有视图和复制字段路径每次分别分配 3 次和 5 次。只返回位置和长度的两个路径与手写 C 在静态和动态链接下均为 0 次 XRT 分配和重分配。每种场景各取 7 对样本，每对分别测首次调用和 256 次热调用。静态热调用中位数约为 0.32 和 0.52 微秒，手写 C 约为 0.20 和 0.36 微秒。并行构建会影响计时。

## 2026-12-25 XHTTP-Client 首次调用计量与 TLS 对照

[独立对照结果](../dev/release-materials/provenance/xrt-client-cold-20261225.json)记录 Windows x64 使用同一套提供方的两组实验。旧的单次测试将字符串比较计入分配。提前选择模式后，5 轮普通客户端首次创建的 xlang 计数从 103 降到 101，手写 C 为 99。TLS 从 13 降到 11，手写 C 为 9。变化来自测量范围，本批未改客户端实现。

[成对测量](../lib/bindings/xhttp-client/bench/client_workload.xl)补齐 `open-tls` 场景。普通和 TLS 创建均从第一个客户端开始，只有统计查询需要预先创建客户端。信任上下文在计时前准备，测量期间无需联网。静态和动态各 7 对样本，每对测首次调用和 32 次热调用。两种客户端的创建、读取状态、排空和释放合计每次比分别对应的手写 C 多 2 次 XRT 分配。查询统计数据两边都是 0 次。

## 2026-12-25 Windows 846 个独立范例运行记录

[两套候选的逐包记录](../dev/release-materials/provenance/xrt-combined-846-20261225.json)共用 XRT `140bd179`，均通过联合导入及 857 个文件的编译检查。加入三个 XLLM 公开前缀常量前的候选完成 25 包全部 846 个范例的 JIT 和独立程序运行。逐例核对了实际输出、预期输出、输入清单和独立程序摘要。838 个程序采用静态扩展，8 个 XACME 程序采用内置实现。

按 xlang `8d81f75e6` 的最终包锁重新构建后，另核对 XLLM 52 个、XLLM-Session 62 个、XWORK 81 个和 XMQTT 45 个范例，共 240 个，与前一组重复。该记录未包含后续新增的 XMAIL 和 HTTP 客户端范例。

## 2026-12-25 XHTTP-Client 连接复用和请求方式

[复用连接](../lib/bindings/xhttp-client/examples/reuse_connection.xl)在一次 TCP 连接上先读后写，核对两次请求和一次复用。[重定向](../lib/bindings/xhttp-client/examples/follow_redirect.xl)跟随相对地址并检查最终正文。[二进制提交](../lib/bindings/xhttp-client/examples/send_binary_methods.xl)分别使用同步 POST、PATCH 和异步 PUT，接收端核对包含零字节的正文。[策略对象](../lib/bindings/xhttp-client/examples/retain_client_policy.xl)读取代理设置，在客户端关闭后继续使用 Cookie 容器和缓存。

[Windows 专项验收](../dev/release-materials/provenance/xrt-client-lessons-20261225.json)核对 4 个范例和 2 项契约测试。源码、自动、静态和动态各通过 6 次 JIT 和 6 次独立运行。41 项工具测试通过。随包的 [HTTP 对端](../lib/bindings/xhttp-client/examples/fixtures/http_peer.xl)按辅助文件计数。XHTTP-Client 共有 17 个独立范例，25 包的完整原生目录共 851 个程序和 12 个辅助文件。Linux 待复验。

## 2026-12-25 Windows 旧包迁移复验

[迁移记录](../dev/release-materials/provenance/xrt-upgrade-847-20261225.json)使用 xlang `5b906acf8` 和 XRT `140bd179` 的 847 个独立范例版本，不含后加的 4 个客户端范例。以 `release/win_x64` 为只读输入，隔离目录从 218 包变为 224 包。退役旧包 13 个，替换同名包 6 个，新增 19 个，迁移 `volc.core`、`volc.phone`、`volc.sts`，其余 196 个包逐一比对摘要。原有 `xge_shape_ex` 依赖 `_xge_native` 2.0.0、ABI 1，目录内为 3.0.0、ABI 2，仍需独立处理。

现用 `xl.dll` 缺少 `xl6ForeignNetDeferViewsV1` 与 `xl6NetRefFromBytesV1`，其 `include/xrt.h` 与构建 24 个原生包的 SDK 摘要也不一致。配套候选宿主匹配 39 个运行时符号和 24 个原生 SDK。不要单独覆盖现用扩展包目录。

配套运行树通过 25 包联合导入、55 个课程程序、4 组 xlang 与 C 配套范例及 6 个 HTTP 应用。另有 4 个 HTTP C 程序通过 JIT，独立程序每个运行 5 次。检查了编译输入、输出和静态库选择。正式运行树未改动。

## 2026-12-25 Windows x64 命令行试用包

[本机试用记录](../dev/release-materials/provenance/xrt-trial-851-20261225.json)中的 `evidenceRoot` 与 `archive` 拼接得到 ZIP 的本机路径。归档大小 38,520,563 字节，SHA-256 为 `c486dbef00271cf739c943b40e9031b1cdf2729ad0901348d76d6b820abfd4f1`。请解压到新的可写目录，保留随包的编译器、运行库和头文件。在解压后的 `xlang-xrt25-windows-x64` 目录打开 PowerShell。

```powershell
.\xl.exe run extlibs/xmail/examples/inspect_message.xl
.\xl.exe run extlibs/xhttp-client/examples/reuse_connection.xl
.\xl.exe run extlibs/xwork/examples/process_limits.xl
```

三个程序分别检查邮件字段、两次请求复用一条本机连接、进程输出限制。更多范例见包内 `examples/README.md`。打包前检查通过 851 个程序和 12 个辅助文件，17 个 HTTP 客户端范例通过 JIT 和独立运行。在含中文与空格的目录解压后逐一核对 1,928 个文件，运行上述三个程序，并通过 25 包联合导入的编译检查、JIT 和独立运行。独立程序选中包内全部 24 个静态库，XACME 由宿主提供。该试用包未安装到正式运行树。

## 2026-12-25 Windows 25 包性能对照复验

[104 组热调用结果](../dev/release-materials/provenance/xrt-bench-104-20261225.json)按扩展包、链接方式和操作分别列出手写 C 与 xlang 的耗时、分配与重新分配中位数。版本为 xlang `5b906acf8` 和 XRT `140bd179`。每组启动 7 对进程，分别测首次调用及 128 次热调用。共 49 个独立程序，1,456 次进程运行。XACME 使用宿主内置实现，其余包分别测静态与动态链接。

73 组热调用的分配和重新分配次数中位数一致，31 组 xlang 分配更多。XMAIL 只取报文位置或头字段位置，以及 XMQTT 复用发布缓冲区的路径，两边均为零次分配。XHTTP-Client 打开普通或 TLS 客户端仍多 2 次，XHTTP 直接读取四个查询字段多 21 次，遍历独立快照多 120 次。分配相同也可能有耗时差距，不能据此认定零开销。

中断前保留前 22 包的 94 组结果。XWS-Client、XWS-Group 与 XWS-Server 的 10 组全部重跑。逐一核对输入文件、程序、运行库、原始样本和中位数，排除重复及不完整记录。测试时有其他并发任务，绝对耗时仅供参考。

## 2026-12-25 XHTTP-Client 消息暂停、恢复和重连

[暂停与恢复](../lib/bindings/xhttp-client/examples/pause_sse.xl)在回调里暂停读取，主线程确认第二条消息尚未送达，再恢复会话。[断线重连](../lib/bindings/xhttp-client/examples/reconnect_sse.xl)用本机服务端核对 `Last-Event-ID: 42`。客户端将 5 毫秒重试间隔限制到 20 毫秒，收到 HTTP 204 后停止。

原契约在 5 次静态 JIT 复测中失败 2 次。回调通知主线程后，XRT 仍要等回调成功返回才增加消息计数。原断言可能在计数更新之前失败，暂停中的连接又导致清理超时。修订后在两次回调开始时分别核对已接收 0 条和 1 条，关闭后核对共 2 条。暂停期间仍核对第二条未送达。

[Windows 复验](../dev/release-materials/provenance/xrt-client-sse-20261225.json)覆盖 6 个范例和 2 项契约。源码、自动、静态、动态共通过 32 次 JIT 和 32 次独立运行。另对修订后的契约连续复测 12 次静态 JIT，并对两个新范例和该契约重复运行独立程序 120 次。54 项工具测试通过。XHTTP-Client 增至 19 个独立范例，25 包合计 853 个，另有 12 个辅助文件。Linux 待复验。

## 2026-12-25 Windows x64 试用包更新

[853 个范例的试用包](../dev/release-materials/provenance/xrt-trial-853-20261225.json)包含新增的两个 SSE 程序。将记录里的 `evidenceRoot` 与 `archive` 拼接即可在本机找到 ZIP。文件大小 38,539,109 字节，SHA-256 为 `768370615940b68055c76b4047b4470746b1576730fdc6c49fd4d152899536f7`。

请解压到新的可写目录，进入 `xlang-xrt25-windows-x64-853`，使用随包的编译器。在 PowerShell 中运行下面的程序，预期输出分别为 `resumed 2` 和 `reconnects 1 status 204`。更多练习见包内 `examples/README.md`。

```powershell
.\xl.exe run extlibs/xhttp-client/examples/pause_sse.xl
.\xl.exe run extlibs/xhttp-client/examples/reconnect_sse.xl
```

已在含中文和空格的路径逐项校验全部 1,930 个文件，运行了上述程序、邮件读取、连接复用和进程限额范例。联合导入通过编译检查、JIT 和独立运行，输入清单包含解压目录内的 25 个包清单和 24 个静态库。XACME 使用宿主内置实现。正式运行树保持原状。

## 2026-12-25 按范例恢复 JIT 和独立运行验收

使用 `check_xrt_examples.py --kit` 生成带扩展目录摘要的编译检查目录后，范例工具会在每个程序通过 JIT 和独立运行后立即保存 `passed.json`。即使整组报告尚未生成，也能从已完成的程序继续。下面两条命令演示首次执行和恢复。恢复时用新的输出目录，保留前面的目录。

```sh
python tools/check_xrt_sample_runs.py --stage build/xrt-checked --reviewed --timeout 900 --out build/run1
python tools/check_xrt_sample_runs.py --stage build/xrt-checked --reviewed --timeout 900 --out build/run2 --resume-from build/run1
```

使用相同的编译检查目录和时限。多次中断可重复传入 `--resume-from`，指向各次原始输出。只使用自己保存的本机验收材料。工具先核对编译器和扩展目录，再按程序比对运行脚本、预期输出、输入清单、包清单、静态库与执行文件摘要。缺失、损坏或不匹配的记录会重新运行。新报告用 `reused` 和 `reusedFrom` 区分复用记录及其原始目录。省略恢复参数可全新运行。

[Windows 复验](../dev/release-materials/provenance/xrt-sample-recovery-20261225.json)先运行 8 个 XACME 范例和 3 个 HTTP 客户端练习。扩展到两包全部 27 个范例时复用 11 项，补跑 16 项。再次核对时复用全部 27 项。复用记录不计入新增运行次数。86 项工具测试通过。

## 2026-12-25 Windows 851 个范例逐例复验

[25 包运行记录](../dev/release-materials/provenance/xrt-samples-851-20261225.json)与 [851 个范例的命令行试用包](../dev/release-materials/provenance/xrt-trial-851-20261225.json)共用相同的编译器、运行库和扩展目录摘要。863 个文件通过编译检查，851 个独立程序全部通过 JIT 和独立运行。逐例核对两种运行方式的预期输出、源文件、包清单、构建输入和可执行文件摘要。843 个程序链接相应的静态扩展，另有 8 个 XACME 程序使用宿主内置实现。

其中 XHTTP-Server 一组在应用重启后全部重新执行，仅计入完整的 50 个程序。该批次固定于 `373e52d1a` 的扩展包版本，未计入之后新增的两个 SSE 范例。

## 2026-12-25 XMAIL 分段统计

[汇总 MIME 分段](../lib/bindings/xmail/examples/inspect_multipart.xl)从报文和分隔符直接得到分段数、各段正文总字节数、前言和尾声长度。使用 `messageMultipartInfo`，或对已解析的邮件调用 `message.multipartInfo`。只统计当前层，不解码各段。结果只保存数字，关闭邮件后仍可使用。分段截断、格式错误或超过上限时抛出异常。逐段访问正文仍可用 `multipartCursor`。

[Windows 专项验收](../dev/release-materials/provenance/xrt-mail-multipart-info-20261225.json)核对 89 个上游函数。源码与安装包共通过 194 次 JIT、193 次独立运行，静态和动态共享模块分别调用两次并卸载。43 项工具测试通过。XMAIL 共 28 个独立范例，25 包合计 854 个程序与 12 个辅助文件。

在两段邮件上，创建邮件与游标并数完各段要分配 6 次。新接口同时检查段数、正文、前言和尾声的字节数，静态与动态均未增加 XRT 分配。每种链接方式分别运行 7 对进程，每个进程测首次调用和 256 次热调用。静态热调用中位数为 xlang 0.53 微秒、C 0.38 微秒，动态为 0.51 和 0.36 微秒。测试时有并发任务，计时仅供参考。Linux 新接口待复验。

## 2026-12-25 Windows x64 邮件分段试用包

[试用记录](../dev/release-materials/provenance/xrt-trial-854-20261225.json)中的 `evidenceRoot` 和 `archive` 拼接后得到 ZIP 本机路径。文件大小 38,540,415 字节，SHA-256 为 `7317a98ebb2d48838cbffd68574b033a6a8da4fddb92015d2ae2b10bd35e1757`。请解压到新目录，在 `xlang-xrt25-windows-x64-854` 中运行配套的命令行。不要覆盖已有安装。

```powershell
.\xl.exe run extlibs/xmail/examples/inspect_multipart.xl
```

预期输出为 `parts 2 body bytes 7`。包内 `README.md` 介绍 6 个入门程序，`examples/README.md` 可进入全部 25 个包的范例目录。归档使用 `de51870ed` 的代码，包含 854 个程序和 12 个辅助文件。已在含中文和空格的目录逐项核对 1,931 个文件，运行 6 个入门程序，检查联合导入、JIT、独立运行、25 个清单和 24 个静态库的实际选择。仓库内另将 XMAIL 的 28 条命令和编号对齐。

## 2026-12-25 逐包复核 Windows 试用包与旧包迁移

[隔离升级记录](../dev/release-materials/provenance/xrt-upgrade-854-20261225.json)使用上节试用包的同一组扩展和配套命令行。25 包核对 3,334 个函数声明、5,225 个字段、117 种回调和 3,040 个语言常量。静态路径分类与本页开头一致。XMAIL、XIMAP、XPOP3、XSMTP 合计 84 个范例全部通过 JIT 和独立运行，逐例核实输入与产物摘要。

现有安装的 `xl.dll` 缺少 `xl6ForeignNetDeferViewsV1` 和 `xl6NetRefFromBytesV1`，24 个原生包的 SDK 也不匹配。不要直接复制扩展覆盖原安装。配套宿主通过 39 个符号与 24 个 SDK 检查。隔离目录从 218 包变为 224 包，保留 196 包，迁移 3 个依赖方，替换 6 包，移除 13 个旧包，新增 19 包。原有 `xge_shape_ex` 对 `_xge_native` 的版本冲突单列保留。

25 包联合导入、55 个迁移课程、4 组 MQTT 与 Redis 对照、6 个 HTTP 应用和 4 个 HTTP C 程序均通过。逐项复核 JIT 与独立运行结果，HTTP C 程序各独立运行 5 次。原安装未修改。

## 2026-12-25 Linux XMAIL 报文与头字段位置复验

[Linux x64 离线结果](../dev/release-materials/provenance/xrt-linux-mail-info-20261225.json)与 [Windows 报文位置查询](../dev/release-materials/provenance/xrt-mail-message-info-20261225.json)采用同一批源码。核对 89 项上游声明，3 项契约测试与 2 个范例在源码、自动、静态和动态模式下通过 20 次 JIT 与 20 次独立运行。静态和动态共享模块各调用两次，均确认实际卸载。

在 QEMU 中运行 14 组对照，每组 5 对进程，分别测首次和 64 次热调用。只查报文或头字段位置，xlang 和 C 的分配次数均为零。创建邮件对象、查字段和使用分段游标的热调用仍分别多 3、5、6 次分配。虚拟机耗时不作性能结论。这组使用 27 个 XMAIL 范例的版本，后加的分段统计另行验收。

## 2026-12-25 XMQTT 原生包头文件校验

[原生包复核](../dev/release-materials/provenance/xrt-mqtt-header-20261225.json)发现一次 Linux 验收将源码版本的 `include/xlang_xmqtt.h` 覆盖到了原生包。该文件缺少日志工作线程等模块定义，TCC 在 `xmqttcommitstatus` 处报错。请使用 `tools/stage_xmqtt_native.py` 在空包位生成完整安装包。执行共享模块和 MQTT 安装包检查时，工具会在编译前核对原生头文件，并在混用时提示重建。构建时也会拒绝缺失、重复或已展开的插入位置。

Windows 新建原生包、试用包和保留的 Linux 原生包三者的该头文件逐字节相同。将源码头覆盖到新包副本后，校验按预期拒绝。42 项工具测试通过，Windows 试用包检查 47 个 MQTT 文件，TCP、TLS 和 WebSocket 三个回环程序通过 3 次 JIT 和 9 次独立运行。静态与动态共享模块各调用两次并实际卸载。Linux 混用失败的结果单独保留，不计为通过。

## 2026-12-25 XHTTP 请求头写入失败回滚

[复验记录](../dev/release-materials/provenance/xrt-http-auth-rollback-20261225.json)对应 [请求头回滚测试](../lib/bindings/xhttp/test/client_auth_failures.xl)。源码、静态、动态和插桩运行均复现了旧断言失败。原测试使用短 Bearer 值，XRT 可在 256 字节栈缓冲和已有请求头空间内完成写入，没有触发分配失败。

测试在注入失败之前准备好 576 字节数据，使四种写入都必须先分配临时空间。逐项核对异常、故障触发标志、两项原请求头的数量与内容，并在清除注入后验证重试。修订版和正常写入测试共通过 8 次 JIT 和 8 次独立运行。只更新测试与源码包摘要，试用包无需重装。

## 2026-12-25 Windows 854 个范例全量运行与调用计数

[逐包结果](../dev/release-materials/provenance/xrt-samples-854-20261225.json)与 [Windows 试用包](../dev/release-materials/provenance/xrt-trial-854-20261225.json)的命令行、运行库和扩展目录摘要一致。866 个文件通过检查，其中 854 个独立程序全部通过 JIT 和独立运行，12 个是配套源码。逐例核对输出、源码、清单、构建输入与程序摘要。846 个程序确认链接对应静态库，8 个 XACME 程序使用宿主内置实现。

另对 846 个程序使用动态库重新计数。3,334 项声明中，本包范例触发 2,544 项，只有其他包范例触发 110 项，635 项计数为零，45 项无独立计数器。包含原生库内部调用。XHTTP-Client 的 SSE 暂停、查询暂停状态和恢复各观察到一次。上一批 853 个程序也已分别通过两种运行方式。增加 XMAIL 分段统计范例后，实测能触发的函数集合保持一致。

## 2026-12-25 区分范例和契约测试的原生调用

[分包计数](../dev/release-materials/provenance/xrt-contract-calls-20261225.json)使用上节同一套动态插桩库。教学范例观察到 2,654 项声明，另跑 77 项 XHTTP、21 项 XHTTP-Client 和 5 项 XWS 契约测试，共观察到 899 项，其中新增 254 项。XWORK 的本机 MCP 专项再增加 6 项。按包名与函数名去重后共观察到 2,914 项，375 项计数为零，45 项没有独立计数器。XHTTP 观察到 708/719，XHTTP-Client 87/87，XWS 66/68，XWORK 199/199。计数包括间接调用，不能证明已穷尽行为、生命周期或性能。

以 `check_xrt_calls.py build` 生成的目录为 `$counterKit`，在仓库根目录执行下列命令。各次输出使用新的目录。`--contracts` 只运行上述三包的契约测试，结果保存在 `contracts.json`，不会写入范例的 `report.json`。可加 `--package xws` 只运行一个包。

```powershell
python tools/check_xrt_calls.py run --contracts --xrt $xrt --stage $counterKit --out build/xrt-contract-calls --timeout 900
```

用配套的试用包命令行作为 `$xl` 可单独复验 MCP。第一条命令用 [Python 本地服务](../lib/bindings/xwork/test/mcp/peer.py) 配合 [标准输入输出程序](../lib/bindings/xwork/test/mcp/stdio.xl)，检查发现工具、参数验证、关闭客户端后代理继续调用、按需加载与读取资源。第二条命令运行 [HTTP 回环程序](../lib/bindings/xwork/test/mcp/http.xl)，检查收到一次 401 后刷新授权。两者均在普通包和插桩包分别通过静态与动态的 JIT 和独立运行。

```powershell
python tools/check_xwork_mcp.py --xl $xl --out build/xrt-mcp-stdio
python tools/check_xwork_mcp.py --xl $xl --out build/xrt-mcp-http --http
```

## 2026-12-25 离线范例和接口手册

[生成与验收记录](../dev/release-materials/provenance/xrt-example-browser-20261225.json)中的 `evidenceRoot` 和 `browser.file` 拼接后得到本机 HTML 路径。用浏览器打开，选择扩展包或输入文件名、源码片段、接口名。每个包有 3 个带中文说明的入门范例。可复制命令，在配套 SDK 根目录运行，对照手册的预期输出。12 个辅助文件仅供阅读。切换到“接口”可查导入语句、声明、文件位置和行号。按名称搜索用法可能包含同名项。

本次对照了全部 854 个程序的实际 JIT 和独立运行输出。离线浏览测试覆盖分页、搜索、复制、辅助文件、空结果以及 340 至 1,280 像素的四种窗口宽度。37 项工具测试通过。

对应的 IDE 索引在隔离目录中使用试用包的 25 个扩展、命令行及匹配的开发头文件生成。16,107 条记录的标识唯一，逐条核对 208 个源码或清单文件的行号。按模块签名生成的 25 条导入语句与组合回归程序一致，检查、JIT 和独立运行通过，并核对 24 个静态库。此项只验证索引和组合程序，未打开或更新现有 IDE。

生成手册需要 `check_xrt_examples.py --kit` 生成的编译检查目录及 `ide/tools/refresh_extensions.py` 从相同版本生成的 `commands.json`。选择未使用的输出文件。

```powershell
python tools/xrt_example_browser.py --stage $checked --catalog $commands --platform win_x64 --out build/xrt-examples.html
```

## 2026-12-25 HTTP/1 继续发送、升级和尾字段

[Windows 验收](../dev/release-materials/provenance/xrt-http-wire-20261225.json)覆盖等待 100 Continue 超时后主动发送、协议升级时未消耗输入的所有权、同名尾字段追加与替换，以及正常响应的错误码。把现有 SSE、Retry-After 故障回滚和认证回环测试纳入统一入口。五项程序在源码、自动、静态、动态模式各通过 JIT 和独立运行，共 20 + 20 次。

80 项 XHTTP 动态测试观察到 707 个声明，与同版范例合并后为 719/719。计数包括库内调用，未逐分支验证。此次只修改测试、核验工具和源码包锁定记录。

## 2026-12-25 十个包的动态契约测试

[计数和复验记录](../dev/release-materials/provenance/xrt-contract-suites-20261225.json)把契约测试从 3 个包扩到 10 个包。统一入口复用各包原有的期望输出，按程序核对源码、实际输出和原生计数文件。XHTTP 的新 80 项替代原有 77 项，沿用 XHTTP-Client 21 项与 XWS 5 项，新增 XHTTP-Policy 20 项、XHTTP-Server 43 项、XMQTT 18 项、XRedis 83 项、XRUDP 84 项、XSSH 265 项。工具测试通过 111 项。

Windows 同一组动态库中，846 个范例观察到 2,654 个声明，626 项契约测试新增 544 个，XWORK MCP 再增 6 个。按产品去重合计 3,204 个，包括 XHTTP 的 719 个和 XSSH 的 586 个。另有 85 个计数为零、45 个没有独立计数器。调用计数含内部调用，不表示每个入口的正常与故障路径都已验证。认证和传输专项另计。

```powershell
python tools/check_xrt_calls.py run --contracts --stage $instrumented --xrt $xrt --out $contracts
```

可用 `--package xrudp` 限定到单包，默认使用全部已登记的契约组。测试单独生成 `contracts.json`，保留范例统计的独立口径。

## 2026-12-25 XRUDP 端点控制和关闭后快照

[Windows 结果](../dev/release-materials/provenance/xrt-rudp-controls-20261225.json)中，单工作线程的一对真实回环端点在协商前后及关闭后分别检验六个控制入口。另开流执行停止和重置，验证重复原因、冲突原因和忙碌流的回收结果。默认流停止接收仍能发出五字节报文。发起方收到取消通知，对端收到完整报文。路径探测只验证重复地址，未执行迁移。

端点测试在源码、自动、静态、动态四种模式通过 JIT 与独立运行，四个独立程序各追加 40 次运行。新版 84 项动态契约单独观察到全部 220 个声明，含内部调用。

## 2026-12-25 XRedis 同步调用与回环协议测试

[Windows 结果](../dev/release-materials/provenance/xrt-redis-sync-20261225.json)中，新增 `sync_wire.xl` 用独立线程执行阻塞调用，主线程按字节检查三个回环连接的 RESP2 和 RESP3 报文。覆盖租借连接、共享连接池、ASKING 成功而查询失败、事务和 WATCH 提交、跟踪序号及含零字节的键值。测试包含连接归还和关闭，不依赖外部 Redis 服务。真实服务互操作另行验收。

源码、自动、静态、动态模式的 JIT 与独立程序均通过，四个程序各重复运行 40 次。新版 84 项动态契约新增十个同步入口，单独观察到 213 个声明，与范例合并为 215/215，含内部调用。

## 2026-12-25 XJWT 运行包复验和计量顺序

[Windows 回执](../dev/release-materials/provenance/xrt-jwt-timing-20261225.json)使用当前候选工具链，核对 22 个常量。6 个测试、10 个范例在源码、自动、静态和动态模式各通过检查、JIT 及独立程序，共 64 次 JIT、64 次独立运行。另通过 8 项链接选择测试和静态、动态两个共享消费者的重复调用及卸载。

性能核验现在检查初始调用及后续七轮实际先后顺序，并拒绝越界轮次或负分配计数。源码、静态、动态三种模式的 JIT 与独立程序共生成 24 份日志，按新规则复核了 1,344 个计时、168 个堆计数和 144 个生命周期样本。

每 128 次配置签发，循环外将密钥转换成可空参数的方案比 C 多一次分配，预先准备好该参数后计数一致。每次解析并关闭公钥多两次分配，回到调用方时这两次分配都已释放。复用公钥、公钥集的热循环计数与 C 相同。计时受并行任务影响，以上结果不代表整体零开销。

## 2026-12-25 全套动态调用联合复验

[逐包统计与原始证据索引](../dev/release-materials/provenance/xrt-workloads-20261225.json)所列 Windows 结果从同一组 24 个计数库读取。重新运行 10 个包的 627 项契约，以及 XJWT、XOAUTH2、XMQTT 传输、XMQTT 存储、XWORK MCP 标准输入输出和 HTTP 六组专项。重新校验 846 个动态范例的原始计数与输出。按包和声明名去重，范例观察到 2,654 项，契约新增 560 项，专项新增 66 项。

3,334 项声明中，观察到 3,280 项。余下 9 个独立计数为零的入口均有等价实现，分别为 XHTTP-Server 路由和中间件 8 个、XMQTT 会话重置 1 个。其余 45 项无独立计数，其中 XACME 43 项由宿主提供，XLLM-Session 2 项使用 XLLM 的实现。计数包括内部调用，未检验所有分支。116 项工具测试通过。

以下命令复用已生成的完整 SDK、ABI、语言入口、计数库及范例记录。每次使用新的契约目录、专项目录及联合报告文件。报告为每条声明保留触发它的范例包、契约组和专项组。

```powershell
python tools/check_xrt_calls.py run --contracts --stage $instrumented --xrt $xrt --out $contracts --timeout 900
python tools/check_xrt_workloads.py run --stage $instrumented --out $suites --timeout 900
python tools/check_xrt_workloads.py join --stage $instrumented --kit $kit --abi $abi --surfaces $paths --calls $hits --contracts $contracts --suites $suites --out $union --timeout 900
```

需要同时核对 XACME 时，参阅[宿主与动态库的联合核验](#2026-12-27-联合核对宿主与动态库调用记录)。

## 2026-12-25 扩展包的编辑器补全

在 XCRON 的 `describe_local.xl` 中把 `crontab.isValid` 删到 `crontab.is`，旧服务把 `is` 当作关键字，无法补全。现在仅在光标查询时识别 `.` 和 `?.` 后面的关键字前缀。选择 `isValid` 恰好替换两个字符。普通代码的语法与错误诊断保持原样。

[Windows 编辑器核验](../dev/release-materials/provenance/xrt-editor-cursors-20261225.json)从每个包各取一个范例，通过实际语言服务核对诊断、悬停、定义跳转、签名、原名及两字符前缀的补全，再应用编辑并复查定义。25 个包、6 组 156 项语言服务测试和 49 项编译器光标测试通过。编译器用例覆盖对象成员，导入别名补全由语言服务验证。命令行 `--completion-at` 仍不能单独补全这类模块别名。

候选编译器检查了 854 个程序和 12 个辅助文件。25 包合并导入、定时规则和邮件分段范例的 JIT 与独立程序输出一致。配套 IDE 通过 C 和 xlang 输入、删除、撤销、中文输入法及焦点测试，在隐藏窗口中分别打开两个范例。为比较版本并保护现有安装，使用独立候选目录，沿用根运行包的 XGE 库和匹配的 SDK。此前的命令行压缩包保持不变。

原生全套测试在 `#doc` 多函数增量解析时中止。还原旧版解析器适配代码也能复现。另有两项光标相关测试在新旧版本均因文档块失败，单独处理。

使用对应版本的语言服务、含 25 包的完整候选目录及其命令目录复验，输出路径应为运行目录外的新目录。

```powershell
python tools/check_xrt_editor.py --server $server --runtime $runtime --catalog $catalog --out $evidence
```

## 2026-12-25 Linux 与 Windows 的 104 组分配对照

[Linux 原始样本索引和逐项结果](../dev/release-materials/provenance/xrt-linux-bench-104-20261225.json)对应 XRT `140bd179`、853 个独立程序和 12 个辅助文件的候选 SDK。Linux 使用 QEMU TCG，关闭外部网络。重新核对安装目录、25 个包、49 个程序的输入记录及各组样本。41 项工具测试通过。每组交替启动 5 对进程，各测首次调用和 32 次热调用，共 1,040 个进程。XACME 使用内置实现，其他 24 个包分别测试静态和动态链接。

与 [Windows 对照](../dev/release-materials/provenance/xrt-bench-104-20261225.json)逐项核对了基准程序和手写 C 文件的散列，并从两端的原始进程输出重算中位数。104 组热调用在两端的分类一致。73 组的分配和重新分配计数相同，另 31 组中 xlang 有额外分配，涉及 12 个包。两端的运行环境和循环次数不同，不能直接比较耗时。

其中 100 组的绝对计数也相同。XHTTP-Client 创建操作在 Windows 上每次分配 99/101 次，Linux 上为 1,032/1,034 次，顺序均为 C、xlang。静态和动态方式均相差两次。XWS-Server 分发的两组差值随样本而变化。结果尚不足以认定零桥接开销，不含后来增加的 XMAIL 分段查询。

## 2026-12-25 Linux 复验 XWORK 快照按值查询

[Linux x86_64 验收](../dev/release-materials/provenance/xrt-linux-work-snapshot-20261225.json)对应[此前的 Windows 批次](#2026-12-22-xwork-快照按值查询)，上游为 `e6823b6d`。三个契约和三个范例在源码、自动、静态及动态模式均通过，共 24 次 JIT 和 24 次独立程序。任务和事件快照在运行时关闭后仍可由独立读者查询。静态、动态两个共享消费者各调用两次，再检查实际卸载。

五种操作分别测了静态和动态链接。每组交替运行 5 对进程。快照复用记录和按值读取均未产生额外分配。子智能体的策略和字面量查询也与 C 一致。读取子智能体完整记录仍比 C 多 8 次分配。该次使用 QEMU，保留原始日志和客体汇总值，未据此评估原生速度。新版 XWORK 增至 199 个声明，仍需按新版单独复验。

## 2026-12-25 编辑器导航故障注入

复验扩展包的光标查询时，Windows MinGW 下两个导航测试在进入故障注入之前超时。测试拦截分配函数时读取了模拟的线程局部计数器，而初始化计数器本身可能调用同一分配函数。现在仅在注入开启时检查计数器，仍按线程排除 XRT 内部申请。

[验证记录](../dev/release-materials/provenance/xrt-nav-faults-20261225.json)覆盖文档块增量解析修改前后的两套分析库。每套分别重建两个测试程序，各按原超时限制运行三次。每次完成 177,093 和 135,775 项断言，覆盖直接分配失败、查询结果、缓存释放及四读者并发。仅修改测试。

## 2026-12-25 Linux 复验 XHTTP-Client 范例与回调

[Linux x86_64 回执](../dev/release-materials/provenance/xrt-linux-client-lessons-20261225.json)核对六个教学程序和四个契约，包含 SSE 暂停和重连、回调异常、取消、分配失败后的回滚，以及连接复用、重定向、二进制请求、Cookie 和缓存。源码、自动、静态和动态方式共通过 40 次 JIT 与 40 次独立运行，未计入另外三次静态 JIT 预检。全部使用回环或离线数据。

XHTTP、XHTTP-Policy 和 XHTTP-Client 的三个静态库、三个动态库与 Linux 853 个范例候选包中的文件逐一匹配。按 5 对进程、16 轮热调用复测，开启客户端及使用预备 TLS 上下文开启客户端均比手写 C 多两次分配。读取统计没有分配。

## 2026-12-25 文档块与扩展包增量解析

语言服务收到包含 `#doc` 的源码时，先让共享预处理器核对输入。仅当新旧两份源码在预处理前后各自逐字节不变，才允许按函数复用解析结果。遇到命令行宏、条件分支、其他指令或会展开的内置名称时保留整文件解析。单函数、多函数和导入模块的缓存使用相同条件。加入了 `#define`、`#if`、`__LINE__` 与文档块混用的回归测试。

[Windows 验证记录](../dev/release-materials/provenance/xrt-editor-documents-20261225.json)覆盖 25 个扩展包的编辑检查、156 项语言服务协议测试，以及配套 IDE 的输入、撤销、中文输入法、焦点和隐藏窗口检查。此前三个文档块用例均已通过。

原生测试分批完成 249 项。首次命令通过 45 项，随后沿用同批对象继续验证，另有 202 项通过。使用[修正后的分配拦截](#2026-12-25-编辑器导航故障注入)重建两个导航测试后也通过。仅 `analysis_ir_persistent_test` 需要放宽本次执行的等待时间，耗时 36.89 秒。默认 30 秒限制下两次超时，保留了原始失败报告和仓库的默认设置。

## 2026-12-25 Windows x64 本机 IDE 试用

[本机验收记录](../dev/release-materials/provenance/xrt-desktop-trial-20261225.json)的 `preview.root` 指向独立试用目录。打开其中的 `README.md` 查看启动方式，`lessons` 内有 25 个可编辑范例和 WebSocket 所用的辅助模块。离线手册为 `xrt25-854.html`。运行目录是 `release/win_x64`，带本次修复后的编译器、IDE、语言服务、命令目录及全部 25 个包。使用本机字体，仅供本机验证。为保护现有安装和比较版本，未替换仓库中的运行目录。

在试用目录打开 PowerShell，可运行邮件分段范例。终端应显示 `parts 2 body bytes 7`。

```powershell
.\release\win_x64\xlang_ide.exe --no-session --settings "$PWD\preview-settings.json" --open-file "$PWD\lessons\xmail\inspect_multipart.xl"
```

配套编译器已检查全部 866 个文件。854 个独立程序的 JIT、独立编译与运行均通过，输出与预期一致。重新核对每个程序的输入清单与可执行文件散列，846 个使用对应的静态库，其余 8 个使用内置的 XACME。

25 个包各选一个程序，通过实际 IDE 的“运行当前文件”任务。每次检查目标文件、编译与执行状态、退出码和截图。使用相邻工具链，禁用会话恢复，设置和工作副本位于独立目录。另行验证公共后缀回调和带文档块的定时任务，两个程序均通过 Windows 命令行和 IDE。定时任务用例对比了 Windows 与 Linux 的宏展开，未在 Linux 上执行。

在仓库根目录执行以下命令可复验。将 `$runtime` 设为试用目录里的 `release/win_x64`，输出目录使用运行包以外的新路径。

```powershell
python tools/check_xrt_editor.py --runtime $runtime --server "$runtime/xlangs.exe" --catalog "$runtime/data/commands.json" --out $editorOut
python tools/check_xrt_desktop.py --runtime $runtime --out $desktopOut
```

## 2026-12-25 Windows x64 命令行试用包第二版

[本机试用包记录](../dev/release-materials/provenance/xrt-trial-854-r2-20261225.json)的 `archive` 指向 `xlang-xrt25-windows-x64-854-r2.zip`。解压到新的可写目录，在 `xl.exe` 所在目录打开 PowerShell。打开同目录的 `xrt25-854.html` 可离线查阅 25 个包的范例和接口。

```powershell
.\xl.exe run extlibs/xhttp-policy/examples/public_suffix.xl
.\xl.exe run extlibs/xmail/examples/inspect_multipart.xl
```

第一条验证 CookieJar 的公共后缀回调，输出 `public suffix rejected`。第二条读取 MIME 邮件，输出 `parts 2 body bytes 7`。

逐项比对了压缩包与解压后的 1,932 个文件。与首版相比，1,929 个文件内容一致，替换编译器和说明，增加离线手册。编译器与本机 IDE 试用目录配套，修复了 `rule.is` 和 `cfg?.in` 的对象成员补全。该压缩包仅含命令行工具及配套材料。

在带中文和空格的解压路径中运行 8 个范例，逐个核对输出。另以单个程序导入 25 个包，核对 24 个静态库和内置的 XACME，JIT 和独立程序均输出 `xrt import check`。两项对象成员补全查询均通过。另行复核上游版本和 214 项 XRT 工具测试。

## 2026-12-25 XHTTP 快照交替读取文本和字节

[混合字段范例](../lib/bindings/xhttp/examples/query_mixed_fields.xl)把 `title=hot+tea` 读成文本，按字节保留 `data=%00%FF`，随后用 `for` 读取没有等号的 `preview`。三种读法共用一个游标。无效 UTF-8 或分配失败时仍可重读原字段，已返回的内容可以在快照关闭后继续使用。

[Windows 复验记录](../dev/release-materials/provenance/xrt-http-query-cursor-20261225.json)覆盖源码、自动、静态、动态四种方式下的三个契约测试和五个范例，共 32 次 JIT 和 32 次独立运行。静态和动态共享消费者各调用两次后卸载。新版目录新增两个方法，语言服务在两处调用上验证了悬停、补全编辑、定义、签名和诊断。214 项工具测试通过。

同一组四个字段使用同一份手写 C 对照。每种链接方式、每种读法各交替启动 7 对进程，分别记录首次和随后 256 次调用。下表列每轮热调用的 XRT 分配次数，两种链接方式相同。

| 原容器或独立副本 | 读法 | 手写 C | xlang |
| --- | --- | ---: | ---: |
| 原容器 | 逐项取文本比较 | 0 | 21 |
| 原容器 | 按位置直接匹配 | 0 | 0 |
| 独立快照 | 迭代得到字段对象 | 3 | 123 |
| 独立快照 | 游标 `nextText()` | 3 | 42 |
| 独立副本 | `clone()` 后按位置取文本 | 3 | 26 |
| 独立副本 | `clone()` 后按位置直接匹配 | 3 | 5 |

使用新游标可以保留顺序读取和失败重试，省去构造每个字段对象的成本。只需核对已知键值时，可使用 `matchesAt`。这些读法返回的内容不同。手写 C 在快照生命周期内直接比较字段，未复制出独立字符串。Linux 复验仍在排队，第二版命令行试用包保留原来的 854 个程序。

## 2026-12-25 Windows x64 试用 855 个范例

[本机试用记录](../dev/release-materials/provenance/xrt-trial-855-20261225.json)中 `archive` 是独立命令行压缩包，`preview.root` 是本机 IDE 试用目录，`offline.path` 是可单独打开的离线手册。三个入口使用同一组扩展源码。本机 IDE 使用本机字体，限定在此机器上试用。旧版本的压缩包、试用目录和仓库运行目录均保留。

将 `xlang-xrt25-windows-x64-855.zip` 解压到新目录后，进入 `xl.exe` 所在目录。以下命令输出 `hot tea`、`data bytes 2`、`preview false` 三行。

```powershell
.\xl.exe run extlibs/xhttp/examples/query_mixed_fields.xl
```

也可以在 IDE 试用目录打开 PowerShell，启动独立设置的 IDE。按运行按钮验证同一个程序。

```powershell
.\release\win_x64\xlang_ide.exe --no-session --settings "$PWD\preview-settings.json" --open-file "$PWD\lessons\xhttp\query_mixed_fields.xl"
```

- 855 个独立程序和 12 个辅助文件全部通过编译检查。XHTTP 的 92 个程序均通过 JIT、独立编译和运行，逐一核对输出、编译输入和静态库。其他 24 包的逐例运行另行记录。
- 比对压缩包与带中文和空格的解压目录，共 1,933 个文件。解压后验证九个范例、两项补全和同时导入全部扩展的程序，确认静态链接 24 个包并使用内置 XACME。
- 本机 IDE 包含 27 个可编辑范例和一个辅助文件。25 包各选一处调用，通过语言服务验证并由 IDE 打开、编译和运行。另在 IDE 中运行公共后缀回调和混合查询字段两个范例。
- 离线手册含 16,109 条接口记录。浏览器断网运行，检查查询、接口到范例的跳转、复制、辅助源码、空结果和四种窗口宽度。

## 2026-12-25 分开核对扩展清单和静态库清单

[归档复核](../dev/release-materials/provenance/xrt-portable-index-20261225.json)覆盖 Linux 的 853 个程序候选目录，以及 Windows 的 854 和 855 个程序试用包。三个归档各有 25 份顶层包清单和 24 份静态变体清单。只计文件名会把静态变体再次算成扩展包。XACME 使用宿主内置实现。

`tools/check_xrt_portable.py` 在 ZIP 和 tar 归档中逐项读取 `extlibs/` 和 `examples/`，重算候选目录摘要，再核对清单、平台和静动态文件散列。包名清单、变体路径、静态库内容或目标平台不匹配均会报错。命令行宿主、许可文件和实际运行结果另行验收。

下面的 PowerShell 命令在仓库根目录运行。`$archive` 是压缩包路径，`$kitReport` 是相应构建目录的 `report.json`。使用 Linux 候选归档时，将前缀改为 `kit/runtime`，平台改为 `linux_x64`。

```powershell
$kit = Get-Content -Raw -LiteralPath $kitReport | ConvertFrom-Json
python tools/check_xrt_portable.py --archive $archive --prefix xlang-xrt25-windows-x64-855 --platform win_x64 --runtime-sha256 $kit.runtimeSha256
```

## 2026-12-25 Windows 855 个范例版升级复验

[隔离迁移记录](../dev/release-materials/provenance/xrt-upgrade-855-20261225.json)对应[新版 Windows 试用目录](#2026-12-25-windows-x64-试用-855-个范例)。以当前本机安装的 218 个包为起点，保留 196 个，迁移三个火山引擎包，替换 6 个，移除 13 个旧名称，新增 19 个，得到 224 个。以上变动均在外部验证目录内。已复核原运行目录的扩展库与范例摘要未变。原有的 `xge_shape_ex` 要求 `_xge_native` ABI 1，现有依赖提供 ABI 2，这项冲突仍保留。

当前安装的宿主缺少 `xl6ForeignNetDeferViewsV1` 和 `xl6NetRefFromBytesV1`，24 个原生 SDK 也与这次候选不匹配。请从独立试用目录运行，避免单独复制 `extlibs` 到原安装。

试用宿主通过 39 个运行时符号和 24 个原生 SDK 检查。一个程序同时导入 25 个扩展包并通过 JIT 和独立运行。55 节迁移课程全部通过，无跳过。另核对四组 MQTT 与 Redis 的 xlang 和 C 程序输出、六个 HTTP 应用及四个 C 程序。未在用户安装上执行替换。

## 2026-12-25 Windows 855 个范例版性能复验

[116 组逐项结果](../dev/release-materials/provenance/xrt-bench-116-20261225.json)覆盖全部 25 个扩展包。XACME 使用内置实现，其他 24 个包分别使用静态和动态链接。49 个对照程序共启动 1,624 个进程。每组交替启动 7 对进程，每进程先记录一次，再连续执行 128 轮。已用原始输出重算结果，核对输入、编译器、扩展包与程序文件。测试期间机器同时承担其他任务，耗时仅供参考。

热调用的分配和重新分配中位数有 77 组与手写 C 相同，39 组仍存在额外分配，涉及 12 个包。与上批共同的 104 组没有一组改变分类，只有 XWS-Server 分发的两组绝对计数略有变化。新增场景中，XHTTP 按位置直接比较与 XMAIL 只取分段统计在两种链接下均没有分配。复制邮件分段仍多 6 次。对照的输入相同，返回独立副本与只比较或查看位置承担的工作量不同。

另用加入调用计数的 XHTTP 动态库单独运行两个范例和两个契约测试。混合查询字段范例中，解析、克隆和清空原容器各一次，`xrtQueryParamsAt` 调用四次，涵盖三个字段和结束检查，原容器及快照各销毁一次。这组计数包括库内调用。计数库未装入试用包。

## 2026-12-25 Windows 855 个程序逐项复验

[25 个包的逐项记录](../dev/release-materials/provenance/xrt-windows-855-20261225.json)对应[Windows x64 试用包](#2026-12-25-windows-x64-试用-855-个范例)。在同一安装目录和编译器下，XHTTP 的 92 个程序与其他 24 包的 763 个程序均通过 JIT 和独立运行，输出与预期一致。847 个程序使用静态库，8 个 XACME 程序使用宿主内置实现。12 个辅助文件仅计入编译检查。

合并两批记录时，用 `check_xrt_sample_runs.py --reviewed` 指定两次 `--resume-from`，复核 855 个检查点的源码、包清单、构建输入和可执行文件摘要，全部匹配。合并过程没有重新运行旧程序，也没有增加执行计数。

相同安装包的 3,334 项函数声明中，3,278 项可追踪至静态调用或引用，9 项采用等价实现，4 项跨包共用，43 项由宿主提供。接口核对还包括 5,225 个字段和 117 种回调。25 个常量检查程序在 JIT 和独立运行时分别核对 3,040 项常量。该统计按包计入共用声明。动态调用覆盖仍以先前的 [854 个程序版本记录](../dev/release-materials/provenance/xrt-workloads-20261225.json)为准。

本次复验范围为 Windows。Linux 的分批结果单独记录。[分配对照](#2026-12-25-windows-855-个范例版性能复验)仍有 39 组测得额外分配，正式运行目录未切换。

## 2026-12-25 Linux 853 个程序编译复验

[Linux 编译检查记录](../dev/release-materials/provenance/xrt-linux-checks-853-20261225.json)使用与 [104 组性能对照](../dev/release-materials/provenance/xrt-linux-bench-104-20261225.json)相同的 Linux x64 候选目录和编译器。QEMU TCG 虚拟机中 853 个独立程序和 12 个辅助文件全部通过 `xl check`，同时导入 25 包的单文件编译检查也已通过。记录保留到检查完成时的日志，核对构建清单、扩展目录、24 个静态库及每个源文件的摘要。

与 [Windows 855 个程序版本](#2026-12-25-windows-855-个程序逐项复验)比较，共有的 865 个源文件内容及分类完全一致。本次 Linux 目录未包含新增的 [XMAIL 分段统计](../lib/bindings/xmail/examples/inspect_multipart.xl)和 [XHTTP 混合字段读取](../lib/bindings/xhttp/examples/query_mixed_fields.xl)。JIT、独立程序和新版 Linux 包的结果另行记录。

## 2026-12-25 Linux 五组生命周期与卸载复验

[Linux 逐项记录](../dev/release-materials/provenance/xrt-linux-five-lifetimes-20261225.json)对应 12 月 22 日锁定的 XRT `e6823b6d` 及各自版本的 xlang 源码。使用 QEMU TCG 和本机回环，核对程序、测试输入、提供方、期望输出和 Windows 同批记录。45 个范例及契约程序分别以源码、自动选择、静态和动态四种方式运行，共通过 180 次 JIT、180 次独立运行。

| 包 | 程序数 | 重点行为 | 共享模块用例 |
| --- | ---: | --- | --- |
| XRPC | 8 | 取消、双向批量调用、异常转发 | `dispatch_exceptions` |
| XLLM-Session | 9 | 待处理调用、快照、日志恢复与压缩 | `snapshot` |
| XWS-Group | 6 | 共享数据、部分拒绝、取消与结果快照 | `result_status` |
| XWORK | 13 | 工具返回图像、子任务隔离、阶段与工具目录 | `toolcb_image` |
| XWS | 9 | 拆帧、缓冲区移交、压缩和流控 | `compress_contract` |

每个包另以静态和动态链接分别构建共享模块，每个模块调用两次后检查卸载，合计 20 次调用和 10 次卸载。对照 [Linux 853 个程序候选目录](#2026-12-25-linux-853-个程序编译复验)，XRPC、XWS、XWS-Group 及它们实际加载的依赖库摘要相符。XLLM、XLLM-Session 与 XWORK 的原生库已经更新，旧版相关用例不计入这三个包新版的验收。

## 2026-12-25 XWS-Group 遍历广播结果

[Windows 逐项记录](../dev/release-materials/provenance/xrt-ws-visit-20261225.json)对应[第八个组广播范例](../lib/bindings/xws-group/examples/inspect_results.xl)。`GroupOperation.visitResults` 按提交时的顺序读取当前状态。回调接收下标和只在这一次调用中有效的视图，返回 `false` 可以提前停止。访问数包含停止的那一项。示例复用一次绑定的回调，分别统计部分拒收与全部成功，输出 `1 1` 和 `2 0`。

- 四项契约和七个回环程序以源码、自动选择、静态及动态方式各运行一次，合计 44 次 JIT 和 44 次独立运行。原生部分使用已验证的提供方及新版内联头。检查空组、未完成状态、取消、部分拒绝、异常中断、提前停止、重复读取、前一项视图过期和关闭后拒用。
- 另从源码重建 XWS 和 XWS-Group。25 个包共 868 个文件通过编译检查，四个 WebSocket 包的 36 个范例通过 JIT 和独立运行。新增契约的共享模块按两种方式链接，每个调用两次并验证卸载。全部原生接口路径和常量复验通过。目录新增 `VisitResult` 和 `GroupOperation.visitResults`，语言服务通过定义跳转、悬停、参数提示、补全和编辑后复查。
- 14 组静动态对照共 196 个进程，每个进程先测一次再测 128 次。每轮直接传入函数名，读取一次关闭信息或分别访问两个广播结果，均比手写 C 多两次 XRT 分配。在计时前绑定回调后，两种场景及新接口均没有额外分配。首次绑定的成本不计在内。新接口遍历两项的热调用中位数约 4.9 至 5.0 微秒，手写 C 约 0.14 至 0.15 微秒，并行任务下计时仅供参考。

这批结果不包含新版全部 856 个程序的逐项运行或 Linux 专项。

## 2026-12-25 从离线手册下载完整范例源码

[离线手册验收记录](../dev/release-materials/provenance/xrt-example-downloads-20261225.json)对应 856 个范例。在“范例”页选择程序，点击“下载源码 ZIP”可保存入口与它导入的全部本地源文件。解压时保留目录结构，再用配套的 `xl` 运行入口。下载内容不含编译器和扩展库。展开“查看配套源码”可阅读、复制各文件。辅助文件不单独提供运行命令。

- 761 个程序只需一个源文件，77 个需要两个，18 个需要三个。8 个范例间接导入其他源文件。XHTTP-Server、XLLM-Session 和 XWS-Group 的 Markdown 指南已补上这些链接。
- 逐一检查全部压缩包的文件列表和原始字节。将 95 个多文件范例分别解压到空目录，全部通过 `xl check`。目录间不共享源码。
- 断网浏览器在 1280、820、390、340 像素宽度下验证布局，另测搜索、分页、补全信息对应的接口记录、跳转、复制和下载。从手册下载[组广播统计](../lib/bindings/xws-group/examples/inspect_results.xl)后，用三个文件通过 JIT 和独立程序运行，并核对编译器实际使用的三个输入路径与摘要。

## 2026-12-25 Linux 联合导入和前五包运行

Linux x64 虚拟机中的 853 个程序版已通过 25 包同时导入的检查、JIT、独立编译和运行。核对构建清单中的 990 项输入，含 24 个静态库。XACME 使用宿主提供的入口。XACME 8、XCRON 12、XHTTP 91、XHTTP-Client 19、XHTTP-Policy 25，共 155 个程序的 JIT 和独立运行输出与预期及 Windows 855 个程序版一致。这 155 份入口文件与 Windows 856 个程序版逐字节相同。

另一次 Linux 专项覆盖 XHTTP-Policy 的 7 个范例和 5 个契约测试，四种加载方式共通过 48 次 JIT 和 48 次独立运行。公共后缀回调还通过两种链接方式的共享模块调用和卸载。专项使用 XRT `e6823b6d`，XHTTP 和 XHTTP-Policy 两包的静态库、动态库与上述 853 个程序版哈希一致。专项的编译器库与运行库版本不同，结果单列，未计入逐包运行总数。[构建输入、分组输出和版本记录](../dev/release-materials/provenance/xrt-linux-first-five-20261225.json)。

## 2026-12-25 Windows x64 试用 856 个范例

[试用文件及校验记录](../dev/release-materials/provenance/xrt-trial-856-20261225.json)列出命令行压缩包 `archive`、本机 IDE 目录 `preview.root` 和离线手册 `offline.path`。将 `xlang-xrt25-windows-x64-856.zip` 解压到新目录，在 `xl.exe` 旁打开 PowerShell，运行组广播范例。

```powershell
.\xl.exe run extlibs/xws-group/examples/inspect_results.xl
```

两行输出依次为 `1 1`、`2 0`。要在 IDE 中修改此范例，可在本机 IDE 目录执行以下命令，然后按运行按钮。试用目录保留了本机提供的字体，仅供本机验证。

```powershell
.\release\win_x64\xlang_ide.exe --no-session --settings "$PWD\preview-settings.json" --open-file "$PWD\lessons\xws-group\examples\inspect_results.xl"
```

- 压缩包与全新解压目录中的 1,934 个文件逐一匹配。解压后验证十个范例的 JIT 输出和两处补全，并检查、运行和独立编译运行同时导入 25 包的程序，核对 24 个静态库。XACME 由宿主提供。
- 试用目录包含 28 个可编辑程序和 3 份辅助文件。每个包各选一个范例，通过语言服务检查和 IDE 运行任务。额外验证组广播范例的 IDE 运行任务，并核对 JIT 和独立程序输出。
- 编译器、运行库、头文件和扩展包与 856 个程序的批量检查环境一致。离线手册支持下载单个范例和所需的辅助文件。试用目录、旧版压缩包和正式运行目录相互独立。

## 2026-12-25 核对范例的全部辅助源码

[逐例验收工具](../tools/check_xrt_sample_runs.py)在独立程序运行前和复用旧构建记录时，逐层解析范例引用。它与离线手册共用导入规则，核对编译输入中每份范例源码的路径和内容，包括跨包引用。缺少辅助文件、出现多余的范例源码、重复记录同一路径、读取包目录外的 xlang 源码或哈希不符都会导致验证失败。复用验证失败时会重新构建。

比对 856 份离线源码 ZIP 与真实构建输入，761 份单文件、77 份双文件和 18 份三文件全部一致，其中 21 份需要跨包引用，8 份存在间接引用，两者重叠 6 份。XTP 的 `interop/ws_write.xl` 也保留了子目录。此次比对使用 855 个程序版中 820 个非 WebSocket 范例的输入记录，以及 856 个程序版中 36 个 WebSocket 范例的输入记录，仅验证源文件对应关系。

更新后的工具在 Windows 上重新运行 XWS-Group 全部 8 个范例的 JIT 和独立程序，并再次完整验证、复用这 8 条记录。62 项工具测试通过。[来源与测试记录](../dev/release-materials/provenance/xrt-example-inputs-20261225.json)。

## 2026-12-25 Windows 856 个范例版升级复验

以本机 218 个包为起点，在隔离目录中保留 196 个，迁移三个火山引擎包，替换 6 个，退役 13 个旧名称，新增 19 个，得到 224 个包。前后两次核对原安装的扩展库和范例目录摘要，内容未变。

[试用版宿主](#2026-12-25-windows-x64-试用-856-个范例)通过 39 个运行时符号和 24 个原生 SDK 检查。25 包联合导入通过 JIT 和独立运行，55 节迁移课程全部通过，无跳过。逐项复核四组 MQTT 和 Redis 的 xlang 与 C 输出、六个 HTTP 应用和四个 C 程序。

原安装仍缺少 `xl6ForeignNetDeferViewsV1`、`xl6NetRefFromBytesV1`，24 个原生 SDK 与候选不匹配。保留包 `xge_shape_ex` 要求 `_xge_native` ABI 1，现有依赖提供 ABI 2。继续使用独立的试用目录，未切换正式运行目录。[隔离迁移记录](../dev/release-materials/provenance/xrt-upgrade-856-20261225.json)。

## 2026-12-25 Linux 静态文件任务池与 C 对照

XHTTP-Server 的三个范例和四个契约程序覆盖共享任务池、文件打开、范围响应、排队取消、站点关闭和文件失败回滚。源码、自动选择、静态和动态四种方式共通过 28 次 JIT 和 28 次独立运行。静态与动态两种共享模块各调用两次，确认卸载。逐项核对 [Windows 原记录](../dev/release-materials/provenance/xrt-http-static-pool-20261222.json)的源码、输出和原生库名称。

下表是每轮热调用的 XRT 分配次数中位数，顺序为手写 C、xlang。静态与动态方式结果相同。Linux 每组 5 对进程，每进程热测 16 轮。Windows 每组 9 对进程，每进程热测 48 轮。

| 操作 | Windows | Linux | xlang 额外分配 |
| --- | --- | --- | --- |
| 任务池打开文件 | 12 / 17 | 11 / 16 | 5 |
| 任务池生成 206 响应 | 34 / 38 | 33 / 37 | 4 |

Linux 使用 QEMU 软件模拟，不直接比较两台宿主的耗时。本次专项对应 XRT `e6823b6d`。XHTTP 和 XHTTP-Server 的静态库、动态库均与 Linux 853 个程序版一致，编译器库和运行库不同。结果单列，未计入新版逐例运行。[分组数据和工具链摘要](../dev/release-materials/provenance/xrt-linux-pooled-20261225.json)。

## 2026-12-25 Windows 856 个范例版性能复验

[122 组全包对照和 16 组任务池专项](../dev/release-materials/provenance/xrt-bench-122-20261225.json)分别保留原始输入和计量结果的摘要。两套验证使用[当前试用版](#2026-12-25-windows-x64-试用-856-个范例)的扩展包和工具链，在 Windows x64 本机执行。

全包对照覆盖 25 个扩展包。XACME 使用内置入口，其余 24 包使用静态和动态链接。49 个对照程序共启动 1,708 个进程。每组运行 7 对进程，各先测一次，再连续执行 128 轮。逐组从进程原始输出重算后，83 组的 XRT 分配和重新分配次数中位数与 C 一致，39 组仍有额外分配。与上一版 116 组相比，新增的 6 组覆盖 XWS 复用回调和 XWS-Group 复用回调、批量遍历，两种链接均未增加分配。复用组在计量前完成绑定，逐次绑定组仍保留。以 XWS-Group 静态链接的批量遍历为例，两端均未分配，手写 C 约为 0.15 微秒，xlang 约为 5.26 微秒。旧组中只有 XWS-Server 的静态与动态回环分发两项分配中位数出现变化，仍有约一次的差值。

另测 XHTTP-Server 任务池的 16 组操作，每组 9 对进程，预热后每进程 48 轮。静态与动态结果相同，以下为单轮 XRT 分配中位数。任务池专项没有重复计入全包的 122 组。

| 需求 | C | xlang | 额外分配 |
| --- | ---: | ---: | ---: |
| 打开文件并取回对象 | 12 | 16 | 4 |
| 构建范围响应并取回对象 | 34 | 38 | 4 |
| 打开文件后只取大小，含共享站点方式 | 12 | 14 | 2 |
| 构建范围响应后只取状态，含共享站点方式 | 30 | 32 | 2 |
| 重复读取已完成任务的大小或状态 | 0 | 0 | 0 |

只需要大小或状态时，可参考[共享任务池范例](../lib/bindings/xhttp-server/examples/share_static_pool.xl)，在等待成功后调用 `resultSize()` 或 `resultStatus()`。读取已完成任务的两组数据不包含提交和等待。上面的数据来自当前 Windows 工具链，[早期任务池对照](#2026-12-25-linux-静态文件任务池与-c-对照)单独保留。

## 2026-12-25 Windows 856 个程序逐项复验

[25 个包的分项结果](../dev/release-materials/provenance/xrt-windows-856-20261225.json)对应 [Windows x64 试用包](#2026-12-25-windows-x64-试用-856-个范例)。完整候选环境通过 856 个程序和 12 个辅助文件的编译检查。856 个程序分别通过 JIT 和独立运行，逐例比对预期输出。848 个程序核对主包的静态归档，8 个 XACME 程序使用宿主内置实现。

同一批编译器、扩展包和安装目录中，先完成 36 个 WebSocket 范例，再运行其余 820 个程序。合并时验证已有构建记录，未重复计算运行次数。更新后的[范例输入检查](#2026-12-25-核对范例的全部辅助源码)已逐一复核本版的 856 份真实构建输入和程序文件。离线手册每份源码 ZIP 的文件清单与内容均和编译记录匹配，包含 95 份多文件范例。

同一套扩展包按产品核对 3,334 项函数声明、5,225 个字段和 117 种回调。3,278 项函数有静态调用或引用路径，9 项为等价实现，4 项跨包共用，43 项由宿主提供。25 个常量程序分别在 JIT 和独立运行时核对 3,040 项常量。以上统计包含共用声明，实际运行中的函数调用覆盖单独验收。

[性能复验](#2026-12-25-windows-856-个范例版性能复验)仍有 39 组额外分配。[升级复验](#2026-12-25-windows-856-个范例版升级复验)仅在隔离目录进行。Linux 按实际版本分批记录。

## 2026-12-25 XMAIL 报文与分段双平台复验

Linux x64 验证了三个范例和三个契约程序，包括报文读取、多段正文、字段查询和失败回滚。源码、自动选择、静态和动态四种方式共通过 24 次 JIT 和 24 次独立运行，输出逐项匹配 [Windows 专项](../dev/release-materials/provenance/xrt-mail-multipart-info-20261225.json)。两种链接下的共享模块各调用两次并卸载。Linux 编译器、运行库和 XMAIL 原生库的摘要与 853 个程序版相同。本次单独使用更新的报文接口与范例。

[两平台对照](../dev/release-materials/provenance/xrt-mail-paired-20261225.json)每个平台各有 8 种操作、两种链接方式，每组 5 对进程，每进程预热后执行 64 轮。Windows 使用 856 个程序版，Linux 使用 QEMU 软件模拟。四种平台与链接组合的每轮 XRT 分配中位数相同。下表只对比分配次数。

| 操作 | C | xlang |
| --- | ---: | ---: |
| 按值查询报文、头字段或分段信息 | 0 | 0 |
| 解析报文并读取头字段数 | 0 | 3 |
| 解析报文并取出头字段名称和值 | 0 | 5 |
| 通过报文对象枚举分段 | 0 | 6 |
| 解析一次后反复取字段，C 借用数据 | 0 | 2.046875 |
| 解析一次后反复取字段，C 同样复制两个结果 | 2 | 2.046875 |

后两组将一次解析的成本摊到 64 次读取中。C 同样复制两个结果时，xlang 在 64 轮内仍多 3 次分配。只需计数或位置时，可参考[分段查询](../lib/bindings/xmail/examples/inspect_multipart.xl)使用 `messageMultipartInfo`。

## 2026-12-25 Linux 前六包 205 个程序复验

Linux x64 模拟环境中，XHTTP-Server 全部 50 个范例通过 JIT 和独立运行。逐项核对预期输出、实际链接的静态库、虚拟机分组报告摘要，以及 Windows 856 个程序版的入口源码与输出。包括目录共享、静态文件响应、服务器发送事件和连接升级等范例。

加上[前五包 155 个程序](#2026-12-25-linux-联合导入和前五包运行)，同一 Linux 853 个程序版累计完成 205 个程序的两种运行检查。[新增 50 个程序的复验记录](../dev/release-materials/provenance/xrt-linux-server-20261225.json)。

## 2026-12-25 XHTTP 按位置查找重复字段

[重复参数范例](../lib/bindings/xhttp/examples/repeated_query_params.xl)新增 `query.indexOf(name, start)` 用法。起点包含在搜索范围内，命中返回字段位置，未命中返回 -1。下次从 `position + 1` 开始。字符串和字节名称都按解码后的字节匹配。查询过程中无需复制键和值，可以直接按位置检查等号。另可用 `get(name, occurrence)` 按出现序号取值。

[Windows 复验](../dev/release-materials/provenance/xrt-query-index-20261225.json)沿用上游 `140bd179`，25 包中仅更新 XHTTP。3 项契约和 5 个程序分别在源码、自动、静态和动态模式通过 32 次 JIT 和 32 次独立编译运行。共享模块两种链接各调用两次并验证卸载。动态计数版本在教学程序和契约中分别观察到 7 次和 36 次 `xrtQueryParamsFind`，包括其他接口内部调用。25 包的 868 个文件均通过编译检查，XHTTP 全部 92 个程序通过 JIT 和独立运行。

11 项场景分别链接静态库和动态库，逐项核对 7 对进程、每轮 256 次热调用。获取字段副本的场景每轮操作有 4 次 XRT 分配，两种位置查找均为 0 次。静态链接的字符串和字节查找中位耗时为 1.25 和 1.45 微秒，动态链接为 1.32 和 1.50 微秒，手写 C 约 0.07 微秒。计数只覆盖 XRT 分配，调用耗时仍有差距。

## 2026-12-25 编辑器中的重载补全与签名选择

[编辑器验收工具](../tools/check_xrt_editor.py)原先要求同名补全项只能有一个，导致合法重载被判为歧义。现在对有重载的成员逐个核对声明位置、替换范围和文本，拒绝遗漏、重复和过时的候选。普通成员仍要求唯一命中。

[Windows 实测](../dev/release-materials/provenance/xrt-editor-overloads-20261225.json)包含 25 个包各一个常规调用，另用重复参数范例分别输入 `query.indexOf("tag", ` 和 `query.indexOf(b"tag", `。两个签名都可见，光标在第二个参数时各自选中正确的重载。补全前后检查、悬浮信息、定义跳转和补全替换均通过。验证目录和 IDE 试用目录的两次实测结果一致。扩展命令目录新增两个条目，共 16,113 项。此次修改只涉及验收工具及测试，语言服务沿用原二进制。

## 2026-12-25 Windows x64 重复参数查找试用版

- [命令行试用包](E:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/index391/trial1/xlang-xrt25-windows-x64-856-query.zip)可解压到新目录，按包内说明调用 `xl.exe`。在含中文和空格的目录中核对 1,934 项文件，抽测 11 个程序并验证 25 包联合导入的 JIT 和独立运行。
- [本机 IDE 试用说明](E:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/index391/preview/README.md)提供 29 个可编辑程序和 3 份辅助源码。25 个包各通过一个 IDE 运行任务，另测了 [重复参数查找](E:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/index391/preview/lessons/xhttp/repeated_query_params.xl)。可在第二次查找时把 `"tag"` 换成 `b"tag"`，观察签名切换。
- [离线手册](E:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/index391/xrt25-856.html)包含 16,113 个扩展声明。逐字节复核 868 份内嵌源码和 856 份下载 ZIP，其中 95 份含多个文件。解压后应保留目录结构，方便导入辅助文件。

[复验记录](../dev/release-materials/provenance/xrt-trial-query-20261225.json)列出相对上一试用包变化的 10 项文件。命令行包和本机 IDE 的扩展包、编译器及配套库一致，均独立于仓库运行目录。此前 856 个范例全量运行的结论仍对应原版。

## 2026-12-25 Linux 前八包 244 个程序复验

基于[前六包的 205 个程序](#2026-12-25-linux-前六包-205-个程序复验)，Linux x64 模拟环境新增 XIMAP 29 个和 XJWT 10 个程序。全部 39 个程序通过 JIT 和独立运行。逐个复核分组日志、报告摘要、静态库和预期输出，覆盖本机邮箱读写、分段、检索、会话压缩、时间窗口和声明读取等用法。

[双平台核对记录](../dev/release-materials/provenance/xrt-linux-imap-jwt-20261225.json)还纳入更新 XHTTP 后的 Windows 试用版。重新核对这 244 个程序的 Windows 构建输入和结果，四种运行结果逐项一致。243 个入口文件字节一致。唯一差异是 `xhttp/repeated_query_params`，Linux 853 个程序版仍使用增加 `indexOf` 之前的代码，不能据此判定 Linux 已验证该接口。

## 2026-12-25 分开检查双平台范例的输出和源码

[范例比对工具](../tools/check_xrt_example_parity.py)读取两侧的 `xl check` 报告、对应的 `extlibs` 目录和逐例运行报告。每侧可提供一个完整报告，或重复传入分包报告。运行报告应由 `check_xrt_sample_runs.py --reviewed` 生成。例如从仓库根目录对比 XIMAP，可将两侧材料分别放在 `win` 和 `linux` 目录后运行以下命令。

```text
python tools/check_xrt_example_parity.py --windows-stage win/checked/report.json --windows-packages win/checked/win_x64/extlibs --windows-run win/runs/report.json --linux-stage linux/checked/report.json --linux-packages linux/checked/linux_x64/extlibs --linux-run linux/runs/report.json --package ximap --out imap-parity.json
```

省略 `--package` 时检查全部 25 包。工具逐项核对已审核的预期输出、两端的 JIT 和独立程序输出、入口及递归导入的范例源码。每侧各自检查静态库、平台和清单。使用新的结果文件名。退出码 0 表示所选程序的输出和范例源码都一致，1 表示存在缺失或源码差异，2 表示输入无效或输出不符合预期。此工具不重新执行程序，也不判定语言绑定或宿主的行为完全一致。

[实际比对](../dev/release-materials/provenance/xrt-example-parity-20261225.json)使用 Windows 856 个程序版与 Linux 853 个程序版。前八包按当前目录应有 245 个程序，其中 244 个两侧输出都正确，243 个连同辅助源码逐字节一致。Linux 比 Windows 少 `xhttp/query_mixed_fields`，且 `xhttp/repeated_query_params` 沿用旧代码。其余七包单独比对时 153 个程序均通过。

## 2026-12-25 重复参数试用版的隔离升级复验

[隔离升级](../dev/release-materials/provenance/xrt-upgrade-query-20261225.json)核对了 25 个包在迁移目录和[新版试用目录](#2026-12-25-windows-x64-重复参数查找试用版)中的文件摘要。升级副本从 218 包变为 224 包，保留 196 包、迁移 3 个依赖方、替换 6 包、移除 13 个旧包、新增 19 包。原安装的范例和扩展包树在复验前后保持一致。

配套宿主匹配 39 个运行时符号和 24 个原生 SDK，联合导入 25 包并核对 24 份静态库。55 个迁移范例通过 JIT 和独立运行且无跳过。MQTT 和 Redis 的 4 对 xlang 与 C 程序输出一致，另核对 6 个 HTTP 范例和 4 个 C 程序。

现有安装缺少 `xl6ForeignNetDeferViewsV1` 和 `xl6NetRefFromBytesV1`，24 个原生 SDK 不匹配。`xge_shape_ex` 仍依赖 `_xge_native` 2.0.0 的 ABI 1，保留目录提供 3.0.0 的 ABI 2。正式运行目录未切换。

## 2026-12-25 动态调用计数前的输入检查

生成计数版后，先用[验收工具](../tools/check_xrt_evidence.py)对照候选包。以下命令中的 `kit` 是发布候选目录，`instrumented` 是 `check_xrt_calls.py build` 的输出目录。

```text
python tools/check_xrt_evidence.py --preflight --kit kit --stage instrumented --out input-check.json
```

预检核对版本、包集合、工具链、计数文件、源码和清单。动态库和静态库分别按自身的清单核对，允许计数版本与普通版本的二进制不同。合并完整报告时仍会复查输入。预检本身不提供运行覆盖率。

[复验记录](../dev/release-materials/provenance/xrt-evidence-preflight-20261225.json)保留了 856 个程序旧版的两次检查。XMAIL 的 `include/xlang_xmail_message.h` 和 `src/message.xl` 换行符不同，预检列出了两个文件。用一致的输入在隔离目录重新构建 XMAIL 后，25 包和 24 个计数版原生库通过。重新合并的报告与修改工具前的结果逐字节相同。848 个程序记录到 2,544 项所属包调用和 110 项仅其他包范例触发的调用，635 项计数为零，45 项无独立计数。计数包括库内调用，未包括契约测试或新增的 `indexOf` 范例代码。

## 2026-12-25 Windows 25 包 128 组性能对照

[复算结果](../dev/release-materials/provenance/xrt-bench-128-20261225.json)使用[重复参数试用版](#2026-12-25-windows-x64-重复参数查找试用版)的扩展目录和工具链。XACME 使用宿主入口，其余 24 包分别采用静态和动态链接。49 个程序共运行 1,792 个进程，每组 7 对，每进程 128 次热调用。87 组的 XRT 分配和重新分配次数中位数与 C 一致，另有 12 个包的 41 组出现额外分配。不能据此推断调用耗时相同或整个包零开销。

本次新增 6 组 XHTTP 重复参数查找。每轮查找两次命中，再确认没有下一项。表中时间为每轮中位数。

| 链接 | 语言路径 | 手写 C 微秒 | xlang 微秒 | XRT 分配次数 C / xlang |
| --- | --- | ---: | ---: | ---: |
| 静态 | 取字段副本 | 0.075 | 7.303 | 0 / 4 |
| 静态 | 字符串查位置 | 0.076 | 1.193 | 0 / 0 |
| 静态 | 字节查位置 | 0.073 | 1.434 | 0 / 0 |
| 动态 | 取字段副本 | 0.079 | 7.630 | 0 / 4 |
| 动态 | 字符串查位置 | 0.077 | 1.313 | 0 / 0 |
| 动态 | 字节查位置 | 0.076 | 1.567 | 0 / 0 |

原有 122 组中，只有 XWS-Server 的两项回环分发在分配中位数上有变化，差距仍约为每轮一次。另行记录的任务池专项未计入。

## 2026-12-25 Linux XWORK 工具目录和子智能体专项

[Linux 复验](../dev/release-materials/provenance/xrt-linux-catalog-20261225.json)和[原 Windows 测试](../dev/release-materials/provenance/xrt-work-catalog-lessons-20261222.json)使用同一批 XWORK 头文件、绑定、5 个范例和 5 项契约。在 Linux x64 模拟环境中，自动、静态和动态三种方式分别通过全部程序，共 30 次 JIT 和 30 次独立运行。核对了 6 个原生库的摘要和动态导入，输出与 Windows 一致。

[运行中替换工具](../lib/bindings/xwork/examples/replace_runtime_tools.xl)、[子智能体快照](../lib/bindings/xwork/examples/subagent_snapshot.xl)和[注册调度](../lib/bindings/xwork/examples/register_schedule.xl)展示了主要用法。工具替换的共享模块在两种链接方式下各执行两次，随后确认模块与所选原生库卸载。测试程序与当前文件一致，库本身属于上游 `e6823b6d` 批次。此处只计已完成的原生库组，未计入当前新版的 Linux 全包结果。

## 2026-12-25 CookieJar 最后一个引用与回调捕获释放

[公共后缀契约](../lib/bindings/xhttp-policy/test/public_suffix_contract.xl)新增捕获对象析构计数。连续两次 `retain()` 后先关闭中间引用，再分别保留原对象或最后取得的副本。两种情况下，存活引用都能调用公共后缀规则，最后一次关闭才释放捕获对象，且仅释放一次。创建时逐次注入内存分配失败，辅助函数返回后检查闭包已释放，规则从未被调用。

[Windows 复验](../dev/release-materials/provenance/xrt-suffix-final-reference-20261225.json)在源码、自动、静态和动态四种模式下运行契约和[离线范例](../lib/bindings/xhttp-policy/examples/public_suffix.xl)。8 次 JIT、8 次独立运行通过。共享模块两种链接各执行两次并确认卸载。只修改测试及源码包摘要，试用版安装文件不变。新版契约的 Linux 验证另记。

## 2026-12-25 Linux 前九包 296 个程序复验

XLLM 在 Linux x64 模拟环境新增 52 个程序，JIT 与独立运行均通过。与当前 Windows 试用版逐个核对预期输出、入口源码和导入的辅助文件，52 个程序均一致。可从[等待本机响应](../lib/bindings/xllm/examples/wait_transport.xl)、[停止流式处理](../lib/bindings/xllm/examples/stream_stop.xl)和[工具参数](../lib/bindings/xllm/examples/tool_arguments.xl)开始练习。验证使用离线数据和本机回环，不涉及外部模型服务。

[九包比对记录](../dev/release-materials/provenance/xrt-linux-xllm-20261225.json)包含[前八包](#2026-12-25-linux-前八包-244-个程序复验)的 244 个程序。按当前目录应有 297 个程序，本批 Linux 运行了其中 296 个，输出全部一致。295 个程序的入口和辅助文件也逐字节一致。剩余差异仍是 XHTTP 少一个混合字段范例、一个重复参数范例版本较旧。

## 2026-12-25 CookieJar 回调的原生调用复核

[动态库计数](../dev/release-materials/provenance/xrt-suffix-counters-20261225.json)分别运行[教学范例](../lib/bindings/xhttp-policy/examples/public_suffix.xl)和[最后一个引用测试](#2026-12-25-cookiejar-最后一个引用与回调捕获释放)修改前后的契约。三个进程分别保留原始计数，使用构建动态库时生成的对应文件重新读取。新版试用包的 25 包输入和 24 个计数库已通过预检。

| 程序 | CreateOwned | Retain | Release | StoreUrl |
| --- | ---: | ---: | ---: | ---: |
| 教学范例 | 1 | 0 | 1 | 2 |
| 原契约 | 5 | 2 | 6 | 10 |
| 新契约 | 7 | 6 | 12 | 12 |

两种新增的关闭顺序合计多出 2 次创建、4 次保留、6 次释放和 2 次写入尝试。表中统计函数入口，创建次数包含故障注入时的失败尝试。捕获对象的实际释放时间和次数由 xlang 析构计数断言检查。

## 2026-12-25 Windows 重复参数版全量运行

[最新试用版](#2026-12-25-windows-x64-重复参数查找试用版)的 856 个程序均已核对 JIT 和独立程序运行结果。先测 XHTTP 的 92 个程序，再用同一编译器、安装目录和输入清单测试其余 764 个程序。合并时只计一次，通过 848 份静态链接记录和 8 个使用宿主入口的 XACME 程序。

[分包记录](../dev/release-materials/provenance/xrt-windows-query-20261225.json)同步核对了 856 个独立程序的编译输入、程序文件和离线手册提供的源码 ZIP。761 个下载只含一份源码，77 个含两份，18 个含三份。安装包的 868 个文件中含 12 个辅助文件。25 包常量测试覆盖 3,040 项，ABI 和静态路径检查计入 3,334 项函数声明。该记录只涉及 Windows 候选目录。

## 2026-12-25 Windows 856 个程序版动态调用复核

本批使用增加 XHTTP `indexOf` 之前的 856 个程序版，按[输入预检记录](#2026-12-25-动态调用计数前的输入检查)在隔离目录重建 XMAIL。8 个 XACME 程序使用宿主内置实现。另有 848 个范例使用 24 个计数库，并与 627 项契约程序、6 组专项的原始计数一起复核。按产品统计，共有 3,334 项函数声明。

| 首次观察到调用的来源 | 新增声明数 | 累计观察到 |
| --- | ---: | ---: |
| 范例 | 2,654 | 2,654 |
| 契约程序 | 560 | 3,214 |
| 六组专项 | 66 | 3,280 |

[分包和原始记录摘要](../dev/release-materials/provenance/xrt-workloads-856-20261225.json)保留 HTTP、JWT、MQTT、OAuth、标准输入输出与存储专项的分项结果。其余 9 项走等价实现，45 项无独立计数，其中 43 项由宿主提供，另 2 项为 XLLM-Session 共用的估算入口。计数包含库内调用，不能单独证明所有分支、资源释放或性能已经符合要求。

## 2026-12-25 Windows XHTTP-Policy 多种链接方式复验

[本组复验](../dev/release-materials/provenance/xrt-policy-variants-20261225.json)覆盖 25 个教学范例和 23 项契约。逐一核对编译检查、JIT 与独立程序输出、构建输入、实际使用的 XHTTP 和 XHTTP-Policy 原生库。47 个程序使用自动、静态和动态三种方式。原生绑定对照使用自动和动态 JIT，独立程序只使用动态方式。合计 143 次 JIT 和 142 次独立运行通过。

公共后缀回调另用静态和动态方式各完成两次共享模块调用和卸载。全组启动时采用原有契约。随后增加的[最后一个引用析构检查](#2026-12-25-cookiejar-最后一个引用与回调捕获释放)使用同一批原生库单独通过，未重复计入本组。

## 2026-12-25 Windows XLLM-Session 读取与复用

[会话专项](../dev/release-materials/provenance/xrt-session-core-20261225.json)在安装后的试用包运行。静态与动态各 25 组，每组 7 对进程，每进程先测一次，再连续执行 128 轮，共 700 个进程。28 组热调用的 XRT 分配及重新分配次数中位数与手写 C 一致，22 组多于 C。两种链接各有两组与[全包对照](#2026-12-25-windows-25-包-128-组性能对照)重复，不合并计算。分配相同的操作仍有耗时差距。

| 每轮操作 | C 分配 | xlang 分配 |
| --- | ---: | ---: |
| 读取状态、驱动标志、轮次、序号和条目数 | 0 | 0 |
| 取得状态显示文本并检查长度 | 0 | 1 |
| 创建并关闭一个预算或统计对象 | 0 | 3 |
| 向已有预算或统计对象重新填值 | 0 | 0 |
| C 借用配置中的两段文本，xlang 保存副本 | 0 | 2 |
| 两边都保存独立的配置文本副本 | 2 | 2 |

高频检查时可参考[切换模型前后复用统计对象](../lib/bindings/xllm-session/examples/change_model.xl)，需要显示时再取状态名称。复验使用 [check_xllm_bench.py](../tools/check_xllm_bench.py) 的 `--workload xllm-session-core --pairs 7 --warm 128`，用 `--xl` 指向试用包编译器，`--linkage` 分别选 `static` 和 `dynamic`，各用新的 `--out` 目录。

模型工具现在接受原始说明和由该说明生成的安装版文档。复验时按打包顺序处理 XMQTT 原生范例路径，重新生成全部 25 包的说明，与试用包逐字节核对。另测了正文和链接变化、额外内容、缺少指南时拒绝通过。

## 2026-12-25 XHTTP 复用查询字段缓冲区

[独立范例](../lib/bindings/xhttp/examples/query_buffer.xl)先用 `QueryParams.atInto(index, output)` 保存一项二进制数据，再用 `QueryParamsIter.nextInto(output)` 读取快照。键和值的解码字节相邻，`NameBytes` 是值的起点。空间不足时，根据两段长度扩容后重试。缓冲区不会部分写入，游标仍指向原字段。只有需要保留旧内容时才复制有效字节。原有迭代和字符串方法保持原有语义。

[Windows 记录](../dev/release-materials/provenance/xrt-query-buffer-20261225.json)覆盖 6 个范例和 3 个契约，源码、自动、静态、动态四种方式共 36 次 JIT 和 36 次独立运行。共享模块两种链接各调用两次并卸载。测试覆盖零字节、无效 UTF-8、空键、无等号、空值、工作区不足和关闭后访问。直接读取还在禁止下一次 XRT 分配时通过。工具测试 41 项。

下表按每轮四个参数列出热调用的 XRT 分配次数中位数，静态与动态一致。复用组在计时前准备工作区，两种语言都复制字段并检查实际字节和等号标志。返回字段对象或字符串的组需要保存独立结果，C 对照在原容器上检查借用字段。

| 读取方式 | C | xlang |
| --- | ---: | ---: |
| 原容器，返回文本 | 0 | 21 |
| 原容器，复用缓冲区 | 0 | 0 |
| 独立快照，返回字段对象 | 3 | 123 |
| 独立快照，游标返回文本 | 3 | 42 |
| 独立快照，游标复用缓冲区 | 3 | 21 |
| 独立克隆，按位置复用缓冲区 | 3 | 5 |

静态和动态合计 28 组操作，7 对进程，每进程预热一次再执行 128 轮，共 392 个进程。静态链接下，原容器复用缓冲区时 C 每轮约 0.22 微秒，xlang 约 21.44 微秒，包含逐项调用检查函数的成本。不能据此认定零开销。此变更在 856 程序试用包之后，XHTTP 的独立教学程序新增至 93 个。

## 2026-12-25 Linux XWORK 目录专项源码运行

[源码运行记录](../dev/release-materials/provenance/xrt-linux-catalog-source-20261225.json)补齐[原生库组](#2026-12-25-linux-xwork-工具目录和子智能体专项)使用的同一批 5 个范例和 5 项契约。Linux x64 模拟环境按源码加载全部 6 个包，核对构建输入、无原生扩展动态依赖和逐项输出。10 个程序的 JIT、独立运行与 Windows 源码组、Linux 动态库组一致。客体完成后正常退出。

累计 40 次 JIT 和 40 次独立运行，包含已记录的 30 对原生库运行。XWORK 使用 `e6823b6d` 批次。当前 199 个声明版本仍需另行复验。

## 2026-12-25 Linux 前十包 358 个程序复验

XLLM-Session 的 62 个程序已在 Linux x64 模拟环境通过 JIT 和独立运行，入口、导入的辅助文件及输出与 Windows 一致。可从[保存和重新加载](../lib/bindings/xllm-session/examples/save_reload.xl)、[快照预算](../lib/bindings/xllm-session/examples/snapshot_budget.xl)和[工具暂停](../lib/bindings/xllm-session/examples/tool_pause.xl)练习。这批测试使用离线数据和本机回环。

[十包核对](../dev/release-materials/provenance/xrt-linux-session-lessons-20261225.json)逐项比对 Linux 853 程序版与 Windows 856 程序版。已运行的 358 项输出全部一致，357 项的入口和辅助文件也匹配。另与新生成的 857 程序版逐文件比较，这十包现有 360 个独立程序。Linux 仍缺 XHTTP 的混合字段和缓冲区范例，重复字段范例使用较早版本。

## 2026-12-25 编辑器中的查询缓冲区参数

[编辑器复验](../dev/release-materials/provenance/xrt-editor-query-buffer-20261225.json)使用[查询缓冲区范例](../lib/bindings/xhttp/examples/query_buffer.xl)分别检查 `query.atInto(c_size(0), output)` 与 `fields.nextInto(output)`。前者的第二个参数、后者的第一个参数都应提示 `Buffer`，结果均为 `xhttp.QueryFieldInfo`。验收工具允许原生签名省略参数名，显示名称时检查是否与声明一致。

Windows 语言服务共通过 29 次检查，含原有 25 包各一例和两种 `indexOf` 重载。每项都核对悬停、跳转、补全和参数提示，应用补全后再次检查源码和定义位置。另有 6 项工具测试通过。

## 2026-12-25 Windows x64 查询缓冲区试用版

- [命令行试用包](E:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/fields411/trial1/xlang-xrt25-windows-x64-857-buffer.zip)解压后可直接运行 `xl.exe run extlibs/xhttp/examples/query_buffer.xl`。在含中文和空格的新目录核对 1,935 个文件，运行 12 个范例，25 包联合导入通过 JIT 和独立编译运行。
- [本机 IDE 说明](E:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/fields411/preview/README.md)提供 30 个可编辑程序和 3 个辅助文件。25 个包各通过一个 IDE 运行任务，另测了[缓冲区范例](E:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/fields411/preview/lessons/xhttp/query_buffer.xl)及[两种参数提示](#2026-12-25-编辑器中的查询缓冲区参数)。
- [离线手册](E:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/fields411/xrt25-857.html)包含 16,121 项扩展声明、857 个程序和 12 个辅助文件。逐字节核对了内嵌源码和全部 857 个源码 ZIP，其中 95 个需要多个文件。

[复验记录](../dev/release-materials/provenance/xrt-trial-buffer-20261225.json)包含 869 项编译检查、XHTTP 全部 93 个程序的 JIT 与独立程序运行结果，以及 25 包的 ABI、常量和声明路径核对。该批次的全包运行另行记录。试用版独立于仓库的正式运行目录。

## 2026-12-25 Windows 重复参数版动态调用复核

[计数复验](../dev/release-materials/provenance/xrt-workloads-query-20261225.json)使用含 `indexOf` 的 856 程序试用版。核对 25 包构建输入、24 个计数库、848 个动态范例、627 个契约程序和 6 组专项。范例观察到 2,654 项函数声明，契约增加 560 项，专项再增加 66 项，共 3,280 项。与[上一批](#2026-12-25-windows-856-个程序版动态调用复核)逐包的声明分类一致。9 项走等价实现，45 项没有独立计数。计数包含库内调用。

单独运行[重复参数范例](../lib/bindings/xhttp/examples/repeated_query_params.xl)时，记录到 7 次 `xrtQueryParamsFind`。在整组 XHTTP 范例中，该入口比增加 `indexOf` 前多调用 3 次，契约组比之前多 22 次。快照缓冲区和更新后的公共后缀析构检查均晚于本组输入。

## 2026-12-25 Linux 前十一包 385 个程序复验

[十一包核对](../dev/release-materials/provenance/xrt-linux-mail-lessons-20261225.json)在[十包结果](#2026-12-25-linux-前十包-358-个程序复验)上增加 XMAIL 的 27 个程序，JIT 与独立运行均通过，逐项输出、入口和辅助文件与 Windows 一致。当前 857 程序版在这十一包中有 388 个程序。Linux 853 程序版已运行其中 385 个，输出全部一致，384 个程序的范例源码也一致。三个缺项是查询混合字段、查询缓冲区和多段邮件检查，另有一个重复参数范例版本不同。

另在 Linux x64 模拟环境内解压较早的 856 程序试用包并验证 25 包联合导入。首批四个范例分别为[多段邮件检查](../lib/bindings/xmail/examples/inspect_multipart.xl)、[定时表达式](../lib/bindings/xcron/examples/describe_local.xl)、[查询混合字段](../lib/bindings/xhttp/examples/query_mixed_fields.xl)和[公共后缀](../lib/bindings/xhttp-policy/examples/public_suffix.xl)，均通过 JIT 和独立运行。这四项单独记录，未加到 385 项中。

## 2026-12-25 离线手册切换 Windows 和 Linux 命令

在[新版离线手册](E:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/browser419/xrt25-857.html)中搜索 `query_buffer.xl`。在配套 SDK 根目录运行时，Windows 使用 `.\xl.exe run extlibs/xhttp/examples/query_buffer.xl`，Linux 使用 `./xl run extlibs/xhttp/examples/query_buffer.xl`。手册优先识别浏览器所在系统，无法识别时采用索引来源平台。可以手动切换，查看其他范例时保留当前选择。页脚始终注明索引来自 Windows 的配套 SDK。

[复验记录](../dev/release-materials/provenance/xrt-browser-platform-20261225.json)核对了 857 个程序、12 个辅助文件、16,121 条接口记录和所有源码 ZIP，嵌入数据与查询缓冲区版完全一致。Windows 上的离线 Chromium 模拟了三个系统标识和剪贴板写入，检查了窄屏显示、切换、12 次复制、接口和辅助文件视图。另通过 7 项手册生成工具测试。可用安装了 Playwright 的 Node.js 执行 `node tools/test_xrt_example_browser.cjs <手册路径> [Chromium 可执行文件路径]` 复查交互。

## 2026-12-25 Windows 25 包 134 组性能对照

[复算结果](../dev/release-materials/provenance/xrt-bench-134-20261225.json)使用[查询缓冲区试用版](#2026-12-25-windows-x64-查询缓冲区试用版)的扩展目录和编译器。XACME 通过宿主调用，其余 24 包分别验证静态和动态链接。49 个程序共执行 1,876 次，逐组验证 7 对进程的原始数据。每个进程执行 128 轮热调用。89 组的 XRT 分配和重新分配次数中位数与 C 一致。12 个包中的 45 组仍有额外分配。

本次新增的 6 组都读取四个查询字段并检查内容。下表记录每轮中位数，时间包含循环和结果校验。

| 链接 | 读取方式 | 手写 C 微秒 | xlang 微秒 | XRT 分配次数 C / xlang |
| --- | --- | ---: | ---: | ---: |
| 静态 | 直接写入缓冲区 | 0.215 | 20.925 | 0 / 0 |
| 静态 | 复制快照后按位置写入 | 4.089 | 36.603 | 3 / 5 |
| 静态 | 快照游标写入 | 3.984 | 79.095 | 3 / 21 |
| 动态 | 直接写入缓冲区 | 0.230 | 22.012 | 0 / 0 |
| 动态 | 复制快照后按位置写入 | 4.080 | 34.673 | 3 / 5 |
| 动态 | 快照游标写入 | 4.069 | 75.595 | 3 / 21 |

同次静态测试中，按位置读取字段副本需要 21 次分配，改用 `atInto` 后为 0 次。游标从 `nextText` 改为 `nextInto` 后由 42 次降至 21 次。两者仍有明显耗时差距。与[上一批](#2026-12-25-windows-25-包-128-组性能对照)重叠的 128 组中，只有两项 XWS-Server 回环分发的分配中位数发生变化，差距仍为每轮约一次。

## 2026-12-25 Linux 共享站点与文件任务复验

在 XRT `e6823b6d` 的历史候选中，[共享站点专项](../dev/release-materials/provenance/xrt-linux-site-20261225.json)复验了 XHTTP-Server 的 4 个范例和 6 个契约程序，包括共享任务池、排队取消、站点关闭以及文件请求失败。源码、自动选择、静态和动态链接共通过 40 次 JIT 和 40 次独立运行，另有 4 次共享模块调用和 2 次实际卸载。逐项比对了[同批 Windows 原记录](../dev/release-materials/provenance/xrt-http-shared-site-20261222.json)的源码、输出和链接方式。该批不计入当前 857 个程序版的运行数。

表中列出每轮 XRT 分配次数中位数，按 C、xlang 排列。两种链接方式各测 8 组，分配结果相同。Linux 在 QEMU 中每组运行 5 对进程，每个进程热测 16 轮。Windows 为 9 对和 48 轮。Linux 按客体内汇总报告核对，未比较模拟环境和物理机的耗时。

| 操作 | Linux | Windows | 额外分配 |
| --- | --- | --- | ---: |
| 取得文件对象 | 11 / 15 | 12 / 16 | 4 |
| 取得范围响应对象 | 33 / 37 | 34 / 38 | 4 |
| 提交任务并取大小，含共享站点路径 | 11 / 13 | 12 / 14 | 2 |
| 提交任务并取状态码，含共享站点路径 | 29 / 31 | 30 / 32 | 2 |
| 从已完成任务读取大小或状态码 | 0 / 0 | 0 / 0 | 0 |

## 2026-12-25 查询缓冲区版的隔离升级复验

在独立目录中用[857 个程序版](#2026-12-25-windows-x64-查询缓冲区试用版)生成升级候选，扩展包总数由 218 变为 224。保留 196 个无关包，迁移三个依赖方。配套运行库具备所需的 39 个导出，24 个原生 SDK 匹配。25 包联合导入、55 个原有教学范例、8 个 MQTT 与 Redis 配套程序、6 个 HTTP 程序和 4 个 HTTP C 程序均通过。C 与 xlang 的 MQTT、Redis 输出按统一换行符核对。

[升级记录](../dev/release-materials/provenance/xrt-upgrade-buffer-20261225.json)另核对了升级后扩展包内的六个程序。包括[复用缓冲区](../lib/bindings/xhttp/examples/query_buffer.xl)、[重复参数](../lib/bindings/xhttp/examples/repeated_query_params.xl)、[混合字段](../lib/bindings/xhttp/examples/query_mixed_fields.xl)、[公共后缀](../lib/bindings/xhttp-policy/examples/public_suffix.xl)、[多段邮件](../lib/bindings/xmail/examples/inspect_multipart.xl)和[组广播结果](../lib/bindings/xws-group/examples/inspect_results.xl)。六个入口及两个辅助文件的实际编译输入与候选一致，逐一通过编译检查、JIT 和独立运行。

原有 `release/win_x64` 的扩展包和范例树摘要未变。旧版 `xl.dll` 缺少 `xl6ForeignNetDeferViewsV1` 和 `xl6NetRefFromBytesV1`，且 24 个原生 SDK 不匹配。原安装中 `xge_shape_ex` 要求的 `_xge_native` 是 2.0.0、ABI 1，实际为 3.0.0、ABI 2。该既有依赖冲突单独保留，未切换正式目录。

## 2026-12-25 已有 XRT 性能报告的只读复核

[对照工具](../tools/check_xrt_bench.py)增加 `--verify-only`。按原命令提供 SDK、报告目录、包、链接方式、进程对数和每进程热测轮数，去掉仅用于构建的 `--xhttp-build`。工具从原始进程输出重算中位数与范围，核对源文件、SDK、编译输入、程序文件、每组报告和汇总。需要保留当时的源码和目录位置。缺项、改动或参数不一致会报错，不会执行测试程序或更新报告。

```powershell
python tools/check_xrt_bench.py --xl SDK/win_x64/xl.exe --out build/xrt-pairs --pairs 7 --warm 128 --verify-only
```

[复核记录](../dev/release-materials/provenance/xrt-bench-recheck-20261225.json)包括 7 项工具测试，并重新校验了 25 包的 134 组结果。89 组的两种分配中位数均与 C 一致，422 个文件的大小与修改时间未变。另用 XCRON 静态与动态链接重新采集 4 组，再只读复核一遍，均通过。

## 2026-12-25 Windows 查询缓冲区版全量运行

[857 个程序版](#2026-12-25-windows-x64-查询缓冲区试用版)的 25 个包全部通过 JIT 与独立运行。先测 XHTTP 的 93 个程序，再在同一目录、同一工具链下测其余 764 个程序。合并后逐项复核了编译输入、程序文件和实际输出。849 个程序对应静态库，8 个 XACME 程序使用宿主入口。另有 12 个辅助文件通过编译检查。

[分包记录](../dev/release-materials/provenance/xrt-windows-buffer-20261225.json)包括 3,334 项函数声明、3,040 个常量和全部 857 份手册下载。762 份 ZIP 含单文件，77 份含两份文件，18 份含三份文件。逐份核对包内路径和内容与实际编译输入完全一致，覆盖 869 个不同的源码文件。[可切换系统的手册](#2026-12-25-离线手册切换-windows-和-linux-命令)使用同一组数据。复查了本机预览目录清单中的 2,276 个文件。另有 302 项 XRT 工具测试通过。

## 2026-12-25 Linux 十一包与 Windows 857 个程序版直接比对

[逐包结果](../dev/release-materials/provenance/xrt-paired-buffer-20261225.json)直接使用[Windows 全量运行](#2026-12-25-windows-查询缓冲区版全量运行)的编译与运行记录。Linux 较早的 853 程序版在前十一包完成 385 个程序。与当前 Windows 的同名程序比对，385 个输出均一致，其中 384 个的入口与辅助文件也一致。`xhttp/repeated_query_params` 入口版本不同。Windows 在这十一包另含 `xhttp/query_buffer`、`xhttp/query_mixed_fields` 和 `xmail/inspect_multipart`，该 Linux 批次中没有这三个程序。

[产品表](#产品与首轮工作顺序)的范例数取自同一批 Windows 运行结果。分配对照使用相同的扩展目录和编译器，按包计算分配和重新分配次数中位数都与手写 C 相同的组数。合计 89/134。

## 2026-12-25 Linux x64 命令行试用包

- [Linux x64 压缩包](E:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/portable384/xlang-xrt25-linux-x64-856-help.tar.gz)包含编译器、运行库、25 个扩展包、856 个可运行范例和 12 个辅助文件。解压到新的可写目录，保留文件权限。压缩包的 SHA-256 是 `b53260aec8187f85f8189c2e5f97a5bb3d9756394549484d8da0492a362b4691`。
- [配套离线手册](E:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/portable384/xrt25-856.html)收录 16,111 条接口记录和 856 份源码 ZIP。可选择 Linux 或 Windows 命令。接口索引来自对应版本的 Windows SDK。该版本早于重复参数查找改动及查询缓冲区范例。
- [验收记录](../dev/release-materials/provenance/xrt-linux-cli-856-20261225.json)保留客体生成的原包与本机新版的摘要。Linux x64 模拟环境在含空格和中文的目录中解压原包，完成 25 包联合导入、30 个代表范例的 JIT 与独立运行，包含 29 份静态库链接记录和 1 个使用宿主入口的 XACME 范例。切换命令的修订只改变手册，另外 2,105 个目录或文件的内容与权限逐项相同。

```bash
tar -xzf xlang-xrt25-linux-x64-856-help.tar.gz
cd xlang-xrt25-linux-x64-856
./xl run extlibs/xmail/examples/inspect_multipart.xl
./xl run extlibs/xhttp/examples/query_mixed_fields.xl
```

邮件范例输出 `parts 2 body bytes 7`。查询范例依次输出 `hot tea`、`data bytes 2` 和 `preview false`。手册下载的源码与包内 868 个文件逐一匹配。另有 47 个文件位于 `examples/learn/extlibs`，单独统计。此处 30 个程序的运行结果与 853 程序版的分组结果分开记录。

## 2026-12-25 XMQTT 用两个缓冲区组装发布报文

[传感器采样范例](../lib/bindings/xmqtt/examples/publish_buffer.xl)用 `publishFrameSize` 算出完整长度，再将 `publishFrameInto` 的结果写到另一个 `Buffer`。组装结束后，下一次采样可以覆盖输入区。发送区需要等到上一帧用完后再复用。若要单独保留一帧，`publishFrame` 可直接接收 `bytes` 或 `Buffer` 并返回独立副本。

[Windows x64 记录](../dev/release-materials/provenance/xrt-mqtt-buffer-20261225.json)核对了 XMQTT 的 46 个范例，全部通过 JIT 和独立运行。另对 4 个契约和 5 个范例组合验证了 27 次 JIT 和 36 次独立运行，涉及源码模式、自动和显式链接。强制静态 JIT 仍因原生线程局部存储需要 PE 映像而被拒绝，未计入通过数。两个契约各测静态和动态链接，共 8 次共享调用、4 次实际卸载。覆盖同一缓冲区别名、短目标、报文长度编码边界、内存不足后重试和二进制内容。

同映像对照每组运行 7 对进程，每个进程热测 128 轮。预备好两个缓冲区后，计算长度与写入报文的 XRT 分配和重分配中位数均为零。静态链接下，写入每帧的中位耗时为 C 0.123 微秒、xlang 2.580 微秒，动态链接分别为 0.166 和 2.751 微秒。原有文本负载返回独立报文的路径仍为 C 2 次分配、xlang 14 次。

## 2026-12-25 编辑器中的 MQTT 负载类型

打开[二进制发布范例](../lib/bindings/xmqtt/examples/publish_buffer.xl)，在 `mqtt.publishFrameSize(1, "meter/7", sample, 42)` 的 `42` 前查看参数提示。当前参数是 `packetId`，所选签名应显示 `Buffer payload`。将 `sample` 换成 `b"abc"` 或 `"abc"` 后应分别选中 `bytes` 和 `string`。`publishFrameInto` 比另外两种调用多一个开头的输出参数。

[语言服务验收工具](../tools/check_xrt_editor.py)从安装目录复制范例，再在单独目录中测试这三种输入和 `publishFrameSize`、`publishFrameInto`、`publishFrame` 的九种组合。每项均核对三条补全各自指向的声明，检查参数、默认值、返回类型，并删除方法名后半段，应用补全后重新检查定义位置。[Windows 复验](../dev/release-materials/provenance/xrt-editor-mqtt-20261225.json)通过 25 包各一个调用、4 项 XHTTP 和 9 项 XMQTT 检查，共 38 项，另通过 8 项工具单元测试。

## 2026-12-25 Windows x64 MQTT 缓冲区试用版

- [命令行试用包](E:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/mqtt427/trial1/xlang-xrt25-windows-x64-858-mqtt.zip)解压后，在含 `xl.exe` 的目录中运行 `.\xl.exe run extlibs/xmqtt/examples/publish_buffer.xl`。在含中文和空格的全新目录中核对 1,936 个文件、13 个代表范例和 25 包联合导入。联合导入分别完成 JIT 和独立编译运行。
- [本机 IDE 说明](E:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/mqtt427/preview/README.md)提供 31 个可编辑程序和 3 个辅助文件。每包一个 IDE 编译运行任务均通过，另测了[采样范例](E:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/mqtt427/preview/lessons/xmqtt/publish_buffer.xl)和[发布函数重载](#2026-12-25-编辑器中的-mqtt-负载类型)。
- [离线手册](E:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/mqtt427/xrt25-858.html)收录 16,124 项扩展声明、858 个独立程序和 12 个辅助文件。已逐字节核对内嵌源码和 858 份下载 ZIP，其中 95 份包含多个源文件。

[本机复验记录](../dev/release-materials/provenance/xrt-trial-mqtt-20261225.json)包括 870 个范例文件的编译检查、XMQTT 的 46 个独立程序的双模式运行，以及 25 包的 ABI、常量与声明路径核对。全量运行另行记录。正式运行目录未切换。

## 2026-12-25 Windows 25 包 138 组性能对照

[复算记录](../dev/release-materials/provenance/xrt-bench-138-20261225.json)对应 [MQTT 缓冲区试用版](#2026-12-25-windows-x64-mqtt-缓冲区试用版)。XACME 由宿主提供，其他 24 包分别测静态和动态链接。49 个程序共运行 1,932 次，每组 7 对进程，每进程热测 128 轮。使用 `--verify-only` 重新核对了原始样本、报告和编译输入。93 组的 XRT 分配与重分配中位数均和手写 C 相同，12 个包中的 45 组仍有额外分配。

新增 4 组都使用已准备好的负载与目标空间，分配和重分配中位数均为零。每轮耗时中位数如下。

| 链接 | 操作 | 手写 C 微秒 | xlang 微秒 |
| --- | --- | ---: | ---: |
| 静态 | 计算长度 | 0.082 | 1.526 |
| 静态 | 写入报文 | 0.122 | 2.531 |
| 动态 | 计算长度 | 0.119 | 1.569 |
| 动态 | 写入报文 | 0.163 | 2.629 |

与[上一批 134 组](#2026-12-25-windows-25-包-134-组性能对照)共有的操作中，仅 XWS-Server 两组回环分发的分配中位数有变化，仍多约一次。此次相同组数增加来自新增的测量项目，之前的 45 组差距仍然存在。

## 2026-12-25 Linux 前十四包 454 个程序复验

[逐包核对](../dev/release-materials/provenance/xrt-linux-pop3-runs-20261225.json)在[十一包结果](#2026-12-25-linux-十一包与-windows-857-个程序版直接比对)基础上增加 XMQTT 45 个、XOAUTH2 11 个、XPOP3 13 个程序。在 Linux x64 虚拟机中分别检查 JIT、独立编译和独立程序输出，核对编译输入与程序摘要、逐包报告和原始串口记录。新增的 69 个程序与 Windows 857 程序版的范例源码和输出均一致。

Linux 853 程序版在这十四包已通过 454 个程序，输出与 Windows 同名程序全部一致。453 个的范例源码也一致，`xhttp/repeated_query_params` 入口不同。Windows 857 程序版在这十四包里还有三个范例，分别是 `xhttp/query_buffer`、`xhttp/query_mixed_fields` 和 `xmail/inspect_multipart`。对照最新的 Windows 858 程序版源码，这十四包另增加了 `xmqtt/publish_buffer`。这四项均未计入本次 Linux 运行。

## 2026-12-25 直接复验试用包中的离线手册

[归档检查工具](../tools/check_xrt_portable.py)新增 `--guide`，接受压缩包内与 `xl` 同目录的 HTML 文件名。它从包内范例重建每个程序依赖的源码列表，核对手册显示的文本、程序与辅助文件分类、每个下载 ZIP 的完整文件列表和逐文件内容。仅统计 `extlibs/<包名>/examples/` 里的源码，原教学目录 `examples/learn/extlibs/` 另计。未提供 `--guide` 时保持原有检查和报告结构。

在仓库根目录用 PowerShell 直接复验这两份试用包，无需解压或运行程序。

```powershell
$report = Get-Content -Raw dev/release-materials/provenance/xrt-portable-downloads-20261225.json | ConvertFrom-Json
foreach ($platform in 'win_x64', 'linux_x64') {
    $item = $report.archives.$platform
    python tools/check_xrt_portable.py --archive $item.archive --prefix $item.prefix --platform $platform --runtime-sha256 $item.result.runtimeSha256 --guide $item.guide
    if ($LASTEXITCODE) { throw "Failed to verify $platform" }
}
```

[复验结果](../dev/release-materials/provenance/xrt-portable-downloads-20261225.json)覆盖 Windows 的 858 个程序和 Linux 的 856 个程序。两份手册各有 12 个辅助文件、95 个多文件下载包。测试包含缺失跨包辅助源码、下载内容或展示内容变更、手册位置错误等情况。此工具只核对文件，界面行为、预期输出和编译输入另行验证。

## 2026-12-25 MQTT 缓冲区版的隔离升级复验

在独立目录中用[858 个程序版](#2026-12-25-windows-x64-mqtt-缓冲区试用版)生成升级候选，扩展包总数由 218 变为 224。保留 196 个无关包，迁移三个依赖方。配套运行库具备所需的 39 个导出，24 个原生 SDK 匹配。25 包联合导入、55 个原有教学范例、8 个 MQTT 与 Redis 配套程序、6 个 HTTP 程序和 4 个 HTTP C 程序均通过。C 与 xlang 的 MQTT、Redis 输出按统一换行符核对。

[升级记录](../dev/release-materials/provenance/xrt-upgrade-mqtt-20261225.json)另核对了升级后扩展包内的七个程序。包括[采样缓冲区](../lib/bindings/xmqtt/examples/publish_buffer.xl)、[复用缓冲区](../lib/bindings/xhttp/examples/query_buffer.xl)、[重复参数](../lib/bindings/xhttp/examples/repeated_query_params.xl)、[混合字段](../lib/bindings/xhttp/examples/query_mixed_fields.xl)、[公共后缀](../lib/bindings/xhttp-policy/examples/public_suffix.xl)、[多段邮件](../lib/bindings/xmail/examples/inspect_multipart.xl)和[组广播结果](../lib/bindings/xws-group/examples/inspect_results.xl)。七个入口及两个辅助文件的实际编译输入与候选一致，逐一通过编译检查、JIT 和独立运行。

原有 `release/win_x64` 的扩展包和范例树摘要未变。旧版 `xl.dll` 缺少 `xl6ForeignNetDeferViewsV1` 和 `xl6NetRefFromBytesV1`，且 24 个原生 SDK 不匹配。原安装中 `xge_shape_ex` 要求的 `_xge_native` 是 2.0.0、ABI 1，实际为 3.0.0、ABI 2。该既有依赖冲突单独保留，未切换正式目录。

## 2026-12-25 Windows 查询缓冲区版动态调用复核

[复核记录](../dev/release-materials/provenance/xrt-workloads-buffer-20261225.json)对应 [857 程序试用版](#2026-12-25-windows-x64-查询缓冲区试用版)。849 个动态范例观察到 2,654 项函数声明，627 个契约程序再覆盖 560 项，6 组专项再覆盖 66 项，共 3,280 项，包含库内调用。另有 9 项使用等价实现。45 项没有独立计数，其中 43 项是由宿主提供的 XACME，另两项为 XLLM-Session 共用入口。

与[前一批 856 程序版](#2026-12-25-windows-重复参数版动态调用复核)相比，25 个包的分类计数保持一致。XHTTP 范例组的 `xrtQueryParamsAt` 多调用 7 次，契约测试组多调用 18 次。这是两组的总差值，包含库内部访问和短缓冲区重试。新增的 MQTT 缓冲区范例在下一批统计。

## 2026-12-25 Windows MQTT 缓冲区版全量运行

[858 个程序版](#2026-12-25-windows-x64-mqtt-缓冲区试用版)的 25 个包已逐个通过 JIT 与独立运行。先测 XMQTT 的 46 个程序，再在同一目录和工具链下测其余 812 个。850 个程序使用静态库，8 个 XACME 程序使用宿主。另有 12 个辅助文件通过编译检查。

[全量记录](../dev/release-materials/provenance/xrt-windows-mqtt-20261225.json)核对了原始编译输入、程序文件、两次输出、3,334 项函数声明、3,040 项常量，以及本机预览目录的 2,278 个文件。手册中 763 份下载包含一个源文件，77 份包含两个，18 份包含三个。逐一与编译器实际读取的源码比对，覆盖 870 个不同的源码文件。另通过 307 项 XRT 工具测试。

## 2026-12-25 XHTTP 快照缓冲区写入失败后重试

`QueryParamsIter.nextInto` 原先先写入目标，再分配表示下一个位置的整数。注入分配失败后，目标已经从六个星号变成 `tagtea`，游标却仍指向第一项。现在先准备下一个位置，写入完成后直接保存它。结束时跳过位置分配。短缓冲区、转换失败和读取结束都保留当前位置。

[故障回归](../lib/bindings/xhttp/test/url_allocation_failures.xl)检查首项和非零位置的写入与重试。修改前，保留目标内容的断言会失败。修复后，同一程序通过。另在同一工具链上对照预算 0 到 7，JIT 和独立程序输出一致。预算 0 时，第一次写入失败，目标仍是六个星号，重试得到 `tagtea`。

[Windows 专项结果](../dev/release-materials/provenance/xrt-query-buffer-failure-20261225.json)包括 3 个契约、6 个范例，源码、自动、静态和动态模式共通过 36 次 JIT、36 次独立运行，另有 8 次共享调用和 4 次实际卸载。复测 28 组性能对照，与上一批重合的 24 组分配中位数未变。每次读取四个字段的快照缓冲区测试中，手写 C 仍为 3 次分配，xlang 为 21 次。此修复增加一次位置与总数的比较，针对分配失败时的数据一致性。此前生成的试用压缩包不含该修复。

## 2026-12-25 Linux 前十五包与 Windows 858 个程序版比对

[运行记录](../dev/release-materials/provenance/xrt-linux-redis-runs-20261225.json)加入 XREDIS 的 40 个程序，直接对照 [Windows 858 个程序版](#2026-12-25-windows-mqtt-缓冲区版全量运行)。核对了 Windows 的 JIT 和独立运行结果、Linux 虚拟机原始日志、各包报告与入口和辅助文件。XREDIS 的 40 个程序在两端的源码和输出均一致。

这十五包中，Windows 包含 498 个程序，Linux 较早的 853 程序版包含 494 个。494 个同名程序的两种运行输出均一致，其中 493 个的范例源码也一致。`xhttp/repeated_query_params` 的入口有变化。`xhttp/query_buffer`、`xhttp/query_mixed_fields`、`xmail/inspect_multipart` 和 `xmqtt/publish_buffer` 还未包含在这版 Linux 范例中。

## 2026-12-25 Windows x64 查询快照修复试用版

- [命令行试用包](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/trials858/xlang-xrt25-windows-x64-858-cursor-rebuilt.zip)解压后，在含 `xl.exe` 的目录运行 `.\xl.exe run extlibs/xhttp/examples/query_buffer.xl`。本版包含[查询快照写入失败修复](#2026-12-25-xhttp-快照缓冲区写入失败后重试)。在含中文和空格的新目录中校验 1,936 个文件，运行 13 个代表范例、内存分配失败回归和两项补全测试。25 包联合导入通过 JIT 和独立运行。
- [本机 IDE 说明](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/trials858/preview/README.md)提供 31 个可编辑程序和 3 个辅助文件。25 包各有一个 IDE 编译运行任务通过，另测[查询缓冲区](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/trials858/preview/lessons/xhttp/query_buffer.xl)。语言服务通过 38 项检查，含查询快照和 MQTT 负载的重载及参数提示。
- [离线手册](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/trials858/xrt25-858.html)提供 16,124 项扩展声明和 858 份源码 ZIP，其中 95 份含多个文件。已逐字节核对手册和试用包内源码。另从手册提取 4 份源码包，覆盖单文件、双文件和跨包三文件程序。分别检查 JIT、独立运行及编译输入路径，也验证了修改 MQTT 负载后输出随之改变。

[本机复验记录](../dev/release-materials/provenance/xrt-trial-cursor-20261225.json)包括 870 个范例文件的编译检查、全部 93 个 XHTTP 程序的双模式运行和 25 包的接口、常量与声明路径核对。858 个程序均通过 JIT 和独立运行，其中 850 个链接静态包，8 个使用宿主。已逐项核对实际编译输入与手册下载文件。本轮包含上述同一环境的 93 个 XHTTP 程序，另有 307 项工具测试通过。正式运行目录未切换。

## 2026-12-26 XRUDP 分块读到 EOF 后处理迟到通知

较早的 Linux 853 个程序版在 `endpoint_chunks` 报过一次读取失败。读取最后一块时，底层可排入另一次 EOF 通知。接收回调读到 `XRUDP_DONE` 并通知主线程后，主线程可能关闭端点。此后再次读取会返回 `XRUDP_CLOSED`。[分块读取范例](../lib/bindings/xrudp/examples/endpoint_chunks.xl)现在先记录流已正常结束，再唤醒主线程。接收状态只由同一个工作线程更新。未到 EOF 的读取错误仍然报错。

[测试](../lib/bindings/xrudp/test/endpoint_eof.xl)在同一次回调中关闭端点，确认原生读取已返回关闭状态，再向范例传入迟到的通知。移除完成状态检查时，两平台的 JIT 和独立程序均复现读取失败。保留检查时，测试和原范例各通过一次 JIT，独立程序在 Windows 各运行 80 次，在 Linux x64 虚拟机各运行 12 次。[运行记录](../dev/release-materials/provenance/xrt-xrudp-late-eof-20261226.json)还包括 Windows 下 XRUDP 的 85 项契约、35 个范例和 1 项绑定检查，共 362 次 JIT 和 361 次独立运行。先前的试用包保持原样。

## 2026-12-26 Linux x64 查询快照修复试用版

[命令行试用包](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/trials858/xlang-xrt25-linux-x64-858.tar.gz)解压后，在含 `xl` 的目录运行 `./xl run extlibs/xmqtt/examples/publish_buffer.xl`。输出的两行分别是 `first 00ff01` 和 `next 8000`。[离线手册](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/trials858/xrt25-858.html)内可选择 Linux 命令。

[复验记录](../dev/release-materials/provenance/xrt-linux-cli-858-20261226.json)覆盖 Linux x64 虚拟机内打包、解压和运行。25 包联合导入、33 个代表范例以及 XHTTP 查询快照内存分配失败回归均通过 JIT 和独立运行。已逐项核对 24 个静态变体、12 项补全相关检查、全部 870 个文件的编译检查和手册的 858 份下载 ZIP。Linux 包内 858 个程序和 12 个辅助文件的源码与同批 Windows 修复版一致。两份试用包都早于 [XRUDP 分块读取修复](#2026-12-26-xrudp-分块读到-eof-后处理迟到通知)。

同一记录另列较早的 Linux 853 程序版与 Windows 858 程序版比对结果。按原始日志重建 25 份分包运行报告并核对虚拟机给出的摘要，含原样保留的 `xrudp/endpoint_chunks` 失败。852 个程序的两种运行输出相同，其中 851 个的范例源码也相同。`xhttp/repeated_query_params` 的入口有变化。新版补入的五个程序和这一个变更程序均在 Linux 33 个代表范例中。

## 2026-12-26 试用包恢复与路径更新

原试用目录已无法访问。本页的下载、手册和 IDE 范例链接现指向 D 盘。[恢复记录](../dev/release-materials/provenance/xrt-trial-paths-20261226.json)保留原路径和两份 ZIP 的哈希，历史报告未改动。

- Linux 压缩包从原始虚拟机输出恢复，离线手册从该包提取，两者与原文件逐字节一致。
- Windows 压缩包由上一个 MQTT 版和查询快照修复内容重建。新 ZIP 使用统一时间戳，哈希为 `c600a67a5cfc32b29cb46e071593662949cfd6e9f1386c5c9fb163777eb3ff04`。全部 1,936 个文件的路径和内容清单与原记录一致。解压到中文目录后重新运行了 13 个程序，输出全部匹配。
- 本机 IDE 目录重新生成命令索引，2,278 个文件的路径和内容清单与原记录一致。另用随附的命令行工具复跑了查询缓冲区和 MQTT 负载范例。这次恢复未重跑全部 IDE 任务和 858 个程序。

## 2026-12-26 XLLM 4.0 独立试用

将 [Windows x64 试用包](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/ai459/xlang-xllm-4-win-x64.zip)解压到空目录，在含 `xl.exe` 的目录执行下列命令。三个范例均不需要账号、密钥或外网。

```powershell
.\xl.exe run extlibs/xllm/examples/offline_exchange.xl
.\xl.exe run extlibs/xllm/examples/request_conditions.xl
.\xl.exe run extlibs/xllm/examples/checkpoint.xl
```

第一个程序把请求交给本地回调，返回 `200 welcome`。第二个程序演示如何在调用前计算工具预算。第三个程序把服务端检查点与助手正文分开读取。测试还覆盖重复检查点、模型切换、回调释放和异步调用限制。

[验收记录](../dev/release-materials/provenance/xrt-xllm4-20261226.json)按上游 `e8ce7fdc` 的声明核对了全部 78 个函数。Windows 通过 55 个范例、34 个测试和 2 个 C 对照，均覆盖源码、自动选择、动态和静态模式。计入故意使原生接口不匹配的拒绝测试后，共 366 次 JIT、365 次独立运行。检查了所有独立程序的输入清单和可执行文件哈希。另从试用 ZIP 实际解压后复跑上述三个程序的两种模式。

上游 `21ee82a1` 修复了解析可选用量计数时遗留线程错误的问题。新增断言在修复前失败三次，修复后 Windows 的四个 XLLM 测试程序通过。此修复随新上游进入独立候选包。

与 25 包主线 `140bd179` 比较，只有 XLLM、XLLM-Session、XWORK 的输入头文件变化，三者分别有 78、94、217 个函数声明。会话库改为管理上下文和预算，客户端负责执行模型调用，工具执行器迁入 XWORK。三个包尚未联合验收。主清单、已安装运行目录和 858 程序试用包保持原版本。独立包未验证 Linux、外部模型服务或全量桥接成本。

## 2026-12-26 XLLM-Session 4.0 首批离线范例

[会话源码试用包](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/ai459/xlang-session-4-source-preview.zip)自带 Windows x64 命令行、XLLM 和 XLLM-Session 配套源码。解压到空目录，在 `xl.exe` 所在目录运行 `.\xl.exe run extlibs/xllm-session/examples/bind_request.xl`。本地回调会返回 `welcome`，会话最终保存两条记录。

- 先在会话设置系统提示，再将消息渲染到空请求。已有消息的请求会被拒绝，原内容保持不变。
- 开始调用后由客户端计算工具开销和请求条件。绑定条件改变窗口版本时，当前请求仍可用，旧借用视图失效。记录文件路径不改变消息，独立副本在关闭会话后也能读取。
- `prefix_history.xl` 把首轮问答复制到压缩请求，最近一轮留在会话中。`test/prefix_checkpoint.xl` 覆盖压缩后仍不能节省空间、成功写入检查点和拒绝重复提交。

[验收记录](../dev/release-materials/provenance/xrt-session4-preview-20261226.json)包括 18 个范例、6 个测试、24 次 JIT 和 24 次独立运行。重新解压后再次运行全部 24 个程序，并独立编译运行问答范例。该批只覆盖会话库的部分场景。结果来源、附件、异步任务、工具执行器迁移和原生库联合验收仍在进行中。

## 2026-12-26 XLLM 可选用量字段的 Linux 回归

模型服务省略用量字段，或返回不符合预期的值时，客户端可能已成功解析响应，但当前线程仍留有参数错误。XRT `21ee82a1` 在读取可选整数前检查字段是否存在及其类型。修复后，缺失字段、显式零值和根据其他字段推导的数值仍可区分。

[对照记录](../dev/release-materials/provenance/xrt-usage-linux-20261226.json)使用相同的四组输入、测试代码、编译选项和 Linux 虚拟机环境，只替换 XLLM 实现头文件。两版的用量值检查都通过。多余的线程错误从 3 次降至 0 次，与 Windows 回归一致。本项仅验证上游修复，XLLM 4.0 的 Linux 扩展包仍待验收。

## 2026-12-26 XLLM 和 XLLM-Session 4.0 联合试用

解压 [Windows x64 原生包](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/audit462/xlang-model-4-win-x64.zip)，在 `xl.exe` 所在目录运行下面三个例子。第一个例子写入一条离线回答，第二个例子在关闭附件准备对象后读取独立副本，第三个例子演示如何标记同一任务的发出和交付。这些程序无需账号和远程服务。

```powershell
.\xl.exe run extlibs/xllm-session/examples/bind_request.xl
.\xl.exe run extlibs/xllm-session/examples/reference_asset.xl
.\xl.exe run extlibs/xllm-session/examples/task_delivery.xl
```

会话库 ABI 7 有 94 个原生声明。92 个由会话库提供，两个令牌估算函数与 XLLM 共用。`ResultRef` 可预留附件和任务标记的容量，还能记录完整来源或引用有效的历史条目。元数据在写入时复制。`test/result_metadata.xl` 检查无效来源、重复标记、UTF-8 字节边界、分支复制和保存后恢复。

[联合验收记录](../dev/release-materials/provenance/xrt-session4-native-20261226.json)覆盖 22 个会话范例和 8 个测试。源码、自动选择、动态库、静态库模式输出一致。计入接口不匹配的拒绝测试后，Windows 通过 122 次 JIT、121 次独立运行。另在中文路径解压后运行了包内全部 85 个程序，并独立编译运行其中 5 个。

旧版会话流程仍需迁移。对候选目录执行 `xl check`，66 个范例中 46 个通过，74 个测试中 29 个通过，原有性能程序尚未通过。编译通过不代表运行验收完成。本包只收录已经验证的程序。XWORK 尚未接入本版，主线仍沿用原来的 25 包清单。

## 2026-12-26 XLLM-Session 4.0 单附件与源码还原

使用[源码还原脚本](../dev/extlibs/xrt-integration/xllm4-20261226/README.md)可以在空目录中重建 XLLM 和 XLLM-Session 的 4.0 预览版。脚本使用本地 xlang `957e5d961` 和 XRT `e8ce7fdc` 的 Git 对象，不依赖原验收盘。现有 25 包目录不变。生成的会话说明列出 67 个范例和预期输出。旧版自动执行器测试仍需迁移。

`Session.addReferenceAsset` 在一次调用中提交单个附件的键、内容摘要及字节数。它与 `ResultRef.addAsset` 共用校验代码，元数据在写入时复制。`single_asset_copy.xl` 验证 255 字节键名、嵌入零字节、非法摘要、超过 4 GiB 的长度、连续写入、分支复制及持久化。

[Windows 专项验收](../dev/release-materials/provenance/xrt-session4-asset-20261226.json)通过 6 个范例和 7 个会话测试，连同原生接口不匹配检查为 54 次 JIT、53 次独立运行。另从两个 Git 提交重建源码，抽验两包共 32 次 JIT、30 次独立运行。

静态库和动态库均用手写 C 对照 7 组操作，每组交替启动 7 对进程，每个进程先执行一次，再重复一万次。每次新建 `ResultRef` 相对 C 栈对象多 3 次 XRT 分配。使用 `addReferenceAsset` 或复用容器时差额为 0。重新还原后再次测得同样的分配计数。上游的普通 `malloc` 没有计入，xlang 耗时仍高于手写 C。

## 2026-12-26 模型与会话的 122 个范例

[Windows x64 压缩包](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/single469/xlang-model-4-win-x64.zip)自带命令行和两个 4.0 原生库。解压后打开 `README.md` 可按主题浏览全部会话范例及预期输出。在 `xl.exe` 所在目录依次运行下面的例子，可以看到两轮工具调用、超时后重试和单附件写入。均无需模型服务或密钥。

```powershell
.\xl.exe run extlibs/xllm-session/examples/offline_tools.xl
.\xl.exe run extlibs/xllm-session/examples/offline_retry.xl
.\xl.exe run extlibs/xllm-session/examples/single_asset.xl
```

工具调用由应用程序执行，结果写回会话后再发起下一轮请求。`tool_pause.xl` 示范如何在执行前暂停，`watch_rounds.xl` 展示流式事件。`usage_feedback.xl` 用 `uReported` 区分服务端报告的零值和缺失字段。`replace_request.xl` 展示了会话遇到非空请求时保留原消息，快照可以替换原请求。

[验收记录](../dev/release-materials/provenance/xrt-session4-lessons-20261226.json)按实际输入版本区分以下三组结果。

- Windows 先在加入单附件入口前验证 66 个会话范例和 37 个测试，覆盖源码、自动选择、动态和静态四种方式。含接口不匹配拒绝检查，共 414 次 JIT、413 次独立运行。新入口的四种方式另见[专项记录](#2026-12-26-xllm-session-40-单附件与源码还原)。
- 将含新入口的 ZIP 解压到中文路径后，55 个模型范例、67 个会话范例和 38 个会话测试均通过 JIT。其中全部 105 个会话程序和模型的 `checkpoint.xl` 另行编译为独立程序并运行。逐项核对了输出、输入清单和产物哈希。
- Linux x64 在仅启用回环接口的虚拟机中完成 36 个源码程序的 JIT 和独立运行，与 Windows 输出一致。其中 XLLM 有 3 个范例和 3 个测试，XLLM-Session 有 22 个范例和 8 个测试。这一批使用增加单附件入口之前的源码。

本次预览不含 XWORK 4.0。旧版会话执行器相关测试、完整的 Linux 验收和跨平台性能对照仍在进行。

## 2026-12-26 XWORK 4.0 工具执行与中断恢复

[还原和运行方法](../dev/extlibs/xrt-integration/xwork4-20261226/README.md) · [验收记录](../dev/release-materials/provenance/xrt-xwork4-recovery-20261226.json)

XWORK 使用 XLLM 与 XLLM-Session 4.0 预览包。独立目录中有 82 个教学范例，217 个公共函数已映射 201 个。新增的恢复接口可在执行前校验快照，或按准确的会话末尾序号结束中断的回合。要继续执行，先把每条记录的执行 ID 复制给对应的决定。实际恢复时还会检查当前会话，拒绝过期或错配的决定。

- 从 `executor_session.xl` 开始，复制工具定义后直接读取临时书目。执行器返回真时再检查 `success`，区分已交付的工具失败与调用本身出错。XRT `e3578708` 修复了缺失文件的错误残留。与上一份模型预览相比，50 个输入头文件中只有 `xwork.h` 变化。
- `agent_model.xl` 演示在发送前限制模型输出。`agent_phases.xl` 展示准备和完成阶段。使用本地传输回调的客户端限制在创建线程使用。`watch_tasks.xl` 和 `collect_notices.xl` 从启动事件读取代理编号，把任务交给正确的代理。
- 从 `resume_group.xl` 学习批量恢复。若决定直接结束，参考 `finish_interrupted.xl`。结束操作不会重试工具，失败时需要重新检查持久化进度。

重新还原的 58 个变更文件均与候选一致。Windows 已构建独立原生包，并核对 217 个公开定义。本次记录收录 21 个去重的源码 JIT 和独立运行结果，包含损坏图片、回调跨线程拒绝、工具失败后重试、快照错配和重复结束。尚未收齐全部范例与平台的验收结果。

XRT 的模块化测试已通过。单头测试中，固定的短等待可能在模型回调开始前结束。`a9e3fc89` 单独修正测试的同步顺序，生命周期专项连续通过三次。整套复跑仍有只读子代理和后台委派用例失败。技能目录、MCP 选择、工具结果写入的 16 个入口，以及旧测试迁移、性能对照和 Linux 验收仍待完成。正式包和运行目录保持原样。

## 2026-12-26 XWORK 4.0 运行阶段、路由与协议回归

[源码还原与检查](../dev/extlibs/xrt-integration/xwork4-20261226/README.md) · [分批验收记录](../dev/release-materials/provenance/xrt-xwork4-tests-20261226.json)

补齐模型路由、代理阶段、回调释放、只读子代理、配置默认值等回归。测试验证拒绝的路由无法进入传输层、回调返回后不能继续修改路由，以及准备阶段被拒绝时仍能读取最终结果。上下文重试额度耗尽后，回调只接收通知，无法继续重试。

- Windows 源码检查分批覆盖 82 个教学范例、85 个顶层测试和 2 个原生对照，每项均有 JIT 和独立程序的运行结果。逐项核对入口文件和预期输出。其中 63 个范例和 56 个测试使用早期候选，仍需在同一套最终依赖下重跑。
- 另行执行 MCP 标准输入输出管道和本地 HTTP 授权刷新，分别核对协议请求顺序。每种传输的 JIT 和独立运行记录均一致。
- Windows 原生包另测 17 个程序，共 50 次 JIT、49 次独立运行。常规用例覆盖自动、动态和静态链接，接口不兼容用例验证拒绝行为。
- XRT 修正取消测试后，同一个单头测试程序在第三次整套执行时通过。前两次的子代理与后台委派失败记录仍保留，尚不能确认高负载下稳定。

## 2026-12-26 XWORK 4.0 工具选择、摘要和技能复用

[预览源码与教学步骤](../dev/extlibs/xrt-integration/xwork4-20261226/README.md) · [Windows 验收记录](../dev/release-materials/provenance/xrt-xwork4-selection-20261226.json)

本批新增 5 个入口，预览覆盖 206/217。恢复 MCP 工具时先重新发现并核对工具身份。过期定义、授权失败、超时或取消时均不能使用该选择。提供摘要的超长结果可以显示摘要，短结果仍保留正文。技能参数与正文都相同时可以复用已提交的说明，每次仍须执行工具回调。

- Windows 源码模式的 3 个范例与 3 个测试均通过 JIT 和独立运行。还原后抽查其中 3 个。还原脚本也补齐了构建依赖的模板和 Windows 栈探测源码。
- 六个包用同一套源码重建。原生包在自动、动态和静态链接下复测这 6 项，另有接口不匹配拒绝测试，共 20 次 JIT、19 次独立运行。
- MCP 进程管道在源码、动态和静态模式下分别运行 JIT 与独立程序。六份记录完全一致，每次有 17 条协议消息，其中 9 次查询工具列表、3 次调用工具。恢复操作没有额外调用工具。

这批检查针对独立预览。Linux、长期运行和手写 C 对照另行验收。

## 2026-12-26 XWORK 4.0 技能文档和授权目录

[预览源码、范例和运行命令](../dev/extlibs/xrt-integration/xwork4-20261226/README.md) · [接口与运行记录](../dev/release-materials/provenance/xrt-xwork4-skills-20261226.json)

补齐技能文档与目录的 11 个函数。独立预览现已对照上游核实 217/217 个公共函数及 170 个常量。新增 4 个教学范例和 3 个测试，合计登记 89 个范例、91 个顶层测试和 2 个原生对照。

搜索时检查来源及工具、MCP 和权限要求，按标识稳定分页。页面在目录关闭后仍保留原有条目。调用和读取须再次核对文档摘要与权限。读取期间撤权、资源超限、重复提交或回调失败都不会交付内容。示例使用内存数据，真实存储的目录隔离、版本核验与常规文件检查由宿主负责。

- Windows 源码模式的 7 项均通过 JIT 和独立运行。自动、动态和静态链接另加接口不匹配拒绝测试，共通过 23 次 JIT、22 次独立运行。
- 从空目录重新还原并运行 3 个技能测试。16 组接口检查通过，包含声明、签名、布局和回调作用域变异。
- 隔离的 Windows x64 预览压缩包包含配套工具链和六个包。解压后核对 619 个文件，再执行资源读取、MCP 选择和接口不匹配测试，共通过 8 次 JIT、7 次独立运行。

以上为独立预览验收。Linux 已登记 182 个程序，待取得完整运行记录。桥接成本、长期稳定性和旧包迁移仍需验收。

## 2026-12-26 XWORK 4.0 性能对照与分配故障回归

[运行方法](../dev/extlibs/xrt-integration/xwork4-20261226/README.md) · [测量与回归记录](../dev/release-materials/provenance/xrt-xwork4-bench-20261226.json)

手写 C 和 xlang 通过相同的本地交换应答运行模型轮次。通知基准先用代理启动事件确定实际所有者，再创建任务和领取通知。补充技能头部检查、解析、参数展开、创建目录、查询、调用及读取的对照。

- Windows 的 61 个场景分组执行静态和动态链接，共 174 对进程。还原后对两种链接各复跑 61 项。分组样本中，8 项预热后 XRT 分配次数与 C 相同，53 项仍有额外分配。两种链接各项分配范围一致。完整模型轮次每轮多 29 次，普通技能搜索多 3 次。
- 单独在 XWORK 实现内部计数，46 个场景各执行 161 次，C 与 xlang 请求次数、字节数一致，结束时无未释放分配。该计数不含全部语言对象与回调开销。故障注入覆盖运行时的三把互斥锁、一个条件变量及视图创建，JIT 和 6 次独立运行均通过。
- 早期 201 个入口的恢复预览补跑 119 个程序。合并后 169 个程序的入口、编译输入与独立程序摘要已核对，共涉及 359 个扩展包输入文件。217 个入口版本单独复验。

并发构建期间的耗时样本仅供诊断。原生实现内部计数相等，仍不足以认定整个绑定没有额外开销。

## 2026-12-26 XWORK 4.0 复用技能结果页和模板参数

[源码与练习](../dev/extlibs/xrt-integration/xwork4-20261226/README.md) · [Windows 验收与原始样本索引](../dev/release-materials/provenance/xrt-xwork4-reuse-20261226.json)

`SkillCatalog.searchInto` 使用已有页的容量，翻页时只更新内容和游标。授权回调看不到写到一半的条目，不能递归写入同一页。`Skill.expandTemplate` 按已解析文档的参数名展开宿主提供的模板。该方法不读取技能正文，实际调用仍由目录检查权限。

Windows 静态和动态链接各测 9 项，每项交替运行 7 对进程，每个进程先执行 1 次再执行 128 次。下表为重复阶段每次操作的 XRT 分配次数和耗时中位数。计时期间还有其他构建任务，时间仅供诊断。

| 操作 | C 分配 | xlang 分配 | 静态 C / xlang 微秒 | 动态 C / xlang 微秒 |
| --- | ---: | ---: | ---: | ---: |
| 新建搜索页 | 0 | 3 | 0.066 / 14.855 | 0.070 / 15.347 |
| 复用搜索页 | 0 | 0 | 0.057 / 5.752 | 0.074 / 6.618 |
| 传入参数数组 | 3 | 4 | 2.934 / 6.386 | 2.913 / 6.346 |
| 复用文档参数名 | 3 | 3 | 2.855 / 5.370 | 2.873 / 5.639 |

预览现有 90 个范例和 92 个顶层测试。新增和相关 5 个程序通过源码 JIT 与独立运行，原生链接连同接口不匹配测试共通过 17 次 JIT、16 次独立运行。从空目录还原后复测 3 项。解压 Windows 预览并核对 620 个文件，再通过 8 次 JIT 与 7 次独立运行。两条复用路径达到了分配次数相同的目标，回调、跨语言调用及对象创建仍有额外成本。

## 2026-12-26 XLLM-Session 4.0 分叉会话与回调

[还原与验证说明](../dev/extlibs/xrt-integration/xllm4-20261226/README.md) · [Windows 运行记录与待迁移清单](../dev/release-materials/provenance/xrt-xllm4-session-hooks-20261226.json)

对原先未纳入预览检查的 34 项会话测试逐个运行，全部引用了旧接口。本批迁移 6 项，检查脚本已纳入 44/72 项。会话先生成请求，再由显式选择的模型客户端执行。父会话关闭、客户端释放且网络引擎退出后，分叉会话仍可生成包含原始历史的请求。测试还覆盖回调覆盖顺序、循环引用、事件回调继承与策略默认值。

Windows 6 个程序的源码 JIT 和独立运行均通过。原生模式包含自动、动态和静态链接，连同接口不匹配检查共通过 20 次 JIT 和 19 次独立运行。空目录还原后重复通过 6 项源码 JIT 和独立运行。再次还原 XWORK 联合包，核对本批 7 份输入与上一版全部 XWORK 文件。剩余 28 项会话测试、原有 C 对照与 Linux 复验单独跟踪。

## 2026-12-26 XLLM-Session 4.0 模型调用与摘要重试

[使用说明与练习](../dev/extlibs/xrt-integration/xllm4-20261226/README.md) · [Windows 试用包摘要、运行记录和待迁移清单](../dev/release-materials/provenance/xrt-xllm4-session-dispatch-20261226.json)

新增离线范例 `compact_gain.xl`，会话范例共 68 个。相同的模型回复交给两段历史，短对话返回 `compaction_no_gain`，较长对话成功提交摘要。两次都保留最后一轮的回答。调用者必须先结束压缩事务，才能重新读取历史条目。另有回环测试让模型先生成不合格的摘要，验证失败后可以再次发起压缩。

本批迁移 7 个测试，累计 51/72 项。覆盖两个模型之间的选择、分叉、超时回滚、恢复后保留预算、五个压缩回调的顺序和回调视图失效。Windows 上通过 7 项源码 JIT 与独立运行并还原复验，原生模式含两组接口不匹配检查共通过 25 次 JIT 和 23 次独立运行。新增范例另通过源码 JIT 与独立运行。

Windows x64 联合试用包沿用上一版的 619 个文件，更新会话说明并加入新范例，解压复核 621 个文件。使用包内工具运行 3 个摘要范例及接口不匹配检查，通过 11 次 JIT 和 10 次独立运行。其余 21 项会话测试和模型执行器 C 对照仍需迁移。上述新增内容尚未计入 Linux 验收。

## 2026-12-26 XLLM-Session 4.0 离线交换与 C 对照

[运行说明](../dev/extlibs/xrt-integration/xllm4-20261226/README.md) · [Windows 验收及待迁移清单](../dev/release-materials/provenance/xrt-xllm4-session-exchange-20261226.json)

迁移 8 个原来依赖模拟驱动的测试，累计纳入 59/72 项。由客户端注入模型回复，检查回调视图到期、应答所有权、超时回滚、替换客户端、存档恢复、跨对象循环引用、转发至回环服务，以及工具在两轮请求间只执行一次。会话的 C 对照直接调用 XRT，验证工具结果乱序到达和重复提交、压缩回调拒绝、分叉后超时以及状态恢复。完整检查模式现已包含这份 C 对照。

Windows 源码模式的 8 个测试与 1 个 C 对照全部通过 JIT 和独立运行。原生模式使用自动、动态和静态链接，含两组接口不匹配检查共通过 31 次 JIT、29 次独立运行。干净目录还原并复测全部 9 项。联合还原后核对本批 10 份输入和 223 个 XWORK 文件。Linux 上的这批新增检查仍待复验。

## 2026-12-26 XLLM-Session 4.0 全部会话测试迁移与限轮范例

[运行与练习](../dev/extlibs/xrt-integration/xllm4-20261226/README.md) · [Windows 预览包与检查记录](../dev/release-materials/provenance/xrt-xllm4-rounds-20261226.json)

最后 13 个会话测试已迁移。新增 `round_limit.xl` 演示一次只允许模型回答一轮，达到上限后保留工具结果，再次调用时直接请求最终回答。测试还覆盖未完成工具调用的保存和恢复、令牌取消、连接提前断开、流式事件和回调视图失效。4.0 已移除会话渲染回调，本批改为分别验证请求副本、临时改写、工具配对和最新系统提示词的实际发送内容。

检查脚本从登记表选取全部测试，并逐项比对源码目录。XLLM 登记 55 个范例、34 个测试和 2 个 C 对照，XLLM-Session 登记 69 个范例、72 个测试和 1 个 C 对照。原生模式会额外核对安装目录的范例并验证接口不匹配。5 项清单测试覆盖遗漏、重名、未登记文件和安装内容过期。

Windows 上本批 13 个测试和新增范例通过源码 JIT 与独立运行，空目录还原后再次通过。原生模式分三组检查 13 个测试，含接口不匹配共通过 45 次 JIT、42 次独立运行。联合试用包解压核对 622 个文件，运行两包的快速检查，通过 28 次 JIT 与 26 次独立运行。以上数据来自分批验证，仍需两包全量复跑、Linux 补测和原性能程序迁移。

## 2026-12-26 Linux x64 上的 160 个模型与会话程序

[复核命令](../dev/extlibs/xrt-integration/xllm4-20261226/README.md) · [运行目录、工具链与逐程序索引](../dev/release-materials/provenance/xrt-xllm4-linux-160-20261226.json)

Linux x64 模拟环境在回环网络上运行 55 个 XLLM 范例、67 个 XLLM-Session 范例、38 个会话测试。全部 160 个程序通过 JIT 和独立运行，产生 160 份独立编译输入记录。逐项比对先前的 Windows 源码运行报告，入口、导入的辅助范例和输出一致。源码比较允许 CRLF 与 LF 的差异。早期 Windows 编译报告可能使用不同版本的绑定，当前 Windows 全量重跑单独记录。

新增检查器会核对客体输入清单与还原源码、登记表、编译依赖、每次运行的输出、执行顺序和结束状态。6 项检查器测试通过。仅给出这一批时，要求全量覆盖的检查会如期拒绝，还需 73 个源码程序。原生链接、共享模块和性能验收另行统计。

## 2026-12-26 单独还原 XLLM 时也检查交换回调的创建线程

[还原说明](../dev/extlibs/xrt-integration/xllm4-20261226/README.md) · [Windows 复验记录](../dev/release-materials/provenance/xrt-xllm4-creator-20261226.json)

原来的联合预览在叠加 XWORK 补丁时才加入创建线程检查。单独还原 XLLM 和 XLLM-Session 会少两处适配层修改。现在将这两处修改前移至双包还原步骤。原生检查也会在运行前核对已安装适配层，旧源码与当前运行包混用会被拒绝。

重新还原后，双包的 115 个 XLLM 文件和 164 个会话文件与联合目录一致。联合还原前后的 4,559 个文件逐个核对，内容未变。沿用 XWORK 的 C 工作线程测试，去除对 XWORK 的导入和 ABI 断言，单独验证 XLLM。源码、自动、动态、静态四种模式均通过 JIT 与独立运行，跨线程调用被拒绝，随后创建线程正常执行。另外两包共 8 个程序通过源码快速检查。

`pass25e-403`、`405` 和 `406` 的 Linux 双包输入及此前启动的 Windows 双包源码全量运行沿用调整前的版本。它们的记录仅用于对应版本。已安装的 Windows 联合试用包原本就带有这项保护。

## 2026-12-26 XLLM 4.0 默认请求、TLS 回环与模型对照

[复验方法](../dev/extlibs/xrt-integration/xllm4-20261226/README.md) · [Windows 样本与输入记录](../dev/release-materials/provenance/xrt-xllm4-wire-20261226.json)

4.0 默认请求省去未指定的推理设置。用模型名 `local` 和消息 `hello` 生成的正文为 151 个 ASCII 字符。测试同时对照完整 JSON 与单独使用 XRT 的 C 程序。此前全量源码检查还暴露出还原目录缺少 TLS 教程身份文件。现在从锁定的 xlang 提交提取该文件，验证本机 HTTPS 成功和主机名错误时拒绝连接。

从空目录还原双包和 XWORK 联合目录，双包 279 个文件一致。四个专项程序在源码模式通过 4 次 JIT、4 次独立运行。原生模式计入 ABI 与符号不匹配测试后通过 14 次 JIT、13 次独立运行。

`check.py --model` 检查 118 种模型操作，静态和动态各运行一对进程，每个进程测量首次调用和后续 8 次调用。两种链接模式都观察到 71 项热路径有额外 XRT 分配，47 项分配次数相同。正文与别名又各跑 7 对进程，每对热路径 128 次。两者每次均比手写 C 多分配一个引用计数对象。当前样本用于定位成本，尚未通过零开销验收。

## 2026-12-26 XLLM-Session 4.0 核心与文件性能对照

[复验方法](../dev/extlibs/xrt-integration/xllm4-20261226/README.md) · [Windows 对照记录](../dev/release-materials/provenance/xrt-xllm4-session-core-20261226.json)

还原后使用 `check.py --session-core`，分别选择静态和动态链接。102 个会话场景和 6 个文件场景均在两种链接方式下跑通，每项测一对进程的首次调用和后续 8 次调用。逐个复核 216 份报告、原始样本、输入及独立程序哈希。联合还原前后各 4,560 个文件，只有会话的三份对照源码和分组脚本发生变化。

初测发现五个场景沿用旧版行为。现在为用量显式设置上报标记，分别检查超限时的实时请求与快照。重复向非空请求写入视图会返回参数错误并保留原消息。需要同时读两份历史时各建一个请求。

静态和动态两组均有 58 项出现额外 XRT 分配，50 项分配次数相同。两端都保留独立文本时，`copyStyle` 和 `copyOwned` 未增加分配。重复写入视图的拒绝路径连同请求创建和关闭每次多分配 4 次，准备好的两份视图只读计数时没有额外分配。短测用于定位成本，旧驱动和回调等场景仍需迁移。

## 2026-12-26 XLLM-Session 4.0 压缩策略与回调成本

[策略复验](../dev/extlibs/xrt-integration/xllm4-20261226/README.md) · [Windows 分配记录](../dev/release-materials/provenance/xrt-xllm4-strategy-20261226.json)

单独运行 `xllm-session-strategy` 的 12 个场景，检查策略安装、交替替换、分叉后清除、切分、序列化、构造提示词、评估和提交。分叉上的提交每次产生一条通知，原会话的摘要代数保持为零。清除分叉的策略后，在原会话提交时仍能收到一次通知。提交摘要时显式记录的 30 个输入和 5 个输出 token 与通知一致。

静态和动态各 5 对进程，热路径每个进程 64 次。两种链接的 24 份结果均已重算，240 条进程样本均来自对应独立程序。读取默认策略和清除空策略的分配次数与手写 C 相同。另 10 项有额外分配，其中安装并清除单个回调每次多 6 次，同时安装并清除五个回调多 16 次。分叉并提交且执行五个回调多 5 次。

## 2026-12-26 XLLM-Session 4.0 会话事件与回调开销

[事件复验](../dev/extlibs/xrt-integration/xllm4-20261226/README.md) · [Windows 分配记录](../dev/release-materials/provenance/xrt-xllm4-events-20261226.json)

事件组包含 12 项。静态和动态链接各测 5 对进程，每个进程测首次执行及后续 64 次。初测中 C 和 xlang 都发现截断到零时没有截断通知。上游在这个分支直接清空会话。改为连续写入两条消息，按第一条的实际序号截断，核对截断通知、保留条数及序号。另行检查清空事件、分叉后的事件继承和模型调用期间拒绝移除处理器。

两种链接各 3 项分配次数与 C 相同，另 9 项存在额外分配。安装再移除、交替替换处理器每次都多 4 次分配。注册后执行开始回合、添加消息、清空会话这一组操作多 1 次。在回调内读取统计快照仍多 1 次。移除处理器后再执行同样操作没有额外分配。

## 2026-12-26 Windows x64 上的模型和会话全量程序复验

[复验命令](../dev/extlibs/xrt-integration/xllm4-20261226/README.md) · [输入与程序记录](../dev/release-materials/provenance/xrt-xllm4-windows-20261226.json)

XLLM 4.0 的 55 个范例、34 个测试、2 个 C 对照，以及 XLLM-Session 4.0 的 69 个范例、72 个测试和 1 个 C 对照，共 233 个程序，在带创建线程检查的源码目录逐个通过 JIT 和独立运行。原生试用包的 622 个文件逐一与压缩包比对，124 个范例均直接运行已解压的副本。

| Windows x64 运行方式 | 程序数 | JIT | 独立程序 |
| --- | ---: | ---: | ---: |
| 双包源码 | 233 | 233 | 233 |
| 试用包的自动、动态、静态链接 | 233 | 699 | 699 |
| 两包各自的 ABI 与符号不匹配检查 | 2 | 4 | 2 |

原生首轮 235 项有 234 项通过，旧测试目录缺少 TLS 教学身份文件，导致 1 项导入失败。最终记录取首轮的 233 项和修复后目录的 2 项，后者为 TLS 回环和新增默认正文断言的 C 对照。原始失败及旧版对照均保留。逐个核对编译输入、产物、链接库和预期输出，源码与原生验证共用的 239 份源码输入一致。两端还分别拒绝 3 个错误用法。XWORK、Linux、性能和正式安装分开验收。

## 2026-12-27 XWORK 4.0 技能分页版的 Windows 全量回归

[输入、输出及独立程序记录](../dev/release-materials/provenance/xrt-xwork4-windows-20261227.json)

以 XRT `e3578708` 为基线，技能分页版的 90 个范例、92 个测试和 2 个手写 C 对照均通过 Windows x64 源码 JIT 和独立运行。核对 184 份独立程序的哈希和 376 份实际编译输入，程序哈希互不重复，所有输入与当时还原的联合目录一致。

复用结果页前的 182 个程序逐项复核，输出与分页版相同。新加入 `skill_page.xl`、`skill_reentry.xl`，分别验证分页读取和授权回调期间拒绝递归写入。此处只计入 Windows 源码运行。后续的带键重连版本单独验收。

## 2026-12-27 XWORK 4.0 使用幂等键重连模型网关

[运行方法和使用条件](../dev/extlibs/xrt-integration/xwork4-20261226/README.md) · [原生映射及验收记录](../dev/release-materials/provenance/xrt-xwork4-reconnect-20261227.json)

在已按幂等键去重的网关上，路由回调可调用 `route.enableReconnect(key, identity)`。默认关闭。范例 `examples/reconnect_model.xl` 让模拟网关第一次返回 503，重连时核对操作键、身份与请求正文。结果为两次发送、零次重新生成。更换身份或键、取消等待、拒绝和异常路径另有测试。

路由回调结束后，网关仍可在释放路由前使用键和身份。普通调用复用回调组中预留的空间，嵌套调用单独分配。故障注入验证内层分配失败、再试和外层键保持有效。此验证只覆盖这段存储的分配行为。

本次还原锁定 XRT `e4fc359f`，较分页版仅两个 XWORK 输入头有变化。核对 217 项函数、172 项常量和 16 项工具测试。Windows x64 专项的 8 个程序全部通过源码 JIT 和独立运行。原生包自动、静态和动态模式加上 ABI 与符号不匹配的反向测试，共通过 26 次 JIT 和 25 次独立运行。复核编译输入、产物和解压后 623 个文件。尚未计入重连版全量、Linux 或真实网关结果，未替换运行目录。

## 2026-12-27 25 包源码版联合试用

[Windows x64 源码试用包](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/cohort516/xlang-xrt25-source-windows-x64-856-work4.zip) · [离线范例和接口手册](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/cohort516/xrt25-856.html) · [复验记录](../dev/release-materials/provenance/xrt-work4-source25-20261227.json)

解压后在含 `xl.exe` 的目录运行以下命令。不需要模型账号。模拟网关第一次返回 503，重连后输出第二行 `收到 2 0`。有关键和身份的使用条件见[重连说明](#2026-12-27-xwork-40-使用幂等键重连模型网关)。

```powershell
.\xl.exe run extlibs/xwork/examples/reconnect_model.xl
```

- [完整还原脚本](../dev/extlibs/xrt-integration/xwork4-20261226/prepare_all.py)保留六包预览的依赖关系，补齐其余 19 个扩展包。更新 XACME 的来源与 API 映射版本以及 XMQTT 检查点记录后，逐项复核上游输入、声明和包依赖。两次独立还原的 8,851 个文件内容一致。
- 25 包通过同一编译单元的联合导入。856 个独立程序、10 个辅助文件全部通过 `xl check`。另含 46 个分步练习、6 个 HTTP 应用和 7 个迁移范例。每包三个入门程序通过 JIT 与独立运行，核对 75 个独立产物和 660 个不同的 SDK 输入。
- 手册收录 15,182 条声明，逐项检查 856 份源码下载，其中 104 份需要多个源码文件。离线 Chromium 验证三个窗口宽度、命令平台切换和复制。试用包在中文路径解压后，1,714 个文件均与清单一致。使用该包复跑 7 个程序，其中 WebSocket 广播范例从手册的三文件下载包运行。
- ZIP 的 SHA-256 为 `dbffab8afd68244fa9b986bef905183ac2aff52aca8f0b782a337f8a695f3c16`。这是 Windows 源码版的专项验收。全部程序运行、原生版、Linux 和性能对照单独记录。正式安装目录未变动。

## 2026-12-27 补齐 25 包的性能和迁移测试文件

[还原与复验命令](../dev/extlibs/xrt-integration/xwork4-20261226/README.md#复验迁移和性能程序) · [版本与结果](../dev/release-materials/provenance/xrt-work4-fixtures25-20261227.json)

首次从还原目录构建 XCRON 性能程序时缺少 `test/xrt/paired_sample.xl`。现已补入这份计数声明、25 包联合导入程序、两个 HTTP 文件和 Redis 回环测试。Redis 案例使用 `import xredis as redis`，同步带入接受此写法的迁移检查和单元测试。全新还原共 8,856 个文件，扩展包内容与前一版相同。

Windows 下，XCRON、XHTTP-Policy、XJWT 和 XOAUTH2 的四个计量程序通过导入检查。XCRON 表达式编译和匹配分别使用静态与动态链接，均按 7 对进程、每次热测 128 轮运行并通过结果复核。另通过 7 个工具测试、源码版 25 包联合运行和 4 项 HTTP 所有权及 Redis 连接迁移程序的 JIT 与独立运行。

## 2026-12-27 25 包原生版联合试用

[Windows x64 原生试用包](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/cohort516/xlang-xrt25-windows-x64-878-work4.zip) · [离线手册](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/cohort516/xrt25-878.html) · [逐包数据和文件摘要](../dev/release-materials/provenance/xrt-work4-native25-20261227.json)

将 ZIP 解压到独立目录，使用包内的 `xl.exe`。三个新范例依次演示工具定义占用的请求预算、压缩收益判断和带幂等键重连。各程序的环境要求、预期输出和可单独下载的源码见离线手册。

```powershell
.\xl.exe run extlibs/xllm/examples/request_conditions.xl
.\xl.exe run extlibs/xllm-session/examples/compact_gain.xl
.\xl.exe run extlibs/xwork/examples/reconnect_model.xl
```

| 项目 | Windows x64 结果 |
| --- | --- |
| 打包 | 25 个包。XACME 由编译器提供，其余 24 包均带静态归档和动态库 |
| 独立程序 | 保留旧版 858 个入口路径，另增 XLLM 3 个、XLLM-Session 7 个、XWORK 10 个 |
| 编译和链接 | 890 个文件通过检查，联合导入程序使用 24 份归档，JIT 和独立运行均输出 `xrt import check` |
| ABI 与常量 | 核对 3,352 个函数声明、1,189 个结构记录、5,370 个字段、118 种回调。3,064 项公开常量通过 JIT 和独立运行 |
| 静态引用 | 3,296 项有调用或引用路径，9 项等价实现、4 项跨包共用、43 项宿主提供，未发现缺项。此处按产品计数，实际执行覆盖另计 |
| 共享模块 | 每包按两种链接方式构建消费程序，共 50 个模块。每个调用两次后核对模块与相关动态库已卸载 |
| 离线手册 | 16,185 条声明，878 份源码 ZIP 与安装输入逐一匹配，其中 109 份含多个源码文件。离线浏览器验证三种宽度和命令切换 |

ZIP 的 SHA-256 为 `c3e5cbcc21281938b731d4ba9935e6b2e294de99f2f3b231c72282a8baeadcd1`。解压至中文路径后核对 1,959 个文件，复跑 7 个程序，含从手册下载的三文件广播范例。全量运行、Linux、性能、IDE 安装和正式交付另行验收。

## 2026-12-27 原生试用版的 138 组性能对照

[逐项计时与分配记录](../dev/release-materials/provenance/xrt-work4-bench25-20261227.json) · [对应的 878 程序试用包](#2026-12-27-25-包原生版联合试用)

Windows x64 上用 49 个独立程序对比手写 C 和 xlang。XACME 测宿主实现，其余 24 个包分别测静态和动态链接。每组运行 7 对进程，各记录第一次操作和热测 128 轮，共 1,932 个进程。通过 `--verify-only` 验证原始样本与编译输入，又从每一条进程输出重新计算了冷、热两组中位数。

| 选取的操作 | 手写 C 每轮分配 | xlang 每轮分配 |
| --- | ---: | ---: |
| XLLM 创建消息 `message` | 0 | 3 |
| XLLM-Session 创建配置 `configOwner` | 0 | 3 |
| XLLM-Session 读取状态名 `state` | 0 | 1 |
| XWORK 读取快照 `snapshot-row` 和 `snapshot-value` | 0 | 0 |
| XHTTP-Client 创建客户端 `open` | 99 | 101 |
| XHTTP-Client 带已有 TLS 配置创建 `open-tls` | 9 | 11 |

表中为热测中位数，所列操作在静态和动态链接下的分配结果一致。全部操作有 93 组的 XRT 分配与重分配中位数与 C 相同。其余 45 组分布在 12 个包，其中 XHTTP 占 16 组，XMAIL 占 6 组。与[上次相同的 138 组](#2026-12-25-windows-25-包-138-组性能对照)相比，仅 XWS-Server 的两组回环分发出现小幅计数波动，仍各多约一次分配。

计数相同仍可能有时间成本。例如静态 XWORK 的 `snapshot-value` 两边均未分配，耗时中位数分别为 0.069 和 1.508 微秒。测量期间有其他构建任务并行运行，时间数据只用于定位后续检查方向。

## 2026-12-27 手册新增范例与 XWORK 源码回归

[范例路径与复验记录](../dev/release-materials/provenance/xrt-work4-examples20-20261227.json) · [原生版离线手册](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/cohort516/xrt25-878.html)

从原生版手册逐一提取相对 858 程序版新增的 20 个范例，分别放入独立的中文路径。XLLM 有 3 个，XLLM-Session 有 7 个，XWORK 有 10 个。包含辅助代码在内共 24 份不同的源文件。所有程序均通过检查、JIT 和独立编译运行，输出与预期一致。另核对了每次编译实际使用的源文件、静态库和可执行文件摘要。

Windows x64 下另用不预装扩展的编译器对 XWORK 源码运行 91 个范例、94 个测试和 2 个 C 对照。187 项均通过 JIT 和独立运行。逐个核对 187 个独立程序及其编译清单，共涉及 952 个不同的输入和产物路径，其中 379 个绑定目录下的输入文件与 25 包源码树一致。

两次运行的范例有重叠。源码回归使用单独还原的 6 包环境，原生库的三种链接方式和 Linux 结果另计。

## 2026-12-27 本机 IDE 与语言服务

[本机试用步骤](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/desktop522/preview/README.md) · [模型重连示例](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/desktop522/preview/lessons/xwork/examples/reconnect_model.xl) · [运行截图](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/desktop522/proof-2/reconnect-model.png) · [核对记录](../dev/release-materials/provenance/xrt-work4-desktop25-20261227.json)

独立目录用于比较 4.0 包和旧版 SDK，保留本机资源及单独的设置，不替换仓库的 `release/`。请从试用目录运行配套的 IDE。重连范例在本地模拟网关，终端应依次显示 `重连` 和 `收到 2 0`，首次构建需要另计时间。

语言服务完成 39 项检查，包含 25 包各一项、4 个 HTTP 调用、9 个 MQTT 重载，以及回调参数上的 `route.enableReconnect`。核对跳转、悬停、签名、补全、删除后恢复及再次检查。试用目录清单共 2,325 个文件，所用扩展声明共 16,185 项。

IDE 以隐藏窗口逐包运行独立范例。一次遍历中有 10 个包成功退出，其余 15 个包使用相同参数复跑后通过。另两次连续检查提前结束。高负载下出现了任务日志报告成功、诊断进程却返回 1 的情况，IDE 对等待任务有 30 秒的限制。只把任务成功且进程正常退出的记录计入结果。

另测指南里的 3 个新范例。默认设置下进程均返回 1，关闭自动诊断后 3 个进程均返回 0。52 份图形运行日志都有 libpng 的 iCCP 警告。仍需在低负载下复核连续运行。

## 2026-12-27 XHTTP 复用查询备份

[第 94 个 XHTTP 范例](../lib/bindings/xhttp/examples/reuse_query_snapshot.xl) · [行为说明](../lib/bindings/xhttp/README.md) · [Windows 回归与性能数据](../dev/release-materials/provenance/xrt-query-reuse-20261227.json)

用 `saved.replaceFrom(query)` 把每次请求的查询字段复制到同一个容器，原查询可以立即关闭。保存重复键及其顺序、二进制名称和值、无等号项和显式空值。目标沿用自己的限制和容量，自己复制给自己时保持原样。关闭的对象在修改前即被拒绝。开始替换后，若分配失败或内容超限，目标为空。需要在失败时保留旧值的场景仍可先用 `clone()`。

Windows x64 下验证教学范例、快照契约和分配失败重试。源码、自动选择、静态链接和动态链接共 12 次 JIT 和 12 次独立编译运行。覆盖两处扩容分配失败、第二个字段超限、原始字节和容器再次使用。48 项工具单元测试通过。

| 复制并读取四项 | 静态 C | 静态 xlang | 动态 C | 动态 xlang |
| --- | ---: | ---: | ---: | ---: |
| 每轮克隆的分配次数 | 3 | 5 | 3 | 5 |
| 复用备份的分配次数 | 0 | 0 | 0 | 0 |
| 复用备份的耗时中位数（微秒） | 0.516 | 23.584 | 0.495 | 23.431 |

复用组在计时前准备目标容器和字段缓冲区，每轮重新复制并逐字段校验。以上为 7 对进程、每进程热测 128 次的中位数。复用组重分配中位数也为零。并行构建会影响计时。XHTTP 两种链接方式共 26 组，其中 10 组的热测分配和重分配中位数与 C 一致。已从原始样本复算并核查编译输入。

## 2026-12-27 Linux 上的 XLLM 4.0 本机 HTTPS 与 C 对照

[Linux x86_64 运行记录](../dev/release-materials/provenance/xrt-work4-linux-model-20261227.json) · [还原联合源码树](../dev/extlibs/xrt-integration/xwork4-20261226/README.md#一起还原-25-个包)

早先一组 59 个程序中有 58 个通过，`trust_loopback.xl` 因虚拟机缺少标准库教学范例里的 `tls_lesson_identity.xl` 而在导入阶段失败。本次在隔离环境中补齐该文件及其相对路径，核对独立程序的编译清单确实读到相同的源文件。

4 个程序分别验证本机 HTTPS 信任设置与主机名不匹配、客户端默认值与四种离线 JSON 格式、交换响应的所有权及视图失效、固定缓冲区与重试判定。全部通过 JIT 和独立运行。虚拟机只启用回环网络。试用源码与另一组 229 个模型和会话程序的 265 份输入一致，结果分开记录。

## 2026-12-27 三个模型相关包同步至主线

[迁移指南](xrt-model-4-migration.md) · [25 包清单与验收记录](../dev/release-materials/provenance/xrt-models-main-20261227.json)

主线绑定、依赖版本锁、声明清单与 XRT 上游基线一起升级。XLLM、XLLM-Session 和 XWORK 统一采用 4.0.0，包 ABI 分别为 3、7 和 24。XACME 和 XMQTT 的来源记录一并刷新。上游 50 份头文件与此前的主线相比有 6 份变化，分别是三个模型相关包的实现头和声明头。

按产品计入 3,352 项函数声明，静态调用或引用可追踪 3,296 项，9 项等价实现、4 项共用、43 项由宿主提供。三包的字段校验覆盖 102 个非枚举记录，另核对了 22 个具名回调。新增检查会拒绝工具调用字段的类型变化、批量执行器的参数漂移及未登记的新记录。440 项工具测试通过。

[生态联合用例](../test/eco/agents.xl)已改用会话保存系统提示，并分别核对系统和用户消息。原有写法在 4.0 的请求构建步骤返回失败。该用例和模型交换、会话问答、智能体重连、查询备份复用四个范例分别在 Windows x64 源码和原生包环境通过检查、JIT、独立编译及运行。对照编译输入确认了实际使用的包及其产物。

879 个独立程序和 12 个辅助源文件通过编译检查，25 包联合导入通过。上方 878 程序版的下载内容保持原样。新的运行验收、旧包替换及正式安装另行记录。

## 2026-12-27 Windows 逐项运行 878 个程序

[运行记录与分包数量](../dev/release-materials/provenance/xrt-work4-runs878-20261227.json) · [试用版手册](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/cohort516/xrt25-878.html)

25 个包的 878 个程序逐项通过 JIT 和独立编译运行，两种方式的输出均与预期一致。核验了 878 个不同的可执行文件及其编译清单。每份清单都包含对应范例，合计使用的 1,660 个包内文件与试用压缩包中的文件逐字节一致。另外 3 个输入来自本机 Windows 系统目录，已单独核对文件哈希。

本次计数排除了 12 个辅助文件。主线新增的 XHTTP 查询备份复用范例在后续版本中单独验收。

## 2026-12-27 Windows 25 包联合验证与旧版迁移演练

[接口、共享模块和迁移记录](../dev/release-materials/provenance/xrt-migration879-20261227.json) · [4.0 迁移指南](xrt-model-4-migration.md)

从本机 SDK 复制 218 个包到隔离目录。保留 196 个原包，替换 8 个同名包，移除旧的 `crontab` 与 10 个 `xhttp.*` 包，新增 17 个包，迁移 `volc.core`、`volc.phone` 和 `volc.sts`，最终共 224 个包。原 SDK 保持不变。

- 25 包联合程序在升级目录通过 JIT 和独立运行，独立程序选中 24 个静态归档。55 个相关教学程序全部通过，两种运行方式输出相同。另核对 4 对 MQTT 和 Redis 程序、6 个 HTTP 应用及 4 个 HTTP 的 C 对照程序。
- ABI 核对覆盖 3,352 个函数、1,189 个记录类型和 5,370 个字段。3,064 个常量断言分别通过 JIT 和独立运行。25 个包各用静态和动态两种方式构建调用模块，50 个模块各调用两次，随后验证卸载。
- 升级前已有的 `xge_shape_ex` 依赖冲突仍存在。它需要 `_xge_native` 2.0.0、ABI 1，实际为 3.0.0、ABI 2。演练未替换这两个包。

本轮使用包含 879 个独立范例的候选目录。合入主线时仅删去了 `watch_rounds.xl` 和 `tool_pause.xl` 末尾的空行，两份最终文件都已在源码和安装目录分别通过 JIT 与独立运行。提交后重新核对主线 25 个包的锁与上游输入。

## 2026-12-27 Windows 879 程序试用版

[压缩包摘要、范例计数与运行结果](../dev/release-materials/provenance/xrt-trial879-20261227.json) · [下载与使用](#879-程序试用版)

本次将 XHTTP 的查询备份复用加入试用包，XHTTP 独立范例增至 94 个。核对全部 1,960 个压缩包文件、25 个包和 24 份静态变体。重建接口索引时，4 个编译器头文件与旧快照有差异。已按当前源码重新构建导出工具，检查 1,203 个构建输入，生成 16,186 条扩展接口记录。

手册中 879 份源码下载均与安装目录一致，其中 109 份包含多个文件。解压到含中文和空格的路径后，10 个代表程序通过 JIT。另将相对 878 版新增或变动的三个范例 `reuse_query_snapshot`、`tool_pause` 和 `watch_rounds` 分别从手册下载到独立目录，验证 JIT 和独立运行的输出，并核对每份编译清单实际使用的源码与归档。

## 2026-12-27 离线手册与实际运行输出核对

[复验记录](../dev/release-materials/provenance/xrt-guide-runs-20261227.json) · [检查工具](../tools/check_xrt_portable.py)

在现有归档检查命令的 `--guide` 后可增加以下选项。默认仍可仅复验归档和源码下载。

- `--stage-report` 指向 `check_xrt_examples.py` 生成的 `report.json`。核对运行包摘要、编译器和头文件、每份范例源码的哈希、检查结果及程序和辅助文件分类。
- `--run-report` 同时提供 `check_xrt_sample_runs.py --reviewed` 的全包运行报告。核对报告与编译检查的对应关系、程序集合、静态归档和手册中的每项预期输出。局部运行、跨版本混用或 JIT 与独立程序输出不一致都会报错。

用 878 版压缩包及配套报告复验，手册中全部 878 项输出均匹配。879 版的 891 份源码与工具链也已核对。将旧运行报告与新版编译检查混用时，工具按预期拒绝。此命令读取既有报告，不会再次执行程序。

## 2026-12-27 XLLM 复用消息对象

[问答范例](../lib/bindings/xllm/examples/reuse_message.xl) · [消息生命周期测试](../lib/bindings/xllm/test/part_message.xl) · [运行与性能记录](../dev/release-materials/provenance/xrt-message-reset-20261227.json)

`Message.reset(role)` 清空当前消息并设置下一条消息的角色。它在已有对象上调用 `xllmMessageUnit` 和 `xllmMessageInit`。同一对象的别名看到新状态，已复制到请求的消息和之前移交给共享对象的内容继续有效。复用结束后仍需关闭消息。

源码和安装包分别通过一个契约程序和三个范例的 JIT 与独立运行，覆盖跨线程拒绝、重复重置、关闭后拒绝访问、片段和工具清理、深复制与移交。48 组工具测试共 443 项通过。新增的第 56 个 XLLM 范例随主线提供，早先的 879 程序压缩包不含此接口。

Windows x64 上每项运行 7 对进程，每个进程测首次调用及 128 轮热调用。表中为热调用中位数，分配和时间均按每轮计算。

| 操作 | 静态链接 XRT 分配（C / xlang） | 动态链接 XRT 分配（C / xlang） | 静态耗时（C / xlang，微秒） | 动态耗时（C / xlang，微秒） |
| --- | ---: | ---: | ---: | ---: |
| 每轮创建并关闭 | 0 / 3 | 0 / 3 | 0.043 / 9.879 | 0.041 / 9.527 |
| 重置已有对象 | 0 / 0 | 0 / 0 | 0.041 / 1.509 | 0.038 / 1.478 |
| 重置并写入短文本 | 0 / 0 | 0 / 0 | 0.204 / 2.196 | 0.194 / 2.184 |

复用场景把对象的首次创建和最后关闭移到计时区外。XRT 的计数器只统计其跟踪的分配，无法据此推断整个进程没有其他分配。复用路径仍有可测的调用耗时差异。

## 2026-12-27 Windows 880 程序试用版

[压缩包与运行记录](../dev/release-materials/provenance/xrt-trial880-20261227.json) · [试用包与手册](#880-程序试用版) · [复用性能对照](#2026-12-27-xllm-复用消息对象)

在 879 版的基础上加入 `xllm.Message.reset(c_uint role)` 和独立问答范例。命令行工具、动态库、静态归档和包清单与上一版逐字节一致。手册接口索引含 16,187 条记录，已将新方法的签名与声明位置对应。

核对压缩包的 1,961 个文件、工具链、编译检查清单和全部 880 份范例下载。解压到带空格的中文路径后，11 个代表程序通过 JIT。再从手册单独下载新增的 `reuse_message.xl`，通过 JIT 和独立运行，输出为两行 `几点出发？` 和 `八点。`。

## 2026-12-27 Windows 880 版 ABI 与模块卸载

[验收记录](../dev/release-materials/provenance/xrt-abi880-20261227.json) · [对应试用包](#880-程序试用版)

- 25 个包共 3,352 个函数声明。核对 1,189 个记录类型、5,370 个字段和 118 种回调。3,064 个常量的 JIT 与独立程序断言均通过。
- 联合导入程序分别通过 JIT 和独立运行。逐一复核独立程序使用的 24 份静态归档，XACME 由宿主提供。
- 25 个包各用静态和动态链接生成一个消费模块。50 个模块分别调用两次，输出一致，模块及其选中的可卸载依赖均已实际卸载。

静态追踪覆盖 3,296 个直接路径、4 个共享路径、9 个等价实现和 43 个宿主入口。实际调用覆盖与性能对照另行统计。

## 2026-12-27 动态调用统计扩展到 22 个包

[选择清单与抽验记录](../dev/release-materials/provenance/xrt-contract988-20261227.json) · [采集工具](../tools/check_xrt_calls.py) · [复验工具](../tools/check_xrt_workloads.py)

用 `check_xrt_calls.py run --contracts` 选择 988 个测试，沿用每个包自己的预期输出。新增 360 个，包含 XLLM、XLLM-Session、XWORK 的 200 个测试，以及邮件四包、XRPC、XTP、XCRON、XWS-Group 和 XWS-Server 的 160 个测试。XJWT 和 XOAUTH2 仍使用独立测试程序。XACME 由宿主提供。额外的 C 对照程序单独验收。

每组运行前后核对入口和递归引用的本地 `.xl` 源码，合并时再次核对。当前清单含 988 个入口和 32 个共享文件。旧版统计缺少这些来源，需要按新清单重新采集。

工具回归 34 项通过。在 880 版 Windows 运行包上，新增的 12 个包抽验 20 个动态 JIT 程序通过，包含模型回环、流式工具调用、邮件加密升级与 WebSocket 写入。这里仅记录抽验，完整计数需要插桩库和原始调用数据。

## 2026-12-27 880 R2 重建会话库

[校验与抽验记录](../dev/release-materials/provenance/xrt-session-headers-880r2-20261227.json) · [试用包和手册](#880-程序试用版)

首版 880 更新了 XLLM 的内联头文件，同时保留了按旧头文件构建的 XLLM-Session。对照插桩库时发现会话库的校验值过期。[首版归档](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/message536/xlang-xrt25-windows-x64-880-work4.zip)留作历史复验。R2 重新生成动态库、静态归档、两个清单和宿主校验头。除版本说明外，其余 1,955 个文件逐字节一致。

构建和复验现在共用一份依赖清单。按会话实现、四份模型头文件和有序模块列表重算校验值，在安装包组装、编译检查、旧包迁移和归档复验时核对。旧包在安装目录、复制安装和 ZIP 复验三处均被拒绝。96 项工具测试通过。R2 与插桩环境的 25 个包输入一致，24 个外部动态库可采集调用数据。

解压后通过 11 个 JIT 抽验。另选 3 个会话范例分别以静态和动态方式运行 JIT，全部通过。独立程序 `borrow_messages` 和 `tool_pause` 首次通过。`watch_rounds` 首次运行发生本机模型请求超时，同一可执行文件按原超时设置重跑 7 次，通过 7 次。该现象仍需跟踪。

## 2026-12-27 Windows 880 R2 联合复验和迁移演练

[复验记录](../dev/release-materials/provenance/xrt-upgrade-880r2-20261227.json) · [试用包和手册](#880-程序试用版)

在 R2 重新核对全部 3,352 个函数声明、5,370 个字段和 3,064 个常量。25 个包的联合程序通过 JIT 和独立运行，独立程序使用 24 份静态归档。每个包分别用静态和动态方式构建消费模块，50 个模块均通过两次调用与实际卸载检查。

将 R2 安装到旧 SDK 的隔离副本中。原有 218 个包中保留 196 个，替换 8 个，移除 11 个旧包，迁移 3 个依赖包，另加 17 个包，得到 224 个包。核对保留包的摘要、55 个教学程序、25 包联合导入、6 个 HTTP 范例、4 个 C 程序和 4 对 xlang 与 C 的输出。

原 SDK 中 `xge_shape_ex` 依赖的 `_xge_native` 为 2.0.0、ABI 1，实际安装为 3.0.0、ABI 2。演练保留了原文件和该项诊断，未切换全局运行目录。

## 2026-12-27 Windows 879 版全量运行复核

[执行记录](../dev/release-materials/provenance/xrt-runs879-20261227.json) · [对应试用包](#879-程序试用版)

首轮 877 个程序通过 JIT 和独立运行。两个 MQTT 范例初始化临时日志时失败，`append_a_journal_record` 发生在独立程序，`append_with_a_journal_worker` 发生在 JIT。保留首轮报告，在新工作目录使用 D 盘临时文件重跑两项，两种执行方式的输出分别为 `1 1` 和 `committed 1 11`。复跑通过，初次失败原因仍未确定。

通过 `--resume-from` 逐项复核同一安装目录的 877 份成功记录、编译输入和独立程序摘要。全部 879 份 JIT 和独立输出与该版手册一致。880 R2 的执行结果单独记录。

## 2026-12-27 XWORK 4.0 重连版原生程序验证

[验收记录](../dev/release-materials/provenance/xrt-xwork-188-20261227.json) · [幂等重连范例](../lib/bindings/xwork/examples/reconnect_model.xl)

在 Windows x64 的六包隔离环境中，91 个范例、94 个语言测试和 2 个带 C 辅助程序的测试分别通过自动、静态和动态链接验证。187 项的输出均与源码版一致。另验收 1 个拒绝错误 ABI 和符号的测试，该项执行自动及动态 JIT 和动态独立程序。

合计 188 项、563 次 JIT、562 次独立程序运行全部通过。复核编译输入与可执行文件摘要，独立程序有 555 个不同的文件摘要。核对的 104 份 XWORK 源文件与 R2 一致，动态库和静态归档有差异，R2 另行执行。

## 2026-12-27 Windows 880 R2 的 144 组性能对照

[逐项数据](../dev/release-materials/provenance/xrt-bench-880r2-20261227.json) · [对应试用包](#880-程序试用版)

25 个包共构建 49 个对照程序。每组运行 7 对进程，每个进程测首次调用及 128 次热调用。复核输入与程序摘要，从 2,016 条进程记录重新计算耗时、XRT 分配及重分配的中位数。

99 组的热调用分配和重分配中位数与手写 C 一致，45 组有额外分配，分布在 12 个包中。XHTTP 有 16 组，XMAIL 有 6 组。与上次重合的 138 组相比，仅 XWS-Server 的两组回环分发出现小幅计数变化。

下表为新增的 6 组，单位为微秒每轮。复用对象在计时前创建，双方热循环中的 XRT 分配与重分配均为零。

| 操作 | 静态 C / xlang | 动态 C / xlang |
| --- | ---: | ---: |
| XHTTP 复用查询备份 | 0.531 / 22.715 | 0.549 / 23.448 |
| XLLM 重置消息 | 0.042 / 1.382 | 0.041 / 1.482 |
| XLLM 重置并写入文本 | 0.201 / 2.222 | 0.198 / 2.145 |

计数器只覆盖 XRT 跟踪的内存操作，测试期间有其他构建并发执行。部分操作仍有明显耗时差距，尚未达到全量零桥接开销标准。

## 2026-12-27 XMQTT 直接读取发布载荷

[教学范例](../lib/bindings/xmqtt/examples/inspect_publish_payload.xl) · [接口说明](../lib/bindings/xmqtt/README.md) · [运行与性能记录](../dev/release-materials/provenance/xrt-mqtt-payload-range-20261227.json)

`payloadRange(frame)` 接受 `bytes` 或 `Buffer`，与 `payloadBytes` 共用 MQTT 3.1.1 的解析和合法性检查。前者返回 `Offset` 与 `Size`，后者复制载荷。需要在原报文释放或修改后继续使用内容时应选独立副本。兼容接口支持 QoS 0 和 1。测试覆盖空载荷、含零字节的载荷、多字节主题与剩余长度、截断、尾随帧、错误主题、无效标识符和不支持的 QoS。

在 Windows x64 上核对源码包和原生包共 27 次 JIT、39 次独立运行，含重新构建动态库和静态库后的专项复验。原生 JIT 支持自动和动态选择，强制静态 JIT 因原生 PE 线程局部存储而被拒绝，静态独立程序通过。46 项工具回归通过。

| 读取方式 | 链接 | 每轮 XRT 分配次数 C / xlang | 每轮微秒 C / xlang |
| --- | --- | ---: | ---: |
| 独立副本 | 静态 | 2 / 12 | 1.395 / 19.783 |
| 独立副本 | 动态 | 2 / 12 | 1.645 / 20.155 |
| 只读范围 | 静态 | 0 / 0 | 0.107 / 1.561 |
| 只读范围 | 动态 | 0 / 0 | 0.150 / 1.513 |

每组用相同的 10 字节报文，运行 7 对进程，每个进程热测 128 次。表中为中位数。范围读取没有复制载荷，双方每轮均无 XRT 分配和重分配，xlang 仍有额外耗时。

## 2026-12-27 Windows 881 程序试用版

[压缩包与运行记录](../dev/release-materials/provenance/xrt-trial881-20261227.json) · [试用包与手册](#881-程序试用版) · [新接口用法和性能](#2026-12-27-xmqtt-直接读取发布载荷)

25 个包中的 881 个程序和 12 个辅助文件全部通过编译检查。XMQTT 提供 47 个独立程序。离线手册的接口索引包含 16,189 条记录，核对了 `payloadRange` 两个重载及对应源码行。

逐项比对压缩包内的 1,962 份文件及全部 881 份源码下载，其中 109 份下载有配套文件。解压至含中文和空格的路径，12 个代表程序通过 JIT。另从手册单独下载新增范例，JIT 和独立程序均打印 `7 2 256`。本次尚未切换正式安装目录。

## 2026-12-27 Windows 880 R2 范例与测试的实际调用

[分包统计与未命中清单](../dev/release-materials/provenance/xrt-calls-880r2-20261227.json) · [运行包](#880-程序试用版) · [测试清单](#2026-12-27-动态调用统计扩展到-22-个包)

对 24 份插桩动态库运行 JIT，逐组复验 46 份原始计数和测试输入。按声明包与函数名统计，包含库内部调用和其他包的间接调用。

| 工作负载 | 程序数 | 观察到的函数声明数 |
| --- | ---: | ---: |
| 可插桩包的教学范例 | 872 | 2,671 |
| 22 个包的测试 | 988 | 3,054 |
| 两组均命中 | | 2,493 |
| 去重合计 | 1,860 | 3,232 |

3,352 个声明中另有 75 项计数为零，其中 XMQTT 56 项、XHTTP-Server 8 项、XWORK 6 项、XJWT 4 项、XOAUTH2 1 项。这里包含 8 个 HTTP 路由简写和 1 个 MQTT 等价实现。剩余 45 项没有独立计数器，其中 43 项由宿主提供，2 个词元估算函数在 XLLM 中有调用记录，与 XLLM-Session 共用实现。

上述数据只涵盖这两组程序。独立专项测试另行核对。计数无法说明每条路径的完整语义或性能。

## 2026-12-27 Windows 881 联合复验和迁移演练

[复验记录](../dev/release-materials/provenance/xrt-upgrade-881-20261227.json) · [试用包和手册](#881-程序试用版)

含 XMQTT 新增范围读取接口的试用包通过了原生声明核验，覆盖 3,352 个函数声明、5,370 个字段和 3,064 个常量。25 个包的联合程序通过 JIT 和独立运行，独立程序使用 24 份静态归档。每个包分别用静态和动态方式构建消费模块，50 个模块均通过两次调用与实际卸载检查。

在旧 SDK 的隔离副本中安装 881 版。原有 218 个包中保留 196 个，替换 8 个，移除 11 个旧包，迁移 3 个依赖包，另加 17 个包，得到 224 个包。核对保留包的摘要、55 个教学程序、25 包联合导入、6 个 HTTP 范例、4 个 C 程序和 4 对 xlang 与 C 的输出。

原 SDK 中 `xge_shape_ex` 依赖的 `_xge_native` 为 2.0.0、ABI 1，实际安装为 3.0.0、ABI 2。演练保留了原文件和该项诊断，未切换全局运行目录。

## 2026-12-27 重建后的 XLLM-Session 全包回归

[核验记录](../dev/release-materials/provenance/xrt-session-143-20261227.json) · [头文件一致性修复](#2026-12-27-880-r2-重建会话库)

Windows 880 R2 上运行了 69 个范例、72 个测试、1 个带 C 辅助程序的测试和 1 个加载错误测试，共 143 项。前 142 项在自动、动态、静态三种选择下分别通过 JIT 和独立运行。另用自动及动态 JIT、动态独立程序确认会拒绝 ABI 和符号不匹配的库。合计 428 次 JIT、427 次独立运行。

逐项复核预期输出、编译输入和程序摘要。记录的 189 个输入路径中有 3 个 Windows 系统文件，其余 186 个项目与 SDK 文件均与 881 版逐字节相同，包括两个包的静态库和动态库。此处只统计一轮执行。

## 2026-12-27 XMAIL 直接定位 MIME 分段

[定位二进制附件](../lib/bindings/xmail/examples/locate_part.xl) · [用法](../lib/bindings/xmail/README.md) · [核验记录](../dev/release-materials/provenance/xrt-xmail-parts-20261227.json)

`messagePartInfo` 与 `MessageView.partInfo` 返回指定分段和正文相对整封邮件的字节位置。段号从零开始。空段有位置，越界返回结束状态。即使已经找到目标段，也须通过本层余下各段与结束分隔线的检查。测试还覆盖长度上限、损坏的后续分段、对象关闭与二进制数据。XMAIL 现有 29 个独立范例，全包共 882 个。新增范例尚未包含在 881 试用包中。

Windows x64 上对源码和重新构建的原生包核验 26 次 JIT 和 25 次独立运行。79 项工具测试通过。检查两段邮件中第二段的位置时，两种链接方式的所有热测样本均无 XRT 分配。下表是每轮中位数，测试使用 7 对进程，每个进程热测 128 轮。

| 链接 | C 微秒 | xlang 微秒 | XRT 分配次数 C / xlang |
| --- | ---: | ---: | ---: |
| 静态 | 0.362 | 0.548 | 0 / 0 |
| 动态 | 0.323 | 0.524 | 0 / 0 |

结果只保存位置，读取时须保留同一份原始报文。需要逐段处理时应使用游标，避免反复扫描。

## 2026-12-27 WebSocket 房间授权直接比较路由参数

[房间范例](../lib/bindings/xws-server/examples/route_by_room.xl) · [回归测试](../lib/bindings/xws-server/test/route_contract.xl) · [逐项数据](../dev/release-materials/provenance/xrt-room-match-20261227.json)

在回调内用 `params.matches("room", "public")` 比较房间名。新增用例确认 `publicity` 和 `Public` 都会收到 403。只读比较可省去参数的独立字节副本。Windows 上从源码包和原生包运行测试与范例，共 8 次 JIT、8 次独立运行，另有 40 项工具测试通过。

下表是每次回环握手及问候过程中的 XRT 分配中位数。原有复制写法保留在 `dispatch_copy`，`dispatch` 使用直接匹配。两组共用相同的手写 C 授权回调。每组 7 对进程，每个进程热测 128 轮。

| 链接 | xlang 读取方式 | C | xlang |
| --- | --- | ---: | ---: |
| 静态 | 复制参数 | 35.0859 | 36.0625 |
| 静态 | 直接匹配 | 35.0547 | 35.0547 |
| 动态 | 复制参数 | 35.0703 | 36.0703 |
| 动态 | 直接匹配 | 35.0547 | 35.0859 |

每轮约少一次分配。计数覆盖并发的网络处理，动态链接还存在小幅差异。耗时波动较大，详见原始样本。

## 2026-12-27 Windows 880 R2 全量运行

[逐包统计和文件摘要](../dev/release-materials/provenance/xrt-runs880r2-20261227.json) · [对应试用包](#880-程序试用版)

在重建会话库的 Windows 880 R2 版上，25 个包的 880 个独立范例全部通过 JIT 和独立编译运行。每个程序的两份输出均与预期一致，未复用其他批次的运行结果。核对了每个程序的编译清单、独立程序摘要和运行包中的对应源码，共涉及 1,662 个开发包和运行包文件、3 个系统库。

先前试用包抽测中曾超时的 `watch_rounds` 也通过了本轮检查。此记录对应 880 R2，后续版本分别验收。

## 2026-12-27 Windows 880 R2 六组专项调用核对

[分包统计和函数清单](../dev/release-materials/provenance/xrt-all-calls-880r2-20261227.json) · [范例和测试的计数口径](#2026-12-27-windows-880-r2-范例与测试的实际调用)

对 MQTT 代理与持久化、JWT、OAuth2、XWORK 的 MCP 标准输入输出和 HTTP 传输运行六组专项测试。核对原始计数、运行报告及对应的插桩库身份。按声明所在的包和函数名去重，逐项复算 3,352 个声明的归属。

| 首次观测到调用的程序组 | 新增命中 | 累计命中 |
| --- | ---: | ---: |
| 872 个教学程序 | 2,671 | 2,671 |
| 988 个测试程序 | 561 | 3,232 |
| 六组专项测试 | 66 | 3,298 |

专项新增命中包括 XMQTT 55 项、XWORK 6 项、XJWT 4 项和 XOAUTH2 1 项。另有 8 个 HTTP 路由简写、1 个 MQTT 会话重置入口走等价实现。43 个 XACME 宿主函数和 2 个跨包共享实现的词元估算函数没有独立计数器。这 54 项均未计入命中。

本轮有独立计数器且要求原生路径的声明均观察到调用。统计包含间接调用和库内部调用，无法据此判断分支覆盖、资源释放或桥接成本。

## 2026-12-27 Windows 881 版的 148 组性能对照

[逐项数据](../dev/release-materials/provenance/xrt-bench-881-20261227.json) · [对应试用包](#881-程序试用版)

25 个包、49 个程序共运行 148 组，每组 7 对进程。复核程序与输入摘要，从 2,072 条进程记录重新计算首次调用和 128 轮热调用的数据。热调用的 XRT 分配和重分配中位数有 101 组与 C 相同，另有 47 组仍有额外分配，分布在 12 个包中。与上一轮重合的 144 组里只有 WebSocket 房间授权的两组计数小幅波动。新版房间范例的[直接比较结果](#2026-12-27-websocket-房间授权直接比较路由参数)单独记录。

下表是新增的 4 组 XMQTT 对照。每轮检查同一个 10 字节 PUBLISH 报文。

| 操作 | 链接 | 每轮分配次数 C / xlang | 每轮微秒 C / xlang |
| --- | --- | ---: | ---: |
| 复制载荷 | 静态 | 2 / 12 | 1.353 / 19.973 |
| 复制载荷 | 动态 | 2 / 12 | 1.508 / 20.300 |
| 只读范围 | 静态 | 0 / 0 | 0.111 / 1.355 |
| 只读范围 | 动态 | 0 / 0 | 0.151 / 1.584 |

直接读取范围要求调用方保留原报文，独立副本可在原报文释放后使用。零次分配的两组仍有额外耗时，计数器也只覆盖 XRT 跟踪的内存操作。

## 2026-12-27 Windows 882 程序试用版

[压缩包与核验记录](../dev/release-materials/provenance/xrt-trial882-20261227.json) · [试用包和手册](#882-程序试用版) · [邮件分段](#2026-12-27-xmail-直接定位-mime-分段) · [房间授权](#2026-12-27-websocket-房间授权直接比较路由参数)

25 个扩展包中的 882 个独立程序和 12 个辅助文件全部通过编译检查。手册的接口索引含 16,198 条记录。核对了 XMAIL 新增的类型、6 个字段、两个接口和接口声明位置。

逐项比对 ZIP 内的 1,963 份文件和手册中的全部源码下载，其中 109 份下载含配套文件。在含中文和空格的新目录中解压运行，14 个代表范例通过 JIT。另从手册单独下载此次新增和更新的两个范例，JIT 与独立编译运行均得到预期输出。未切换正式运行目录。

## 2026-12-27 Windows 881 版全量运行

[逐包统计和文件摘要](../dev/release-materials/provenance/xrt-runs881-20261227.json) · [对应试用包](#881-程序试用版)

在 Windows 881 版上，25 个包的 881 个独立范例全部通过 JIT 和独立编译运行。每个程序的两份输出均与预期一致，未复用其他批次的运行结果。核对了每个程序的编译清单、独立程序摘要和运行包中的对应源码，共涉及 1,663 个开发包和运行包文件、3 个系统库。

其中 XMQTT 的 47 个范例均通过。新增的范围读取范例在两种模式下都输出 `7 2 256`。这次使用的安装树不包含后续的邮件与 WebSocket 调整。

## 2026-12-27 Windows 882 版的模块和旧包迁移

[模块与迁移核验结果](../dev/release-materials/provenance/xrt-upgrade-882-20261227.json) · [试用包与手册](#882-程序试用版)

含新邮件和房间范例的 25 包安装树通过了 3,352 个原生函数声明、5,370 个字段和 3,064 个常量的核对。联合导入程序通过 JIT 和独立编译运行。XACME 由宿主提供，独立程序链接了另外 24 份静态库。每个包各构建静态与动态链接的消费模块，50 个模块均完成两次调用和实际卸载。

在旧 SDK 副本中重演安装。原有 218 个包中，196 个包的文件摘要保持不变，8 个被替换，11 个被移除，3 个完成依赖迁移，另加 17 个包，最终有 224 个包。复验覆盖 55 个教学程序、联合导入、6 个 HTTP 范例、4 个 C 程序和 4 对 xlang 与 C 输出。原有 `xge_shape_ex` 对 `_xge_native` 的版本和 ABI 要求仍与实际安装不符。演练保留了原文件，未修改正式运行目录。

## 2026-12-27 Windows 882 版的 152 组性能对照

[逐项数据](../dev/release-materials/provenance/xrt-bench-882-20261227.json) · [试用包](#882-程序试用版)

从 2,128 条进程记录复算 49 个对照程序的首次调用和热调用结果。每组运行 7 对进程，每个进程热测 128 轮。25 个包的 152 组对照中，104 组的 XRT 分配和重分配中位数与手写 C 一致，12 个包的 48 组仍有额外分配。

| 操作 | 链接 | 每轮分配次数 C / xlang | 每轮微秒 C / xlang |
| --- | --- | ---: | ---: |
| 定位邮件分段 | 静态 | 0.0000 / 0.0000 | 0.378 / 0.598 |
| 定位邮件分段 | 动态 | 0.0000 / 0.0000 | 0.393 / 0.628 |
| 复制房间名 | 静态 | 35.0234 / 36.0312 | 411.724 / 483.120 |
| 复制房间名 | 动态 | 35.0312 / 36.0234 | 474.145 / 478.223 |
| 直接匹配房间名 | 静态 | 35.0312 / 35.0312 | 426.357 / 443.093 |
| 直接匹配房间名 | 动态 | 35.0234 / 35.0547 | 475.242 / 415.002 |

定位邮件分段时双方均无 XRT 分配。房间名复制采用上一版的回调逻辑，本次保留在 `dispatch_copy`。直接匹配放在 `dispatch`，两者均测试完整回环握手和问候。计数和耗时受并发网络处理影响。对照组有增减，不能仅根据额外分配组数的变化判断版本性能。

## 2026-12-27 XACME 离线调用核验

[按程序和函数列出的调用次数](../dev/release-materials/provenance/xrt-acme-calls-20261227.json) · [五种 DNS 配置的释放测试](../lib/bindings/xacme/test/providers.xl)

在 Windows 882 试用包和仓库源码包上，各有 7 个范例与 4 个测试通过 JIT、独立编译及输出核对。新测试用占位配置逐一检查阿里云、Cloudflare、腾讯云、AWS 和华为云，覆盖标识、重复释放、关闭后拒绝访问以及待清理对象归零。每家初始化、创建和底层释放均只发生一次。测试未修改 DNS 记录。

XACME 常驻宿主。取 14 个程序的编译器生成代码，分别链接带计数器的宿主，与常规独立程序核对预期输出。43 个公开函数均有计数器，28 个实际进入，15 个在本次离线测试中未调用。计数包含库内调用，与 24 个动态库的 JIT 结果分开记录。用原始数据重算和 41 个工具测试均通过。

复验时用匹配的 SDK 头文件目录和新的输出目录运行 `python tools/check_xacme_calls.py --xl <xl.exe> --sdk <include> --out <目录>`，再用相同参数加 `--verify-only` 核查原始计数、产物和输入摘要。

## 2026-12-27 XACME 本机证书流程

[逐函数记录](../dev/release-materials/provenance/xrt-acme-loopback-20261227.json) · [完整测试程序](../lib/bindings/xacme/test/flow.xl)

在 Windows 上分别通过 JIT、独立编译和插桩独立程序运行。每次启动独立的本机模拟 CA、DNS 服务和证书仓库，验证普通签发、指定备选证书链、按需签发与复用、续期判断、吊销、账户密钥轮换、停用和清理。未使用公网服务或真实账户。

14 个离线程序的计数与上批逐项一致。本机流程另外触发 14 个入口，合计观测到 42/43 个。唯一的零计数是 `xrtAcmeClientIssue`。上游用 `false` 转调 `xrtAcmeClientIssueEx`，xlang 的 `Issue` 直接走相同路径。本次实际执行了 `Issue` 和 `IssueEx`，仍将未进入的 C 函数单列。

在离线核验命令中另选一个输出目录并追加 `--xrt <本地 XRT 仓库>` 即可复现。运行时需要 Python 的 `cryptography` 包。加 `--verify-only` 可回放原始数据。输出目录含模拟服务用的临时密钥，应仅保存在本机。

## 2026-12-27 XHTTP 按名称读取重复查询值

[读取二进制采样值](../lib/bindings/xhttp/examples/query_values.xl) · [边界测试](../lib/bindings/xhttp/test/query_snapshot_contract.xl) · [编译及 C 对照记录](../dev/release-materials/provenance/xrt-http-query-values-20261227.json)

`QueryParams.findValueInto(name, output, start)` 按名称查找，只将对应值写入调用者的缓冲区。名称可用字符串或字节。通过 `Found`、`Written`、`HasValue` 和 `ValueBytes` 区分缺失、空间不足、无等号、空值和非空值。缓冲区不足时保留原始内容和起点。新增范例使累计独立程序数达到 883。

在 Windows x64 上，9 个范例和 3 个测试经源码包与重建原生包验证。覆盖源码、自动、静态和动态四种选择，共 48 次 JIT、48 次独立运行。69 项工具测试通过。

`find_value` 每轮读取两次并确认已无匹配项。使用已有原生库和重建原生库分别比较静态和动态链接。各跑 7 对进程，每进程先执行 1 次，再执行 128 次。逐条核对原始样本，xlang 和 C 的 XRT 分配、重分配次数均为零。重建后静态链接每轮耗时中位数分别约为 7.63 和 0.13 微秒，动态链接约为 8.07 和 0.14 微秒。并行构建会影响耗时，仍需评估调用成本。

## 2026-12-27 共享函数的实际调用来源

[共享计数核验记录](../dev/release-materials/provenance/xrt-shared-calls-20261227.json) · [880 R2 联合统计](../dev/release-materials/provenance/xrt-all-calls-880r2-20261227.json)

XLLM-Session 头文件中也声明了两个 XLLM 词元估算函数。回放 Windows 880 R2 原始数据时，先核对实现归属、C 声明和语言调用路径，再从 XLLM 的计数器中单列由 XLLM-Session 程序触发的调用。统计包含库内间接调用。

| XLLM 函数 | 会话范例 | 会话测试 |
| --- | ---: | ---: |
| `xllmEstimateMessageTokens` | 159 | 401 |
| `xllmEstimateTextTokens` | 712 | 1,798 |

两个声明仍标注本包没有独立计数器，报告用 `sharedProviderHits` 保留上述来源。剔除新增说明后，重算结果与原始报告逐字段一致，动态库的已观测函数数仍为 3,298。37 项工具测试通过。

## 2026-12-27 Windows 882 版全量运行

[逐包统计和文件摘要](../dev/release-materials/provenance/xrt-runs882-20261227.json) · [对应试用包](#882-程序试用版)

在 Windows 882 版上，25 个包的 882 个独立范例全部通过 JIT 和独立编译运行。每个程序的两份输出均与预期一致，未复用其他批次的运行结果。核对了每个程序的编译清单、独立程序摘要和运行包中的对应源码，共涉及 1,664 个开发包和运行包文件、3 个系统库。

其中 XMAIL 的附件范例输出 `attachment bytes 4 last byte 255`，WebSocket 房间授权输出 `403 101 ready`。两项均在本机独立运行。

## 2026-12-27 Windows 883 程序试用版

[压缩包与核验记录](../dev/release-materials/provenance/xrt-trial883-20261227.json) · [试用包和手册](#883-程序试用版) · [XHTTP 查询值范例](#2026-12-27-xhttp-按名称读取重复查询值)

25 个扩展包中的 883 个独立程序和 12 个辅助文件均通过编译检查。离线手册含 16,206 个接口索引条目，已核对 `QueryValueInfo`、5 个字段以及 `findValueInto` 的两个重载。

逐项核对压缩包中的 1,964 个文件和手册中的 883 份下载，其中 109 份下载含配套文件。在含中文和空格的新目录中解压，15 个代表范例通过 JIT。另用手册中下载的查询值源码执行 JIT 和独立程序，输出均符合预期。未改动已安装的 SDK。

## 2026-12-27 Windows 883 版的模块和旧包迁移

[模块与迁移核验结果](../dev/release-materials/provenance/xrt-upgrade-883-20261227.json) · [试用包与手册](#883-程序试用版)

含按名称读取查询值范例的 25 包安装树通过了 3,352 个原生函数声明、5,370 个字段和 3,064 个常量的核对。联合导入程序通过 JIT 和独立编译运行。XACME 由宿主提供，独立程序链接了另外 24 份静态库。每个包各构建静态与动态链接的消费模块，50 个模块均完成两次调用和实际卸载。

在旧 SDK 副本中重演安装。原有 218 个包中，196 个包的文件摘要保持不变，8 个被替换，11 个被移除，3 个完成依赖迁移，另加 17 个包，最终有 224 个包。复验覆盖 55 个教学程序、联合导入、6 个 HTTP 范例、4 个 C 程序和 4 对 xlang 与 C 输出。原有 `xge_shape_ex` 对 `_xge_native` 的版本和 ABI 要求仍与实际安装不符。演练保留了原文件，未修改正式运行目录。

## 2026-12-27 Windows 883 版的 154 组性能对照

[逐项数据](../dev/release-materials/provenance/xrt-bench-883-20261227.json) · [试用包](#883-程序试用版) · [分包进度](#产品与首轮工作顺序)

49 个对照程序共生成 2,156 份进程记录。每组运行 7 对进程，每个进程先运行 1 次，随后连续运行 128 次。复算首轮与热调用结果后，154 组中有 106 组的 XRT 分配和重分配中位数与手写 C 一致，12 个包的 47 组仍有额外分配。余下 1 组是静态链接的 WebSocket 房间分派，xlang 每轮 35.0625 次，C 每轮约 35.0859 次。这组包含并发回环请求，差值很小，未计入一致组。

| XHTTP 操作 | 链接 | 每轮分配次数 C / xlang | 每轮微秒 C / xlang |
| --- | --- | ---: | ---: |
| 只复制匹配值 | 静态 | 0 / 0 | 0.123 / 7.541 |
| 只复制匹配值 | 动态 | 0 / 0 | 0.123 / 8.113 |
| 读取匹配项的名称和值 | 静态 | 0 / 4 | 0.079 / 7.037 |
| 读取匹配项的名称和值 | 动态 | 0 / 4 | 0.079 / 7.562 |
| 复用快照和读缓冲区 | 静态 | 0 / 0 | 0.528 / 23.060 |
| 复用快照和读缓冲区 | 动态 | 0 / 0 | 0.550 / 24.104 |

新增的两组 `find_value` 比较将两个值复制到预先分配的缓冲区并确认查找结束的成本。两侧均未记录到 XRT 分配或重分配。`find_fields` 会向 xlang 返回独立的名称和值，C 可以在原数据中读取。快照对照另行复用预先分配的空间。三类操作的数据量和所有权不同。并行构建会影响耗时。

## 2026-12-27 Linux 模型与会话源码回归

[核验记录](../dev/release-materials/provenance/xrt-linux-model-233-20261227.json) · [早期四项回环验证](../dev/release-materials/provenance/xrt-work4-linux-model-20261227.json)

Linux x86_64 虚拟机新完成 229 个程序的 JIT 和独立运行。与早先 4 个程序比对，两组的执行清单没有重叠，使用的 265 项输入逐项相同。合并后共 233 个程序，两种模式的输出均与各自的预期一致。虚拟机内核对了编译输入和独立程序摘要，本机复核了每个程序的运行记录和输入清单。

| 源码包 | 范例 | 测试 | 合计 |
| --- | ---: | ---: | ---: |
| XLLM | 55 | 36 | 91 |
| XLLM-Session | 69 | 73 | 142 |

此快照早于 `Message.reset`。与 883 版相比，XLLM 源码、数据头文件和一项测试有变动，新增 1 个复用消息的范例。两个会话范例仅调整了末尾空行。新版 234 项单独复验，原生变体、分配失败测试和性能对照另计。

## 2026-12-27 Windows 881 版原生调用复核

[逐包记录及计数器回放](../dev/release-materials/provenance/xrt-all-calls-881-20261227.json) · [同版完整运行](../dev/release-materials/provenance/xrt-runs881-20261227.json)

对含 XMQTT 报文范围范例的版本重新构建 24 个插桩动态库。回读 24 组教学范例和 22 组契约测试的原始计数器，与汇总结果一致。另核对了六组专项的报告与计数摘要。873 个教学程序命中 2,671 项，988 个契约测试增加 561 项，专项再增加 66 项。按包名和声明名对照 880 R2，3,352 项的首次命中分类均未变动。

合计观察到 3,298 项。其余 9 项走等价入口，45 项没有独立计数器。XACME 的宿主验证和会话对共享实现的调用证据单列。这里统计实际调用，包含间接调用，无法推断各分支的行为和性能。

## 2026-12-27 XLLM-Session 状态名称写入缓冲区

[范例](../lib/bindings/xllm-session/examples/state_buffer.xl) · [边界测试](../lib/bindings/xllm-session/test/state_contract.xl) · [验证记录](../dev/release-materials/provenance/xrt-session-state-buffer-20261227.json)

新增 `Session.stateNameInto(state, output)`，与 `stateName` 共用 XRT 的状态名称入口。返回所需字节数，空间不足时保持原内容。成功时仅改写有效前缀，不改变长度，不写终止符，不向调用者暴露动态库中的地址。覆盖全部 11 个状态和未知值、仅预留容量、刚好写满、写入失败与长短名称交替。

Windows x64 下的三个范例和一项契约测试分别以源码、自动、动态与静态链接运行，16 次 JIT 和 16 次独立程序输出均通过。112 项工具测试通过。会话包有 70 个教学程序。这次改动不增加上游函数数量。

| 方式 | 手写 C 每次分配 | xlang 每次分配 | C 中位耗时（微秒） | xlang 中位耗时（微秒） |
| --- | ---: | ---: | ---: | ---: |
| 动态，返回字符串并取长度 | 0 | 1 | 0.055 | 0.695 |
| 静态，返回字符串并取长度 | 0 | 1 | 0.055 | 0.719 |
| 动态，写入已有空间 | 0 | 0 | 0.015 | 1.205 |
| 静态，写入已有空间 | 0 | 0 | 0.013 | 1.179 |

使用 `tools/check_xllm_bench.py --workload xllm-session-states`，动态与静态各 7 对进程，每个进程预热后测 128 次。独立复核 56 份进程输出，均无 XRT 重分配。两种操作产生不同形式的结果，写入已有空间避免了字符串分配，耗时仍高于手写 C。表中数据单独统计，不改变总表的 154 项基准。

## 2026-12-27 跨平台归档与编译清单核对

[检查工具](../tools/check_xrt_portable.py) · [回测结果](../dev/release-materials/provenance/xrt-portable-stage-20261227.json)

给 `--stage-report` 传入编译检查记录后，工具会核对联合导入的包名和结果、扩展库目录摘要、每包范例源码文件数、主清单、静态归档路径和两份静态摘要。手册的默认命令平台和 XRT 版本也必须与对应的安装包一致。ZIP 和 tar.gz 都测试了切换默认平台、混入其他版本、遗漏联合导入和改变清单等情形。

通过 52 项工具测试。Windows 881 和 882 版分别核对了 893、894 份源码以及 881、882 组 JIT 和独立程序输出。883 版此次核对 895 份源码。Linux 858 版沿用带平台选择器的共用手册，默认展示 Windows 命令。保留历史归档，以不带 `--stage-report` 的方式回查 858 个下载包和 12 个辅助源码文件。

## 2026-12-27 Windows 884 程序试用版

[压缩包与核验记录](../dev/release-materials/provenance/xrt-trial884-20261227.json) · [试用包和手册](#884-程序试用版) · [会话状态名称](#2026-12-27-xllm-session-状态名称写入缓冲区)

25 个包联合导入通过。884 个独立范例和 12 个辅助文件全部通过编译检查。离线手册有 16,207 个接口索引条目，已核对 `Session.stateNameInto` 的签名及源码行号。与 883 版相比，新增一个会话程序，其他包的二进制和清单未变。

核对压缩包的 1,965 个文件和 884 份下载，其中 109 份含配套文件。解压到含中文和空格的新目录后，16 个代表范例通过 JIT。单独解压手册中的状态缓冲区范例，JIT 和独立程序输出一致。已用加强后的工具复查归档、平台、版本及静态清单。全量运行另行记录。

## 2026-12-27 Windows 883 版全量运行

[逐包统计和文件摘要](../dev/release-materials/provenance/xrt-runs883-20261227.json) · [对应试用包](#883-程序试用版)

在 Windows 883 版上，25 个包的 883 个独立范例全部通过 JIT 和独立编译运行。每个程序的两份输出均与预期一致，未复用其他批次的运行结果。核对了每个程序的编译清单、独立程序摘要和运行包中的对应源码，共涉及 1,665 个开发包和运行包文件、3 个系统库。

新增的 XHTTP 查询值范例依次输出 `sample 2 255`、`flag`、`empty`、`sample 1 127`。另用更新后的归档检查工具核对了手册、编译清单及全部 883 组运行输出。884 版新增的会话范例另计。

## 2026-12-27 XWORK 重建版全包复验

[分组、输入差异及摘要](../dev/release-materials/provenance/xrt-xwork-188-r2-20261227.json) · [重建前的结果](../dev/release-materials/provenance/xrt-xwork-188-20261227.json)

在 Windows 880 R2 上重新执行 91 个范例、94 个普通测试、2 个带 C 辅助文件的测试及 1 个错误库拒绝测试。前 187 项各验证自动选择、动态及静态链接。最后一项使用自动与动态 JIT、动态独立程序，确认会拒绝 ABI 或符号不匹配的提供库。共 563 次 JIT、562 次独立程序运行，全部通过。

逐项复核输出、编译清单和程序摘要。441 个编译输入在 882 版中全部一致。883 版有 6 个输入发生变化，均属 XHTTP。884 版额外改变了 6 个 XLLM-Session 输入，包括会话库及静态归档。这里只记录差异，884 版的运行结果另计。

## 2026-12-27 Windows 884 版的模块和旧包迁移

[模块与迁移核验结果](../dev/release-materials/provenance/xrt-upgrade-884-20261227.json) · [试用包与手册](#884-程序试用版)

含会话状态缓冲区范例的 25 包安装树通过了 3,352 个原生函数声明、5,370 个字段和 3,064 个常量的核对。联合导入程序通过 JIT 和独立编译运行。XACME 由宿主提供，独立程序链接了另外 24 份静态库。每个包各构建静态与动态链接的消费模块，50 个模块均完成两次调用和实际卸载。

在旧 SDK 副本中重演安装。原有 218 个包中，196 个包的文件摘要保持不变，8 个被替换，11 个被移除，3 个完成依赖迁移，另加 17 个包，最终有 224 个包。复验覆盖 55 个教学程序、联合导入、6 个 HTTP 范例、4 个 C 程序和 4 对 xlang 与 C 输出。原有 `xge_shape_ex` 对 `_xge_native` 的版本和 ABI 要求仍与实际安装不符。演练保留了原文件，未修改正式运行目录。

## 2026-12-27 只读比较上游扩展库版本

[比较结果](../dev/release-materials/provenance/xrt-upstream-compare-20261227.json) · [版本锁](../dev/extlibs/xrt-integration/upstream.json)

```powershell
python tools/snapshot_xrt_extlibs.py --xrt D:/git/xrt --compare
```

工具先按版本锁重新读取 Git 内容，核实锁内记录，再与指定的已提交版本比较。省略 `--ref` 时使用本地 XRT 的 HEAD。若扩展库输入改变，命令输出涉及的库名及变化字段并返回非零。比较不会改写版本锁。原有 `--check` 仍要求提交号和版本清单都一致。

对照锁定的 `e4fc359f` 与 `b68a2cc5`，25 个扩展库和 50 个头文件全部相同。核心库 `single/xrt.h` 有变化，报告单列两份摘要，试用包继续使用编译时配套的 SDK。反向核对 858 版的 `140bd179` 时，工具识别出 XLLM、XLLM-Session 和 XWORK 的变化以及核心模块清单的差异。6 项工具测试通过。

## 2026-12-27 Windows 884 版的 154 组性能对照

[逐项数据](../dev/release-materials/provenance/xrt-bench-884-20261227.json) · [试用包](#884-程序试用版) · [分包进度](#产品与首轮工作顺序)

使用与上一版相同的 154 组操作，重新构建 49 个对照程序。每组运行 7 对进程，每个进程先调用一次，再连续调用 128 次。已用原始输出复算 2,156 份进程记录。XRT 分配和重分配中位数均与 C 相同的有 106 组，12 个包的 47 组存在额外分配。另有 1 组静态房间分派的 xlang 分配次数略低。

与 883 版对比，分配中位数的变化集中在 WebSocket 房间分派的并发请求中。下表列出每轮 XRT 分配次数。末列用 xlang 减去手写 C，微小差异也计入不一致组。

| 操作 | 链接 | 手写 C | xlang | 差值 |
| --- | --- | ---: | ---: | ---: |
| 直接匹配房间名 | 静态 | 35.0625 | 35.0312 | -0.0312 |
| 复制房间名后比较 | 静态 | 35.0391 | 36.0312 | +0.9922 |
| 直接匹配房间名 | 动态 | 35.0312 | 35.0312 | +0.0000 |
| 复制房间名后比较 | 动态 | 35.0234 | 36.0391 | +1.0156 |

[会话状态缓冲区](#2026-12-27-xllm-session-状态名称写入缓冲区)在单独的对照中验证，未并入这 154 组。分配次数相同仍可能存在参数检查、调用和复制耗时。

## 2026-12-27 XLLM 重建版全包复验

[执行记录和输入对照](../dev/release-materials/provenance/xrt-xllm-93-r2-20261227.json)覆盖 Windows 880 R2 的 56 个范例、34 个常规测试、2 个配有 C 辅助文件的测试及 1 个原生库拒绝测试。前 92 项都运行了自动选择、静态和动态链接。最后一项使用自动与动态 JIT、动态独立程序，验证 ABI 或符号不匹配时会拒绝加载。278 次 JIT 和 277 次独立运行全部通过。

复核了输出、编译清单、191 种程序摘要及 123 个输入。3 个系统文件按本机路径复核，其余 120 个输入与 882、883、884 版对应文件逐一相符，包括 XLLM 的动态库和静态归档。后三版只计输入核对，未重复计入本批运行次数。

## 2026-12-27 XMQTT 复用载荷缓冲区

[复制两帧采样值](../lib/bindings/xmqtt/examples/copy_publish_payload.xl) · [执行和性能记录](../dev/release-materials/provenance/xrt-mqtt-payload-into-20261227.json)

`xmqtt.payloadInto(output, frame)` 接受 `bytes` 或 `Buffer` 中的单个 MQTT 3.1.1 PUBLISH，支持 QoS 0 和 1。先核对整帧，再把载荷复制到已有缓冲区开头。返回的字节数限定有效范围。原帧随后可清空。测试覆盖空载荷、二进制内容、中文主题、多字节剩余长度、截断、尾随帧、短缓冲区及输入输出别名。拒绝写入时保留原内容。

Windows 源码模式验证 7 个程序。原生包验证 11 个程序，含 7 个范例和 4 个测试。合计通过 29 次 JIT、40 次独立程序运行和 65 项工具测试。XMQTT 增至 48 个独立范例。Linux 第 428 批已锁定 5 项输入，另记执行结果。

静态和动态各测 8 组，合计 224 个进程。每组 7 对进程，各预热后执行 128 次。动态模式下，取出三个字节并新建独立缓冲区每次约 20.77 微秒，XRT 分配 12 次。复用缓冲区每次约 2.58 微秒，等价手写 C 约 0.15 微秒，两侧均无 XRT 分配或重分配。仅需定位时仍可用 `payloadRange` 省去复制。

## 2026-12-27 XHTTP 查询迭代失败后重读

[快照测试](../lib/bindings/xhttp/test/query_snapshot_contract.xl) · [分配失败测试](../lib/bindings/xhttp/test/url_allocation_failures.xl) · [运行及对照记录](../dev/release-materials/provenance/xrt-http-query-retries-20261227.json)

`for` 遇到无效 UTF-8 名称或值时，捕获 `ValueError` 后可用同一游标的 `nextBytes()` 取回原字段，再继续遍历。测试保留了含零字节的首项，关闭快照后仍能读取。另一个测试逐次注入分配失败，首次成功才停止，核对同名的两个值，防止游标跳项或重复。Windows JIT 单独探测到 18 个失败点。

3 个范例与 2 个测试分别通过源码、静态、动态及自动链接，共 20 次 JIT 和 20 次独立运行。Linux 第 429 批锁定两项测试。四字段快照的动态对照中，原实现、缓存局部变量和分开取字段三种写法每轮均有 123 次 XRT 分配，手写 C 为 3 次。两个实验版本均未采用。

## 2026-12-27 XLLM-Session 144 个程序复验

[分项记录](../dev/release-materials/provenance/xrt-session-144-20261227.json) · [状态缓冲区范例](../lib/bindings/xllm-session/examples/state_buffer.xl) · [XLLM 93 项执行记录](#2026-12-27-xllm-重建版全包复验)

Windows 884 版的 70 个会话范例、72 个常规测试、1 个带 C 辅助文件的测试及 1 个库不匹配拒绝测试均通过。前三类使用静态、动态及自动链接。拒绝测试使用动态及自动 JIT 和动态独立程序。合计 431 次 JIT、430 次独立运行。状态缓冲区范例在三种链接方式下均先输出 `model_in_flight`，再输出 `idle`。

对照 885 版检查了会话测试的 190 个输入和 880 R2 版 XLLM 测试的 123 个输入。两组各含 3 个本机系统文件，其余输入及原生库摘要均与 885 版一致。此处只统计实际执行过的版本，不计入外部模型服务验收。

## 2026-12-27 Windows 885 程序试用版

[压缩包与核验记录](../dev/release-materials/provenance/xrt-trial885-20261227.json) · [试用包和手册](#885-程序试用版) · [复用载荷缓冲区](#2026-12-27-xmqtt-复用载荷缓冲区)

25 个包联合导入通过。885 个独立程序和 12 个配套文件全部通过编译检查。离线手册的 16,209 个接口条目包括 `xmqtt.payloadInto` 的两个重载，已核对签名、文件和行号。XMQTT 之外各包的二进制及清单与 884 版一致。

对照 XRT `afee39b9`，25 个扩展包的 50 个头文件与锁定版本均一致，核心头文件有变化。工作区也已更新核心头文件。为保持试用包与索引一致，在隔离目录使用试用包自带的头文件重建索引。导出器 1,204 个输入的摘要与 884 版一致。

核对了包内 1,966 个文件和 885 份下载，其中 109 份含配套文件。在带中文和空格的目录中运行 17 个 JIT 范例。再从手册单独取出新范例，核对 JIT 和独立程序输出。全量运行另计。

## 2026-12-27 Volc 旧导入迁移与本机 HTTPS 复验

[迁移与传输记录](../dev/release-materials/provenance/xrt-volc-885-20261227.json) · [Windows 885 版](#885-程序试用版)

首次演练发现旧 SDK 的 `volc.core` 已使用 `import xhttp.client`，旧迁移脚本拒绝了这一行。核对仓库提交 `1ca75a047` 后，在新目录重新演练。迁移工具的 15 项测试通过。迁移后的 xlang 文件首行改为 `import "xhttp-client" as _volcHttp`，其余内容保持一致。清单和 C 代码使用同一套 HTTP 客户端。

在单独的 Windows 测试副本中加载临时信任证书，仅访问本机回环地址。自动、静态、动态三种 JIT 及两种链接模式各 5 次独立运行均收到了预期的 200 和 400 响应，共核对 26 个 TLS 1.3 响应。测试用的证书验证代码未装入迁移目录，未调用外部服务。

## 2026-12-27 Windows 885 版的模块和旧包迁移

[模块与迁移核验结果](../dev/release-materials/provenance/xrt-upgrade-885-20261227.json) · [试用包与手册](#885-程序试用版)

含 MQTT 载荷写入缓冲区范例的 25 包安装树通过了 3,352 个原生函数声明、5,370 个字段和 3,064 个常量的核对。联合导入程序通过 JIT 和独立编译运行。XACME 由宿主提供，独立程序链接了另外 24 份静态库。每个包各构建静态与动态链接的消费模块，50 个模块均完成两次调用和实际卸载。

在旧 SDK 副本中重演安装。原有 218 个包中，196 个包的文件摘要保持不变，8 个被替换，11 个被移除，3 个完成依赖迁移，另加 17 个包，最终有 224 个包。复验覆盖 55 个教学程序、联合导入、6 个 HTTP 范例、4 个 C 程序和 4 对 xlang 与 C 输出。原有 `xge_shape_ex` 对 `_xge_native` 的版本和 ABI 要求仍与实际安装不符。演练保留了原文件，未修改正式运行目录。[Volc 的回环复验](#2026-12-27-volc-旧导入迁移与本机-https-复验)另记。

## 2026-12-27 性能复验核对原生库副本

[性能工具](../tools/check_xrt_bench.py) · [复验记录](../dev/release-materials/provenance/xrt-bench-libraries-20261227.json)

性能程序编译时引用 SDK 下的动态库，运行时会在程序旁放置副本。现在收集结果及 `--verify-only` 回放都会核对包清单、编译输入和选用的静态或动态库。动态模式还检查程序旁的库文件。副本缺失、变成符号链接或内容不同都会中止复验。核对范围包含被测包的依赖。

Windows 884 版的 49 个程序共核对 55 处静态库引用和 55 份动态库副本。另在临时目录分别改动 XHTTP、XHTTP-Policy、XHTTP-Client 副本的一个字节，三次均被拒绝，恢复后通过。测试没有加载改动过的文件。还通过 49 项工具测试，回放了 XMQTT 的 16 组原始记录，并在新目录重新构建、采样及回放。

## 2026-12-27 性能记录核对启动参数

[采样与复验记录](../dev/release-materials/provenance/xrt-bench-arguments-20261227.json) · [配对采样工具](../tools/check_xhttp_server_bench.py) · [25 包复验工具](../tools/check_xrt_bench.py)

同一程序可按参数运行不同操作。新生成的性能总表使用版本 2。每份原始样本记录实际传给进程的实现名、迭代数和可选的操作名。复验时将它们与操作目录、分项报告和程序约定核对。对只接受两个参数的程序也检查调用形式。版本 1 仍能按原数据回放，不补造缺失的参数。

Windows 上重新构建并回放 XMQTT 的 16 组和 XWS-Client 的 2 组，共 252 份进程记录。对调载荷定位和载荷复制两组副本，再只改报告中的操作名，两种链接方式下共 8 次错误组合均被拒绝。还回放了原格式的 16 组 XMQTT 记录并通过 50 项工具测试。

## 2026-12-27 Windows 885 版的 156 组性能对照

[逐项数据](../dev/release-materials/provenance/xrt-bench-885-20261227.json) · [试用包](#885-程序试用版) · [分包进度](#产品与首轮工作顺序)

在 884 版基础上增加 XMQTT 复制载荷的两种链接方式。49 个对照程序共 156 组，每组 7 对进程，每个进程先调用一次，再执行 128 次。复算 2,184 份进程记录后，107 组的 XRT 分配和重分配中位数与 C 相同，12 个包的 49 组有额外分配。另核对了 55 处静态库引用和 55 份动态库副本。全量数据使用原格式采集，已在两次工具更新后分别回放。逐进程启动参数只在[新格式专项](#2026-12-27-性能记录核对启动参数)中记录。

新增两组 XMQTT 操作的分配均与 C 相同。与 884 版重合的 154 组中，只有 XWS-Server 的四组并发分派测试出现分配中位数变化。直接匹配房间名时，静态和动态模式下每 128 次调用的中位数分别比 C 多 3 次和 4 次分配。复验按实际差值计数。

以下三种操作使用相同的 MQTT 报文。若要在原帧释放后继续使用载荷，可新建副本或写入调用方提供的缓冲区。只取偏移和长度时，要保留原帧。时间列是单次热调用中位数，单位为微秒。

| 操作 | 链接 | C 分配 | xlang 分配 | C 用时 | xlang 用时 |
| --- | --- | ---: | ---: | ---: | ---: |
| 新建载荷缓冲区 | 静态 | 2 | 12 | 1.377 | 20.533 |
| 读取偏移和长度 | 静态 | 0 | 0 | 0.094 | 1.474 |
| 复制到已有缓冲区 | 静态 | 0 | 0 | 0.118 | 2.670 |
| 新建载荷缓冲区 | 动态 | 2 | 12 | 1.531 | 21.358 |
| 读取偏移和长度 | 动态 | 0 | 0 | 0.150 | 1.630 |
| 复制到已有缓冲区 | 动态 | 0 | 0 | 0.155 | 2.696 |

表中分配仅指 XRT 计数。分配相同的操作仍可能有参数检查和跨语言调用耗时。[会话状态缓冲区](#2026-12-27-xllm-session-状态名称写入缓冲区)使用单独的性能对照，未计入 156 组。

## 2026-12-27 Linux 查询快照与分配失败复验

[Linux 第 429 批](../dev/release-materials/provenance/xrt-http-query-linux-20261227.json) · [Windows 复验](#2026-12-27-xhttp-查询迭代失败后重读)

在断网的 Linux x64 虚拟机内，XHTTP 源码包的查询快照与分配失败测试均通过 JIT 和独立编译运行。无效 UTF-8 可在同一位置按字节重读，分配失败后可重试同名项，已返回的内容在快照关闭后仍可读。

主机复核了 857 个输入文件，来宾系统按清单核对其中 856 个文件，另一个文件是清单自身。两个独立程序分别检查了 227 和 239 个本地编译输入、程序摘要及运行输出。本批仅覆盖 Linux 源码模式。

## 2026-12-27 Windows 884 版全量运行

[逐包统计和文件摘要](../dev/release-materials/provenance/xrt-runs884-20261227.json) · [对应试用包](#884-程序试用版)

在 Windows 884 版上，25 个包的 884 个独立范例全部通过 JIT 和独立编译运行。每个程序的两份输出均与预期一致，未复用其他批次的运行结果。核对了每个程序的编译清单、独立程序摘要和运行包中的对应源码，共涉及 1,666 个开发包和运行包文件、3 个系统库。

新增的会话状态缓冲区范例先输出 `model_in_flight`，再输出 `idle`。另用更新后的归档检查工具核对了手册、编译清单及全部 884 组运行输出。885 版新增的 MQTT 范例另计。

## 2026-12-27 WebSocket 房间匹配和离线路由分配对照

[逐对差值和原始文件摘要](../dev/release-materials/provenance/xrt-ws-dispatch-512-20261227.json) · [原 128 次对照](#2026-12-27-windows-885-版的-156-组性能对照)

Windows 885 版的 XWS-Server 回环测试测量从发出请求到收到 101 响应和欢迎帧的过程。首批连续运行中途连接失败，整批排除并保留原始记录。复测在每个联网进程启动前等 4.5 秒，等待时间不计入结果。另用 XHTTP-Server 在本机内存中匹配 `/books/42`，不建立连接。两项各测 6 组，每组 9 对进程，每个进程首次调用后再测 512 次。

| 每 512 次的 XRT 分配差值 | 静态中位数 | 静态范围 | 动态中位数 | 动态范围 |
| --- | ---: | ---: | ---: | ---: |
| 回环直接匹配房间名 | −2 | −7 至 8 | −6 | −21 至 6 |
| 回环复制房间名再比较 | 515 | 469 至 543 | 514 | 500 至 531 |
| 离线 `lookup` 复制参数 | 3,584 | 3,584 | 3,584 | 3,584 |
| 离线 `lookup` 直接匹配 | 3,072 | 3,072 | 3,072 | 3,072 |
| 离线 `visit` 直接匹配 | 0 | 0 | 0 | 0 |

表中每对用 xlang 分配数减去 C 分配数，再取中位数。原 128 次回环直接匹配的两端中位数相差 3 和 4 次。512 次复测中差值有正有负，无法据此认定回调存在固定分配，也不能证明桥接零开销。复制房间名则稳定地每次多分配约一次。

离线测试中，`lookup` 还返回方法和模板。只需匹配结果、标记和路由值时，可用 `visit` 配合 `params.matches`。两种链接方式下这条路径均未计到额外 XRT 分配，动态版单次耗时中位数为 xlang 3.089 微秒、C 0.256 微秒。以上专项单列，保留原 156 组统计。

## 2026-12-27 调整性能测试的进程启动间隔

[验证记录](../dev/release-materials/provenance/xrt-bench-delay-20261227.json) · [回环对照](#2026-12-27-websocket-房间匹配和离线路由分配对照)

批量测试短连接时，`tools/check_xrt_bench.py` 可以在启动每个 C 或 xlang 采样进程前等待指定毫秒数。用 `--package xws-server --pairs 2 --warm 512 --sample-delay-ms 4500` 可以复现本次的采样设置。等待发生在进程外，不进入程序内计时。默认不等。使用 `--verify-only` 时传入与采集时相同的参数，工具会检查总表与各场景记录的间隔。

在 Windows 上重建并回放了 XWS-Server 和 XMQTT 的 22 组对照，共 248 个进程。另回放原有 156 组无间隔记录和单独的 XMQTT 归档。28 个测试模块共 255 项通过，包含交替启动顺序、间隔不匹配和单组记录缺失的检查。

## 2026-12-27 Linux 离线核对五个 XACME 服务商

[Linux 第 423 批](../dev/release-materials/provenance/xrt-acme-dns-linux-20261227.json) · [服务商清单范例](../lib/bindings/xacme/examples/registry.xl) · [配置和释放测试](../lib/bindings/xacme/test/providers.xl)

Linux x64 断网环境中，服务商清单范例、基础回调、五种配置及注册表分配失败重试共 4 个程序均通过 JIT 和独立编译运行。清单依次返回 `ali`、`cf`、`tencent`、`aws`、`huawei`。每个服务商使用示例配置检查标识，连续释放两次，确认关闭后拒绝访问，最后没有待清理项。

主机复核了 683 个文件。虚拟机核对清单内 682 个文件及每个独立程序的输入和输出。XACME 使用常驻宿主，本批未向外部服务申请证书或修改 DNS 记录。

## 2026-12-27 Linux 复用 MQTT 载荷缓冲区

[Linux 第 428 批](../dev/release-materials/provenance/xrt-mqtt-copy-linux-20261227.json) · [Windows 对照](#2026-12-27-xmqtt-复用载荷缓冲区) · [复制范例](../lib/bindings/xmqtt/examples/copy_publish_payload.xl)

Linux x64 离线环境下的三个 MQTT 报文范例和两个兼容性测试均通过 JIT 和独立编译运行。复用缓冲区的两次输出为 `first 3 0100ff` 和 `next 2 8000`。其中包含零字节，第二帧更短，程序按本次写入长度读取结果。另检查了载荷边界、报文错误及分配失败后的恢复。

主机核对 120 个文件，虚拟机核对清单内 117 个文件。五个独立程序均核对了兼容层的 xlang 源码、C 实现和头文件，以及编译清单、独立程序摘要与运行输出。本批使用源码包，未接入外部消息服务。

## 2026-12-27 在编译前核对原生包构建模板

[模板、编译与运行记录](../dev/release-materials/provenance/xrt-host-templates-20261227.json) · [原生包构建工具](../tools/stage_xrt_native.py)

Linux 第 412 批构建完 XHTTP 后，XLLM 因未找到 `tools/xrt_hosted/contract.h.in` 停止。该目录只带了 Python 工具，漏掉了 5 个生成模板。现在原生整包构建在启动编译器前读取全部模板，缺失、空文件或 UTF-8 无效时指出具体路径。单包生成代码和记录摘要使用同一份字节，整包构建会核对各包上报的模板摘要，并在完成时重新检查模板。

在 Windows 使用 885 版的配套 SDK 和三个 HTTP 依赖，重建了 XLLM、XLLM-Session 和 XWORK。复用消息、会话状态缓冲区和技能目录三个范例均通过 JIT 和独立编译运行，静态归档与编译输入一致。29 个测试模块共 265 项通过。

保留了第 412 批的失败记录，并为第 426、430、431 批补齐模板和更新输入清单。在主机用各批次的生成逻辑分别核对了 12 个包各 5 份文件。第 430 批预检覆盖 885 个程序、12 个辅助文件及 109 个多文件范例。Linux 原生编译与运行结果另计。

## 2026-12-27 Windows 883 版原生调用复核

[分包与共享调用记录](../dev/release-materials/provenance/xrt-all-calls-883-20261227.json) · [同版完整运行](../dev/release-materials/provenance/xrt-runs883-20261227.json)

按包名及声明名回读 24 组范例、22 组契约和 6 组专项的原始计数器，逐项核对了 3,352 项声明的命中来源。875 个教学程序命中 2,671 项，988 个契约测试新增 561 项，专项再增加 66 项。合计观察到 3,298 项，含间接调用。相对 881 版，各项首次命中分类保持不变。

8 个 HTTP 服务端入口和 1 个 MQTT 入口使用等价路径。另有 45 项没有独立计数器，其中 43 项由 XACME 常驻宿主提供。会话包另两项使用 XLLM 的实现，以下计数取自会话包运行时的 XLLM 计数器，未重复计入覆盖数。

| 共享实现 | 范例调用次数 | 契约测试调用次数 |
| --- | ---: | ---: |
| `xllmEstimateMessageTokens` | 159 | 401 |
| `xllmEstimateTextTokens` | 712 | 1,798 |

## 2026-12-27 XWORK 构建依赖核对

[核验记录](../dev/release-materials/provenance/xrt-xwork-provider-check-20261227.json)保留了重建前后的依赖摘要、反例、SDK 和构建记录。Windows 884 为会话包增加了写入状态名称的内联接口。与 883 对比，XWORK 的 11 个依赖头中仅 `xllm-session/include/xlang_xllm_session.h` 发生变化。884 和最初的 885 组装时沿用了 883 的 XWORK。两份 ZIP 都能通过原来的整包摘要校验，但在重新插桩比对时发现 XWORK 的构建输入过期。此前的运行观察仍针对各自的文件有效，不能用于证明新组合已通过验收。

构建与验收共用同一份依赖清单。组包、复制、安装检查、旧包升级和便携包复核时，用 XWORK 自身实现、五个依赖的模块列表及头文件重新计算摘要，要求构建头里有且仅有一个匹配的定义。84 项相关测试通过。Windows 883 的目录与 ZIP、按新头重建的候选目录和独立插桩目录通过。884 和初版 885 的目录与 ZIP 均被拒绝，复制旧版时尚未写入目标目录。源码包不要求原生产物。

## 2026-12-27 XHTTP 查询快照共用游标

[核验记录](../dev/release-materials/provenance/xrt-http-snapshot-20261227.json) · [快照遍历](../lib/bindings/xhttp/examples/query_snapshot.xl) · [混合字段与重试](../lib/bindings/xhttp/examples/query_mixed_fields.xl)

`QueryParamsIter` 现在由同一份私有原生对象保存快照副本和位置。原始查询可改写或关闭。随机读取不改变位置，按文本、字节、对象或缓冲区读取时共用一个位置。转换失败或空间不足可以重试。测试在游标和目标缓冲区已建好后让下一次 XRT 分配失败，短缓冲区重试及连续两次成功写入均未触发分配，失败时输出保持原样。

Windows 的 9 个范例和 4 项专项测试在源码、自动、动态和静态四种模式下分别完成 52 次 JIT 和 52 次独立编译运行。静态追踪覆盖 XHTTP 当前清单的 719 项声明。静态和动态各 14 组性能测试，分别做 7 对独立采样，每个进程预热后测量 128 次。按完整遍历统计，三组 XRT 分配中位数均减少 5 次，其他组分配中位数不变。

| 遍历方式 | 修改前 | 修改后 | 手写 C |
|---|---:|---:|---:|
| 构造字段对象 | 123 | 118 | 3 |
| 逐项读取文本 | 42 | 37 | 3 |
| 复用缓冲区 | 21 | 16 | 3 |

旧版对照只使用 885 初版独立的 XHTTP 性能记录，不涉及 XWORK。完整遍历仍包含快照创建等成本，不能据此认定与手写 C 等价。

## 2026-12-27 Windows 885 初版全量运行记录

[逐包统计和文件摘要](../dev/release-materials/provenance/xrt-runs885-20261227.json) · [依赖检查结果](#2026-12-27-xwork-构建依赖核对)

旧包的 885 个程序在原始构建上分别通过了 JIT 和独立编译运行，输出与预期一致。核对了 1,667 个开发包和运行包文件以及 3 个系统库。原始验收工具没有核对 XWORK 的五个依赖。该包已被新版检查拒绝，这些运行结果仅留作复现，重建后所有程序单独复测。

## 2026-12-27 Windows 885 R3 试用包

[压缩包和验收记录](../dev/release-materials/provenance/xrt-trial885-r3-20261227.json) · [下载和运行](#windows-885-r3-试用版) · [XWORK 依赖检查](#2026-12-27-xwork-构建依赖核对) · [XHTTP 快照验证](#2026-12-27-xhttp-查询快照共用游标)

25 个包联合导入、24 个静态归档联合检查通过。885 个程序和 12 个配套文件全部通过编译检查，离线手册可下载 885 份范例，其中 109 份含配套文件。核对了手册的 16,209 个接口条目总数和 1,204 个导出器输入摘要。Windows 运行 20 个 JIT 范例，再从手册取出查询快照、混合字段和缓冲区三个范例，核对 JIT 与独立程序输出。主线相关的 267 项工具测试通过。

逐项核对归档的 1,966 个文件。与 885 初版相比，15 个文件变化，范围限于 XWORK、XHTTP、根目录说明和离线手册，所有范例及配套文件的内容一致。新版依赖检查对组装目录和 ZIP 均通过。另比对本地 XRT `2bb68396`，25 个扩展包的 50 个上游头文件一致。核心头存在差异，本次仍使用与编译器匹配的 SDK。

该试用包独立解压运行，未替换本机安装。全量运行、迁移和性能结果另计。

## 2026-12-27 Linux XWORK 交换回调的线程限制

[第 414 批核对记录](../dev/release-materials/provenance/xrt-work-exchange-linux-20261227.json) · [xlang 测试](../lib/bindings/xwork/test/exchange_thread.xl) · [工作线程测试代码](../lib/bindings/xwork/test/exchange_peer.c)

Linux x64 虚拟机内的两份源码快照均通过 JIT 和独立程序测试。工作线程尝试调用模型时，原生端报告线程错误，xlang 回调次数保持为零。创建客户端的线程随后正常完成请求，回调只执行一次。测试只使用本地模拟应答。

第 407 批在 720 秒编译上限处中断。重试逐份核对了原有 405 个文件，延长上限后独立编译用时 727.1 秒。另一份快照检查了 408 个文件，其中实际参与编译的 XWORK 和 XLLM 源码与当前版本一致。XHTTP 和会话包共 5 个输入早于 R3，完整套件仍须另验。

## 2026-12-27 Windows 885 R3 的模块和旧包迁移

[模块与迁移核验](../dev/release-materials/provenance/xrt-upgrade-885-r3-20261227.json) · [试用包和手册](#windows-885-r3-试用版)

重建后的 25 个包通过 3,352 个函数声明、5,370 个字段与 3,064 个常量的核对。联合导入程序通过 JIT 和独立运行。每个包各有静态及动态链接的消费模块，50 个模块均完成两次调用和实际卸载。另行构建 24 个插桩库后，25 个包的构建输入比对均通过。此项只检查输入是否匹配，实际调用次数另计。

在隔离副本中从 218 个包迁移到 224 个包。196 个包原样保留，8 个替换、11 个退役、3 个迁移依赖，另加 17 个。55 个教学程序、联合导入、6 个 HTTP 范例、4 个 C 程序及 4 对 xlang 和 C 程序均通过。迁移后的 Volc 客户端使用专用的本机回环验证环境，13 次运行均得到预期的成功和拒绝响应。

旧 SDK 的 `xge_shape_ex` 仍要求 `_xge_native` 2.0.0、ABI 1，实际是 3.0.0、ABI 2。该问题已在输入中存在，保留了对应文件。正式安装目录未改动。

## 2026-12-27 Windows 885 R3 的 156 组性能对照

[逐项数据和原始文件索引](../dev/release-materials/provenance/xrt-bench-885-r3-20261227.json) · [试用包](#windows-885-r3-试用版) · [各包统计](#产品与首轮工作顺序)

49 个程序覆盖 25 个包的 156 组对照。每组运行 7 对独立进程，每个进程执行一次初始调用和 128 次热调用。按原始输出复算 2,184 份进程记录后，107 组 XRT 分配与重分配中位数均与 C 一致，48 组有额外分配。另有一组 XWS-Server 静态分发平均每次约少 0.016 次分配，受本机回环调度影响，未计入一致组。分配数相同也不能证明耗时相同。

相对初版 885，XHTTP 在两种链接方式下的三种快照遍历均少 5 次分配。其余分配中位数变化集中在 XWS-Server 的 4 组回环测试。对照数据按版本保留，R3 的数字均来自重建后的安装树。

## 2026-12-27 XOAUTH2 复用客户端调整授权范围

[离线范例](../lib/bindings/xoauth2/examples/choose_scope.xl) · [分配失败测试](../lib/bindings/xoauth2/test/preset_allocation_failures.xl) · [Windows 核验记录](../dev/release-materials/provenance/xrt-oauth-client-reuse-20261227.json)

先预览 profile，再在同一客户端改为 email。程序仅打印 `preview profile` 和 `selected email`，不访问外部服务。重配会清除原登录状态，因此已经发出的请求应使用原来的客户端完成回调。

在已有容量内，测试先缩短范围字符串，再恢复原长度，再次缩短，三次重配均未触发预设的下一次分配失败。静态和动态两组对照分别采集 7 对进程，每个进程预热后执行 128 次。复用客户端重配时，两侧 XRT 分配和重分配中位数均为零。保留原有的创建和关闭测试，xlang 每次分配 3 次，C 为 0 次。复用时 xlang 的实测耗时仍较高。

4 个范例和 2 个测试在源码、自动、静态、动态模式下分别通过 JIT 和独立运行。完整原生包另检查了 12 个范例及 12 项测试，包括拒绝错误 ABI 和符号的反例，共 71 次 JIT 和 70 次独立运行。回环登录在两种链接方式下均通过，20 个共享消费模块均完成两次调用和实际卸载。

## 2026-12-27 Windows 886 试用包

[压缩包和核验记录](../dev/release-materials/provenance/xrt-trial886-20261227.json) · [下载和运行](#windows-886-试用版) · [XOAUTH2 客户端重配](#2026-12-27-xoauth2-复用客户端调整授权范围)

重建 XOAUTH2 后，25 个包联合导入、24 个静态归档联合检查通过。检查了 886 个程序和 12 个配套文件。逐项校验了 1,967 个归档文件及 886 份手册下载，其中 109 份含配套文件。调用 21 个 JIT 范例，再从手册取出新增范例，分别用 JIT 和独立程序核对两行输出。273 项工具测试通过。

原有 897 个范例及配套文件和其他 24 个包与 885 R3 保持一致。对应 XRT `23540685` 的 50 个扩展头与锁定版一致，核心头另有变化，试用包继续使用与编译器匹配的 SDK。正式运行目录未修改。全量运行和性能对照另计。

## 2026-12-27 XHTTP-Server 原生构建前检查

[验证和输入记录](../dev/release-materials/provenance/xrt-server-preflight-20261227.json) · [接口基线](../dev/release-materials/provenance/xrt-xhttp-server-native-preflight-20261206.json)

Linux 第 426 批在准备 XHTTP-Server 时缺少接口基线，构建中止。跨机复制原生构建输入时，除源码和宿主模板外，还要带上 `dev/release-materials/provenance/xrt-xhttp-server-native-preflight-20261206.json`。该文件用于比对 141 个接口和 92 个 XHTTP 依赖导入，只在构建时使用。

构建包含 XHTTP-Server 的原生套件时，会在编译首个依赖前读取并检查文件。单包构建记录实际读取的摘要，组包时复核摘要和文件内容是否发生变化。275 项工具测试通过。Windows 重新构建两个包后，在请求回调创建并关闭 HttpReply、在主线程执行同一操作、不创建 Reply 三组程序，均通过静态与动态的 JIT 和独立运行，12 次均正常退出。

排队中的 Linux 第 430、434 批各补入同一文件，其余构建输入维持原摘要。两批均已重新通过宿主端检查。第 426 批保留原始失败记录，Linux 虚拟机内的构建结果另计。

## 2026-12-27 联合核对宿主与动态库调用记录

[核验记录](../dev/release-materials/provenance/xrt-acme-resident-join-20261227.json) · [886 试用包](#windows-886-试用版) · [本机证书流程](#2026-12-27-xacme-本机证书流程)

执行 `check_xrt_workloads.py join` 时可增加 `--resident <XACME 计数目录> --sdk <配套 include 目录>`。若该批包括本机模拟服务，再加 `--xrt <XRT 仓库>`。工具重新读取原始计数，核对编译器、SDK、XACME 包、声明名、上游版本与报告摘要。在新输出的 `residentXacme` 中查看宿主计数。动态库的统计口径保持不变。

回放 883 版的全部动态库记录后，除新增的宿主部分外，报告与原结果逐项一致。使用 886 版编译器和安装包重新运行 14 个离线程序与本机证书流程，每个程序对每个声明的计数均与原宿主记录一致。43 个入口中观察到 42 个，`xrtAcmeClientIssue` 仍为零。此处的动态库记录仅对应 883 版。

## 2026-12-27 Windows 886 的模块和旧包迁移

[模块与迁移核验](../dev/release-materials/provenance/xrt-upgrade-886-20261227.json) · [试用包和手册](#windows-886-试用版)

重建后的 25 个包通过 3,352 个函数声明、5,370 个字段与 3,064 个常量的核对。联合导入程序通过 JIT 和独立运行。每个包各有静态及动态链接的消费模块，50 个模块均完成两次调用和实际卸载。

在隔离副本中从 218 个包迁移到 224 个包。196 个包原样保留，8 个替换、11 个退役、3 个迁移依赖，另加 17 个。55 个教学程序、联合导入、6 个 HTTP 范例、4 个 C 程序及 4 对 xlang 和 C 程序均通过。迁移后的 Volc 客户端使用专用的本机回环验证环境，13 次运行均得到预期的成功和拒绝响应。

旧 SDK 的 `xge_shape_ex` 仍要求 `_xge_native` 2.0.0、ABI 1，实际是 3.0.0、ABI 2。该问题已在输入中存在，保留了对应文件。正式安装目录未改动。

## 2026-12-27 Windows 886 版的 158 组性能对照

[逐项数据和原始文件索引](../dev/release-materials/provenance/xrt-bench-886-20261227.json) · [试用包](#windows-886-试用版) · [各包统计](#产品与首轮工作顺序)

用 49 个程序测量 25 个包的 158 组场景。每组运行 7 对独立进程，每个进程执行一次初始调用和 128 次热调用。按 2,212 份进程记录复算，109 组的 XRT 分配和重分配中位数均与 C 一致，49 组有额外分配。13 个包的全部已测组分配一致。分配数无法说明耗时是否一致，也不能代表未测接口。

新增的两组 XOAUTH2 测量在已有客户端上重新设置授权范围。静态和动态链接下，C 和 xlang 的热调用都没有 XRT 分配或重分配。每轮创建再关闭客户端的两组仍保留，xlang 每轮多 3 次分配。与 885 R3 相比，原有 156 组中仅 3 组 XWS-Server 本机回环的分配中位数有变化。

## 2026-12-28 Windows 885 R3 全量运行

[逐包统计和文件摘要](../dev/release-materials/provenance/xrt-runs885-r3-20261228.json) · [对应试用包](#windows-885-r3-试用版)

在 Windows 885 R3 上，25 个包的 885 个独立范例全部通过 JIT 和独立编译运行。每个程序的两份输出均与预期一致，未复用其他批次的运行结果。核对了每个程序的编译清单、独立程序摘要和运行包中的对应源码，共涉及 1,667 个开发包和运行包文件、3 个系统库。

此版包含按会话头重新编译的 XWORK 和改进查询游标的 XHTTP。交替读取查询项的范例依次输出 `hot tea`、`data bytes 2` 和 `preview false`。使用配套归档检查工具另核对了手册、编译清单及全部 885 组运行输出。这是 Windows 试用包的验证记录，Linux 单独验收。

## 2026-12-28 XHTTP 编辑请求头和 Trailer

[离线范例](../lib/bindings/xhttp/examples/edit_request_fields.xl) · [接口说明](../lib/bindings/xhttp/README.md) · [专项核验](../dev/release-materials/provenance/xrt-request-fields-20261228.json)

在请求上调用 `editHeaders()` 或 `editTrailers()` 取得可复用的编辑器。`trailers()` 只读，尚未创建 Trailer 容器时返回 `null`。请求关闭后视图失效。要独立保存字段，可用 `clone()`。范例先输出 `2 1`，再输出 `ready`，无需网络。

Windows 的源码、自动链接、静态链接、动态链接四种配置各跑了 12 个范例和 8 个测试。共 80 次 JIT 和 80 个独立程序通过，覆盖同一请求上的多个视图、清空再写入、分配失败回滚、关闭后拒绝访问以及发送计划冻结。另有 1 个正例和 3 个应拒绝的编译检查。Linux 第 435 批已单独准备，尚未计为通过。

## 2026-12-28 XHTTP 请求字段的四种读写方式

[逐项结果与复核材料](../dev/release-materials/provenance/xrt-request-fields-bench-20261228.json) · [编辑器范例](#2026-12-28-xhttp-编辑请求头和-trailer)

使用 `python tools/check_xhttp_request_text_bench.py --xl <xl.exe> --out <新目录> --linkage static --workload request_fields --pairs 7 --warm 128` 复测。改为 `dynamic` 可测动态链接。下表按每次处理一对请求头和 Trailer 容器计算，列出 7 对独立进程的热调用分配中位数。静态和动态链接结果相同。

| 操作 | C | xlang |
| --- | ---: | ---: |
| 复用编辑器，按名称计数 | 0 | 0 |
| 复用编辑器，清空后追加再计数 | 0 | 0 |
| 每次重新借用再计数 | 0 | 约 6.008 |
| 每次独立复制再计数 | 6 | 10 |

反复操作同一请求时，可以在循环开始前取得编辑器。前两组把首次借用放在计时区间外，第三组计入每次借用成本。四组都没有发生 XRT 重分配。分配相同的两组仍有耗时差距。连同原有的请求正文场景，复核了 4 个独立程序的 224 份进程记录。这项专项测试单独统计。

## 2026-12-28 Windows 887 试用包

[压缩包和核验记录](../dev/release-materials/provenance/xrt-trial887-20261228.json) · [下载和运行](#windows-887-试用版) · [XHTTP 请求字段](#2026-12-28-xhttp-编辑请求头和-trailer)

25 个包联合导入、24 个静态归档联合检查通过。887 个程序和 12 个配套文件均通过编译检查。逐项核对了 1,968 个归档文件和 887 份手册下载，其中 109 份含配套文件。执行了 22 个 JIT 范例。另从手册取出新增范例，分别用 JIT 和独立程序核对两行输出。278 项工具测试通过。

原有 898 个范例及配套文件和其他 24 个包与 886 版保持一致。包内 XHTTP 对应请求字段功能提交，随后新增的专项性能程序和说明保留在开发仓库。对照本地 XRT `d7ec01db`，50 个扩展头均与锁定版一致，核心头已有变化，试用包沿用与编译器匹配的 SDK。正式运行目录未修改。全量运行和性能对照另计。

## 2026-12-28 XHTTP 在缓冲区解码表单

[离线范例](../lib/bindings/xhttp/examples/form_in_place.xl) · [错误和边界测试](../lib/bindings/xhttp/test/query_and_form_contract.xl) · [运行与性能记录](../dev/release-materials/provenance/xrt-form-in-place-20261228.json)

`FormCodec.measure(input)` 可直接预检 `Buffer`。通过 `FormIndex.open(capacity)` 创建索引，`parseInPlace(input)` 在原位置解码。`at(i)` 只返回偏移和长度。输入长度不变，解码后应按范围读取。需要保留编码原文时仍可用 `FormCodec.parse`。

Windows 下的 4 个范例和 4 个测试分别经过源码、自动链接、静态链接、动态链接验证。共通过 32 次 JIT 和 32 个独立程序。覆盖重复名称、空值、二进制数据、错误编码、容量不足、限额、关闭后访问和分配失败。Linux 第 436 批单独验收。

字段计数和复用索引两种场景在静态及动态链接下，C 与 xlang 的热调用均没有 XRT 分配和重分配。初次创建索引不计在内。复用组每轮恢复输入、解码并核对二进制值，xlang 耗时仍高于 C。另在下一次分配必然失败的条件下连续解码两个缓冲区，未触发失败。

## 2026-12-28 Windows 887 的模块和旧包迁移

[模块与迁移核验](../dev/release-materials/provenance/xrt-upgrade-887-20261228.json) · [试用包和手册](#windows-887-试用版)

重建后的 25 个包通过 3,352 个函数声明、5,370 个字段与 3,064 个常量的核对。联合导入程序通过 JIT 和独立运行。每个包各有静态及动态链接的消费模块，50 个模块均完成两次调用和实际卸载。XACME 的 14 个离线程序和本机证书流程复测了 42 个入口。简写入口 `xrtAcmeClientIssue` 没有直接调用。

在隔离副本中从 218 个包迁移到 224 个包。196 个包原样保留，8 个替换、11 个退役、3 个迁移依赖，另加 17 个。55 个教学程序、联合导入、6 个 HTTP 范例、4 个 C 程序及 4 对 xlang 和 C 程序均通过。迁移后的 Volc 客户端使用专用的本机回环验证环境，13 次运行均得到预期的成功和拒绝响应。

旧 SDK 的 `xge_shape_ex` 仍要求 `_xge_native` 2.0.0、ABI 1，实际是 3.0.0、ABI 2。该问题已在输入中存在，保留了对应文件。正式安装目录未改动。

## 2026-12-28 Windows 887 版的 158 组性能对照

[逐组结果和原始文件索引](../dev/release-materials/provenance/xrt-bench-887-20261228.json) · [请求字段专项](#2026-12-28-xhttp-请求字段的四种读写方式) · [各包统计](#产品与首轮工作顺序)

在 887 版上重新测量了 25 个包的 158 组场景。每组运行 7 对独立进程，每个进程执行一次初始调用和 128 次热调用。复算 49 个程序的 2,212 份记录后，110 组 XRT 分配和重分配中位数与 C 一致，47 组有额外分配。另有 1 组 XWS-Server 回环场景的分配数低于 C，单独列出。

与 886 版相比，分配中位数变化只出现在 XWS-Server 的 4 组本机回环测试。两版使用相同的场景清单。请求编辑器的独立专项另计，分配一致也不代表耗时一致。

## 2026-12-28 Windows 888 试用包

[压缩包和核验记录](../dev/release-materials/provenance/xrt-trial888-20261228.json) · [下载和运行](#windows-888-试用版) · [XHTTP 原地解码](#2026-12-28-xhttp-在缓冲区解码表单)

25 个包联合导入、24 个静态归档联合检查通过。888 个程序和 12 个配套文件均通过编译检查。逐项核对了 1,969 个归档文件和 888 份手册下载，其中 109 份含配套文件。执行了 23 个 JIT 范例。另从手册取出新增范例，分别用 JIT 和独立程序核对两行输出。278 项工具测试通过。

原有 899 个范例及配套文件和其他 24 个包与 887 版保持一致。手册中的 4 个 `FormCodec.measure` 和 2 个 `FormIndex.parseInPlace` 重载已与源码核对。对照本地 XRT `00378029`，50 个扩展头均与锁定版一致，核心头已有变化，试用包沿用与编译器匹配的 SDK。正式运行目录未修改。全量运行和性能对照另计。

## 2026-12-28 Windows 888 的 IDE 预览和语言服务

[目录与检查记录](../dev/release-materials/provenance/xrt-editor888-20261228.json) · [复验脚本](../tools/check_xrt_editor.py) · [试用入口](#windows-888-试用版)

本机预览放入了 888 个可独立运行的范例和 12 个配套文件。`lessons` 下的文件可以直接打开，保留了相对导入路径。程序、头文件和扩展包与 888 版逐项核对，IDE 和语言服务沿用上次预览的版本。命令目录用构建时固定的前端及 SDK 校验。另行复跑了 5 个范例和 1 个表单改写练习。预览沿用本机字体，未覆盖正式运行目录。

语言服务通过 49 组标准输入输出协议检查。每个包各 1 组，另有 XHTTP 14 组、MQTT 9 组和 XWORK 重连 1 组。复验时核对补全项、定义位置、悬停范围和参数提示，删去方法名的一部分，应用补全后重新检查并跳转。全部 292 项配套工具测试通过。

`measure(input)` 中的 `input` 是 Buffer。跳转到第 60 行的 Buffer 重载时，参数提示仍会列出全部 4 项并默认显示 string。语言服务暂时忽略正在编辑的实参。添加逗号并输入 `limits` 后，提示分别选中对应的 string 或 Buffer 重载。

首次 GUI 检查里，XACME 程序返回 0，IDE 进程返回 1。这里的语言服务结果不计入 GUI 通过数。

## 2026-12-28 Linux 下选择授权范围和检查智能体定义

[两次虚拟机运行记录](../dev/release-materials/provenance/xrt-linux-scope-definition-20261228.json) · [选择授权范围](../lib/bindings/xoauth2/examples/choose_scope.xl) · [智能体定义](../lib/bindings/xwork/examples/agent_definition.xl)

Linux x86_64 客户机用相同的编译器和核心头完成 7 次 JIT、7 次独立程序运行。XOAUTH2 包含 3 个离线范例和 2 个测试。`choose_scope.xl` 输出 `preview profile` 和 `selected email`，客户端重置、授权 URL 构造、分配失败处理和预设约定也通过检查。

XWORK 对照组和候选组都输出 `invalid_argument ready`。候选组的 XWORK 源码和头文件与现行包相符，依赖中的 XHTTP 及 XLLM-Session 仍使用较早快照。这项结果只覆盖智能体定义范例，888 版的整包 Linux 验收另计。

## 2026-12-28 Windows 888 的模块和旧包迁移

[模块与迁移核验](../dev/release-materials/provenance/xrt-upgrade-888-20261228.json) · [试用包和手册](#windows-888-试用版)

重建后的 25 个包通过 3,352 个函数声明、5,370 个字段与 3,064 个常量的核对。联合导入程序通过 JIT 和独立运行。每个包各有静态及动态链接的消费模块，50 个模块均完成两次调用和实际卸载。XACME 的 14 个离线程序和本机证书流程复测了 42 个入口。简写入口 `xrtAcmeClientIssue` 没有直接调用。

在隔离副本中从 218 个包迁移到 224 个包。196 个包原样保留，8 个替换、11 个退役、3 个迁移依赖，另加 17 个。55 个教学程序、联合导入、6 个 HTTP 范例及 4 对 xlang 和 C 程序均通过。迁移后的 Volc 客户端使用专用的本机回环验证环境，13 次运行均得到预期的成功和拒绝响应。

第一次总检查在 C 客户端的第 2 次独立运行中止，输出为空。保留原始日志后，对同一个可执行文件连续复测了 30 次，全部输出 23 行预期结果。又用同一套迁移后的 SDK 重编 4 个 C 程序，每个都通过 JIT 和 10 次独立运行。未定位到空输出的原因，首次检查仍计为失败。

旧 SDK 的 `xge_shape_ex` 仍要求 `_xge_native` 2.0.0、ABI 1，实际是 3.0.0、ABI 2。该问题已在输入中存在，保留了对应文件。正式安装目录未改动。

## 2026-12-28 Windows 888 版的 158 组性能对照

[逐组结果和原始文件索引](../dev/release-materials/provenance/xrt-bench-888-20261228.json) · [表单专项](#2026-12-28-xhttp-在缓冲区解码表单) · [各包统计](#产品与首轮工作顺序)

在 888 版上重新测量了 25 个包的 158 组场景。每组运行 7 对独立进程，每个进程执行一次初始调用和 128 次热调用。复算 49 个程序的 2,212 份记录后，109 组 XRT 分配和重分配中位数与 C 一致，48 组有额外分配。另有 1 组 XWS-Server 回环场景的分配数低于 C，单独列出。

与 887 版相比，分配中位数变化只出现在 XWS-Server 的 4 组本机回环测试。两版使用相同的场景清单。原地表单解码的独立专项另计，分配一致也不代表耗时一致。

## 2026-12-28 Windows 886 全量运行

[逐包统计和文件摘要](../dev/release-materials/provenance/xrt-runs886-20261228.json) · [对应试用包](#windows-886-试用版)

在 Windows 886 版上，25 个包的 886 个独立范例全部通过 JIT 和独立编译运行。每个程序的两份输出均与预期一致，未复用其他批次的运行结果。核对了每个程序的编译清单、独立程序摘要和运行包中的对应源码，共涉及 1,668 个开发包和运行包文件、3 个系统库。

新增的 XOAUTH2 授权范围范例先输出 `preview profile`，再输出 `selected email`。使用配套归档检查工具另核对了手册、编译清单及全部 886 组运行输出。这是 Windows 试用包的验证记录，Linux 单独验收。

## 2026-12-28 Windows 888 迁移复验和 IDE 运行

[复验与各次运行记录](../dev/release-materials/provenance/xrt-desktop-upgrade-888-20261228.json) · [首次迁移异常](#2026-12-28-windows-888-的模块和旧包迁移) · [预览入口](#windows-888-试用版)

在同一份隔离迁移包上新建输出目录，从头重跑联合导入、55 个教学程序、4 对 xlang 与 C 程序、6 个 HTTP 范例及 4 个 C 程序，整轮通过。4 个 C 程序的 JIT 和各 5 次独立输出都与上次专项复测相同。首轮空输出的原因仍未查明。

在独立的 IDE 预览中，每个包各选 1 个教学程序。关闭自动诊断后首轮 4 个成功，其余 21 个在提高测试进程优先级后分批复测通过。每次通过都核对了进程退出码、目标文件、构建运行结果和 1280 × 820 截图。额外的 XHTTP 请求编辑与表单解码范例也通过。XWORK 的基础范例 `error_names.xl` 已通过，额外的 `reconnect_model.xl` 在命令行正常，4 次 GUI 检查仍未在 30 秒内完成。

## 2026-12-28 XMAIL 逐段读取邮件位置

[教学范例](../lib/bindings/xmail/examples/list_part_ranges.xl) · [边界与生命周期](../lib/bindings/xmail/test/message_contract.xl) · [错误及分配测试](../lib/bindings/xmail/test/message_failures.xl) · [运行与性能记录](../dev/release-materials/provenance/xrt-mail-part-ranges-20261228.json)

`MultipartCursor.nextInfo()` 前进一步，返回当前段的起点、字段块长度、正文起点和字节数。消息游标的位置相对于整封邮件，直接打开的游标从传入的正文起算。可以与 `next()` 交替使用。关闭游标后，已保存的位置仍可用于读取原始输入。若要先验证整层内容，仍应使用 `messageMultipartInfo`。

Windows 下 4 个范例和 3 个测试分别经过源码、自动链接、静态链接和动态链接验证，合计通过 28 次 JIT 和 28 个独立程序。覆盖二进制正文、空段、提前关闭消息、达到上限后重试以及下一次分配必然失败的场景。334 项工具测试通过。Linux 第 437 批单独验收。

每个热样本遍历 128 段，输入和游标在计时前创建。静态和动态链接各测 7 对独立进程。读取位置时，C 与 xlang 的 XRT 分配和重分配中位数均为零。复制正文时，两者每段各分配一次。本轮 xlang 读取位置约需 2.70 至 2.81 微秒，手写 C 约需 0.04 微秒。减少分配并没有消除时间差。

## 2026-12-28 Windows 889 试用包

[压缩包和核验记录](../dev/release-materials/provenance/xrt-trial889-20261228.json) · [下载和运行](#windows-889-试用版) · [逐段读取邮件位置](#2026-12-28-xmail-逐段读取邮件位置)

25 个包联合导入、24 个静态归档联合检查通过。889 个程序和 12 个配套文件均通过编译检查。逐项核对了 1,970 个归档文件和 889 份手册下载，其中 109 份含配套文件。执行了 24 个 JIT 范例。另从手册取出新增范例，分别用 JIT 和独立程序核对两行输出。334 项工具测试通过。

邮件系列 4 个原生包已一起重建。其余 21 个包和上一版的 900 份范例及配套文件保持一致。`MultipartCursor.nextInfo` 的手册签名和源码位置已经核实。此包仍使用 `e4fc359f` 对应的扩展输入和编译器配套 SDK。对照 XRT `ea48ba0e`，23 个包的 46 份扩展头相同，XLLM 和 XWORK 各有两份更新，另行同步。正式运行目录未修改。全量运行和性能对照另计。

## 2026-12-28 Windows 889 的模块和旧包迁移

[模块与迁移核验](../dev/release-materials/provenance/xrt-upgrade-889-20261228.json) · [试用包和手册](#windows-889-试用版)

重建后的 25 个包通过 3,352 个函数声明、5,370 个字段与 3,064 个常量的核对。联合导入程序通过 JIT 和独立运行。每个包各有静态及动态链接的消费模块，50 个模块均完成两次调用和实际卸载。XACME 的 14 个离线程序和本机证书流程复测了 42 个入口。简写入口 `xrtAcmeClientIssue` 没有直接调用。

在隔离副本中从 218 个包迁移到 224 个包。196 个包原样保留，8 个替换、11 个退役、3 个迁移依赖，另加 17 个。55 个教学程序、联合导入、6 个 HTTP 范例、4 个 C 程序及 4 对 xlang 和 C 程序均通过。迁移后的 Volc 客户端使用专用的本机回环验证环境，13 次运行均得到预期的成功和拒绝响应。

旧 SDK 的 `xge_shape_ex` 仍要求 `_xge_native` 2.0.0、ABI 1，实际是 3.0.0、ABI 2。该问题已在输入中存在，保留了对应文件。正式安装目录未改动。

## 2026-12-28 Windows 889 版的 158 组性能对照

[逐组结果和原始文件索引](../dev/release-materials/provenance/xrt-bench-889-20261228.json) · [邮件范围专项](#2026-12-28-xmail-逐段读取邮件位置) · [各包统计](#产品与首轮工作顺序)

在 889 版上重新测量了 25 个包的 158 组场景。每组运行 7 对独立进程，每个进程执行一次初始调用和 128 次热调用。复算 49 个程序的 2,212 份记录后，111 组 XRT 分配和重分配中位数与 C 一致，47 组有额外分配。

与 888 版相比，分配中位数变化只出现在 XWS-Server 的 4 组本机回环测试。两版使用相同的场景清单。逐段读取邮件位置的独立专项另计，分配一致也不代表耗时一致。

## 2026-12-28 XWS 客户端确认对端结果

[取出握手结果](../lib/bindings/xws-client/examples/inspect_result.xl) · [同步连接](../lib/bindings/xws-client/examples/connect_synchronously.xl) · [验证记录](../dev/release-materials/provenance/xrt-ws-peer-failure-20261228.json)

两个练习都先等待回环对端确认，任务失败时把错误消息传给主线程。把客户端发送的内容改错后，原版第一个练习会先打印握手成功信息，两个练习都只报告断言失败。现在这两条路径在输出前失败，并说明对端期待的消息。此前高负载下偶发失败的原因仍未确定。

Windows 上 7 个范例和 7 个测试分别通过源码、自动、静态和动态链接验证。计入 ABI 和符号不匹配检查，共 58 次 JIT 和 57 个独立程序通过。另有 4 次故意发送错误消息的回归检查通过。已生成的 889 试用包保留原版本。

## 2026-12-28 Windows 885 第三版原生调用复核

[分包与共享调用记录](../dev/release-materials/provenance/xrt-all-calls-885-r3-20261228.json) · [同版完整运行](../dev/release-materials/provenance/xrt-runs885-r3-20261228.json)

按包名及声明名回读 24 组范例、22 组契约和 6 组专项的原始计数器，逐项核对了 3,352 项声明的命中来源。877 个教学程序命中 2,671 项，988 个契约测试新增 561 项，专项再增加 66 项。合计观察到 3,298 项，含间接调用。相对 883 版，各项首次命中分类保持不变。

首次专项运行时，MQTT 静态独立程序在 QoS 2 结果检查处断言失败。保留了原始日志，在新目录完整重跑六组专项后均通过。汇总采用第二轮数据，未确定首次失败的原因。

8 个 HTTP 服务端入口和 1 个 MQTT 入口使用等价路径。另有 45 项没有独立计数器，其中 43 项由 XACME 常驻宿主提供。会话包另两项使用 XLLM 的实现，以下计数取自会话包运行时的 XLLM 计数器，未重复计入覆盖数。

| 共享实现 | 范例调用次数 | 契约测试调用次数 |
| --- | ---: | ---: |
| `xllmEstimateMessageTokens` | 159 | 401 |
| `xllmEstimateTextTokens` | 712 | 1,798 |

## 2026-12-28 模型中断与草稿恢复

[诊断流中断](../lib/bindings/xllm/examples/stream_receipt.xl) · [替换中断草稿](../lib/bindings/xwork/examples/recover_draft.xl) · [恢复策略测试](../lib/bindings/xwork/test/draft_recovery.xl) · [版本迁移](xrt-model-4-migration.md) · [验收记录](../dev/release-materials/provenance/xrt-model-drafts-20261228.json)

接入基线更新到 `ea48ba0e`，与本地 XRT `42c30c63` 核对时，25 个扩展包、50 份头文件一致。核心头有变化，继续使用与编译器匹配的 SDK。XLLM 包 ABI 升至 4，XLLM-Session 保持 ABI 7 并更新依赖，XWORK 随上游升至 ABI 25。三个原生包必须一起重建。

收到 HTTP 200 后仍可能中断。现在可以读取已收到的响应状态、请求 ID、最后有效增量的类型和毫秒位置。模型返回错误的工具参数时，整批请求会在首个工具回调前被拒绝，错误为 `XLLM_ERROR_TOOL_ARGUMENTS`。回调写坏参数时保留 `XLLM_ERROR_HOOK`。两条路径均已验证。

`ModelRoute.enableDraftRecovery` 分别控制草稿替换上限和工具参数纠正。测试覆盖两种恢复方式独立使用和组合使用、耗尽额度、关闭策略、回调过期、跨线程拒绝和嵌套重连。恢复时不提交废弃文本或错误工具参数，`RunResult.streamRetries` 单独计数。

Windows 下 17 个程序分别通过源码、自动、静态和动态链接验证，共 68 次 JIT、68 个独立程序。340 项工具测试通过。25 个包的 3,352 项声明均可追溯，候选手册索引有 16,276 项。Linux 第 438 批另行验收。

## 2026-12-28 Windows 887 全量运行

[逐包统计和文件摘要](../dev/release-materials/provenance/xrt-runs887-20261228.json) · [对应试用包](#windows-887-试用版)

在 Windows 887 版上，25 个包的 887 个独立范例全部通过 JIT 和独立编译运行。每个程序的两份输出均与预期一致，未复用其他批次的运行结果。核对了每个程序的编译清单、独立程序摘要和运行包中的对应源码，共涉及 1,669 个开发包和运行包文件、3 个系统库。

新增的 XHTTP 请求编辑范例先输出 `2 1`，再输出 `ready`。使用配套归档检查工具另核对了手册、编译清单及全部 887 组运行输出。这是 Windows 试用包的验证记录，Linux 单独验收。

## 2026-12-28 Linux 原地解码表单

[离线测试记录](../dev/release-materials/provenance/xrt-linux-form-buffer-20261228.json) · [在原始缓冲区解码](../lib/bindings/xhttp/examples/form_in_place.xl) · [查询项和表单测试](../lib/bindings/xhttp/test/query_and_form_contract.xl)

Linux x86_64 第 436 批验证了 3 个范例、4 个测试的 JIT 和独立运行，全部通过。原地解码范例输出 `space 32` 和 `sample 2 0 255`，验证了加号转为空格和二进制值中的零字节。其余用例覆盖查询与表单编码差异、重复键、查询快照和分配失败。校验了 860 份输入，独立程序和编译清单在客户机中按摘要核对。未采用模拟器耗时作性能结论。

## 2026-12-28 重复组装扩展包指南

[生成工具](../tools/xrt_runtime_readme.py) · [回归测试](../tools/test_xrt_runtime_readme.py) · [逐包核对](../dev/release-materials/provenance/xrt-runtime-guides-20261228.json)

复用旧包时，首份 891 候选的 20 份 README 重复插入了入门说明。现在会对照原始文档验证已经生成的指南。重复组装不会改变结果，原始内容改变后会报告需要更新。原生 MQTT 指南会将教学链接定位到随包安装的 `examples`，源码版保留源文件参考路径。

逐项核对 25 份源码包指南与 25 份 Windows 原生套件指南。修正后的运行树只有这 20 份 README 与初次组装不同，其余 1,937 个文件内容一致。再次生成后的运行树摘要保持不变。348 项工具测试通过。

## 2026-12-28 模型与邮件的编辑器支持

[语言服务核对工具](../tools/check_xrt_editor.py) · [回归测试](../tools/test_check_xrt_editor.py) · [通信记录和摘要](../dev/release-materials/provenance/xrt-editor-members-20261228.json)

在 Windows 891 暂存目录中，25 个包共完成 54 组语言服务检查。每组都从范例源文件检查定义、悬停和补全，删除部分成员名，再应用语言服务器返回的编辑。恢复后的代码逐字一致，重新检查和跳转均通过。核对了 51 个方法调用的参数提示和 3 个只读属性的类型。350 项工具测试通过。

- [读取未完成流的诊断信息](../lib/bindings/xllm/examples/stream_receipt.xl)时，响应状态、最后有效进度类型和时间分别补全为 `c_ushort`、`c_uchar`、`c_uint`。跳转目标都属于 `ModelError`。
- [启用草稿恢复](../lib/bindings/xwork/examples/recover_draft.xl)时，输入第一个参数和逗号后，参数提示指向控制工具参数纠正的 `bool`。
- [读取邮件段位置](../lib/bindings/xmail/examples/list_part_ranges.xl)时，`cursor.nextInfo()` 的返回类型保留了导入别名 `mail.PartInfo`。

本次通过标准输入输出直接调用 `xlangs.exe`。IDE 窗口运行和压缩包另行验证。

## 2026-12-28 Linux 上的 XWORK ABI 24 基线

[逐程序摘要与复验记录](../dev/release-materials/provenance/xrt-linux-xwork-182-20261228.json) · [当前版本变化](#2026-12-28-模型中断与草稿恢复)

Linux x86_64 的第 404 批使用 XRT `e3578708` 的三个模型相关头文件。XWORK 在这一版有 89 个范例和 93 个测试。182 个程序均已验证 JIT 和独立运行，逐项核对了输出、独立程序和编译输入摘要，含两份随测试编译的 C 文件。

首次运行完成 181 个程序。`file_scope.xl` 的 JIT 通过，独立编译超过 720 秒，整批退出码为 1。第 421 批对照组使用完全相同的 403 份输入，按 2,400 秒上限复跑该程序，两种运行方式均通过。保留了两批原始记录。此处只合计相同快照的结果，未计入分页、带键重连和当前 ABI 25 的验收，也未使用模拟器耗时作性能结论。

## 2026-12-28 Windows 891 试用包

[压缩包和核验记录](../dev/release-materials/provenance/xrt-trial891-20261228.json) · [下载和运行](#windows-891-试用版) · [编辑器接口核对](#2026-12-28-模型与邮件的编辑器支持)

Windows x64 试用包包含 25 个扩展包，已通过联合导入和 24 个静态归档的联合检查。891 个独立范例和 12 个配套文件均通过编译检查。逐项核对了 1,972 个归档文件和手册中的 891 份范例下载，其中 109 份包含配套文件。手册可查询 16,276 项声明。

从试用包抽查的 28 个 JIT 程序全部通过。相比 889 版，增加了流中断和草稿恢复两个范例，更新了两个 XWS-Client 范例的失败处理。从手册单独下载这四份范例后，JIT 和独立程序均输出预期结果。组包工具的 348 项测试通过。全量运行和性能核对另计。

重建了 XLLM、XLLM-Session、XWORK、XMQTT 和 XWS-Client。扩展输入锁定在 `ea48ba0e`，核心 SDK 仍与随包编译器匹配。25 份安装指南均已核对，首轮组装出现的重复内容已修正。正式运行目录未修改。

## 2026-12-28 Windows 891 的模块和旧包迁移

[模块与迁移核验](../dev/release-materials/provenance/xrt-upgrade-891-20261228.json) · [试用包和手册](#windows-891-试用版)

重建后的 25 个包通过 3,352 个函数声明、5,375 个字段与 3,073 个常量的核对。联合导入程序通过 JIT 和独立运行。每个包各有静态及动态链接的消费模块，50 个模块均完成两次调用和实际卸载。XACME 的 14 个离线程序和本机证书流程复测了 42 个入口。与 889 版相比，XACME 的输入只有三份元数据发生变化。简写入口 `xrtAcmeClientIssue` 没有直接调用。

在隔离副本中从 218 个包迁移到 224 个包。196 个包原样保留，8 个替换、11 个退役、3 个迁移依赖，另加 17 个。55 个教学程序、联合导入、6 个 HTTP 范例、4 个 C 程序及 4 对 xlang 和 C 程序均通过。迁移后的 Volc 客户端使用专用的本机回环验证环境，13 次运行均得到预期的成功和拒绝响应。

旧 SDK 的 `xge_shape_ex` 仍要求 `_xge_native` 2.0.0、ABI 1，实际是 3.0.0、ABI 2。该问题已在输入中存在，保留了对应文件。正式安装目录未改动。

## 2026-12-28 Windows 891 版的 158 组性能对照

[逐组结果和原始文件索引](../dev/release-materials/provenance/xrt-bench-891-20261228.json) · [邮件范围专项](#2026-12-28-xmail-逐段读取邮件位置) · [各包统计](#产品与首轮工作顺序)

在 891 版上重新测量了 25 个包的 158 组场景。每组运行 7 对独立进程，每个进程执行一次初始调用和 128 次热调用。复算 49 个程序的 2,212 份记录后，110 组 XRT 分配和重分配中位数与 C 一致，47 组有额外分配。另有 1 组 XWS-Server 回环场景的分配数低于 C，单独列出。

与 889 版相比，分配中位数变化只出现在 XWS-Server 的 4 组本机回环测试。两版使用相同的场景清单。分配一致不能证明耗时一致。静态链接的直接分发在 C 侧每轮分配中位数为 35.031，xlang 侧为 34.992。这一小幅差异受回环调度影响，不作为性能优势。

## 2026-12-28 Windows 891 的 IDE 预览

[运行说明](E:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/editor594/preview/README.md) · [草稿恢复的 IDE 截图](E:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/editor594/replay1/recover_draft/view.png) · [逐项结果和摘要](../dev/release-materials/provenance/xrt-desktop891-20261228.json)

预览目录含一套配套工具、25 个扩展包、离线手册和可以直接修改的 903 份教学文件。已对照试用包核对 1,972 个文件，并在验证前后确认目录中 3,183 个文件的摘要一致。目录使用本地字体，只供本机试用，不随命令行压缩包分发。

在预览目录重新执行 54 组语言服务检查、9 次命令行运行。临时副本把表单范例中的 `%FF` 改为 `%41` 后，输出最后一个字节从 255 变为 65。原范例保持不变。

隐藏窗口逐包运行一个范例，另运行流中断、草稿恢复、邮件分段三个范例。首次成功 26 项。另两项 IDE 进程返回 1，其中 XCRON 的任务日志显示已完成，草稿恢复仍处于构建状态。关闭自动诊断后，两项复跑均通过，已核对目标文件、构建和运行状态以及截图。首次退出原因尚未确定。

## 2026-12-28 Windows 886 原生调用复核

[分包与共享调用记录](../dev/release-materials/provenance/xrt-all-calls-886-20261228.json) · [同版完整运行](../dev/release-materials/provenance/xrt-runs886-20261228.json)

按包名及声明名回读 24 组范例、22 组契约和 6 组专项的原始计数器，逐项核对了 3,352 项声明的命中来源。878 个教学程序命中 2,671 项，988 个契约测试新增 561 项，专项再增加 66 项。合计观察到 3,298 项，含间接调用。相对 885 第三版，各项首次命中分类保持不变。

第一轮范例中 XWS-Client 的 `inspect_result.xl` 发生断言失败。保留失败日志，逐组复核已完成的 22 组程序和计数器，另外重跑 XWS-Client 与 XWS-Server 两组后通过。首次失败原因仍未确定。891 版已单独改进了回环对端错误的报告。

8 个 HTTP 服务端入口和 1 个 MQTT 入口使用等价路径。另有 45 项没有独立计数器，其中 43 项由 XACME 常驻宿主提供。会话包另两项使用 XLLM 的实现，以下计数取自会话包运行时的 XLLM 计数器，未重复计入覆盖数。

| 共享实现 | 范例调用次数 | 契约测试调用次数 |
| --- | ---: | ---: |
| `xllmEstimateMessageTokens` | 159 | 401 |
| `xllmEstimateTextTokens` | 712 | 1,798 |

## 2026-12-28 Linux 邮件定位和查询快照

[逐项复核记录](../dev/release-materials/provenance/xrt-linux-mail-query-20261228.json) · [按位置读取附件](../lib/bindings/xmail/examples/locate_part.xl) · [混合字段查询](../lib/bindings/xhttp/examples/query_mixed_fields.xl)

Linux x86_64 第 419 批的 2 个邮件范例和 2 个测试均通过 JIT 和独立运行。定位附件后得到 4 个字节，末字节为 255。第 432 批的 3 个查询范例和 2 个测试验证了二进制值、无值字段和迭代器快照。两批分别核对了 714 和 856 份输入，使用同一组编译器、运行库和 XRT 核心头文件。

这两批使用各自冻结的源码。第一批早于邮件游标的 `nextInfo`，第二批早于后续请求头和表单改动。只按实际覆盖的版本记录。

## 2026-12-28 XLLM-Session 复用会话配置

[范例](../lib/bindings/xllm-session/examples/reuse_config.xl) · [配置与分配测试](../lib/bindings/xllm-session/test/session_allocations.xl) · [模型限制与别名](../lib/bindings/xllm-session/test/session_profiles.xl) · [验收记录](../dev/release-materials/provenance/xrt-session-reuse-config-20261228.json)

`SessionConfig.reset()` 先释放复制的摘要样式，再调用 XRT 的配置初始化函数，恢复窗口、预算和日志选项的默认值。它原地修改同一个配置对象，已创建的会话保留各自的配置。范例依次输出 `general 4096` 和 `default 131072`。测试覆盖连续重置、禁止分配时清理样式、别名、关闭后访问和模型配置重用。

Windows 上的 10 个程序分别通过源码、自动、静态和动态链接验证，共 40 次 JIT、40 个独立程序。352 项工具测试通过。范例加入 892 候选包，891 试用包保持原样。

| 链接方式 | 每轮新建和关闭 | 复用并重置 | 手写 C 重置 |
| --- | ---: | ---: | ---: |
| 静态 | 10.13 微秒 | 1.58 微秒 | 0.016 微秒 |
| 动态 | 10.39 微秒 | 1.50 微秒 | 0.014 微秒 |

运行 `tools/check_xllm_bench.py` 时选择 `--workload xllm-session-config --pairs 7 --warm 128`。两种链接方式共测量 56 个进程，表中为每轮热调用的中位数。复用方案在测量前打开配置，两侧都从没有自定义样式的状态开始。每轮 xlang 分配由 3 次降至 0 次，重分配均为 0。双方仍有耗时差距，专项未替换原有新建配置的基准。

## 2026-12-28 会话配置的编辑器支持

[范例](../lib/bindings/xllm-session/examples/reuse_config.xl) · [语言服务检查](../tools/check_xrt_editor.py) · [测试](../tools/test_check_xrt_editor.py) · [核验记录](../dev/release-materials/provenance/xrt-editor-session-reset-20261228.json)

在 `config.reset(` 后，参数提示为 `config.reset()`，无参数也无返回值。在 `first.copyConfig(` 后，提示为 `first.copyConfig(sessions.SessionConfig) as bool`，保留了示例中实际使用的导入别名。两处跳转均与离线目录登记的源码和行号一致。

在 Windows 892 暂存目录中用 `xlangs.exe` 检查了 25 个包的 56 组补全、悬停和跳转。其中 53 组检查方法参数，3 组检查只读属性。每组都截短成员名，再用补全结果恢复原文件，恢复前后的 112 次完整源码检查通过。353 项工具测试通过。图形界面运行单独验证。

## 2026-12-28 Windows 892 试用包

[压缩包与核验记录](../dev/release-materials/provenance/xrt-trial892-20261228.json) · [下载和运行](#windows-892-试用版) · [会话配置的编辑器支持](#2026-12-28-会话配置的编辑器支持)

Windows x64 试用包包含 25 个扩展包。892 个独立范例和 12 个配套文件均通过编译检查，联合导入和 24 个静态库联合验证通过。逐项核对了 1,973 个归档文件、25 份安装说明和手册中的 892 份范例下载，其中 109 份附有辅助文件。离线手册可查询 16,277 项声明。首次生成目录时隔离工具目录缺文件，补齐后重新生成并核对了 1,204 个编译器输入文件。

29 个 JIT 抽查程序全部通过。从手册下载新增的会话配置范例，JIT 和独立运行输出均与预期相符。891 版的范例源码保持不变。本次重建了 XLLM-Session 及其依赖方 XWORK，另外 23 个包沿用已核对的构建产物。全量运行和性能另计。

在本地 XRT `cb51b0fa` 上重新比对，25 个扩展包、50 个输入头文件与锁定的 `ea48ba0e` 一致。核心 SDK 仍与随包编译器配套。正式运行目录未修改。

## 2026-12-28 Linux 模型恢复与 WebSocket 客户端

[运行与编译记录](../dev/release-materials/provenance/xrt-linux-model-drafts-20261228.json) · [模型流中断](../lib/bindings/xllm/examples/stream_receipt.xl) · [替换草稿](../lib/bindings/xwork/examples/recover_draft.xl) · [同步连接](../lib/bindings/xws-client/examples/connect_synchronously.xl)

Linux x86-64 虚拟机中，5 个范例和 7 个测试通过 JIT 和独立程序运行。逐份核对了编译输入、独立程序摘要与实际输出。来宾系统先启用本机回环。所有测试均使用本地数据或本机服务。

- XLLM 核对中断前的 HTTP 状态、批量输入拒绝、重试回调及错误名称。
- XWORK 核对不完整草稿的替换、参数纠正和重连。共享观察者、嵌套路由回退和槽位复用也通过独立编译运行。
- XLLM-Session 核对请求绑定和借用失效条件。XWS-Client 核对握手协商结果和同步连接状态。

本次使用加入 `SessionConfig.reset()` 之前的源码快照，未计入配置复用专项或全包原生安装测试。

## 2026-12-28 Windows 892 的 IDE 预览

[运行说明](E:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/editor597/preview/README.md) · [复用配置的 IDE 截图](E:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/editor597/lesson1/reuse_config/view.png) · [逐项结果和摘要](../dev/release-materials/provenance/xrt-desktop892-20261228.json)

预览目录含一套配套工具、25 个扩展包、离线手册和可以直接修改的 904 份教学文件。已对照试用包核对 1,973 个文件，并在验证前后确认目录中 3,185 个文件的摘要一致。目录使用本地字体，只供本机试用，不随命令行压缩包分发。

在预览目录重新执行 56 组语言服务检查、10 次命令行运行。临时副本把表单范例中的 `%FF` 改为 `%41` 后，输出最后一个字节从 255 变为 65。原范例保持不变。

隐藏窗口逐包运行一个范例，另运行流中断、草稿恢复、复用配置、邮件分段四个范例。首次成功 28 项。XLLM-Session 的 `output_budget.xl` 已构建运行且任务返回 0，但 IDE 进程退出码为 1。关闭自动诊断重跑通过，随后恢复原有设置重跑也通过。已保留首次失败的日志和截图，原因尚未确定。

## 2026-12-28 Windows 888 全量运行

[逐包统计和文件摘要](../dev/release-materials/provenance/xrt-runs888-20261228.json) · [对应试用包](#windows-888-试用版)

在 Windows 888 版上，25 个包的 888 个独立范例全部通过 JIT 和独立编译运行。每个程序的两份输出均与预期一致，未复用其他批次的运行结果。核对了每个程序的编译清单、独立程序摘要和运行包中的对应源码，共涉及 1,670 个开发包和运行包文件、3 个系统库。

新增的 XHTTP 表单解码范例先输出 `space 32`，再输出 `sample 2 0 255`，保留了零字节和 255。使用配套归档检查工具另核对了手册、编译清单及全部 888 组运行输出。这是 Windows 试用包的验证记录，Linux 单独验收。

## 2026-12-28 Windows 892 的模块和旧包迁移

[模块与迁移核验](../dev/release-materials/provenance/xrt-upgrade-892-20261228.json) · [试用包和手册](#windows-892-试用版)

892 版的 25 个包通过 3,352 个函数声明、5,375 个字段与 3,073 个常量的核对。联合导入程序通过 JIT 和独立运行。每个包各有静态及动态链接的消费模块，50 个模块均完成两次调用和实际卸载。XACME 的 14 个离线程序和本机证书流程复测了 42 个入口。XACME 的输入文件与 891 版一致。简写入口 `xrtAcmeClientIssue` 没有直接调用。

在隔离副本中从 218 个包迁移到 224 个包。196 个包原样保留，8 个替换、11 个退役、3 个迁移依赖，另加 17 个。55 个教学程序、联合导入、6 个 HTTP 范例、4 个 C 程序及 4 对 xlang 和 C 程序均通过。迁移后的 Volc 客户端使用专用的本机回环验证环境，13 次运行均得到预期的成功和拒绝响应。

旧 SDK 的 `xge_shape_ex` 仍要求 `_xge_native` 2.0.0、ABI 1，实际是 3.0.0、ABI 2。该问题已在输入中存在，保留了对应文件。正式安装目录未改动。

## 2026-12-28 Windows 892 版的 158 组性能对照

[逐组结果和原始文件索引](../dev/release-materials/provenance/xrt-bench-892-20261228.json) · [复用会话配置专项](#2026-12-28-xllm-session-复用会话配置) · [各包统计](#产品与首轮工作顺序)

在 892 版上重新测量了 25 个包的 158 组场景。每组运行 7 对独立进程，每个进程执行一次初始调用和 128 次热调用。复算 49 个程序的 2,212 份记录后，109 组 XRT 分配和重分配中位数与 C 一致，47 组有额外分配。另有 2 组 XWS-Server 回环场景的分配数低于 C，单独列出。

与 891 版相比，分配中位数变化只出现在 XWS-Server 的 4 组本机回环测试。两版使用相同的场景清单。分配一致不能证明耗时一致。这批基准保留了配置对象的完整创建和关闭流程，原地重置单独测量，避免混用两种操作的结果。

## 2026-12-28 会话性能的四种操作

[对照工具](../tools/check_xrt_bench.py) · [回归测试](../tools/test_check_xrt_bench.py) · [手写 C 与 xlang 原始结果索引](../dev/release-materials/provenance/xrt-bench-session-choices-20261228.json)

用 `--package xllm-session --pairs 7 --warm 128` 分别测量返回字符串、写入预分配缓冲区、新建配置和重置已打开的配置。Windows 892 试用包共运行 112 个独立进程。下表为每次热调用的中位数。

| 操作 | xlang 静态 / 动态耗时（微秒） | xlang 分配次数 | C 分配次数 |
| --- | ---: | ---: | ---: |
| `state` | 0.731 / 0.751 | 1 | 0 |
| `stateBuffer` | 1.196 / 1.192 | 0 | 0 |
| `configOwner` | 9.955 / 10.000 | 3 | 0 |
| `configReset` | 1.423 / 1.484 | 0 | 0 |

四种操作的重分配中位数均为 0。复用配置降低了耗时与分配次数。状态名写入缓冲区省去了一次分配，本轮用时却高于直接获取字符串。缓冲区和复用配置均在计时前准备。

新版报告用 `workloadVersion` 区分场景清单，25 包完整清单增至 162 组。对原有 158 组报告复核时，470 个结果文件的大小和修改时间保持不变，分配统计与原报告一致。355 项工具测试通过。另与 XRT `7f48c769` 核对，25 个包和 50 个头文件均与锁定版本一致。

## 2026-12-28 Windows 892 版的 162 组性能对照

[逐组结果和原始文件索引](../dev/release-materials/provenance/xrt-bench-892-reuse-20261228.json) · [会话性能的四种操作](#2026-12-28-会话性能的四种操作) · [各包统计](#产品与首轮工作顺序)

在 892 版上重新测量了 25 个包的 162 组场景。每组运行 7 对独立进程，每个进程执行一次初始调用和 128 次热调用。复算 49 个程序的 2,268 份记录后，113 组 XRT 分配和重分配中位数与 C 一致，49 组有额外分配。

这次对同一套 892 版 SDK 重新测量，未复用先前的进程结果。新增的状态缓冲区、原地重置配置各测静态和动态两种链接方式，四组分配和重分配中位数均为 0。在原有 158 组中，分配中位数变化限于 XWS-Server 的 4 组本机回环测试。直接分发的两组样本从略低于 C 变成略高于 C，差异受回环调度影响。分配一致不能证明耗时一致。

## 2026-12-28 Windows 888 原生调用复核

[分包与计数记录](../dev/release-materials/provenance/xrt-all-calls-888-20261228.json) · [全量运行](#2026-12-28-windows-888-全量运行)

从 24 组范例、22 组契约测试和 6 组专项重新读取原生计数器。880 个范例命中 2,675 个入口，988 个契约测试再命中 557 个，专项再命中 66 个。3,352 个声明中实测命中 3,298 个，包含原生内部调用。

相对 886 版，四个此前靠契约测试覆盖的函数已由教学范例直接或间接触发。[请求编辑](../lib/bindings/xhttp/examples/edit_request_fields.xl)覆盖 `xrtHttpRequestEditTrailers`、`xrtHttpRequestTrailer` 和 `xrtHttpRequestTrailers`，[原地解码表单](../lib/bindings/xhttp/examples/form_in_place.xl)覆盖 `xrtFormParse`。总命中数量不变。

9 个入口使用等价实现。另有 45 个声明没有独立的扩展库计数器，其中 2 个由 XLLM 与会话包共用，43 个由 XACME 常驻组件提供。单独重放 15 个 XACME 程序的记录，核对了 42 个入口，未与其他扩展重复计数。

## 2026-12-28 XHTTP 定位查询快照

[读取二进制字段](../lib/bindings/xhttp/examples/read_query_snapshot.xl) · [游标与生命周期测试](../lib/bindings/xhttp/test/query_snapshot_contract.xl) · [运行与性能记录](../dev/release-materials/provenance/xrt-query-reader-20261228.json)

用 `QueryParamsSnapshot.open(query)` 复制一次查询。原查询关闭后，快照仍可读取。用 `position` 记住下一项，`seek(mark)` 恢复位置。缓冲区太小时 `nextInto` 保留原位置和缓冲区内容，扩容后可以重试。多处引用同一快照时也会共享游标。已有的 `QueryParamsIter` 继续可用。

Windows 上 10 个范例和 4 个测试分别通过源码、自动链接、静态链接和动态链接验证，共 56 次 JIT 和 56 个独立程序。测试覆盖空查询、重复名称、二进制值、末尾定位、越界、关闭后访问与分配失败。Linux 第 444 批单独验证。

静态和动态链接分别测量 18 种读取方式。每种运行 7 对独立进程，热调用各遍历 128 次。下表列出每轮校验 4 个字段的中位数。两端均在计时前准备好输出缓冲区。

| 操作 | 每轮 XRT 分配次数 C / xlang | 静态微秒 C / xlang | 动态微秒 C / xlang |
| --- | ---: | ---: | ---: |
| 迭代器每轮创建快照 | 3 / 16 | 3.93 / 57.30 | 3.97 / 59.57 |
| 直接创建快照再读取 | 3 / 6 | 3.82 / 29.83 | 4.01 / 30.74 |
| 回到同一快照开头再读取 | 0 / 0 | 0.21 / 17.61 | 0.20 / 18.31 |

最后一行不计首次复制。复用消除了重复读取时的 XRT 分配和重分配，耗时仍有差距。

## 2026-12-28 XHTTP-Server 读取连接槽状态

[本机回环范例](../lib/bindings/xhttp-server/examples/observe_connection.xl) · [连接控制测试](../lib/bindings/xhttp-server/test/connection_control_contract.xl) · [HTTPS 测试](../lib/bindings/xhttp-server/test/service_tls_contract.xl) · [实测记录](../dev/release-materials/provenance/xrt-observe-connection-20261228.json)

通过 `connection.retainInto(slot)` 发布连接后，其他线程可以调用 `slot.status()` 取得协议阶段、端点序号和 TLS 标志。先检查 `Present`。空槽返回假，已关闭的连接返回真且状态为 `XHTTP_CONN_CLOSED`。状态副本在槽关闭后仍然可用。需要独立控制连接时，仍可用 `slot.retain()`。

Windows 上 3 个范例和 2 个测试通过源码、自动链接、静态链接和动态链接验证，共 20 次 JIT 和 20 个独立程序。验证了发布前、正文暂停时、结束后、关闭槽后以及 HTTPS 连接上的行为。Linux 第 445 批单独验证。

性能对照覆盖 6 个场景、两种链接方式，每组运行 7 对独立进程，每个进程热调用 128 次。状态查询的两端均已持有连接。静态链接下 C 和 xlang 每次读取三个字段的耗时中位数分别为 0.037 和 0.513 微秒，动态链接下分别为 0.041 和 0.519 微秒。两端均无新增 XRT 分配或重分配。独立引用的创建与释放另测，xlang 仍比 C 多两次分配。

## 2026-12-28 Windows 889 全量运行

[分包统计与核验记录](../dev/release-materials/provenance/xrt-runs889-20261228.json) · [试用包与手册](#windows-889-试用版)

25 个包中的 889 个独立范例在 Windows 上全部通过 JIT 和独立编译运行，两份输出均与预期一致。未复用旧批次的运行结果。另核对了每个独立程序的输入清单、产物摘要和对应范例，涉及 1,671 个文件和 3 个系统库。

新增的 [XMAIL 分段读取范例](../lib/bindings/xmail/examples/list_part_ranges.xl)读取两个 MIME 分段，分别核对了 3 字节正文和以零字节开头的 2 字节二进制内容。Linux 另行验证。

## 2026-12-28 Windows 893 试用包

[文件摘要与核验记录](../dev/release-materials/provenance/xrt-trial893-20261228.json) · [下载和运行](#windows-893-试用版) · [查询快照的性能对照](#2026-12-28-xhttp-定位查询快照)

25 个扩展包共 893 个独立范例和 12 个辅助文件，全部通过编译检查。联合导入和 24 个静态库联合验证通过。核对了 1,974 个归档文件、25 份安装说明、1,204 个编译器输入和离线手册中的 16,288 项声明。手册可下载 893 个范例，其中 109 个带有配套文件。新增查询快照的类型和 10 个成员均能定位到源码。

30 个 JIT 抽查全部通过。单独从手册下载查询快照范例，JIT 和独立程序输出均符合预期。892 版已有的范例源码保持不变。全量运行另计。

首次装配检测到专项构建的 XHTTP 带有附加链接项，按标准流程重新构建了带 C 适配源码的 XHTTP。其余 24 个包沿用上版产物。修正隔离验收脚本中的输入路径后重新验证。比对本地 XRT `73fb9d22`，25 个扩展包、50 个输入头文件与锁定的 `ea48ba0e` 一致。核心 SDK 与随包编译器配套。正式运行目录未修改。

## 2026-12-28 Windows 893 接口和升级验证

[按包核验记录](../dev/release-materials/provenance/xrt-upgrade-893-20261228.json) · [试用包和手册](#windows-893-试用版)

原生签名和布局检查覆盖 3,352 个函数、1,190 个记录、5,375 个字段、118 类回调。3,073 个语言常量匹配。公开调用路径中有 3,296 个直接或间接路径、9 个等价实现、43 个常驻入口和 4 个共享入口。此处按静态关系统计。

25 个包各通过静态和动态两种共享模块测试，50 个模块均调用两次并核对实际卸载。修正测试脚本的 SDK 路径后，独立复核 15 个 XACME 程序，命中 42 个原生入口。剩余 `xrtAcmeClientIssue` 的语言调用使用 `IssueEx`。另在本地 TLS 回环上执行 13 次传输测试，每次均核对 200 和 400 两种响应。

隔离升级从 218 个包变为 224 个。196 个包保持原摘要，替换 8 个、退役 11 个、新增 17 个，另核对 3 项迁移。升级后联合导入 25 个包，通过 55 个范例、4 组 MQTT 和 Redis 对照、6 个 HTTP 应用与 4 个 HTTP 混编程序。旧目录里的 `xge_shape_ex` 依赖 `_xge_native` 2.0 ABI 1，原本安装的是 3.0 ABI 2。此项冲突保留在记录中，未改动正式目录。

## 2026-12-28 Windows 893 版的 162 组性能对照

[原始输出复算记录](../dev/release-materials/provenance/xrt-bench-893-20261228.json) · [试用包和手册](#windows-893-试用版)

使用同一套 893 安装文件运行 49 个独立程序，按包、场景和链接方式分为 162 组。每组各启动 7 对手写 C 与 xlang 进程，共 2,268 次。每个进程先调用 1 次，再重复 128 次。已核对程序摘要、每次输出、冷热中位数和分配次数。

热调用中有 113 组的 XRT 分配和重分配中位数与 C 相同，48 组更高，1 组更低。较低的一组为 XWS-Server 动态链接的 `dispatch`，C 和 xlang 每轮分别为 35.039062 和 35.015625 次。与 892 版同场景相比，分配中位数发生变化的 4 组都涉及 XWS-Server 本机回环调度。不能据此判定速度优势，也不能从分配一致推断零桥接开销。

## 2026-12-28 XACME 升级前检查运行库

[运行库匹配记录](../dev/release-materials/provenance/xrt-acme-host-20261228.json) · [检查程序](../tools/check_xrt_upgrade.py)

XACME 直接调用常驻组件，清单里没有独立的原生库。升级时按已安装的语言源码收集函数、属性、构造和释放入口，再与实际运行库的导出表比较。回归用例同时核对常驻符号清单和两个通用入口。

用 Windows 893 版和带有名称查找功能的候选各运行 25 项测试。旧包需要 29 个符号，在新旧运行库均通过检查。候选需要 30 个符号，在新版通过。搭配旧版时，检查明确报告缺少 `xl6AcmeProviderIndexV1 (xacme)`。候选 Linux 共享库的 ELF 动态符号表也包含全部 30 项。此处只记录导出检查，程序执行另验。

## 2026-12-28 XACME 按名称查找 DNS 服务商

[离线范例](../lib/bindings/xacme/examples/find_provider.xl) · [注册表测试](../lib/bindings/xacme/test/registry.xl) · [双平台回执](../dev/release-materials/provenance/xrt-provider-index-20261228.json) · [升级检查](#2026-12-28-xacme-升级前检查运行库)

`xacme.DnsProvider.IndexOf(name)` 在当前构建启用的内置服务商中查找完整标识，区分大小写。命中返回从零开始的索引，空串和未命中返回 `-1`。示例输出 `tencent 2` 和 `local-only unavailable`。跨版本配置请保存名称，使用时再查索引。调用新方法需要配套编译器和含 `xl6AcmeProviderIndexV1` 的运行库。既有入口和 XRT 源码保持不变。

常驻入口按长度读取借用的字符串。Windows 和 Linux x86-64 各验证 16 个直接调用，包含没有终止符的切片和含零字节的输入。两端都在默认安装和源码导入下，用 JIT 和独立 AOT 跑通范例与注册表测试。已有字符串在禁止分配时仍能完成命中和未命中查询。Windows 两种导入方式各通过 12 个离线程序，另核对共享模块两次调用、卸载和本地模拟签发。Linux 扩展回归单列。

Windows 同一运行库对照中，直接在循环内写字符串字面量时，生成的 C 在调用前执行 `xlir_string_from_utf8`，每次查询比手写 C 多一次 XRT 分配。把两个名称放到循环外准备，命中和未命中各 7 对进程的首次调用和 128 次预热循环均为零分配、零重分配。此时每次热查询中位数约为 0.160 和 0.173 微秒，手写 C 为 0.055 和 0.074 微秒。准备字符串的成本另计。计数相同不能说明耗时相同。

联合回归覆盖 37 个测试模块的 367 项测试和 4 项头文件测试。编译器契约清单共 3,716 项。验收在隔离目录进行，正式运行目录未变。

## 2026-12-28 性能对照新增四组操作

[场景清单](../tools/check_xrt_bench.py) · [版本兼容核对](../dev/release-materials/provenance/xrt-bench-selection-20261228.json)

第 3 版性能对照保留全部 162 组操作，增加 XACME 按名称查找的命中和未命中，以及 XHTTP-Server 读取连接槽状态的静态、动态两种链接方式。XACME 在两种场景中都直接使用循环内的字符串字面量，计入构造成本。25 个包共 49 个程序、166 组对照。

重新读取 892 和 893 的三份报告，按原始版本分别核对 158、162、162 组。没有版本字段时沿用第 1 版。清单更新不改变历史结果，新增场景的实测单独记录。

## 2026-12-28 逐对核对分配和重分配次数

[复算回执](../dev/release-materials/provenance/xrt-allocation-pairs-20261228.json) · [逐对差异](E:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/pairs616/verify2-893.json) · [Windows 893 原始对照](#2026-12-28-windows-893-版的-162-组性能对照)

在 `tools/check_xrt_bench.py` 原命令后加 `--allocation-pairs 路径.json`，把差异写到新文件。复核旧结果时使用当时的 SDK 和工作负载源码，并加 `--verify-only`。原始样本和报告保持不变。

每个场景分别比较首次调用和预热循环。差异项记录进程对编号，`c` 与 `xlang` 的两个数字依次为该段调用的分配和重分配总次数，保留原始整数。即使只有一个样本不同，或 xlang 次数较少，也会列出。

在 893 版原始样本里，每个阶段各有 1,134 对。首次调用有 330 对计数不同，预热循环有 343 对不同。162 组中有 114 组的全部首次调用相同，113 组的全部预热循环相同，两个阶段全部相同的有 113 组。该检查无法单独判定差异由哪一层引入，也不衡量耗时。

## 2026-12-28 XACME 首版独立命令行包

[Windows x64](E:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/acme617/preview1/xlang-xacme-windows-x64.zip) · [Linux x86-64](E:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/acme617/preview1/xlang-xacme-linux-x86_64.tar.gz) · [验收记录](../dev/release-materials/provenance/xrt-acme-preview-20261228.json) · [接口说明](#2026-12-28-xacme-按名称查找-dns-服务商)

两个压缩包只带 XACME 扩展和配套的命令行工具，使用 `dd5e46329` 的语言绑定。解压到空目录，按包内 README 运行。两个平台都从压缩包重新解压，核对全部 37 个文件，在没有包路径覆盖的环境中执行 8 个离线范例。每端 8 次 JIT、8 次独立 AOT 均符合预期。独立程序在另一个目录执行。读取已有账户的第九个程序不计入离线验收。

Linux x86-64 另在无外部网络的 QEMU 客户机中从默认安装和源码各运行 12 个程序，核对所有 JIT 和独立程序的输出、编译输入和产物摘要。共享模块先调用两次，再核对卸载。

直接写入字面量的首版，每次查询比 C 多一次 XRT 分配。将同样的字符串放在循环外准备，命中和未命中各 7 对进程在首次调用和 128 次预热调用中都没有分配和重分配。两份测试的 C 代码相同。虚拟机耗时只用于同环境对照。以上记录只对应首版，未修改正式运行树。

## 2026-12-28 XACME 借用名称字面量

[Windows x64 试用包](E:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/view621/preview1/xlang-xacme-view-windows-x64.zip) · [Linux x86-64 试用包](E:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/view621/preview1/xlang-xacme-view-linux-x86_64.tar.gz) · [双平台记录](../dev/release-materials/provenance/xrt-acme-literals-20261228.json) · [查询范例](../lib/bindings/xacme/examples/find_provider.xl)

`DnsProvider.IndexOf("cf")` 可以直接传入字面量。绑定借助[内联函数](../lib/bindings/xacme/include/xacme_provider.h)把字节地址和长度传给 `xl6AcmeProviderIndexV1`，调用结束后不持有名称。调用方式、返回类型、常驻入口和 XRT 均保持不变。升级检查会核对安装包的头文件与宿主导出。此前缺少常驻入口的运行库仍需要更新。

与[首版](#2026-12-28-xacme-首版独立命令行包)对照，保留原来的查询循环和 C 参考代码。每种查询在每个平台各执行 7 对进程，每个进程先调用 1 次，再循环 128 次。逐对核对原始计数，两端命中和未命中均由每次多 1 次 XRT 分配降到 0 次，重分配也为 0 次。`ProviderId` 仍然需要为返回的字符串分配内存。

| 平台与场景 | C 热调用中位数（微秒） | xlang 热调用中位数（微秒） |
| --- | ---: | ---: |
| Windows 命中 | 0.0539 | 0.0688 |
| Windows 未命中 | 0.0703 | 0.0773 |
| Linux 客户机 命中 | 0.7867 | 0.9206 |
| Linux 客户机 未命中 | 1.0442 | 1.0650 |

Linux 在无外部网络的 QEMU 客户机中运行，耗时只适合同环境比较。两个平台均从压缩包重新解压，核对全部 38 个文件，每端通过 8 个离线范例的 JIT 和独立 AOT。源码与默认导入另在 Windows 各跑 12 个程序，在 Linux 各跑 3 个注册表专项程序。两端均验证共享模块两次调用及卸载。Windows 另通过本地签发与回调生命周期回归。两个试用包都只带 XACME 扩展，未替换正式运行目录。

### 2026-12-28 语言服务验证服务商查询与连接状态

两个 Windows 895 候选分别核对了 58 份语言服务交互记录，覆盖 25 个包。对[服务商查询](../lib/bindings/xacme/examples/find_provider.xl)和[连接槽状态](../lib/bindings/xhttp-server/examples/observe_connection.xl)检查补全、悬浮声明、参数提示及定义跳转。使用独立的 `xlangs.exe` 标准输入输出协议，未操作图形界面。

- `DnsProvider.IndexOf` 返回有符号的 `int`，可表示未命中的 `-1`。首版提示带参数名 `string name`，内联版本提示 `string`，悬浮声明仍可查看参数名。
- `slot.status()` 返回范例所用别名下的 `http.HttpConnectionStatus`。

[两版输入、检查项和交互记录摘要](../dev/release-materials/provenance/xrt-editor-895-20261228.json)

### 2026-12-28 Windows 895 试用包

两个候选各包含 25 个扩展包，其中 24 个带静态库，XACME 使用常驻组件。各自验证 895 个独立程序、12 个辅助文件和 25 包联合导入。离线手册收录 16,295 个扩展条目，109 个程序包含多个源文件。每个候选各抽查 32 个 JIT 程序。从手册下载新增的两个范例后，也分别验证了 JIT 和独立 AOT。

| 候选 | 归档文件 | SHA-256 |
| --- | ---: | --- |
| [首版](../dev/release-materials/provenance/xrt-trial895-20261228.json) | 1,976 | `9eb47105764738f68defa7eacc3eebefe9a7bce8ad1a0e3ecd2a3730d7934d91` |
| [优化版](../dev/release-materials/provenance/xrt-trial895-view-20261228.json) | 1,977 | `96755c5fa20d7320f602b70643efc1bd22de619e8f6ba75cd85f1219bbdc3ec8` |

首版使用配套 SDK 重建 24 个静态包。与 893 版相比，除新增的两个程序外，865 个范例源文件字节发生变化，统一换行后内容全部相同。优化版沿用首版的编译器、运行库和 24 个静态包，更新 [XACME 名称查询](../dev/release-materials/provenance/xrt-acme-literals-20261228.json)。两个版本均保留原始记录，全部程序的运行结果另行统计。试用包未覆盖正式运行目录。

### 2026-12-28 XACME 常驻组件调用覆盖

两个 Windows 895 候选各完成 16 个程序的独立采集和原始计数重放。覆盖率工具在重编译时加入当前安装包的头文件目录，链接与编译器生成代码匹配的值比较实现。前者用于按名称查找服务商，后者用于版本存储测试。

每版都实际观察到 43 个上游函数中的 42 个。查询范例调用服务商数量接口 10 次、标识接口 8 次。[语言层](../lib/bindings/xacme/src/xacme.xl)的 `Client.Issue()` 将备用链选项设为假，通过[常驻组件](../src/runtime/xl6_xacme.c)调用 `xrtAcmeClientIssueEx`。短入口 `xrtAcmeClientIssue` 的调用计数仍为零。证书流程使用本地模拟服务。

[链接修复和两次采集记录](../dev/release-materials/provenance/xrt-acme-profile-link-20261228.json)

## 2026-12-28 Windows 891 全量运行

[分包统计与核验记录](../dev/release-materials/provenance/xrt-runs891-20261228.json) · [试用包与手册](#windows-891-试用版)

25 个包中的 891 个独立范例在 Windows 上全部通过 JIT 和独立编译运行，两份输出均与预期一致。未复用旧批次的运行结果。另核对了每个独立程序的输入清单、产物摘要和对应范例，涉及 1,673 个文件和 3 个系统库。

[XLLM 流式回执](../lib/bindings/xllm/examples/stream_receipt.xl)在本机服务返回 HTTP 200 且内容中断时输出 `local.42 200 unfinished`。[XWORK 草稿恢复](../lib/bindings/xwork/examples/recover_draft.xl)验证重新生成后的结果 `complete 2 1`。这两项均使用本地数据。

## 2026-12-28 Windows 892 动态调用复核

[按包查看计数和原始记录的摘要](../dev/release-materials/provenance/xrt-all-calls-892-20261228.json) · [892 试用版](#windows-892-试用版)

在 24 个带原生库的包上重放了 884 个范例程序和 990 个契约程序的调用记录，并合并六组专项测试。按首次观察到调用的阶段归类，范例命中 2,675 个声明，契约补充 557 个，专项再补充 66 个，共 3,298 个。包含库内部调用。

在 3,352 个声明中，另有 9 个通过等价入口执行、43 个在 XACME 常驻组件中单独计数、2 个由 XLLM 与 XLLM-Session 共享实现。常驻组件直接观察到 42 个函数。与 888 版比对，各声明的分类未改变。该统计不反映分支覆盖率。

## 2026-12-28 Windows 895 首版性能对照

[首版 166 组测量](../dev/release-materials/provenance/xrt-bench-895-20261228.json)对应[首版运行包](../dev/release-materials/provenance/xrt-trial895-20261228.json)。每组使用 7 对进程，每个进程先运行一次，再连续运行 128 次。共 49 个独立程序、2,324 份进程输出。逐对核对 XRT 分配与重分配，首次有 117 组全部相同，热循环有 115 组全部相同，两项均相同的有 115 组。

本版新增的连接槽状态读取在静态和动态链接下均无分配。两个服务商名称查询场景传入字面量时，首版每次调用均比手写 C 多一次分配。该记录用于对照后续的[文本借用优化](../dev/release-materials/provenance/xrt-acme-literals-20261228.json)。

## 2026-12-28 Windows 895 首版接口和旧包迁移

[核验记录](../dev/release-materials/provenance/xrt-upgrade-895-20261228.json) · [首版安装树](../dev/release-materials/provenance/xrt-trial895-20261228.json)

- 接口核对覆盖 3,352 个函数、5,375 个字段和 118 种回调，3,073 个语言常量通过 JIT 和独立运行。25 个包联合导入时使用 24 个静态库，50 个消费模块分别完成两次调用和实际卸载。
- 首次联合检查只列出 39 个依赖符号。隔离升级已核对全部 69 个，包括 XACME 的 30 个依赖。再用更新后的检查工具回查原始联合安装树，结果一致。
- 在隔离副本中新增 17 个包、替换 8 个、退役 11 个，迁移 3 个 Volc 包并保留 196 个无关包。迁移后通过 55 个程序、6 个 HTTP 应用、4 个 HTTP 配套 C 范例和 4 对 MQTT 与 Redis 范例。本机 HTTPS 回环完成 13 次运行，每次分别验证成功与拒绝响应。
- 原有的 `xge_shape_ex` 与 `_xge_native` 版本不匹配仍保留。未修改正式运行树。

## 2026-12-28 Windows 895 优化版性能对照

[结果与输入摘要](../dev/release-materials/provenance/xrt-bench-895-view-20261228.json) · [逐对分配差异](E:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/view619/full4-verify-pairs.json) · [首版对照](#2026-12-28-windows-895-首版性能对照)

25 个包共 49 个独立程序，166 组场景，2,324 份进程输出。每种场景交替运行 7 对 C 和 xlang 进程，每个进程先测一次，再测 128 次。静态、动态和常驻入口分别计数。检查工具重放原始输出，独立复算了分配、重分配和耗时。

| XRT 分配与重分配的比较方法 | 首版相同组数 | 优化版相同组数 |
| --- | ---: | ---: |
| 热调用中位数 | 115 | 119 |
| 首次调用的 7 对记录逐对相同 | 117 | 118 |
| 热循环的 7 对记录逐对相同 | 115 | 117 |
| 首次与热循环均逐对相同 | 115 | 117 |

两种链接方式下，XWS-Server 本机回环分派 `dispatch` 的热调用中位数都与 C 一致，但每种方式都有 6 对热循环的分配计数不同。两组均未计入逐对一致的 117 组。

XACME 的两种字面量查询从每次多分配一次降至零。下列四组均无 XRT 分配和重分配，但仍有耗时差异。下表为每轮热调用的中位数，单位为微秒。

| 场景 | 手写 C | xlang |
| --- | ---: | ---: |
| 查询命中 | 0.0547 | 0.0672 |
| 查询未命中 | 0.0758 | 0.0875 |
| 连接槽状态，静态 | 0.0344 | 0.5141 |
| 连接槽状态，动态 | 0.0383 | 0.4977 |

## 2026-12-28 Windows 892 全量运行

[分包统计与核验记录](../dev/release-materials/provenance/xrt-runs892-20261228.json) · [试用包与手册](#windows-892-试用版)

25 个包中的 892 个独立范例在 Windows 上全部通过 JIT 和独立编译运行，两份输出均与预期一致。未复用旧批次的运行结果。另核对了每个独立程序的输入清单、产物摘要和对应范例，涉及 1,674 个文件和 3 个系统库。

新增的 [XLLM-Session 范例](../lib/bindings/xllm-session/examples/reuse_config.xl)先用通用样式和 4,096 的输出上限创建会话，重置配置后再创建第二个会话。两种运行方式都分别读回了 `general 4096` 和 `default 131072`。

## 2026-12-28 XHTTP 刷新查询快照

[Linux 源码版运行和配对结果](#2026-12-28-linux-查询快照复用)

[两页查询范例](../lib/bindings/xhttp/examples/refresh_query_snapshot.xl) · [行为测试](../lib/bindings/xhttp/test/query_snapshot_contract.xl) · [分配失败测试](../lib/bindings/xhttp/test/url_allocation_failures.xl) · [Windows 核验记录](../dev/release-materials/provenance/xrt-query-refresh-20261228.json)

已有的 `QueryParamsSnapshot` 可以调用 `fields.replaceFrom(query)`，独立复制新字段并将游标移回开头。多个引用观察同一份快照。随后可以清空或关闭原查询。要回看同一批字段时，直接使用 `fields.seek(0)` 即可。

快照沿用创建时的大小限制。容量超限或分配失败会抛出错误，清空未完成的副本并让游标归零。传入已关闭的源时，调用在复制前被拒绝，原快照内容和位置不变。测试覆盖重复键、无值字段、显式空值、二进制值、空查询、失败重试以及存储扩容的两处分配失败。

Windows 上的 11 个范例和 4 个契约程序在源码、自动、静态与动态模式下各通过一次 JIT 和独立运行，共 60 次 JIT、60 个独立程序。工具测试通过 364 项。895 版试用包维持原样，新增范例进入 896 候选。

查询专项比较了 19 个场景的静态与动态链接，共 532 份进程记录。每组交替执行 7 对进程，每个进程先测一次，再测 128 次。下表比较每次读取 4 个字段的热调用中位数，时间单位为微秒。复用场景在计时前已创建副本和缓冲区。

| 链接方式与操作 | C 时间 | xlang 时间 | C 分配次数 | xlang 分配次数 |
| --- | ---: | ---: | ---: | ---: |
| 静态，每次新建 | 4.1156 | 30.7289 | 3 | 6 |
| 静态，刷新并读取 | 0.5305 | 17.9031 | 0 | 0 |
| 静态，回看原数据 | 0.2203 | 18.1000 | 0 | 0 |
| 动态，每次新建 | 3.9742 | 32.3078 | 3 | 6 |
| 动态，刷新并读取 | 0.5320 | 18.2672 | 0 | 0 |
| 动态，回看原数据 | 0.2156 | 18.2375 | 0 | 0 |

刷新和回看两种操作在所有冷、热配对中均无 XRT 分配或重分配。xlang 的耗时仍高于手写 C。本表只比较容量足够的复用场景，扩容时可能分配内存。

## 2026-12-28 Windows 895 优化版升级

[安装树、接口与迁移记录](../dev/release-materials/provenance/xrt-upgrade-895-view-20261228.json) · [首版对照](#2026-12-28-windows-895-首版接口和旧包迁移)

重新从本地旧版复制一份独立的运行目录，完成 218 到 224 个全局包的迁移。两次演练使用的旧版扩展树摘要不同，分别按各自的输入核对了 196 个保留包。原有 `xge_shape_ex` 的依赖版本问题依旧存在。

联合安装和升级后的安装树均通过 69 个宿主符号检查。25 个包的联合程序通过 JIT 和独立编译运行，24 个外部原生包与 SDK 匹配，50 个消费模块经过两次调用和实际卸载。复核了 3,352 个函数声明、5,375 个字段，以及 3,073 个语言常量的 JIT 和独立运行输出。

迁移后的 55 个程序、6 个 HTTP 应用、4 个 HTTP 配套 C 范例和 4 对 MQTT 与 Redis 范例均通过。三个 Volc 包在本机 HTTPS 回环完成 13 次测试，每次核对 200 与 400 响应。以上结果均来自隔离目录。

## 2026-12-28 XHTTP 查询性能场景

统一对照清单第 4 版纳入[查询专项](../tools/check_xhttp_query_bench.py)的全部 19 个场景。新加入的五种操作各测静态和动态链接，25 包合计从 166 组增至 176 组。

- `flags` 与 `flags_text` 读取裸参数和带等号的字段，后者同时取得文本。
- `reader_new` 每轮创建快照，`reader_seek` 在已有快照中定位，`reader_refill` 将新字段复制到已有快照。

[检查器回归记录](../dev/release-materials/provenance/xrt-workloads-query-20261228.json)核对了 10 份旧版报告的场景清单。用新版检查器读取 895 优化版的 2,324 份进程输出，166 组的逐对差异与原记录完全相同，其中 117 组所有冷、热配对的分配和重分配次数都与 C 相同。旧版报告沿用测量时的清单。

## 2026-12-28 Windows 896 查询快照的语言服务

在[刷新查询快照](../lib/bindings/xhttp/examples/refresh_query_snapshot.xl)中，`fields.replaceFrom(query)` 跳转到 [QueryParamsSnapshot 的方法](../lib/bindings/xhttp/src/query_params.xl#L123)。方法补全为 `func(xhttp.QueryParams)`，参数提示为 `fields.replaceFrom(xhttp.QueryParams)`，调用没有返回值。

[语言服务记录](../dev/release-materials/provenance/xrt-editor-896-20261228.json)包含 25 个包的 59 份独立交互，核对诊断、定义位置、悬停、补全和适用的签名提示。此项通过标准输入输出调用 `xlangs.exe`，图形界面的运行任务单独验证。

## 2026-12-28 Windows 895 的 IDE 预览

[本机打开说明](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/desktop629/preview/README.md) · [验收记录](../dev/release-materials/provenance/xrt-desktop-895-20261228.json)

此预览使用 Windows 895 优化版的配套工具链，独立于主仓库的 `release/`。共核对 3,192 个文件，其中 1,977 个与命令行包逐文件一致。可编辑的副本包括 895 个程序和 12 个辅助文件。此版包含名称查询、连接槽状态和查询快照定位，后续的快照刷新范例从 896 版开始提供。

- IDE 在 25 个包中各执行一个范例，另测 `find_provider`、`observe_connection` 和 `read_query_snapshot`。28 项全部取得成功记录，核对进程退出码、目标文件、构建与运行结果、至少 60 帧渲染和 1280 × 820 截图。截图只核对格式、分辨率和哈希。
- 默认诊断设置下 16 项成功。其余 12 项在高负载下遇到非零退出码，IDE 的等待上限为 30 秒。关闭自动诊断复测通过 9 项。对余下的 XLLM-Session、XMAIL 和 XWS-Client，另将隐藏的 IDE 测试进程优先级临时调到高于正常后通过。保留全部首轮与重试结果，未改动 IDE 超时时限。
- 另核对 58 份语言服务交互和 13 次命令行运行输出。其中一次在工作副本中将表单末字节从 255 改为 65，运行包的源码保持不变。

## 2026-12-28 离线查看逐对性能差异

[Windows 895 优化版对照表](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/metrics635/review4/xrt25-895.html) · [回放和界面检查](../dev/release-materials/provenance/xrt-bench-viewer-20261228.json)

[性能检查器](../tools/check_xrt_bench.py)支持 `--html 文件名`。编译和重放时都可使用，输出到新文件。报告内含配对差异和经核验的测量值，可离线使用。下列命令在原测试目录、原 SDK 和对应的绑定源码下重放，`$xl` 指向配套编译器，`$out` 指向原始测试结果目录。

```powershell
python tools/check_xrt_bench.py --xl $xl --out $out --pairs 7 --warm 128 --verify-only --html xrt25.html
```

在热循环中筛选“仅配对有差异”，可以看到 XWS-Server 的静态和动态分派。两种模式均有 6 对分配计数不同。点击场景名可展开耗时范围和不一致的原始整数。搜索 `xws visit` 和 `xws reuse` 可比较传递函数名和复用回调的分配成本。计数一致不能证明耗时、复制或其他开销相同。

## 2026-12-28 Windows 896 迁移前的运行库检查

[预检结果与文件摘要](../dev/release-materials/provenance/xrt-host-896-20261228.json) · [检查工具](../tools/check_xrt_upgrade.py)

用 `--kit` 传入带有 `report.json` 和 `runtime/` 的装包目录，可在复制旧包前检查平台、运行库导出、XRT 核心头文件、两种链接清单和原生库文件。下例从仓库根目录运行，`$kit` 指向装包目录，输出路径应为新目录。成功时生成 `host.json`。此命令不启动编译器，不执行范例。

```powershell
python tools/check_xrt_upgrade.py --kit $kit --xl release/win_x64/xl.exe --out build/xrt-host-check
```

配套的 896 候选工具链通过 69 个符号和 24 个原生包的 SDK 检查。本机 `release/win_x64` 在核对时使用另一版核心头文件，24 个原生包均不匹配，且 `xl.dll` 缺少以下入口。

| 缺少的入口 | 使用该入口的包 |
| --- | --- |
| `xl6AcmeProviderIndexV1` | XACME |
| `xl6ForeignNetDeferViewsV1` | XHTTP-Server |
| `xl6NetRefFromBytesV1` | XHTTP-Server、XWS、XWS-Group |

试用时请保留候选包内配套的编译器、运行库和头文件。正式目录未更新。此项通过后仍需分别验证安装、执行和卸载。

## 2026-12-28 Windows 896 试用包

[下载目录和启动命令](#windows-896-试用版) · [装包清单与输出摘要](../dev/release-materials/provenance/xrt-trial896-20261228.json)

25 个包中只有 XHTTP 相对 895 优化版发生变化。其余 24 个包和工具链的文件哈希保持一致。新增一个独立范例，保留既有范例。离线手册包含 16,296 条接口记录，可单独下载 896 个程序，其中 109 个需要配套源码。

- 解压后逐文件核对 1,978 个文件。归档 SHA-256 为 `26db726f4f13344a6a6804b9048a7e876723b2cc6b370049cd426ad20b798d01`。
- 同时导入 25 个包成功，896 个程序与 12 个辅助文件全部通过 `xl check`。
- 在含空格的中文解压目录运行 33 个 JIT 范例并逐一核对输出。另从手册下载刷新快照范例，单独验证 JIT、独立编译和运行，以及编译输入来源。
- 此记录不代表 896 个程序均已执行完毕。全量运行、原生库升级与性能另行核验。未覆盖全局 SDK。

## 2026-12-28 Linux 查询快照复用

[Linux 原始记录摘要](../dev/release-materials/provenance/xrt-query-refresh-linux-20261228.json) · [Windows 四种模式](#2026-12-28-xhttp-刷新查询快照)

在无外网的 Linux x86_64 虚拟机内，用配套工具链直接编译 XHTTP 源码。11 个范例和 4 个契约程序均通过 JIT 和独立 AOT 运行，输出与 Windows 测试夹具一致。程序覆盖刷新后的游标重置、原查询清空、超限、关闭以及分配失败后重试。

在同一独立程序中交替运行 C 和 xlang，3 组各 7 对，共 42 次进程运行。每次先调用一轮，再连续运行 128 轮。下表为热循环每轮 XRT 分配次数的中位数。

| 操作 | C | xlang |
| --- | ---: | ---: |
| 新建快照 | 3 | 6 |
| 定位已有快照 | 0 | 0 |
| 刷新已有快照 | 0 | 0 |

已有快照容量足够时，定位和刷新两组的每对首次与热循环都没有 XRT 分配或重分配。记录中的耗时来自 QEMU 软件模拟，不能据此判断原生平台速度。此处只覆盖源码包，原生静态库和动态库另验。

## 2026-12-28 Windows 896 的 IDE 预览

[本机打开说明](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/desktop636/preview/README.md) · [刷新查询快照范例](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/desktop636/preview/lessons/xhttp/examples/refresh_query_snapshot.xl) · [验收记录](../dev/release-materials/provenance/xrt-desktop-896-20261228.json)

此预览与主仓库的 `release/` 目录分开。共核对 3,194 个文件，其中 1,978 个与命令行试用包逐文件一致。可编辑副本包含 896 个独立范例和 12 个辅助文件。可在 IDE 里打开上面的范例，运行后依次看到 `page 1`、`page 2` 和 `flag true`。

IDE 从 25 个包中各运行一个范例，另测 `find_provider`、`observe_connection`、`read_query_snapshot` 和 `refresh_query_snapshot`。29 项均核对进程退出码、目标文件、构建与运行结果、至少 60 帧渲染和 1280 × 820 截图。截图仅核对格式、尺寸和哈希。

为适应 IDE 内置的等待时限，测试时关闭自动诊断，将隐藏的 IDE 进程优先级临时调至高于正常。首轮通过 27 项。另在新目录复测通过 2 项，原始失败记录保留。

另核对 59 份语言服务交互和 14 次命令行运行的完整输出。其中一次在工作副本里将表单末字节从 255 改为 65，验证修改后可以运行且不影响原包。

## 2026-12-28 Windows 896 版的 176 组性能对照

[交互性能报告](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/metrics635/new1/xrt25-896.html) · [测量摘要](../dev/release-materials/provenance/xrt-bench-896-20261228.json) · [每对样本的分配差异](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/suite633/full4-verify-pairs.json)

25 个包共构建 49 个独立程序。每组交替启动 7 对手写 C 与 xlang 进程，先测一次，再测 128 次热调用。2,464 份进程输出均已重放和独立复算。报告可按包、链接方式和测量阶段筛选，点击场景名可查看每对分配差异。

- 123 组在每对首次调用和热循环中，XRT 分配与重分配次数均与 C 一致。单看首次调用有 125 组一致。
- 53 组的热调用分配中位数不同，其中 52 组 xlang 较多，1 组较少。XWS-Server 在本机回环分派消息时，静态链接有 7 对、动态链接有 6 对热循环计数不同。两种链接方式的差异方向相反，不能据此认定开销固定。
- 分配次数相同不保证耗时相同。本轮只覆盖表内场景，仍需按实际用途检查热点。

相对 895 优化版，新增的 10 组来自以下 5 个 XHTTP 场景的静态和动态链接。表中两种方式的每轮热调用分配次数中位数相同，重分配均为零。

| 操作 | 场景 | C | xlang |
| --- | --- | ---: | ---: |
| 读取文本后统计无值字段 | `flags_text` | 0 | 7 |
| 直接判断是否有值 | `flags` | 0 | 0 |
| 新建快照 | `reader_new` | 3 | 6 |
| 定位已有快照 | `reader_seek` | 0 | 0 |
| 刷新容量足够的快照 | `reader_refill` | 0 | 0 |

只关心字段是否有值时可用 `hasValueAt`。频繁读取不同批次的查询参数时，可参考[复用快照的范例](../lib/bindings/xhttp/examples/refresh_query_snapshot.xl)。

## 2026-12-28 Windows 896 版的接口和升级演练

[验收摘要与原始材料索引](../dev/release-materials/provenance/xrt-upgrade-896-20261228.json) · [配套工具链要求](#2026-12-28-windows-896-迁移前的运行库检查)

25 个包的声明核对覆盖 3,352 个函数和 5,375 个字段，3,073 项语言常量分别通过 JIT 和独立程序断言。接口路径检查未发现遗漏，这项静态检查不计作逐函数行为测试。

- 同时导入 25 个包，核对 24 个原生静态库、69 个运行库入口和 JIT、独立程序输出。每个包分别以静态和动态方式构建共享调用模块，50 项均执行两轮，再验证模块及选中的动态依赖实际卸载。
- 在隔离副本中新增 17 个包、替换 8 个包、退役 11 个旧包、迁移 3 个 Volc 依赖包。原有 218 个包调整为 224 个，另外保留的 196 个包哈希与上次演练相同。原有的 `xge_shape_ex` 对 `_xge_native` 版本要求不匹配，仍需独立处理。
- 升级后重新验证联合导入、55 个旧范例、4 对 MQTT 与 Redis 程序、6 个 HTTP 应用及 4 个 C 对照程序。Volc 传输另在私有验证环境执行 13 次，未更改系统信任配置。

这次演练使用独立目录，未替换本机的全局安装。

## 2026-12-28 Windows 893 全量运行

[分包统计与核验记录](../dev/release-materials/provenance/xrt-runs893-20261228.json) · [试用包与手册](#windows-893-试用版)

25 个包中的 893 个独立范例在 Windows 上全部通过 JIT 和独立编译运行，两份输出均与预期一致。未复用旧批次的运行结果。另核对了每个独立程序的输入清单、产物摘要和对应范例，涉及 1,675 个文件和 3 个系统库。

新增的 [XHTTP 范例](../lib/bindings/xhttp/examples/read_query_snapshot.xl)演示如何在快照上定位字段，区分无值标志和二进制数据。两种运行方式都读回了 `weather`、`flag true` 和 `data 0 255`。

## 2026-12-28 具名函数的同步回调

[语言规则](foreign-declarations.md#同步捕获回调与独立-epoch) · [源码验证记录](../dev/release-materials/provenance/xrt-sync-adapters-20261228.json) · [XWS 用例](../lib/bindings/xws/bench/close_workload.xl) · [XWS-Group 用例](../lib/bindings/xws-group/bench/result_workload.xl)

普通编译模式下，编译器可以省去只用作本次同步回调的临时闭包。生成的代码用 `xl6SyncCallbackBeginDirectV1` 登记活动，回调函数与调用者必须在同一代码模块中。分配失败、错误优先级、借用期限和线程限制仍由测试覆盖。该入口需要新版编译器和运行库配套使用，XRT 源码和既有上下文布局不变。

Windows 和 Linux x64 各让同一个导出函数运行 1,000 次。每次进入宿主导出接口取得一次代码引用，内部两次回调没有增加引用，退出后活动记录和引用均归零。两个平台均连续生成三次 C 代码，普通模式有 12 处直接调用和 41 处闭包调用，调试模式有 53 处闭包调用，恢复普通模式后结果与第一次相同。每个平台还检查了 199 种无效中间表示，生成 C 源码和头文件的 398 次尝试均被拒绝且输出为空。

Linux 使用 QEMU 运行原生校验器，并用 Linux 目标编译器重新编译 Windows 生成的测试代码。这里只记录源码验证，独立工具链、共享模块、性能和分发包另行核对。

## 2026-12-28 升级前检查同步回调入口

[配套检查记录](../dev/release-materials/provenance/xrt-sync-host-20261228.json) · [检查工具](../tools/check_xrt_upgrade.py) · [命令用法](#2026-12-28-windows-896-迁移前的运行库检查)

做扩展包迁移前，`--kit` 和 `--host-only` 都会检查同目录编译器库声明的同步回调入口。生成的调用来自编译器，因此单独写入 `synchronousCallbackSymbols`。包自身声明的运行时依赖仍记在 `runtimeSymbols`。检查仅读取导出表，正式演练向隔离目录复制工具链后会再次核对编译器库的摘要。

Linux x64 使用 XACME、XWS、XWS-Group 和实际动态库交叉配对。新旧两套各自配套时都通过，旧编译器配新版运行库也通过。新编译器配旧版运行库时，工具在运行范例前指出缺少 `xl6SyncCallbackBeginDirectV1`。Windows 上复验了优化前的 896 范例试用包，原有的 69 个运行时符号与 24 套原生 SDK 均匹配。上述检查不代替运行时行为测试。

## 2026-12-28 Linux 同步回调实测

[工具链、独立程序与原始计数](../dev/release-materials/provenance/xrt-sync-linux-20261228.json) · [编译条件和调试模式](#2026-12-28-具名函数的同步回调)

Linux x64 在 QEMU 中用本机版 `xl` 生成 C 代码、执行 JIT、编译并连续运行三次独立程序。另一个共享模块在两个独立进程中各调用两次后卸载。每次导出调用经过两个具名回调，宿主记录到一次取得和一次归还代码引用，卸载后进程中已找不到该模块。

首轮虚拟机未启用回环。语言和共享模块测试通过，两个网络基准均未能运行。启用回环后，两项基准重建所得的程序分别与首轮逐字节一致。XWS 的 `visit` 与 XWS-Group 的 `callback` 各按交替顺序运行 7 对 xlang 与手写 C 进程。28 个进程各测首次调用及随后 128 次调用，计量区间内的分配和重分配均为零。

以上使用源码包。原生静态库和动态库另行验收，模拟器耗时不用于推断真实硬件性能。

## 2026-12-28 MQTT 收发缓冲区复用课

[课程源码](../examples/learn/extlibs/mqtt/04_reuse_publish_buffers.xl) · [四节课的 Windows 运行记录](../dev/release-materials/provenance/xrt-mqtt-lesson-20261228.json)

在仓库根目录运行以下命令。将 `$xl` 指向 [896 版试用包](#windows-896-试用版)解压目录下的 `xl.exe`。

```powershell
& $xl run examples/learn/extlibs/mqtt/04_reuse_publish_buffers.xl
```

同一对缓冲区依次处理 3、1、0、2 字节的载荷。先用 `publishFrameSize` 算出帧长，设置可写长度再调用 `publishFrameInto`。只在当前帧上检查字节可用 `payloadRange`。需要在清空帧后保留载荷时，先用 `payloadInto` 复制到独立的接收缓冲区。每次按新长度调整接收区，空载荷会输出 `11 0 empty`，最后一帧会输出 `13 2 00ff`。

本课属于通用学习目录，未改变扩展包内 896 个程序的统计。四节 MQTT 课均通过 Windows 类型检查、JIT 与独立程序输出核对。

## 2026-12-28 MQTT 构帧和载荷的分配对照

[逐对复核与分项实验](../dev/release-materials/provenance/xrt-mqtt-buffer-counts-20261228.json) · [长短载荷复用课](#2026-12-28-mqtt-收发缓冲区复用课) · [手写 C 对照](../lib/bindings/xmqtt/bench/compat_reference.c)

Windows x64 的静态库、动态库与 Linux x64 的源码包使用相同的基准源码。每种配置运行 8 项，每项交替启动 7 对进程，合计 336 个进程。下表列出每次操作的 XRT 分配次数。首次调用与随后 128 次调用折算后的数值一致，重分配次数均为零。

| 操作 | xlang | 手写 C |
| --- | ---: | ---: |
| `publishFrame` 返回独立帧 | 14 | 2 |
| `payloadBytes` 返回独立载荷 | 12 | 2 |
| `publishFrameInto` 写入已有帧，两种输入 | 0 | 0 |
| `payloadInto` 写入独立的已有缓冲区 | 0 | 0 |
| `payloadRange` 读取位置和长度 | 0 | 0 |
| 读取帧长度或计算构帧长度 | 0 | 0 |

复用路径在计量开始前准备缓冲区。只读范围依赖原始帧，覆盖帧之前要读完或复制。两端又通过 JIT 和独立程序复核 16 种调用方式。局部创建含三个字节的 `Buffer` 观察到 2 次分配，通过函数返回同样内容观察到 13 次。该实验提示应继续检查对象返回和所有权处理，不能据此把全部差异归给某个函数。Linux 另运行了三个载荷范例，模拟器计时不参与硬件性能比较。

## 2026-12-28 Linux MQTT 四节课复验

[Linux 运行记录](../dev/release-materials/provenance/xrt-mqtt-lesson-linux-20261228.json) · [Windows 运行记录与用法](#2026-12-28-mqtt-收发缓冲区复用课)

Linux x64 在 QEMU 中使用源码包对四节课逐一检查并执行 JIT，课程文件与 Windows 验收时一致。第三课在回环端口完成发布与确认。第四课另构建了独立程序，构建报告记录了 361 个输入文件，程序连续运行三次。各次输出都与课程目录登记值相同。未连接外部服务。

## 2026-12-28 Windows MQTT 事务回调中的 Packet

[新增回归](../lib/bindings/xmqtt/test/server_session_hooks_contract.xl) · [原生包、退出及卸载记录](../dev/release-materials/provenance/xrt-mqtt-worker-20261228.json) · [历史现象](../docs/foreign-declarations.md)

服务端在接收 QoS 1 发布时，对同一请求先运行捕获变量的访问器，再把具名函数直接交给 `visitRecipients`。第二次访问在工作线程内创建 `Packet`，读取并解码收件方的 MQTT 5 帧，检查主题和二进制载荷，最后关闭对象。程序还要等网络引擎和工作线程都退出。旧探针在原路径不可用，本次基于现行契约重建场景。

使用优化前的 896 版试用包，对照程序和新增检查的程序共通过 4 次 JIT、20 次独立程序运行。新用例生成共享模块后，静态和动态链接各启动 100 个进程，每个进程均核对导出成功、模块回收和物理卸载。动态链接还核对了提供方 DLL 已卸载。未复现历史超时，未确定当时的根因。

JIT 覆盖自动选择和显式动态链接。额外强制静态 JIT 时，两个程序都被拒绝。该归档中的 `xmqttJWCurrent` 使用 Windows 原生线程局部存储，TCC 要求由 PE 加载器处理。静态库已通过独立程序和共享模块测试。本次仅修改包内测试及其锁定摘要，跨平台和新版编译器结果单独记录。

## 2026-12-28 Windows 同步回调的版本搭配和模块卸载

[构建、版本搭配和卸载记录](../dev/release-materials/provenance/xrt-sync-windows-20261228.json) · [Linux 运行记录](../dev/release-materials/provenance/xrt-sync-linux-20261228.json)

新版编译器会生成 `xl6SyncCallbackBeginDirectV1`。升级前检查在新版编译器搭配旧版运行库时明确报出缺失入口。新编译器配新运行库、旧编译器配新运行库均通过检查，各核对 69 个运行时符号和 24 个原生包。后两组分别需要两个和一个同步回调入口。这里的版本搭配只检查宿主能力。

新版工具链另构建了一个共享模块。两个参数都把具名函数直接传给同步访问器，上下文参数分别在首位和末位。三个独立进程各调用两次导出函数，每次只取得和释放一次外层模块租约，回调内验证所有者仍然有效。各进程均完成模块清理、两次运行库回收检查，并确认 DLL 已从进程卸载。

隔离构建在链接后因缺少嵌入范例中断，补齐 14 个文件后继续。两份 DLL 及其导出定义文件的摘要保持不变。首次卸载测试将生成的同名 C 文件误作混编输入，改用单独文件名后通过。仓库的运行目录未替换。

## 2026-12-28 Windows WebSocket 同步回调的分配对照

[逐组计数和原始样本摘要](../dev/release-materials/provenance/xrt-sync-ws-20261228.json) · [配套版本和卸载检查](#2026-12-28-windows-同步回调的版本搭配和模块卸载)

使用相同的原生包、xlang 负载和 C 对照，在 896 版工具链和新版工具链上分别核对 196 个进程的输出。每组交替顺序运行七对进程，分别测量第一次调用和接下来的 128 次调用。

| 负载 | 链接方式 | 旧版 xlang 每次分配 | 新版 xlang 每次分配 | 手写 C 每次分配 |
| --- | --- | ---: | ---: | ---: |
| XWS `visit` | 静态及动态 | 2 | 0 | 0 |
| XWS-Group `callback` | 静态及动态 | 2 | 0 | 0 |

另外十组保持零分配。14 组每轮的 XRT 分配及重分配次数都与 C 一致。实测耗时仍有差异，共享机器上的结果仅供定位。同步回调测试程序另通过 JIT 和独立运行，生成代码有 12 处直接调用和 41 处原有路径。

## 2026-12-28 升级时保留旧课程并追加新课

[迁移工具](../tools/stage_xrt_upgrade.py) · [升级与课程核对记录](../dev/release-materials/provenance/xrt-upgrade-lessons-20261228.json) · [新增 MQTT 课](../examples/learn/extlibs/mqtt/04_reuse_publish_buffers.xl)

旧安装可能少于当前仓库的课程数。升级时仍要求每节旧的 XRT 课程都有对应的替换项，保留原来的顺序及无关元数据。新增课按包内顺序追加，课程条目必须与仓库目录一致，源码和配套文件必须符合打包时的字节规则。遇到路径冲突、缺课、内容不符或未登记的条目会中止。

Windows 隔离演练使用 896 版原生包。25 个包的课程从 46 节增到 47 节。合并后的全局目录从 1,805 节增到 1,806 节，与上次迁移相比只在末尾追加 MQTT 第四课。全局包从 218 个变为 224 个，196 个无关包保持原摘要。旧环境中 `xge_shape_ex` 要求的 `_xge_native` 版本与实装版本不符，仍单独列出。

46 个工具测试通过。两次独立组装的运行树摘要与升级报告一致。25 个包通过联合导入的 JIT 和独立运行，56 节相关课程全部通过，其中原有 55 节输出摘要与上次一致。未覆盖安装目录。

## 2026-12-28 同步 SDK 中的回调和 XACME 声明

[构建工具](../tools/stage_xrt_sdk_headers.py) · [Windows 与 Linux 检查记录](../dev/release-materials/provenance/xrt-sdk-aliases-20261228.json)

完整 SDK 可能同时保留顶层、`__xl_runtime` 和 `__xl_compiler/src/runtime` 三处同名头文件。旧副本可能盖过内置头文件中的新声明。两平台的构建脚本沿用相同的同步工具，检查并刷新已有的 `xl6_sync_callback.h` 和 `xl6_xacme_abi.h`。精简 SDK 无须新增副本。使用 `--check` 只检查，不写入。

将同一组旧头文件放入隔离的 Windows 和 Linux x64 SDK。两端均检出并刷新六份旧副本，第二次检查没有差异。按平台清单分别核对 573 个运行时头文件，并验证错误平台选择会失败。三个磁盘路径和内置清单导出的目录各通过一次 GCC 签名检查。Linux 在 QEMU 中运行，原外层脚本额外要求课程测试的结束语，按本项检查的输出及来宾退出码复核通过。此次没有改动已安装的运行目录。

## 2026-12-28 Windows HTTP 客户端的同步访问器

[负载](../lib/bindings/xhttp-client/bench/borrow_workload.xl) · [同进程 C 对照](../lib/bindings/xhttp-client/bench/borrow_reference.c) · [分配与耗时记录](../dev/release-materials/provenance/xrt-http-borrow-windows-20261228.json)

对同一客户端和已经收到的本机响应，分别读取工作线程数、引擎统计、响应状态和响应头数量。旧版每次把函数名直接传给 `withEngine` 或 `withResponse` 都多两次分配。新版这四处调用每项连续 128 次的分配、释放和重分配计数均为 0，与手写 C 一致。预先转换为函数值的四项仍使用原路径，在循环内也保持 0 次分配。第九项检查流配置默认值。

两版分别覆盖静态、动态链接，JIT、独立程序，以及 C 和 xlang 两种起始顺序。16 个进程共核对 2,304 条计时和 288 条堆记录。统计不含建立连接、创建函数值和首次初始化的分配，不能据此推断完整请求没有开销。

## 2026-12-28 HTTP 客户端同步回调课

[运行这节课](../examples/learn/extlibs/xhttp-client/01_check_worker_capacity.xl) · [两版工具链和课程索引](../dev/release-materials/provenance/xrt-client-lesson-20261228.json)

在本机启动一个工作线程，把具名函数直接交给 `withEngine` 读取统计，再用捕获阈值的回调检查容量。两版 Windows 工具链都通过检查、JIT 和独立运行。将线程数改为 2 后两次判断都返回真。新版生成代码保留捕获阈值的闭包，另一处使用直接调用。

全库课程目录共核对 2,850 项。25 个扩展包的课程子集含 48 节，独立程序目录仍为 896 项。以 1,805 和 1,806 节的两份已迁移目录分别合并，结果都包含相同的 1,807 条路径，原有顺序保留。这里仅验证目录和导航，不代表已执行全部课程。

## 2026-12-28 XRT 离线练习册

[生成工具](../tools/xrt_learning_guide.py) · [课程运行及归档记录](../dev/release-materials/provenance/xrt-learning-48-20261228.json)

练习册支持按包筛选、搜索标题及源码、查看预期输出，三节邮件课可以切换到配套的本机服务源码。复制受限时页面选中文本。在断网的 Chromium 中，以 1,300 和 390 像素两种宽度逐课检查了标题、命令、源码及预期输出，另验证筛选和复制回退。剪贴板测试使用模拟接口。

Windows 练习包的 48 节课逐一通过检查、JIT 和独立程序运行。重新解压并核对 1,981 个文件，另跑了 HTTP 工作线程、MQTT 缓冲区和 SMTP 点开头正文三个示例。归档 SHA-256 为 `140bed29eabc856995cb5f6fdfa07d025a513825163fc7644794a27d36dcaabd`。该练习包独立于已安装的 SDK，不含 IDE。

可对包含 `examples/learn/catalog.json` 和 `extlibs` 的配套目录生成独立页面。输出请选择新文件。

```powershell
python tools/xrt_learning_guide.py --runtime $sdk --platform win_x64 --out learn.html
```

## 2026-12-28 Windows 896 同步回调试用包

[归档、ABI 检查和抽测记录](../dev/release-materials/provenance/xrt-trial896-sync-20261228.json) · [回调性能对照](#2026-12-28-windows-websocket-同步回调的分配对照)

配套工具链通过 25 包联合导入检查和 908 个文件的 `xl check`，包含 896 个独立入口和 12 个辅助文件。核对 3,352 个上游函数、5,375 个字段及 118 个回调。离线手册收录 16,296 条语言层声明，109 个范例可下载多文件组合。

归档中 24 个原生包的静态和动态文件均已核对，XACME 使用常驻组件。解压后抽测 33 个 JIT 范例，另验证刷新查询快照的独立程序。其余执行结果与完整的性能对照另记。压缩包 SHA-256 为 `6446691d9f7120f9fb3c83d570b550f147b7ac9ddb42aa6b3748ced3c3cf8132`。

## 2026-12-28 同步回调生成结果与 MQTT 卸载复验

[逐文件变化和卸载记录](../dev/release-materials/provenance/xrt-sync-sites-20261228.json) · [原有工作线程对照](#2026-12-28-windows-mqtt-事务回调中的-packet)

按可能出现同步访问器的调用名，从 14 个包筛出 85 个范例。逐一核对两版生成的 C 文件，87 处同步回调的签名和顺序保持一致。7 个范例中的 9 处改用具名函数直接调用，另外 78 处仍用原入口。生成代码中的闭包创建点从 139 个降到 130 个。这些数字统计生成代码，不能当作动态调用次数。

MQTT 事务工作线程回归在原来 6 处普通回调之外增加 1 处直接调用。新版 Windows 试用包通过 4 次 JIT、20 次独立运行以及静态和动态链接各 100 次独立进程卸载。每次都确认工作线程退出和消费模块物理卸载，动态链接时还检查提供方。四节 MQTT 短课另通过检查、JIT 和独立运行。

## 2026-12-28 Windows 895 首版全量执行

[按包计数和验收摘要](../dev/release-materials/provenance/xrt-runs895-20261228.json) · [对应的试用包](../dev/release-materials/provenance/xrt-trial895-20261228.json)

25 包共 895 个独立范例分别经过 JIT 和独立程序运行。所有输出都与预期一致，构建输入报告逐一对应到 895 份不同的程序映像。对照试用包清单重新核对 1,677 项不同的包内输入，归档手册中的输出也通过复验。记录对应引入同步回调优化前的 895 首版，不计入后续 896 版的复验数量。

## 2026-12-28 用同步回调版工具链复验升级副本

[两套工具链和程序核对记录](../dev/release-materials/provenance/xrt-sync-upgrade-20261228.json) · [升级目录组成](#2026-12-28-升级时保留旧课程并追加新课)

使用相同的 224 包升级副本，两版 Windows 工具链均通过 25 包联合导入，47 节 XRT 课和 9 节依赖课的源码与输出逐项一致。此处使用 1,806 节的目录，新增 HTTP 客户端课另有独立记录。还核对了 MQTT 和 Redis 的四对 xlang 与 C 程序、六个 HTTP 应用以及四个 HTTP C 范例。每个 HTTP C 范例的独立程序各执行五次。

首轮汇总脚本把空的跳过列表按数字比较，执行完成后断言失败。复核时直接检查了两份报告中的空列表、程序映像、输入摘要和逐项输出。原记录保留。

## 2026-12-28 Windows 895 动态调用记录

[逐包计数与复验摘要](../dev/release-materials/provenance/xrt-all-calls-895-20261228.json) · [对应的全量执行记录](#2026-12-28-windows-895-首版全量执行)

在 24 个带原生库的包上复核 886 个范例程序、990 个契约程序和六组专项测试。契约程序涉及 1,022 个源码文件。按首次观察到调用的阶段统计，范例命中 2,675 个声明，契约程序新增 557 个，专项再新增 66 个。合计 3,298 个，包含库内部的调用。

在 3,352 个声明中，另有 9 个经等价入口执行，两个由 XLLM 与 XLLM-Session 共享实现。43 个 XACME 常驻入口单独统计。最初的常驻采集任务未通过，合并时使用已核对的第二批常驻记录，直接观察到 42 个函数，尚未命中 `xrtAcmeClientIssue`。逐项核对后，各声明的分类与 892 版相同。计数不代表分支覆盖情况。

## 2026-12-28 Linux HTTP 引擎短课与访问器性能对照

[Linux 记录](../dev/release-materials/provenance/xrt-http-borrow-linux-20261228.json) · [Windows 对照](#2026-12-28-windows-http-客户端的同步访问器) · [工作线程短课](../examples/learn/extlibs/xhttp-client/01_check_worker_capacity.xl)

在 QEMU 中使用 Linux x64 源码包，对新旧编译器分别执行 JIT 和独立程序，交替选择手写 C 或 xlang 先运行。九组负载共核对 144 条堆记录和 1,152 条计时记录。四种直接传函数名的访问器从每 128 次调用分配 256 次降到 0 次，复用函数值和手写 C 的循环均保持 0 次。模拟器计时不用于硬件速度比较。

工作线程短课以 1 个和 2 个线程分别执行。两版源码都生成一处直接调用和一处闭包，各通过一次 JIT 和三次独立运行。线程数为 1 时，第二个容量判断返回假，线程数为 2 时返回真。

## 2026-12-28 在 IDE 中练习同步回调

[启动说明](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/desktop667/preview/README.md) · [HTTP 工作线程数](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/desktop667/preview/lessons/learn/extlibs/xhttp-client/01_check_worker_capacity.xl) · [MQTT 收发缓冲区](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/desktop667/preview/lessons/learn/extlibs/mqtt/04_reuse_publish_buffers.xl) · [验收记录](../dev/release-materials/provenance/xrt-desktop896-sync-20261228.json)

Windows x64 预览整合了 896 个独立范例、12 个辅助文件和 48 节短课。使用预览目录内配套的 IDE 打开 `lessons` 中的副本即可编辑，仓库运行目录保持原样。核对了清单中全部 3,265 个文件，以及 59 份语言服务交互和 14 次命令行运行的输出。修改表单输入的测试在另一份副本中进行，末字节从 255 变为 65。

IDE 在 25 个包中各运行一个范例，另运行 DNS 服务商查询、读取连接槽、查询快照的定位和刷新，以及上面两节短课。31 项均要求进程正常退出、构建与运行成功、目标文件正确且至少渲染 60 帧。截图核对格式、1280 × 820 尺寸和摘要。

隐藏窗口测试关闭自动诊断，进程优先级设为高于正常。首轮 29 项通过。XWORK 首次运行的任务返回成功，IDE 进程却以 1 退出。XWS-Client 两次退出时仍在等待任务。三次均超过 IDE 的 30 秒等待时限，保留了失败记录。两项都在新目录用相同的输入和检查条件复测通过。

## 2026-12-28 同步回调版的联合导入和卸载

[安装清单与核对结果](../dev/release-materials/provenance/xrt-stage896-sync-20261228.json) · [配套试用包](#windows-同步回调试用版)

Windows x64 配套工具链同时提供原有和新增的同步回调入口。核对了 3,352 个函数、5,375 个字段和 3,073 个常量。静态检查追踪到 3,296 条调用路径，另有 9 项等价实现、43 项常驻实现和 4 项共享实现。此处单独统计静态对应关系和实际运行次数。

25 包联合导入通过 JIT 和独立程序运行，核对了 24 份静态归档。每个包的动态与静态链接消费者模块各连续调用两次，50 个模块均验证了输出一致和物理卸载。XWS 的 14 个和 XWS-Group 的 8 个独立范例都通过 JIT、独立程序与预期输出检查。

## 2026-12-28 同步回调版的 176 组性能对照

[交互性能报告](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/sync656/html1/xrt25-896-sync.html) · [测量摘要](../dev/release-materials/provenance/xrt-bench-896-sync-20261228.json) · [逐对计数差异](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/sync656/full4-verify-pairs.json) · [上一版](#2026-12-28-windows-896-版的-176-组性能对照)

Windows x64 的两个版本使用相同的 25 个扩展包和 176 组场景。新版重新构建 49 个独立程序，每组交替启动 7 对手写 C 和 xlang 进程，各测首次调用和后续 128 次热调用。重放并独立复算全部 2,464 份进程输出。

| 比较 XRT 分配与重分配次数 | 上一版 | 同步回调版 |
| --- | ---: | ---: |
| 每对首次调用均一致 | 125 | 129 |
| 每对热循环均一致 | 123 | 127 |
| 两个阶段逐对均一致 | 123 | 127 |
| 热调用中位数一致 | 123 | 127 |

在报告中搜索 `xws visit` 或 `xws-group callback`，可以看到直接传入无捕获具名函数的结果。静态和动态两种链接方式下，xlang 每次热调用的分配次数中位数均由 2 降至 0，手写 C 为 0。四组的首次调用与热循环均逐对一致。

另有 49 组的热调用分配中位数高于 C。其中 XWS-Server 的回环分派包含并发收发。直接匹配房间名时，在 128 次热调用中静态、动态分别多 2 次和 1 次，取出独立字节再比较时两种方式均多 126 次。该结果随运行波动，不能把整个收发过程的差值直接归因于回调。分配一致也不保证耗时一致。

## 2026-12-28 XWS-Server 移交前访问连接的分配

[专项对照记录](../dev/release-materials/provenance/xrt-ws-preview-sync-20261228.json) · [测量代码](../lib/bindings/xws-server/bench/preview_workload.xl)

在 Windows x64 上先完成回环升级，再对尚未取走的连接分别检查是否存在、用具名函数读取状态和角色、读取快照。两版工具链使用相同的扩展包，静态、动态各测 7 对进程。共 168 份进程记录。

旧版的 `withConnection(inspect)` 在每组 128 次热调用中比 C 多分配 256 次。同步回调版降为 0 次，与 C 一致。只检查连接是否存在及直接读取快照时，两版和 C 的热调用均为 0 次。全部热调用均无重分配。

部分首次调用的计数不同，原始样本和分组差异均保留。这项测试只测读取过程，与包含网络收发的回环分派分开统计，未计入 176 组总表。

## 2026-12-28 用 48 节短课复验旧包迁移

[分批迁移与运行记录](../dev/release-materials/provenance/xrt-upgrade48-sync-20261228.json) · [升级工具](../tools/stage_xrt_upgrade.py) · [升级检查](../tools/check_xrt_upgrade.py)

使用 896 个范例对应的 Windows 工具链，在独立副本中对比三次升级。46、47、48 节 XRT 短课分别对应 1,805、1,806、1,807 节的课程目录。每版另有 9 节依赖课。三次分别运行 55、56、57 个程序，全部通过，未跳过。核对了每个程序的源码、构建输入、独立程序摘要以及 JIT 和独立运行输出。各版本重合的课程输出和归档选择一致。

- 三次均通过 25 包联合导入，校验 24 个静态归档和 69 个运行时符号。联合导入源码只有换行符不同，原始摘要各自保留。
- 复核了 4 对 MQTT 和 Redis 的 xlang、C 程序，6 个 HTTP 应用和 4 个 HTTP C 范例。每个 HTTP C 独立程序各运行 5 次。
- 218 包的旧目录中退役 11 个旧包，替换 8 个，新增 17 个，迁移 3 个依赖包。升级后共 224 包，其中 196 个无关包的摘要保持不变。

保留了原有的 `xge_shape_ex` 依赖问题。它要求 `_xge_native` 2.0.0 和 ABI 1，原目录提供的是 3.0.0 和 ABI 2。此轮未修改仓库的运行目录。

## 2026-12-28 XWS-Server 判断协商子协议

[离线握手范例](../lib/bindings/xws-server/examples/check_subprotocol.xl) · [移交连接前的检查](../lib/bindings/xws-server/examples/await_upgrade.xl) · [验收记录](../dev/release-materials/provenance/xrt-ws-server-protocol-20261228.json)

握手视图、请求握手视图和升级结果中的连接视图均可用 `matchesProtocol` 直接比较选中的名称。比较区分大小写。未协商时返回 `false`，空串不会匹配。测试覆盖候选名称、前缀、内嵌零字节、连接移交以及回调结束后视图失效。

Windows x64 的 7 个源码契约测试和 8 个独立范例均通过 JIT 和独立程序验证。新范例的静态及动态链接消费者各调用两次并验证卸载。Linux x64 虚拟机中，新范例通过 JIT 和独立程序三次复跑，输出为 `chat.v1 false` 和 `chat.v2 true`。

在 Windows 已完成升级的连接上，静态、动态各运行 7 对进程。每 128 次热调用，手写 C 和 `matchesProtocol` 都未分配，先取字符串再比较的写法分配 256 次。直接比较的首次调用在两种模式下各有 2 对计数不同。

初次构建隔离包时缺少宿主符号头文件，补齐相同版本的运行时源码后重新构建。未修改 XRT 或编译器。

## 2026-12-28 XWS-Client 判断协商子协议

[离线判断子协议](../lib/bindings/xws-client/examples/check_subprotocol.xl) · [沿用握手连接](../lib/bindings/xws-client/examples/attach_upgraded_stream.xl) · [验收记录](../dev/release-materials/provenance/xrt-ws-client-protocol-20261228.json)

在 `Client.check` 的回调内可用 `reply.matchesProtocol("demo.v2")`。它只判断已选中的名称。握手验证失败时仍会抛出异常，验证通过后应用可以根据子协议返回 `false`。需要把名称保留到回调外时，继续用 `protocol()` 取得独立字符串。

Windows x64 的 7 个源码契约和 8 个独立范例通过 JIT、独立程序验证。静态、动态消费者模块各连续运行新范例两次并确认卸载。Linux x64 虚拟机中，新范例通过 JIT 和独立程序三次复跑，依次输出 `demo.v1 false` 和 `demo.v2 true`。初次运行隔离源码测试时缺少本地 TLS 课的身份夹具，恢复相同版本的夹具后复测通过。

[握手性能对照](../tools/check_xws_handshake_bench.py)使用内存中的响应。Windows 上静态和动态各测 7 对进程。直接比较时，手写 C 和 xlang 的首次调用与 128 次热调用均未分配或重分配。先取字符串再比较的 xlang 写法首次分配 2 次，128 次热调用分配 256 次。

## 2026-12-28 同一扩展包的多程序性能对照

[WebSocket 专项报告](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/coverage673/web1-898.html) · [原始数据与重放摘要](../dev/release-materials/provenance/xrt-bench-multiple-programs-20261228.json) · [统一性能工具](../tools/check_xrt_bench.py)

第 5 版场景清单增加了 14 组静态、动态对照。XWS-Client 分开编译写入和握手程序，XWS-Server 分开编译路由分派和读取升级结果的程序。工具按各程序的参数格式调用，分别核对源码、构建输入、映像和原始样本。报告仍按包名、链接方式和场景筛选。

Windows 专项共 8 个映像、22 组对照、308 份进程记录。14 组热调用分配中位数与 C 一致，7 组的每对首次及热调用均一致。搜索 `protocol` 可比较直接判断与先复制字符串的差异。此处只统计两个包。新版完整清单共有 190 组，进度表保留上一轮完整测量结果。

工具的 29 项测试通过。用原 SDK 和源码重放第 4 版全部 176 组，逐对分配报告与存档一致。重放时保留原始目录，使用 `--verify-only` 并将输出指向新文件。

## 2026-12-28 WebSocket 子协议的安装包复验

[安装和接口检查记录](../dev/release-materials/provenance/xrt-ws-protocol-installed-20261228.json) · [客户端范例](../lib/bindings/xws-client/examples/check_subprotocol.xl) · [服务端范例](../lib/bindings/xws-server/examples/check_subprotocol.xl)

Windows x64 在隔离目录安装 XWS-Client 与 XWS-Server，核对了两包的源码、范例、原生文件及所依赖的静态和动态文件。每包 7 个契约测试和 8 个范例分别通过自动、静态和动态三种选择，JIT 和独立程序的输出与源码模式一致。另各用 2 次 JIT、1 次动态独立程序验证错误 ABI 和缺失符号会被拒绝。合计 94 次 JIT、92 次独立程序。客户端还复验了获取结果与同步连接时的对端失败。

898 个范例对应的接口目录共有 16,299 条声明，新增客户端握手、服务端握手视图和升级连接视图的 `matchesProtocol`。25 包静态检查覆盖了 3,352 个函数、5,375 个字段以及 3,073 个常量。实际调用覆盖率单独核算。

## 2026-12-28 上游输入与实际宿主核对

[25 包和三份核心头文件的检查记录](../dev/release-materials/provenance/xrt-inputs-72e8f7e8-20261228.json) · [宿主 OID 诊断补丁记录](../lib/xrt/backports/der_oid_diagnostics.json)

本地 XRT `72e8f7e8` 与扩展基线 `ea48ba0e` 的 25 个产品、50 个实现和声明头文件一致。保留基线，避免将新的核心库误记为已经运行过的版本。

Windows x64 试用包实际使用 `8bcad033` 加 OID 诊断修复。已分别核对补丁、原始核心与应用补丁后的 SDK 哈希。三份公开声明头文件都通过 GCC 15.2 的语法检查。该目标下，宿主与扩展基线预处理后的声明头文件逐字节一致。与 `72e8f7e8` 的差异只有等待时限的内联 NaN 检查。新的并发实现没有随本次核对安装。

## 2026-12-28 XHTTP 定位非法查询参数

[出错后修正再追加](../lib/bindings/xhttp/examples/append_query_safely.xl) · [参数契约](../lib/bindings/xhttp/test/query_params_contract.xl) · [分配失败回滚](../lib/bindings/xhttp/test/url_allocation_failures.xl) · [Windows 运行和性能记录](../dev/release-materials/provenance/xrt-query-append-20261228.json)

XHTTP 第 100 个独立范例展示了追加查询参数失败时如何找到出错字节。`tryParseAppend` 返回状态和偏移，失败会撤销本次追加。测试覆盖多字节文本、内嵌零字节、非法名称、截断转义、宽松模式和字段超限。内存不足及原有调用的错误仍按异常处理。

Windows x64 源码、自动、静态和动态四种模式各跑 4 个测试与 4 个范例，共 32 次 JIT 和 32 次独立程序。第一次工具自测时隔离目录只放了 XHTTP，缺少其他包的基准程序。补齐同一快照中的依赖后 61 项测试通过，XHTTP 静态追踪覆盖 719 个原生声明。

用 `check_xhttp_query_bench.py --workload append` 测试非法转义和空串追加。静态和动态共 28 对进程，所有首次调用和每组 128 次热调用的分配、重分配计数均与 C 一致。每次原生追加本身需要 3 次分配。这里单独记录这两种输入的结果。

## 2026-12-28 升级时保留手写章节说明

[升级工具](../tools/stage_xrt_upgrade.py) · [回归测试](../tools/test_stage_xrt_upgrade.py) · [两个隔离目录的复验记录](../dev/release-materials/provenance/xrt-lesson-index-preservation-20261228.json)

从 224 包环境再次升级时，发现原来的合并流程会用简短的练习目录覆盖 XACME、XHTTP 和 XMAIL 的手写说明。XACME 的说明还包含 PKCS、TOTP 等其他课程。新流程保留这些章节的 `README.md`，将 XRT 课程列表写入同目录的 `XRT.md`。新章节继续使用 `README.md`。生成的目录带有标记，可重复更新。如果两个文件都是手写内容，升级工具会报告冲突并保留输入。

Windows 上的 36 项测试通过。使用 898 版候选包做了两次隔离升级。两次均核对 16 个章节的双向链接、48 份短课源码、3 份手写说明的原始字节和 196 个无关包的摘要。

- 从 218 包的旧 SDK 升级，得到 224 个包，课程从 1,805 节增加到 1,807 节。仅更新迁移课程的记录，原有顺序保留。
- 从已迁移的 224 包副本升级，使用仓库 2,850 节课程目录。全部记录和顺序保持一致，只有 XWS-Client 和 XWS-Server 的包内容发生变化。

上述检查针对目录合并。原树已有的 `xge_shape_ex` 与 `_xge_native` 依赖版本差异仍在，未改动默认安装目录。

## 2026-12-28 Linux 的 WebSocket 握手和移交

[Linux 对照记录](../dev/release-materials/provenance/xrt-linux-ws-handshake-20261228.json) · [Windows 安装验证](#2026-12-28-websocket-子协议的安装包复验)

Linux x64 虚拟机使用配套的编译器和运行库，在源码模式运行 5 个范例和 5 个契约测试。10 个程序均通过 JIT，每个独立程序运行 3 次。核对了原始源码、映像、构建输入和输出摘要，输出与 Windows 静态 JIT、动态独立程序一致。两个判断协议的范例均在生成的 C 中使用直接同步回调入口。

两端各交替运行 3 对进程，分别测试直接判断和复制字符串后比较。直接判断时，手写 C 与 xlang 的每组 128 次热调用均无 XRT 分配和重分配。服务端有一对首次调用的分配次数不同，C 为 1 次，xlang 为 0 次。

复制协议名时，xlang 客户端的三组热调用各分配 256 次，服务端分别为 256、257、257 次，手写 C 均为零。记录覆盖整个进程，额外的单次波动没有单独归因。虚拟机数据用于检查行为与计数，不用于估算原生机器吞吐量。

## 2026-12-28 Windows 898 试用包

[归档与抽测记录](../dev/release-materials/provenance/xrt-trial898-sync-20261228.json) · [安装包复验](#2026-12-28-websocket-子协议的安装包复验)

Windows x64 配套工具链通过 910 个文件的检查，包含 898 个独立范例和 12 个辅助文件。离线手册收录 16,299 条语言声明，其中 109 个范例提供多文件下载。归档中 24 个包同时提供静态和动态原生文件，XACME 使用常驻组件。

在含空格和中文的目录解压后，38 次 JIT 抽测覆盖 37 个不同的范例，房间路由范例运行了两次。与 896 版比较，另对新增或有实质改动的 5 个 WebSocket 范例从手册提取源码，逐一验证构建输入、JIT 和独立程序输出。完整 898 例执行另记。压缩包 SHA-256 为 `330fc03089da8d78fef0af0cd88cdca5907bb36415eff6e855776244f8c083a5`。

## 2026-12-28 Linux 复验 XHTTP 查询错误定位

[Linux 记录](../dev/release-materials/provenance/xrt-linux-query-append-20261228.json) · [Windows 记录与教学范例](#2026-12-28-xhttp-定位非法查询参数)

Linux x64 虚拟机在源码模式下运行第 100 个 XHTTP 范例、参数契约和内存分配失败测试。三个程序均通过 JIT，独立程序各运行三次。核对源码、编译器、构建输入、独立程序摘要和输出。两份测试文件按 Git 中的 LF 换行核对。三个程序的结果与 Windows 静态 JIT、动态独立程序一致。

非法转义和空串各交替运行三对进程。手写 C 和 xlang 的首次调用均分配 3 次，128 次热调用合计分配 384 次，均无重分配。两端都检查了异常回滚和宽松模式。

## 2026-12-28 用 898 版复验重复升级

[逐课输出摘要](../dev/release-materials/provenance/xrt-upgrade898-sync-20261228.json) · [目录保护](#2026-12-28-升级时保留手写章节说明) · [首次迁移的比较基线](#2026-12-28-用-48-节短课复验旧包迁移)

在已有 224 个包和 2,850 节课程的隔离副本里复验。运行范围为 48 节 XRT 短课和 9 节依赖课。57 节全部通过，没有跳过。逐项核对源码、构建输入、独立程序、JIT 和独立程序的输出。与之前 896 版的迁移结果相比，57 节课选用的包、归档和输出均一致。

25 包联合导入通过，核对了 69 个运行时符号。24 个归档中仅 XWS-Client 和 XWS-Server 两个发生变化。另有 4 对 MQTT 和 Redis 程序、6 个 HTTP 应用和 4 个 HTTP C 程序通过。每个 HTTP C 独立程序重复运行 5 次。旧目录自带的 XGE 依赖差异仍保留，默认运行目录未变。

## 2026-12-28 Windows 898 版联合导入和模块卸载

[安装清单与核对结果](../dev/release-materials/provenance/xrt-stage898-sync-20261228.json) · [配套试用包](#windows-898-试用版)

每个扩展包各构建一个静态链接和一个动态链接的消费者模块。50 个模块均连续运行两次并验证结果一致，确认消费者和选定原生依赖已物理卸载。另在一个程序中同时导入 25 包，验证 JIT、独立程序、24 份静态归档和配套的同步回调入口。

按安装清单重跑了全部 38 个 WebSocket 独立范例。XWS 14 个，XWS-Group、XWS-Client 和 XWS-Server 各 8 个。逐项核对 JIT、独立程序和预期文本。

## 2026-12-28 Windows 898 版的 190 组性能对照

[交互性能报告](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/kit674/suite5-898.html) · [核对摘要](../dev/release-materials/provenance/xrt-bench-898-sync-20261228.json) · [逐对差异](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/kit674/suite5-replay.json)

Windows x64 覆盖 25 包，编译 53 个程序，共 190 组场景。每组交替运行 7 对手写 C 和 xlang 进程，分别记录首次调用和随后 128 次热调用。已重放全部 2,660 份原始记录并独立复算计数和耗时，核对了桌面与窄屏报告、筛选、排序和每对明细。

| XRT 分配与重分配次数 | 一致组数 |
| --- | ---: |
| 首次调用每对均一致 | 131 |
| 热循环中位数一致 | 137 |
| 热循环每对均一致 | 137 |
| 两个阶段每对均一致 | 130 |

第 5 版清单比上一版增加 14 组，10 组的热调用计数与 C 一致。搜索 `protocol` 可对照直接判断协商名称和先取字符串的成本。静态和动态两种方式下，客户端和服务端直接判断均为零次热分配。取出字符串再比较每次增加两次分配。另有 7 组服务端场景仅在首次调用出现配对差异。

仍有 53 组热调用分配中位数高于 C。包含网络收发的分派场景存在波动。分配一致也不保证耗时、扫描次数和同步成本一致。

首次测量缺少共用的 `paired_sample.xl`，补齐后在新目录重新测量。首次复算脚本与 Python 标准库同名，修正后复用同一批原始记录。

## 2026-12-29 Windows 895 版第二次完整执行

[分包结果和构建输入](../dev/release-materials/provenance/xrt-runs895-view-20261229.json) · [对应试用包](../dev/release-materials/provenance/xrt-trial895-view-20261228.json)

在第二套 Windows 895 版试用环境中，逐一执行 25 包的 895 个范例。每个程序都重新完成 JIT、构建和独立运行。895 个独立映像的摘要互不相同，输出与预期和 895 首版逐项相符。核对了手册、压缩包和构建记录中的 1,678 个包内输入及 3 个系统库。这里只记录这套历史版本，后续同步回调版另行验收。

## 2026-12-29 XHTTP 直接比较快照字段

[读取快照](../lib/bindings/xhttp/examples/read_query_snapshot.xl) · [边界测试](../lib/bindings/xhttp/test/query_snapshot_contract.xl) · [Windows 实测记录](../dev/release-materials/provenance/xrt-query-snapshot-match-20261229.json)

`QueryParamsSnapshot.matchesAt` 可以在已有快照上按绝对位置比较文本或字节。区分裸键与空值，保留重复字段和零字节。比较不改变游标，即使索引无效、文本解码失败或已读到末尾。原查询清空、替换快照、关闭共享引用的行为也有测试。本次直接扩充原有范例，输出不变。新接口需配套此处的 XHTTP 源码，早先组装的试用包仍使用原版。

Windows 上 4 个范例、4 个测试分别以源码、自动、静态和动态方式验证，共 32 次 JIT 和 32 次独立运行。工具初测发现隔离副本缺少其他包的基准程序，专项场景也尚未加入总清单。补齐后 72 项测试和 719 个原生声明的追踪检查通过。

XHTTP 查询专项共 21 组，每组分别测试静态、动态链接。新增的 `reader_match` 和 `reader_match_bytes` 都在创建快照之后才开始计量。共 28 对进程，首次调用和随后 128 次循环均为零次 XRT 分配和重分配，与手写 C 一致。该结果不包含创建快照和取出字符串的成本。每轮比较四个字段，热调用耗时中位数在本机约为 xlang 2.35 至 2.40 微秒、C 0.27 微秒。两边的调用边界与文本检查有差异，仍有明显耗时差距。

总清单第 6 版现有 194 组。用新工具重放了第 4 版的 176 组和第 5 版的 190 组历史数据，逐对分配差异与原报告一致。页首的性能表继续按已完成整套测量的版本统计。

## 2026-12-29 Windows 899 试用包

[归档与抽测记录](../dev/release-materials/provenance/xrt-trial899-sync-20261229.json) · [查询参数范例](#2026-12-28-xhttp-定位非法查询参数)

Windows x64 的 25 个包共有 899 个独立范例和 12 个辅助文件，911 个文件全部通过检查。核对了打包前后的文件、运行库及其输入摘要。首次组包发现 XMQTT 测试文件与锁定版本不符，校正后完成核对。24 个包提供原生静态和动态文件，XACME 由常驻组件提供。手册收录 16,303 条语言声明，109 个范例支持多文件下载，另附 48 节短课。

在含空格和中文字符的目录解压，抽测 38 个不同范例的 JIT 运行。从手册提取新增的 `append_query_safely.xl`，核对 JIT 和独立程序、源码及构建输入。整套运行单独统计。压缩包 SHA-256 为 `0e4f70e063361632e024579683a3abdc27e5cfb04fcc86d1edf35b431ccb9b4d`。

## 2026-12-29 Windows 899 版联合导入和模块卸载

[检查记录](../dev/release-materials/provenance/xrt-stage899-sync-20261229.json) · [对应试用包](#windows-899-试用版)

单个消费者同时导入 25 个扩展包，验证 JIT、独立程序、24 个静态归档与同步回调入口。25 个静态链接和 25 个动态链接的消费者模块分别连续执行两次，输出一致，并验证消费者与选定依赖已经物理卸载。

安装树里包含 100 个 XHTTP 范例和 38 个 WebSocket 范例。此处的测试对象是 25 包的联合导入与模块消费者。逐个范例的运行结果另记。

## 2026-12-29 Windows 899 版的 190 组性能对照

[交互性能报告](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/release683/suite5-899.html) · [核对摘要](../dev/release-materials/provenance/xrt-bench-899-sync-20261229.json) · [逐对差异](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/release683/suite5-replay.json)

第 5 版清单，25 包、53 个程序、190 组场景。全部 2,660 份原始记录重放并独立复算。静态和动态各计一组，每组交替运行 7 对 C 与 xlang 进程，首次调用和随后 128 次热调用分别统计。

| XRT 分配与重分配次数 | 一致组数 |
| --- | ---: |
| 首次调用每对均一致 | 129 |
| 热循环中位数一致 | 137 |
| 热循环每对均一致 | 137 |
| 两个阶段每对均一致 | 129 |

与 898 版的上次测量相比，仍有 53 组热循环分配中位数高于 C，4 组回环分派的计数有波动。首次和热调用均一致的场景少一组。新增差异来自 `xws-server/static/inspect`，首次调用的 7 对中 5 对相差 1 次，有时 C 多，有时 xlang 多。该驱动在对端读取 101 响应之前就开始计量。此处保留原有计量区间的全部结果。

此版不含组包后增加的快照字段比较。分配一致不保证执行耗时一致。

## 2026-12-29 XWS-Server 在客户端读完握手后测量

[测试程序](../lib/bindings/xws-server/bench/preview_workload.xl) · [逐组复测](../dev/release-materials/provenance/xrt-ws-measure-after-response-20261229.json) · [原始 899 版报告](#2026-12-29-windows-899-版的-190-组性能对照)

旧程序在服务端取得升级结果后立即读取全进程分配计数，此时客户端还未读取握手响应。新版让客户端先收完响应，确认 HTTP 101 和子协议，再计量第一次访问结果对象的操作。没有提前调用所测的方法。此改动仅涉及性能测试。

同一套 Windows 工具链和原生包，按新版、旧版、新版顺序分别测量。每轮覆盖静态和动态链接，5 个场景各交替运行 7 对手写 C 和 xlang 进程，共 420 个进程。首次运行前补齐了隔离目录缺少的 XHTTP-Server 依赖源码。

| 首次调用分配次数有差异的进程对 | 新版第一轮 | 旧版复跑 | 新版第二轮 |
| --- | ---: | ---: | ---: |
| 检查连接是否存在、借用视图、读取快照、比较协议，共 56 对 | 0 | 33 | 0 |
| 复制协议字符串，共 14 对 | 14 | 14 | 14 |

两轮新版中，四种直接检查的首次和随后 128 次调用都没有分配或重分配。复制协议字符串的路径每次仍多两次分配。结果支持握手阶段的并发工作会影响首次计数的判断，未定位到具体的后台分配点。未用这次复测覆盖原始结果。

## 2026-12-29 Linux 复验 XHTTP 快照比较

[Linux 运行和分配记录](../dev/release-materials/provenance/xrt-linux-query-snapshot-match-20261229.json) · [对应的 Windows 记录和接口](#2026-12-29-xhttp-直接比较快照字段)

Linux x64 虚拟机运行了读取快照范例、快照契约与分配失败测试。三个程序均通过 JIT，每个独立程序运行三次，输出与 Windows 两种原生链接模式一致。核对源码、工具链、构建输入与程序摘要。源码按 Git 中的 LF 换行比对，保留实测文件的原始摘要。

按文本和字节两种方式比较已有快照中的四个字段。各交替运行 7 对手写 C 和 xlang 进程，首次与随后的 128 次热调用均未产生 XRT 分配或重分配。测试不包括创建快照，虚拟机耗时不与 Windows 直接比较。

## 2026-12-29 Linux 复验 XWS-Server 握手计量

[Linux 逐对分配记录](../dev/release-materials/provenance/xrt-linux-ws-measure-after-response-20261229.json) · [Windows 三轮对照](#2026-12-29-xws-server-在客户端读完握手后测量)

在 Linux x64 虚拟机中使用源码包。核对与上一轮同版本的编译器、运行库、依赖包和 C 对照。先由客户端验证 101 响应及子协议，再开始计量。

5 个场景各交替运行 7 对 C 和 xlang 进程，共 70 个进程。判断连接存在、借用视图、读取快照、直接比较协议四组，首次调用和随后 128 次热调用的 XRT 分配与重分配计数均为零。取出协议字符串时，xlang 首次多 2 次分配，128 次热调用合计多 256 次，和 Windows 结果一致。

## 2026-12-29 对比首次调用和热循环的分配差异

[按阶段筛选的报告](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/phases693/preview1/xrt25-both.html) · [原始测量](#2026-12-29-windows-899-版的-190-组性能对照) · [核对记录](../dev/release-materials/provenance/xrt-bench-phase-filters-20261229.json)

原始测量数据保持不变。报告新增四个筛选按钮，按当前搜索和链接方式统计。在 Windows 899 版的 190 组场景中，129 组两阶段计数都一致，8 组仅首次有差异，0 组仅热循环有差异，53 组两阶段都有差异。点击“仅首次有差异”会自动显示首次调用，再点场景可展开具体进程对。切换到热循环可以继续查看同一批场景。

浏览器实测覆盖搜索、筛选、空结果、明细、排序、重置，以及桌面和 390 像素窄屏布局。初测使用了旧版工具依赖，构造样本也遗漏了完全匹配场景的空记录。修正测试输入后 31 项测试通过。原报告和渲染前后的测量数据均已保留。

## 2026-12-29 核对命令行试用包的完整文件清单

[核验记录与清单路径](../dev/release-materials/provenance/xrt-cli-inventory-20261229.json)

`tools/check_xrt_portable.py` 增加可选参数 `--inventory`。传入由打包过程单独保存的 JSON，键为包内相对路径，值为文件的 SHA-256。核对记录给出了清单本身的摘要，可先与交付时保存的摘要比对。原有的 `--runtime-sha256` 继续核对扩展库和范例。

加入清单后会逐文件核对编译器、运行库、头文件、许可说明和文档，检查缺失、重复、多余或内容不符的文件，并确认 Linux 包中所有者可以执行 `xl`。14 项单元测试通过。Linux 896 版 tar.gz 的 1,954 个文件和 Windows 899 版 ZIP 的 1,984 个文件全部吻合。Windows 还复核了手册里的 899 个独立范例、12 个配套文件与 109 个多文件下载包。程序运行结果另行记录。

## 2026-12-29 Linux 896 版组包和起步范例

[Linux 试用包](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/portable689/trial1/xlang-xrt25-linux-x64-896-sync.tar.gz) · [文件与执行记录](../dev/release-materials/provenance/xrt-trial896-linux-20261229.json) · [双平台文件核验](#2026-12-29-核对命令行试用包的完整文件清单)

归档 SHA-256 为 `94e8f1c6eb3c60fc09c55ec6d9359e4d2e5076d6354d8ceeff38ce330f4ad74a`。解压后有 25 个扩展包、896 个独立程序、12 个配套源码文件和 46 节短课。范例与辅助源码逐字节匹配 Windows 896 同步回调版。编译器与运行库对应[已验收的 Linux 同步回调版本](../dev/release-materials/provenance/xrt-sync-linux-20261228.json)，三个公开头文件与 Windows 一致。

XACME 使用常驻组件。其余 24 个扩展包各有一个动态库和一个静态库，24 个动态库与 27 个静态目标文件的 ELF 类型和 x86-64 架构已核对。解压目录包含中文和空格，运行前清除了额外包路径和动态库路径。在 Linux 虚拟机上，`find_provider`、`observe_connection` 和 `inspect_message` 的 JIT 和独立程序输出均与说明一致。核对了构建报告中的 168 个包内文件与 237 个系统输入，邮件及 HTTP 服务端使用归档内的静态库。

本次记录限定为组包和三条起步命令。尚未据此确认其余范例或正式安装。Linux 版可通过 `examples/README.md` 和 `examples/learn/README.md` 浏览范例。

## 2026-12-29 Windows 同步回调的公开源码构建验证

[完整构建与回归记录](../dev/release-materials/provenance/xrt-sync-public-20261229.json) · [Linux 验证](../dev/release-materials/provenance/xrt-sync-linux-20261228.json)

在独立目录禁用对象缓存，重新编译了 1,531 个翻译单元。测试驱动加载与同步回调试用包一致的 `xlc.dll` 和 `xl.dll`。去重后复核了 17,107 个输入和构建文件的哈希。前次尝试因 PowerShell 环境中无法使用 `Get-FileHash` 停止，保留原有日志。

30 个步骤均符合预期。20 项正常生成、编译或运行，覆盖 C 头文件 ABI、O0 和 O2、IR、运行库、TCC 模块及独立程序。10 项错误声明被拒绝。两份生成的 C 文件各有 12 处直接同步调用和 41 处原有回调调用。此项只验证同步回调及其两种调用路径。

## 2026-12-29 Windows 899 版的 138 个 HTTP 和 WebSocket 范例

[运行记录](../dev/release-materials/provenance/xrt-targets899-20261229.json) · [试用包版本](#2026-12-29-windows-899-试用包)

XHTTP 的 100 个程序、XWS 的 14 个程序及 XWS-Client、XWS-Group、XWS-Server 各 8 个程序均通过 JIT 和独立运行。逐项对照预期输出、编译输入与 138 个独立映像的摘要。400 个包内输入与试用包一致，另有 3 个 Windows 系统文件。此批使用首次发布的本地 899 试用包，尚不含快照的 `matchesAt`。其他扩展包另行验证。

## 2026-12-29 Windows 899b 试用包

[归档与抽测记录](../dev/release-materials/provenance/xrt-trial899b-sync-20261229.json) · [快照字段比较](#2026-12-29-xhttp-直接比较快照字段)

Windows x64 的 25 个包包含 899 个独立范例、12 个配套源码文件和 48 节短课。911 份源码全部通过检查。与 899 版逐项比对，只有 XHTTP 的 `read_query_snapshot.xl` 范例发生改动。手册收录 16,307 条语言声明，比前版增加四个 `matchesAt` 重载，支持 109 个多文件下载包。

使用独立清单核对 ZIP 中全部 1,984 个文件，在含中文和空格的目录解压后抽测 38 个 JIT 范例。另从手册提取快照范例，检查其编译输入、JIT 与独立程序输出。压缩包 SHA-256 为 `cb3360567c9595a2c959825c5ec6b328e1be17180947448ddffc652a62511b0a`。此包未覆盖现有安装。

## 2026-12-29 Windows 899b 版联合导入和模块卸载

[检查记录](../dev/release-materials/provenance/xrt-stage899b-sync-20261229.json) · [对应试用包](#windows-899b-试用版)

单个消费者同时导入 25 个扩展包，验证 JIT、独立程序、24 个静态归档与同步回调入口。25 个静态链接和 25 个动态链接的消费者模块分别连续执行两次，输出一致，并验证消费者与选定依赖已经物理卸载。

组包结果包含 100 个 XHTTP 范例和 38 个 WebSocket 范例。此处的测试对象是 25 包的联合导入与模块消费者。逐个范例的运行结果另记。

## 2026-12-29 Windows 899b 版的 194 组性能对照

[交互性能报告](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/query692/controls1/xrt25-899b.html) · [复算摘要](../dev/release-materials/provenance/xrt-bench-899b-sync-20261229.json) · [逐对差异](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/query692/suite6-replay.json)

第 6 版清单覆盖 25 个包、53 个独立程序和 194 组场景。每组交替运行 7 对 C 与 xlang 进程，先测一次调用，再测 128 轮。全部 2,716 份原始记录已重放并独立复算。两次渲染的交互页面包含相同的测量数据。

| 逐对核对 XRT 分配和重分配 | 组数 |
| --- | ---: |
| 两阶段均一致 | 141 |
| 仅首次有差异 | 0 |
| 仅热循环有差异 | 1 |
| 两阶段都有差异 | 52 |

XWS-Server 在对端读完握手响应后开始统计，上一版仅首次出现差异的 8 组检查现已全部一致。仅热循环有差异的是静态链接的回环分派。四组回环分派计数均有波动。XHTTP 新增的四组快照比较均为零次分配。53 组的热循环分配中位数仍高于 C。计数一致也不能证明运行时间相同。

## 2026-12-29 XHTTP-Client 临时客户端

[本机请求范例](../lib/bindings/xhttp-client/examples/scoped_request.xl) · [使用说明](../lib/bindings/xhttp-client/README.md) · [Windows 验收记录](../dev/release-materials/provenance/xrt-scoped-client-20261229.json)

`HttpClient.scoped(engine, visit)` 和 `HttpClient.scoped(engine, trust, visit)` 在同步回调里提供 `HttpScopedClient`。回调返回 `true` 后，已经提交的请求可以完成。范例在回调结束后才由本机服务端应答，保存的 Future 仍能取到状态码 204。回调返回 `false` 或抛出异常会中止未完成的请求。临时客户端无法手动关闭，旧引用在下次调用期间也不能继续使用。长期持有客户端和复用连接池仍可用 `open` 和 `openTls`。

Windows 的源码包和原生包三种链接选择均通过一个范例与两组测试，共 12 次 JIT 和 12 次独立执行。覆盖回调异常、拒绝、分配失败回滚与过期访问。首次生成目录时源码尚未准备好，重试后识别出类型别名及两个重载。

静态和动态各测四组，每组交替运行 7 对 C 和 xlang 进程，首次调用后热测 8 轮。普通客户端每次创建、读取状态、排空和关闭时，C 与临时客户端各有 99 次 XRT 分配，返回可保存对象时为 101 次。TLS 对应结果为 9、9、11 次。临时客户端的对照使用具名函数。范例为保存 Future 使用了闭包，其成本不在这组对照内。测试没有改动 XRT、编译器或运行库。

## 2026-12-29 临时客户端性能对照

[十组报告](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/clientreport699/paired1/client.html) · [逐对记录](../dev/release-materials/provenance/xrt-bench-scoped-client-20261229.json) · [临时客户端](#2026-12-29-xhttp-client-临时客户端)

第 7 版性能清单共 198 组，增加普通和 TLS 临时客户端的静态、动态链接对照。旧版报告仍按原清单读取。33 项单元测试通过。

本次单独复测 XHTTP-Client，共 10 组、140 个进程，每个进程先运行一次，再执行 16 轮。四组临时客户端和两组统计查询的首次及热循环分配计数均与 C 一致。其余四组返回可持有的客户端对象，每次仍多两次分配。重放与首次测量的原始计数、差异明细及汇总一致。全包表格继续使用已经核对的 899b 结果。

## 2026-12-29 Windows 899b 版的 108 个 HTTP 和 WebSocket 服务端范例

[执行证据](../dev/release-materials/provenance/xrt-targets899b-20261229.json) · [试用包版本](../dev/release-materials/provenance/xrt-trial899b-sync-20261229.json)

XHTTP 的 100 个程序与 XWS-Server 的 8 个程序均通过 JIT 和独立运行，覆盖查询快照的 `matchesAt`。108 个构建映像的摘要互不相同，275 个包内输入与试用包一致。另核对了 3 个 Windows 系统文件。其余 23 个包另行验证。

## 2026-12-29 Windows 两套 896 版完整执行

[两套执行记录和输入摘要](../dev/release-materials/provenance/xrt-runs896-both-20261229.json) · [初版](../dev/release-materials/provenance/xrt-trial896-20261228.json) · [同步回调版](../dev/release-materials/provenance/xrt-trial896-sync-20261228.json)

两套历史版本分别跑完 25 包的 896 个独立范例，每套均重新执行 896 次 JIT、构建并运行 896 个独立程序。每套的 896 个独立映像摘要互不相同。两个版本的所有输出逐项一致，也符合范例预期。每套均核验 1,679 个包内输入与 3 个系统库。这里验证的是程序行为与构建来源，分配次数另看性能对照。

## 2026-12-29 Linux 896 版解压后运行全部 25 个包的代表范例

[运行与链接记录](../dev/release-materials/provenance/xrt-trial896-linux-smoke-20261229.json) · [试用包与核验范围](#2026-12-29-linux-896-版组包和起步范例)

在 Linux x86-64 虚拟机中从归档解压到带中文和空格的目录，清除额外包路径与动态库路径，使用包内的 `./xl` 运行 28 个范例。每个包至少一个。所有 JIT 和独立程序的输出均符合预期，28 个独立映像的摘要互不相同。构建输入中的 785 个包内文件与清单逐项一致，另记录 237 个系统输入。两项 XACME 范例使用常驻组件，其余 26 项实际链接到归档内的 24 个静态库。

这次验证了从归档解压到执行的流程，未覆盖全部 896 个程序或动态库卸载。

## 2026-12-29 Windows 900 试用包

[归档与抽测记录](../dev/release-materials/provenance/xrt-trial900-sync-20261229.json) · [临时客户端的使用和有效期](#2026-12-29-xhttp-client-临时客户端)

Windows x64 试用包包含 25 个扩展包、900 个独立范例、12 个辅助源码文件和 48 节短课。912 份源码均通过编译检查。上一版的 911 个文件未变，新范例为 `scoped_request.xl`。手册收录 16,310 条语言声明，新增两个 `HttpClient.scoped` 重载与 `HttpScopedClient` 类型别名。109 个多文件范例可按组下载。

使用独立清单逐项核对 ZIP 的 1,985 个文件，在带中文和空格的目录解压后运行 39 个 JIT 范例。另从手册中提取新范例，核对构建输入以及 JIT 和独立程序的输出。压缩包 SHA-256 为 `e42412ea82e7b80828b4a55d78a833d7560e382ceff3e672fe88158fb8c8edb5`。正式运行目录保持原样。

## 2026-12-29 Windows 900 版联合导入和模块卸载

[检查记录](../dev/release-materials/provenance/xrt-stage900-sync-20261229.json) · [对应试用包](#windows-900-试用版)

单个消费者同时导入 25 个扩展包，验证 JIT、独立程序、24 个静态归档与同步回调入口。25 个静态链接和 25 个动态链接的消费者模块分别连续执行两次，输出一致，并验证消费者与选定依赖已经物理卸载。

组包结果包含 100 个 XHTTP 范例、20 个 XHTTP-Client 范例和 38 个 WebSocket 范例。此处的测试对象是 25 包的联合导入与模块消费者。逐个范例的运行结果另记。

## 2026-12-29 Windows 900 版的 198 组性能对照

[交互性能报告](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/release700/controls1/xrt25-900.html) · [复算摘要](../dev/release-materials/provenance/xrt-bench-900-sync-20261229.json) · [逐对差异](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/release700/suite7-replay.json)

第 7 版清单覆盖 25 个包、53 个独立程序和 198 组场景。每组交替运行 7 对 C 与 xlang 进程，先测一次调用，再测 128 轮。2,772 份原始记录均已重放并独立复算。复验了桌面和窄屏显示、阶段筛选、搜索和逐对详情。

| 逐对核对 XRT 分配和重分配 | 组数 |
| --- | ---: |
| 两阶段均一致 | 145 |
| 仅首次有差异 | 0 |
| 仅热循环有差异 | 1 |
| 两阶段都有差异 | 52 |

XHTTP-Client 新增四组临时客户端对照，静态与动态链接下的每一对计数均与 C 一致。普通和 TLS 配置的每次热调用分别分配 99 次和 9 次，保留客户端对象则为 101 次和 11 次。上一版已有的 53 组差异依然存在。52 组热循环分配中位数高于 C，XWS-Server 静态回环分派略低，动态回环分派仅在热循环中有差异。回环结果有波动，分配一致也不能证明耗时一致。

## 2026-12-29 Windows 900 版的 XHTTP-Client 范例

[运行记录和构建摘要](../dev/release-materials/provenance/xrt-targets900-client-20261229.json) · [试用包](#windows-900-试用版)

20 个 XHTTP-Client 范例均通过 JIT、构建和独立运行，输出与预期逐项相符。核验了 20 个独立映像和编译输入。192 个包内文件与 ZIP 中的文件一致，另核验 3 个 Windows 系统文件。此次执行包含临时客户端的回调和响应读取，其他包的范例另行验收。

## 2026-12-29 扩展目录导出时核对编译器的包含文件

[生成记录与改动检测](../dev/release-materials/provenance/xrt-catalog-includes-20261229.json) · [导出工具](../ide/tools/build_catalog_exporter.py) · [测试](../tools/test_build_catalog_exporter.py)

Linux 896 版独立导出目录时，词法分析器找不到 `src/preprocess/xl6_preprocess.inc`。原测试镜像只带了 74 个编译器包含文件，导出工具也没有记录 `.inc` 输入。新工具将 `src` 中的 `.inc` 和 `.h` 一起纳入构建检查。在独立目录复现导出时，应保留这些文件的原始相对路径。

Windows 900 版重新导出后，构建报告中有 1,587 个输入，包括 383 个 `.inc` 文件。目录整体摘要随生成工具和输入清单变化。逐字段对比确认 25 包的 16,310 条扩展声明、文档及公共 API 摘要均未改变。在副本中修改 `xl6_pp_expand.inc` 后，检查命令明确指出该文件已变，复原后通过。四项单元测试覆盖清单登记与构建期间的新增、删除和修改。Linux 已补齐输入待复验，原有发布目录和历史记录保持原样。

## 2026-12-29 Linux MQTT 事务中的具名回调和闭包

[线程回归记录](../dev/release-materials/provenance/xrt-mqtt-worker-linux-20261229.json) · [Windows 对照](#2026-12-28-同步回调生成结果与-mqtt-卸载复验) · [当前用例](../lib/bindings/xmqtt/test/server_session_hooks_contract.xl)

在 Linux x86-64 虚拟机中复用 Windows 的两份事务用例和两个 C 辅助文件，核对了 896 同步回调试用包的编译器、运行库和 MQTT 静动态库摘要。新增用例在同一次事务中先运行捕获变量的访问器，再把具名函数传入 `visitRecipients`，在网络工作线程内打开数据包并校验主题和载荷。生成 C 文件保留原来的 6 处普通入口，另有 1 处直接入口。

两份用例都通过自动和动态链接的 JIT，静态和动态独立程序分别运行 5 次。合计 4 次 JIT 和 20 次独立运行，均符合预期。此处未计入共享模块卸载。

## 2026-12-29 语言服务检查临时客户端、快照与子协议

[验证脚本](../tools/check_xrt_editor.py) · [语言服务交互摘要](../dev/release-materials/provenance/xrt-editor900-network-20261229.json)

Windows 900 版 IDE 预览通过 25 包的 69 组语言服务检查。每组先检查完整范例、悬停、跳转和补全，再删去成员名的后缀，用服务器提供的编辑恢复，最后重新检查并跳转。新增 10 组网络接口用例还单独运行了一遍。其中 TLS 客户端、无值字节键和升级连接检查使用范例副本补充调用。

临时客户端的普通和 TLS 签名分别选中第二、第三个参数。目录保留 `HttpScopedClient` 别名，签名提示将回调参数展开成 `client.HttpResolverClient`。查询追加的返回值为 `(c_int, c_size)`。握手与升级连接的子协议检查均返回布尔值。

快照比较的四个重载均核对了补全位置和定义行。签名提示按已输入完的前置参数筛选。编辑第二个参数时，`fields.matchesAt(2, b"flag")` 仍可能突出显示文本签名，补全明细和跳转则对应字节版本。输入第二个逗号后，已有的字节键会选中三参数字节签名。

## 2026-12-29 Windows 900 版 IDE 预览

[启动说明](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/desktop705/preview/README.md) · [临时客户端范例](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/desktop705/preview/lessons/xhttp-client/examples/scoped_request.xl) · [运行截图](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/desktop705/new1/xhttp-client-scoped_request/view.png) · [验收记录](../dev/release-materials/provenance/xrt-desktop900-sync-20261229.json)

本机 Windows x64 预览含 900 个独立范例、12 个辅助文件和 48 节短课。编辑 `lessons` 内的工作副本即可试验，仓库运行目录保持原样。逐项核对了 3,273 个文件，900 试用包的 1,985 个文件与预览中的对应文件完全一致。用新清单生成的目录与语言服务使用同一套库。

GUI 共运行 36 次，包含每包一个代表范例、9 次接口专项和两节短课。逐次核对了任务目标、构建和运行状态、进程退出码、至少 60 帧渲染与 1280 × 820 截图摘要。抽查临时客户端的截图，终端显示 `after scope 204`。隐藏窗口测试关闭自动诊断，进程优先级设为高于正常。

另做 18 次命令行检查，含修改输入后再次运行的对照。预览原有的 59 组语言服务检查与[扩展到 69 组的复测](#2026-12-29-语言服务检查临时客户端快照与子协议)使用相同的语言服务、编译器、扩展包和目录。

## 2026-12-29 Windows 900 版 XACME 调用复验

[查找 DNS 服务商](../lib/bindings/xacme/examples/find_provider.xl) · [回环测试](../lib/bindings/xacme/test/flow.xl) · [复核记录](../dev/release-materials/provenance/xrt-acme900-profile-20261229.json)

在 900 版 Windows 工具链上重新编译 8 个范例和 8 个测试，使用带计数的 XACME 常驻组件重链接。采集工具的 11 项测试通过，原始记录复验通过，核对了 235 个产物的摘要。逐程序比较上一次的 688 个计数，变化集中在 `test/registry.xl` 对服务商数量和标识的两项调用。

含内部调用共观察到 42/43 个上游入口。回环签发过程进入 `xrtAcmeClientIssueEx` 两次。上游的 `xrtAcmeClientIssue` 是转调入口，单列为未命中。此次验证使用本机模拟服务，未向公网 CA 申请证书。

## 2026-12-29 Windows 900 版 XHTTP-Client 链接与生命周期

[临时客户端](../lib/bindings/xhttp-client/examples/scoped_request.xl) · [过期引用测试](../lib/bindings/xhttp-client/test/scoped_expiry.xl) · [链接和运行记录](../dev/release-materials/provenance/xrt-client900-linkage-20261229.json)

在与 900 版试用包一致的隔离 SDK 上，23 个契约程序和 20 个范例分别通过自动、动态、静态三种模式的 JIT 和独立执行。再加上原生绑定负例的两次 JIT 和一次动态独立执行，共 131 次 JIT、130 次独立执行。负例确认了 ABI 和符号不匹配会被拒绝。

独立复核 130 份编译输入和映像。200 个 SDK 文件与试用包清单逐项相符，此外还有 28 个测试文件、1 份本机 TLS 教学材料及 3 个系统文件。自动和静态构建使用归档库。44 个动态程序各加载 XHTTP、XHTTP-Policy 和 XHTTP-Client，核验了 132 份 DLL 副本。独立程序均不依赖 xlang 引擎动态库。

## 2026-12-29 性能报告标明测量平台和运行库

[Windows 900 版交互报告](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/identity715/win1/xrt25-windows.html) · [生成工具](../tools/check_xrt_bench.py) · [验证记录](../dev/release-materials/provenance/xrt-bench-build-identity-20261229.json)

同一份负载清单可以使用不同版本的编译器和运行库。打开报告即可看到测量平台和运行库摘要前 12 位。展开后可比对命令行程序、编译器库、运行库、XRT 头文件及扩展包目录的 SHA-256。平台根据测量时记录的工具链文件识别。材料不齐或出现未知文件名时隐藏该栏，重新生成报告的机器不影响标签。

35 项工具测试通过。复用了原 Windows 900 版的 198 组测量，逐项核对了耗时、分配计数和逐对差异。桌面和窄屏均验证了展开与收起、筛选、重置和页面宽度，原始报告保留。

## 2026-12-29 Windows 900 版首次升级与再次升级

[升级工具](../tools/stage_xrt_upgrade.py) · [执行检查](../tools/check_xrt_upgrade.py) · [双路径复验](../dev/release-materials/provenance/xrt-upgrade900-sync-20261229.json)

在隔离目录运行了 36 项工具测试和两条升级路径。两次得到的 224 包目录完全一致，保留了 196 个无关包。与 898 版相比，只有 XHTTP 和 XHTTP-Client 的包及原生归档发生变化。

| 输入 | 输出 | 课程文件核对 |
| --- | --- | --- |
| 218 包、1,805 节 | 224 包、1,807 节 | 保留原有路径，更新 42 个文件，新增 19 个文件 |
| 224 包、2,850 节 | 224 包、2,850 节 | 3,103 个文件逐字节一致 |

两次均核对 69 个运行时符号、24 套原生 SDK，并通过 25 包联合导入、JIT 和独立执行。各运行 48 节 XRT 短课和 9 节依赖课程，其中 31 节使用了更新的归档。57 节的源文件和输出与 898 版一致。

每条路径还通过了 4 对 MQTT 与 Redis 程序、6 个 HTTP 应用及 4 个 HTTP C 接口测试。每个 C 接口程序重复运行 5 次。旧环境中 `xge_shape_ex` 依赖的 `_xge_native` ABI 版本差异仍在，默认安装目录保持原样。

## 2026-12-29 升级验收后复查运行文件

[验收工具](../tools/check_xrt_upgrade.py) · [输入变更测试](../tools/test_check_xrt_upgrade.py) · [复验结果](../dev/release-materials/provenance/xrt-recheck-upgrade-20261229.json)

此前，运行结束只比较扩展包目录。如果原目录和运行副本同时发生相同变动，或者课程在运行途中被改写，末尾的比较可能无法发现。升级验收现在还会复查原始升级报告、暂存目录、实际运行的扩展包与课程、两处工具链及公共头文件。编译器的临时工作目录不参与对比。

只有完整运行成功并通过复查才写入 `verified.json`，其中记录升级报告、运行树、工具链、课程与联合导入结果的摘要。仅检查宿主时仍只生成 `host.json`。41 项工具测试通过。在 2,850 节课程副本上重跑 57 节指定课程以及联合导入、配套程序和 HTTP 验收，结果与[两条升级路径的记录](#2026-12-29-windows-900-版首次升级与再次升级)相符。

## 2026-12-29 Linux 896 版的 176 组性能对照

[Linux 离线报告](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/identity715/linux2/xrt25-linux.html) · [Windows 同版本负载](#2026-12-28-windows-896-版的-176-组性能对照) · [核对记录](../dev/release-materials/provenance/xrt-bench-linux896-20261229.json)

Linux x86-64 在 QEMU 中完成 25 包、49 个独立映像、176 组场景。每组 7 对进程，每个进程先测首次调用，再测 128 次热循环。首轮有 4 个包因缺少共享测试文件 `paired_sample.xl` 未能编译，补入文件后对同一份套件重跑这 18 组。合并前分别核对了原始输入、映像和 2,464 条样本。

- 首次调用有 123 组的每对 XRT 分配及重分配计数与手写 C 相同，热循环有 123 组相同，两阶段均相同的有 123 组。仅比较热循环中位数则有 123 组相同。
- 对照 Windows 同版清单，123 组在两个平台均逐对相同，53 组在两个平台均有差异。两端的测试源码已逐一核对，XACME 的两份文件只有换行差别。

这批使用具名同步回调优化前的工具链。810 个扩展包输入与 Linux 896 试用包一致，但编译器库和运行库不同。虚拟机计时不能代表原生硬件的性能，分配次数相同也不足以证明零开销。

## 2026-12-29 查询快照的字节串重载提示

[查询范例](../lib/bindings/xhttp/examples/read_query_snapshot.xl) · [重载用例](../ide/tools/check_lsp_signature_overloads.py) · [配套 IDE 验收](../dev/release-materials/provenance/xrt-lsp-literal-overloads-20261229.json)

原版语言服务在编辑当前参数时会跳过整个表达式。这让 `fields.matchesAt(2, b"flag")` 的签名提示选中了文本重载，而补全和跳转指向字节串重载。现在，若前置参数的匹配程度、参数个数和当前槽位相同，服务会用已有词法索引中的完整字符串或字节串区分重载。未闭合调用、具名参数和复合表达式继续使用原有规则。

Windows 配套重建了语言服务和图形 IDE。旧版可复现问题，新版通过 64 个重载场景和 25 包共 69 组语言服务交互。10 组网络调用另行重测，只有上述提示改变，补全和定义行保持一致。GUI 验证包含 C 和 xlang 的点击聚焦、输入、删除、撤销、中文输入法、参数提示及窗口渲染。原安装目录保持不变。

## 2026-12-29 Windows 900 版 IDE 重载提示复测

[新版预览](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/lsp712/pair2/preview/README.md) · [查询快照运行截图](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/lsp712/tasks2/xhttp/read_query_snapshot/view.png) · [运行记录](../dev/release-materials/provenance/xrt-desktop900-overloads-20261229.json)

在[配套重建](#2026-12-29-查询快照的字节串重载提示)后复核了全部 3,273 个文件。CLI 工具链、XGE、25 个扩展包、范例和课程与[上一份预览](#2026-12-29-windows-900-版-ide-预览)相同。两份预览均保留，旧的工作副本不受影响。

每包运行一个代表范例，另跑查询快照、追加查询、临时客户端和客户端与服务端的子协议检查。30 次 IDE 构建运行均通过，逐项核对任务文件、退出状态、渲染帧数和截图摘要。查询快照范例的终端依次显示 `weather`、`flag true` 和 `data 0 255`。

## 2026-12-29 性能报告中的相关用法

[Windows 900 版](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/compare717/win2/xrt25-windows.html) · [Linux 896 版](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/compare717/linux2/xrt25-linux.html) · [核对记录](../dev/release-materials/provenance/xrt-bench-related-20261229.json)

点击场景名可查看相关接口的适用条件和实测数值。例如，展开 `xhttp / snapshot`，可以对照每轮创建快照与使用 `replaceFrom` 刷新现有快照的成本。刷新会覆盖上一轮内容。需要同时保存多份快照时，两种写法的用途不同。

报告只关联同一份测量中、同一包和链接方式下的记录。切换首次调用或热循环时，两行同时切换。Windows 有 51 组可展开对照，Linux 有 41 组。Linux 使用具名同步回调优化前的工具链。两份报告均保持原来的数据和构建摘要。

38 项工具测试通过。浏览器分别核对 198 和 176 行的两阶段明细，另在 320、375、412 和 600 像素宽度下检查了布局。历史报告和只含部分场景的结果会略过缺少对照项的用法。

## 2026-12-29 Linux 896 版的 25 包接口和联合导入

[阶段记录](../dev/release-materials/provenance/xrt-abi896-linux-20261229.json) · [同源性能测量](#2026-12-29-linux-896-版的-176-组性能对照)

Linux x86-64 使用优化具名回调前的 896 工具链。核验了虚拟机的 11,594 个输入文件，按原始日志重算了宿主、联合导入及 ABI 三项结果的摘要。宿主核对 69 个运行时符号。联合导入程序在 JIT 与独立执行下都通过，独立程序使用的 24 份归档已逐一与套件比对。

逐包对照同一版 Windows 结果。3,352 个函数、5,375 个字段以及回调和类型的检查项一致，25 份常量程序的源码及输出相同。两端分别在 JIT 和独立程序中断言 3,073 个常量。另按文件核验了 Linux 的 24 个动态库及静态库。此处检验声明和编译结果，不能推断所有函数都被执行。

随后检查原生调用路径时，工具在 XCRON 的 `native/calendar.c` 报告 GCC 初始调用图为空，批处理最终以 1 退出。此处只采纳此前三项独立发送和核验的结果，保留失败现场，路径追踪另行复验。

## 2026-12-29 Linux 临时 HTTP 客户端与普通客户端的开销

[临时客户端范例](../lib/bindings/xhttp-client/examples/scoped_request.xl) · [双平台对照](../dev/release-materials/provenance/xrt-scoped-client-linux-20261229.json) · [Windows 完整链接检查](#2026-12-29-windows-900-版-xhttp-client-链接与生命周期)

在 Linux x86-64 虚拟机中，用支持具名同步回调优化的 896 试用版工具链和依赖重新构建临时客户端候选。核对了与 Windows 共用的 8 个输入文件。临时客户端、解析器借用和两个回环请求在自动、静态和动态链接下均通过 JIT 和独立程序检查，共 12 次 JIT、12 次独立执行。临时请求在回调结束后收到 `after scope 204`。

比较普通和 TLS 客户端的 `open` 与 `scoped`，静态和动态链接共 8 组。每组 7 对独立进程，共 112 个进程。首轮和接下来的 8 次循环逐对检查。两种 `scoped` 的 XRT 分配及重分配次数与手写 C 完全一致，需单独持有的客户端每次多 2 次分配。结果与 Windows 的分配差值相同。

该候选早于过期引用负例 `scoped_expiry`。此处不计入该负例，也不据此推断完整客户端的耗时或正式安装状态。

## 2026-12-29 Linux 899 版组包和起步范例

[试用包](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/portable690/trial1/xlang-xrt25-linux-x64-899-sync.tar.gz) · [归档与运行记录](../dev/release-materials/provenance/xrt-trial899-linux-20261229.json) · [Windows 899 版](#windows-899-试用版)

Linux x86-64 命令行包 SHA-256 为 `d2eb06aeb47f6036cc0884fcbd0676acfd2ee2ea0ea11161861cb3be75cf64d2`。逐一核对 1,960 个文件。25 个包中含 899 个独立范例和 12 个辅助源码，与 Windows 899 版相同。XACME 使用常驻组件，其余 24 个包的共享库和 27 个归档目标文件通过 ELF 类型及架构核对。

在带中文和空格的目录中解压后，依次复核邮件解析、内置 DNS 服务商查询与本机连接槽状态。三条起步命令的 JIT 和独立程序输出符合说明，核对了 168 个包内输入和 237 个系统输入。此记录只覆盖这三条起步命令和归档内容，全量执行另计。

## 2026-12-29 双平台命令行包的源码一致性

[归档检查器](../tools/check_xrt_portable.py) · [测试](../tools/test_check_xrt_portable.py) · [六个归档的核对记录](../dev/release-materials/provenance/xrt-cli-source-parity-20261229.json)

在现有 `--inventory` 检查上增加 `--peer-inventory`，传入另一平台同版的文件清单。它按相对路径和 SHA-256 对照所有 xlang 源码，以及 `xrt.h`、`xl_foreign_net.h`、`xl_foreign_error.h` 三份公共头文件。本地归档仍按本地清单逐个验收。若要确认对端归档的实际内容，交换平台再检查一次。

两个方向均已验证。896、899 和 900 版分别有 1,175、1,180 和 1,181 份相同的 xlang 源码。900 版包括 207 份绑定、912 份包内范例及辅助源码、62 份课程和其他示例源码。17 项工具测试通过，另有 4 次刻意混用版本的实包检查均指出了文件集差异。原生库、系统依赖和平台专用辅助头文件按各自清单核对。

## 2026-12-29 Linux MQTT 同步回调与共享模块卸载

[测试源码](../lib/bindings/xmqtt/test/server_session_hooks_contract.xl) · [线程与程序复验](#2026-12-29-linux-mqtt-事务中的具名回调和闭包) · [卸载记录](../dev/release-materials/provenance/xrt-mqtt-worker-unload-linux-20261229.json)

将同一个事务测试改为导出函数，沿用已核对的 MQTT 库、编译器和运行库。静态或动态链接 MQTT 各生成一个共享消费者。每个消费者由 10 个独立宿主进程分别装入并运行一次，覆盖网络工作线程中的具名同步访问器及捕获变量的回调。

20 次均通过模块退役和物理卸载检查。宿主在装入前、装入后和关闭后用 `RTLD_NOLOAD` 查询。动态模式运行时可见 MQTT 原生库，关闭后消费者和原生库都不再驻留。这里没有计入同一进程内反复装载的情况。

## 2026-12-29 Linux 900 版组包和四项专项

[组包目录验证](../dev/release-materials/provenance/xrt-trial900-linux-20261229.json) · [源码清单核对](#2026-12-29-双平台命令行包的源码一致性) · [临时客户端](../lib/bindings/xhttp-client/examples/scoped_request.xl)

Linux x86-64 的归档 SHA-256 为 `014b0dd2f2a545f6da7c0603a332310067e5ad8da41e8d4620c3f74faf130dfd`。共 1,961 个文件，含 25 个扩展包、900 个独立范例、12 个辅助文件和 48 节短课。组包目录核对了 69 个运行时符号和两个同步回调入口。提取前四项专项所在的原始日志，重算套件哈希并核对 11,990 个输入文件。

组包目录里的临时请求、查询快照、过期引用、临时客户端清理与失败回滚均通过检查、JIT 和独立执行，输出与 Windows 对应程序一致。新加入的过期引用测试打印 `expired loan rejected`。所用的静态归档都与最终压缩包内的文件一致。

两端有 1,852 个同路径文件逐字节一致。复核了全部 49 份包清单的公共字段，另查了 6 个包在 Windows 上的预加载头文件。XWORK 和 XREDIS 的宿主符号计数分别为 Windows 184、105，Linux 183、107。静动态库中观察到的名称差异相同，Windows 的 XWORK 多 `xrtUtf16Encode`，Linux 的 XREDIS 多 `xrtNetEngineBackendInfo` 和 `xrtNetStreamSendRefs`。这里只对照嵌入的名称，不计为运行命中。

## 2026-12-29 Windows 899 版完整执行

[运行及文件核对](../dev/release-materials/provenance/xrt-runs899-sync-20261229.json) · [查询串错误定位](../lib/bindings/xhttp/examples/append_query_safely.xl) · [客户端子协议](../lib/bindings/xws-client/examples/check_subprotocol.xl) · [服务端子协议](../lib/bindings/xws-server/examples/check_subprotocol.xl)

Windows 899 版的 25 个包共 899 个程序，每个程序都重新运行 JIT、构建独立程序并执行。两种输出均符合预期，899 个独立程序的哈希各不相同。复算构建清单、1,682 个套件输入与 3 个系统文件的哈希，另核对压缩包里的 911 个范例及辅助文件。

同一工具链下，同步回调版 896 个已有程序的输出均保持一致，其中三个 WebSocket 范例的源码有更新。新增的查询串示例在偏移 11 拒绝错误转义，保留了 `page=1`。另外两个范例分别确认客户端选择了 `demo.v2`、服务端选择了 `chat.v2`。本记录仅对应 899 版。

## 2026-12-29 用离线手册构建独立程序

[新版离线手册](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/manual730/guide1/xrt25-900.html) · [运行记录](../dev/release-materials/provenance/xrt-manual-build-900-20261229.json) · [原版手册](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/release700/xrt25-900.html)

在手册中搜索 `scoped_request.xl`，选好运行平台，再选择“编译并运行”。复制命令到对应试用包的根目录执行。Windows 使用 PowerShell，Linux 使用 shell。编译成功后程序输出 `after scope 204`。程序名包含包名和范例名，再次构建会覆盖同名文件。手册保留所选平台和运行方式，切换范例时会更新命令。

新版手册单独提供，两个试用压缩包保持原样。手册的 16,310 条声明来自 Windows 900 版，900 个范例和 12 个辅助文件均与 Linux 900 版清单一致。浏览器检查了全部 3,600 条命令、900 个不同的输出名称及跨平台切换、复制和辅助文件显示。

Windows 在含中文和空格的目录中运行了 6 个范例，直接运行和独立构建执行均符合预期。故意让邮件范例构建失败，确认未执行上一次成功构建的程序。Linux 命令在这次检查中只核对语法。

## 2026-12-29 Linux 899 版类型检查与分批核对

[双平台检查记录](../dev/release-materials/provenance/xrt-parity-linux-stages-20261229.json) · [40 个程序和联合导入](#2026-12-29-linux-899-版在组包目录运行-40-个范例) · [核对工具](../tools/check_xrt_example_parity.py) · [Windows 899 执行](#2026-12-29-windows-899-版完整执行)

在 Linux x86-64 上执行 `xl check`，899 个独立范例和 12 个辅助文件均通过。25 包联合导入单独计一次。检查报告里的文件名、角色、源码哈希、分包数量以及联合导入结果均与 Windows 899 版一致。另从 Linux 日志中取出组包原件，对照试用包清单核验 1,946 个运行文件。

两个平台分别执行范例时，可使用原有的逐例运行报告。若 Linux 运行任务和类型检查任务分别从同一份组包产物启动，在原命令中增加 `--linux-distribution kit/report.json --linux-inputs inputs`，并按批次重复提供 `--linux-run`。核对工具会检查组包、包目录、编译器、运行库、源码索引和分批运行报告。每批须覆盖所选包的全部程序，包之间不得重复。

33 项测试通过。核对工具复查了 Windows 899 个程序，拒绝了混入的 900 版源码清单，也拒绝了两份从进行中的任务截取的不完整报告。这里不计 Linux 全量 JIT 和独立程序运行。

## 2026-12-29 Windows 900 版动态范例调用与嵌套目录

[按包统计](../dev/release-materials/provenance/xrt-example-calls-900-20261229.json) · [采集](../tools/check_xrt_calls.py) · [复核](../tools/check_xrt_evidence.py) · [XTP 嵌套范例](../lib/bindings/xtp/examples/interop/ws_write.xl) · [常驻 XACME 单独计量](#2026-12-29-windows-900-版-xacme-调用复验)

动态库计数版运行了 24 个包的 891 个范例，逐一检查源码和输出。按 3,352 个上游函数统计，本包范例命中 2,564 个，仅其他包范例命中 112 个，631 个计数为零，另 45 个无独立计数器。结果包含库内调用，仅代表这批范例。契约测试、其他负载和常驻 XACME 不在这批计数中。

相对 895 版，新增 5 个程序，另有 4 个程序更新。逐一单独运行这 9 个程序，确认 `xrtQueryParamsParseAppend` 新增的 3 次调用分别来自追加查询串 2 次、刷新快照 1 次。

采集时现在保留相对目录，如 `xtp/interop/ws_write`。旧版仅按文件名记录，复查时只接受能唯一对应源码的旧记录。41 项测试通过。用新路径重跑 XTP 范例，源码和输出摘要与旧记录一致。再用新工具复查原始 891 个范例的计数文件，合并结果逐字节一致。

## 2026-12-29 XCRON 复用调度器与任务回调

[可执行对照](../lib/bindings/xcron/bench/schedule_workload.xl) · [手写 C](../lib/bindings/xcron/bench/schedule_reference.c) · [性能报告](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/cron735/paired2/xcron.html) · [分配及复验记录](../dev/release-materials/provenance/xrt-xcron-reuse-900-20261229.json)

需要反复改排任务时，可以先打开一个调度器，在循环外把回调保存为 `xcron.SchedulerCallback`，每轮调用 `add` 和 `remove`，最后在 `finally` 中关闭调度器。回调可以在注册结束后执行，编译器在三处注册点都生成了保活代码。这里没有使用仅适用于同步访问的直调入口。

Windows 900 版静态、动态两种链接下，JIT 和独立程序的单次分配结果如下。每组独立程序交替运行 7 对进程。首次调用及随后 128 次循环的每一对计数都符合下表，各计量区间的存活对象数和字节数没有净增长。任务在轮询前移除，未计入等待、触发和回调执行。

| 操作 | 手写 C | xlang | 每轮差值 |
| --- | ---: | ---: | ---: |
| 每次打开调度器，注册、移除、轮询并关闭 | 3 | 10 | 7 |
| 复用调度器，每轮传入函数名 | 0 | 4 | 4 |
| 同时复用回调对象 | 0 | 2 | 2 |
| 仅轮询空队列 | 0 | 0 | 0 |

附加的内存事件检查显示，复用回调后每轮分配 80 和 64 字节各一次，并在本轮释放。分配次数不能用来推断耗时相同。用 `python tools/check_xrt_bench.py --xl <xl路径> --package xcron --pairs 7 --warm 128 --out <新目录>` 复测。第 8 版负载清单增加了两种链接各 4 组调度器操作。已按原始构建路径复核第 7 版的 198 组结果。

## 2026-12-29 Windows 898 版完整执行

[运行和归档核对](../dev/release-materials/provenance/xrt-runs898-sync-20261229.json) · [899 版完整执行](#2026-12-29-windows-899-版完整执行)

Windows 898 版的 25 个包共 898 个程序，逐一重新执行 JIT、构建独立程序并运行。两种输出都符合预期，898 个独立程序的哈希各不相同。核对了 1,681 个包内输入与 3 个系统文件，以及归档中的 898 个程序和 12 个辅助文件。

与同步回调 896 版相比，已有 896 个程序输出相同。新增两个 WebSocket 子协议范例分别拒绝了 `demo.v1` 和 `chat.v1`，接受了 `demo.v2` 和 `chat.v2`。与 899 版交叉核对时，已有 910 份源码和 898 个程序的输出均未变化，899 版增加了一个查询串追加范例。

## 2026-12-29 Linux 899 版逐包解压验证

[归档和运行记录](../dev/release-materials/provenance/xrt-unpack899-linux-20261229.json) · [31 项输入与输出](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/portable690/complete1/results.json) · [Windows 同版执行](#2026-12-29-windows-899-版完整执行)

在 Linux x86-64 虚拟机的中文及空格路径解压 899 版，逐包执行 31 个程序。JIT 与独立程序结果相同，也与 Windows 同版一致。31 个独立程序各有不同的哈希。逐一核对 788 个包内输入、237 个系统输入。24 个原生包的程序都链接了所属包的静态库，两个 XACME 范例使用常驻组件。

新增的查询串范例在偏移 11 识别错误转义，已有字段仍为 `page=1`。两个子协议范例分别接受 `demo.v2` 和 `chat.v2`。本轮解压验证覆盖全部 25 个包中的 31 个程序，其余 868 个程序的 Linux 运行结果另计。

## 2026-12-29 XCRON 复用已准备的回调

[独立范例](../lib/bindings/xcron/examples/reuse_callback.xl) · [生命周期测试](../lib/bindings/xcron/test/scheduler_prepared.xl) · [分配失败测试](../lib/bindings/xcron/test/calendar_allocation_failures.xl) · [Windows 回执](../dev/release-materials/provenance/xrt-xcron-prepared-20261229.json) · [编辑器检查](#2026-12-29-xcron-准备回调的编辑器检查)

多条调度规则需要执行同一动作时，先创建 `xcron.PreparedCallback.open(callback)`，再分别调用 `scheduler.addPrepared(rule, action)`。任务各有独立编号，共享回调捕获的状态。关闭准备对象会使别名失效，已有任务继续持有回调。撤销任务需要用对应的任务编号调用 `remove`。范例撤销第一个任务，关闭准备对象，再等待第二个任务执行，输出 `ticks 1`。这项功能需要新版 XCRON 绑定，未写入已封存的 900 版试用包。

Windows x64 重新构建了静态与动态库。验证了同一动作跨两个调度器使用、非法规则、容量耗尽、槽位复用、关闭别名、回调抛错和分配失败回滚。连续 128 轮注册和移除期间禁止新分配，分配和释放计数均未增加。生成代码只创建一份保活记录，两个任务分别持有它。未使用同步直调入口，编译器、运行时和 XRT 均保持不变。

源码包与安装包各自通过 5 项合同测试和 13 个范例。额外的原生包矩阵通过 56 次 JIT 和 55 次独立运行，含 ABI 拒绝测试。10 个共享模块各执行两次后完成物理卸载。Linux 复验另计。上表继续按 Windows 900 版装包清单统计。

## 2026-12-29 XCRON 准备和重复注册的成本

[交互报告](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/cbbench741/paired1/xcron.html) · [范例](../lib/bindings/xcron/examples/reuse_callback.xl) · [驱动程序](../lib/bindings/xcron/bench/prepared_workload.xl) · [对照记录](../dev/release-materials/provenance/xrt-xcron-prepared-cost-20261229.json) · [分开测量检查成本](#2026-12-29-xcron-注册任务时的对象检查成本)

同一动作需要注册多次时，在循环外创建一次 `PreparedCallback`，用完后关闭。只注册一次时直接使用 `add` 更省分配。两种准备方式都与相同的 C 注册、移除、空轮询循环对照。每轮都使用已打开的调度器，任务在触发前移除。

| xlang 调用方式 | 每轮额外 XRT 分配 | 静态热调用中位数，微秒 | 动态热调用中位数，微秒 |
| --- | ---: | ---: | ---: |
| 保存函数变量后调用 `add` | 2 | 7.03 | 6.54 |
| 调用 `addPrepared`，每轮准备并关闭 | 5 | 15.68 | 16.09 |
| 调用 `addPrepared`，在循环外准备一次 | 0 | 2.78 | 2.83 |
| 上一行对应的手写 C | 0 | 0.38 | 0.40 |

Windows x64 的新版 XCRON 共测 16 组，静态和动态各 8 组。每组交替运行 7 对独立进程，每个进程测首次调用和随后 128 轮。上表各行的分配差值在每一对中一致。预先准备的热路径仍约为 C 的 7 倍。时间包含语言调用和资源检查，受并行任务影响。这里未计入任务等待与回调执行时间。

负载清单第 9 版把两种准备方式放在新驱动程序中。用原始输入路径重新校验第 8 版 XCRON 的 12 组样本，分配统计逐项相同。复测新版本请配套使用含 `addPrepared` 的 XCRON 包。

## 2026-12-29 Linux 900 版解压运行四条起步命令

[命令说明](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/portable708/intro.md) · [运行回执](../dev/release-materials/provenance/xrt-intro900-linux-20261229.json) · [逐例输入和输出](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/portable708/intro1/results.json)

在 Linux x86-64 虚拟机的中文和空格路径中解压试用包，先核对 1,961 个文件，再按说明运行四个范例。四次 JIT 和四次独立执行均通过。回读构建清单时核对了 235 个归档内输入及 237 个系统输入。

| 程序 | 实际结果 |
| --- | --- |
| XHTTP-Client 临时客户端 | 离开回调后读取状态码，输出 `after scope 204` |
| XMAIL 邮件解析 | 2 个头字段，标签 6 字节，正文 4 字节 |
| XACME 服务商查询 | 找到 `tencent`，编号为 2，未找到 `local-only` |
| XHTTP-Server 连接槽 | `closed endpoint 0 tls false` |

四份源码均与 Windows 900 版相同。Windows 同版抽测覆盖其中三个程序，输出一致。邮件解析结果与 Linux 899 版同一份源码的输出相同。本记录只使用了前四个程序的日志，后续逐包运行另计。

## 2026-12-29 XCRON 准备回调的编辑器检查

[编辑器验收记录](../dev/release-materials/provenance/xrt-xcron-editor-20261229.json) · [范例](../lib/bindings/xcron/examples/reuse_callback.xl)

Windows 901 版候选目录包含 16,314 条扩展声明，保留 900 版的 16,310 条签名。新增 `PreparedCallback`、它的 `open` 和 `close` 方法，以及 `Scheduler.addPrepared`。

在复用回调范例中输入第一个表达式和逗号后，语言服务选中第二个参数 `xcron.PreparedCallback`。打开准备对象时提示的回调类型为 `func()`，注册任务返回 `uint64`。三个方法都经过修改标识符、补全、还原、悬停和定义跳转验证。旧版缺少整组声明和范例时跳过这三项，声明与范例不配套时会报错。

22 项单元测试和 25 个包的 72 项语言服务检查通过。本轮通过标准输入输出与语言服务交互，图形界面操作另计。

## 2026-12-29 Windows 900 版的 206 组性能对照

[交互报告](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/full737/offline1/xrt25-windows.html) · [原始数据索引与中位数](../dev/release-materials/provenance/xrt-bench-900-scheduler-20261229.json) · [此前的 198 组](#2026-12-29-windows-900-版的-198-组性能对照)

这次沿用 900 版试用包，在原有 198 组基础上加入 8 组调度器操作。55 个测试程序共启动 2,884 个独立进程。每组交替运行 7 对手写 C 与 xlang，每个进程测首次调用和随后的 128 次操作。已逐条复算时间、XRT 分配与重分配次数，并核对离线报告。40 项工具测试及桌面和窄屏浏览器检查通过。

- 首次调用有 148 组逐对一致，热调用有 147 组逐对一致，两项都符合的有 147 组。按热调用中位数看，58 组的 xlang 分配更多，另 1 组更少。
- 静态和动态两种链接下，XCRON 空闲轮询均与 C 一致。每次重建调度器多 7 次分配，重复注册具名函数多 4 次，注册已保存的回调多 2 次。901 版增加的复用方法未计入本表。
- 与上次相同的 198 组中，只有 XWS-Server 的 4 组消息分发出现分配中位数变化。变化幅度最多为每 128 次操作相差 5 次分配。两轮都保留逐对记录，无法据此把波动归因于某一层。分配次数相同也不能说明耗时相同。

## 2026-12-29 XCRON 注册任务时的对象检查成本

[四种调用方式的结果](../dev/release-materials/provenance/xrt-xcron-checked-20261229.json) · [复测工具](../tools/check_xcron_cost.py) · [xlang 循环](../test/xrt/checked/cost.xl) · [手写 C](../test/xrt/checked/xcron_cost.c)

循环外打开调度器和准备回调，每轮注册任务、移除任务、轮询并确认没有任务触发。下表为 Windows x64 每轮耗时中位数，单位为纳秒。

| 构建方式 | 原生 C | 整批检查一次的 C | 每次调用都检查的 C | xlang | xlang 与逐次检查 C 的配对比值 |
| --- | ---: | ---: | ---: | ---: | ---: |
| TCC 静态 | 394 | 1138 | 2913 | 2935 | 1.037 |
| TCC 动态 | 394 | 1141 | 2773 | 2959 | 0.984 |
| Clang -O2 静态 | 286 | 473 | 1021 | 1066 | 1.013 |

原生 C 调用 XRT 函数。其余三种方式复用同一调度器和回调。整批检查时，C 循环只在进入和退出时取得和释放对象访问权。逐次检查时，手写 C 和 xlang 每轮都会进入三次错误处理作用域，检查四次对象访问权。注册时需同时保护调度器和回调。手写 C 遇到意外错误会终止测试，xlang 仍有异常处理逻辑。

每种构建在 24 个进程中轮换四种调用方式的全部顺序。每个进程先预热两轮，每种方式每轮执行 128 次，再各执行 8,192 次。72 个进程均通过校验，预热和计量期间 XRT 分配与重分配均为零。最后一列先计算同一进程内的比值，再取中位数。机器同时有其他构建任务，微小差异不宜解释为固定比例的性能差距。

在这组操作中，逐次检查的 C 与 xlang 耗时接近，两者仍明显慢于原生 C。回调本身没有执行，测试不覆盖跨线程唤醒或异常恢复。Clang 使用 901 版配套开发头文件，静态包已通过。此版编译器拒绝 Windows 动态库输入，单独调用随附的 Clang 和 LLD 可用同一 DLL 完成链接并运行导入测试。

```powershell
python tools/check_xcron_cost.py --xl $xl --linkage static --out $out
python tools/check_xcron_cost.py --xl $xl --linkage static --out $out --verify-only
```

首条命令的输出目录须尚未创建。TCC 可另选 `--linkage dynamic`。使用 Clang 时，两条命令都追加 `--clang $clang --sysroot $sysroot`，每种配置单独指定输出目录。

## 2026-12-29 Linux 899 版在组包目录运行 40 个范例

[执行记录与产物摘要](../dev/release-materials/provenance/xrt-linux899-starters-20261229.json) · [同次构建的类型检查](#2026-12-29-linux-899-版类型检查与分批核对) · [解压后的逐包验证](#2026-12-29-linux-899-版逐包解压验证)

Linux x86-64 虚拟机在完成 911 个文件的类型检查后，继续从组包目录运行覆盖 25 个包的 40 个范例。每个范例的 JIT 和独立程序输出都与 Windows 899 版相同。另将 25 个包联合导入，编译为一个独立程序并运行成功。共核对 41 份可执行文件与编译输入报告的摘要。

客户机正常退出。最终组包归档与分批运行任务取用的归档逐字节一致，最终检查报告也与此前从日志提取的报告一致。重新核对了 11,986 个输入文件。解压测试可能与这批范例重复，不能把两项次数直接相加作为独立范例覆盖数。

## 2026-12-29 Windows 901 试用包

[归档与 XCRON 程序验收](../dev/release-materials/provenance/xrt-trial901-sync-20261229.json) · [Windows 901 试用版](#windows-901-试用版) · [编辑器中的参数提示](#2026-12-29-xcron-准备回调的编辑器检查)

压缩包 SHA-256 为 `32195b79a02643e6738baec5a0d269c3c177f9b6ace11b5d4f5c527bb12973d6`。清单共 1,986 个文件。25 个包有 901 个独立范例、12 个辅助文件、109 个多文件范例和 48 节短课。离线手册含 16,314 条扩展声明，可以选择直接运行或编译成独立程序。

与 900 版相比，仅 XCRON 包发生变化。新增 `reuse_callback.xl`，另有 3 份旧范例只调整了换行符。所有 913 个文件都通过类型检查。XCRON 的 13 个独立范例均在组包目录完成 JIT 和独立运行，核对了 13 个独立程序、32 个包内输入和 35 条输入路径。

在含中文和空格的目录中解压后，逐文件复核归档并运行 40 个 JIT 范例，其中包含从手册下载的 XWS-Group 多文件范例。另从手册取出新增的 XCRON 范例，JIT 与独立运行均输出 `ticks 1`。各轮范例有重叠，完整的 901 个程序执行另行统计。本次保留独立试用目录，未替换本机默认运行库。

## 2026-12-29 Windows 901 版联合导入和模块卸载

[组包与执行记录](../dev/release-materials/provenance/xrt-stage901-sync-20261229.json) · [联合导入程序](../test/cases/xlir_extlib_xrt25_imports.xl)

在 901 版组包目录中，联合导入程序的 JIT 和独立版本都输出 `xrt import check`。静态构建的输入报告包含 24 个扩展包的归档，XACME 使用常驻组件。另将每个包的起步范例分别按静态和动态方式编成共享模块。50 个模块各调用两次，输出符合预期，卸载检查全部通过。

核对了 3,352 个函数声明、5,375 个字段、118 种回调类型和 3,073 个常量。静态追踪包括 3,296 条直接路径、9 个等价实现、4 个共用入口和 43 个常驻入口。该统计描述源码映射，实际运行命中另计。

## 2026-12-29 Windows 901 版 IDE 预览

[验收记录](../dev/release-materials/provenance/xrt-desktop901-sync-20261229.json) · [运行回调范例的截图](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/desk758/ready1/tasks/reuse_callback/view.png) · [编辑器接口检查](#2026-12-29-xcron-准备回调的编辑器检查)

保留 900 版已验证的 IDE 与语言服务，在新目录中配入 901 版的命令行包、离线手册、可编辑范例和 16,314 条扩展声明。目录校验通过，编译器、语言服务、扩展包和命令目录的摘要与 72 项语言服务检查使用的输入一致。未在此目录重复统计那批检查。

使用独立设置和隐藏窗口运行 `reuse_callback.xl`、`poll_scheduler.xl` 和 `scoped_request.xl`。三项任务均完成构建和运行，退出码为 0，每个窗口渲染至少 60 帧。截图中复用回调程序的终端输出为 `ticks 1`。另在命令行中将练习副本的计数步长改为 2，复跑得到 `ticks 2`。执行前后 3,275 个文件的摘要保持一致。预览不含更新器，未替换默认 IDE。

## 2026-12-29 Windows 901 版的 210 组性能对照

[交互报告](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/trial746/offline1/xrt25-windows.html) · [逐组中位数和原始数据索引](../dev/release-materials/provenance/xrt-bench-901-prepared-20261229.json) · [此前的 206 组](#2026-12-29-windows-900-版的-206-组性能对照)

901 版新增 4 组调度器回调对照。57 个测试程序共启动 2,940 个独立进程。每组交替运行 7 对手写 C 与 xlang，每个进程测首次调用和随后的 128 次操作。已逐条复算时间、XRT 分配与重分配次数，核对离线报告和 59 个相关用法链接。42 项工具测试通过。在桌面和 320、360、412 像素宽的页面中验证了筛选、展开和关联数据。[窄屏复测截图](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/trial746/views1/phones.png)保留了两个完整视口。

- 首次调用有 151 组逐对一致，热调用有 149 组逐对一致，两项都符合的有 149 组。其余 61 组的热调用分配中位数高于 C。XWS-Server 消息分发的 4 组分配中位数再次出现波动，保留每对结果供复查。
- XCRON 的两种链接方式都适合在多次注册同一回调时复用 `PreparedCallback`。在计时前准备好回调后，重复注册与移除没有额外 XRT 分配。每次注册前重新准备则多 5 次。完整用法见[范例](../lib/bindings/xcron/examples/reuse_callback.xl)。
- 分配相同仍有时间差。以静态链接下复用回调为例，本机热调用中位数为 C 每次 0.385 微秒、xlang 每次 2.813 微秒。这组数据包含对象检查，另见[同等检查条件下的四路对照](#2026-12-29-xcron-注册任务时的对象检查成本)。

## 2026-12-29 Windows 901 版 Clang 静态联合构建

[联合导入程序](../test/cases/xlir_extlib_xrt25_imports.xl) · [工具与产物校验记录](../dev/release-materials/provenance/xrt-clang901-static-20261229.json)

在配齐 SDK 头文件、Clang 和 Windows 目标工具链的隔离目录，用 901 版的编译器与扩展包构建。选择 `--cc clang -O2 --native-linkage static`，构建计划包含 25 个包、145 个 C 源文件和 24 个静态库。XACME 使用常驻组件。输入报告记录 208 个 xlang 文件和 49 份 JSON 文件，另核对完整头文件目录、扩展包和静态库的摘要。

独立程序连续运行 5 次，均通过配置字段、MQTT 帧、回环地址和 HTTP 正文等断言，输出 `xrt import check`。直接导入表只有 5 个系统 DLL。这次检查未逐项执行全部 API，也没有验证 Windows Clang 动态包。

原输出目录下链接进程未能启动，改用较短的输出路径并启用空对象缓存后成功。另用 330 个目标文件复测，直接传参时 Clang 和 llvm-ar 均返回 Windows 错误 206。将同一份目标文件列表写入响应文件后，程序可运行，静态库成员顺序与输入一致。901 版工具本身仍需注意输出路径长度。

## 2026-12-29 Windows 原生扩展包的可重复构建

[两轮逐文件对照与构建工具版本](../dev/release-materials/provenance/xrt-providers-stable-20261229.json)

同一份 901 版源码和 SDK 在两个不同的路径下各构建一次，其中一处路径含空格。24 个原生扩展包的 1,829 个文件逐一核对，SHA-256 全部一致。XACME 使用常驻组件，单独核对其内容与原包相同。

- Windows 生成静态库时选择确定性归档。链接 DLL 时保留产品文件名，用输出目录作为工作目录，避免临时路径影响 MinGW 自动选择的映像基址。已检查每个 PE 文件头与所有归档成员的时间戳为零。
- 第一次复测仍发现 XSSH 的两份二进制文件和两份清单不同。诊断中的 `__FILE__` 带入了随机暂存目录。现在保留 `extlibs/xssh` 下的源文件位置，移除临时前缀。
- 27 项工具测试通过。补入使用说明和迁移范例后，与此前 Windows 901 版比较，1,971 个文件中变动 96 个，均为对应的原生库和清单。此处验证同一工具链下的构建结果，执行与卸载另行验收。未改动本机 `release/` 或已供下载的试用包。

## 2026-12-29 Linux 900 版解压后逐包运行

[下载 Linux 900 版](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/portable708/trial1/xlang-xrt25-linux-x64-900-sync.tar.gz) · [逐例输出和链接输入](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/portable708/complete1/results.json) · [验收记录](../dev/release-materials/provenance/xrt-unpack900-linux-20261229.json)

Linux x86-64 虚拟机在含中文和空格的目录中解压试用包，核对全部 1,961 个文件。25 个包合计选取 33 个程序，包含前面介绍的四条起步命令。33 次 JIT 和 33 个独立程序均按预期输出，独立程序的文件摘要各不相同。

- 31 个程序使用各自包的静态库。两个 XACME 程序使用常驻组件。逐例回读构建输入，共核对 790 个包内文件和 237 个系统输入。
- 本轮与 Linux 899 版重合的 31 个程序源码与输出均一致。增加了离开回调后读取 HTTP 响应与按位置读取查询快照。与 Windows 900 版首批抽测重合的 9 个程序输出也一致。
- 这次验证覆盖每个包。900 个独立程序的全量执行进度单独统计。

## 2026-12-29 两个 900 版试用包的源码与输出对照

[33 个程序的实际输出和静态库清单](../dev/release-materials/provenance/xrt-parity900-archives-20261229.json) · [Windows 试用包](#windows-900-试用版) · [Linux 试用包](#linux-x86-64-900-候选包)

以解压后的文件为准，两个平台的 1,181 个 `.xl` 文件路径和内容摘要全部相同。其中 912 个是扩展包内的 900 个独立范例与 12 个辅助文件。

从 Linux 解压验收清单中选择相同的 33 个程序，覆盖 25 个包。Windows 也逐一通过检查、JIT 与独立编译执行。归一化换行后，两个平台共 132 次输出全部与各自的期望值一致。31 个程序选择的静态库相对路径逐例相同，另 2 个 XACME 程序使用常驻组件。Windows 核对了 797 个归档内输入和 3 个系统 DLL，Linux 核对了 790 个归档内输入和 237 个系统输入。

## 2026-12-29 XHTTP-Server 路由参数的嵌套同步访问

[可运行的路由示例](../lib/bindings/xhttp-server/README.md) · [回调异常测试](../lib/bindings/xhttp-server/test/route_input_contract.xl) · [原始数据和工具版本](../dev/release-materials/provenance/xrt-http-nested-visits-20261229.json)

在同一张冻结的路由表上查询 `HEAD /books/42`，核对 GET 回退、路由编号和捕获的 `id`。运行 `tools/check_xhttp_server_bench.py` 时选择 `--workload route_visit`。四种写法都与手写 C 读取和比较同一个参数的结果对照。计时不含表的创建和网络收发。

| xlang 写法 | 静态链接，微秒/次 | 动态链接，微秒/次 | 每次额外 XRT 分配 |
| --- | ---: | ---: | ---: |
| 预先保存闭包 | 3.007 | 3.093 | 0 |
| 具名函数内调用 `matches` | 2.260 | 2.406 | 0 |
| 两层具名函数配合 `withParam` | 3.855 | 3.831 | 0 |
| 用 `value` 复制字节后比较 | 4.231 | 4.072 | 1 |

Windows 上共运行 112 个进程。表中时间是 7 对进程、每轮 128 次操作的热调用中位数，C 的对应值在 0.240 到 0.256 微秒之间。首次和热调用均逐对核对分配与重分配。两种链接方式生成的代码各有 4 处具名函数直接调用和 9 处普通回调入口。没有额外分配的写法仍有调用时间成本。此专项未计入 210 组总表。

内层函数抛出异常后，外层仍可访问同一参数。外层异常能传回调用者，随后带捕获变量的闭包仍能执行。说明中的程序和契约测试均通过 JIT 与独立运行。首次共享模块检查发现部分工作区文件与试用包源码换行不同，改用与试用包字节一致的源码及同一份契约测试后，两种共享模块各调用两次并完成物理卸载。

## 2026-12-29 HTTP 路由的 38 组性能对照

[打开 Windows 专项报告](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/http769/live2/routes.html) · [桌面和窄屏验收](../dev/release-materials/provenance/xrt-http-routes-bench-20261229.json)

性能清单第 10 版为 XHTTP-Server 增加 16 种路由操作，静态和动态链接各测一遍。保留原有的 6 组服务器状态和引用测试。25 包清单由 210 组增至 242 组，本次实测其中的 38 组。用第 9 版的原始输入重新生成 210 组报告，HTML 与原报告逐字节一致。

Windows 上运行 4 个程序、532 个进程。每组 7 对进程，首调一次，热循环 128 次。38 组中 22 组在所有配对中与 C 的 XRT 分配和重分配次数相同，其中 18 组来自新增的路由场景。其余 16 组每一对都有差异。

| 需要的结果 | 可用写法 | 每次额外 XRT 分配 |
| --- | --- | ---: |
| 匹配的方法、模板和标志 | `lookup` | 6 |
| 路由编号、标志和所需参数容量 | `probe` | 0 |
| 查看路由并复制一个参数 | `capture` 场景 | 7 |
| 在回调内比较参数 | `visit` 配合具名函数和 `matches` | 0 |
| 回调结束后继续使用参数 | `visit` 配合 `value` 复制 | 1 |
| 复制两个允许的方法 | `methods.at` | 2 |
| 只判断允许的方法 | `methods.matches` | 0 |

报告根据当前阶段和链接方式展开相关用法。首次调用和热循环分别核对 16 条对照链接，并在 320、360、412 和 1360 像素宽度验证筛选、明细和构建摘要。表里的分配数以对应的 C 场景为基准，两种链接方式的中位数相同。各行保留的信息量不同，选择时要考虑回调退出后是否还需要这些数据。

## 2026-12-29 Windows Clang 长目标文件列表

[编译器修复](../src/api/xl_clang.inc) · [大型工程回归](../tools/check_cross.py) · [联合构建记录](../dev/release-materials/provenance/xrt-clang-object-list-20261229.json)

Windows 下同时导入 25 个扩展包时，重复传递临时目录的绝对路径可能把命令行撑到进程无法启动。编译器在内部目标文件参数估算超过 16 KiB 时，按原顺序把 `unitN.o` 写入本次构建目录的响应文件，供 Clang 或 llvm-ar 读取。用户和扩展包输入仍走原来的参数校验。构建退出时清理临时目录。

在隔离的 901 版 SDK 里只重建 `xlc.dll`。用 `tools/check_cross.py --bundled --target win_x64 --many-objects --quick --xl <xl.exe>` 生成串联调用的 240 个 C 源文件，程序输出 240，静态库包含末尾目标文件。随后在带中文、空格、`&` 和 `@` 的长目录中构建 25 包联合导入程序。Clang `-O2` 静态链接 24 个库，独立运行 5 次，输出与原先短路径构建一致。

已归档的 901 试用包仍使用原编译器。该修改只处理 Windows 宿主的目标文件列表，其他命令行参数和文件系统路径仍受平台限制。

## 2026-12-29 Windows 900 版原生函数调用

[逐包计数和输入摘要](../dev/release-materials/provenance/xrt-all-calls-900-20261229.json) · [追加查询条件的范例](../lib/bindings/xhttp/examples/append_query_safely.xl)

24 个独立原生库共运行 891 个范例、992 个契约程序和 6 组专项的 81 个用例。契约程序涉及 1,024 个源码文件。按首次观察到调用的阶段去重，范例命中 2,676 个声明，契约程序新增 556 个，专项新增 66 个，合计 3,298 个。计数包含库内部调用。与 895 版相比，只有 `xrtQueryParamsParseAppend` 的首次命中从契约测试提前到范例，XHTTP 范例组共记录 3 次。

其余 54 个声明中，9 个通过等价入口实现，2 个由 XLLM 和 XLLM-Session 共享底层实现，43 个 XACME 常驻入口单独采集。最初的脚本在六组专项结束后仍等待旧的失败记录，后续合并使用复核通过的第二轮常驻数据。常驻组件记录到 42 个入口。上游 `xrtAcmeClientIssue` 转调 `xrtAcmeClientIssueEx`，运行库直接使用后者，前者没有独立命中。这些数据不能证明每个分支都已执行。

## 2026-12-29 Windows 可重复构建的原生库运行验收

[逐包输出和原始记录](../dev/release-materials/provenance/xrt-providers-runtime-20261229.json) · [重建记录](../dev/release-materials/provenance/xrt-providers-stable-20261229.json)

将两条路径下重建结果相同的 24 套原生库装入独立的 901 版副本。运行目录共 1,971 个文件，其中 96 个变化。每包变化限于 DLL、静态库及各自的包清单。XACME 常驻组件、901 个范例和 12 个辅助文件的内容保持一致。

913 个文件和联合导入均通过编译检查。每包抽取一个程序，JIT、静态和动态独立运行输出相同。静态和动态各构建 25 个共享模块，每个模块连续调用两次后均完成物理卸载。复核全部 100 个程序和模块的输入报告、产物及实际使用的原生库摘要。原 901 归档和默认运行目录保持不变。

## 2026-12-29 Linux 900 版类型检查与分批输入核对

[工具链和输入摘要](../dev/release-materials/provenance/xrt-parity900-stages-20261229.json) · [分批核对工具](../tools/check_xrt_example_parity.py) · [解压后的实际运行](#2026-12-29-linux-900-版解压后逐包运行)

Linux x86-64 上，900 个独立程序与 12 个辅助文件均通过 `xl check`。另行检查了 25 包联合导入。逐文件的角色、哈希、检查结果、各包范例数和联合导入结果均与 Windows 900 版一致。

从 Linux 任务日志提取已完整写出的编译检查报告，核对 11,990 个任务输入和 1,947 个运行文件。独立执行批次使用同一份组包数据、编译器、运行库、源码清单及预期输出。分别换入 899 版、901 版清单后，核对工具均报告源码清单不符。此处只计算编译检查，逐例 JIT 和独立执行单独验收。

## 2026-12-29 逐包入门范例

[按用途选择范例](xrt-quick-start.md) · [文件与输出核对](../dev/release-materials/provenance/xrt-first-25-20261229.json)

从解压后已在双平台执行的 33 个程序中各包选一个，按 HTTP 与 WebSocket、任务与中间件、邮件、身份与证书、模型与智能体分组。25 份源码在两个 900 版归档内逐字节相同。仓库里的 XMAIL 和 XWORK 示例有换行差异，统一换行后与归档内容一致。逐一核对了安装路径、文档链接和预期输出。

## 2026-12-29 Windows 901 版的两条升级路径

[检查工具](../tools/check_xrt_upgrade.py) · [迁移和复验记录](../dev/release-materials/provenance/xrt-upgrade901-sync-20261229.json)

在两个隔离目录中把旧环境升级到 901 版。首次升级从 218 个包变为 224 个，退役 11 个旧包、替换 8 个并加入 17 个。原有 1,805 节课程增加到 1,807 节。再次升级替换 25 个包，保留了原有的 2,850 节课程。3,103 个课程文件逐字节一致。两条路径均保留 196 个其他包，得到相同的扩展目录。

与各自的 900 版结果相比，只有 XCRON 包及其原生库变化。两条路径各执行了 48 节 XRT 课程和 9 节依赖课程。三节调度课程链接到更新的静态库，57 节的源码与运行结果都与前版一致。

41 项工具测试通过。两次均检查了 69 个运行时符号、24 套原生 SDK、联合导入程序、4 对 MQTT 与 Redis 程序、6 个 HTTP 应用和 4 个 HTTP C 接口程序。C 接口各运行 5 次。运行结束复查了升级报告、原目录和运行副本、工具链以及课程与联合导入报告。原有 `xge_shape_ex` 和 `_xge_native` 的 ABI 差异仍在，未覆盖默认安装目录。

## 2026-12-29 离线手册按包选取首个范例

[生成器](../tools/xrt_example_browser.py) · [手册与交互测试记录](../dev/release-materials/provenance/xrt-manual-starters-20261229.json)

在“每包一例”中选择扩展包，查看源码、预期输出和运行命令。搜索框也能匹配预期输出。例如在 XHTTP 下搜索 `accepted 13 20` 可找到追加查询条件的程序。为旧版 SDK 生成手册时，若缺少推荐程序则使用该包原有的第一个练习。

25 个程序和入门页一致。与原 Windows 901 手册相比，901 个程序、12 个辅助文件、109 个多文件下载包和 16,314 条接口记录的数据均保持一致。本页顶部提供独立更新版，原归档内的手册保持原样。

26 项工具测试和四组浏览器交互测试通过。另在离线浏览器的 1280、360 和 320 像素宽度逐个打开 25 个程序，核对了文件路径和命令。浏览器测试模拟平台选择，程序执行结果见入门页验收记录。

## 2026-12-29 Windows 899b 版完整执行

[归档与执行记录](../dev/release-materials/provenance/xrt-runs899b-sync-20261229.json) · [此前的 899 版](#2026-12-29-windows-899-版完整执行)

899b 版的 25 个包共 899 个程序，逐一重新执行 JIT、编译并运行独立程序。全部输出与预期一致，899 个独立程序的哈希各不相同。复核了 1,682 个包内输入、3 个系统文件、归档中的 911 份源码和 109 个多文件下载包。

与 899 版相比，范例源码只有 [read_query_snapshot.xl](../lib/bindings/xhttp/examples/read_query_snapshot.xl) 发生变化。所有程序输出与 899 版一致，也与本版已单独执行的 108 个服务端范例逐项相符。

## 2026-12-29 XMQTT 等待转发计数更新

[本机转发范例](../lib/bindings/xmqtt/hosted/examples/forward_a_local_mqtt_message.xl) · [服务端测试](../lib/bindings/xmqtt/test/server_contract.xl) · [原始失败记录与复验](../dev/release-materials/provenance/xrt-mqtt-forwarding-20261229.json)

Linux 899 版独立程序在第 60 行遇到一次断言失败。订阅端已经收到消息时，发送线程可能还没更新 `Forwarded`。现在先检查消息，停止服务并等待完成，在释放前核对最终转发次数。服务端测试也使用停止后的统计。

Windows 使用隔离测试库，在投递完成后把计数更新推迟 500 毫秒。原程序 10 次都在同一行失败，修正后 10 次都通过。延迟只用于复现，未修改发布库或 XRT。使用正常库时，范例和服务端测试均通过 JIT，静态与动态链接合计分别运行 64 次和 16 次。Linux 修正版已通过输入核对，仍需在虚拟机中复验。

TCP 和 TLS 对照中，手写 C 与 xlang 都先等待两条连接建立并完成 16 次转发，再开始测量。4 次独立运行、64 批合计 16,384 次统计读取，计时区间没有 XRT 分配或重分配。每次读取的中位数在 C 中为 0.272 至 0.281 微秒，在 xlang 中为 0.930 至 1.012 微秒。

## 2026-12-29 Windows 901 版的 242 组性能对照

[交互报告](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/http769/offline10/xrt25-windows.html) · [逐组中位数和原始数据索引](../dev/release-materials/provenance/xrt-bench-901-routes-20261229.json) · [此前的 210 组](#2026-12-29-windows-901-版的-210-组性能对照)

在原 Windows 901 版上增加 32 组 XHTTP-Server 对照。59 个测试程序共启动 3,388 个独立进程。每组交替运行 7 对手写 C 和 xlang，每个进程测量首次调用及随后的 128 次操作。已逐条复算时间、XRT 分配与重分配计数，并核对 73 条相关用法、桌面和[小屏幕页面](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/http769/offline10-narrow/phones.png)。44 项工具测试通过。

- 首次调用有 168 组逐对一致，热调用有 167 组逐对一致，两项均符合的有 167 组。另 75 组的热调用分配中位数高于 C。旧场景的分配中位数变化只出现在 XWS-Server 的 4 组回环测试。
- XHTTP-Server 的 38 组中有 22 组与 C 分配一致。静态链接时，具名回调 `named` 和嵌套回调 `nested` 都没有额外 XRT 分配。取出参数副本的 `copied` 每次多 1 次。
- 分配一致的组仍有时间差。静态链接下，`named` 的热调用中位数为 C 每次 0.255 微秒、xlang 每次 2.348 微秒。报告保留各组的原始比较结果，未将本次结果外推至第二版或 Linux。

## 2026-12-29 分开观察 XWS-Server 路由授权和回环握手

[原始场景](../lib/bindings/xws-server/bench/route_workload.xl) · [独立计数与逐次记录索引](../dev/release-materials/provenance/xrt-ws-authorization-20261229.json) · [整组性能报告](#2026-12-29-windows-901-版的-242-组性能对照)

Windows 901 版上，分别用原有的 `recv` 和写入 `NetBuffer` 的 `recvInto` 接收握手响应与欢迎消息。对照静态和动态链接、手写 C 和 xlang、直接比较和复制后比较。112 个进程完成 14,448 次握手。

| 授权函数内的操作 | 次数 | 每次观察到的 XRT 分配 |
| --- | ---: | ---: |
| C 直接比较 | 7,224 | 0 |
| xlang 使用 `params.matches("room", "public")` | 3,612 | 0 |
| xlang 先取出 `params.value("room")` 再比较 | 3,612 | 1 |

授权函数内的计数没有覆盖进入、退出回调或发送欢迎消息的工作。即使只看恰好分两次读完响应的热调用，16 组的握手区间也都出现了不同的分配次数。换成 `recvInto` 后仍有变化，仅凭读取次数不能解释全部波动。这里使用全进程计数，保留原性能报告的全部结果。

## 2026-12-29 接入总表的复验命令

[检查工具](../tools/check_xrt_progress.py) · [命令验证记录](../dev/release-materials/provenance/xrt-progress-link-20261229.json)

运行 `python tools/check_xrt_progress.py`，结果应为 `25 packages, 901 programs, 242 scenarios`。工具只读取表格旁标明的那份报告。使用旧版 900 的数据、重复标记两份报告或改错一个包的分配计数都会导致默认检查失败。修复模拟错误后，文档与原件逐字节一致。历史文档仍可用 `--document` 和 `--benchmark` 显式指定输入。

## 2026-12-29 Windows 901 第二版的归档与验收

[Windows x64 ZIP](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/update781/xlang-xrt25-windows-x64-901-r2.zip) · [手册](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/update781/xrt25-901.html) · [清单与检查记录](../dev/release-materials/provenance/xrt-trial901-r2-20261229.json) · [原版独立手册](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/start790/run2/xrt25-901.html)

第二版带有修正后的 MQTT 转发范例、支持长目标文件列表的编译器、可重复构建的 24 套原生库和“每包一例”。与首版相比，1,986 个文件中有 102 个变化。其中 96 个是原生库及其清单，另外 6 个是编译器、离线手册、三份说明和一个范例。归档 SHA-256 为 `e708142310885f0c560186983ec4b88801a95080e93ff5be38ba168fc477dbed`。

- 已解压核对每个文件，执行 41 个程序，包括从手册下载的多文件练习。分别在 1280、360、320 像素宽的窗口中逐个打开 25 个入门项，检查了对应的运行命令和源码。
- 901 个程序和 12 个辅助文件均通过源码检查。25 个包各选一个程序跑 JIT 及静态和动态链接的独立程序。另补跑 5 个不同的入门项，使手册推荐的 25 个程序都有 JIT 和独立运行结果。两批有重叠，尚未逐一执行全部 901 个程序。
- 25 包联合导入通过，核对了 69 个运行时符号、24 个静态库、3,352 个函数、5,375 个字段和 3,073 个语言常量。50 个共享模块各调用两次再确认卸载。复核了 100 个独立程序及共享模块的构建记录。

此版独立安装，保留原版和默认环境。前述 242 组性能数据来自原版，尚未在第二版重测。

## 2026-12-29 Windows 901 第二版的 IDE 预览

[使用说明](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/desk803/ready1/preview/README.md) · [27 项任务及截图索引](../dev/release-materials/provenance/xrt-desktop901-r2-20261229.json) · [XHTTP 运行画面](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/desk803/ready1/tasks/xhttp/append_query_safely/view.png) · [XMQTT 运行画面](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/desk803/ready1/tasks/xmqtt/forward_a_local_mqtt_message/view.png)

预览包含第二版命令行包的 1,986 个文件、配套 IDE 和语言服务器、16,314 条扩展接口记录、913 个独立练习源码副本和 48 节短课。已核对 3,275 个文件。默认安装目录和首版预览保持不变。

通过图形 IDE 的隐藏任务逐一构建并运行“每包一例”的 25 个程序，另测 XCRON 回调复用和 XMQTT 转发，27 个任务均以退出码 0 结束。每项都检查了目标文件、源码和 1280 × 820 窗口截图。命令行另测了调度练习的修改版本，累加步长从 1 改成 2 后输出从 `ticks 1` 变为 `ticks 2`。

## 2026-12-29 XHTTP-Server 流式上传的按字节判断

[上传范例](../lib/bindings/xhttp-server/examples/stream_upload_over_loopback.xl) · [路由事件测试](../lib/bindings/xhttp-server/test/route_events_contract.xl) · [复验记录](../dev/release-materials/provenance/xrt-http-stream-bytes-20261229.json)

服务端在回调内用 `params.matches("name", "note")` 核对路径，不再取出参数副本。客户端在累计的响应字节中查找头部结束标记和正文，避免每次接收后把整个缓冲区转换成字符串。该写法适用于这个响应内容已知的本机范例。

使用 Windows 901 第二版工具链验证了常规范例、每次只读一个字节的变体和路由事件测试。三者均通过 JIT 和静态构建运行，另各执行 8 次静态、8 次动态程序。契约测试还验证了大小写和参数缺失，共享模块在两种链接方式下各调用两次后确认卸载。

单独测量查找标记的分配。在响应不完整和完整两种输入下，7 个独立进程各测首次和后续 4,096 次查找。先转换文本的写法每次有 2 次 XRT 分配，直接查找字节每次为 0。计数不含准备缓冲区、网络收发或整次请求。此项变更在第二版归档之后，仍待 Linux 复验。

## 2026-12-29 Linux 900 版两批运行结果

[两批运行清单与输入记录](../dev/release-materials/provenance/xrt-linux900-union-20261229.json) · [解压后的 33 个程序](#2026-12-29-linux-900-版解压后逐包运行)

Linux x86-64 虚拟机里的组包目录和解压目录分别运行了 41 个和 33 个程序，其中 10 个重叠。按源码路径和哈希去重后，共 64 个程序通过 JIT 和独立运行，涉及全部 25 个包。组包目录还编译并运行了一个联合导入 25 个包的独立程序。此处未合并其他分批执行结果。

两批重叠的 10 个程序源码和输出相同，二进制哈希均不同。相对 Linux 899 版，组包目录原有的 40 个程序输出一致，22 个独立程序哈希相同。只有 `read_query_snapshot.xl` 的源码有更新。新增 `scoped_request.xl` 输出 `after scope 204`。

逐个核对 Windows 端相同源码的执行记录时，3 个使用 900 版专项结果，其余 61 个使用 899b 版记录。所有输出相同。这里没有把旧版程序的结果计入 Windows 900 版全量执行。

## 2026-12-29 XHTTP-Server 分片接收

[范例目录](../lib/bindings/xhttp-server/examples) · [Windows 运行与清理记录](../dev/release-materials/provenance/xrt-http-loopback-bytes-20261229.json)

25 个本机 HTTP、HTTPS、事件流和协议升级范例在接收前准备好一个查找标记。每次收到数据后直接在累计的字节缓冲区查找，标记被拆到两次读取中也能识别。22 个标记是固定字节，3 个按预期正文构造。23 个范例直接验证状态行前缀。事件流范例在接收完成后才转为文本。

用 Windows 901 第二版 SDK 运行归档后更新的源码。25 个程序通过类型检查和 JIT，按原读取长度静态链接后各运行 4 次。另把每次读取 HTTP 响应的长度限制为 1 字节，动态链接后各运行 3 次。所有输出与预期一致。协议升级后读取回显的长度没有改变。验证结束后只保留小型报告和哈希，已删除临时构建目录。原归档未变。

## 2026-12-29 Windows 901 第二版六包复验

[运行与版本对照](../dev/release-materials/provenance/xrt-focus901-r2-20261229.json) · [全量验证工具](../tools/check_xrt_sample_runs.py)

XHTTP-Server 51 个、XMQTT 48 个、XWS 14 个、XCRON 13 个、XACME 9 个和 XWS-Group 8 个范例全部通过 JIT 和独立运行。143 个程序逐一核对了构建输入与二进制哈希，其中 134 个核对了对应静态库，9 个使用 XACME 常驻组件。读取账户的范例使用临时测试数据。

与 901 第一版相比，六包内只有本机 MQTT 转发范例的程序源码变化，仍输出 `forwarded sensors/room 21`。13 个 XCRON 范例与第一版专项记录的源码和输出一致。与 899b 版共有的 142 个程序输出相同，其中 4 个程序源码有更新。另一个程序是新增的 `xcron/reuse_callback`。

这里使用第二版归档对应的源码。归档之后的 HTTP 分片接收改动另行验证。全量复验会核实这 143 份记录后再使用，统计时只计一次。

## 2026-12-29 逐例清理临时编译目录

[运行工具](../tools/check_xrt_sample_runs.py) · [Windows 901 第二版验证](../dev/release-materials/provenance/xrt-samples-report-only-20261229.json)

已有 `check_xrt_examples.py` 生成的组包目录时，可以只保留这次运行的汇总报告。下面的命令默认每包运行一个范例。把 `stage` 换成组包目录，`sample-results` 使用一个新目录。

```powershell
python tools/check_xrt_sample_runs.py --stage stage --out sample-results --jobs 1 --report-only
```

加上 `--reviewed` 可以运行该组包目录中所有已审核的离线和本机范例。每个范例的程序、输入清单和临时测试数据在该例结束时清除。输出目录只保留 `report.json`，包含运行结果和构建哈希。可以用 `--resume-from` 读取同一版本工具留下的有效检查点。只保留报告的运行不产生可供下次复用的检查点。

26 项测试通过，覆盖超时、意外中断和已有检查点保护。Windows 实跑 25 个入门范例和 9 个 XACME 范例，两组重叠 1 个。33 个不同程序均通过 JIT 和独立运行。两次输出目录均只剩汇总报告。

## 2026-12-29 按单字节分片复验 HTTP 响应

[分片检查工具](../tools/check_xhttp_fragments.py) · [27 个程序的运行记录](../dev/release-materials/provenance/xrt-http-fragments-20261229.json)

用已安装原生扩展的 SDK，运行当前源码树中的服务端范例。下面的命令只测 HTTPS 协议升级，去掉 `--case upgrade_echo_tls` 会运行全部 27 个适用范例。

```powershell
python tools/check_xhttp_fragments.py --xl path/to/xl.exe --out response-results --case upgrade_echo_tls
```

工具在临时副本中把每次接收 HTTP 响应的长度改成 1 字节。升级后读取回显的长度保持不变。相对前一批 25 个程序，增加了流式上传和含零字节的固定长度响应。27 个程序逐个通过检查、JIT 和独立运行。6 项单元测试验证读取位置、辅助文件、范围选择、成功和失败时的清理。完成后 `response-results` 中只有 `report.json`。

## 2026-12-29 XIMAP 分段命令退出顺序

[分段命令范例](../lib/bindings/ximap/examples/exchange_local_parts.xl) · [对照与复验](../dev/release-materials/provenance/xrt-imap-completion-20261229.json)

Linux 分批运行时，原独立程序打印了 `2 3`，随后在服务线程的联合断言处失败。客户端收到最后的确认时，教学服务器可能还在检查发送完成状态。现在先等服务线程结束并核对退出码，再调用 `client.abort()`，客户端引用仍在 `finally` 中释放。线程超时、等待结果和退出码分别断言。

在 Windows 测试副本中把最后一次发送检查推迟 400 毫秒。旧顺序 8 次都在输出后失败，新顺序 12 次全部通过，服务端每次都确认发送完成。正式范例未加延时，通过了类型检查、JIT 和首次独立运行，随后又连续独立运行 48 次。Linux 新版在此只完成了输入预检。

## 2026-12-29 验证目录与历史记录

根据 [仓库约定](../AGENTS.md)，在主线上分批提交。每次编译或验证使用本批独占的临时目录，运行结束立即清理，失败也清理。验收摘要、原始记录和交付包保存在临时目录之外。

本轮按验收清单核对并清理了 20 批 Windows 范例的生成文件，覆盖 17,796 次范例验证。各批只留下原来的 `report.json`，哈希均与归档一致。17,040 个用例目录和 20 组测试夹具的已计量占用合计 14.29 GiB。此前清理的 736 个目录未计入容量。跳过了共享重定向目录。

旧 IDE 验证目录 `build/xrt25/ssh19` 已移除。其 4 份报告和 291 份日志等记录已按字节复核，保存在外部材料 `lsp712/records1`。查看[清理与归档记录](../dev/release-materials/provenance/xrt-verification-storage-20261229.json)中的 `moved.records` 可按旧路径和 SHA-256 找到新位置，原验收单保持不变。

## 2026-12-29 XHTTP-Client 短读与二进制请求

[本地教学服务器](../lib/bindings/xhttp-client/examples/fixtures/http_peer.xl) · [复现与回归记录](../dev/release-materials/provenance/xrt-client-requests-20261229.json)

TCP 每次实际返回的字节数可能小于请求值。原教学服务器最多读 64 次，逐字节接收 `send_binary_methods` 时会提前断开，客户端报告 `HTTP response ended before completion`。现在按实际收到的字节数扣减 8192 字节的预算，每次读取至多 128 字节。另有 11 个范例改为直接在缓冲区查找字节标记，接收过程中无需反复转成文本。

Windows 上 18 个相关范例通过常规检查、JIT 和独立运行。下面的命令会让 17 个读取请求的教学服务器每次最多接收 1 字节，包括共用接收函数的 5 例。17 例的输出和静态库哈希均与常规运行一致。只等待线程结束的 `retain_client_policy` 不参与短读测试。每例运行后删除临时文件，整批保留一份报告。

```powershell
python tools/check_xhttp_fragments.py --package xhttp-client --xl path/to/xl.exe --out request-results
```

省略 `--package` 仍测试服务端范例。已复核 27 份服务端测试输入与上批哈希一致。

## 2026-12-29 POP3 与 SMTP 主动中止连接

[撤销邮件删除](../lib/bindings/xpop3/examples/reset_local_mailbox.xl) · [取消 SMTP 认证](../lib/bindings/xsmtp/examples/cancel_local_auth.xl) · [复验记录](../dev/release-materials/provenance/xrt-mail-abort-20261229.json)

教学服务器发完最后一条回复，还要确认发送队列已排空。现在两个范例都在 `client.abort()` 前等待服务线程结束，分别检查超时、等待结果和退出码。撤销删除的范例仍然直接中止事务，并在断开后读取之前保存的回复。

Windows 测试副本将最后一次发送完成检查推迟 400 毫秒。两个旧范例各执行 4 次，均在打印正确结果后断言失败。修改后各 8 次均通过。正式源码没有延时，分别通过检查、JIT 和独立运行，之后各连续运行 12 次。另选 3 个使用 `close()` 的邮件范例做对照，原顺序在相同延时下均通过 4 次，保留其原有代码。

## 2026-12-29 Windows 901 第二版的迁移验证

[升级工具](../tools/check_xrt_upgrade.py) · [两次迁移、输入变化与清理记录](../dev/release-materials/provenance/xrt-upgrade901-r2-20261229.json)

首次隔离升级将 218 个包更新为 224 个，退役 11 个、替换 8 个、新增 17 个，并迁移 3 个依赖包。重复升级替换 25 个包，保留 2,850 节课程的全部 3,103 个文件。两条路径分别保留其余 196 个包。

两次各运行 48 节 XRT 课程、9 节依赖课程，均通过。相对第一版，24 个静态库有变化，所选课程中有 54 节链接了变化的库。源码与输出都与第一版一致。还验证了 25 包联合导入、69 个运行时符号、4 对 MQTT 与 Redis 程序、6 个 HTTP 应用和 4 个 HTTP C 接口程序。每个 C 接口程序运行 5 次。41 项工具测试通过。

首次验收期间，原目录的 `ical`、`vcard` 被并行更新，导致退出时的原目录检查失败。按原哈希重建输入后，升级报告和被测目录均完整复现。用新输入另做目录对照也保留了这两项更新，25 个目标包与被测版本一致。验证副本已清理。默认安装未改动，原有 `xge_shape_ex` 和 `_xge_native` 的 ABI 差异仍需处理。此记录针对归档的第二版，后续范例修复单独复验。

## 2026-12-29 Windows 901 第二版的 242 组性能对照

[交互报告](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/metrics827/offline10/xrt25-windows.html) · [逐组测量与复验记录](../dev/release-materials/provenance/xrt-bench-901-r2-20261229.json) · [第一版](#2026-12-29-windows-901-版的-242-组性能对照)

在第二版上用同一套 59 个测试程序重复测量。每组交替启动 7 对 C 与 xlang 独立进程，每个进程记录首次调用和后续 128 次操作，共 3,388 个进程。已逐条复算时间和 XRT 内存计数。旧版及本版的测量均早于本轮 HTTP 和邮件范例的后续修订。

- 169 组热调用的分配与重分配中位数与 C 一致，73 组较高。首次与热调用的每一对都一致的仍是 167 组。
- 两版之间只有 XWS-Server 的 4 组回环分派发生分配中位数变化。静态和动态链接的 `dispatch` 两组各有 6 对热调用计数不同，即使中位数相同也不能认定为零开销。
- 44 项工具测试通过。已核对 73 条相关用法、桌面及 320、360、412 像素宽度的页面。原始样本与逐组报告归档后，已删除测试程序和库副本。

## 2026-12-29 性能测试逐程序清理与复验

[性能工具](../tools/check_xrt_bench.py) · [归档与复验记录](../dev/release-materials/provenance/xrt-bench-records-20261229.json)

新测试每次只保留一个驱动的编译目录。核对可执行文件、动态库副本、编译输入与测量结果后立即删除该目录，再构建下一个驱动。中途失败也会清理临时目录。结果目录默认只含 `report.json` 和 `records.zip`。压缩包保存编译输入、逐组报告及原始样本。

```powershell
python tools/check_xrt_bench.py --xl $xl --out $results --package xjwt --pairs 7 --warm 128
python tools/check_xrt_bench.py --xl $xl --out $results --package xjwt --pairs 7 --warm 128 --verify-only
```

复验使用相同的 SDK、源码和参数。如果原目录已清理，可以在[新目录中复验压缩记录](#2026-12-29-清理编译目录后复验性能记录)。新版先查压缩包哈希，再逐组重算结果，对照编译记录中的程序哈希。已删除的程序无法再次验算其文件内容。旧格式的完整目录仍按原规则核对可执行文件及库副本。

48 项工具测试通过，包括多驱动中断和样本修改。Windows 实测覆盖常驻、静态和动态链接的 13 个驱动、34 组场景，重放产生的分配报告和 HTML 均与首次结果逐字节相同。两版 901 包的 242 组历史对照均已用新版格式复算，原始总表保持不变。两份可重放目录见记录中的 `archives`。

## 2026-12-29 Windows 与 Linux 范例源码的换行核对

[范例检查器](../tools/check_xrt_examples.py) · [测试和输入记录](../dev/release-materials/provenance/xrt-example-newlines-20261229.json)

比较安装包和仓库中的范例时，检查器现在对两侧的 CRLF 都转换为 LF。过去只有仓库一侧执行了转换，导致检出方式变化后，内容相同的 `follow_redirect.xl` 被误报为过期。单独的回车、字节顺序标记、末尾换行和正文的变化仍会被检出。归档清单和编译输入继续对实际字节计算 SHA-256。

在第二版的 913 个范例及辅助文件中替换 41 个已修改文件后，25 个包均通过源码核对。其中 403 个文件会触发原检查器的单向换行问题。范例检查、归档和运行工具共 51 项测试通过。

## 2026-12-29 Linux 899 版首批六包完整运行

[程序清单与核对记录](../dev/release-materials/provenance/xrt-linux899-six-20261229.json) · [此前的 40 个程序](../dev/release-materials/provenance/xrt-linux899-starters-20261229.json)

Linux x86-64 虚拟机完成 XSSH 146 例、XMAIL 30 例、XHTTP-Policy 25 例、XCRON 12 例、XWS-Client 和 XWS-Server 各 8 例。共 229 个程序，逐个验证 JIT、独立编译与运行，核对编译输入、程序文件和对应静态库的哈希。全部输出与同版 Windows 一致。两侧 911 份范例及辅助源码也逐字节一致。

这批和同一安装输入的前 40 个程序重叠 11 例，去重后共 258 例。重复的 11 例运行结果一致，独立程序哈希均有差异。此处只计入 899 版。已清理本批虚拟机的临时启动镜像，保留原始运行记录。

## 2026-12-29 范例运行默认清理

[批量运行工具](../tools/check_xrt_sample_runs.py) · [默认与续验模式的验证](../dev/release-materials/provenance/xrt-sample-cleanup-default-20261229.json)

命令行和 Python 的 `run_samples` 现在默认逐例清理。以下命令在每个程序结束时删除它的编译目录。结果目录只保留 `report.json`，其中记录预期检查、实际输出及构建文件的哈希。原来的 `--report-only` 写法仍有效。

```powershell
python tools/check_xrt_sample_runs.py --stage stage --out sample-results --reviewed
```

只有还要复核原始编译文件时才指定 `--keep-checkpoints`，把这次输出放在临时目录中。下一步用 `--resume-from` 指向它，复核结束后立即清理临时目录。读取旧检查点不会修改其内容，也不会把旧程序复制到报告目录。

61 项工具测试通过。Windows 实测 XJWT 默认清理，XHTTP-Policy 生成临时检查点后复用一次。两次正式输出目录都只含报告，续验临时目录已经删除。

## 2026-12-29 XMQTT 返回缓冲区的成本

[对照记录与复现输入](../dev/release-materials/provenance/xrt-mqtt-buffer-paths-20261229.json) · [复用发送缓冲区](../lib/bindings/xmqtt/examples/reuse_publish_frame.xl) · [复用接收缓冲区](../lib/bindings/xmqtt/examples/copy_publish_payload.xl)

Windows 901 第二版静态库，三字节载荷含一个零字节。分别执行 1 次和 64 次，拆分实验各启 3 个进程。表中是每次操作的 XRT 内存分配次数，重分配均为 0。

| 操作 | 局部使用 | 经普通函数返回 |
| --- | ---: | ---: |
| 创建空 Buffer | 1 | 11 |
| 创建 Buffer 并调整到 3 字节 | 2 | 12 |

单独调用原生构造并销毁 PUBLISH 帧或载荷均为 2 次。公开的 `publishFrame` 为 14 次，`payloadBytes` 为 12 次。生成的 C 代码显示，函数返回缓冲区时还需要创建托管对象。将新建的局部缓冲区交给 `payloadInto` 也测得 12 次。若频繁收发，建议在循环外分配一次并复用。

改用字符串视图、展开辅助函数、先测长再写入等五种临时改法均未降低公开调用的分配次数。只测了成功路径，未采纳这些改法。此记录不用于判定运行时间或全部分配的来源。

## 2026-12-29 默认摘要提示与压缩消息回复

[两例的编译输入、调用计数与目录检查](../dev/release-materials/provenance/xrt-guided-compression-20261229.json)

- [XLLM-Session 预览摘要提示](../lib/bindings/xllm-session/examples/compact_with_defaults.xl)复用默认提示并追加归档要求。核对最近一轮未被纳入摘要，放弃计划后四条消息仍在。无需模型服务。
- [XWS 回复压缩消息](../lib/bindings/xws/examples/reply_compressed.xl)在收到本机请求时依次发送编号、二进制样本、单位和结束标记。对端沿用协商的解压方向，检查帧标志和每条内容。

两例通过 Windows 901 第二版工具链的检查、JIT、静态编译和独立执行，每个程序又运行 10 次。用 900 版带计数器的动态库复测，确认调用了默认压缩策略入口以及 4 个 WebSocket 压缩发送入口。它们在此前的 900 版统计中只由契约测试命中。XWS 的 TLS 接管仍未在这两例中运行。

把两例加入第三版目录副本，25 包共 903 个独立程序、12 个辅助文件。核对了程序清单、预期输出、跨文件引用、指南和包说明，另通过 59 项工具测试。计数属于源码目录，已归档的 901 版未修改。

## 2026-12-29 XWS-Server 通过 TLS 升级并读取首帧

[WSS 回环范例](../lib/bindings/xws-server/examples/upgrade_over_tls.xl) · [编译及调用记录](../dev/release-materials/provenance/xrt-secure-upgrade-20261229.json)

复用 XHTTP-Server 的本机教学身份。客户端连接回环地址并验证 `localhost`，服务端先核对 TLS 协商的 HTTP/1.1，再选用 `alerts.v1`。升级后检查连接仍使用 TLS，并在对端读取第一条文本消息。输出 `101 alerts.v1 online`。

Windows 上通过类型检查、JIT、静态编译和运行，独立程序又运行 10 次。动态计数确认调用了 `xrtWsConnAttachTls`。合并前一例的记录，900 版范例当时未命中的五个 XWS 原生函数都有新增范例的执行记录。这里包含库内调用。25 包源码目录已有 904 个独立程序和 12 个辅助文件。目录与文档相关的 38 项测试通过。已归档的 901 版不含本例。

## 2026-12-29 Windows 901 第三版试用包

[本地 Windows x64 压缩包](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/release895/archive3/xlang-xrt25-windows-x64-901-r3.zip) · [离线范例手册](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/release895/archive3/xrt25-901.html) · [归档与运行记录](../dev/release-materials/provenance/xrt-trial901-r3-20261229.json)

在同一个新目录解压完整包，进入解压后的 SDK 根目录。以下命令运行本机 HTTP 和 IMAP 范例。

```powershell
./xl.exe run extlibs/xhttp-client/examples/follow_redirect.xl
./xl.exe run extlibs/ximap/examples/exchange_local_parts.xl
```

第三版保留第二版的工具链和原生库。更新了 40 个程序和 1 个辅助文件，另有 6 个程序依赖这个辅助文件。改动集中在 HTTP 短读、流式传输和邮件连接关闭顺序。逐项核对 1,986 个归档文件，第三版与第二版的差异仅含上述 41 个源码文件、总说明和离线手册。

- 重新检查 47 个源码文件和 25 包联合导入。另 866 个文件的类型检查沿用输入字节相同的第二版记录。
- 实际运行 46 个受影响程序和 25 个起步程序，重叠 1 个。去重后 70 个程序全部通过 JIT、静态编译及独立执行。
- 其中 11 个多文件程序另外从手册中提取源码包运行。编译依赖和输出与安装目录一致。全部临时解压、编译目录均已删除。

压缩包 SHA-256 为 `8dbb8f3156b154fd22472e8a32af5177d6324295a9fc5e646aff7e606ef49d1b`。此版含 901 个独立程序和 12 个辅助文件，未包含之后增加的三个教学程序，也未覆盖本机默认运行目录。

## 2026-12-29 Linux 899 版第二批六包运行

[分程序结果与两处失败](../dev/release-materials/provenance/xrt-linux899-group2-20261229.json) · [前一批](../dev/release-materials/provenance/xrt-linux899-six-20261229.json)

本批 221 个程序中 219 个通过，两处失败，整批退出码为 1。逐项回读编译记录，核对源码、静态库、独立程序及输出。通过的 XHTTP 100 例、XMQTT 47 例、XIMAP 28 例、XRPC 21 例、XPOP3 13 例和 XJWT 10 例均与同版 Windows 的 JIT、独立程序输出一致。与此前起步组重叠 11 例。三组去重后，899 版已有 466 个独立程序在 Linux 通过。

两处断言均在独立程序运行时失败。旧版 XMQTT 的 `forward_a_local_mqtt_message.xl` 第 60 行检查转发计数，旧版 XIMAP 的 `exchange_local_parts.xl` 第 80 行检查连接收尾。后续源码的对应修改见[等待转发计数](#2026-12-29-xmqtt-等待转发计数更新)和[分段命令退出顺序](#2026-12-29-ximap-分段命令退出顺序)。新版复验单列。已删除本批启动镜像和临时输入树，保留原始日志及文件摘要。

## 2026-12-29 Windows 904 试用包

[本地 Windows x64 压缩包](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/release945/trial2/xlang-xrt25-windows-x64-904.zip) · [离线手册](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/release945/trial2/xrt25-904.html) · [验收记录](../dev/release-materials/provenance/xrt-trial904-20261229.json)

本版在 901 第三版基础上加入三个教学程序，更新八份说明文件并重建手册。共 904 个独立程序，112 个需要配套文件。手册提供带完整相对目录的源码 ZIP。解压 SDK 后可从根目录运行以下命令。

```powershell
./xl.exe run extlibs/xllm-session/examples/compact_with_defaults.xl
./xl.exe run extlibs/xws/examples/reply_compressed.xl
./xl.exe run extlibs/xws-server/examples/upgrade_over_tls.xl
```

- 原接口目录因三份包说明变化未通过校验。重新生成并检查 25 包的 16,314 条公开声明，逐条核对标识、名称和签名，均与第二版接口目录一致。
- 重新检查 3 个新增程序和联合导入。其余 913 个源码文件与第三版逐字节一致，沿用第三版记录。
- 复核归档内全部 1,989 个文件。解压后运行 25 个起步程序及 3 个新程序，再解压手册中 3 份多文件源码 ZIP 分别运行。全部通过检查、JIT、静态编译和独立执行。下载版与安装版输出和链接依赖一致。

压缩包 SHA-256 为 `3fff3b5b6df81fc5f1c3ebdaa0e90a91fb79ba329878cb73b2d7c973ab73c365`。已清理编译与解压目录，未替换本机默认运行目录。这里没有对 904 个程序全部重跑。

## 2026-12-29 XHTTP-Client 暂停和恢复下载

[回环下载范例](../lib/bindings/xhttp-client/examples/pause_download.xl) · [分段运行及原生计数](../dev/release-materials/provenance/xrt-pause-download-20261229.json)

收到第一段正文后，回调暂停读取并通知调用线程。服务端发出其余数据。调用线程检查请求尚未完成，再恢复读取。程序按顺序拼接六个字节并输出 `resumed 6 abcdef`。回调次数取决于传输分片。

Windows 常规版按 3 加 3 字节发送正文，第二次验证调整为 1 加 5 字节，并限制本地服务端每次只读一个请求字节。两版均通过类型检查、JIT、静态编译和独立执行，各额外运行 10 次。动态计数确认调用了 GET 提交、请求快照、暂停状态、恢复读取和请求状态查询。共 45 项工具测试通过。源码目录已有 905 个独立程序，904 试用包不含本例。

## 2026-12-29 Windows 900 版完整运行

[25 包逐包结果](../dev/release-materials/provenance/xrt-runs900-sync-20261229.json) · [新增的作用域请求](../lib/bindings/xhttp-client/examples/scoped_request.xl)

Windows 900 版的 900 个独立程序全部通过 JIT、静态编译和独立执行。核对 900 份构建记录、程序哈希、预期输出和离线手册。与 899b 版共有的 899 个程序源码和输出全部一致。新增程序先提交请求，等调用回调返回后再发送响应，输出 `after scope 204`。

复验后删除了这 900 个程序各自的工作目录，实测释放约 685 MiB 的已分配空间。运行结果目录只保留 `report.json`。结论限此版，后续版本按各自的运行记录统计。

## 2026-12-29 XHTTP-Client 流式下载分段回归

[测试源码](../lib/bindings/xhttp-client/test/call_contract.xl) · [Windows 记录](../dev/release-materials/provenance/xrt-http-call-splits-20261229.json)

旧测试假定两次写入对应两次回调且每次恰好 3 字节。把相同正文改为 1＋5 字节发送，JIT 和独立程序都在完成回调中报断言错误。修订后按顺序复制并累积每个非空片段，检查首段触发暂停、恢复后收到完整的 `abcdef`、保留的副本可读、借用视图已过期。每次都覆盖 1＋5、3＋3 和 5＋1 三种写入方式。

常规模式和服务端逐字节读取请求的变体均通过 Windows 类型检查、JIT、静态构建和独立运行，各额外执行独立程序 6 次。三个临时工作目录均已删除。本次只改变测试和对应的包摘要，Linux 复验另计。

## 2026-12-29 XHTTP-Client 在新连接上使用 HTTPS 会话票据

[三次回环请求](../lib/bindings/xhttp-client/examples/resume_https.xl) · [分组记录与原生调用](../dev/release-materials/provenance/xrt-https-ticket-20261229.json)

服务端使用课程教学身份，客户端验证 `localhost`。设置 `Pool.MaxIdle = 0`，逐次检查连接未复用。第一次缓存一张票据，第二次客户端命中缓存且服务端收到一次票据查询。清空缓存后第三次请求没有再查旧票据，并缓存新票据。输出 `ticket hits 1 cleared 1`。

在这套 Windows 运行库中，首次回复带有 `Connection: close` 时未缓存票据。省略该字段时保存一张。空闲连接上限为 0 或 1 时分别复核了这两种响应。范例用连接池配置确保每次建立新连接。

类型检查、JIT、静态构建和独立运行通过，另重复运行 10 次。动态计数观察到 3 次 `xrtHttp1CallTls` 调用、4 次票据统计读取和 1 次清空。离线指南校验涵盖 906 个独立程序和 12 个辅助文件，64 项工具测试通过。Linux 和新版打包另计。

## 2026-12-29 XWORK 从本机目录加载和恢复工具

[完整程序](../lib/bindings/xwork/examples/mcp_local_catalog.xl) · [练习说明](../lib/bindings/xwork/README.md#管理-mcp-服务) · [Windows 运行记录](../dev/release-materials/provenance/xrt-work-local-catalog-20261229.json)

代理只允许访问本机书目服务。按远端工具名找到选择记录，卸载后使用保存的记录恢复只读工具，再按调用名查回并核对定义摘要。最后读取书目资源列表。输出 `library count restored 1`。不连接外部服务，不执行模型或工具。

带日志的副本依次收到 `server/discover`、`tools/list`、`tools/list`、`resources/list`。动态原生计数确认刷新目录、读取资源、按两种名称查找选择、加载和恢复六个入口均执行一次。此前 900 版中，这六项只在测试中有调用记录。

Windows 类型检查、JIT、静态构建和独立运行通过，独立程序额外运行 4 次。核对六包的链接输入。主线指南校验覆盖 907 个独立程序和 12 个辅助文件，其中 XWORK 有 93 个独立程序。工具测试通过 84 项。Linux 执行和打包另计。

## 2026-12-29 XWORK 用标准输入输出调用本机工具

[客户端与服务端](../lib/bindings/xwork/examples/mcp_stdio_count.xl) · [Windows 运行和协议检查](../dev/release-materials/provenance/xrt-work-stdio-count-20261229.json)

一份程序分别充当客户端和书目服务。JIT 模式由当前命令行工具运行同一份源码，独立程序启动自身。客户端连接、读取工具清单并调用 `count`，输出 `three books`。两个进程通过标准输入输出交换 JSON-RPC 消息，无需模型、网络或额外脚本。

类型检查、JIT、静态构建和独立运行通过，独立程序额外运行 4 次。在路径含空格的副本中再次运行，并直接向服务端分段写入初始化、通知、目录查询和两次调用。四行回复匹配字符串与数字请求编号，通知没有多余回复。关闭输入后子进程正常退出。

动态计数观察到 `xworkMcpClientConnect`、`xworkMcpClientRefreshTools` 和 `xworkMcpClientCallTool`。连同[本机 HTTP 目录](#2026-12-29-xwork-从本机目录加载和恢复工具)，覆盖了 900 版中仅测试调用的 9 个 XWORK 入口。计数只证明执行到这些入口。主线指南校验覆盖 908 个程序和 12 个辅助文件。工具测试通过 84 项。Linux 和打包另计。

## 2026-12-29 Windows 901 第二版完整运行

[25 包逐包结果](../dev/release-materials/provenance/xrt-runs901-r2-20261229.json) · [同版归档](#2026-12-29-windows-901-第二版的归档与验收) · [同版性能对照](#2026-12-29-windows-901-第二版的-242-组性能对照)

25 个包的 901 个独立程序均通过 JIT、静态编译和独立运行。此次新执行 758 个。其余 143 个使用此前在同一套安装文件上取得的结果，再次核对工具、源文件、构建记录和产物。全部 901 个程序的 JIT 与独立输出一致，也和离线手册及预期输出一致。

与 900 版相比，工具链变化为 `xlc.dll`。三个 XCRON 范例和一个 MQTT 范例修改了源码，新增了复用调度回调的范例。共有的 900 个程序输出全部相同。新增程序输出 `ticks 1`。

复验结束后删除了两批合计 901 个程序工作目录，实测释放约 685 MiB。运行结果目录各保留一份 JSON 报告。此结论限 Windows 901 第二版，主线新增程序和 Linux 另行记录。

## 2026-12-29 XHTTP-Server 按请求路径分发

[Windows 验收记录](../dev/release-materials/provenance/xrt-http-route-bytes-20261229.json) · [检查外部路径](../lib/bindings/xhttp-server/examples/route_input.xl)

`HttpRouter` 和 `HttpRouteTable<T>` 增加 `tryProbe`、`tryProbeBytes`、`tryVisit`、`tryVisitBytes`。原始请求路径无需先转成字符串，也无需复制已登记的方法和模板。非法路径返回错误状态。未冻结、非法方法、内存不足及访问函数抛错仍按异常处理。这八个方法使用同一项 XRT 路由匹配能力，原生函数覆盖数不变。

Windows 已通过 76 项工具测试、4 个契约和 3 个范例。7 个程序均通过类型检查、JIT、静态构建、独立运行和 4 次复跑。检查包括 HEAD 回退、容量不足、404、405、回调中关闭路由表和捕获视图过期。

单独运行 `route_bytes` 对照，每项 9 对样本，每轮热态 128 次。两边所有冷、热样本的 XRT 分配及重分配计数均为零。热态单次耗时中位数如下。

| 操作 | 手写 C（微秒） | xlang（微秒） |
|---|---:|---:|
| 预查 | 0.150 | 0.691 |
| 读取参数并分发 | 0.266 | 2.745 |

测量时机器有其他任务运行。计数未覆盖其他分配机制，耗时仍有差距。此专项与既有 242 组报告分开统计。Windows 908 试用包早于本次更新，Linux 复验另记。

## 2026-12-29 XHTTP 编辑上传草稿

[独立范例](../lib/bindings/xhttp/examples/edit_upload_draft.xl) · [Windows 验收记录](../dev/release-materials/provenance/xrt-http-upload-draft-20261229.json)

在五个字段的表单副本中合并同名标签，删除内部备注，替换版本和附件。关闭草稿和副本后，从请求正文重新解析表单，核对文件名、媒体类型和含零字节的三字节内容。全程在本地执行，输出 `draft 5 fields` 和 `upload data.bin 3`。

Windows 类型检查、JIT、静态构建、独立运行和 4 次复跑通过。64 项工具测试通过。主线目录有 909 个独立程序和 12 个辅助文件。插桩记录到 11 个在 900 版范例中未执行的 XRT 函数，包含内部调用。Windows 908 版归档未包含此例，Linux 结果另记。

## 2026-12-29 XHTTP 语言协商的两种选择

[选择响应语言](../lib/bindings/xhttp/examples/choose_response_language.xl) · [Windows 验收记录](../dev/release-materials/provenance/xrt-http-language-choice-20261229.json)

请求首选 `zh-Hant-TW`，其次是 `en`。服务端提供 `en` 和 `zh-Hant`。范例在同一份请求上核对两种结果。基本过滤选择 `en`，查找回退选择 `zh-Hant`。最终仍发送后者和 `Vary: Accept-Language`。

Windows 新旧程序的输出逐字节相同。类型检查、JIT、静态构建、独立运行、4 次复跑及 64 项工具测试通过。插桩记录到 7 个此前在 900 版范例中未执行的 XRT 函数，包含内部调用。主线范例总数不变。Linux 结果另记。

## 2026-12-29 Linux 899 版第三批七包运行

[本批验收记录](../dev/release-materials/provenance/xrt-linux899-group3-20261229.json) · [第二批](../dev/release-materials/provenance/xrt-linux899-group2-20261229.json)

XWORK 92 个、XHTTP-Server 51 个、XRUDP 35 个、XHTTP-Client 19 个、XWS 14 个、XACME 9 个和 XWS-Group 8 个程序共 228 个，全部通过 JIT、静态构建和独立运行。逐个复核编译记录、源码、独立程序与原生依赖，输出均与同版 Windows 一致。

其中 10 个与起步组重叠，去重后 Linux 899 版累计通过 684 个。重跑的 10 个程序输出相同，独立程序文件摘要均与起步组不同。此处仅验证运行结果。已回收临时启动镜像及本批输入树。前一批的两处失败及后续版本另行跟踪。

## 2026-12-29 Windows 908 试用包

[下载 Windows x64 ZIP](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/bundle1006/trial1/xlang-xrt25-windows-x64-908.zip) · [离线手册](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/bundle1006/trial1/xrt25-908.html) · [验收记录](../dev/release-materials/provenance/xrt-trial908-20261229.json)

25 个包共 908 个独立程序、12 个辅助文件。其中 114 个程序需要多个源文件。新增默认摘要、压缩消息、TLS 升级、暂停下载、HTTPS 票据缓存、MCP 本机目录和标准输入输出调用 7 例。

以 901 第三版为基准，新增 7 份源码，更新离线手册和 12 份说明文件。逐项复查 1,993 个归档文件和 16,314 个扩展接口条目。新增源码及联合导入重新检查，其余 913 个文件沿用相同内容的检查结果。

从解压后的 SDK 运行每包首例与 7 个新增程序，另从手册下载并独立执行新增的 7 份源码包。共 39 次类型检查、JIT、静态构建和独立运行，全部通过。完整运行结果另行核对。未写入默认运行目录。

## 2026-12-29 XHTTP-Client 保留请求副本

[回环范例](../lib/bindings/xhttp-client/examples/keep_request_snapshot.xl) · [Windows 验收记录](../dev/release-materials/provenance/xrt-client-request-snapshot-20261229.json)

用完成回调提交 GET 和二进制 PUT。在请求执行期间取得独立副本，用本机对端核对请求方法、目标和正文。关闭原调用句柄后，从副本读出请求信息，核对包含零字节的内容。输出 `GET /readings` 和 `PUT /readings 3`。

Windows 类型检查、JIT、静态构建、独立运行、4 次复跑和 64 项工具测试通过。插桩确认直接提交 GET、发送字节、查询状态和复制请求共四个此前在 900 版范例里未执行的接口。主线共 910 个程序和 12 个辅助文件。本例复用已有的回环对端，早期归档不含本例。

## 2026-12-29 XHTTP-Client 用已有请求订阅事件

[传感器订阅](../lib/bindings/xhttp-client/examples/receive_sse_over_loopback.xl) · [Windows 验收记录](../dev/release-materials/provenance/xrt-client-sse-request-20261229.json)

在 GET 请求的 `X-Sensor` 字段中指定 `desk-7`，交给 `SseSession.connectRequest` 后关闭原请求。本机对端用 HTTP 解析器分段接收并核对字段。客户端读到一条消息后停止订阅，确认会话已关闭。新旧程序输出均为 `reading 21.5 7`。

Windows 类型检查、JIT、静态构建、独立运行、4 次复跑及 64 项工具测试通过。插桩确认 `xrtHttpSseConnectRequest` 和 `xrtHttpSseClientState` 各执行一次。主线范例总数不变。Linux 复验另记。

## 2026-12-29 HTTP 升级后的分段读写

[TCP 移交范例](../lib/bindings/xhttp-client/examples/upgrade_tcp_over_loopback.xl) · [Windows 验收记录](../dev/release-materials/provenance/xrt-client-upgrade-fragments-20261229.json)

旧测试要求 HTTP 101 响应结束时正好缓冲了三个协议字节。先发送响应头，等连接移交后再发送数据，旧检查在 JIT 和独立程序中都会失败。TCP 范例现先读取 R，再由对端发送 AW。输出 `buffered 3` 表示应用已拼齐三个字节。

测试覆盖 TCP 和 TLS，各自通过 Future 和回调接管连接，并分别验证随响应发送和移交后分段发送。每次只读一个确认字节。升级、资源借用、失败回滚三个契约和 TCP 范例均通过类型检查、JIT、静态构建、独立运行及 5 次复跑。

上一批 SSE 的工具测试读取了旧目录。此次直接从候选目录运行 64 项工具测试，修正了 SSE 读取上限的命名。SSE、TCP 升级和请求副本均已在请求头每次只读取一个字节时通过 JIT 和独立运行。SSE 常规读取复验的输出也保持一致。

## 2026-12-29 XHTTP-Client 移交 TLS 连接

[回环范例](../lib/bindings/xhttp-client/examples/upgrade_tls_over_loopback.xl) · [Windows 验收记录](../dev/release-materials/provenance/xrt-client-upgrade-tls-20261229.json)

本机服务端回复 HTTP 101，客户端先借用视图，再调用 `takeTls()` 接管连接。再次取用会返回空值。关闭 HTTP 结果与 Future 后，客户端从这条 TLS 连接读取数值 21，发回确认字节。证书来自同级 XHTTP-Server 范例，仅供本机练习。

Windows 上已通过类型检查、JIT、静态构建、独立运行、4 次复跑和 64 项工具测试。插桩记录到 900 版范例未执行的四个入口，分别用于创建 TLS 客户端、取得底层 HTTP/1 TLS 连接、借用及接管结果中的 TLS 流。主线有 911 个独立程序和 12 个辅助文件。Linux 及归档运行另行验收。

## 2026-12-29 跨目录的 HTTPS 分片测试

[验证工具](../tools/check_xhttp_fragments.py) · [Windows 验收记录](../dev/release-materials/provenance/xrt-client-tls-inputs-20261229.json)

客户端的两个 HTTPS 范例从同级服务端目录导入教学证书。分片测试现将这份源码按原相对路径复制到临时目录，核对编译器报告的文件路径和摘要。测试会拒绝未使用副本或摘要不符的结果。临时目录在成功和失败时都会回收。

将 HTTP 接收循环限制为每次一个字节后，HTTPS 会话复用、TLS 连接移交、请求副本以及 HTTPS 路由均通过类型检查、JIT、静态构建和独立运行。相关工具测试 65 项通过。

## 2026-12-29 归档与仓库范例对照

[归档检查工具](../tools/check_xrt_portable.py) · [验收记录](../dev/release-materials/provenance/xrt-archive-checkout-20261229.json)

为 ZIP 和 tar.gz 增加可选参数 `--example-checkout`，参数值为对应版本的 xlang 仓库根目录。核对与装包共用一份来源规则。工具检查每个范例和辅助文件的安装路径及内容，只统一 CRLF 和 LF 行尾，并报告逐包文件数与规范化摘要。静态库、动态库和编译器仍按原有清单逐字节核对。

Windows 909 版归档与提交 `74777fb15` 的 921 个范例源文件一致。改用 911 版主线时，检查指出旧归档缺少请求副本和 TLS 连接移交两个程序。共通过 85 项工具测试，包括同路径重名、缺少文件和辅助源码变化。

## 2026-12-29 Windows 909 试用包

[下载 Windows x64 ZIP](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/trial1034/trial1/xlang-xrt25-windows-x64-909.zip) · [离线手册](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/trial1034/trial1/xrt25-909.html) · [验收记录](../dev/release-materials/provenance/xrt-trial909-20261229.json)

25 个包共 909 个独立程序和 12 个辅助文件，其中 114 个程序使用多份源码。与 908 版相比，增加上传草稿范例，更新语言协商和路由输入示例。路由器和路由表共增加 8 个方法，扩展接口目录有 16,322 条记录。编译器和原生库保持不变。

已核对全部 1,994 个文件。相对 901 第三版，重做 8 个新增范例、2 个修改范例和联合导入的检查。安装包解压后运行每包首例和上述 10 例，再从手册下载这 10 例独立运行。45 次类型检查、JIT、静态构建和独立运行全部通过。

另按依赖关系复跑 XHTTP-Server 的 51 例及 XWS-Server 的 9 例，60 例的 JIT 和独立程序输出均符合预期。其中 4 例也在前述 35 个安装后运行的程序中。本版不含后续的请求副本及 TLS 移交范例。未改动默认运行目录。

## 2026-12-29 按请求选择是否重试

[回环范例](../lib/bindings/xhttp-client/examples/choose_retry_per_request.xl) · [Windows 验收记录](../dev/release-materials/provenance/xrt-client-retry-options-20261229.json)

为同一客户端配置一次重试机会。第一笔 GET 临时禁用重试，遇到 503 就返回，输出 `503 busy 0`。第二笔 GET 用 `HttpClient.retryOptionsDefault()` 复原调用选项中的重试设置。客户端再次收到 503，随后重试成功，输出 `200 ready 1`。末列是实际重试次数。

Windows 类型检查、JIT、静态构建、独立运行、4 次复跑和 65 项工具测试通过。插桩记录到一次 `xrtHttpRetryOptionsInit` 调用。主线共有 912 个独立程序和 12 个辅助文件。911 版试用包不含本例。Linux 运行另行验收。

## 2026-12-29 在中间件中检查单位

[回环范例](../lib/bindings/xhttp-server/examples/check_units_in_middleware.xl) · [Windows 验收记录](../dev/release-materials/provenance/xrt-server-unit-middleware-20261229.json)

同一路由接收三次 GET。中间件读出路径中的单位。未知单位直接回复 `400 unknown unit`。其余两次分别调用一次 `step.proceed()`，由路由处理函数回复 `200 20 C` 和 `200 68 F`。插桩确认注册一次、读取中间件数量和冻结状态各一次、进入下游两次。

Windows 类型检查、JIT、静态构建、独立运行、4 次复跑及 85 项工具测试通过。另从 911 版 SDK 分别运行本例和按请求重试范例，HTTP 接收循环每次只读一个字节时输出仍符合预期。这两份源码单独加入测试目录，未写回 911 版归档。主线共 913 个程序和 12 个辅助文件。Linux 另行验收。

## 2026-12-29 在 HTTP 最终响应之前发送预加载提示

[回环范例](../lib/bindings/xhttp-server/examples/send_early_hints.xl) · [Windows 验收记录](../dev/release-materials/provenance/xrt-server-early-hints-20261229.json)

服务端用 `inform` 发出带 Link 字段的 103 提示，然后用 `replyBody` 返回 200 和正文。客户端核对第一个响应头包含样式表地址、第二个响应的起点和正文的位置，依次输出 `103 /app.css` 和 `200 ready`。示例只检查提示，没有下载资源。

Windows 类型检查、JIT、静态构建、独立运行、4 次复跑和 85 项工具测试通过。另在 911 版 SDK 的临时副本中将接收上限设为每次 1 字节，JIT 和独立程序输出一致。插桩记录到临时回复和最终正文回复各一次。主线共 914 个程序和 12 个辅助文件。Linux 运行另行验收。

## 2026-12-29 XHTTP-Client 范例执行到的原生函数

[逐函数调用次数](../dev/release-materials/provenance/xrt-client-calls-all-20261229.json) · [客户端范例](../lib/bindings/xhttp-client/README.md)

在同一套 Windows x64 插桩环境中运行 25 个 XHTTP-Client 程序，包含 911 版中的 24 例和主线的单次请求重试范例。逐项核对源码、辅助文件和输出。包内声明清单中的 87 个原生函数均至少执行一次。900 版的记录中，范例执行到其中 70 个。

这里统计动态链接 JIT 运行时的原生函数进入次数，包含库内间接调用。某个函数被执行过，不能证明每个重载都有直接语言入口，也不能证明所有分支、平台和性能要求均已通过。

## 2026-12-29 核对 HTTP 服务端的调用路径

[检查说明](../lib/bindings/xhttp-server/README.md#检查语言入口到原生调用的路径) · [八个包的检查记录](../dev/release-materials/provenance/xrt-http-surface-routes-20261229.json)

服务端原有 141 个上游函数的分类与原生声明探测结果一致。文档同步到已有的 115 个已映射、15 个受限、3 个内部初始化和 8 个等价实现。本次没有新增映射。

静态检查会沿泛型路由表内部索引追踪调用，区分公开入口与私有转发。取得请求和保留请求引用分别核对。18 个辅助操作单列，不能代替主入口。HTTP 和 WebSocket 系列共核对 1,219 个函数名。98 项工具测试通过，另验证旧版计数会被拒绝。静态路径不代表运行时已执行。

## 2026-12-29 达到路由上限后检查原有索引

[路由容量范例](../lib/bindings/xhttp-server/examples/route_budget.xl) · [Windows 验收记录](../dev/release-materials/provenance/xrt-server-route-budget-20261229.json)

将注册上限设为两条。第三条路由被拒绝后，路由数量、节点数量和已用文本字节数保持不变。冻结后仍能查询到原有的静态路径。程序依次输出 `limit 2` 和 `latest 10`。`bytes` 只统计索引保留的方法、模板与静态边文本。

Windows 类型检查、JIT、静态编译、独立运行和 4 次复跑通过。插桩记录到冻结状态、路由数、节点数和文本字节数的查询。另有 85 项工具测试通过，主线目录共 915 个独立程序和 12 个辅助文件。Linux 运行另行验收。

## 2026-12-29 Windows 911 试用包

[下载 Windows x64 ZIP](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/trial1076/trial2/xlang-xrt25-windows-x64-911.zip) · [离线手册](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/trial1076/trial2/xrt25-911.html) · [验收记录](../dev/release-materials/provenance/xrt-trial911-20261229.json)

25 个包共 911 个独立程序和 12 个辅助文件，116 个程序使用多份源码。与 909 版相比，新增保留请求副本和移交 TLS 连接两个客户端范例，修改 TCP 升级与 SSE 接收逻辑，便于处理分段到达的响应。

已核对归档内全部 1,996 个文件。按源码清单从提交 `56455bb85` 读取 923 份范例和辅助文件，统一换行符后与包内逐一相符。相对 901 第三版，重查 10 个新增范例、4 个修改范例及联合导入。

解压后运行每包首例和上述 14 例，再从离线手册下载这 14 例单独运行。53 次类型检查、JIT、静态编译和独立运行均通过。本版不含后续的请求重试、中间件、预加载提示和路由容量范例。没有改动默认运行目录。

## 2026-12-29 比较三种原始响应的存储方式

[本机回环范例](../lib/bindings/xhttp-server/examples/choose_response_storage.xl) · [Windows 验收记录](../dev/release-materials/provenance/xrt-server-response-storage-20261229.json)

三条路径分别保留不可变字节、移交 `Buffer` 的存储和提交包含完整报文的 `HttpBody`。移交成功后，缓冲区的别名可以重新写入。客户端核对三次收到的完整报文，正文中间包含一个零字节。输出为 `ref take body`。

Windows 类型检查、JIT、独立编译、运行和 4 次复跑通过。插桩记录到三种提交入口各一次。在 911 版 SDK 的临时副本中将每次接收限制到 1 字节，JIT 和独立程序结果相同。另有 85 项工具测试通过。主线目录共 916 个独立程序和 12 个辅助文件，Linux 运行另行验收。

## 2026-12-29 从查询快照中按名称查找字段

[读取同名字段](../lib/bindings/xhttp/examples/find_snapshot_field.xl) · [接口说明](../lib/bindings/xhttp/README.md) · [Windows 验收记录](../dev/release-materials/provenance/xrt-query-reader-search-20261229.json)

`QueryParamsSnapshot.indexOf` 返回字段位置，`findValueInto` 将值写入已有缓冲区。两者都接受字符串和字节键，可以继续查找同名项，不移动顺序读取位置。示例查找两个 `tag`，空间不足时扩容重试，然后继续读取先前定位的 `page`。输出依次为 `red`、`green` 和 `page 1`。

Windows 通过 6 个程序的检查、JIT、独立构建及 24 次额外运行。新例、快照契约和分配失败测试另验源码包、静态和动态链接。137 项工具测试通过。主线 917 个程序和 12 个辅助文件，Linux 运行另行记录。

性能清单第 11 版在第 10 版的 242 组基础上新增 4 组。下表只列新测结果，每组 7 对，分别比较一次调用和预热后的 128 次循环。每轮命中两次、未命中一次，快照和缓冲区在计时前准备。28 对样本的首次和热循环均未记录 XRT 分配或重分配。耗时仍高于手写 C。

| 操作 | 链接 | C 热调用中位数（微秒） | xlang 热调用中位数（微秒） |
| --- | --- | ---: | ---: |
| 按字节键定位 | 静态 | 0.0781 | 1.2930 |
| 按字节键定位 | 动态 | 0.0781 | 1.3633 |
| 按文本键读值 | 静态 | 0.1273 | 7.8758 |
| 按文本键读值 | 动态 | 0.1273 | 7.6328 |

## 2026-12-29 Linux 899 版第四批六包运行

[本批验收记录](../dev/release-materials/provenance/xrt-linux899-group4-20261229.json) · [第三批](../dev/release-materials/provenance/xrt-linux899-group3-20261229.json)

XLLM-Session 71 个、XLLM 57 个、XREDIS 40 个、XTP 27 个、XSMTP 14 个和 XOAUTH2 12 个程序，共 221 个。全部通过 JIT、静态构建和独立运行。源码、原生归档和编译记录已核对，输出与同版 Windows 一致。临时启动镜像和输入树已回收。

本批 8 个程序与起步组重叠。四批覆盖全部 899 个程序，按名称去重后 897 个通过。第二批的 `ximap/exchange_local_parts` 和 `xmqtt/forward_a_local_mqtt_message` 在该版本未通过。后续修订的验证单独记录。

## 2026-12-29 Linux 上复用 XCRON 调度回调

[范例](../lib/bindings/xcron/examples/reuse_callback.xl) · [Linux 复核记录](../dev/release-materials/provenance/xrt-linux-cron-prepared-20261229.json)

在 Linux x86-64 虚拟机中重建 XCRON，核对 16 个语言入口及 6 组反向检查。回调复用、调度器、分配失败和教学范例通过自动、静态及动态模式的 JIT 与独立运行。另验原生接口不匹配时的拒绝行为。

静态和动态两组共享模块均执行两次回调验证且完成卸载。宿主最初要求卸载提示排在两次成功输出之后，实际提示出现在最前。重新核对原始记录时，要求三条输出内容及出现次数完全相符，顺序单独保留。原始记录与首次检查错误均保留。

两种链接共 16 组、每组 7 对，共 224 个进程。逐行重算首次与预热循环的分配及重分配，8 组逐对相同。复用已准备的回调时两侧均为 0，每次重新准备时 xlang 热循环每轮分配中位数为 5 次。该对照仅涵盖 XCRON，模拟环境中的耗时不能代表真机速度。

## 2026-12-29 XHTTP-Server 范例实际调用统计

Windows x64 下先对 54 个程序记录原生调用，再合入单独验证的[响应存储范例](../lib/bindings/xhttp-server/examples/choose_response_storage.xl)。后者新增引用、接管和正文对象三个响应入口。两组共 55 个程序，输出与预期一致。已对照 Windows 917 试用包清单核对 55 个程序和 2 个辅助文件。

141 个原生入口中实际观察到 111 个，包括 95 个已映射入口、13 个受限入口和 3 个内部入口。统计包含库内部产生的调用，不能据此推断用户可直接调用的接口数量或分支覆盖率。两组使用同一套原生计数器，响应存储范例使用加路由重载之前的绑定。[验收记录](../dev/release-materials/provenance/xrt-server-calls-55-20261229.json)列出没有观察到调用的 30 个入口及其静态分类。

## 2026-12-29 在 HTTP 请求中核对连接对端

[检查连接对端](../lib/bindings/xhttp-server/examples/inspect_peer.xl) · [Windows 验收记录](../dev/release-materials/provenance/xrt-server-peer-20261229.json)

服务用动态端口接受本机请求。在回调内通过连接找到服务，核对错误状态、监听端口和当前请求，再读取对端地址。客户端逐段接收报文，核对状态码和服务端返回的地址。输出为 `peer 127.0.0.1`。TCP 对端在反向代理环境中可能是代理服务器。

Windows 类型检查、JIT、静态编译、独立运行和 4 次复跑通过。使用 917 版 SDK 把单次读取限制为 1 字节后，JIT 与独立程序结果一致。86 项工具测试通过。与此前 55 个范例合计，实际观察到的原生入口由 111 个增至 118 个，包含内部调用。主线清单现有 918 个程序和 12 个辅助文件。Linux 运行另行验收。

## 2026-12-29 Windows 917 试用包

[下载 Windows x64 ZIP](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/trial1139/trial1/xlang-xrt25-windows-x64-917.zip) · [离线手册](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/trial1139/trial1/xrt25-917.html) · [验收记录](../dev/release-materials/provenance/xrt-trial917-20261229.json)

25 个包共 917 个独立程序和 12 个辅助文件，117 个程序使用多份源码。与 911 版相比，新增查询快照按名查找、按请求选择重试、中间件检查、预加载提示、路由容量和响应存储六个范例。手册和离线命令目录已同步更新。

已核对归档内全部 2,002 个文件。按源码清单从提交 `5fe3082d2` 读取 929 份范例和辅助文件，统一换行符后与包内逐一相符。相对 901 第三版，重查 16 个新增范例、4 个修改范例及联合导入。

解压后运行每包首例和上述 20 例，再从离线手册下载这 20 例单独运行。65 次类型检查、JIT、静态编译和独立运行均通过。本轮运行抽查未覆盖全部 917 个程序。默认运行目录保持原样。

## 2026-12-29 清理编译目录后复验性能记录

[性能工具](../tools/check_xrt_bench.py) · [复验记录](../dev/release-materials/provenance/xrt-bench-relocated-replay-20261229.json)

保留 `report.json`、`records.zip` 和原来的源码、SDK 两个根目录路径。两个目录已经清理时，取出相同版本的源码和 SDK，在新源码目录中运行以下命令。将 `$xl` 指向新 SDK 中的可执行文件，`$results` 指向保存这两个记录文件的目录。后两个参数依次为编译时的源码根目录和包含 `xl` 的 SDK 目录，均使用原绝对路径。

```powershell
python tools/check_xrt_bench.py --xl $xl --out $results --package xjwt --package xacme --pairs 2 --warm 16 --verify-only --recorded-roots $oldRepo $oldSdk
```

该选项用于同一平台的第 3 版压缩记录。SDK 在源码树内时优先匹配更具体的目录。工具核对输入哈希和采样记录，直接复算结果，已删除的执行文件只能核对采集时留下的哈希。复验不会重新编译或修改原始记录。

Windows 上实测 XACME 常驻模式和 XJWT 静态、动态模式共 8 组。删除原目录后换路径重新取出文件，复算的分配报告和 HTML 与原件逐字节相同。未指定路径映射以及修改公共计时模块的两次反向检查均被拒绝。53 项工具测试通过。

## 2026-12-29 Linux 路由参数嵌套访问

[Windows 对照](../dev/release-materials/provenance/xrt-http-nested-visits-20261229.json) · [Linux 验收记录](../dev/release-materials/provenance/xrt-linux-nested-routes-20261229.json)

在 Linux x64 虚拟机中复跑同一份路由契约和手册程序，JIT 与独立程序输出一致。手册程序用 HEAD 请求访问图书路由，嵌套读取编号，输出 `matched 10`。静态、动态两种共享模块都执行两次契约，再确认模块及选定提供库实际卸载。

两种链接方式各测直接分派、具名访问、嵌套访问与参数复制。每组交替运行 7 对进程，共 112 个进程。前三种操作在首次调用和 128 次热循环中，xlang 与 C 的 XRT 分配和重分配均为零。复制参数时 xlang 每次多分配一次。两种方式生成的 C 都有 4 处直接回调入口和 9 处常规入口。虚拟机耗时仅供排查，分配相同不能证明耗时相同。

## 2026-12-29 在关闭原文件引用后读取多段正文

[读取多段文件正文](../lib/bindings/xhttp-server/examples/read_multipart_file.xl) · [Windows 验收记录](../dev/release-materials/provenance/xrt-server-multipart-file-20261229.json)

用两次独立打开的文件生成相同的两段正文。第一次由静态文件对象直接生成，第二次先取出文件源，再由文件源生成。两次都在移交后通过保留的引用读取实体标签，关闭原引用后读出正文。程序比较完整字节、范围字段和结束边界，输出 `parts 01 78`。退出前关闭任务池并删除临时文件目录。

Windows 类型检查、JIT、静态编译、独立运行和 4 次复跑通过。验收同时核对了共用的异步读取程序。86 项工具测试通过。加入本例后，57 个 XHTTP-Server 范例累计观察到 141 个原生入口中的 122 个，新增文件引用、元数据、取出文件源和移交多段正文 4 个入口。Linux 运行另行验收。

## 2026-12-29 在 Linux Shell 运行离线手册命令

[900 版离线手册](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/manual730/guide1/xrt25-900.html) · [Linux 命令行包](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/portable708/trial1/xlang-xrt25-linux-x64-900-sync.tar.gz) · [验收记录](../dev/release-materials/provenance/xrt-linux-shell-900-20261229.json)

Linux x64 虚拟机在含中文和空格的目录解压 1,961 个文件，核对文件哈希和执行权限。逐条运行手册中 XACME、XHTTP、XHTTP-Client、XHTTP-Server、XMAIL 和 XWS-Server 的 6 对 JIT 与独立构建命令，输出均与手册和 Windows 记录一致。最后重新核对原始文件。

邮件范例还做了一次反向检查。保留上次成功生成的程序，改用不存在的源文件构建。组合命令返回失败，原程序哈希保持不变，也没有输出上次的结果。这轮只覆盖上述 6 个程序。

## 2026-12-29 Windows 917 的 246 组性能对照

[交互报告](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/bench1145/bench2/measure.html) · [原始记录](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/bench1145/bench2/records.zip) · [验收记录](../dev/release-materials/provenance/xrt-bench917-20261229.json)

在 917 版命令行包上对照 25 个包的 59 个独立程序。每个场景交替运行手写 C 和 xlang 共 7 对，每个进程先执行一次，再连续执行 128 次。独立复算 3,444 条进程记录，核对了耗时、分配、重分配和报告中每一对差异。171 组在全部冷、热样本中的两种分配计数都相同。

按热运行每次操作的分配次数中位数，xlang 与 C 有 171 组相同、73 组更高、2 组更低。更低的两组是 XWS-Server 回环分发的静态和动态版本。与 901 第二版共有的 242 组中，分配中位数变化只出现在该包的分发和复制分发场景。回环请求涉及异步处理，个别批次的差异不能代表稳定收益。

新增 XHTTP 的 `reader_index` 和 `reader_value` 各有静态和动态两组。4 组两侧的 XRT 分配和重分配次数均为零。分配一致仍可能有耗时差距，机器并行运行了其他任务，这批数据不用于判定时间开销达标。

清理原编译目录后，重新解压校验 2,002 个安装文件，并从原提交恢复测试输入。使用 `--verify-only --recorded-roots` 在新位置重放，得到字节相同的分配明细和 HTML，再清理解压和重放目录。

## 2026-12-29 XHTTP-Server 在线切换站点

[在线切换站点](../lib/bindings/xhttp-server/examples/switch_virtual_host.xl) · [Windows 验收记录](../dev/release-materials/provenance/xrt-server-switch-host-20261229.json)

对同一端口和主机名连续发起三次独立请求。先访问原站点，再替换已冻结的路由，最后移除主机名并回退到默认站点。程序核对状态码和正文后输出 `blue green default`。替换时主机名数量仍为 1，移除后降为 0，默认站点始终有效。

Windows x64 类型检查、JIT、静态编译、独立运行和 4 次复跑通过。86 项工具测试通过。58 个服务端范例累计观察到 141 个原生入口中的 124 个，本例新增单地址站点表启动和读取统计两个入口。这组请求按次序完成，并发替换由 [mux_contract.xl](../lib/bindings/xhttp-server/test/mux_contract.xl) 单独测试。Linux 运行另行验收。

## 2026-12-29 XIMAP 分段命令的 Linux 复验

[分段收发范例](../lib/bindings/ximap/examples/exchange_local_parts.xl) · [退出顺序修订](#2026-12-29-ximap-分段命令退出顺序) · [验收记录](../dev/release-materials/provenance/xrt-linux-imap-completion-20261229.json)

在 Linux x64 虚拟机内用本机回环复验。正常范例先等服务端线程完成并核对退出码，再关闭客户端连接。独立对照程序在最后一条确认附近延迟 400 毫秒，覆盖先收到完整结果、后退出线程的时序。范例本身没有固定延时。

两种程序均完成静态和动态类型检查、构建，动态版本各运行一次 JIT。正常程序在两种链接方式下各独立运行 10 次，延迟对照各 5 次，全部正常退出并输出 `2 3`。复核了 4 份编译输入、程序和库的哈希及全部输出，已清理临时镜像。旧版 899 的运行统计保持原样。

## 2026-12-29 Windows 901 初版完整运行

[初版试用包](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/trial746/xlang-xrt25-windows-x64-901-sync.zip) · [验收记录](../dev/release-materials/provenance/xrt-runs901-initial-20261229.json)

25 个包的 901 个独立范例均在 Windows x64 通过 JIT、静态编译和独立运行，两种运行方式的输出都与初版手册一致。其中 109 个程序使用了其他源文件，12 个辅助文件未计入独立程序。复核了 901 个不同的程序映像、1,684 个包内输入文件和 3 个系统文件。

验收完成后删除了 901 份程序及各自的编译工作目录，保留验收报告。早期专项的 70 个可执行文件和 29 个重复构建文件也已核对并清理，原始记录未改动。此处仅记录初版在这次 Windows 验收中的表现。XIMAP 和 XMQTT 后来修订了退出与计数的时序，使用时请选更新的版本。

## 2026-12-29 XHTTP-Server 根据请求压缩响应

[根据请求压缩响应](../lib/bindings/xhttp-server/examples/negotiate_reply.xl) · [Windows 验收记录](../dev/release-materials/provenance/xrt-server-request-encoding-20261229.json)

本机客户端依次要求 gzip、只接受原文和拒绝全部可用编码。服务端根据每次请求协商响应，第三次返回 406。客户端按字节查找响应头边界，检查状态码、`Vary`、gzip 格式标记和压缩方法，以及原文分支的完整正文。本例没有解压 gzip 正文。

正常接收和每次只读一个字节两种版本均通过 Windows x64 类型检查、JIT、静态构建、独立运行和 4 次复跑，输出 `gzip identity 406`。86 项工具测试通过。59 个服务端范例累计观察到 141 个原生入口中的 126 个。本例新增请求压缩协商和按响应对象发送两个入口，其中发送入口此前已在 XWS-Server 范例中出现。Linux 运行另行验收。

## 2026-12-29 XHTTP-Server 只发送文件预览

[只发送文件预览](../lib/bindings/xhttp-server/examples/serve_file_preview.xl) · [Windows 验收记录](../dev/release-materials/provenance/xrt-server-file-preview-20261229.json)

从应用指定的文件中选出三个字节作为预览资源。一个地址调用 `sendFileRange` 直接提交，另一个地址用 `HttpFileReplyFuture.rangeOf` 创建任务后交给连接。两次均核对 200、正文长度和 `abc`。预览地址本身提供完整的三个字节，本例没有解析客户端 Range 请求。

正常接收和单字节接收分别完成 Windows x64 类型检查、JIT、静态构建、独立运行和 4 次复跑，输出 `preview abc`。86 项工具测试通过。60 个服务端范例累计观察到 141 个原生入口中的 128 个。Linux 运行另行验收。

## 2026-12-29 Linux 899 和 900 版的联合导入及 ABI

[验收记录](../dev/release-materials/provenance/xrt-abi899-900-linux-20261229.json)

在 Linux x86-64 虚拟机上分别核对两套安装包。每套都验证了 69 个运行时入口，并用同一个程序联合导入 25 个扩展库，检查 24 份静态归档与各包的对应关系。两批均通过 JIT、静态编译和独立运行。

GCC 12.2 检查的声明清单逐包一致，包括 3,352 个函数、5,375 个字段、1,190 个结构或联合类型、118 个回调和 85 个回调字段。逐包运行的常量程序合计检查 3,073 项，JIT 和独立程序输出一致，程序源码哈希与 896 版记录一致。这里统计声明和常量检查，函数实际执行覆盖另计。

900 版这三项验收完成后正常退出。899 版在完成并传回这三项结果后，另做调用路径追踪时报告 `native/calendar.c` 的 GCC 初始调用图为空，整批退出码为 1。调用图不计入本轮通过项。已核对回传字节数和哈希，并清理两批临时输入树和启动镜像。

## 2026-12-29 XHTTP-Server 文件就绪后重试

[文件就绪后重试](../lib/bindings/xhttp-server/examples/retry_file_body.xl) · [Windows 验收记录](../dev/release-materials/provenance/xrt-server-file-retry-20261229.json)

打开不存在的文件时，`waitFor` 正常返回，任务状态为失败，`raiseCause` 抛出对应异常。创建文件后重新提交任务，取得独立正文并关闭 Future，再用共享的读取函数分块读到文件尾。第 33 个字节是零，程序比较了全部 38 个字节。

Windows x64 类型检查、JIT、静态构建、独立运行和 4 次复跑通过，输出 `missing then ready`。86 项工具测试通过。61 个服务端范例累计观察到 141 个原生入口中的 129 个。Linux 运行另行验收。

## 2026-12-29 XMQTT 转发计数的 Linux 复验

[本机转发范例](../lib/bindings/xmqtt/hosted/examples/forward_a_local_mqtt_message.xl) · [计数时序修订](#2026-12-29-xmqtt-等待转发计数更新) · [验收记录](../dev/release-materials/provenance/xrt-mqtt-forwarding-linux-20261229.json)

Linux x64 虚拟机在静态和动态两种模式下各独立运行转发范例 8 次、服务端测试 2 次、TCP 和 TLS 性能程序各 1 次。动态模式还运行了转发范例和服务端测试的 JIT 版本。全部正常退出，范例输出 `forwarded sensors/room 21`。这轮使用修订后的源码，旧版 899 的结果保留。

复算 320 个阶段样本。读取服务信息的阶段共调用 16,384 次，按传输和链接方式分成 4 组。TCP 的 16 对样本均未记录分配或释放，TLS 有 6 对计数不同。进程级快照也会记录异步活动，不能据此把差异全归到某个接口。四组的 xlang 耗时中位数均高于 C，虚拟机结果单独保存，暂不判定性能达标。

## 2026-12-29 XHTTP-Server 中止一条连接

[中止一条连接](../lib/bindings/xhttp-server/examples/abort_one_connection.xl) · [Windows 验收记录](../dev/release-materials/provenance/xrt-server-connection-abort-20261229.json)

回调调用 `conn.abort()` 后，客户端确认连接关闭，再通过新连接访问同一端口。收到 200 和 `ready` 后检查服务仍在运行，最后调用 `service.abort()` 并等待服务停止。正常接收与单字节接收均通过 Windows x64 类型检查、JIT、静态构建、独立运行和 4 次复跑。86 项工具测试通过。

62 个服务端范例累计观察到 141 个原生入口中的 131 个，包含间接调用和内部入口。按调用清单，115 个已映射入口均在范例中出现。其余 10 个为 8 个使用等价实现的路由入口、2 个受限入口。该统计只说明调用曾发生，各分支的行为和 Linux 运行还需分别核对。

## 2026-12-29 兼容 Linux GCC 调用图的节点地址

[检查工具](../tools/check_xrt_surfaces.py) · [双平台探针与 Windows 全量对照](../dev/release-materials/provenance/xrt-graph-address-20261229.json)

Debian GCC 12.2 在初始符号表的函数名后写入 `@0x…` 节点地址。旧版检查工具无法读取这类行，在 `native/calendar.c` 报空图。现在解析器接受可选的十六进制地址，仍按符号编号关联静态函数、直接调用和引用。格式错误的地址仍会使对应的回归用例报错。

Windows GCC 15.2 和 Linux GCC 12.2 各通过 9 项测试和一次实际编译探针。Windows 上 25 个包共 159 个编译单元的新旧调用图一致。Linux 首轮在探针完成后中断，这份记录不计入 Linux 全量验收。

## 2026-12-30 Windows 和 Linux 的 924 版试用包

[Windows x64 ZIP](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/trial1193/trial1/xlang-xrt25-windows-x64-924.zip) · [Linux x64 tar.gz](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/portable1194/trial1/xlang-xrt25-linux-x64-924.tar.gz) · [离线手册](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/trial1193/trial1/xrt25-924.html) · [归档核验记录](../dev/release-materials/provenance/xrt-paired924-20261230.json)

解压到新目录，进入解压后的包目录。Windows 运行 `.\xl.exe run extlibs/xhttp-server/examples/abort_one_connection.xl`，Linux 运行 `./xl run extlibs/xhttp-server/examples/abort_one_connection.xl`。程序在本机回环地址中止一条连接，再通过新连接检查服务，预期输出 `aborted ready stopped`。

两个压缩包均采用 XRT `ea48ba0e`，包含 25 个扩展包，XACME 使用常驻组件，其他 24 个包提供静态和动态变体。逐文件核对 Windows 的 2,009 项和 Linux 的 1,985 项，并检查 Linux 文件权限。两端的 924 个独立程序和 12 个辅助文件逐字节一致，统一换行后均匹配 xlang 提交 `05d8ff4fe`。Windows 命令行源码比对通过。类型检查沿用 901 版未变文件的记录，重查 27 份新增或修改的程序。离线手册收录 119 个多文件程序。

此处只登记归档和源码核验。两端运行结果分开记录，尚未替换本机正式安装。

## 2026-12-30 对齐 XRT ca51cb40 并区分流式请求的失败原因

[区分中断和拒绝](../lib/bindings/xllm/examples/classify_stream_failure.xl) · [三种协议的回归用例](../lib/bindings/xllm/test/stream_failure_contract.xl) · [Windows 记录](../dev/release-materials/provenance/xrt-model-stream-failure-20261230.json)

与 `ea48ba0e` 相比，25 份声明头文件均未改变，只有 XLLM 实现头更新。新实现区分收到草稿后的服务中断和明确拒绝，保留嵌套错误码，并在取消导致连接先断开时保留主动取消状态。升级时一起重建 XLLM、XLLM-Session 和 XWORK。924 版试用包仍使用原基线。

新范例不访问外部模型。回放同一段草稿和不同结尾，分别输出 `interrupted server_error`、`refused insufficient_quota`。回归用例覆盖 Chat Completions、Responses、Anthropic 共 10 种结尾。即使允许三次尝试，每次只发起一次交换。绑定现在允许事件省略输出索引，并保留数字错误码。遇到不完整的 JSON，由模型解码器返回分类结果，调用者可以读取 `issue`。

Windows x64 完成 25 包源码核验，XLLM 的 78 个函数均有映射。新增范例、回归用例和 6 个既有用例分别以自动、动态、静态链接方式运行，共 24 次 JIT 和 24 次独立编译运行。167 项工具测试通过。上游 150 毫秒期限场景首次未观察到预期的服务端请求数，原样复跑通过，MDO 变体也出现一次同类失败。该记录不判定上游全套测试或 Linux 运行通过。

## 2026-12-30 两个平台的 924 版运行验证

[两个试用包](#2026-12-30-windows-和-linux-的-924-版试用包) · [双平台运行记录](../dev/release-materials/provenance/xrt-trial924-runs-20261230.json)

Windows x64 从压缩包中验证了 25 个入门程序和 27 个新增或修改的程序。再从离线手册单独导出后者，逐一核对依赖、源码和输出。Linux x64 虚拟机解压后运行了 25 个入门程序和 6 个新增服务端范例。以上均通过 JIT、独立编译及运行。

两端入门选例有差异，重合的 26 个程序输出摘要全部相同。Linux 的多段文件读取、站点切换、压缩协商、文件预览、文件就绪重试、中止单条连接各额外运行 4 次，输出均符合预期。此次统计限于这两个归档，不含主线后续新增的 XLLM 范例。

## 2026-12-30 模型、会话和智能体的依赖验证

[Windows x64 验收记录](../dev/release-materials/provenance/xrt-model-peers-20261230.json) · [4.0 升级说明](xrt-model-4-migration.md)

在独立目录重新构建 XLLM、XLLM-Session 和 XWORK。XLLM 的动态库、静态库与单包验收的文件摘要一致。会话包直接链接 XLLM，XWORK 直接链接 XHTTP、XHTTP-Client、XLLM 和 XLLM-Session。逐一比对这些动态库的摘要。XHTTP-Policy 列在 XWORK 的 5 个包依赖中，直接链接清单没有它，另按试用包内的文件摘要核验。

会话包覆盖请求事件分派及工具执行后的多轮事件，智能体包覆盖草稿恢复和按标识重新连接。每项分别使用自动、动态、静态三种链接模式，通过 12 次 JIT 和 12 次独立程序运行。此次验证使用本地数据，未向外部模型发送请求。

## 2026-12-30 追踪公共头文件里的适配器别名

[检查工具](../tools/check_xrt_surfaces.py) · [回归测试](../tools/test_check_xrt_surfaces.py) · [验收记录](../dev/release-materials/provenance/xrt-header-alias-20261230.json)

Linux 首次完整解析 25 个包时，唯一未追踪到的入口是 `xworkToolOutputSetImage`。Windows 通过内联函数修正 MIME 结尾，Linux 将 `xl6WorkToolSetImage` 直接定义为原生函数名，GCC 的函数图中没有这个中间节点。

检查工具现在将公共头文件交给同一个 GCC 预处理，保留该平台实际生效、替换体为单个标识符的适配器别名。带参数的宏、表达式和已取消的定义不计入。Windows 端 11 项测试通过，旧基线 159 个编译单元的函数图和 25 个包的可达入口集合保持不变。Linux 探针通过 10 项测试，完整调用图另行复核。

## 2026-12-30 在 Windows 上复核 Linux 原生扩展包

`tools/stage_xrt_providers.py` 的 `verify` 可由验收程序显式指定 `platform="linux_x64"` 或 `"win_x64"`。省略时仍要求构建报告和两种清单都匹配本机平台。离线检查不执行目标程序。验收程序应从可信构建记录指定目标和摘要，不能从待验清单推断。

Windows 上 59 项测试通过。用 Linux 924 试用包和先前保存的套件摘要重放了 24 个原生包的 24 个共享库、24 个静态库和 XWORK 对 XLLM-Session 的预加载检查。指定错误平台或改动临时副本里的预加载库均被拒绝。XACME 使用常驻组件，不计入这 24 个包。此次重放只核验文件，未重新构建或运行这些库。记录见 [离线验收](../dev/release-materials/provenance/xrt-provider-target-20261230.json)。

## 2026-12-30 XLLM-Session 上游测试的隔离目录

上游普通会话测试先写入 `tests/tmp_xllm_binding.log` 等文件，随后才创建另一套输出目录。原验收程序从空目录运行，首次日志写入失败，连带影响请求绑定、引用及快照断言。`tools/check_xllm_upstream.py` 现在仅为这一套测试预建私有的 `tests/` 子目录，拒绝复用已有运行目录。

在 Windows x64 用同一个上游可执行文件作对照，空目录下 15 项失败，预建目录后 534 项通过、零失败。42 项 Python 回归通过。上游源码、超时和 xlang 库都保持原样。此记录只覆盖普通会话套件，模型的流式请求与截止时间需另外验证。见[对照记录](../dev/release-materials/provenance/xrt-session-test-workdir-20261230.json)。

## 2026-12-30 XHTTP 按位置读取查询快照

[按位置读取快照字段](../lib/bindings/xhttp/examples/read_snapshot_at.xl)展示如何在保留当前游标时读取二进制值。`QueryParamsSnapshot.hasValueAt` 区分缺少等号与空值，索引越界抛出 `IndexError`。`atInto` 返回名称和值的长度，找不到字段或缓冲区太小时不写入。复用原有的两个内联适配器，XRT 和运行库接口不变。

Windows 验证包括 7 个程序、17 次已安装包 JIT、7 个静态独立程序及 28 次复跑。新范例、快照合同和分配失败测试另通过 3 次动态独立运行和源码包的 3 次 JIT、3 次独立运行。覆盖别名游标、关闭、替换、非 UTF-8、空名称及不足容量重试。140 项工具测试通过，XHTTP 原生声明追踪仍为 719 项。范例清单共 926 个程序和 12 份辅助源码，新增内容尚未列入 925 试用套件。

性能场景清单第 12 版共 250 组，本次只测新增的 4 组。每组 7 对进程，先测一次，再连续执行 128 次。快照和缓冲区在计时前创建，计时包含循环与字段校验。两侧全部 112 个冷、热测量区间都没有分配或重分配。下表是热测每轮处理四个字段的中位耗时，单位为微秒。

| 方式与场景 | 手写 C | xlang |
| --- | ---: | ---: |
| static-reader_flags | 0.0547 | 2.0734 |
| static-reader_at | 0.2047 | 22.3117 |
| dynamic-reader_flags | 0.0656 | 1.8937 |
| dynamic-reader_at | 0.2133 | 21.9617 |

`reader_flags` 统计缺少等号的字段，`reader_at` 把名称和值读入缓冲区并逐项检查。xlang 耗时仍明显高于 C，不能据此认定零桥接开销。Linux 验证另计。见 [Windows 对照记录](../dev/release-materials/provenance/xrt-query-indexed-snapshot-20261230.json)。

## 2026-12-30 Linux 复验 XLLM 流式错误分类

Linux x64 在隔离虚拟机中按 XRT `ca51cb40` 重新编译 XLLM。78 个原生函数的语言映射检查无缺项。[区分流中断和服务商拒绝](../lib/bindings/xllm/examples/classify_stream_failure.xl)、10 种流结束情形、取消、交换、异步等待和重试回调共 6 个程序，自动、静态和动态三种模式合计 18 次 JIT 和 18 次独立运行均通过，逐程序输出与 Windows 对应模式一致。只有动态模式的独立程序导入 `libxllm_native.so`。

本次只验证离线和本机回环行为。上游 C 套件、外部服务、三包组合与完整试用包另验。见 [Linux 对照记录](../dev/release-materials/provenance/xrt-llm-stream-linux-20261230.json)。

## 2026-12-30 Linux 查询快照按位置读取

用 Linux 924 的编译器和 XHTTP 原生库，在隔离目录装入 `068b54f5c` 的适配头文件及语言源码。新范例、快照合同和分配失败测试的源码及输出摘要与 Windows 一致。默认和动态模式共 6 次 JIT，静态独立程序运行 3 次。

按位置提取字段及检查是否带值的静态、动态对照共 4 组，逐组 7 对进程。112 个冷、热测量区间都未发生分配或重分配。QEMU 模拟下各组 xlang 热测中位耗时均高于手写 C，时间只用于排查。此项未改动 924 试用包。见 [Linux 对照记录](../dev/release-materials/provenance/xrt-query-indexed-linux-20261230.json)。

## 2026-12-30 范例验证的子进程临时目录

`tools/check_xrt_sample_runs.py` 为每条准备、JIT、编译和独立运行命令分别设置 `TEMP`、`TMP`、`TMPDIR`，命令结束时立即回收对应目录。成功、超时和异常退出共用同一清理逻辑，不修改父进程环境。默认只保留报告。显式要求复核检查点时也只保留下一步所需的输出，复核后应立即清理该批临时目录。

29 项回归测试通过。Windows 925 试用包实测 XACME 全部 9 个范例，覆盖临时账户数据准备，另对 XHTTP 和 XWORK 的 2 个程序验证检查点生成和复用。运行后 2,010 个安装文件逐项核对无变动，测试目录和检查点均已回收。见[清理验证记录](../dev/release-materials/provenance/xrt-sample-scratch-20261230.json)。

## 2026-12-30 Windows 925 试用包

[Windows x64 命令行试用包](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/kit1197/trial1/xlang-xrt25-windows-x64-925.zip) · [离线手册](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/kit1197/trial1/xrt25-925.html) · [验收记录](../dev/release-materials/provenance/xrt-trial925-windows-20261230.json)

解压到新的可写目录，从解压目录运行 `.\xl.exe run extlibs/xllm/examples/classify_stream_failure.xl`。无需连接模型服务，预期依次输出 `interrupted server_error` 和 `refused insufficient_quota`。压缩包 SHA-256 为 `fbbc537e75df1442eeb13ca9f3aee45843983cada10370e87f5fab1cf679cff6`。

此版采用 xlang `c853932e2` 的范例与 XRT `ca51cb40` 的扩展源码，25 包联合导入、925 个程序和 12 个辅助文件全部通过编译检查。IDE 前端重新提取并核对 16,326 条扩展声明。25 个入门程序和新增分类范例通过 JIT 及独立运行，另验证手册中下载的 4 个模型、会话和智能体程序。每个下载副本的源码、运行输出及静态依赖摘要均与包内版本一致。未覆盖全部 925 个程序的执行。后续新增的 XHTTP 查询快照按位置读取接口及第 926 个范例尚未收入此版。

## 2026-12-30 Windows XLLM 和 XLLM-Session 上游回归

在 Windows x64 用 GCC 15.2.0 和配套 Core SDK 一次连续跑完全部 8 组上游 C 测试，8 组均通过。核对了 XRT `ca51cb40` 的 23 份源码和夹具，以及 SDK 的 `xrt.h`。模型主套件、MDO、3 组分配失败测试、会话主套件、MDO 完整及故障测试共记录 2,385 行单项通过输出。未更改上游源码和超时。

此前曾出现流式进度及 150 毫秒截止请求计数断言失败。另用诊断副本在断言后记录服务端计数，4 次均为总请求 9 次、慢请求 1 次，认证、模型及工具标志均为真。诊断没有复现失败，原因尚未确定，4 次单独运行未计入 8 组正式回归。原始失败和诊断记录一并保留。见 [上游回归记录](../dev/release-materials/provenance/xrt-llm-upstream-win-20261230.json)。

## 2026-12-30 Windows 926 版的接口与常量

从与试用包相同的 25 包清单复建安装树，分别核对编译器、核心头文件和逐包摘要。Windows x64 上用 GCC 检查 3,352 个函数、118 种回调、85 个回调字段、1,190 种记录和 5,375 个字段，没有排除项。另核对了原生库中的 3,307 个函数名。每包生成一个常量测试程序，JIT 和独立程序各执行 3,073 个常量断言，两种模式输出相同。

静态分析追踪到 3,296 项调用或引用路径，另有 4 项共用实现、9 项等价实现和 43 项常驻组件入口。XWORK 的 `ToolOutput.setImage` 经过 `xl6WorkToolSetImage` 到达 `xworkToolOutputSetImage`。静态分析没有未归类的声明，不能据此认定全部函数的实际行为都已验收。见 [ABI 与调用路径回执](../dev/release-materials/provenance/xrt-abi926-windows-20261230.json)。

## 2026-12-30 Windows 924 版完整运行

从 [Windows 924 试用包](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/trial1193/trial1/xlang-xrt25-windows-x64-924.zip) 解压后，对 25 个包的 924 个程序逐一执行 JIT、静态编译和独立运行。1,848 次运行均与预期输出一致，未复用先前的程序。编译输入和 924 个不同的程序摘要均已核对，每例完成即回收编译文件。另有 12 份辅助源码不单独运行。

与 901 第二版的完整记录相比，本次多覆盖 23 个程序，原有程序中 0 个更新了预期输出。这里只验收 924 版，后续模型流式错误分类和快照按位置读取另有专项记录。见[完整运行回执](../dev/release-materials/provenance/xrt-runs924-windows-20261230.json)。

## 2026-12-30 原生包验证与卸载后的清理

`tools/check_xrt_native_runs.py` 在每个包独立的临时目录中构建两种链接方式的产物，并把子进程临时文件放在该目录内。程序退出或共享模块卸载后立即回收目录。只保留 `report.json` 里的输入、依赖、产物摘要和输出。测试覆盖 JIT 报错、中断退出、既有文件保护和父进程环境保护。

38 项工具测试通过。Windows 925 版逐包运行一个入门程序，25 次动态 JIT、50 个独立程序和 50 个共享模块全部通过。每个共享模块调用两次，确认模块及选用的动态依赖已卸载。两轮之后 2,010 个安装文件的摘要均未改变，验证目录中没有遗留程序或临时依赖。见[逐包卸载与清理记录](../dev/release-materials/provenance/xrt-native-scratch-20261230.json)。

## 2026-12-30 Linux 复核 XWORK 图像输出路径

用 Linux x64 的 GCC 12.2 重跑 10 项解析器测试，并对 XRT `ea48ba0e` 基线的 25 包重新分析。135 个编译单元的清单和逐项路径与 Windows GCC 15.2 的同版记录一致。3,352 项中 3,296 项可直接追踪，4 项共用实现，9 项等价实现，43 项由常驻组件提供。

与此前的 Linux 结果对照，同一安装树有 4 项选取了不同的可达路径，另补齐唯一未追踪的 `ToolOutput.setImage`。这是对旧版解析结果的复核，不代替 XRT `ca51cb40` 的 Linux 运行验证。虚拟机退出后已清理输入副本和启动镜像。见 [Linux 复核回执](../dev/release-materials/provenance/xrt-linux-alias-paths-20261230.json)。

## 2026-12-30 HTTP 和 Redis 源码包迁移验证

`tools/check_xrt_migration.py` 逐例创建临时目录。每例完成后立即删除生成的 C 代码、可执行文件、编译器输入清单和子进程的临时文件。Redis 测试只在该目录中生成迁移副本，原始测试不改动。指定的输出目录只保留 `report.json`。

17 项工具测试通过，其中包含生成 C 代码失败和 Redis 被中断时的清理检查。Windows x64 分别使用 `--packages` 指定的源码包和编译器相邻的源码包，4 项测试各跑两轮，8 次 JIT 和 8 次独立运行通过。两轮检查的编译输入数量一致，核对了 HTTP 输出的 13 处所有权移交、临时文本释放和 Redis 本机回环。未替换本机安装的旧包。见[源码包迁移验证记录](../dev/release-materials/provenance/xrt-migration-scratch-20261230.json)。

## 2026-12-30 Windows 926 试用包

[下载 Windows x64 命令行试用包](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/trial1204/trial1/xlang-xrt25-windows-x64-926.zip) · [离线手册](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/trial1204/trial1/xrt25-926.html) · [版本和验证记录](../dev/release-materials/provenance/xrt-trial926-windows-20261230.json)

解压到新的可写目录，从解压目录运行 `.\xl.exe run extlibs/xhttp/examples/read_snapshot_at.xl`。程序先检查同一查询里两个字段的值标记，再读取末尾的二进制字段，最后回到顺序读取的首项。

```text
alarm false note true
raw 0 255
id 17
```

压缩包 SHA-256 为 `da5ac695cb7dd4f47db274e08dc21d81a0c927ab731e62052190825948de9539`。25 包联合导入通过，926 个程序和 12 个辅助文件均已通过编译检查。IDE 前端新增 `hasValueAt` 和 `atInto` 两个方法，共核对 16,328 条扩展声明。[原生接口和常量核对](#2026-12-30-windows-926-版的接口与常量)使用了同一套安装清单。

本次运行验证覆盖 25 个入门程序、流式错误分类和查询快照按位置读取，另运行 6 个下载副本。共完成 33 次 JIT 和 33 次独立运行。下载副本与包内对应版本的源码、依赖、静态库和输出摘要一致。

## 2026-12-30 IDE 验证所需的范例副本

`tools/check_xrt_desktop.py` 现在使用与打包工具一致的源码清单，从入口递归查找依赖并保留相对目录。这样可以验证 XMQTT 的原生转发范例和共用 TLS 文件，也能处理 HTTP 客户端的子目录及跨包引用的 WebSocket 对端。发现文件缺失或源码不一致时，在启动 IDE 前报错。

Windows 926 版逐例复制并核对 926 个入口及其依赖。119 个程序涉及多个文件，其中 25 个涉及跨包引用，合计覆盖 938 份源码。此处统计副本一致性，IDE 实际运行另计。68 项工具测试通过。任务结束或超时时立即回收源码副本、编译产物、临时配置和会话，验收截图和日志单独保留。见[复制检查记录](../dev/release-materials/provenance/xrt-desktop-copies926-20261230.json)。

## 2026-12-30 Windows 926 版全局包迁移演练

以本机运行目录的扩展包和范例为输入，在临时目录演练替换。全局包从 218 个变为 224 个。新增 17 个，替换 8 个同名包，移除 11 个旧包，迁移 3 个火山引擎包的依赖，其余 196 个包逐项保留。原始目录摘要复核通过，演练目录已清理。

配套工具链核对 69 个运行时符号和 24 个原生包的 SDK，25 包联合程序通过 JIT 和独立运行。1,807 节课中选取的 57 节迁移课程全部通过，无跳过项。另通过 6 个 HTTP 应用、8 个 MQTT 和 Redis 对照以及 4 个 HTTP 系列 C 程序。

本机 `release/win_x64` 的 SDK 仍与这 24 个原生包不匹配。`xl.dll` 缺少 `xl6AcmeProviderIndexV1`、`xl6ForeignNetDeferViewsV1` 和 `xl6NetRefFromBytesV1`。此前已有的 `xge_shape_ex` 要求 `_xge_native` 2.0.0、ABI 1，实际为 3.0.0、ABI 2。本次未改动这些包或安装目录。见[迁移清单及回执](../dev/release-materials/provenance/xrt-upgrade926-windows-20261230.json)。

## 2026-12-30 Windows 926 版逐包链接与卸载

用 926 试用包的配套编译器、头文件和运行库逐包验证。每包选一个入口，25 次动态 JIT 及 50 个静态或动态链接的独立程序全部通过。另构建 50 个共享模块，每个调用两次，全部确认模块及选用的动态依赖已卸载。

100 个独立程序和共享模块的依赖清单、导入库和输出分别与 925 版对应。两轮过后 2,011 个安装文件未变，临时程序和依赖均已清理。51 项工具测试通过。这里只检查每包入口程序，未覆盖每个异步操作或异常退出路径。见[链接及卸载回执](../dev/release-materials/provenance/xrt-linkage926-windows-20261230.json)。

## 2026-12-30 Windows 926 的 250 组性能对照

[交互报告](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/paired1207/matched1/measure.html) · [逐包结果和差异记录](../dev/release-materials/provenance/xrt-bench-926-windows-20261230.json) · [试用包清单](../dev/release-materials/provenance/xrt-trial926-windows-20261230.json)

对照使用原版 926 试用包。检查了 2,011 个安装文件和 457 个测试输入。每组交替运行手写 C 与 xlang，共 7 对进程，每个进程分别记录首次调用和随后 128 次调用。已从 3,500 份进程输出独立重算两段的中位数和逐对差异，重放生成的交互报告与首次生成的文件逐字节相同。

- 首次调用有 176 组逐对一致，热调用有 175 组。两段都一致的有 175 组。其余 75 组的热调用分配中位数高于手写 C，涉及 12 个包。
- XHTTP 快照的 `hasValueAt` 和 `atInto` 分别覆盖静态和动态链接。新增 4 组在首次和热调用中都没有发生 XRT 分配和重分配。创建快照及准备缓冲区的费用另计。
- 与 917 版相比，原有 246 组中仅 XWS-Server 的 3 组异步分发出现分配中位数变化。另一次在 925 版替换两个查询文件的预试验有 4 组异步分发与本次不同，未计入总表。共享主机上的耗时仅供参考，分配次数相同不能证明所有桥接操作零开销。

## 2026-12-30 Windows 926 的 IDE 预览

[打开使用说明](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/desk1211/ready1/preview/README.md) · [按位置读取查询字段](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/desk1211/ready1/preview/lessons/xhttp/examples/read_snapshot_at.xl) · [验证记录](../dev/release-materials/provenance/xrt-ide926-windows-20261230.json)

预览保留 926 版命令行包的全部 2,011 个文件，另配图形 IDE、语言服务器和可编辑副本。命令目录有 16,328 条扩展声明。用命令行运行查询范例，把副本中的 `id=17` 改成 `id=28` 后，只有输出的最后一行随之改变。预览在独立目录内，未覆盖仓库的运行目录。

隐藏 IDE 的 31 项检查覆盖全部 25 个包。扩至 34 项后，32 项在等待任务模式下完成。XTP 的 `ws_write.xl` 和 XWS-Group 的 `broadcast_over_loopback.xl` 在该轮退出时尚未完成构建。IDE 的 `--wait-task` 有 30 秒上限，增大外层超时不会改变这个上限。两项改为固定渲染 3,600 帧后通过，保留自动诊断再测也通过。按任务状态、目标文件、构建、运行和退出码判定，未将先前超时记为通过。4 个多文件范例另用命令行核对了实际输入、JIT 与独立程序输出。

用以下命令复测单例。`$runtime` 指向这份预览的 `release/win_x64`，`$proof` 指向新的记录目录。验证工具会在每次任务结束时清理临时副本、编译文件与会话数据，留下截图、日志和检查结果。

~~~powershell
python tools/check_xrt_desktop.py --runtime $runtime --out $proof --lesson xtp/interop/ws_write.xl --fixed-frames 3600 --timeout 420
~~~

## 2026-12-30 统计原生调用时逐例回收编译文件

`tools/check_xrt_calls.py` 将每次 JIT 的工作目录和临时目录放在一起，程序返回、超时或中断时立即清理。包级计数器、程序标准输出和错误输出独立保存，仍能用于重新核对调用统计。

Windows 下通过 30 项工具测试。用带计数器的 XCRON 和 XLLM 动态库各运行两个 926 版范例，输出均与预期一致。两份原生计数文件重复读取所得的函数计数相同，程序目录只保留两份输出文件。[验证记录](../dev/release-materials/provenance/xrt-call-cleanup-20261230.json)

## 2026-12-30 XWORK 复用子智能体完整记录

[刷新范例](../lib/bindings/xwork/examples/refresh_subagent.xl) · [生命周期测试](../lib/bindings/xwork/test/subagent_refresh.xl) · [Windows 回执与手写 C 对照](../dev/release-materials/provenance/xrt-work-subagent-refresh-20261230.json)

`Agent.subagentDefinitionAt(index, row)` 从当前目录读取一项，成功才切换 `row` 持有的目录引用。目录更新、索引越界或关闭代理后，之前读到的名称、提示词和列表仍然有效。读取后记得关闭记录。批量读取同一代目录时继续用 `subagentCatalogSnapshot()`。

Windows 在 926 版原生文件上加载新的绑定。1 个教学程序和 4 个契约测试均通过自动、动态、静态三种链接，合计 15 次 JIT 和 15 次独立运行。21 项工具测试通过。上游 217 个函数的映射清单和原生 ABI 未改动。该方法还需 Linux 实机或虚拟机验证。

| 每轮替换并读取 | 手写 C 每轮 XRT 分配 | xlang 每轮 XRT 分配 | C 热调用中位数 | xlang 热调用中位数 |
| --- | --- | --- | --- | --- |
| 静态，每轮新建记录 | 0 | 8 | 2.74 微秒 | 34.47 微秒 |
| 静态，复用记录 | 0 | 0 | 2.67 微秒 | 6.47 微秒 |
| 动态，每轮新建记录 | 0 | 8 | 2.93 微秒 | 32.56 微秒 |
| 动态，复用记录 | 0 | 0 | 2.81 微秒 | 6.68 微秒 |

每组交替测量 7 对进程，每个进程先调用 1 次，再重复 128 次。复用组事先创建记录，每轮检查只读标志和轮数上限，未复制字符串。首次与重复调用的分配计数逐对一致，耗时仍高于 C。另在源码包里独立计数，按 2 次和 160 次循环扣除初始化费用。4 种目录操作在 C 和 xlang 两侧每次均有 14 次 XWORK 原生分配，共 1,811 字节，结束时存活数为 0。原生分配与上表的 XRT 计数口径不同。

## 2026-12-30 XWORK 读取方式加入统一性能对照

第 13 版性能清单在 XWORK 的两个快照场景后加入 `subagent-row`、`subagent-policy`、`subagent-literal` 和 `subagent-reuse`。每项分别测量静态与动态链接。25 包清单从 250 组增至 258 组。已测数据仍按采样时的版本展示。

60 项工具测试通过。重新解压 Windows 926 试用包，在新目录中核对 457 份性能输入，并用新版工具重读原有 250 组记录。分配差异和 HTML 报告与原始结果一致，冷、热每一对计数均相同的仍为 175 组。临时解压目录和编译输入已清理。见[校验记录](../dev/release-materials/provenance/xrt-workload-v13-20261230.json)。

## 2026-12-30 Windows 926 版完整运行

从 [Windows 926 试用包](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/trial1204/trial1/xlang-xrt25-windows-x64-926.zip) 解压后，对 25 个包的 926 个程序逐一执行 JIT、静态编译和独立运行。1,852 次运行均与预期输出一致，未复用先前的程序。编译输入和 926 个不同的程序摘要均已核对，每例完成即回收编译文件。另有 12 份辅助源码不单独运行。

与 901 第二版的完整记录相比，本次多覆盖 25 个程序，原有程序中 0 个更新了预期输出。本轮包括模型流式错误分类和快照按位置读取。见[完整运行回执](../dev/release-materials/provenance/xrt-runs926-windows-20261230.json)。

## 2026-12-30 XACME 账户读取与常驻组件调用核对

Windows 926 版的 XACME 现有 9 个教学程序已全部纳入调用计数。另运行 8 个测试，包括本机模拟 CA 和 DNS 的签发流程。逐程序对照普通独立运行和计数版输出，复核 246 项文件摘要。回收构建目录后用保留的计数文件独立重读，17 组计数全部一致。42 项工具测试通过。

[读取账户](../lib/bindings/xacme/examples/read_account.xl)分别通过 JIT、独立运行和计数版。三次使用各自的临时存储。准备账户的进程没有开启计数，读取时只记录到 1 次 `xrtAcmeStoreLoadAccount`，没有写入。成功和失败都会清理存储。

43 个原生函数中观察到 42 个，包括上游内部调用。唯一未命中的是 `xrtAcmeClientIssue`。语言层 `Client.Issue` 直接走 `xrtAcmeClientIssueEx`，备用证书链选项为假，与上游简写函数的转发参数相同。常驻计数与动态库计数分开保存。见[测量记录](../dev/release-materials/provenance/xrt-acme926-profile-20261230.json)。

## 2026-12-30 XWORK 原生分配与失败重试

在 Windows 用配有计数器的 XWORK 源码包对照手写 C。48 组中，两侧向 XWORK 申请内存的次数和字节数逐组相同，退出时均无存活分配。覆盖任务恢复、通知、异步执行、MCP、工具替换和子智能体目录。分配失败后的回滚与重试另通过 1 次 JIT 和 6 次独立运行。

4 个子智能体场景同时测量 2 次和 160 次循环，扣除初始化后每次 14 次申请，共 1,811 字节。专项与全量运行的初始化分别申请 70,013 和 70,017 字节。为复核差异，另用相同的 200 份编译输入构建测试程序，只改变工作目录长度。4 个目录中，路径每增加 1 个 ASCII 字符，两侧初始化都多申请 2 字节，每轮操作的计数不变。

该计数器只观察 XWORK 原生分配。语言对象的分配与调用耗时仍需查看[跨语言对照](#2026-12-30-xwork-复用子智能体完整记录)。见[48 组逐项记录](../dev/release-materials/provenance/xrt-work-provider48-20261230.json)。

## 2026-12-30 回收 XACME 和专项测试的编译目录

`tools/check_xacme_calls.py` 完成验证后仅保留 `inputs.json`、`report.json` 和 `records.zip`。本次 Windows 运行的压缩记录共 273,326 字节，包含 1 份计数说明、17 份原始计数、36 对标准输出和错误输出，以及构建校验记录。临时工具链、可执行文件、目标文件和生成的 C 源码已回收。用相同参数加 `--verify-only` 可从压缩记录重算调用次数。

清理后分别通过直接复核和 `tools/check_xrt_workloads.py` 联合读取，17 项结果与[上一次逐项记录](#2026-12-30-xacme-账户读取与常驻组件调用核对)一致。联合读取时会临时组装匹配的编译器与包，读取结束即回收。

专项测试也按组隔离工作目录，只保存原始报告、日志和复核用的计数器。89 项工具测试通过，覆盖中断清理、输出缺失、计数变化和归档成员异常。六组专项运行另行记录。见[复核记录](../dev/release-materials/provenance/xrt-resident-records-20261230.json)。

## 2026-12-30 模型、会话和智能体 4.0 双平台复验

Windows x64 与 Linux x64 分别重建 XLLM、XLLM-Session、XWORK。三个包分别声明 78、94、217 个函数。XLLM-Session 的两个用量估算函数复用 XLLM 的实现。389 条声明对应的 387 份独立映射逐项相同，两端的导出清单、上游实现摘要和布局摘要均匹配。XWORK 在 Windows 额外导入 `xrtUtf16Encode`，Windows 共导入 184 项，Linux 为 183 项。安装文件按目标平台分别核对。

两端均用自动、动态和静态链接运行流式分发、分轮处理、草稿恢复和模型重连。每端 12 次 JIT、12 次独立运行通过，四个场景的输出逐项相同。Linux 在 QEMU 中运行。测试使用离线数据，不涉及外部模型服务。见[三包配套复验](../dev/release-materials/provenance/xrt-models4-peers-20261230.json)。

## 2026-12-30 XWORK 缩短 MCP 服务端启动时间

[最新单文件范例](../lib/bindings/xwork/examples/mcp_stdio_count.xl) · [测量和协议核对](../dev/release-materials/provenance/xrt-work-mcp-child-20261230.json)

Linux 918 版的旧范例在连接本机服务时超时。父进程会再启动一次 `xl`，旧服务端必须再次编译 XWORK、模型和会话依赖。现在通过 `-DXWORK_BOOK_SERVICE` 只编译 JSON-RPC 服务端。独立程序仍通过 `--book-service` 启动自身。保留原来的 180 秒启动上限和 15 秒请求上限。

| 测量服务端 JIT | 旧范例 | 新范例 |
| --- | ---: | ---: |
| Windows 927，处理初始化、工具列表和调用 | 46.125 秒 | 1.265 秒 |
| Linux 924，处理初始化 | 680.963 秒 | 3.124 秒 |

每项取一次完整进程时间。Linux 使用 QEMU，主机负载不同，数据用于诊断启动超时。两端的父进程均通过 JIT 和独立运行，输出 `three books`。Linux 独立程序连续运行 3 次。Windows 验证了无扩展包时的服务端、自动及两种显式链接的客户端，并在静态与动态链接下核对标准输入输出和 HTTP 两组协议。23 项测试通过。协议测试完成后立即清理每个模式的构建目录。

这次修订晚于 927 版打包。使用 927 版工具链时可直接运行上方的最新源码。

## 2026-12-30 Windows 927 试用包

[下载 Windows x64 命令行试用包](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/trial1217/trial1/xlang-xrt25-windows-x64-927.zip) · [离线手册](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/trial1217/trial1/xrt25-927.html) · [版本和验证记录](../dev/release-materials/provenance/xrt-trial927-windows-20261230.json)

解压到新的可写目录，运行 `.\xl.exe run extlibs/xwork/examples/refresh_subagent.xl`。第一次读取取得 reader。访问越界后，记录仍可用。随后把同一条记录刷新成 editor。

```text
reader 核对书名
保留 reader
editor 整理索引
```

压缩包 SHA-256 为 `f8355aaab0ab1ff46bd59ad4f7665d21f6b54a5e93cc18def0fd77f1184d5326`。25 包联合导入通过，927 个程序和 12 份辅助源码均通过编译检查。IDE 前端保留原有声明，新增 `subagentDefinitionAt`，共核对 16,329 条扩展声明。与 926 版逐项对照，51 个可执行文件、动态库和静态库的内容完全一致。

包内 25 个入门程序和 3 个新增功能范例通过验证，另运行手册下载的 7 个副本，共 35 次 JIT 和 35 次独立运行。下载副本与包内对应版本的源码、依赖、静态库和输出摘要一致。

## 2026-12-30 Linux 926 和 927 试用包的文件核对

| Linux x64 | 包内文件 | 与 Windows 一致的范例源码 | SHA-256 |
| --- | ---: | ---: | --- |
| [926](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/portable1206/trial3/xlang-xrt25-linux-x64-926.tar.gz) | 1,987 | 938 | `2230aae46d0b2218d47027082106a0b0eb9e22370efefc40cb6d98f8185c4e62` |
| [927](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/portable1219/trial2/xlang-xrt25-linux-x64-927.tar.gz) | 1,988 | 939 | `197c153a99fcffd1944975da3a8bc837e6c9dba67c1c858d9df69921aaef2edf` |

在解压后的 927 目录中执行 `./xl run extlibs/xwork/examples/refresh_subagent.xl`。示例先读取 reader，越界读取时保留 reader，再更新为 editor。两个版本都含 25 个包、24 份静态归档和 12 份辅助源码。

两个归档都已重新解包到内存，核对路径、权限、文件数量与摘要。926 版统一了 339 份范例的换行符。927 版相对 926 版只有七个文件新增或变化，集中在 XWORK 的绑定、范例和文档。命令行程序、26 个共享库和 24 份静态归档均未变化。

这里记录打包核对，运行验证单列。两个版本的 `mcp_stdio_count.xl` 都使用原来的子进程启动方式，慢速模拟器上可能超时。修订后的[书目统计示例](../lib/bindings/xwork/examples/mcp_stdio_count.xl)已进入主线。

## 2026-12-30 Windows 和 Linux 的 927 修订版

| 下载 | SHA-256 |
| --- | --- |
| [Windows x64](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/trial1222/trial1/xlang-xrt25-windows-x64-927-r2.zip) | `af882a04a4521b7807cb0d41ff08e556077f50a0bde44bd94613a7db7b3eb755` |
| [Linux x64](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/portable1223/trial1/xlang-xrt25-linux-x64-927-r2.tar.gz) | `08c5fdb15329ffc28c3bc0a6e54c2c120c64ed5aac01f19e10e7a32ad590e61a` |

[离线手册](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/trial1222/trial1/xrt25-927-r2.html) · [启动本机 MCP 工具](../lib/bindings/xwork/examples/mcp_stdio_count.xl) · [验收记录](../dev/release-materials/provenance/xrt-trials927-r2-20261230.json)

解压到新的可写目录。在 Windows 执行 `.\xl.exe run extlibs/xwork/examples/mcp_stdio_count.xl`，在 Linux 执行 `./xl run extlibs/xwork/examples/mcp_stdio_count.xl`。两个进程通过标准输入输出交换消息，最终显示 `three books`。JIT 子进程只编译书目服务，保留原来的启动和请求时限。

本次修订只改动这一个程序及配套说明和手册。两端各自的 51 个二进制文件与原 927 版一致。跨平台比对了 927 个程序和 12 份辅助源码，内容完全一致。

Windows 检查了 939 份源码和 16,329 条扩展声明。25 个包导入成功，29 个包内程序与 8 个下载副本都通过 JIT 和独立运行，包含 MCP 的两种副本。原 35 项的源码、静态库和输出摘要均保持一致。Linux 运行记录单列。

## 2026-12-30 Linux 复验 XWORK 子智能体记录

[示例](../lib/bindings/xwork/examples/refresh_subagent.xl) · [Windows 对照](#2026-12-30-xwork-复用子智能体完整记录) · [Linux 复验记录](../dev/release-materials/provenance/xrt-work-refresh-linux-20261230.json)

在 Linux x64 的 926 版原生包上加载提交 `d5ad3ad11` 对应的 XWORK 绑定。开始前和结束后核对 6,017 个输入文件。教学范例、记录刷新测试和目录保活测试都通过自动、静态、动态三种链接，共 9 次 JIT 和 9 次独立运行。动态程序依赖 `libxwork_native.so`，其余两种不依赖该文件。

| 每轮替换目录并读取 | C 每轮分配 | xlang 每轮分配 | C 热调用中位数（微秒） | xlang 热调用中位数（微秒） |
| --- | ---: | ---: | ---: | ---: |
| 静态，新建记录 | 0 | 8 | 25.849 | 327.177 |
| 静态，复用记录 | 0 | 0 | 27.013 | 60.149 |
| 动态，新建记录 | 0 | 8 | 27.036 | 714.707 |
| 动态，复用记录 | 0 | 0 | 28.647 | 108.945 |

静态和动态各测四组，从 112 份进程输出复算结果。每组交替运行 7 对，每次先调用 1 次再调用 128 次。新建记录时 xlang 每轮多 8 次 XRT 分配。提前准备一条记录并反复调用 `subagentDefinitionAt(index, row)`，在首次和热调用中均与手写 C 一样，没有发生 XRT 分配或重分配。复用组不计准备记录的成本，读取数值和标志时没有复制字符串。以上耗时来自单核 QEMU 软件模拟，复用后仍存在时间差，不能据此推算原生机器的速度。

## 2026-12-30 Windows 927 的 258 组性能对照

[交互报告](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/paired1218/matched1/measure.html) · [逐包结果和差异记录](../dev/release-materials/provenance/xrt-bench-927-windows-20261230.json) · [试用包清单](../dev/release-materials/provenance/xrt-trial927-windows-20261230.json)

本次使用原版 927 试用包，测量前后核对了 2,012 个安装文件和 457 个测试输入。每组交替运行手写 C 与 xlang，共 7 对进程。每个进程记录首次调用和随后 128 次调用。已从 3,612 份进程输出独立重算中位数和逐对差异。重放生成的交互报告与首次生成的文件逐字节相同。

- 181 组在首次和热调用中，每一对的 XRT 分配与重分配次数都一致。另有 77 组的热调用分配中位数高于 C，涉及 13 个包。
- 新增 8 组 XWORK 子智能体读取测试。静态和动态链接下，新建记录每轮均多 8 次分配。改为提前创建记录后重复读取，静态热调用中位数从 34.83 微秒降至 6.67 微秒，动态从 33.49 微秒降至 6.63 微秒。复用时不复制字符串，XRT 分配次数与 C 同为零，耗时仍高于 C。另见 [Linux 复验](#2026-12-30-linux-复验-xwork-子智能体记录)。
- 与 926 版共有的 250 组中，只有 XWS-Server 的 4 组异步分发出现分配中位数变化。两版均在共享主机上测量，耗时仅供参考。

## 2026-12-30 复测 927 修订版的 IDE 和 Linux 程序

[Windows IDE 使用说明](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/desk1224/ready1/preview/README.md) · [读取查询参数](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/desk1224/ready1/preview/lessons/xhttp/examples/read_snapshot_at.xl) · [复用子智能体记录](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/desk1224/ready1/preview/lessons/xwork/examples/refresh_subagent.xl) · [验证记录](../dev/release-materials/provenance/xrt-trial927-r2-checks-20261230.json)

Windows 预览保留命令行包的 2,012 个文件，提供 927 个程序和 12 个辅助文件的可编辑副本。命令目录有 16,329 条扩展声明。用命令行试改副本时，查询结果从 `id 17` 变为 `id 28`，子智能体的工作内容从“整理索引”变为“整理分类”。两次修改都只改变了相应的输出行。

隐藏运行的 IDE 最终通过 36 个不同的任务，覆盖 25 个包。首轮有 5 项需要重跑，改用固定 3,600 帧后通过。下一轮的 XHTTP 查询参数拼接任务已完成，但帧数不符，XJWT 签发者与受众检查任务退出失败。两项关闭自动诊断后通过，再开启自动诊断并运行 4,800 帧也通过。原始失败日志保留，未更改 IDE 的等待上限。检查包括构建、执行、目标文件、退出状态和截图尺寸，未评定界面的视觉效果。

Linux 在单核 QEMU TCG 中重新解压同版归档，逐文件核对输入。25 个包的 35 个程序通过 JIT 和独立编译运行，另重复执行 36 次，逐字节比较输出。运行后复核原目录。两组抽查有 25 个共同程序。完整运行、性能和迁移验收另计。

## 2026-12-30 Windows 926 范例触发的原生调用

[逐包对比](../dev/release-materials/provenance/xrt-example-calls-926-20261230.json) · [逐函数记录](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/coverage1213/trial5/joined.json) · [计数器和输出](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/coverage1213/trial5/examples.zip)

24 个独立原生库的 917 个范例用动态链接 JIT 跑完。对每个程序重新核对了试用包源码和实际输出的摘要。3,352 个声明中，2,646 个由本包范例触发，114 个只由其他包的范例触发，547 个计数为零，45 个没有独立计数器。这里包括原生库内部调用，不能据此判断每个接口是否由范例直接调用。

与 900 版对照，两个版本的声明名称集合一致，命中数从 2,676 增至 2,760，原有命中全部保留。新增的 84 项分布在 XHTTP-Server 32 项、XHTTP 20 项、XHTTP-Client 17 项、XWORK 9 项、XWS 5 项和 XLLM-Session 1 项。XACME 常驻组件另计。后续契约测试在 XLLM 主动取消场景遇到断言失败，未计入本次范例结果。

## 2026-12-30 XLLM 主动取消与对端断开

[异步调用测试](../lib/bindings/xllm/test/async_call.xl) · [Windows 记录](../dev/release-materials/provenance/xrt-xllm-async-disconnect-20261230.json)

原用例发起取消，等 Future 完成后只接受接收错误。在 4.0 组件上复现时，返回的是请求取消，结果码和错误码分别为 `-3` 和 `5`。现在令牌取消和直接取消共用同一组断言，分别核对取消和接收中断的结果、错误详情与资源释放。新增对照请求让服务端读完请求后关闭连接，客户端没有发起取消，必须得到 `-1`、`3`、`headers` 和 `unexpected_eof`。

Windows 927 修订版使用本机回环运行。自动、静态、动态三种链接方式各通过 2 次 JIT 和 12 次独立程序运行，共 42 次。核对了编译输入、链接库和输出。更新了测试及包含测试文件的包摘要，未修改运行库。工具回归 199 项通过。

## 2026-12-30 Windows 927 版完整运行

从 [Windows 927 试用包](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/trial1217/trial1/xlang-xrt25-windows-x64-927.zip) 解压后，对 25 个包的 927 个程序逐一执行 JIT、静态编译和独立运行。1,854 次运行均与预期输出一致，未复用先前的程序。编译输入和 927 个不同的程序摘要均已核对，每例完成即回收编译文件。另有 12 份辅助源码不单独运行。

与 901 第二版的完整记录相比，本次多覆盖 26 个程序，原有程序中 0 个更新了预期输出。本轮包含 XWORK 复用子智能体记录。MCP 本机子进程范例的修订另行复测。见[完整运行回执](../dev/release-materials/provenance/xrt-runs927-windows-20261230.json)。

## 2026-12-30 恢复 Windows 精简 XRT 对象的匹配

[编译检查说明](xlang-compile-speed.md) · [验证记录](../dev/release-materials/provenance/xrt-trimmed-recipe-checks-20261230.json)

生成的 XRT 源码含有两段 Windows 共享线程条件编译指令。旧配方缺少这些行，导致控制台程序和 JSON 文件程序的完整源码摘要不匹配，编译器回退到源码编译。两个配方已按生成器输出同步。

在独立目录内重建了两个对象、4,570 项资源和测试编译器。控制台程序选中 `console`，JSON 文件程序选中 `json-files`。未列出的组合、包开启节回收、自定义包含路径和命令行开启节回收的四个用例都按预期从源码构建。六项均编译并运行通过。临时编译目录已删除。现有试用包和仓库运行目录仍用原编译器，需要重新构建才能使用此修复。

## 2026-12-30 XHTTP 等待上传许可

[范例](../lib/bindings/xhttp/examples/wait_for_continue.xl) · [交换器测试](../lib/bindings/xhttp/test/exchange_contract.xl) · [双平台记录](../dev/release-materials/provenance/xrt-http-continue-20261230.json)

在内存中模拟上传三字节正文。服务端返回 100 后提交正文，等待超时且调用方明确允许时也提交正文。收到 417 则跳过正文，线路上的正文字节数依次为 3、3、0。测试另外检查 103 不会放行正文，最终拒绝与下一条响应共用输入缓冲区时，处理过的字节数和剩余内容的长度一致。

两份源码用 927 修订版运行。Windows 通过 4 次 JIT 和 6 次独立程序运行，Linux 在 QEMU 中通过 6 次 JIT 和 18 次独立程序运行。另用 926 版的 Windows 插桩库核对调用，范例触发 52 个 XHTTP 声明，其中 3 个未被该版范例触发。新范例从主线读取，未改动旧压缩包。

## 2026-12-30 XOAUTH2 和 XJWT 核对一次性登录值

[离线范例](../lib/bindings/xoauth2/examples/verify_login_nonce.xl) · [使用说明](../lib/bindings/xoauth2/README.md) · [双平台记录](../dev/release-materials/provenance/xrt-verify-login-nonce-20261230.json)

XOAUTH2 第 13 课在内存中模拟服务商返回签名 ID 令牌。客户端用 XJWT 验证后，再把令牌里的 nonce 交给原客户端。第一次成功，第二次得到预期的错误码。没有访问外部服务。另用 926 版的插桩库核对到 2 次 `xoauth2NonceConsume` 调用，这是该版 XOAUTH2 范例未触发的最后一个声明。

使用 927 修订版的工具链和库运行新增源码。Windows 通过 6 次 JIT 和 9 次独立运行，Linux 在 QEMU 中通过 3 次 JIT 和 9 次独立运行。两端均核对了两种库的静态、动态链接输入。另将[主动取消和对端断开测试](../lib/bindings/xllm/test/async_call.xl)带到同版 Linux 工具链，3 次 JIT 和 9 次独立运行通过。工具回归 238 项通过。

## 2026-12-30 XHTTP-Server 临时路由索引

[预览路由优先级](../lib/bindings/xhttp-server/examples/preview_routes.xl) · [异常和分配失败测试](../lib/bindings/xhttp-server/test/scoped_index.xl) · [Windows 对照](../dev/release-materials/provenance/xrt-server-scoped-router-20261230.json)

`HttpRouter.scoped(config, preview)` 为同步回调创建临时索引，回调结束即销毁。可以在回调中注册路由、冻结索引并查询。超出作用域的引用会被拒绝。跨请求保留索引仍用 `HttpRouter.open`。新增功能需要这一版包源码与头文件，未改动 XRT、语言运行时或旧试用包。

在 927 修订版的私有副本内替换 XHTTP-Server 的语言绑定和内联头文件。自动、静态、动态链接共 12 次 JIT 和 18 次独立程序运行通过，覆盖容量限制、嵌套访问、过期别名、返回失败、抛出异常、逐次注入分配失败和重试。141 个上游声明通过既有分类检查。另有 240 项工具测试通过。

用同一程序对照创建、注册一条路由、冻结和销毁。静态与动态各做 7 对测量。每轮使用具名函数进入回调时，冷启动从 8 次分配降为 6 次，连续 128 轮从 1,024 次降为 768 次，与手写 C 一致。静态的 128 轮耗时中位数为 1.259 ms，C 为 0.978 ms，动态分别为 1.293 ms 和 0.980 ms。耗时仍有差距。第 14 版清单共有 260 个场景，现有 258 项完整报告仍按第 13 版复核。

## 2026-12-30 Linux 926 版跨平台抽查

[33 项运行记录](../dev/release-materials/provenance/xrt-linux926-runs-20261230.json) · [Windows 同版完整运行](#2026-12-30-windows-926-版完整运行)

在单核 QEMU TCG 中将 926 版 Linux 归档解压到包含中文和空格的路径。运行前后核对 1,987 个文件。来自 25 个包的 33 个程序全部通过 JIT 和独立运行，另有 8 项各重复执行 4 次。每个程序结束后清理独立程序和临时文件。逐项对照 Windows 同版记录，33 份范例源码的摘要一致，预期输出、JIT 输出和独立程序输出一致。此处未覆盖同版其余 893 个程序。

## 2026-12-30 上游模块清单复核

从锁定的 XRT `ca51cb40` 到 `da832798`，25 个扩展目录和 50 个发布头文件一致，25 个 xlang 包也分别匹配本地配方摘要。核心模块清单把 `examples/concurrency/coroutine_tour/main.c` 从 `coroutine` 调到 `coroutine_event`，模块顺序、依赖和源文件配置未变。核心单头文件另有改动，候选包仍配套原 SDK。

用 `python tools/snapshot_xrt_extlibs.py --xrt D:/git/xrt --ref da832798 --compare` 可查看 [差异明细](../dev/release-materials/provenance/xrt-upstream-modules-20261230.json)。其中 `coreManifestDelta.examplesOnly` 只描述模块清单。任何共享输入变动仍返回 1，原提交的 `--check`、`--compare` 均返回 0。未更新上游锁、声明清单或运行目录。

## 2026-12-30 Linux 临时路由索引

在 Linux x64 虚拟机用 927 修订版的工具链和原生库加载本次 XHTTP-Server 源码与头文件。路由范例和作用域测试均通过默认、静态、动态三种配置，合计 6 次 JIT、6 次独立构建和 18 次独立运行。测试覆盖离开作用域后访问、回调报错和分配失败重试。

静态和动态链接各测 7 对，临时索引与手写 C 首轮均分配 6 次，连续 128 轮均为 768 次。可长期持有的原接口分别为 8 次和 1,024 次。两种链接下 xlang 的耗时中位数仍较高，虚拟机时间只用于这一轮内部比较。[Linux 回执](../dev/release-materials/provenance/xrt-server-scoped-router-linux-20261230.json)单独记录了这组测量。

## 2026-12-30 双平台 930 版试用包与 IDE 工作副本

[Windows 压缩包](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/trial1231/trial1/xlang-xrt25-windows-x64-930.zip)和 [Linux 压缩包](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/portable1232/trial1/xlang-xrt25-linux-x64-930.tar.gz) 分别含 2,015 和 1,991 个文件。解压前后均按摘要核对。两端的 930 个程序和 12 个辅助文件与 [IDE 工作副本](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/desk1234/ready1/preview/lessons) 逐字节一致。按程序复制时，119 个程序需要多个文件，其中 25 个会带上其他包的源码。IDE 命令目录共 16,347 条扩展声明，新增 18 条与临时路由有关。

打开[离线手册](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/trial1231/trial1/xrt25-930.html)可检索 `preview_routes`、`wait_for_continue` 和 `verify_login_nonce`。三个程序均在 Windows 包内和下载后通过 JIT 与独立运行。试着交换两条路由的注册顺序，静态路径仍命中 11，带参数的路径命中 10。另两项练习分别把字段值从 17 改为 28、把“整理索引”改为“整理分类”。详见 [IDE 说明](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/desk1234/ready1/preview/README.md)。

Windows 本轮运行 32 个包内程序和 11 个下载副本，共 86 次。另对 942 份源码做了编译检查。这里的[试用包回执](../dev/release-materials/provenance/xrt-trial930-windows-20261230.json)只统计上述范围，完整回归、IDE 实际任务及 Linux 运行分开记录。未替换现用运行目录。

## 2026-12-30 查看相关用法的逐对测量

[交互报告](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/related1236/review3/compare.html)沿用 Windows 927 版的 258 组实测结果。选“有相关用法”可筛出 79 组。点击场景名，再展开对应的配对明细，可以在同一链接方式和测量阶段查看各自与 C 的比较。原始测量值和分配差异记录保持不变。

- 搜索 `subagent-row`，对照完整快照、复用输出记录和按值读取策略。需要保留旧目录时请选择快照。
- 搜索 `xhttp-server/static/visit`，对照返回方法名和模板、仅访问捕获参数和只比较参数值三种需求。
- 相关用法可能改变准备工作、返回内容或资源寿命。每组只与自己的 C 实现逐对比较，不能直接把两组耗时之差归为桥接开销。

[复核记录](../dev/release-materials/provenance/xrt-related-bench-20261230.json)涵盖 74 项测试和两种窗口宽度下的离线浏览器操作。

## 2026-12-30 Windows 927 修订版完整运行

从 [Windows 927 修订版](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/trial1222/trial1/xlang-xrt25-windows-x64-927-r2.zip)重新编译运行 25 个包的 927 个程序。每个程序各执行一次 JIT 和一次静态编译后的独立运行，1,854 次输出均符合预期。未复用原版产物，927 个独立程序的摘要均不相同。

对比[原版记录](#2026-12-30-windows-927-版完整运行)，只有 `xwork/examples/mcp_stdio_count.xl` 的范例源码发生变化，全部输出保持一致。运行目录已回收。[复核回执](../dev/release-materials/provenance/xrt-runs927-r2-windows-20261230.json)记录了压缩包和每包程序数。

## 2026-12-30 Windows 与 Linux 926 版逐项核对

25 个包的 3,352 个函数、118 种回调、1,190 种记录和 5,375 个字段在两端的核验清单一致。每端都用 JIT 和独立程序分别执行 3,073 个常量断言。3,296 个调用路径、4 个共享入口、9 个等价实现和 43 个常驻入口逐项相符，没有未分类声明。两端各自的 24 对静态和动态库按各自安装清单复核。

1,145 份 xlang 源码统一换行符后相同，其中 938 份范例文件原始字节也相同。Windows 另带 23 份栈探测、预加载和标准输入输出适配源码。共有文件中 173 份只差换行符，11 份平台宿主头文件有内容差异。[逐项核对回执](../dev/release-materials/provenance/xrt-platforms926-20261230.json)列出文件路径和两套原始记录。这里只核对接口和来源，函数行为、资源释放和性能需分别测试。

以下命令会重读压缩包和本地记录，不产生解压目录。71 项回归测试通过。另用 Windows 930 与 Linux 926 混合复测，即使接口统计相同，也会因源码集合不同而退出。

```powershell
$root = 'D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803'
python tools/check_xrt_platforms.py --windows "$root/trial1204/audit1" --windows-kit "$root/trial1204/trial1" --linux "$root/pass25e-552" --linux-kit "$root/portable1206/trial3"
```

## 2026-12-30 Windows 930 版接口与模块卸载

本轮从 Windows 930 压缩包重新建立 25 包的接口清单。核验 3,352 个函数、118 种回调、85 个回调字段、1,190 种记录和 5,375 个字段。核对静态库和动态库中的 3,307 个本地函数名。JIT、独立程序分别执行 3,073 个常量断言。3,296 个直接路径、4 个共享入口、9 个等价实现和 43 个常驻入口均可追溯。

每包选一个入门程序，执行动态 JIT，另按静态和动态链接分别构建独立程序与共享模块。25 条 JIT 输出与两种独立程序一致。50 个共享模块各调用两次，输出相符且已确认物理卸载。100 个产物摘要各不相同。测试结束后临时目录已移除，2,015 个包内文件未变。[接口及模块回执](../dev/release-materials/provenance/xrt-abi-linkage930-windows-20261230.json)不计入全量范例执行次数。

## 2026-12-30 Windows 930 的 260 组性能对照

[交互报告](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/related1236/latest1/compare.html) · [逐包记录](../dev/release-materials/provenance/xrt-bench-930-windows-20261230.json) · [试用包清单](../dev/release-materials/provenance/xrt-trial930-windows-20261230.json)

25 个扩展包共构建 59 个测量程序，覆盖 260 组场景。每组交替执行 7 对手写 C 和 xlang 进程，合计 3,640 个进程。每个进程分别测首次操作和连续 128 轮。重放记录并独立复算后，183 组在两个阶段每一对的 XRT 分配和重分配次数均相同。热循环中位数有 76 组较高，1 组较低。变化集中在 XWS-Server 异步分发，不能据此推断固定开销。

新增 XHTTP-Server 临时路由场景。静态、动态两种方式下，双方每轮都分配 6 次。静态方式下 C 和 xlang 每轮耗时中位数约为 7.97 和 10.01 微秒，动态方式下约为 8.18 和 10.06 微秒。共享主机上的时间仅供参考。报告可筛选 81 个带有相关用法的场景，分配相同不代表耗时相同。

## 2026-12-30 · MQTT 在复用缓冲区中读取一帧

[教学范例](../lib/bindings/xmqtt/examples/read_publish_prefix.xl)在同一块 32 字节缓冲区依次写入 10 字节和 8 字节的 PUBLISH。把实际长度传给 `payloadRange(frame, used)` 或 `payloadInto(output, frame, used)`，读取时不必裁剪输入，复制后按返回的字节数消费输出。原重载仍要求整个输入恰好是一帧。

[边界测试](../lib/bindings/xmqtt/test/publish_prefix.xl)覆盖相邻帧、二进制与空载荷、截断、越界、同一块内存和容量不足。Windows 上用 930 例工具链加载更新后的包，8 个范例和 5 个测试通过 JIT 及两种链接方式，独立程序共运行 78 次。原生路径审计仍为 227 个直接入口和 1 个等价转发。

[分配与耗时记录](../dev/release-materials/provenance/xrt-mqtt-prefix-windows-20261230.json)按链接方式及操作各交替运行 7 对。首次及随后 128 次读区间和复制的 XRT 分配、扩容均为零。动态链接连续 128 次读区间的中位总耗时为 xlang 206.3 微秒、C 20.6 微秒，复制为 321.8 和 21.1 微秒。计时包括 xlang 循环和断言，不能视为纯桥接耗时。Linux、下一版打包与统一复验待完成。

## 2026-12-30 Windows 930 版的隔离升级

[迁移清单和校验摘要](../dev/release-materials/provenance/xrt-upgrade930-windows-20261230.json)记录 218 个已有包的处理结果。保留 196 个，替换 8 个同名包，迁移 3 个依赖旧 HTTP 包的火山引擎包，移除 11 个旧包，再添加 17 个，副本中共 224 个包。25 个扩展可在同一程序导入，24 个原生归档完成链接，69 个运行时符号齐全。

选取 1,807 个教程中的 57 个，均通过且没有跳过。另通过 6 个 HTTP 应用、4 个 HTTP C 用例和 8 个 MQTT、Redis 用例。演练前后核对了现用工具链、扩展和范例目录的摘要。验证副本已删除。

现用 SDK 的 XRT 头文件与候选包不匹配，运行库还缺少 `xl6AcmeProviderIndexV1`、`xl6ForeignNetDeferViewsV1`、`xl6NetRefFromBytesV1`。另外保留了原环境 `xge_shape_ex` 要求 `_xge_native` 2.0、实际已有 3.0 的依赖冲突记录。本次未原地安装或发布。

## 2026-12-30 区分等价入口和目标函数的命中

[调用报告工具](../tools/check_xrt_workloads.py)在等价入口自身计数为零时，另列实际执行路径、目标函数名和各来源组在目标上的计数。两个入口使用同一实现时，无法仅凭实现的计数判断运行了哪个入口。统计总数保持原口径。

[926 版回放](../dev/release-materials/provenance/xrt-equivalent-targets-20261230.json)只使用契约测试和专项测试。XHTTP-Server 的路由注册及六个方法共用 `xrtHttpServerRouteEvents`，在 HTTP 服务端组和 WebSocket 服务端组分别命中 148 次和 39 次。中间件注册的目标 `xrtHttpServerUseOwned` 命中 30 次。XMQTT 的会话重置路径指向 `xmqttServerCompleteSessionCommit`，在 MQTT 专项命中 102 次。9 个等价入口仍各自计零。

## 2026-12-30 Windows 930 版 IDE 验证

[打开预览说明](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/desk1234/ready1/preview/README.md) · [临时路由索引](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/desk1234/ready1/preview/lessons/xhttp-server/examples/preview_routes.xl) · [验收摘要](../dev/release-materials/provenance/xrt-desktop930-windows-20261230.json)

Windows 预览包含试用包全部 2,015 个文件。范例副本含 930 个独立程序、12 个辅助文件，覆盖 119 个多文件程序和 25 个跨包程序。命令目录含 16,347 条扩展声明。

首次启动脚本引用旧的复制日志名，在启动 IDE 前退出。修正后使用隐藏窗口逐一运行 39 个任务，覆盖 25 个包，每项 4,800 帧。逐项复核源码、任务日志、目标程序和截图记录，结束后重新核对预览全部 3,333 个文件。没有评定界面视觉效果。命令行试改中，互换两条路由注册顺序仍然优先匹配固定路径，另外两项修改按预期改变查询结果和子智能体描述。

## 2026-12-30 Windows 926 版逐函数调用复核

[逐包结果](../dev/release-materials/provenance/xrt-workloads926-windows-20261230.json) · [逐函数来源](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/calls1228/join3/merged.json) · [常驻组件验证](../dev/release-materials/provenance/xrt-acme926-profile-20261230.json)

计数版以 926 版工具链、SDK 和包为基线，测试采用 `688e82618` 的异步取消修复。按产品和函数名去重，24 个动态库共观察到 3,298 条声明。其中 21 个包的全部声明都有计数。包括库内调用，不能据此推断所有分支都验证过。

| 来源 | 去重后新增 | 累计 |
| --- | ---: | ---: |
| 917 个范例 | 2,760 | 2,760 |
| 22 组、994 个契约测试 | 478 | 3,238 |
| HTTP、JWT、MQTT、OAuth、标准输入输出和存储专项 | 60 | 3,298 |

余下的 54 条声明按以下三类核对。

- 9 个等价入口本身计零。8 个 HTTP 服务端入口共用两个实现，1 个 MQTT 会话入口共用提交实现。三个目标均有计数，不给调用方重复加分。
- XLLM-Session 共享的两个令牌估算函数由 XLLM 计数。范例分别命中 163、729 次，契约测试分别命中 401、1,798 次。
- XACME 在 17 个常驻组件程序中命中 42/43。`Client.Issue` 调用 `xrtAcmeClientIssueEx` 并关闭备用证书链选项。`test/flow.xl` 在扩展入口记录了两次调用，简写函数 `xrtAcmeClientIssue` 保持零次。

复核时重读原始计数和输入摘要，再用更新后的报告工具逐项比对，3,352 条声明分类均一致。此结果仅对应 Windows 926 版。

## 2026-12-30 XMAIL 复用邮件头缓冲区

[范例](../lib/bindings/xmail/examples/reuse_header_buffer.xl) · [边界测试](../lib/bindings/xmail/test/header_value_into.xl) · [分配与时间记录](../dev/release-materials/provenance/xrt-mail-header-value-windows-20261230.json)

一次查找使用 `messageHeaderValueInto(output, wire, name, occurrence)`。反复读取时，用已解析邮件的 `headerValueInto(output, name, occurrence)`。两者按原始字节复制字段值，返回字段位置和长度。按 `Status` 区分缺失和空值，只读取输出前 `ValueBytes` 字节。测试覆盖重复字段、折行、空值、过小的缓冲区、解析上限、错误后的内容保留及关闭后的拒用。

Windows 上 4 个测试和 4 个范例通过 JIT 和两种链接方式，独立执行 48 次。静态与动态链接各交替运行 7 对。解析后取回键和值的旧用法每次分配 5 次。只把第二个同名字段的值写入预留缓冲区时，xlang 和 C 均无 XRT 分配和扩容。动态链接连续 128 次操作的中位总耗时为 233.5 和 41.4 微秒。计时含循环和断言。Linux 专项与新版打包另行验证。

## 2026-12-30 升级验证完成后自动清理

[升级工具](../tools/check_xrt_upgrade.py)的 `--out` 现在只保留 JSON 报告。每个教程完成后立即释放独立的编译目录。联合导入和各组应用也有自己的临时目录。最后复核运行目录和源文件，清理临时 SDK，成功后才生成 `verified.json`。校验失败或收到 Python 中断时也会退出临时目录。既有运行包、输入副本和历史报告保持原样。

[Windows 930 版实测](../dev/release-materials/provenance/xrt-upgrade-cleanup-windows-20261230.json)用相同的迁移输入和工具链重跑。57 个教程的源码、输出和依赖选择与上轮一致，25 包联合导入和 18 个应用及配套检查通过。输出目录只留下 7 份报告，共 58,267 字节。113 项工具测试通过，包括中断和保留无关内容。

## 2026-12-30 性能清单第 15 版

[新增场景与专项结果](../dev/release-materials/provenance/xrt-workloads15-bounded-reads-20261230.json)覆盖 XMAIL 的 `header-into` 和 XMQTT 的 `prefix_range`、`prefix_into`。按静态和动态链接分别统计，清单从 260 组增加到 266 组。第 1 至 14 版按原清单读取。上方性能表仍采用已有的完整测量。

MQTT 用同一条 10 字节 PUBLISH 做对照。带长度的读法把后续 2 字节 PINGREQ 留在输入缓冲区中，C 直接读取前一帧。Windows 另跑了原来的整帧查询和复制。每种链接方式、每种读法各 7 对进程，首次和连续 128 次调用均没有 XRT 分配或扩容。

## 2026-12-30 Windows 930 版完整运行

[逐包数量和摘要](../dev/release-materials/provenance/xrt-runs930-windows-20261230.json) · [逐条结果](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/trial1231/full1/cases/report.json)

从已核对的归档重新解压，25 个包的 930 个程序全部通过 JIT 和静态编译后的独立运行，共 1,860 次输出检查。每个程序重新编译，930 个产物摘要各不相同。12 个辅助源码文件单独计数。结束后复核原目录和归档，逐程序的编译目录均已清理。

与 927 修订版共有的 927 个程序输出一致。新增的三个程序分别验证了上传前的继续、超时和拒绝路径，登录请求中 nonce 的一次性检查，以及临时路由索引的静态路径优先规则。

## 2026-12-30 应用和兼容性验证逐例清理

HTTP、HTTP C、MQTT 和 Redis 配套程序及旧包兼容测试现在逐例创建临时目录。每个程序结束就清理可执行文件、输入清单和过程日志，后一个程序开始时前一个目录已释放。应用验证只留下 JSON 摘要。独立运行 `check_extlib_protocols.py` 也会在退出时清理整组临时目录。

[Windows 930 版实测](../dev/release-materials/provenance/xrt-applications-cleanup-windows-20261230.json)通过 4 个 HTTP C、6 个 HTTP 应用、8 个配套程序和 17 项兼容测试。后者包含重复的 8 个配套程序，共覆盖 27 个不同程序。HTTP C 独立程序各重复运行 5 次。复核 SDK 的 2,015 个文件均未变化。152 项工具测试通过，包含执行中断、输出不符、逐次清理和无关文件保留。

## 2026-12-30 双平台 932 版试用包与 IDE 工作副本

[Windows 试用包](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/trial1246/trial1/xlang-xrt25-windows-x64-932.zip)含 2,017 个文件，[Linux 试用包](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/portable1247/trial1/xlang-xrt25-linux-x64-932.tar.gz)含 1,993 个。两端及 [IDE 工作副本](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/desk1250/ready1/preview/lessons) 的 932 个程序和 12 个辅助文件逐字节一致。逐个复制后，119 个程序用到多个文件，其中 25 个需要其他包的源码。IDE 命令目录有 16,353 条扩展声明，较 930 版新增 6 条。

在[离线手册](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/trial1246/trial1/xrt25-932.html)查找 `read_publish_prefix`，只把第二帧的载荷从 42 改为 65。第一帧的长度和内容应保持原样。再打开 `reuse_header_buffer`，把第二个标签从 `red` 改为 `blue`。复用的缓冲区应返回 4 个字节，首字节为 98，空值和缺失仍有区别。两项改动均已在副本实测，见 [IDE 说明](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/desk1250/ready1/preview/README.md)。

[Windows 验收记录](../dev/release-materials/provenance/xrt-trial932-windows-20261230.json)包含 25 包联合导入、944 份源码检查、34 个包内程序和 13 份下载副本。后两组都通过 JIT 和独立运行。Linux 本次核对包内容，执行、Windows 全量运行和 IDE 界面任务分开记录。现用运行目录保持原样。

## 2026-12-30 XMAIL 复制指定分段的原始正文

[范例](../lib/bindings/xmail/examples/copy_part_body.xl) · [边界测试](../lib/bindings/xmail/test/part_body_into.xl) · [静态和动态对照](../dev/release-materials/provenance/xrt-mail-part-body-windows-20261230.json)

`messagePartBodyInto` 和 `MessageView.partBodyInto` 在检查完这一层所有分段后才写入已有的缓冲区。收到空段和找不到段时都写入零字节，用 `Status` 区分。分段长度只取 `BodyBytes`，不包括分隔线，也没有经过传输解码。测试检查了正文中的零字节、输出区尾部保留、后续分段损坏、容量和解析上限、分配故障注入及关闭后拒用。

在 Windows 932 版工具链上单独替换 XMAIL 的声明和内联头。5 个测试和 5 个范例通过 JIT、静态和动态链接，独立程序运行 60 次。两种链接各交替运行 7 对，解析并复制第二段正文时双方 XRT 分配和扩容次数均为零。连续 128 次操作，动态链接下 xlang 和手写 C 的中位总耗时为 244.5 和 43.8 微秒，静态链接为 239.0 和 42.8 微秒。C 端在原生函数内循环。只需定位时可用 `messagePartInfo`，不需要复制正文。Linux 专项和整包验证另记。

## 2026-12-30 在 Windows 复核 Linux 和 Windows 926 版性能记录

[双平台对照](../dev/release-materials/provenance/xrt-bench-926-linux-20261230.json)覆盖 25 个包、250 组场景。每端 59 个程序，交替运行 7 对，共 3,500 个进程。每个进程分别记录首次调用和连续 128 次调用。两端同样的 175 组在全部样本中与手写 C 的 XRT 分配和扩容次数相同。其余 75 组至少有一对不同，其中 6 组的差异明细在两端也不同，涉及 XHTTP-Client 的 `open` 和 XWS-Server 的 `dispatch`、`dispatch_copy`，各有静态与动态两种链接。Linux 在 QEMU 内执行，未用模拟环境的耗时判断原生速度。

原编译目录清理后，在 Windows 上从压缩包和指定提交恢复输入，逐项核对二进制摘要、编译记录和样本。457 份对照测试输入及另外 6 个被引用的范例中，462 份只差换行符，1 份字节相同。重放时分别使用各自原始字节，复算结果与两端原始报告相符。194 项工具测试通过。

`tools/check_xrt_bench.py --verify-only --recorded-roots` 的两个位置参数依次填写原仓库和原 SDK 的绝对路径。路径格式需与记录的系统一致。`--xl` 指向本机解压的原工具链，例如 Linux 记录使用包内的 `xl`。重放只读取文件，不执行该程序。新建的临时目录在验证结束后清理。

## 2026-12-30 Linux 930 版代表程序

[Linux 930 版压缩包](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/portable1232/trial1/xlang-xrt25-linux-x64-930.tar.gz) · [验证记录](../dev/release-materials/provenance/xrt-linux930-runs-20261230.json)

在 QEMU 的 Linux x64 环境解压并复核 1,991 个文件。25 个包共选取 38 个独立程序，全部通过 JIT、独立编译和运行。13 个程序增加 42 次重复运行，独立程序合计运行 80 次。包括临时路由、等待上传许可、核对 nonce、刷新子智能体和本地 MCP 标准输入输出。每个程序的源码摘要和预期输出都与 Windows 930 版完整记录相符。执行目录、解压目录和虚拟机临时覆盖文件均已清理。

## 2026-12-30 统一对照清单第 16 版

[Windows XMAIL 报告](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/workloads1255/mail1/measure.html) · [验证记录](../dev/release-materials/provenance/xrt-mail-workload16-windows-20261230.json)

对照清单加入 `part-into` 的静态和动态链接，总计 268 组。第 1 至 15 版仍按各自的场景列表复核。只需定位正文时，报告可跳到 `part-info` 查看读取原始邮件的用法。

本轮只测 XMAIL。18 组场景各运行 7 对，共 252 个独立进程。12 组的首次调用和热调用分配、扩容次数都逐对相同。其余 6 组为两种链接下的 `inspect`、`lookup`、`multipart`。复制分段正文时两端都没有 XRT 分配。动态链接热调用每次中位耗时为 xlang 2.032 微秒、手写 C 0.337 微秒。原始记录复算后分配明细和 HTML 一致。241 项工具测试通过。

## 2026-12-30 Windows 932 版接口与模块卸载

[验收记录](../dev/release-materials/provenance/xrt-abi-linkage932-windows-20261230.json)核对了 25 个包的 3,352 个函数、118 种回调、1,190 种记录和 5,375 个字段。3,073 个常量分别通过 JIT 和独立程序断言。第一次导出时声明清单用了 CRLF，严格校验发现与仓库摘要不符。第二次用提交中的原始字节重跑。两份调用路径报告逐字节一致，接口报告中仅清单摘要、重新编译的常量测试程序及其输入摘要变化。

每包选一个入门程序。25 次动态 JIT、50 个独立程序和 50 个共享模块通过，静态与动态各一套。每个共享模块都调用两次，输出与对应独立程序一致，再确认已实际卸载。复核 100 个不同产物的摘要，2,017 个安装文件未变化。53 项工具测试通过，临时编译、解压目录均已清理。

## 2026-12-30 Windows 932 的 266 组性能对照

[交互报告](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/table1259/view1/compare.html) · [逐包记录](../dev/release-materials/provenance/xrt-bench-932-windows-20261230.json) · [试用包清单](../dev/release-materials/provenance/xrt-trial932-windows-20261230.json)

使用 932 版的 25 个包和第 15 版对照清单。59 个程序、266 组场景，每组交替运行 7 对，共 3,724 个进程。190 组首次调用的分配和扩容次数逐对一致，189 组同时满足首次与热调用。按热调用中位数，另有 77 组 xlang 分配较多。与上版共有的场景中，分配中位数变化集中在 XWS-Server 的分发和复制分发，涉及两种链接方式。

新增的 6 组涉及读取邮件头、按有效长度定位和复制 MQTT 载荷，双方都没有 XRT 分配或扩容。动态链接下，定位 MQTT 载荷每次热调用中位耗时约为 xlang 1.60 微秒、C 0.15 微秒。计时包含循环、断言与共享主机负载。报告提供 85 个相关用法，已在 1,366 和 390 像素宽度离线核对明细和筛选。

进度表现在也可核对紧邻压缩包保存的原始编译报告。按记录中的归档位置精确匹配，若另有暂存副本，两份摘要必须一致。历史报告未改动。

## 2026-12-30 Windows 与 Linux 930 版逐项核对

25 个包的 3,352 个函数、118 种回调、1,190 种记录和 5,375 个字段在两端的核验清单一致。每端都用 JIT 和独立程序分别执行 3,073 个常量断言。3,296 个调用路径、4 个共享入口、9 个等价实现和 43 个常驻入口逐项相符，没有未分类声明。两端各自的 24 对静态和动态库按各自安装清单复核。

1,149 份 xlang 源码统一换行符后相同，其中 942 份范例文件原始字节也相同。Windows 另带 23 份栈探测、预加载和标准输入输出适配源码。共有文件中 173 份只差换行符，11 份平台宿主头文件有内容差异。[逐项核对回执](../dev/release-materials/provenance/xrt-platforms930-20261230.json)列出文件路径和两套原始记录。这里只核对接口和来源，函数行为、资源释放和性能需分别测试。

以下命令会重读压缩包和本地记录，不产生解压目录。另用 Windows 932 与 Linux 930 混合复测，即使接口统计相同，也会因源码集合不同而退出。

```powershell
$root = 'D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803'
python tools/check_xrt_platforms.py --windows "$root/trial1231/audit1" --windows-kit "$root/trial1231/trial1" --linux "$root/pass25e-564" --linux-kit "$root/portable1232/trial1"
```

## 2026-12-30 XMAIL 缓冲区借用对照

使用含有 `messagePartBodyInto` 的 933 版解压目录，运行 `python tools/check_xmail_span_cost.py --xl <xl的完整路径> --report span.json`。每种链接方式都在同一份独立程序上轮换六个操作，每个操作分别出现在六个位置，正反各一轮。每个进程记首次调用和随后 512 次的总耗时。命令检查方法编号、实际次数、XRT 分配计数和输出，包括缓冲区尾部的哨兵字节。临时程序在每个链接模式结束时清理。

| Windows 热调用中位数，微秒/次 | bytes 视图 | bytes 只读跨度 | Buffer 只读 | Buffer 写入 | 分段信息 | 分段正文写入 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 动态链接 | 0.118 | 0.198 | 1.360 | 1.392 | 0.579 | 1.828 |
| 静态链接 | 0.114 | 0.181 | 1.336 | 1.405 | 0.567 | 1.884 |

144 个进程的计时区间内均未新增 XRT 分配或重分配。`bytes` 和 `Buffer` 以相同的只读指针和长度签名调用同一个 C 函数时，差值约 1.16 微秒，说明即使去掉 MIME 解析，借用路径仍有耗时。这里没有拆分句柄、引用计数和执行上下文各自的成本。计时随宿主负载变化，不设固定耗时门槛。另跑过 11 组原有邮件消息对照与 131 项回归测试。[记录及原始采样摘要](../dev/release-materials/provenance/xrt-xmail-span-cost-20261230.json)。

## 2026-12-30 双平台 933 版试用包与 IDE 工作副本

[Windows 试用包](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/trial1256/trial1/xlang-xrt25-windows-x64-933.zip)含 2,018 个文件，[Linux 试用包](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/portable1257/trial1/xlang-xrt25-linux-x64-933.tar.gz)含 1,994 个。两端及 [IDE 工作副本](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/desk1258/ready1/preview/lessons) 的 933 个程序和 12 个辅助文件逐字节一致。逐个复制后，119 个程序用到多个文件，其中 25 个需要其他包的源码。IDE 命令目录有 16,355 条扩展声明，较 932 版新增 2 条。

在[离线手册](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/trial1256/trial1/xrt25-933.html)查找 `copy_part_body`。第一次读取 4 字节说明文字，第二次复用同一缓冲区，按返回长度读取 3 字节正文。把第二段开头的 `A` 改成 `B`，首字节从 65 变为 66，后两个字节仍是 0 和 255。原文和改动均已在副本上运行，见 [IDE 说明](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/desk1258/ready1/preview/README.md)。

[Windows 验收记录](../dev/release-materials/provenance/xrt-trial933-windows-20261230.json)包含 25 包联合导入、945 份源码检查、35 个包内程序和 14 份下载副本。后两组都通过 JIT 和独立运行。Linux 本次核对包内容，执行、Windows 全量运行和 IDE 界面任务分开记录。现用运行目录保持原样。

## 2026-12-30 Windows 933 版接口与模块卸载

[验收记录](../dev/release-materials/provenance/xrt-abi-linkage933-windows-20261230.json)核对了 25 个包的 3,352 个函数、118 种回调、1,190 种记录和 5,375 个字段。3,073 个常量分别通过 JIT 和独立程序断言。声明清单逐字节匹配仓库记录。与 932 版对照，所选原生库和入门程序输出保持一致。

每包选一个入门程序。25 次动态 JIT、50 个独立程序和 50 个共享模块通过，静态与动态各一套。每个共享模块都调用两次，输出与对应独立程序一致，再确认已实际卸载。复核 100 个不同产物的摘要，2,018 个安装文件未变化。53 项工具测试通过，临时编译、解压目录均已清理。

## 2026-12-30 XHTTP-Server 复制路由参数

[范例](../lib/bindings/xhttp-server/examples/copy_route_parameter.xl) · [边界测试](../lib/bindings/xhttp-server/test/route_parameter_into.xl) · [Windows 验收与性能记录](../dev/release-materials/provenance/xrt-server-route-copy-windows-20261230.json)

在路由回调内调用 `params.valueInto(name, output)`，按名称把原始参数复制到已有的缓冲区。目标太小时返回所需长度，不写入部分数据。只有命中时才按返回长度读取。范例先处理 `a%2Fb/c`，保留转义，改为 `abc` 后不再需要重试。回调结束后输出仍有效，之前的参数视图拒绝访问。

使用 933 版 Windows 工具链和原生库，替换声明和内联头。5 个测试与 5 个范例都通过 JIT、静态和动态链接，独立程序运行 60 次。教学修改通过 JIT 和静态链接，另有 177 项工具测试通过。Linux 专项另行记录。

在内存中匹配路由并保留两字节参数，每种链接方式各测 7 对，分别比较首次与连续 128 次操作。复用输出区后，xlang 的每次 XRT 分配从 1 次降至 0 次。动态链接下每次热调用的中位耗时从 4.44 微秒升至 7.79 微秒，手写 C 写入耗时 0.27 微秒。静态链接分别为 4.40、7.42 和 0.28 微秒。C 在原生函数内循环。短参数只需比较时可用 `matches`，需要独立字节串时仍可用 `value`。

## 2026-12-30 Linux 按有效长度读取 MQTT 载荷

在 Linux x64 虚拟机内解压 930 版试用包，核对全部文件后替换 XMQTT 的语言声明与内联头。输入为两次复用的接收缓冲区。[教学程序](../lib/bindings/xmqtt/examples/read_publish_prefix.xl)第一次读取 10 字节报文，载荷含零字节和 255。第二次只让解析器看前 8 字节，输出 42，尾部旧数据不参与解析。

教学程序、有效长度边界和原有分配失败恢复测试都在自动、静态和动态三种链接设置下通过 JIT 和独立编译。9 次构建各运行 3 次，27 次输出符合预期。载荷定位和复制分别按两种链接方式各跑 7 对。每对比较首次和连续 128 次调用，共 56 个进程。与 [Windows](../dev/release-materials/provenance/xrt-mqtt-prefix-windows-20261230.json) 一致，计时区内手写 C 和 xlang 均未新增 XRT 分配或扩容。[Linux 记录](../dev/release-materials/provenance/xrt-mqtt-prefix-linux-20261230.json)保留虚拟机原始耗时，不能用它估算实体机速度。

## 2026-12-30 统一对照清单第 17 版

[Windows XHTTP-Server 报告](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/workloads1267/route2/measure.html) · [验证记录](../dev/release-materials/provenance/xrt-route-workload17-windows-20261230.json)

新增路由参数写入已有缓冲区的两种链接方式，总计 270 组场景。第 1 至 16 版仍按原清单复核。在报告里从 `into` 可以跳到 `copied`，对比保留两字节参数时两种写法的分配与耗时。

本轮只测 XHTTP-Server。42 组场景各运行 7 对，共 588 个独立进程。26 组首次和热调用的分配与扩容次数都逐对一致，包含新增的两组。其余 16 组涉及捕获参数、索引创建、方法列表和保留引用等操作。重放原始记录得到相同的分配明细和 HTML。179 项工具测试通过。

## 2026-12-30 Linux 重用邮件头缓冲区

在 Linux x64 虚拟机中用 930 版工具链和原生库验证[复用邮件头缓冲区](../lib/bindings/xmail/examples/reuse_header_buffer.xl)。两次读取同名字段分别得到 5 字节和 3 字节，能区分空字段和缺少字段。范例、缓冲区边界及消息位置测试均在自动、静态与动态链接设置下通过 JIT 和独立编译，9 次构建合计运行 27 次。

[Linux 原始记录与摘要](../dev/release-materials/provenance/xrt-mail-header-value-linux-20261230.json)和 [Windows 对照](../dev/release-materials/provenance/xrt-mail-header-value-windows-20261230.json)使用相同的测试源码。两种链接方式分别运行 3 组，每组 7 对进程。首次和连续 128 次调用中，定位字段和写入已有缓冲区均未新增 XRT 分配或扩容。取回独立键值的写法每次产生 5 次 XRT 分配。两端的分配结果相同，虚拟机耗时只作为原始测量保留。

## 2026-12-30 Windows 932 版完整运行

[逐包数量和摘要](../dev/release-materials/provenance/xrt-runs932-windows-20261230.json) · [逐条结果](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/trial1246/full1/cases/report.json)

从已核对的归档重新解压，25 个包的 932 个程序全部通过 JIT 和静态编译后的独立运行，共 1,864 次输出检查。每个程序重新编译，932 个产物摘要各不相同。12 个辅助源码文件单独计数。结束后复核原目录和归档，逐程序的编译目录均已清理。

与 930 版共有的 930 个程序输出一致。原有两份绑定文件更新，其他共有的 xlang 源文件未变。新增程序分别验证邮件头缓冲区复用和按有效长度读取 MQTT 载荷。

## 2026-12-30 MQTT 与共享模块验证目录回收

`tools/check_xrt_mqtt_kit.py` 每次检查源码、JIT 运行和独立程序运行都使用单独的临时目录。`tools/check_xrt_shared_consumer.py` 每测完一种链接方式就删除对应的模块、依赖副本和编译输入报告，整组结束时回收临时源码。成功只留下 `report.json`。加载失败时保留对应链接方式下的 `loader-failure.json`，可查看退出码和标准流。

[Windows 933 版验证](../dev/release-materials/provenance/xrt-validation-cleanup-windows-20261230.json)通过 51 个 MQTT 源文件检查。TCP、TLS 和 WebSocket 回环各通过 JIT、自动链接、静态和动态链接。XMAIL 分段正文和 MQTT 有效长度测试的 4 个共享模块分别调用两次，均确认卸载。143 项工具测试通过，包含中断编译后的清理与加载失败记录保留。

## 2026-12-30 Windows IDE 超时清理

932 版首轮运行 `xredis/client_ping.xl` 时，隐藏 IDE 超过 780 秒，退出期间语言服务仍在运行。这一轮按失败记录。现在 `tools/check_xrt_desktop.py` 为每次任务创建独立的 Windows 作业对象。启动器加入作业后才能运行 IDE。输出写入临时文件，避免管道被子进程持有而无法读到结尾。任务正常结束、超时或中断时关闭作业，清理范围只限这次启动的进程和工作目录。Windows 尚未释放文件锁时，最多重试清理 10 秒，仍失败则报告错误。

[清理与复测记录](../dev/release-materials/provenance/xrt-gui-job-cleanup-windows-20261230.json)包括 72 项测试和两次真实的 IDE 运行。先用 10,000 帧和 15 秒限时触发超时，确认任务目录已回收。再按原设置运行同一范例，构建和运行状态均成功，返回 0，恰好渲染 4,800 帧。保留截图与日志，运行目录摘要未变。固定帧数的上限与 IDE 一致，超过 10,000 帧会在创建工作目录前报错。这项改动只涉及验证工具。

## 2026-12-30 双平台 934 版试用包与 IDE 工作副本

[Windows 试用包](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/trial1268/trial1/xlang-xrt25-windows-x64-934.zip)含 2,019 个文件，[Linux 试用包](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/portable1269/trial1/xlang-xrt25-linux-x64-934.tar.gz)含 1,995 个。两端及 [IDE 工作副本](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/desk1270/ready1/preview/lessons) 的 934 个程序和 12 个辅助文件逐字节一致。逐个复制后，119 个程序用到多个文件，其中 25 个需要其他包的源码。IDE 命令目录有 16,356 条扩展声明，较 933 版新增 `HttpRouteParams.valueInto` 一条。

在[离线手册](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/trial1268/trial1/xrt25-934.html)查找 `copy_route_parameter`。4 字节的缓冲区装不下 `a%2Fb/c` 时，先取所需长度，再在回调内扩容重试。程序显示 `bytes 7` 和 `escaped true`。改用三字节普通路径后显示 `bytes 3` 和 `escaped false`。两次均已在副本上运行，见 [IDE 说明](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/desk1270/ready1/preview/README.md)。

[Windows 验收记录](../dev/release-materials/provenance/xrt-trial934-windows-20261230.json)包含 25 包联合导入、946 份源码检查、36 个包内程序和 15 份下载副本。后两组都通过 JIT 和独立运行。Linux 本次核对包内容，执行、Windows 全量运行和 IDE 界面任务分开记录。现用运行目录保持原样。

## 2026-12-30 Windows 934 版接口与模块卸载

[验收记录](../dev/release-materials/provenance/xrt-abi-linkage934-windows-20261230.json)核对了 25 个包的 3,352 个函数、118 种回调、1,190 种记录和 5,375 个字段。3,073 个常量分别通过 JIT 和独立程序断言。声明清单逐字节匹配仓库记录。与 933 版对照，所选原生库和入门程序输出保持一致。

每包选一个入门程序。25 次动态 JIT、50 个独立程序和 50 个共享模块通过，静态与动态各一套。每个共享模块都调用两次，输出与对应独立程序一致，再确认已实际卸载。复核 100 个不同产物的摘要，2,019 个安装文件未变化。53 项工具测试通过，临时编译、解压目录均已清理。

## 2026-12-30 单包性能测试的临时文件回收

24 个共用同一入口的测试命令现在只向新的 `--out` 目录写入 `inputs.json` 和各场景的 `samples.jsonl`、`report.json`。程序退出后先核对编译器记录与实际程序的摘要，再逐项检查原始采样。可执行文件、动态库副本、临时编译文件和邮件用例生成的源码随任务清理。全包对照仍在程序存在时独立复核，原有报告可按原格式复验。

[Windows 验收记录](../dev/release-materials/provenance/xrt-bench-cleanup-windows-20261230.json)覆盖 934 版的路由参数复制和邮件局部变量对照。静态与动态共编译 4 个程序、运行 10 组场景和 40 个采样进程。逐项重算统计值，核实临时目录已删除。117 项测试通过，含编译错误、中断、记录不匹配、输出目录已存在和运行中被另一个任务创建。

## 2026-12-30 Windows 934 版的隔离升级

[迁移清单和校验摘要](../dev/release-materials/provenance/xrt-upgrade934-windows-20261230.json)记录 218 个已有包的处理结果。保留 196 个，替换 8 个同名包，迁移 3 个依赖旧 HTTP 包的火山引擎包，移除 11 个旧包，再添加 17 个，副本中共 224 个包。25 个扩展可在同一程序导入，24 个原生归档完成链接，69 个运行时符号齐全。

选取 1,807 个教程中的 57 个，均通过且没有跳过。另通过 6 个 HTTP 应用、4 个 HTTP C 用例和 8 个 MQTT、Redis 用例。演练前后核对了现用工具链、扩展和范例目录的摘要。验证副本已删除。

现用 SDK 的 XRT 头文件与候选包不匹配，运行库还缺少 `xl6AcmeProviderIndexV1`、`xl6ForeignNetDeferViewsV1`、`xl6NetRefFromBytesV1`。另外保留了原环境 `xge_shape_ex` 要求 `_xge_native` 2.0、实际已有 3.0 的依赖冲突记录。本次未原地安装或发布。

## 2026-12-30 XHTTP-Server 略过空段再分配发送描述符

[分段响应范例](../lib/bindings/xhttp-server/examples/send_response_parts.xl)给可选响应头留了一个空位置。调用 `respondRawRefs` 时，前八个非空段直接使用栈上的描述符。第九个非空段才申请数组，申请失败会释放前八个引用。[回环测试](../lib/bindings/xhttp-server/test/wire_contract.xl)在失败后用原数组重试，并在提交后替换数组元素，客户端收到的状态行、响应头和正文仍逐字节匹配。

对 12 个位置的 4,096 种空段组合各提交一次，描述符数组的堆分配从 4,096 次降至 299 次。另逐项模拟分配、读取、保留和发送失败。两个版本共 40,960 次隔离调用，引用均已释放。用 `python -B -m unittest discover -s tools -p test_check_xhttp_server_vectors.py` 可检查新版的分配边界、顺序和回收。这项计数只包含适配器的描述符分配。

[Windows 验收记录](../dev/release-materials/provenance/xrt-http-response-vectors-20261230.json)使用 934 版的工具链和原生库，单独替换发送适配器和范例。1 个测试、4 个范例通过 JIT、动态与静态编译，独立运行 30 次，另有 185 项工具测试通过。Linux 专项另行记录。

## 2026-12-30 Windows 932 版 IDE 验证

[使用说明](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/desk1250/ready1/preview/README.md) · [可编辑的范例](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/desk1250/ready1/preview/lessons) · [逐次运行记录](../dev/release-materials/provenance/xrt-desktop932-windows-20261230.json)

从 25 个包选取的 41 个不同任务均已在独立的 IDE 副本上编译并运行，返回码为 0，帧数为 4,800。逐一复核目标文件、源码、日志和 1,280 × 820 截图，最后核对预览的 3,337 个文件。范例副本有 932 个独立程序和 12 个辅助文件。可试改邮件头第二个标签或 MQTT 载荷的末字节。

首次有 21 个任务通过，9 个程序成功退出但渲染超过指定帧数，Redis 任务超时，另外 10 个任务未启动。第二轮通过 18 个，HTTP 和 SMTP 各一次超过帧数。最后两个任务用带进程回收的工具重跑后通过。三轮均使用默认诊断设置。超时和超帧均未计入通过数，原始失败记录保留。没有评定界面视觉效果。

## 2026-12-30 Windows 933 的 268 组性能对照

[交互报告](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/table1281/view1/compare.html) · [逐包记录](../dev/release-materials/provenance/xrt-bench-933-windows-20261230.json) · [试用包清单](../dev/release-materials/provenance/xrt-trial933-windows-20261230.json)

使用 933 版的 25 个包与第 16 版对照清单。59 个程序、268 组场景，每组交替运行 7 对，共 3,752 个采样进程。191 组的 XRT 分配和扩容次数在首次与连续调用时都逐对一致。按热调用中位数统计，76 组 xlang 分配更多，另 1 组更少。与 932 版共有的场景中，分配中位数变化集中在 XWS-Server 的四组分发测试。动态链接的 `dispatch` 场景中，xlang 和 C 每 128 次相差 4 次分配。计数包括并发的客户端工作，不能据此认定 xlang 少分配。

新增的两组测试把邮件分段正文复制到已有缓冲区，静态和动态链接下都没有 XRT 分配或扩容。动态链接的热调用中位耗时为 xlang 1.97 微秒、C 0.35 微秒。计时包含循环、断言和共享主机负载。原始记录已经重新计算，报告中的 87 个场景可查看相关用法，已在宽 1,366 和 390 像素的离线浏览器核对。

## 2026-12-30 按包核对两个平台的分配次数

[逐包对照表](xrt-allocation-platforms.md)取自同一版本的两端记录。926 版中各有 175 组首次和热调用都与手写 C 一致，两端通过的场景集合也相同。另有 6 组的具体差异记录不同，涉及 HTTP 客户端的连接和 WebSocket 服务端的分发。每组均在各自平台与 C 比较，表中未对比虚拟机和主机的耗时。

在仓库根目录运行以下命令即可核对表中数据。还原了外部材料时，可再传入 `--linux-pairs` 和同版 `linux.json`，检查每个差异的组号、阶段和计数。两个模式都已通过，[核对记录](../dev/release-materials/provenance/xrt-allocation-platform-table-20261230.json)列出了本次使用的文件摘要和测试数。

```powershell
python -B tools/check_xrt_allocation_platforms.py dev/release-materials/provenance/xrt-bench-926-linux-20261230.json --check docs/xrt-allocation-platforms.md
```

## 2026-12-30 只保留范例检查报告

`tools/check_xrt_examples.py --report-only` 先在独立目录检查全部包，结束后删除编译器、头文件、扩展和临时文件的副本。默认模式仅在整组通过时交付组包目录，便于后续运行和生成手册。范例检查失败会留下诊断报告，联合导入未通过时不生成组包目录。输入目录和已有结果均不覆盖。

用 934 版 Windows 工具链检查主线 25 个源码包，联合导入和 912 个程序、10 个辅助文件全部通过。另一次加入不存在的包名，确认编译器报告缺失导入，失败目录和工具链副本已清理。234 项工具测试通过。[验收记录](../dev/release-materials/provenance/xrt-lesson-check-cleanup-20261230.json)按源码包统计，不含只随原生安装包提供的课程。

## 2026-12-30 独立性能命令用完即清理

对 XCRON、XHTTP、XHTTP-Client、XHTTP-Policy、XJWT、XMQTT 的三项检查、XOAUTH2 和 XWS-Client，命令行的 `--out` 只接收报告、编译输入清单和每轮的日志。程序和随附动态库用完即删除。编译、统计或记录校验失败时回收整个临时目录，不覆盖已有结果。供其他工具调用的 `bench()` 仍由调用方管理输出。

124 项回归通过。用 Windows 934 版工具链实跑，首轮 9 个命令通过，保留 32 份日志。XHTTP-Policy 首轮暴露公共后缀测试的轮次顺序错误，失败目录已删除。修正采样顺序后，静态和动态两次复验又通过 8 组。逐项确认原程序目录已删除。[输入、结果和失败记录](../dev/release-materials/provenance/xrt-standalone-bench-cleanup-20261230.json)

## 2026-12-30 公共后缀检查的计时顺序

[回调与域名的选择](../lib/bindings/xhttp-policy/README.md) · [原始失败、重跑配置和统计](../dev/release-materials/provenance/xrt-policy-suffix-order-20261230.json)

同进程性能命令的最后三个场景原先把首次调用计入轮次，导致第 0 轮热调用的先后次序与参数相反。首次调用和第 0 轮现均从指定的一方开始，随后逐轮交替。只改动性能程序，原检查条件保持不变。跨进程的 replay 和 cache 两组不使用这段循环。

Windows 934 版工具链用静态、动态两种链接方式各验 JIT 和独立程序，再分别让手写 C 和 xlang 先执行。复算 8 份日志的 1,152 条计时与 144 条堆统计。每 128 次检查，复用 Jar 并直接比较域名的分配次数与 C 同为 128，复制再比较是 384。创建和关闭带回调的 Jar 时，xlang 为 768，C 为 128。各组分配与释放平衡。

## 2026-12-30 Windows 933 版 IDE 验证

[使用说明](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/desk1258/ready1/preview/README.md) · [可编辑的范例](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/desk1258/ready1/preview/lessons) · [运行记录](../dev/release-materials/provenance/xrt-desktop933-windows-20261230.json)

独立预览目录含 933 个可运行的范例和 12 个辅助文件。可在邮件分段范例中修改二进制正文，查看同一个缓冲区先后收到的文本和原始字节。编辑练习中第二段为 66、0、255，中间的零也计入有效长度。

从 25 个包选取 42 个任务，一轮全部编译运行通过。逐一确认源码摘要、退出结果、4,800 帧、1,280 × 820 截图与日志，最后重新核对预览内 3,339 个文件。使用默认诊断设置，未评定视觉效果。保留现用 IDE。

## 2026-12-30 Windows 与 Linux 932 版逐项核对

25 个包的 3,352 个函数、118 种回调、1,190 种记录和 5,375 个字段在两端的核验清单一致。每端都用 JIT 和独立程序分别执行 3,073 个常量断言。3,296 个调用路径、4 个共享入口、9 个等价实现和 43 个常驻入口逐项相符，没有未分类声明。两端各自的 24 对静态和动态库按各自安装清单复核。

1,151 份 xlang 源码统一换行符后相同，其中 944 份范例文件原始字节也相同。Windows 另带 23 份栈探测、预加载和标准输入输出适配源码。共有文件中 171 份只差换行符，11 份平台宿主头文件有内容差异。[逐项核对回执](../dev/release-materials/provenance/xrt-platforms932-20261230.json)列出文件路径和两套原始记录。这里只核对接口和来源，函数行为、资源释放和性能需分别测试。

以下命令会重读压缩包和本地记录，不产生解压目录。另用 Windows 934 与 Linux 932 混合复测，即使接口统计相同，也会因源码集合不同而退出。

```powershell
$root = 'D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803'
python tools/check_xrt_platforms.py --windows "$root/trial1246/audit2" --windows-kit "$root/trial1246/trial1" --linux "$root/pass25e-569" --linux-kit "$root/portable1247/trial1"
```

## 2026-12-30 XHTTP-Server 在回调外发布连接引用

[范例](../lib/bindings/xhttp-server/examples/relay_connection.xl) · [六种连接控制场景](../lib/bindings/xhttp-server/test/connection_control_contract.xl) · [Windows 运行记录](../dev/release-materials/provenance/xrt-connection-relay-windows-20261230.json)

取得 `HttpConnectionRef` 后，可以用 `held.retainInto(slot)` 再发布给其他观察者。每个空槽只接收一次，已有内容时返回假。接收方拿到独立的引用，发送方关闭原引用不影响接收方。所有引用指向同一连接。连接关闭后仍可读取状态，但已释放的引用和槽拒绝访问。

复用现有原生入口。用 Windows 934 版工具链和原生库装入新版声明，测试请求体暂停期间、服务停止后和重复发布的情况。1 个测试和 4 个范例通过 JIT、动态及静态编译，独立运行 30 次。另有 203 项工具测试通过。新增声明和范例尚未打入 934 版，Linux 另行复验。

## 2026-12-30 Windows 933 版完整运行

[逐包数量和摘要](../dev/release-materials/provenance/xrt-runs933-windows-20261230.json) · [逐条结果](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/trial1256/full1/cases/report.json)

从已核对的归档重新解压，25 个包的 933 个程序全部通过 JIT 和静态编译后的独立运行，共 1,866 次输出检查。每个程序重新编译，933 个产物摘要各不相同。12 个辅助源码文件单独计数。结束后复核原目录和归档，逐程序的编译目录均已清理。

与 932 版共有的 932 个程序输出一致。邮件消息绑定更新，其他共有的 xlang 源文件未变。新增程序验证在同一缓冲区内读取两个邮件分段。

## 2026-12-30 XHTTP-Server 发布引用的分配与耗时

[使用方法](../lib/bindings/xhttp-server/README.md) · [xlang 场景](../lib/bindings/xhttp-server/bench/relay_workload.xl) · [C 对照](../lib/bindings/xhttp-server/bench/relay_reference.c) · [逐组记录](../dev/release-materials/provenance/xrt-connection-relay-bench-20261230.json)

在已关闭连接上比较空槽接收与已占用的槽拒绝。每次发布使用不同的槽。C 和 xlang 都在计时结束后核对槽内容并释放引用。Windows 静态和动态各测 4 组，交替执行 7 对，共 112 个独立进程，复核首次和连续 128 次操作的原始输出。另有 203 项工具回归通过。

- 计入数组取值时，xlang 每次操作比 C 多一次 XRT 分配。提前取出槽，只统计 `retainInto` 调用时，两种结果在两端均没有 XRT 分配或扩容。准备和关闭槽的成本另计。
- 对空槽逐次计时，静态和动态下 xlang 的热调用中位数分别为 1.03、1.04 微秒，C 为 0.09、0.10 微秒。两边读取时钟都有成本，不能把逐次计时与整批计时相减来估算数组耗时。

## 2026-12-30 修复 finally 中容器遍历的临时变量释放

在 XHTTP-Server 交接测试中，934 版编译器会拒绝在 `finally` 中逐项关闭连接槽。把遍历移到独立清理函数后可用。另用不导入包的[最小回归](../test/cases/xlir_finally_container_loop.xl)复现。正常返回和异常退出分别生成同一个循环时，后生成的路径也会尝试释放前一条路径的临时变量。

现在按函数、循环和类型复用同一个循环资源记录。保留原有校验器。隔离编译前端及 C 代码生成器验证了 7 个用例，其中 4 个原先失败。生成的 Windows 程序连续执行 128 轮，逐次核对正常返回值、异常信息与遍历顺序。原有循环清理和捕获变量测试拒绝 3,172 个无效变体。该结果不代表已替换安装目录里的编译器。[验证范围及记录](../dev/release-materials/provenance/xrt-finally-loop-ownership-20261230.json)

## 2026-12-30 Windows 934 的 270 组性能对照

[交互报告](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/view1294/view1/compare.html) · [逐包记录](../dev/release-materials/provenance/xrt-bench-934-windows-20261230.json) · [试用包清单](../dev/release-materials/provenance/xrt-trial934-windows-20261230.json)

25 个包按第 17 版对照清单生成 59 个程序。270 组场景各交替运行 7 对，共 3,780 个采样进程。193 组的 XRT 分配和扩容次数在首次与连续调用时均逐对一致。按热调用中位数统计，其余 77 组 xlang 分配更多。两版共有场景的分配中位数变化都来自 XWS-Server 的四组分发测试，包含并发客户端的分配。原始样本复算结果一致。已在宽 1,366 和 390 像素的离线浏览器中核对报告，包括从参数复制跳转到按名比较。

新增的两组 XHTTP-Server 测试使用 `HttpRouteParams.valueInto`，将路径参数写入已有缓冲区。动态和静态链接下均无 XRT 分配和扩容。动态链接下每次热调用中位耗时为 xlang 7.63 微秒、C 0.26 微秒，静态链接为 xlang 7.76 微秒、C 0.27 微秒。计时包含循环、断言和共享主机负载，分配一致不能证明耗时一致。

## 2026-12-30 在完整编译器上复验 finally 循环

[25 项检查记录](../dev/release-materials/provenance/xrt-finally-compiler-windows-20261230.json) · [回归程序](../test/cases/xlir_finally_container_loop.xl)

固定主线提交 `00e0331e7`，按公开编译器驱动的清单和编译选项构建 1,531 个编译单元。Windows 上的 13 个用例均能生成降低后的 IR，此前报循环资源清理错误的 7 个用例还通过了 JIT 运行。回归程序依次走返回和异常路径，输出 `finally visits 1212`。原先直接在 `finally` 中遍历槽数组的对照程序已通过 IR、C 和头文件生成。转交范例实际输出 `first 0` 和 `second 0`。

本次使用独立源码驱动、本机运行库和 934 版扩展目录，替换其中的 `src/wire.xl` 和 `native/wire.c`。这两个文件和转交范例已逐字节对照 935 版。该检查未替换已安装的编译器，也未将修复计入试用包内的编译器。

## 2026-12-30 统一对照清单第 18 版

[Windows XHTTP-Server 报告](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/manifest1295/relay1/measure.html) · [验证记录](../dev/release-materials/provenance/xrt-relay-workload18-windows-20261230.json) · [连接转交范例](../lib/bindings/xhttp-server/examples/relay_connection.xl)

第 18 版在两种链接方式下各增加四个场景，清单共 61 个程序、278 组场景。935 版这次只测 XHTTP-Server。50 组场景各运行 7 对，共 700 个独立进程，30 组在首次和连续调用中分配与扩容次数都逐对一致。

`publish` 测量向空槽发布，`occupied` 测量向已占用槽重复发布。两者都在循环内用下标取槽，xlang 每次比分别对应的 C 实现多一次分配。报告可以跳转到 `local-publish` 和 `local-occupied`，这两组把取槽放在计时和分配统计之前，直接传入手头已有的槽，分配次数与 C 一致。前两组对整批计时，后两组逐次计时，两种计时结果不能直接相减。

86 项工具测试通过。分别重放 934 版 270 组旧记录和本次 50 组新记录，分配差异明细和离线报告与各自原件一致。

## 2026-12-30 Windows 934 版完整运行

[逐包数量和摘要](../dev/release-materials/provenance/xrt-runs934-windows-20261230.json) · [逐条结果](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/trial1268/full1/cases/report.json)

从已核对的归档重新解压，25 个包的 934 个程序全部通过 JIT 和静态编译后的独立运行，共 1,868 次输出检查。每个程序重新编译，934 个产物摘要各不相同。12 个辅助源码文件单独计数。结束后复核原目录和归档，逐程序的编译目录均已清理。

与 933 版共有的 933 个程序输出一致。共有的 xlang 源文件中只有 XHTTP-Server 的路由绑定发生变化。新增范例验证缓冲区不足时扩容重试，在回调结束后仍能读取路径参数。

## 2026-12-30 双平台 935 版试用包与 IDE 工作副本

[Windows 试用包](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/trial1292/trial1/xlang-xrt25-windows-x64-935.zip)含 2,020 个文件，[Linux 试用包](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/portable1293/trial1/xlang-xrt25-linux-x64-935.tar.gz)含 1,996 个。两端及 [IDE 工作副本](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/desk1296/ready1/preview/lessons) 的 935 个程序和 12 个辅助文件逐字节一致。逐个复制后，119 个程序用到多个文件，其中 25 个需要其他包的源码。IDE 命令目录有 16,357 条扩展声明，较 934 版新增 `HttpConnectionRef.retainInto` 一条。

在[离线手册](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/trial1292/trial1/xrt25-935.html)查找 `relay_connection`，运行后依次显示 `first 0` 和 `second 0`。关闭第一个槽后，第二个槽仍能查询连接状态。将第二次输出改为判断连接是否关闭，结果为 `second true`。两种写法均在副本上实际运行，见 [IDE 说明](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/desk1296/ready1/preview/README.md)。

[Windows 验收记录](../dev/release-materials/provenance/xrt-trial935-windows-20261230.json)包含 25 包联合导入、947 份源码检查、38 个包内程序和 17 份下载副本。后两组都通过 JIT 和独立运行。Linux 本次核对包内容，执行、Windows 全量运行和 IDE 界面任务分开记录。现用运行目录保持原样。

## 2026-12-30 清理后恢复已检查的组包目录

[工具](../tools/check_xrt_examples.py) · [验证记录](../dev/release-materials/provenance/xrt-restore-checked-stage-20261230.json)

后续的运行、模块或手册检查需要完整目录时，可以给 `tools/check_xrt_examples.py` 同时传入 `--kit` 和 `--restore-from <原始报告>`。只使用自己保留的可信报告。工具重新审查上游输入、组装包和工具链，逐个比较范例的路径、角色和内容，再核对完整报告。编译器、头文件、包或计数不一致时停止。失败报告、缺项和二次恢复的报告都不能作为原始依据。省略 `--restore-from` 时重新编译检查全部范例。

联合导入始终重新编译，`--progress-every 100` 只统计范例和辅助文件。恢复结果的 `restoredFromSha256` 记录原始报告摘要。只需报告时加 `--report-only`。后续检查要用完整目录时，可把 `--out` 设为本次临时目录下的新路径，用完随即清理。

104 项测试通过。Windows 935 版复用了 947 份文件检查，重新验证联合导入，对照 935 个程序的预期输出清单，并实际运行 `relay_connection.xl`，输出 `first 0` 和 `second 0`。本次临时组包目录已经删除。

## 2026-12-30 Windows 935 版的隔离升级

[迁移清单和校验摘要](../dev/release-materials/provenance/xrt-upgrade935-windows-20261230.json)记录 218 个已有包的处理结果。保留 196 个，替换 8 个同名包，迁移 3 个依赖旧 HTTP 包的火山引擎包，移除 11 个旧包，再添加 17 个，副本中共 224 个包。25 个扩展可在同一程序导入，24 个原生归档完成链接，69 个运行时符号齐全。

选取 1,807 个教程中的 57 个，均通过且没有跳过。另通过 6 个 HTTP 应用、4 个 HTTP C 用例和 8 个 MQTT、Redis 用例。演练前后核对了现用工具链、扩展和范例目录的摘要。验证副本已删除。

现用 SDK 的 XRT 头文件与候选包不匹配，运行库还缺少 `xl6AcmeProviderIndexV1`、`xl6ForeignNetDeferViewsV1`、`xl6NetRefFromBytesV1`。另外保留了原环境 `xge_shape_ex` 要求 `_xge_native` 2.0、实际已有 3.0 的依赖冲突记录。本次未原地安装或发布。

## 2026-12-30 Windows 935 版接口与模块卸载

[验收记录](../dev/release-materials/provenance/xrt-abi-linkage935-windows-20261230.json)核对了 25 个包的 3,352 个函数、118 种回调、1,190 种记录和 5,375 个字段。3,073 个常量分别通过 JIT 和独立程序断言。声明清单逐字节匹配仓库记录。与 934 版对照，所选原生库和入门程序输出保持一致。

每包选一个入门程序。25 次动态 JIT、50 个独立程序和 50 个共享模块通过，静态与动态各一套。每个共享模块都调用两次，输出与对应独立程序一致，再确认已实际卸载。复核 100 个不同产物的摘要，2,020 个安装文件未变化。54 项工具测试通过，临时编译、解压目录均已清理。

## 2026-12-30 Windows 935 的 278 组性能对照

[交互报告](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/review1309/view1/compare.html) · [逐包记录](../dev/release-materials/provenance/xrt-bench-935-windows-20261230.json) · [试用包清单](../dev/release-materials/provenance/xrt-trial935-windows-20261230.json)

25 个包使用第 18 版对照清单，生成 61 个独立程序。278 个场景各交替运行 7 对，共 3,892 个采样进程。197 组首次和热调用的 XRT 分配、重分配次数均逐对相同。按热调用中位数统计，79 组 xlang 分配较多，2 组较少。后两组都来自 XWS-Server 并发分发，包含回环客户端的分配。重新读取原始样本后，统计和报告均可复现。

本版新增 XHTTP-Server 的 8 组连接转交对照。静态与动态链接、首次发布和已占用这四种组合里，将 `slots[i]` 放在计时区内时，xlang 每次比 C 多分配一次。先取到局部变量的四组对照，两边都没有分配或重分配。该试用包的编译器尚未启用数组视图直接读取。离线报告在 1,366 和 390 像素宽度下通过检查，可在每一对写法之间切换。分配相同不代表耗时相同。

## 2026-12-30 普通数组下标直接保留原生视图

[源码验证记录](../dev/release-materials/provenance/xrt-indexed-foreign-view-read-20261230.json) · [语言测试](../test/cases/foreign_managed_view.xl) · [原生测试](../test/support/foreign_view_sequence.c)

`held.retainInto(slots[i])` 读取拥有引用的原生视图数组时，编译器按数组、元素和原始类型生成 `xl6ArrayReadForeignViewV1`。读取时保留一次引用，退出只读区后仍可使用，数组不变。越界可捕获，负下标从末尾计算。可空元素区分读取失败和正常空值。安全下标与动态接收者沿用原路径。借用的回调视图不参与此优化。新入口需要配套的编译器和运行库，XRT 不变。

Windows 重新编译 1,531 个源文件，29 次驱动调用成功。最初的生成文件后缀错误和同名混编冲突均已定位，使用独立文件名复核。连接槽样例的两处普通读取均直接保留引用，实际转交工作负载有三处。原生测试禁止分配并重复读取 200 次，分配和重分配计数均未增加。托管视图语言测试通过 JIT、GCC `-O0` 和 `-O2`，包含清空数组、空值、越界和关闭。另在两档优化下核对了类型和下标错误的 IR。原始 935 版性能记录继续作为改动前的基线。

升级前使用 [工具链匹配检查](../tools/check_xrt_upgrade.py)核对编译器与运行库。从编译器导出表识别到 `xl6ArrayReadForeignViewV1` 时，运行库也必须导出它。检查结果将它列在 `arrayReadSymbols`，与同步回调和扩展清单的依赖分别记录。旧编译器不要求此入口，对应报告格式保持不变。44 个升级工具测试通过，包含新旧两代导出表的四种组合。

## 2026-12-30 上游 324dacea 复核

[比较记录](../dev/release-materials/provenance/xrt-upstream-324dacea-20261230.json)覆盖 25 个扩展目录和 50 个发布头文件，均与锁定版本一致。25 个语言包匹配各自的装包配方。与上次检查相比，核心单头文件 `single/xrt.h` 再次变动，核心清单的差异仍只有 `coroutine_tour` 范例归属变化。此次保留原 SDK 和版本锁，避免混用两个版本的运行库和原生归档。

运行 `python tools/snapshot_xrt_extlibs.py --xrt D:/git/xrt --ref 324dacea --compare` 可复核差异。共享输入变化使比较返回 1，锁定版本的检查与比较均返回 0。快照、声明、进度和性能清单共 90 项测试通过。

## 2026-12-30 在 Windows 复核 Linux 和 Windows 930 版性能记录

[双平台对照](../dev/release-materials/provenance/xrt-bench-930-linux-20261230.json)覆盖 25 个包、260 组场景。每端 59 个程序，交替运行 7 对，共 3,640 个进程。每个进程分别记录首次调用和连续 128 次调用。两端同样的 183 组在全部样本中与手写 C 的 XRT 分配和扩容次数相同。其余 77 组至少有一对不同，其中 6 组的差异明细在两端也不同，涉及 XHTTP-Client 的 `open` 和 XWS-Server 的 `dispatch`、`dispatch_copy`，各有静态与动态两种链接。Linux 在 QEMU 内执行，未用模拟环境的耗时判断原生速度。

原编译目录清理后，在 Windows 上从压缩包和指定提交恢复输入，逐项核对二进制摘要、编译记录和样本。457 份对照测试输入及另外 6 个被引用的范例中，462 份只差换行符，1 份字节相同。重放时分别使用各自原始字节，复算结果与两端原始报告相符。126 项工具测试通过。

`tools/check_xrt_bench.py --verify-only --recorded-roots` 的两个位置参数依次填写原仓库和原 SDK 的绝对路径。路径格式需与记录的系统一致。`--xl` 指向本机解压的原工具链，例如 Linux 记录使用包内的 `xl`。重放只读取文件，不执行该程序。新建的临时目录在验证结束后清理。

[逐包分配表](xrt-allocation-platforms.md)可用下列命令复验。

```sh
python -B tools/check_xrt_allocation_platforms.py dev/release-materials/provenance/xrt-bench-930-linux-20261230.json --check docs/xrt-allocation-platforms.md
```

## 2026-12-30 Linux 数组视图入口与版本配对

[交叉构建和导出表记录](../dev/release-materials/provenance/xrt-indexed-view-linux-exports-20261230.json)以 Linux 935 版 SDK 为基础，加入 `xl6ArrayReadForeignViewV1` 和循环退出清理修复，重编 4,719 个目标文件。在 Windows 上用 `nm -D` 读取实际 ELF 文件。旧编译器可配新旧运行库，新编译器配新运行库通过，配旧运行库时准确报出缺失的数组读取入口。另核对了 69 个扩展运行时符号和 24 个原生包。

将构建输入的 `src` 以及 XRT、xruntime 单头文件共 2,770 份与 `a95d7b30c` 统一换行后比较。只有 `src/api/xl_clang.inc` 沿用 Linux 935 版，主线增加了 Windows 宿主的长命令行处理。编译和检查目录已清理。这里记录的是构建与匹配检查，运行结果另计。

## 2026-12-30 Windows 935 版完整运行

[逐包数量和摘要](../dev/release-materials/provenance/xrt-runs935-windows-20261230.json) · [逐条结果](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/trial1292/full1/cases/report.json)

从已核对的归档重新解压，25 个包的 935 个程序全部通过 JIT 和静态编译后的独立运行，共 1,870 次输出检查。每个程序重新编译，935 个产物摘要各不相同。12 个辅助源码文件单独计数。结束后复核原目录和归档，逐程序的编译目录均已清理。

与 934 版共有的 934 个程序输出一致。已有源码中有两份发生变化，分别是 XHTTP-Server 的连接绑定和分段响应范例。新范例在请求回调结束后将同一连接交给两个观察者。关闭第一个槽后，第二个仍能读取状态。

## 2026-12-30 Linux 邮件分段复制与遍历

[运行记录](../dev/release-materials/provenance/xrt-mail-part-body-linux-20261230.json) · [Windows 对照](../dev/release-materials/provenance/xrt-mail-part-body-windows-20261230.json) · [Linux 原始计数](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/pass25e-571/pairs.json)

Linux x64 虚拟机用 932 版归档，在临时副本中替换 XMAIL 消息绑定和公共头文件。[分段复制范例](../lib/bindings/xmail/examples/copy_part_body.xl)及两项边界测试在自动、静态和动态链接下通过 9 次 JIT、9 次编译和 27 次独立运行，覆盖空字段、长度限制、含零字节的正文和对象释放后的副本。临时目录与虚拟机增量镜像均已清理。

静态和动态各测 3 个场景，每种交替运行 7 对 C 与 xlang 程序，共 84 个进程。首轮和预热后每一组计数都与 Windows 一致。按索引读取分段信息、向已有缓冲区复制正文均为零分配。游标遍历每轮仍比 C 多分配 6 次，128 轮共多 768 次。虚拟机用时不参与原生速度对比。

## 2026-12-30 连接转交的逐次分配检查

[检查程序](../tools/check_xhttp_server_relay.py)用同一个编译器构建静态和动态程序，核对基准、手写 C、范例和绑定源码。每种链接方式测空槽、已占用槽及各自的局部变量对照。每个场景交替运行 7 对进程。分别检查首轮和随后 128 轮的 XRT 分配与重新分配总数，C 和 xlang 均须为零。此项检查不要求两种实现耗时相同。

[59 项测试与历史记录回放](../dev/release-materials/provenance/xrt-relay-allocation-check-20261230.json)通过。用旧编译器留下的样本验证时，检查器定位到静态 `publish` 第 1 对的 xlang 首轮多分配一次。单次重新分配也会触发失败，即便中位数仍为零。

在仓库根目录运行以下命令。首次测量需要已配套安装 XHTTP、XHTTP-Server 和数组视图读取入口的 SDK，记录目录应为新路径。编译目录随每个程序回收，第二条命令可以直接复核已保存的输入摘要和原始输出。

```powershell
python -B tools/check_xhttp_server_relay.py --xl "$sdk/xl.exe" --records "$reports/relay"
python -B tools/check_xhttp_server_relay.py --records "$reports/relay"
```

## 2026-12-30 Linux 数组读取与连接转交实测

[实测记录](../dev/release-materials/provenance/xrt-indexed-view-linux-runs-20261230.json) · [虚拟机日志](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/pass25e-586/vm.log) · [分组样本与统计](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/reads1318/check1/proof.json)

Linux x64 在 935 版临时副本中换入配套的 `xl`、`libxlc.so` 和 `libxl.so`。原生测试通过可空值、动态投影、循环引用和内存不足回滚。两个 JIT 程序通过，负下标和普通下标生成两处 `xl6ArrayReadForeignViewV1` 调用。清空数组后，已读出的槽仍可查询并关闭。

静态和动态各测 4 个场景。空槽发布成功，已占用的槽拒绝重复发布。包含 `held.retainInto(slots[i])` 的整批计时和已持有局部变量的逐次计时均通过。56 对进程、224 行首轮及预热计数中，C 与 xlang 的 XRT 分配和重新分配全部为零。准备和关闭资源不在计时范围内，虚拟机数据不用于断言两者等速。

客机返回 0 并关机。宿主最初把原生程序的两行输出当成一行，误报失败。按原始串口日志逐行复核了原生结果、生成代码摘要、两份程序的输入摘要和全部 112 份原始样本。临时目录与增量镜像已回收。

## 2026-12-30 连接槽数组的引用寿命与卸载

[独立测试](../lib/bindings/xhttp-server/test/indexed_handoff.xl) · [Windows 935 版对照](../dev/release-materials/provenance/xrt-indexed-handoff-contract-20261230.json)

请求回调退出、网络引擎停止后，将同一连接交给两个数组槽。测试检查正负下标、重复发布、安全下标和越界异常。清空数组后，先前读出的引用仍可使用。关闭一个槽会使指向它的别名一起失效，另一个槽仍能读到已关闭的连接状态。

先用优化前的编译器建立行为对照。首次验证缺少 XHTTP 依赖清单，补齐临时环境后重新运行。JIT 通过。静态和动态链接的共享模块各连续调用两次，并核对模块和依赖库已实际卸载。生成代码未调用新入口。另有 270 项工具测试通过，临时目录已清理。

## 2026-12-30 在导出函数中捕获数组越界

[错误回归与编译对照](../dev/release-materials/provenance/xrt-caught-indexed-view-error-20261230.json) · [连接槽测试](../lib/bindings/xhttp-server/test/indexed_handoff.xl)

首次重建的 Windows 工具链在 56 对连接转交进程中均为零分配，但静态链接的共享模块没有通过异常检查。测试捕获了越界异常并打印成功消息，第一次导出调用却返回 0，宿主仍收到 `RangeError`。读取和取出视图时，运行库同时返回失败并标记了外层调用。修正后保留返回状态和原始诊断，由生成代码的异常分支决定是否向外抛出。

用原 DLL 复现后，又在 GCC `-O0` 和 `-O2` 下分别对照原逻辑、只修读取、只修取出和两处都修的实现。前六个负例均能检出外层错误。完整修复的两个版本各通过 8 组原生检查，包括类型明确的数组和动态数组。测试目录已回收。

第一轮 Linux 935-r2 归档包含相同的修复前代码，仅保留用于追溯。已停止尚未启动虚拟机的全量任务，Windows 同批归档没有生成。前面的 Linux 分配计数仅用于说明测量场景。修复版本须重新验证导出调用与卸载。

## 2026-12-30 分片检查区分连接结束和响应读取

[分片工具检查](../dev/release-materials/provenance/xrt-http-fragment-eof-20261230.json)发现两个服务端范例只读取一个字节以确认对端关闭连接。原检查按文件名排除其中一个，遇到新范例就会失败。改为识别单独的 `recv(1, ...).length == 0` 断言。若同一文件还有响应读取，仍对它做单字节分片，无法识别时明确报错。

自动选择了 35 个服务端和 22 个客户端范例。初次工具测试有一项失败，补充混合读取用例后重新执行，296 项全部通过。此处数量对应临时副本生成和工具测试。

## 2026-12-30 读取第二个同名表单字段

[独立范例](../lib/bindings/xhttp/examples/repeated_form_values.xl) · [Windows 运行及计数记录](../dev/release-materials/provenance/xrt-repeated-form-values-20261230.json)

将 `hot tea` 和 `tea+rice` 分别编码，再拼成 `tag=hot+tea&tag=tea%2Brice`。用第一次查找返回的偏移继续读，得到 `second tea+rice`。输出区按写入长度截取，避免读到上次操作留下的字节。查找已经完成解码，再次解码会把原有的加号变成空格。

使用 935 版 Windows SDK 的临时副本，自动、静态、动态链接各执行一次 JIT，独立程序各执行三次。另用 934 版计数环境单独运行，命中原范例集未覆盖的 `xrtFormEncode`、`xrtFormEncodeNew`、`xrtFormDecode`、`xrtFormDecodeNew` 和 `xrtFormFind`，含内部调用。XHTTP 现有 105 个独立范例。这个新增程序尚未计入 935 版归档。

## 2026-12-30 XMQTT 本机消息转发教程的平台核对

[归档检查](../tools/check_xrt_portable.py) · [错包复现和重新生成记录](../dev/release-materials/provenance/xrt-mqtt-guide-target-20261230.json)

935 版 Linux 压缩包内的 `examples/packages/xmqtt.md` 沿用了 Windows 的平台说明。旧清单也记录了该页的摘要，单独比对摘要会漏掉这个问题。现在归档检查读取该页的本机转发说明，要求平台唯一且与目标相符。原始压缩包保留，Windows 通过，Linux 在该页被拒绝。ZIP、tar.gz 和手册相关测试共 43 项通过。

936 版按各自的原生包清单生成教程。Linux 在这页仅将 `win_x64` 改成 `linux_x64`。两次预组装的 936 个程序和 12 个辅助文件逐个同名同摘要。编译器重建、完整归档和执行结果另计。

## 2026-12-30 Linux 捕获越界后的数组视图运行库重建

[交叉构建和导出表记录](../dev/release-materials/provenance/xrt-indexed-catch-linux-exports-20261230.json)以 Linux 935 版 SDK 为基础，同时修正按下标读取和取出失败时的异常交接，重编 4,719 个目标文件。在 Windows 上用 `nm -D` 读取实际 ELF 文件。旧编译器可配新旧运行库，新编译器配新运行库通过，配旧运行库时准确报出缺失的数组读取入口。另核对了 69 个扩展运行时符号和 24 个原生包。

将构建输入的 `src` 以及 XRT、xruntime 单头文件共 2,770 份与 `f047b749f` 统一换行后比较。只有 `src/api/xl_clang.inc` 沿用 Linux 935 版，主线增加了 Windows 宿主的长命令行处理。编译和检查目录已清理。这里记录的是构建与匹配检查，运行结果另计。

## 2026-12-30 在 Windows 复核 Linux 和 Windows 932 版性能记录

[双平台对照](../dev/release-materials/provenance/xrt-bench-932-linux-20261230.json)覆盖 25 个包、266 组场景。每端 59 个程序，交替运行 7 对，共 3,724 个进程。每个进程分别记录首次调用和连续 128 次调用。Windows 有 189 组、Linux 有 188 组在全部样本中与手写 C 的 XRT 分配和扩容次数相同，两端共同通过 188 组。7 组差异明细随平台变化。XWS-Group 的 `static/batch` 仅 Linux 出现一次额外分配，来自连续调用记录中编号为 6 的样本。另 6 组是 XHTTP-Client 的 `open` 和 XWS-Server 的 `dispatch`、`dispatch_copy`，各有静态与动态两种链接。Linux 在 QEMU 内执行，未用模拟环境的耗时判断原生速度。

首次重放误用 930 版的工作负载版本 14，工具拒绝了记录。按 932 版原始报告锁定为 15，并保留完整报告相等检查。原编译目录清理后，在 Windows 上从压缩包和指定提交恢复输入，逐项核对二进制摘要、编译记录和样本。457 份对照测试输入及另外 6 个被引用的范例中，462 份只差换行符，1 份字节相同。重放时分别使用各自原始字节，复算结果与两端原始报告相符。126 项工具测试通过。

`tools/check_xrt_bench.py --verify-only --recorded-roots` 的两个位置参数依次填写原仓库和原 SDK 的绝对路径。路径格式需与记录的系统一致。`--xl` 指向本机解压的原工具链，例如 Linux 记录使用包内的 `xl`。重放只读取文件，不执行该程序。新建的临时目录在验证结束后清理。

[逐包分配表](xrt-allocation-platforms.md)可用下列命令复验。

```sh
python -B tools/check_xrt_allocation_platforms.py dev/release-materials/provenance/xrt-bench-932-linux-20261230.json --check docs/xrt-allocation-platforms.md
```

## 2026-12-30 Windows 935 版 HTTP 单字节接收回归

[逐程序记录](../dev/release-materials/provenance/xrt-fragments935-windows-20261230.json) · [验证脚本](../tools/check_xhttp_fragments.py)

35 个服务端和 22 个客户端范例均通过 JIT 与独立程序运行。49 个在程序副本里将 HTTP 接收上限改为 1 字节，另 8 个改动共用的回环应答程序。每次接收最多读取 1 字节，底层 TCP 如何分包仍由操作系统决定。仅检查连接是否结束的范例不计入。

清理临时目录后，从原归档重新生成 57 个用例的输入，核实原文和改写后的摘要、静态归档及预期输出。复验两个包可分别运行下列命令，并在检查完毕后清理临时输出目录。

```sh
python -B tools/check_xhttp_fragments.py --xl "$SDK"/xl.exe --package xhttp-server --out "$TEMP"/server
python -B tools/check_xhttp_fragments.py --xl "$SDK"/xl.exe --package xhttp-client --out "$TEMP"/client
```

## 2026-12-30 XOAUTH2 登录示例的动态依赖

[验证脚本](../tools/check_xoauth2_native.py) · [独立程序导入表和共享模块记录](../dev/release-materials/provenance/xrt-oauth-nonce-deployment-20261230.json)

`verify_login_nonce.xl` 会用 XJWT 在本机签发示例令牌。934 版计数专项中的动态独立程序缺少 `xjwt_native.dll`，以 `0xC0000135` 退出。现在按范例检查额外的静态或动态库输入，核实导入表后只向需要它的动态程序复制依赖。如果其他用例意外导入 XJWT，验证会失败。

在 Windows 935 版 SDK 临时副本上复测，25 个用例通过 74 次 JIT 和 73 次独立执行，登录示例输出 `verified reader-7` 和 `already used true`。另通过两种链接下的回环测试，以及 10 个共享模块用例各两种链接，每个模块调用两次并确认物理卸载。工具测试 36 项通过。计数专项独立记录。

## 2026-12-30 让 XHTTP-Server 常规验证检查共享模块的返回值

[验证入口](../tools/check_xhttp_server.py) · [两个系统上的失败对照](../dev/release-materials/provenance/xrt-indexed-handoff-shared-gate-20261230.json)

将 `XL` 设为配套的 `xl.exe` 或 `xl` 路径，用以下命令单跑连接槽回归。省略 `--indexed-handoff` 时，完整的已装包测试也会检查共享模块。源码模式只运行源码用例。验证后可保留 `report.json`、`shared-indexed/report.json` 或失败记录，再清理本次临时目录。

```sh
python -B tools/check_xhttp_server.py --xl "$XL" --out "$TEMP"/handoff --indexed-handoff
```

原版 Windows 935 在自动、静态、动态模式下通过 JIT 和独立程序检查，两种共享模块各调用两次并完成卸载。首次引入数组视图直接读取的构建在 Windows 上也通过前六次运行，但在静态共享模块的第一次调用失败。Linux QEMU 用同一用例复现。两端都先打印成功，再报 `RangeError`，调用方收到 0，预期为 22604。保留失败样本，修复后的验收另记。相关工具测试 87 项通过。

## 2026-12-30 在本机隧道中拒绝未知命令

[独立范例](../lib/bindings/xhttp-server/examples/abort_unknown_command.xl) · [Windows 运行和分片记录](../dev/release-materials/provenance/xrt-server-abort-command-20261230.json)

在收到完整请求的线程分发 `GET /command`。客户端读完 101 响应头后，发送协议不接受的单字节命令 `?`。服务端中止本条隧道，客户端观察连接关闭，最后等待监听服务停止并检查失败原因。正常输出为 `101 aborted`。

用 Windows 935 版临时副本执行自动、静态、动态三种链接。每种通过一次 JIT 和三次独立程序运行。另将 HTTP 响应头的单次接收上限改为一个字节，JIT 和独立程序均通过。用 934 版计数环境单跑该范例，`xrtHttpServerRouterDispatch` 和 `xrtHttpUpgradeAbort` 各命中一次，原范例集合中这两项为零。路由快捷方法仍通过带释放回调的等价路径注册。XHTTP-Server 现在有 66 个独立范例。工具测试 335 项通过。

## 2026-12-30 Windows 与 Linux 933 版逐项核对

25 个包的 3,352 个函数、118 种回调、1,190 种记录和 5,375 个字段在两端的核验清单一致。每端都用 JIT 和独立程序分别执行 3,073 个常量断言。3,296 个调用路径、4 个共享入口、9 个等价实现和 43 个常驻入口逐项相符，没有未分类声明。两端各自的 24 对静态和动态库按各自安装清单复核。

1,152 份 xlang 源码统一换行符后相同，其中 945 份范例文件原始字节也相同。Windows 另带 23 份栈探测、预加载和标准输入输出适配源码。共有文件中 171 份只差换行符，11 份平台宿主头文件有内容差异。[逐项核对回执](../dev/release-materials/provenance/xrt-platforms933-20261230.json)列出文件路径和两套原始记录。这里只核对接口和来源，函数行为、资源释放和性能需分别测试。

以下命令会重读压缩包和本地记录，不产生解压目录。另用 Windows 934 与 Linux 933 混合复测，即使接口统计相同，也会因源码集合不同而退出。

```powershell
$root = 'D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803'
python tools/check_xrt_platforms.py --windows "$root/trial1256/audit1" --windows-kit "$root/trial1256/trial1" --linux "$root/pass25e-572" --linux-kit "$root/portable1257/trial1"
```

## 2026-12-30 Windows 连接槽越界修复复验

[运行、导出和分配记录](../dev/release-materials/provenance/xrt-indexed-catch-windows-20261230.json) · [共享模块反例](../dev/release-materials/provenance/xrt-indexed-handoff-shared-gate-20261230.json)

用修复版工具链和 935 版扩展副本运行。原有 69 个扩展符号和 24 个原生包通过核对。新编译器配旧运行库会报告缺少 `xl6ArrayReadForeignViewV1`，其余三种版本组合通过导出检查。小程序生成两处直接读取，真实连接槽用例生成九处。首次独立复核因未复制用例而中止，补入与仓库摘要相同的文件后重跑成功。

自动、静态、动态链接分别通过 JIT 和独立程序检查。常规验证和独立复核都确认静态、动态共享模块捕获越界后能正确返回，每次加载调用两次并实际卸载。原先失败的第一次调用现在返回 22604。

对照数组槽与局部变量两种写法，每种都有成功发布和目标已占用两种情形。两种链接共 8 组，按每组 7 对启动 112 个进程，首次调用和连续 128 次调用共 224 行原始计数。逐行核对后，xlang 和手写 C 的 XRT 分配及扩容均为零。该结论仅适用于本组操作，不代表耗时相同。

## 2026-12-30 视图数组经动态变量读取后的生命周期

[编译器用例](../test/cases/foreign_managed_view.xl) · [生成代码和运行记录](../dev/release-materials/provenance/xrt-array-dynamic-views-20261230.json)

把数组赋给 `var` 后，用负下标读取并转回原生视图。安全下标越界返回空值，清空原数组后已保留的视图仍能使用。生成的 C 中有 3 处非空、2 处可空直接读取，1 处静态类型数组的安全读取，2 处动态读取。验证脚本只数实际调用。

修复版 Windows CLI 通过 JIT、3 次独立程序运行和 10 个应拒绝的声明用例。这里使用测试原生提供方，未执行独立公共 IR 驱动。

## 2026-12-31 Linux 连接槽越界修复复验

[Linux 运行与分配记录](../dev/release-materials/provenance/xrt-indexed-catch-linux-20261231.json) · [Windows 对照](../dev/release-materials/provenance/xrt-indexed-catch-windows-20261230.json) · [Linux 构建来源](../dev/release-materials/provenance/xrt-indexed-catch-linux-exports-20261230.json)

在 Linux x64 虚拟机中，用 935 版扩展副本和修复后的工具链运行。核对了空值、动态类型转换、循环引用和内存分配失败后的回滚。真实连接槽用例通过 JIT，生成 9 处直接读取。静态和动态链接的独立程序分别连续运行 3 次。两种共享模块分别调用 2 次，捕获越界后均返回 22604，卸载后确认进程中已无对应模块。动态链接时还核对了两个依赖库的卸载。

Windows 和 Linux 各验证 8 组操作，覆盖局部变量和数组槽、发布成功和目标已占用、静态和动态链接。每组 7 对进程，合计 224 个进程。首次调用和连续 128 次调用共 448 行计数，xlang 与手写 C 的 XRT 分配和扩容均为零。结论限于这些操作。Linux 专项使用的 `xl`、`libxl.so` 和 `libxlc.so` 与 937 版包内文件摘要一致。

## 2026-12-31 双平台 937 版候选包

[装包、运行与升级记录](../dev/release-materials/provenance/xrt-trial937-windows-20261231.json) · [Windows 压缩包](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/paired1340/trial1/xlang-xrt25-windows-x64-937.zip) · [Linux 压缩包](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/paired1341/trial1/xlang-xrt25-linux-x64-937.tar.gz)

两包使用 xlang 范例提交 `b3898e10f` 和 XRT `ca51cb40`。Windows 2,022 个文件、Linux 1,998 个文件逐项通过各自清单核验。937 个独立程序和 12 个辅助文件在两个包中逐字节一致。比较全部 1,218 份 `.xl` 源码时，有 60 份绑定文件的换行格式不同。统一为 LF 后全部一致，3 份共用 SDK 头文件原始字节一致。

Windows 联合导入全部 25 个包，949 份源码全部通过检查。937 个独立程序各通过一次 JIT 和一次独立运行，新增的两个程序分别读取同名表单字段和中止未知命令。25 个入门程序还通过动态链接 JIT、两种链接方式的独立程序及共享模块验证。50 个共享模块各调用两次后实际卸载。核对前后 2,022 个文件均未改变。

Windows 对照打包时的声明清单，3,352 个原生函数中有 3,296 个可直接追踪，4 个共用实现，9 个使用等价入口，43 个由常驻组件提供。另核对了 118 个回调和 3,073 个常量。这里统计静态映射，实际运行命中另计。复核时使用 `b3898e10f` 的 `dev/extlibs/xrt-integration/declarations.json`，摘要见装包记录。工作区更新上游后，可运行 `python tools/check_xrt_progress.py --trial-inventory` 从 Git 读取装包时的声明清单并校验 SHA-256。主线范例数量仍按当前源码核对。默认命令继续检查工作区清单与实测包的版本是否一致。

隔离升级从 218 个包变为 224 个，新增 17 个、替换 8 个、移除 11 个、保留 196 个。选取的 57 个课程全部通过。演练时现用运行库缺少部分扩展导出，另有 `xge_shape_ex` 要求的 `_xge_native` 版本与安装版本不同。本次未覆盖正式运行目录。

Linux 版已完成清单与预检。排队的任务包括 949 份源码检查、25 包入门程序以及 937 个独立程序的 JIT 和独立运行。另用 935 版副本加入同名表单范例，在自动、静态、动态三种模式下通过 3 次 JIT 和 9 次独立运行。[连接槽专项](#2026-12-31-linux-连接槽越界修复复验)单独记录。

934 版调用计数复查中，6 组专项通过采集和重放，随后脚本因局部变量遮蔽函数名而中止。修订脚本已通过语法和名称检查。另一批 1,000 个合同程序和 925 个范例使用的计数库摘要不同，保留两批独立记录，未合成总体命中率。

## 2026-12-31 可空字符串比较的编译器补丁

[Windows x64 补丁](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/join1356/compiler-patch/xlang-938-r3-compiler-90bb23f21.zip) · [验收记录](../dev/release-materials/provenance/xrt-938-coalesced-comparison-windows-20261231.json) · [交互报告](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/join1356/measure1/measure.html) · [专项测试](../test/xrt/text_comparison.xl) · [查询案例](../lib/bindings/xhttp/bench/query.xl)

提交 `90bb23f21` 优化了 `(value ?? "") == "apple"` 一类表达式。参数或未被捕获的局部变量在选值后立刻参与比较，且两条分支只有读取和字面量回退时，生成器可直接引用原字符串。右侧可能执行用户代码时，先保存左值快照。返回字符串、调用函数计算默认值以及调试模式仍保留原先的求值和清理。

将第三版 ZIP 和补丁分别解压到两个新目录。仅将补丁内的 `xlc.dll` 复制到新解压的第三版 `xl.exe` 旁，替换同名文件。切勿覆盖现用工具链。补丁的 README 列出了两份压缩包的使用顺序及编译器指纹。在补丁目录执行 `python -B tools/check_xrt_text_comparison.py --xl "第三版目录/xl.exe"` 即可复验。已经按此方法验证 2,022 个文件中只有编译器变化，并运行 `xhttp/examples/match_query_fields.xl`。

三组测试各跑 32 轮，JIT 和独立程序输出一致，均无重分配。下表单位为 XRT 分配次数。

| 负载 | 第三版 | 应用补丁后 | 两版调试模式 |
| --- | ---: | ---: | ---: |
| 96 次含字面量的比较 | 32 | 0 | 192 |
| 128 次变量比较 | 0 | 0 | 256 |
| 128 次含可空选择的比较 | 224 | 0 | 256 |

在两套编译器上分别以动态、静态方式复测 WebSocket 握手与升级、HTTP 连接槽越界、模型流中断和 XWORK 按步恢复。每套均通过 10 次 JIT 和 10 个独立程序。此项验证范围限于这 5 个案例。

性能测试固定 461 个输入、61 个程序映像和 278 组负载，每组 7 对进程。重新核对了 3,892 份输出及回放报告。每个进程先调用一次，再连续调用 128 次。下表每行包含动态、静态两组，单位为每次热调用的分配中位数。

| XHTTP 负载 | 手写 C | 第三版 | 应用补丁后 |
| --- | ---: | ---: | ---: |
| `direct` | 0 | 10 | 7 |
| `snapshot` | 3 | 107 | 104 |
| `snapshot_cursor` | 3 | 26 | 23 |
| `snapshot_text` | 3 | 15 | 12 |

这 8 组的全部首次和热调用都稳定少分配 3 次，C 对照和重分配次数不变。另有 4 组 XWS-Server 分发计数波动，其中静态 `dispatch` 仅中位数一致。按中位数匹配 202 组，逐对匹配 201 组，仍有 77 组存在差异。未将计数波动计为优化收益，耗时需要单独分析。

### Linux 可空字符串比较复验

[Linux 复验记录](../dev/release-materials/provenance/xrt-938-linux-coalesced-comparison-20261231.json)使用第三版 `c8f1289ab` 和含补丁的 `90bb23f21` 分别生成 Linux x86-64 工具链，在隔离的 QEMU 虚拟机中运行。测试源码与 Windows 补丁包内的三份文件逐字节一致。

两版的普通和调试模式均通过 JIT 和独立程序。三组比较在普通模式下的分配次数从 32、0、224 降至 0、0、0，调试模式保持 192、256、256。两种模式均无重分配。两版还分别通过原生视图数组测试。此处只验证比较和数组行为，278 组性能数据来自 Windows。

## 2026-12-31 Linux 938 第三版字符串比较复验

[Linux 记录](../dev/release-materials/provenance/xrt-938-linux-r3-comparison-20261231.json) · [Windows 同源测试](#2026-12-31-windows-938-第三版字符串比较复验)

在无网络的 QEMU Linux x86-64 环境中，分别装入由 `3f635981d` 和 `c8f1289ab` 构建的两套工具链。每套构建包含 4,719 个目标文件。两版的命令行程序相同，运行库、编译器和数组测试程序分别构建，映像有差异。

两个版本都使用 `c8f1289ab` 对应的测试源码。普通和调试模式的 JIT、独立程序共执行 8 次，结果与下方 Windows 表逐项一致。普通模式下，96 次含字面量的比较从 192 次分配降至 32 次，128 次变量比较从 256 次降至 0 次。调试模式保持 192 次和 256 次。以上均无重分配。

两版另通过原生视图数组测试，覆盖可空元素、动态投影、栈上数组、循环引用及内存不足回滚。这里记录的是模拟环境下的执行和分配次数，未测量原生主机速度。938 个 Linux 范例需单独验收。

## 2026-12-31 Windows 938 第三版全量运行

[逐包记录](../dev/release-materials/provenance/xrt-trial938-windows-r3-20261231.json) · [278 组性能对照](../dev/release-materials/provenance/xrt-bench-938-windows-r3-20261231.json) · [第三版试用包](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/kit1354/kit3/xlang-xrt25-windows-x64-938-r3.zip) · [离线手册](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/base1348/browser1/xrt25-938-windows.html)

从第三版 ZIP 重新解压，核对 2,022 个文件、950 份范例源码的检查结果和 25 个包的联合导入结果。938 个可执行范例各跑一次 JIT 和一次独立程序，输出逐项与第二版和手册一致。已核对 938 个不同的独立映像和输入报告。929 个程序使用对应包的静态归档，XACME 的 9 个程序使用常驻组件。还从手册逐份还原下载源码，核对了 120 个多文件范例的依赖。

第三版封包时随附的说明写的是当时已完成的第二版全量回归。后续验证仍使用原封不动的第三版 ZIP，SHA-256 为 `a2d2a576fb6e810cba5ce16aff4cb1bb14cc9914f0bb92fc7f714f7aaee92891`。本节保留原第三版数据，[总表](#产品与首轮工作顺序)已更新至 SSE 修订包。可选编译器补丁单独计数。

性能实测从第二版解压后仅更新编译器。逐文件复核确认这些输入与第三版仅相差根目录说明。实测、回放及逐进程重新计算一致，201 组与手写 C 逐对相同，另 77 组有差异。详见[分组变化](#2026-12-31-windows-938-第三版字符串比较复验)。

### 复验单独提供的手册

在仓库根目录执行下面的 PowerShell 命令。脚本从[第三版记录](../dev/release-materials/provenance/xrt-trial938-windows-r3-20261231.json)读取归档和手册路径。运行时需要对应的本地验收材料。

```powershell
$trial = Get-Content -Raw -Encoding UTF8 dev/release-materials/provenance/xrt-trial938-windows-r3-20261231.json | ConvertFrom-Json
$base = Join-Path $trial.evidenceRoot 'kit1354'
$prefix = [IO.Path]::GetFileNameWithoutExtension($trial.archive)
python -B tools/check_xrt_portable.py --archive $trial.archive --prefix $prefix `
    --platform $trial.platform --runtime-sha256 $trial.tree.runtimeSha256 `
    --inventory "$base/kit3/inputs.json" --example-checkout . `
    --guide-file $trial.guide --guide-sha256 $trial.guideSha256 `
    --stage-report "$base/stage3/report.json" --run-report "$base/full3/cases/report.json"
```

`--guide-file` 读取独立 HTML。手册随包发布时改用 `--guide <包根目录下的文件名>`。两者只能选一个。`--guide-sha256` 按原始文件字节校验手册，两种来源均适用。核对通过后，第三版应报告 `checkedFiles=950`、`verifiedOutputs=938` 和 `guide.multiFile=120`。此命令重读已有记录，不会重新编译或执行范例。

## 2026-12-31 Windows 938 第三版旧包迁移

[迁移记录](../dev/release-materials/provenance/xrt-938-windows-r3-migration-20261231.json) · [升级工具](../tools/stage_xrt_upgrade.py) · [验收工具](../tools/check_xrt_upgrade.py)

以本机运行目录为起点，在独立副本中把 218 个包迁移到 224 个。保留 196 个，新增 17 个，替换 8 个，移除 11 个旧包，同时迁移 3 个依赖包 `volc.core`、`volc.phone`、`volc.sts`。原有 `xge_shape_ex` 要求的 `_xge_native` 版本和 ABI 仍与安装版本不同。此次没有新增依赖冲突。

原宿主与第三版均核对了 69 个运行时符号和 24 套原生 SDK。第三版联合程序通过 JIT 与独立运行，选中 25 个扩展和 24 个静态归档。迁移后选出的 57 个课程全部通过，无跳过。另核对了 4 对 MQTT、Redis 示例及 C 对照的输出，运行了 6 个 HTTP 示例和 4 个 HTTP 配套 C 程序。共验证 76 个不同的独立程序映像。验证结束时原运行目录的包、范例和工具链摘要均未改变，迁移副本已经清理。

## 2026-12-31 Windows 938 原第三版调用覆盖回放

[逐包统计和计数归档](../dev/release-materials/provenance/xrt-workloads938-r3-windows-20261231.json)记录的是使用 XRT `6c39a9ab` 的原第三版。它有已知的 SSE 偶发崩溃。以下结果仅用于核对原生调用，不能作为修订包的运行或稳定性证明。

原构建目录清理后，重新用 `gcov` 读取 52 组共 134 份原始计数。929 个范例提供 60 份计数，1,001 个契约程序提供 57 份，6 组专项提供 17 份。逐项复算后与合并报告一致。可在仓库根目录执行以下命令。

```powershell
python -B tools/check_xrt_profile_archives.py --receipt dev/release-materials/provenance/xrt-workloads938-r3-windows-20261231.json
```

24 个动态库按包和函数名去重，在 3,353 项声明中记录到 3,299 项调用。范例命中 2,772 项，其中本包 2,657 项，仅其他包 115 项。契约测试另外命中 468 项，专项再增加 59 项。XWORK 的 217 项都在范例阶段执行，XSSH 的 586 项中有 470 项由范例命中，116 项由契约测试补齐。统计包括库内调用，不代表每个语言入口或分支都已单独执行。

余下 54 项分三类。XHTTP-Server 的 8 项和 XMQTT 的 1 项走等效入口，原函数计数仍为零。XLLM-Session 的 2 项令牌估算由 XLLM 提供，在实现所在包记录调用。XACME 的 43 项在[常驻组件专项](#2026-12-31-windows-938-第三版-xacme-常驻组件)单独统计。

## 2026-12-31 Windows 938 原第三版契约测试

[分包结果与原始计数索引](../dev/release-materials/provenance/xrt-contracts938-r3-windows-20261231.json) · [离线回放工具](../tools/check_xrt_profile_archives.py)

原第三版在 24 个动态库上运行了 22 组、1,001 个 JIT 契约测试。构建目录清理后重新读取 57 份计数，命中结果与原始记录一致。1,034 个输入文件中，1,019 个与 Git 源码逐字节一致，其余 15 个文件使用试用包原有的 CRLF 换行，换行统一后与源码一致。另复核六组专项的 17 份计数，未并入本节统计。

按包内函数名去重，3,353 项中有 3,055 项实际执行，202 项计数为零，96 项没有计数器。后者包括下节单独验证的 43 项 XACME 入口。相比 926 版，新增命中的函数是 `xllmCompactionRetainedTokens`，XLLM-Session 组调用 4 次，XWORK 组调用 1 次。统计包含库内调用，不能据此确认所有语言层行为。

首次范例计数因 `send_server_events` 访问冲突中断。本节只记录已完成的契约测试，不计入这批范例。见[修复和复验](../dev/release-materials/provenance/xrt-http-server-watch-20261231.json)。

## 2026-12-31 Windows 938 第三版 XACME 常驻组件

[各程序命中的函数](../dev/release-materials/provenance/xrt-acme938-r3-profile-20261231.json) · [本机签发测试](../lib/bindings/xacme/test/flow.xl) · [计数与回放工具](../tools/check_xacme_calls.py)

第三版中，9 个教学程序合计命中 12 个原生入口，8 个测试合计命中 42 个。两组的并集为 42/43，包含常驻组件内部调用。每个程序都核对了普通独立程序与插入计数代码后的输出。账户读取和本机模拟证书流程还验证了 JIT。重放 17 份原始计数后，各程序的逐函数计数与 926 版一致。

唯一未命中的是 `xrtAcmeClientIssue`。该[上游函数](../lib/bindings/xacme/upstream/xacme.h#L12362)把备用证书选项设为 `false` 并转发给 `xrtAcmeClientIssueEx`。[语言层](../lib/bindings/xacme/src/xacme.xl#L181)的 `Client.Issue` 通过[常驻组件](../src/runtime/xl6_xacme.c#L336)用相同选项直接调用后者。模拟流程分别执行 `Issue` 和 `IssueEx`，计数器记录了两次 `xrtAcmeClientIssueEx`。真实证书服务和 Linux 运行另行验证。

## 2026-12-31 Windows 938 第三版字符串比较复验

[试用包](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/kit1354/kit3/xlang-xrt25-windows-x64-938-r3.zip) · [验收记录](../dev/release-materials/provenance/xrt-938-borrowed-comparison-windows-20261231.json) · [性能报告](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/borrow1353/measure1/measure.html) · [测试源码](../test/xrt/text_comparison.xl)

以第二版为基准，2,022 个文件中仅 `xlc.dll` 和根目录说明有变化。生成器的改动见 `49b3eb35d` 和 `c8f1289ab`。拆分生成器文件前后的 GCC 预处理输出逐字节一致。普通函数对局部变量和参数做字符串相等或不等比较时，若从读取到比较期间不会改变该值，可直接借用字节。如果右侧要执行用户函数，仍会先保存左值副本。调试模式保留原有处理。

复验第三版时，请在 `c8f1289ab` 对应的源码根目录运行 `python -B tools/check_xrt_text_comparison.py --xl <解压目录>/xl.exe`。每组运行 32 轮，JIT 与独立程序输出一致。下表单位为 XRT 分配次数，两组均未发生重分配。

| 比较负载 | 第二版普通模式 | 第三版普通模式 | 两版调试模式 |
| --- | ---: | ---: | ---: |
| 96 次含字面量的比较 | 192 | 32 | 192 |
| 128 次变量比较 | 256 | 0 | 256 |

性能对照固定 25 个包和 461 份输入，覆盖 278 组场景。每组 7 对实测，每个进程先调用一次，再连续调用 128 次。复核 3,892 份进程输出后，回放生成的计数文件和 HTML 报告均与实测逐字节相同。

下表按动态、静态链接分别计组，后三列是每次热调用的 XRT 分配中位数。与第二版相比，这 20 组在全部 7 对首次调用和热调用中均减少了相同的每次分配量，C 对照和重分配数保持不变。

| 负载 | 组数 | 手写 C | 第二版 | 第三版 |
| --- | ---: | ---: | ---: | ---: |
| XHTTP `direct` | 2 | 0 | 21 | 10 |
| XHTTP `snapshot` | 2 | 3 | 118 | 107 |
| XHTTP `snapshot_cursor` | 2 | 3 | 37 | 26 |
| XHTTP `snapshot_text` | 2 | 3 | 26 | 15 |
| XHTTP-Server `lookup`、`matches`、`visit` | 6 | 0 | 6 | 2 |
| XHTTP-Server `capture` | 2 | 0 | 7 | 3 |
| XWS-Client 和 XWS-Server `protocol_copy` | 4 | 0 | 2 | 1 |

相较[仅优化字面量的版本](#2026-12-31-字符串比较的分配复验)，本次改动使表中 16 组 HTTP 负载每次再少分配 4 次。4 组 WebSocket 协议复制的收益来自上次优化。另有 4 组 XWS-Server 分发负载的计数波动，不计入收益。与手写 C 逐对核对，201 组的分配和重分配次数一致，77 组仍有差异。分配次数不能直接换算为耗时改善。

第三版通过了 950 份源码检查、25 包联合导入和 3,078 项常量的 JIT 与独立运行验证。3,353 个函数声明均可追溯到实现。每包抽取一个入门程序，检查动态 JIT、两种链接方式的 50 个独立程序和 50 个共享模块。每个模块调用两次，检查结果和卸载。另复验了握手、升级回滚、HTTP 数组槽越界、流中断和逐步恢复。

[第三版全量运行记录](#2026-12-31-windows-938-第三版全量运行)已补齐。[Linux x86-64 专项](#2026-12-31-linux-938-第三版字符串比较复验)已验证两组比较和原生视图数组。本次没有替换现用运行目录。

## 2026-12-31 字符串比较的分配复验

[生成器源码](../src/cgen/xl6_ir_cgen_local_storage.c) · [专项测试](../test/xrt/text_comparison.xl) · [逐组变化](../dev/release-materials/provenance/xrt-938-text-comparison-windows-20261231.json) · [候选编译器交互报告](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/abi1351/measure1/measure.html)

Windows x64 验证使用 938 第二版的隔离副本，只替换 `xlc.dll`。编译器源码为 `49b3eb35d`。若能证明字符串字面量只为这次比较创建，普通函数的等值和不等值比较会直接读取静态字节。左右两边分别检查，异常清理时跳过这些静态字节。调试模式、闭包和返回给调用方的字符串保留原有处理。

在 `49b3eb35d` 对应的源码和编译器下，32 轮共 96 次比较，普通模式的 XRT 分配从 192 次降至 96 次，调试模式保持 192 次。JIT 和独立程序结果一致。另以动态和静态链接验证了客户端握手、服务端升级回滚、HTTP 数组槽越界、XLLM 流错误和 XWORK 逐步恢复。五个用例的新旧结果均一致。

| 场景 | 实测组数 | 手写 C | 原编译器 | 新编译器 |
| --- | ---: | ---: | ---: | ---: |
| XHTTP `direct` | 2 | 0 | 21 | 14 |
| XHTTP `snapshot` | 2 | 3 | 118 | 111 |
| XHTTP `snapshot_cursor` | 2 | 3 | 37 | 30 |
| XHTTP `snapshot_text` | 2 | 3 | 26 | 19 |
| XWS-Client 和 XWS-Server `protocol_copy` | 4 | 0 | 2 | 1 |

表中后三列为每次热调用的 XRT 分配中位数。12 组的首次调用和热调用都逐对减少了相同次数的分配。另有 4 组 XWS-Server 分发负载的 C 对照计数也发生变化，未将其计入优化收益。全部 278 组中，201 组逐对一致，77 组仍有差异。原试用包和总表继续使用下方的第二版结果。此次未验证 Linux 上的编译器改动。

## 2026-12-31 Windows 938 第二版的 278 组性能对照

[逐组分配记录](../dev/release-materials/provenance/xrt-bench-938-windows-20261231.json) · [交互报告](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/bench1350/check1/measure.html) · [937 版对照](#2026-12-31-windows-937-的-278-组性能对照)

使用第二版 ZIP 中的编译器、运行库和 25 个扩展包，第 18 版负载共生成 61 个不同的程序。每组启动 7 对 xlang 和手写 C 进程，分别统计首次调用和随后 128 次热调用。逐项复算 3,892 个进程的原始记录，201 组每一对的 XRT 分配与重分配都相同，77 组有差异。回放得到的计数文件和 HTML 报告均与实测逐字节相同。

与 937 版相比，有差异的场景名单相同。只有 XWS-Server 的 `dispatch`、`dispatch_copy` 在静态、动态链接下的具体差值有变化。XWS-Client 和 XWS-Server 各自的 `protocol_copy` 在两种链接下每次热调用的分配中位数均比手写 C 多 2 次。这些数字只描述所测负载中的 XRT 内存操作，不能据此推断所有接口的耗时或桥接成本。

## 2026-12-31 Windows 937 的 278 组性能对照

[逐组分配记录](../dev/release-materials/provenance/xrt-bench-937-windows-20261231.json) · [交互报告](D:/xlang-dev-materials/xrt25/01a28921-f065-7653-870c-594820d7d803/paired1345/check1/measure.html) · [935 版对照](#2026-12-30-windows-935-的-278-组性能对照)

每组 7 对 xlang 与手写 C 进程，共 3,892 个进程。按首次调用和连续 128 次调用的原始计数逐对复算，201 组的 XRT 分配和扩容均一致。与 935 版的 197 组相比，新增的 4 组均为 XHTTP-Server 数组槽发布，覆盖静态和动态链接下的成功与占用分支。其余 77 组仍有差异。测量与重放得到相同的计数文件和 HTML 报告。分配一致不能说明耗时相同。

## 2026-12-31 XWORK 按生成步骤恢复草稿

[离线范例](../lib/bindings/xwork/examples/step_recovery.xl) · [授权测试](../lib/bindings/xwork/test/recovery_consent.xl) · [Windows 记录](../dev/release-materials/provenance/xrt-xwork-step-recovery-20261231.json)

XRT `6c39a9ab` 的 XWORK 核对了 217 个导出函数和 179 个常量。另直接调用三个内联函数判断响应头前断连、工具草稿错误和响应流空闲。路由回调可为每次生成单独设置替换额度。工具结果提交后，新的一步可重新使用额度，已执行的工具仍只运行一次。原有按整次运行计数的方法保持原行为。

在隔离的 Windows 工具链副本上，8 个源码用例均通过 JIT 和独立运行。将 XWORK 及 5 个依赖一起构建后，路由授权测试还通过自动、动态和静态三种链接方式的 JIT 和独立运行。覆盖未完成上传、已收到响应、幂等键、明确拒绝、工具草稿和空闲超时。复用回调时，第二个请求只允许参数纠正，不继承上一请求的替换额度和响应头前断连授权。

独立计数程序运行 3 次，每次在 4 种授权组合下分别重复 128 轮、每轮判断 10 种诊断。进入回调后的策略设置和判断均未增加 XRT 分配或扩容。统计范围不含创建智能体、嵌套回调、请求发送和等待。此项单独验证，原有 278 组性能对照保持原记录。
