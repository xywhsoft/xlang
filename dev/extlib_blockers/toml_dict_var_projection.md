# XLang 容器到 C var 的投影阻断

## 2026-12-03：普通字典可投影，日期身份不能

Windows 当前发布包使用原样写出器。最小字典源和中央用例均
`check/build` 退出 0、JIT/AOT 退出 1，报根值不是 dict。
隔离副本只让 `stringify/save` 调用公共数据投影
`xl6ForeignDataSnapshotV1`：最小源 JIT/AOT 均通过，原中央用例
继续运行到 `TOML date constructor` 断言才失败。生成 C 确认实际
调用了该桥。该副本未安装。

[独立复现](toml_datetime_wire_snapshot.xl)直接导入未修改的包，
不依赖隔离副本。构造器和解析返回的日期在投影前都可识别；
投影后普通字段仍在，但独立日期与嵌套日期均失去其 XRT 类型身份。
Windows 和 Linux x64 均 `check/build` 退出 0、JIT/AOT 退出 1：

```text
direct date tag:  false
nested date tag:  false
AssertionError: snapshot cannot preserve TOML date identity
```

在隔离副本的 Windows JIT/AOT 下，原生日期
`created = 2026-07-16` 因此会写成 `[created]` 与多个字段。
这是候选修法改变了 TOML 数据合同，不是它已经改善发布版。普通数据
快照没有承诺保留特定扩展的类型身份，不能据此要求所有快照保留元数据。
本次 Windows 基线与候选、Linux 独立复现日志位于
`F:/xlang-validation/toml-current-baseline-20261203`。

后续优先让 C/XLang 共用同一写出器，通过公开、线性只读游标遍历
对象结构，并向写出器保留日期叶子的原生身份；同一能力还可用于 netrc。
现有 native dict 的 `At(index)` 每次从头迭代，不能用它做全表遍历。
不要识别私有容器指针、把同名普通字段当作日期标签，或绕过配额做
全树复制。验收需覆盖普通同形表、四种日期类别、嵌套表和表数组、
写出失败不替换旧文件、各类限额及逐点 OOM。M1 仍开，未改主线。

## 历史复验（2026-11-02）

Windows 默认门 72 阶段、Linux 默认门 73 阶段，除最后原中央
`test/cases/extlib_toml.xl` 外均通过；均在语言字典传入写出器时
报 `TypeError: TOML document root must be a dict`。各九个普通 AOT、
新内联表失败恢复测试与 C/XLang 范例通过，不能代替这个原正例。

Windows 对 `release/extlibs/toml/test/root_argument_repro.xl` 的
`check` / `build` 仍退出 0，JIT / 独立程序均退出 1。该源先验证
parse 返回的配置可写出，再直接传语言字面量字典，是现行最小复现。
本轮仅修包内泄漏，不修改容器表示和桥接；建议继续按下文统一投影
与所有权边界修主线，修后先复验原最小源，再跑完整门禁。默认门在
首个失败处停止，后续原语言边界及文件互通未执行，不记为通过。
证据：`docs/reports/extlib-toml-inline-cleanup-20261102.json`。

## 历史定位

2026-10-26 正式 `build.bat` 重建三件发布物后复验：
`./release/xl.exe run release/extlibs/toml/test/root_argument_repro.xl`
仍退出 1，报 `TypeError: TOML document root must be a dict`。
默认 `release/extlibs/toml/test/check.ps1` 严格 C 语法及 C 边界通过，
首个 XLang 边界用例失败，未进入 AOT。继续按下述共享 foreign `var`
字典投影问题处理，不在 TOML 包内解读语言私有句柄；主线修复后
先跑最小复现，再跑双平台完整包门禁。

2026-10-24，更新后的 Windows 发布版 `xl.exe`。

在 `demo6` 目录运行：

```powershell
./release/xl.exe run release/extlibs/toml/test/root_argument_repro.xl
```

预期：两个 `stringify` 都接受语言层的字典。实际：`toml.parse()` 的
结果可写出；XLang 字面量赋给 `var` 后，第二次写出报
`TypeError: TOML document root must be a dict`。默认包门禁
`release/extlibs/toml/test/check.ps1` 在 XLang 边界阶段同样失败；
严格 C 语法和 C 边界先通过。

生成代码对 XLang 字典调用 `xl6DictCreateTakeV1` 和
`xl6DictProjectionTakeV1`，其结果是运行时受控句柄；TOML 的
`xtoml_stringify_text(xvalue*, ...)` 最终调用 `xrtTomlStringify`，
要求根值的 XRT tag 为 `XVALUE_OBJECT`。这是语言容器传入 C/XRT
`var` 参数时缺少明确投影的问题。不能在 TOML 包里解读私有句柄，
也不能仅把错误改名后视为通过。

建议在主线统一定义静态 `dict` 到 C/XRT `var` 的值投影及所有权，
同时验证数组、集合和嵌套容器，而非为 TOML 单独开兼容路径。
修复后重跑最小复现、Windows/Linux 包门禁及 AOT。

## 同族复现：statistics 数组

运行：

```powershell
./release/xl.exe run release/extlibs/statistics/test/array_var_projection_repro.xl
```

预期 `statistics.count([2, 4])` 为 2；当前断言失败。
`statistics` 的 C 入口 `xstat_count(xvalue*)` 只接受 `XVALUE_ARRAY`，
而 XLang 数组生成路径使用受控数组句柄。默认包门禁的严格 C、ABI、
C 边界和三组 C 范例通过，首个 XLang 主用例在 `count` 断言失败。
修复投影时须同时覆盖数组与字典，而非只让单个包识别运行时句柄。
