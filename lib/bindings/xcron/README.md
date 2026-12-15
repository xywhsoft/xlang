# xcron 表达式与日历

此包复用锁定的 XRT `xcron_expression` 与 `xcron_calendar` 实现，使用宿主的时间、错误、原子操作和内存接口。上游 `xcron_scheduler` 的 APP 线程、等待与回调合同待单独验收。 [上游基线](../../../dev/extlibs/xrt-integration/upstream.json)

## 运行示例

从[七个离线示例](examples/README.md)入手。从仓库根目录可直接选择源码包运行，已有同版本原生包时请清除 `XLANG_PACKAGE_PATH` 后从安装目录运行。

```powershell
$env:XLANG_PACKAGE_PATH = (Resolve-Path lib/bindings).Path
release/win_x64/xl.exe run lib/bindings/xcron/examples/diagnose.xl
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

## 与现有 crontab 的合同差异

`crontab` 的输入是本地 Unix 秒，`next` 严格晚于输入并按本地夏令时处理重复与缺失时刻，`describe` 返回人类可读文本。这个候选的 `Calendar` 使用 UTC 毫秒或无时区的民用时间标签，窗口和排他下界由调用方显式指定。系统本地时区的转换策略及文本描述仍需迁移验收，因此保留当前运行树中的 `crontab`。

## 验收

```powershell
python tools/check_xcron.py --xl release/win_x64/xl.exe --out build/xcron-verification
```

脚本核对原生快照和三十四个常量，以实际编译器运行合同、资源生命周期和分配失败用例，构建并运行独立 AOT。隔离运行树用 `--default-package` 验证源码归档。 [表达式与日历验收回执](../../../dev/release-materials/provenance/xrt-xcron-calendar-candidate-20261204.json)

## 静态和动态库

`stage_xcron_native.py` 从锁定的 XRT Git 提交读取完整声明，用上游头和指定 SDK 分别编译，检查 16 个函数、回调、记录布局和常量。日历包只链接前述 9 个公开函数，5 个内部辅助函数保持私有。宿主提供日期拆分、日期构造、月份天数和错误接口。游标另需原子操作支持。

在隔离的编译器目录中测试，目标 `extlibs/xcron` 与输出目录均要尚未创建。用同一套 SDK 的宿主声明和编译器。以下命令从仓库根目录执行，Linux 对应的 CLI 名为 `xl`。

```powershell
$hostDir = (Resolve-Path build/xcron-host).Path
python -B tools/stage_xcron_native.py --sdk "$hostDir/include" --host-include "$hostDir/include" --xrt ../xrt --package-root "$hostDir/extlibs" --out build/xcron-provider
python -B tools/check_xcron_native.py --xl "$hostDir/xl.exe" --out build/xcron-source --source
python -B tools/check_xcron_native.py --xl "$hostDir/xl.exe" --out build/xcron-native
```

安装包检查包含错误 ABI、布局、头文件哈希、缺失符号及更换宿主时的拒绝行为。随后再次使用原实例。两个下游共享模块分别静态与动态链接，在同一次加载中连续调用两次并释放。

## 手写 C 对照

`python tools/check_xcron_bench.py --xl <隔离运行树>/xl.exe --out <新的基准目录>` 从同一个进程中的相同原生实现测量首次调用与热路径，并对每组 128 次调用取堆计数。Linux 指定隔离运行树中的 `xl`。原生包可追加 `--native-linkage static` 或 `--native-linkage dynamic`。程序会校验输入报告中的提供库哈希与可执行文件的导入表。下表是原有源码模式数据。

| 工作负载 | xlang / 手写 C 热路径中位数范围 | 每 128 次调用额外分配 |
| --- | ---: | ---: |
| 编译表达式 | 1.25–1.65 倍 | 0 |
| 匹配 UTC 时间 | 1.91–2.87 倍 | 0 |
| 搜索下一次 UTC 触发 | 1.62–2.24 倍 | 0 |
| 创建、推进并关闭游标 | 8.44–17.09 倍 | 384 |

游标对照中，手写 C 使用调用方的栈存储。语言路径增加稳定地址的分配、托管资源的准入与关闭，以及推进时的原子检查。表达式校验和日期搜索分别使用相同的上游实现。 [表达式与日历验收回执](../../../dev/release-materials/provenance/xrt-xcron-calendar-candidate-20261204.json)
