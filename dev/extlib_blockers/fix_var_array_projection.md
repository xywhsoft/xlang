> 历史工作树记录：以下结果对应文内冻结版本，不自动代表主目录当前 0.6.0；需在当前发布物上复验。

# FIX 语言数组进入原生 `xvalue*` 后不再是数组

## 2026-12-02 当前结果

原最小源不改，在当前 Windows/Linux x64 的 JIT 与独立程序均通过。
Windows 旧包已有快照桥接，最小源也通过；本轮用正式读取 ABI 直接借用
真实语言字段，并核对生成代码没有全量快照调用、64 字段预算、错误后的
输入寿命和退出码。C 仍只用 XRT 的 wire 值；无需修改主线或猜测私有类型。
普通包门禁全过，关闭 FIX 的 M1；不代表其他原生容器边界已经修复。
见 `dev/release-materials/provenance/fix-extension-runtime-20261202.json`。

## 早期记录

2026-11-02校验路径优化后复验：Windows57阶段前56、Linux原生61
前60通过，原中央build(var fields)仍在第一条数组调用失败。默认
仍退出1，后续旧语言路径未运行。最小源两平台check/build0、JIT/
AOT1，仍同一数组类型错误，不以只读取外部帧的成功替代构帧闭环。
Windows55输入/工具未变，Linux52冻结来源/四工具/boot保持；C完整
边界/374独立记录和各九份普通AOT过，不修改主线或制造容器旁路。
记录见`docs/reports/extlib-fix-validate-20261102.json`，现场分别
`build/test/fix_guard/run_0b9efc8976da4b23bfb10c78f2b230c1.json`与
`/var/tmp/xlang-fix-validate-mApXnqGa`。修复建议仍是下方统一extern
var投影身份/寿命排查，M1保持开放。

2026-10-30 根目录布局复验：Windows/Linux 默认包门禁分别前37/38项
满足预期（原C、新标签语法/双语、八实际原型、五个独立程序及独立记录
参照），最后仍在原中央构帧正例失败。最小源从仓库根目录运行：

```powershell
release/xl.exe check dev/extlib_blockers/fix_var_array_projection.xl
release/xl.exe run dev/extlib_blockers/fix_var_array_projection.xl
release/xl.exe build dev/extlib_blockers/fix_var_array_projection.xl -o build/test/fix_array_repro.exe
build/test/fix_array_repro.exe
```

Linux使用release/xl，输出目标用独占测试目录；两平台仍为check/build
成功，JIT和独立程序均退出1，同报数组类型错误。本轮只修包内标签语法，
没有主线变化；接收报文parse/validate通过不能证明语言数组构帧已修复。
原中央/边界/分配/双语构帧与AOT继续是必过正例，不改预期或在包内重建
私有语言容器。具体最终报告见验收矩阵FIX行与任务台账。

2026-10-25 使用当前 Windows `release/xl.exe`，从 `release` 运行：

```powershell
.\xl.exe check ..\dev\extlib_blockers\fix_var_array_projection.xl
.\xl.exe run ..\dev\extlib_blockers\fix_var_array_projection.xl
.\xl.exe build ..\dev\extlib_blockers\fix_var_array_projection.xl -o ..\build\test\fix_var_array_projection.exe
..\build\test\fix_var_array_projection.exe
```

`check` 报 `ok`，`build` 成功；JIT 与独立 EXE 都退出 1：
`ValueError: FIX build needs a BeginString and an array of field objects`。
最小文件只构造一个 `fix.field(35, "D")`，将其放入语言数组后传给
`fix.build`。完整 `extlibs/fix/test/boundaries.xl` 在第一条同形调用失败。

C 的 `xfix_build` 在处理任何字段前检查 `xrtValueType(pFields) == XVALUE_ARRAY`；
当前错误正来自这条检查。`tools/run_extlib_c.ps1 -Package fix -Source
release/extlibs/fix/test/test_fix.c` 退出 0，说明同一原生编解码器的 C
路径可用。此现象与 `foreign_var_container_projection.md` 中的其他包同形；
尚未在编译器内部定位具体丢失类型身份的步骤。

应在 xlang 的 extern `var` 到 C `xvalue*` 边界统一核对语言数组的
类型、元素所有权和调用期寿命。修复后先重跑本最小文件的 JIT/EXE，
再运行 FIX 的语言边界、双语范例及默认包门禁，并回归其他接收
`var` 容器的扩展包。普通扩展库任务不修改主线，也不在 FIX 内识别
私有句柄或重建数组作为兼容绕行。
