# xcron 表达式、日历与调度

此包复用同一版 XRT 的表达式、日历和调度器实现。16 个上游函数均有语言入口。调度器由调用方驱动，需使用已登记两个时钟与等待接口的配套编译器。 [上游基线](../../../dev/extlibs/xrt-integration/upstream.json)

## 运行示例

从[十三个本机示例](examples/README.md)入手。在 SDK 根目录运行第一个诊断示例。直接测试仓库源码时，将 `XLANG_PACKAGE_PATH` 设为 `lib/bindings` 的绝对路径，使用配套的 `xl` 运行 `lib/bindings/xcron/examples/` 中的文件。

```sh
./xl run extlibs/xcron/examples/diagnose.xl
```

## 原生合同

| 上游入口 | 语言入口与数据 |
| --- | --- |
| `xcronExpressionCompile` | `Cron.compile` 编译明确的五字段或秒在首位的六字段表达式。`Cron.diagnose` 返回 `ExpressionIssue` 中的错误码、字段和零起始字节偏移 |
| `xcronCalendarMatch`、`xcronCalendarMatchCivil` | `Calendar.matches` 检查 UTC 毫秒时间戳，`matchesCivil` 检查不带时区的 `CivilTime` 标签 |
| `xcronCalendarNext`、`xcronCalendarNextCivil` | `Calendar.next`、`nextCivil` 返回原生状态、命中值和 `CalendarIssue`。只有 `XCRON_CALENDAR_FOUND` 发布命中值 |
| `xcronCalendarCursorInit`、`xcronCalendarCursorInitCivil` | `Calendar.cursor`、`cursorCivil` 创建持有稳定地址的游标。`reset`、`resetCivil` 在现有地址重新初始化并返回工作量 |
| `xcronCalendarCursorStep`、`xcronCalendarCursorStepCivil` | `CalendarCursor.step`、`stepCivil` 每次最多访问指定数量的额外月份。`XCRON_CALENDAR_PENDING` 可继续推进，`XCRON_CALENDAR_NONE` 表示正常耗尽 |

`Expression` 保存六个原生字段位图、通配符标记和方言，复制时不共享可变位图。`CivilTime` 保持 `xdatetime` 布局。其匹配输入忽略 `Offset`、`Weekday`、`YearDay`、`IsDST`，输出由 XRT 填写标准 Gregorian 元数据。普通编译与日历诊断沿语言异常传播，保留 `xrt.cron` 错误域及错误码。诊断专用操作在调用前后交换错误槽并释放临时错误，分配失败时仍返回上游写入的 `ExpressionIssue`。日历失败时的附加记录仍待通过通用外部结果约定公开。

原生游标在创建时快照输入，托管对象增加一次原生分配和资源控制记录。每次推进或重置使用原子交换和释放写入，允许不同线程串行使用同一个游标，并拒绝重叠操作。`close` 使现有别名失效。正常编译、匹配、搜索及推进在分配探针下保持堆分配数不变。

## 调度器

[按秒执行任务](examples/schedule_job.xl)演示注册与移除。[从工作线程唤醒](examples/wake_scheduler.xl)演示让等待提前返回。

```xl
import xcron

auto scheduler = xcron.Scheduler.open(c_size(4), xcron.XCRON_SECONDS6)
auto job = scheduler.add("* * * * * *", func()
    println("tick")
end)
auto status, report = scheduler.wait(2000)
if status == xcron.XCRON_SCHEDULE_DISPATCHED then
    println(report.Count)
end
scheduler.remove(job)
scheduler.close()
```

- `Scheduler.open` 设置最大任务数和表达式方言。`add` 返回一个任务编号。移除后重新使用相同槽位会生成新的编号。旧编号无法移除新任务。
- [复用任务回调](examples/reuse_callback.xl)适合多条规则执行同一动作，或频繁更新调度规则的场景。先在驱动线程调用 `xcron.PreparedCallback.open(callback)`，再用 `scheduler.addPrepared(expression, action)` 注册任务。每个任务各自持有一次引用。关闭 `action` 会让它和别名都不能再注册任务，已有任务仍然可以执行。取消任务用 `scheduler.remove(job)`。多个任务共享同一份捕获变量。
- 在创建线程调用 `poll()` 执行已到期任务，或用 `wait(毫秒)` 等待。`wait(0)` 立即检查，`xcron.WAIT_FOREVER` 允许无限等待。回调在驱动线程同步执行，异常传回调用者。禁止从回调重入驱动、增删任务或关闭调度器。
- 返回值包括调度状态和 `PollResult`。`Count` 是本次执行的任务数，只有 `HasNext` 为真时才读取 `Next`，单位为 UTC 毫秒。`IDLE` 表示轮询时无到期任务，`TIMEOUT` 表示等待到期，`WOKEN` 表示被唤醒。
- `scheduler.wake()` 用于调度器本身。跨线程传递 `scheduler.wakeHandle()` 返回的独立句柄，工作线程调用 `signal()`。调度器关闭后，尚存的句柄会拒绝唤醒。先结束工作线程，再分别关闭句柄和调度器。
- 注册会保留回调。任务移除、最后一次触发或调度器关闭时释放。容量不足、表达式不合法、旧任务编号等错误会通过异常报告。

## 迁移本地 crontab 规则

原来使用五字段本地表达式的程序可以把导入改为 `import xcron as crontab`。四个包级函数沿用旧接口的参数名和 Unix 秒单位。

| 调用 | 语义 |
| --- | --- |
| `isValid(expr)` | 接受空格或制表符分隔的五个数字字段，最多 1024 字节。支持 `5/15`，不接受别名和命令文本 |
| `matches(expr, timestamp)` | 按系统本地时区匹配到分钟，忽略秒 |
| `next(expr, fromTimestamp)` | 从给定时刻之后查找最早的本地整分钟，跳过缺失的本地时间，保留重复时刻。无效或 8 × 366 天内没有匹配时返回 -1 |
| `describe(expr)` | 保留原字段文本。全通配符返回 `every minute`，语法无效返回 `invalid` |

[描述规则](examples/describe_local.xl)保留原来的调用名称。[连续查找](examples/local_schedule.xl)演示如何用上一次的结果继续查找。语法有效的规则也可能永远没有匹配日期，例如 `0 0 31 2 *`。

`Cron.compile`、`Calendar` 和 `Scheduler` 仍遵循上游方言和原有时间单位。需要独立于系统时区的 UTC 毫秒搜索时使用 `Calendar.next`。兼容入口复用 XRT 的表达式编译、民用时间匹配和日历搜索，系统时区转换使用 `xrtTimeLocal`。

## 验收

```powershell
python tools/check_xcron.py --xl release/win_x64/xl.exe --out build/xcron-verification
```

脚本核对原生快照、39 个 XCRON 常量及无限等待值，并用受控时钟验证最后一次回调的释放，以实际编译器运行合同、资源生命周期和分配失败用例，构建并运行独立 AOT。隔离运行树用 `--default-package` 验证源码归档。 [表达式与日历验收回执](../../../dev/release-materials/provenance/xrt-xcron-calendar-candidate-20261204.json)

运行 `python tools/check_xcron_local.py --xl release/win_x64/xl.exe --legacy release/win_x64/extlibs/crontab --out build/xcron-local` 可对照旧包和新包。脚本为两个包分别启动独立进程，比较 38 条规则的输出和错误处理。只检查新包时可省略 `--legacy`。在安装了 IANA 时区数据库的 Linux 上，改用 Linux 的编译器路径并追加 `--zones`，验证 UTC、纽约和豪勋爵岛的本地时间边界。

## 静态和动态库

`stage_xcron_native.py` 从锁定的 XRT Git 提交读取完整声明，用上游头和指定 SDK 分别编译，检查 16 个函数、回调、记录布局和常量。原生包链接全部 16 个上游函数，5 个内部辅助函数保持私有。另有两个绑定专用查询用于取得下一可用槽位和判断最后一次回调，调度器内部结构只由提供库读取。

在隔离的编译器目录中测试，目标 `extlibs/xcron` 与输出目录均要尚未创建。用同一套 SDK 的宿主声明和编译器。以下命令从仓库根目录执行，Linux 对应的 CLI 名为 `xl`。

```powershell
$hostDir = (Resolve-Path build/xcron-host).Path
python -B tools/stage_xcron_native.py --sdk "$hostDir/include" --host-include "$hostDir/include" --xrt ../xrt --package-root "$hostDir/extlibs" --out build/xcron-provider
python -B tools/check_xcron_native.py --xl "$hostDir/xl.exe" --out build/xcron-source --source
python -B tools/check_xcron_native.py --xl "$hostDir/xl.exe" --out build/xcron-native
```

安装包检查包含错误 ABI、布局、头文件哈希、缺失符号及更换宿主时的拒绝行为。随后再次使用原实例。四个下游共享模块分别静态与动态链接，在同一次加载中连续调用两次并释放。

## 手写 C 对照

`python tools/check_xcron_bench.py --xl <隔离运行树>/xl.exe --out <新的基准目录>` 从同一个进程中的相同原生实现测量首次调用与热路径，并对每组 128 次调用取堆计数。Linux 指定隔离运行树中的 `xl`。原生包可追加 `--native-linkage static` 或 `--native-linkage dynamic`。程序会校验输入报告中的提供库哈希与可执行文件的导入表。下表是原有源码模式数据。

| 工作负载 | xlang / 手写 C 热路径中位数范围 | 每 128 次调用额外分配 |
| --- | ---: | ---: |
| 编译表达式 | 1.25–1.65 倍 | 0 |
| 匹配 UTC 时间 | 1.91–2.87 倍 | 0 |
| 搜索下一次 UTC 触发 | 1.62–2.24 倍 | 0 |
| 创建、推进并关闭游标 | 8.44–17.09 倍 | 384 |

游标对照中，手写 C 使用调用方的栈存储。语言路径增加稳定地址的分配、托管资源的准入与关闭，以及推进时的原子检查。表达式校验和日期搜索分别使用相同的上游实现。 [表达式与日历验收回执](../../../dev/release-materials/provenance/xrt-xcron-calendar-candidate-20261204.json)

批量搜索可以按[复用游标范例](examples/reset_cursor.xl)先创建一个游标，每轮调用 `reset` 重设表达式和窗口，再调用 `step`，最后在 `finally` 中统一关闭。每轮都要检查重设状态和搜索结果。基准中的 `cursor_reset_step` 与 `cursor_create_step_close` 使用相同的 UTC 窗口和步数。前者单独计量重复搜索，排除一次性的创建和关闭。Windows x64 的源码、静态和动态模式下，每 128 次重复搜索的额外 XRT 分配降至 0，热路径耗时仍高于手写 C。

调度器对照每次创建一个单槽调度器，注册同一条五字段规则，立即移除任务，确认轮询为空，最后销毁调度器。每轮执行 500 次，不计等待和回调执行时间。Windows x64 静态与动态包分别交替运行 C 和 xlang，JIT 与 AOT 每组 128 次均记录 384 和 1280 次 XRT 分配，全部归还。每次操作额外 7 次分配，仍需优化。测量时主机同时执行其他测试，不把本次计时作为性能阈值。

本地兼容入口的两项对照分别查找下一次触发和生成五个字段的描述。C 与 xlang 使用相同的本地日历适配实现，在 128 次热调用后分别核对分配、释放和存活字节。此对照衡量调用和返回值管理的成本，不比较两套解析器。
