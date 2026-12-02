> 历史工作树记录：以下结果对应文内冻结版本，不自动代表主目录当前 0.6.0；需在当前发布物上复验。

# 原生 xvalue 数组返回后的内容相等性不一致

## 2026-12-03：不依赖扩展库的隔离复现

[XLang 入口](native_array_equality.xl)与 [C 生产者](native_array_equality_c.c)
只用公开 XRT API，不导入 shellwords/money 或第三方库。在仓库根运行：

```powershell
release/win_x64/xl.exe run dev/extlib_blockers/native_array_equality.xl dev/extlib_blockers/native_array_equality_c.c
```

Windows 与 Linux 的 check/build 均为 0，JIT 和独立程序均为 1。
纯 C 直接调用 `xrtValueEqual`、经 XLang 比较两个独立 C 数组、两个
语言数组的控制组均通过。混合来源数组的元素正确（含 NUL、UTF-8），
但双向 `==` 为 false、`!=` 为 true；空数组和嵌套数组同样失败，
不同内容的混合数组仍判不等。两包原复现也分别重跑了两种执行方式，
仍失败；Linux money 用现行包源码的隔离副本，未安装。

修复目标是公共比较对各后端读取同一内容语义，而不是替某个包复制
返回值。共享路径需同时核对纯 C 数组、语言数组、混合来源的两种
顺序、嵌套、空值和不等负例；上述文件保留为真正的红色正例。

外部证据根：`F:/xlang-validation/native-array-equality-20261203`。

| 证据 | SHA-256 |
| --- | --- |
| `windows-ce0c7ec133624b8ba83b4106650ee52c/results.json` | `cb001362f3b0b4c1939b272655c6434617d3efaf2dde35205802a8c951e79720` |
| `linux-b7dj2P/checks.txt` | `9b3bbe1113aca08fb74d70d96aa15d401caec7a32f65c918dd34898c728170b3` |
| `linux-b7dj2P/inputs.sha256` | `3cc2461da46e341f35402d91a402416e8f3f6d65154391b99d685f49cff43f05` |

## 2026-12-02：shellwords 字符串数组对照

从仓库根运行：

```powershell
release/win_x64/xl.exe run dev/extlib_blockers/shellwords_split_array_equality.xl
release/win_x64/xl.exe build dev/extlib_blockers/shellwords_split_array_equality.xl -o build/shellwords-equality.exe
build/shellwords-equality.exe
```

Linux 换用 `release/linux_x64/xl` 和无 `.exe` 的输出名。两平台均可
构建。JIT 和独立程序中，语言数组自对照成功，原生 `split` 数组的
长度和两项字符串正确，但 `foreign == native` 和 `native == foreign`
均为 `false`，断言退出 1。此复现不调用 `join`、不启用故障注入。
包内分配用例在独立验证四入口都恢复后仍保留原相等性断言。

建议主线联查语言数组和 foreign `XVALUE_ARRAY` 的比较分派及元素语义。
修复后同时复验两个方向、`!=`、空数组、嵌套与不等负控，再重跑两包
原门禁。不要让包复制返回数组以改变比较结果。双平台现场见
`dev/release-materials/provenance/shellwords-extension-runtime-20261202.json`。

## 早期记录

2026-10-30 根目录布局复验：两平台默认 money 门禁均完成 51 项可运行
前置检查（含新算术独立参照、九条生成原型、新旧双语与十条独立程序），
第 52 项原分配正例仍在数组相等性断言退出 1。最小源从仓库根执行
`release/xl.exe run dev/extlib_blockers/money_split_array_equality.xl`
（Linux 使用 `release/xl`），JIT/独立程序仍显示 plain/typed 为 true、
split 为 false，元素正确；check/build 仍成功。C 范例 AOT 这次已移到
阻断前并实际通过，但不能代替原分配/相等性边界。没有改相等断言或
逐项重建数组；修复建议仍为主线共享比较分派、投影与所有权处理。
当前具体报告见验收矩阵和任务台账 2026-10-30 Money 条目。下文为历史
执行顺序，不能用旧“没有执行到 C 范例”描述当前门禁。

2026-10-26 重建发布版复验：`money_split_array_equality.xl` 在
Windows/Linux 均输出 `plain: true`、`typed: true`、`split: false`，
且拆分结果长度与三个元素仍为 `3, 34, 34, 33`，最后断言退出 1。
一次将包内分配恢复测试临时改为逐元素比较后两平台门禁可通过，
但这绕开了外来数组的公开相等性合同，不能作为修复或签收证据；
包内红色相等断言已恢复。后续新增的 C 范例 AOT 检查在主线修复前
不会由默认门禁执行到。修复后须重新跑最小源、分配故障和完整双平台
门禁，再确认 C/XLang 范例独立 EXE 输出一致。

2026-10-24，使用当前 Windows 发布版 `release/xl.exe`，从 `demo6` 运行：

```powershell
release/xl.exe check dev/extlib_blockers/money_split_array_equality.xl
release/xl.exe run dev/extlib_blockers/money_split_array_equality.xl
```

`check` 输出 `ok`。JIT 中普通 `var` 数组、`array<int>` 与相同内容
字面量的 `==` 都为 `true`；`money.split(101, 3)` 返回的原生 XRT
`xvalue` 数组长度和三个元素分别为 `3, 34, 34, 33`，但它与
`[34, 34, 33]` 比较为 `false`，随后断言失败、退出码 1。
同一复现在独立 EXE 中先观察到完全相同的三行比较输出；
最终断言版应在主线修复时同时复验 JIT 与 AOT。

`money_native.c::xm_split` 用 `xrtValueArray` 和 `xrtValueInt` 构造结果，
元素值本身正确；差异只发生在 foreign `var` 返回容器与语言容器的
相等性边界。建议主线审查外来 `XVALUE_ARRAY` 的比较分派、元素
投影及运行时类型身份，使同内容的原生/语言数组遵守一致的 `==`
合同，并补 `!=`、嵌套数组及 EXE 回归。不要在 money 包内把结果逐项
复制成另一种数组来掩盖此问题。

`release/extlibs/money/test/check.ps1` 的 C 测试、语言主用例和错误类型
测试先通过，在 `test/allocations.xl` 的故障后恢复断言处失败；该断言
使用 `money.split(101, 3) == [34, 34, 33]`。包的完整 JIT/AOT 门禁
尚未签收。修复相等性后，需重跑最小 JIT/AOT 与默认包级门禁；若分配
故障扫描的 24 点上限仍未覆盖首个成功点，再单独调整扫描窗口。
