> 历史工作树记录：以下结果对应文内冻结版本，不自动代表主目录当前 0.6.0；需在当前发布物上复验。

# 顶层 native-backed class 在独立 EXE 退出时失败

## 2026-12-05：26 包复验与无包析构轨迹

以当前发布编译器和隔离的同一批包源码复验：Windows、Linux 各跑了
26 包的 32 条原顶层正例、5 条既有最小顶层正例和 9 条对照。两端
37 条顶层用例均 JIT／构建成功，独立程序正文输出与 JIT 相同，
随后报 `RuntimeError: operation is not valid in the current state`、退出 1。
9 条对照（含 CSV 顶层、Blake3 仅导入和局部对象）两端均通过。
BZip2、ZIP 初跑缺私有原生依赖，补同版包依赖后只重试两条，结果如上。

新增[顶层最小源](native_retirement_trace_global.xl)、
[局部对照](native_retirement_trace_local.xl)和[共用 C 夹具](native_retirement_trace.c)。
样例没有扩展包、堆分配、文件、线程或显式销毁。C 桩只跟踪一个静态
对象，重复销毁会中止进程。以 Windows 为例，在仓库根目录执行：

```powershell
./release/win_x64/xl.exe run dev/extlib_blockers/native_retirement_trace_global.xl dev/extlib_blockers/native_retirement_trace.c
./release/win_x64/xl.exe build dev/extlib_blockers/native_retirement_trace_global.xl dev/extlib_blockers/native_retirement_trace.c -o ./build/retirement-global.exe
./build/retirement-global.exe
```

| 路径（两端一致） | 退出 | C 轨迹 |
| --- | ---: | --- |
| 局部 JIT、局部 AOT、顶层 JIT | 0 | `create → body → destroy` |
| 顶层 AOT | 1 | `create → body`，随后报告上述状态错误 |

实际 AOT 的 `--save-temps` 生成 C 保留了析构回调（`module.c:204`）、
全局清槽与 `xrtValueRelease`（第 512 行起）。独立入口在正文成功后经
`xl6StaticModuleDrainForV1` 退役（第 699 行起）。证据排除了“包内 C
析构本身先报错”及“未生成任何析构调用”，尚未证明首个错误来自
所有权计划、模块收尾或槽释放中的哪一步。

主线可从 [静态模块退役](../../src/runtime/xl6_static_module.c:310)
记录各阶段首因，再核对原生句柄和回调调用资格；保留原错误，不吞异常、
不挪顶层变量。修后先验无包样例两端都恰好调用一次析构，再用
[批量复验脚本](../extlibs/qualification/check_native_retirement.py)跑原正例，
最后跑各包完整门禁。仅退出边界恢复不自动解除各包的其他阻断。
本次未改主线或发布物。[证据与指纹](../release-materials/provenance/m2-native-retirement-20261205.md)。

## 2026-12-03 已部署编译器复验

复验原 `blake2/test/global_lifecycle.xl`、`progress/test/top_level.xl`
和 `watch/test/top_level.xl`，分别用原 Blake2、Progress 局部控制对照。
Windows 使用实际发布物；Linux 使用同一批包源码和已部署 ELF，在
WSL 原生目录中隔离运行。两端各 15 个阶段，结果一致：

| 用例 | JIT | 独立构建 | 独立程序 |
| --- | ---: | ---: | ---: |
| Blake2 顶层 | 0 | 0 | 1 |
| Blake2 局部 | 0 | 0 | 0 |
| Progress 顶层 | 0 | 0 | 1 |
| Progress 局部 | 0 | 0 | 0 |
| Watch 顶层 | 0 | 0 | 1 |

三个顶层例输出与 JIT 相同，随后都报
`RuntimeError: operation is not valid in the current state`。
日志含编译器和输入 SHA-256：
`F:/xlang-validation/native-retirement-recheck-20261203/windows.json`、
`F:/xlang-validation/native-retirement-recheck-20261203/linux.log`。
复验不扩大到其他包，不把已知失败改成包的预期成功；
这仍是主线退役检查，未修改包或运行时。

## 2026-11-02 Watch 多路径模型后复验

本轮未改监视器生产实现。64组/8192步独立模型、真实三文件轮转
双语例、原目录竞态/分配恢复/直接字符串接管与八实际原型均过，
Windows/Linux各13普通独立程序正常。默认门Win62项61符合要求、
Linux63项62符合要求；各含一项正确的私有访问拒绝。

唯一必过失败仍为原 `release/extlibs/watch/test/top_level.xl`：两平台
JIT0、build0，独立程序打印 `watch top-level: PASS` 后在自然退役时报
`RuntimeError: operation is not valid in the current state`，退出1。
没有把真实顶层对象挪入main、提前释放或把退出错误当成正常结果。

模型最初Linux零失败却被Windows精确分配次数守门误拒绝；门禁已改
为完整序列/步数、零失败与逐引擎记录实际计数，并重跑完整两平台门。
这个测试夹具问题与M2分开记录，不把修正计数比较解释为修复主线。
现行发布物、来源和所有退出结果见
`docs/reports/extlib-watch-model-20261102.json`。M2保持开放；主线修复
方向沿用后文，修后必须重跑原全局正例及完整包门。

## 2026-11-02 Dotenv export键修复后复验

本包普通export键解析缺陷已独立修复，Windows/Linux默认各58阶段
前57符合要求，13普通AOT及新旧双语例过；最后原top_level.xl仍
JIT0、build0，AOT打印dotenv top-level: PASS后状态RuntimeError/1。
没有挪入main、提前销毁或把顶层正例改成预期失败。

Windows父现场`build/test/dotenv_guard_2dedb22cb00c45309e10394cdad4a185.json`，
专项`build/test/native_globals_b070d00a32af49d0ae3347e197f1dc26`；
Linux冻结现场`/var/tmp/xlang-dotenv-grammar-c8DU17Aq`，原始专项退出码
0/0/1已复制到`build/test/dotenv_grammar_20261102/linux-evidence/global/`。
Win58输入/工具及Linux57来源三工具/boot保持；C ASan/UBSan/泄漏
和解析回滚测试通过不代表主线退役顺序正确。M2仍开放，修复责任
和建议沿用下文；不因本次只复验dotenv重计涉及包数。

报告`docs/reports/extlib-dotenv-grammar-20261102.json`保留两层状态：
独立语法缺陷已修，完整默认门禁仍1。

## 2026-11-02 Tabulate 当前发布物复验

本包输出预算/拥有型返回优化后，Windows45阶段与Linux原生完整门禁
均执行十份AOT：八份函数内/普通C正例通过，原`boundaries.xl`与
`allocations.xl`仍构建成功、打印本包PASS后报状态RuntimeError退出1。
Windows43输入工具及Linux50来源/四工具/boot标识前后保持一致。
新增函数内范例只验证自己的合同，不替代这两份原顶层正例，默认门
仍失败并保存现场；没有包侧提前析构、移入main或吞退役错误。

记录：`docs/reports/extlib-tabulate-render-20261102.json`，Windows
`build/test/tabulate_guard_10846ab52b3a4301b33955261ed537bc.report.json`，
Linux `/var/tmp/xlang-tabulate-render-JqTCRB1u`。M2保持开放，未改主线。

## 2026-11-01 主目录现行发布物复验

当前 Windows/Linux 的十二包专项各执行 45 阶段：lz4、bz2、lzma、
miniz、snappy、xxhash、zstd、gzip、dotenv、progress、roaring、trie。
十二条顶层正例均 JIT 退出 0、构建退出 0，独立程序打印本包 PASS 后
仍报状态 RuntimeError 并退出 1。progress、roaring、trie 的三条同操作
局部控制在两平台的九阶段均退出 0。不是算法失败，也不据此断言所有
包内部完全同根；专项门禁保持失败，不把这些正例改成预期失败。

报告 `docs/reports/extlib-native-globals-20261101.json` 保存实际产品、输入
指纹、原始退出码和诊断。Windows 使用补强后的 PowerShell 门禁，Linux
使用冻结到原生目录的原 shell 门禁；各自记录实际工具版本，不混用身份。
M2 原登记的 28 包不因本轮只复验其中 12 包而增减，其他包没有重新认证。
修复责任仍在主线，不在普通包提前释放、挪入 main 或吞掉退役错误。

另外修正 Windows 专项的报告首因：输入基线未收齐时，不能把尚未采集
的文件都认作运行期间新增。报告新增 `inputSnapshotComplete`，基线失败
保留原错误；完整基线仍检查变化。`tools/check_extlib_native_globals_failures.ps1`
在独立子进程注入首项失败、部分失败与完成后漂移，PowerShell 5/7 各三项
通过；不修改待测文件，不替换生产运行库，不把主线 M2 记作修复。

## 2026-10-30 BLAKE2 独立最小正例复验

新增release/extlibs/blake2/test/global_lifecycle.xl，仅顶层创建真实哈希器，
断言valid/初始计数并打印，无update/digest/文件/回调操作。两平台都JIT0、
build0、独立EXE打印blake2 global handle ok后状态RuntimeError/退出1。
同操作[局部控制](blake2_local_lifecycle_control.xl)两平台三阶段均0，输出相同；
此控制不替换原顶层正例。包侧此次Reader首错修复也不改变对象退役链路。

两默认包门禁现分别实测M2与M3，不因私有构造器负例先失败而隐藏顶层边界。
原始状态与EXE/生成C均保留。BLAKE2原已计入本问题，M2仍涉及27包，
不把复验当成新增包。主线建议仍是检查全局最终释放、module fini及代码/
类型/错误作用域的退役次序，不在包内提前释放、移入main或吞掉异常。

Windows现场build/test/blake2_guard/run_0bc51bbdfb8a426680162bcf465fb890，
Linux原生快照/var/tmp/xlang-blake2-audit-src-jdzgq6cJ，现场
tmp/xlang-blake2-Aij5thTa；局部控制和额外红绿/负例位于compare/extra。
冻结主线、XRT及八件发布物未动，同一默认包的普通局部AOT均通过。

## 2026-10-29 Progress / Roaring / Trie 第24至26个已实测包

分别在全局创建真实ProgressBar(10)、空RoaringBitmap、空Trie，仅检查
valid/初始计数并打印本包PASS，自然退出。每包另外提供构造/查询/输出
完全相同的局部对象对照，不依赖进度渲染、集合运算/数组投影、深键或
递归删除。固定Windows/Linux各18个阶段真实结果一致：

| 每包的阶段 | 顶层正例 | 局部对照 |
| --- | --- | --- |
| JIT | 退出0并打印PASS | 退出0、同输出 |
| 独立构建 | 退出0 | 退出0 |
| 独立程序 | 打印PASS后同一状态RuntimeError，退出1 | 退出0、同输出 |

共享专项扩展现有选择表，不复制编译器/运行时实现，新增三包须执行
局部控制。默认专项支持12包（此前九包加三包，不是全部26包）；旧
Dotenv选择另核对仍三阶段0/0/1，没有把旧缺陷视为已经修好。
从demo6可单独运行，或Linux按三个位置参数合并核对：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tools/check_extlib_native_globals.ps1 -Package progress
powershell -NoProfile -ExecutionPolicy Bypass -File tools/check_extlib_native_globals.ps1 -Package roaring
powershell -NoProfile -ExecutionPolicy Bypass -File tools/check_extlib_native_globals.ps1 -Package trie
```

```sh
bash tools/check_extlib_native_globals.sh progress roaring trie
```

三包的默认包门禁均已接入专项。最终Win完整三门禁原始结果在
`build/test/p3_global_final_dd4bc58896854619962cc9d0d0cb13e2/results.json`，
82项源/发布物/实际GCC/工具/范例输入变化0；先过各包原有C/边界/OOM/
私有访问/双语黄金输出及普通AOT，三门禁分别只因全局退役而退出1。
对应专项子现场：

- Progress：`build/test/native_globals_64712fbf36f746d0acc1b83a0dcee339`
- Roaring：`build/test/native_globals_5f8f8ea0eed94e30ae942a68e6779964`
- Trie：`build/test/native_globals_b5f632636b0e423492c431b30277ab72`

子报告分别6阶段、37/36/37项输入变化0。初始合并专项18阶段另保留
`build/test/native_globals_c37fb53f42d94f0caf379cce2fafbcc0`。

Linux完整门禁原生快照 `/var/tmp/xlang-p3-global-final-src-hkGX8b`，
78源件执行前后及原位置一致，实际GCC也核对不变。三包原有C
ASan/UBSan、模型/边界/OOM、语言与双语及普通独立程序先通过，各
最后专项均6阶段，仅顶层AOT失败；子现场分别为
`tmp/xlang-native-globals-Yjiu4P` / `feWcsi` / `gdYORm`，父results.tsv
真实记录三门禁均1。外层验证脚本0只表示三份预期的失败证据均收齐，
不表示任何包门禁通过。最初合并18阶段快照SWHdIz/7b50dL另保留。

另修Progress/Trie门禁直接比较Windows CRLF黄金文件的假失败，统一
行尾后仍逐字比较正文；三份测试运行库只启用实际依赖和内存诊断，
未替换XRT或改变生产代码。以上改动不修复M2。三包由G转M，当前
G30/R7/M59/X4，M2实测涉及26包；只证明同一可观察边界，不推断
26包内在全部同根。主线恢复顺序沿用下文全局/模块/代码/类型/错误
上下文的有序退役要求，先复验局部对照与合法全局，再跑默认门禁。

## 2026-10-29 Cuckoo 第23个已实测涉及包

新增三条合法用例，固定Windows/Linux发布物逐条实测，不按声明相似
直接归类：

| 用例 | JIT | 独立构建 | 独立运行 |
| --- | --- | --- | --- |
| `cuckoo/test/global_lifetime.xl`，顶层真实过滤器，main内读写并移除/清空 | 0，打印PASS | 0 | 打印PASS后状态RuntimeError，退出1 |
| `cuckoo/test/global_valid_only.xl`，顶层创建，仅valid断言，无桶操作/输出 | 0 | 0 | 同一状态错误，退出1 |
| `cuckoo/test/local_lifetime_control.xl`，与首例相同操作但局部对象 | 0，打印PASS | 0 | 0，打印相同PASS |

完整默认包门禁两平台各44阶段，41正向成功，一项私有方法访问拒绝
符合预期，两条全局合法正例AOT失败。八条普通独立程序、严格C的
同桶碰撞/失败回滚/高装载/内存故障、八条实际生成原型及双语黄金输出
先全部通过，Linux额外ASan/UBSan。两失败保留为正例，未改为预期
失败、搬入main、提前释放或清除状态错误；包算法/API/ABI未改。

Windows报告/完整生成C/EXE/原始状态：
`build/test/cuckoo_guard/run_59e781001d67439eb00ca5052683220a.json`
及同名目录，41输入指纹变动0。最初三路对照在
`build/test/cuckoo_global_probe_495d0fc9193d47b6823bfab0186b92b4`。
Linux原生快照 `/var/tmp/xlang-cuckoo-global-src-YTVSAH`，父结果1，
现场 `tmp/xlang-cuckoo-PR5t7y` 及旁边报告。38源件执行前后与原位置
相同，含GCC39指纹不变，缺CC127现场WrwpTL也保留。

复验不需要算法负载或外部服务：

```text
release/xl run release/extlibs/cuckoo/test/global_lifetime.xl
release/xl build release/extlibs/cuckoo/test/global_lifetime.xl -o build/test/cuckoo-global.exe
build/test/cuckoo-global.exe
```

Cuckoo由G转M，M2已实测涉及22增至23包，总计G33/R7/M56/X4。
此例只拥有内存桶，没有文件/网络/等待资源，有助于排除这些额外机制，
但不证明23包内部全部同根。主线修复应核对全局对象最终释放、模块
fini、代码/类型/错误作用域退役次序，保证析构可用且只调用一次；
不要放松全局失活保护。先恢复这三条最小对照，再验完整门禁、跨模块
全局和初始化失败路径。本任务未修改主线、XRT或冻结发布物。

## 2026-10-29 Watch 第22个已实测涉及包

`release/extlibs/watch/test/top_level.xl` 在顶层创建真实Watcher，main内
检查valid/count/空poll并打印PASS，随后自然退出；没有监听文件，不
涉及事件修改或资源等待。固定Windows/Linux发布物均JIT退出0、构建
退出0，独立程序打印PASS后报同一状态RuntimeError并退出1。

另外的最小全局控制只保留valid查询，同样失败；相同操作置于main的
局部控制退出0。两个平台均验证，不因其他native类相似而直接归类。
这些只证明相同可观察退役边界，不证明22包内部全部同根。

从demo6可用普通命令复验，不需要更换运行库：

```text
release/xl run release/extlibs/watch/test/top_level.xl
release/xl build release/extlibs/watch/test/top_level.xl -o build/test/watch-global.exe
build/test/watch-global.exe
```

Windows完整默认门禁49阶段，47正向成功、一项预期私有方法访问拒绝
符合要求，只有最后全局AOT退役失败；十条普通独立程序均过。报告和
全部现场保留在 `build/test/watch_guard/run_df5079c2a2a34c098d9cb6053e67a7ab`
及其旁边的JSON，44项实际依赖指纹变动0。

Linux原生快照 `/var/tmp/xlang-watch-digest-src-EXpcL7` 同样先过C
ASan/UBSan、目录竞态、15个元数据夹具、八个实际生成原型、旧新
JIT/十条普通独立程序与双语黄金输出，最后全局AOT退出1。父子现场
`tmp/xlang-watch-KOsmv2` 与源件41份前后核对均保留；缺编译器还按
真实127退出并保留诊断。最小控制在该快照controls/，Win控制和初始
现场在 `build/test/watch_digest_before_b4a0b973b594441482b7cc74c1e937ba`。

包内目录摘要抵消和关闭覆盖首因已独立修复、逐项验证，不是本问题的
修复。主线应核对全局对象释放、类型/模块/代码和错误上下文退役顺序，
确保最后一个全局引用释放前析构仍可调用，并保持析构仅一次及异常时
后续清理；不要全局放宽FINALIZING或把对象挪入main/提前销毁。
修复后先重跑这个最小正例和局部对照，再跑默认门禁；也要补跨模块
全局、工厂返回值、容器持有对象和初始化失败的退役顺序覆盖。

Watch从G转M，M2已实测涉及21增至22包；主线/XRT/冻结发布物未改。

## 2026-10-29 Dotenv 第21个已实测涉及包

`release/extlibs/dotenv/test/top_level.xl` 在全局创建真实Config，main
内检查valid及空配置计数，然后自然退出。固定发布版Windows/Linux
均为JIT退出0、构建退出0，独立EXE打印 `dotenv top-level: PASS`
后报同一RuntimeError状态错误、退出1；未主动销毁或移动顶层对象。

从demo6运行共享专项即可独立复验，无需重复整包C与算法测试：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tools/check_extlib_native_globals.ps1 -Package dotenv
```

```sh
bash tools/check_extlib_native_globals.sh dotenv
```

Windows最终完整门禁42项，40个正向阶段和一项预期私有访问拒绝符合
预期，仅最后生命周期子门禁失败；包括新增同对象借用输入/自别名
OOM、八组存活分配和非法释放/边界指标、13个真实生成原型，以及
旧配置/环境/故障边界、新旧C/XLang双语和九条独立AOT。
输入变动0，正式结果及产物为
`build/test/dotenv_guard_97a7c3343c524705951cd7678c14dcfd.json` 及同名
目录，子报告 `build/test/native_globals_302038e3361842eb89de2bfd94a6a90f`。

Linux完整门禁在原生快照
`/var/tmp/xlang-dotenv-ownership-src-7mIqXx` 先过C ASan/UBSan、同样
所有权检查、13原型、新旧JIT、九条独立AOT和黄金对照，最后顶层
AOT失败。父现场 `tmp/xlang-dotenv-3aFwaq`、子现场
`tmp/xlang-native-globals-QqpZ1y` 保留；内外输入前后复核一致。

这次没有确认需要改动的Dotenv本体BUG，只补测试、双语安全重载
范例及带超时/指纹/失败保留的门禁；没有修改主线或冻结XRT。
共享专项现可默认检查九包，当前只新增实测Dotenv。M2涉及20增至
21包、Dotenv由G转M，不从同症状推断21包内部已全部定位为同根。
主线仍需核对全局对象、module fini、代码/类型与错误作用域退役次序；
不能把局部对象通过代替此边界，也不能吞退出错误或放宽失活调用。

## 2026-10-29 Gzip 第20个已实测涉及包

补 `release/extlibs/gzip/test/top_level.xl`：全局保存一个真实压缩器，
main内断言有效并打印 `gzip top-level: PASS`，自然退出时析构。
固定发布版的Windows/Linux均为JIT退出0、构建退出0、独立EXE打印
PASS后报同一状态错误并退出1。没有更新主线/XRT或靠提前销毁绕开。
共享专项增加gzip选择及默认覆盖，恢复时从demo6执行：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tools/check_extlib_native_globals.ps1 -Package gzip
```

```sh
bash tools/check_extlib_native_globals.sh gzip
```

Windows完整默认门禁54项，51个正向阶段和两项预期访问拒绝符合预期，
只有最后生命周期子门禁未过；四种C头组合、25个生成C原型、139项
zlib互通、13个内存/70个文件分配故障点、旧C/XLang与双语JIT/AOT
均通过，输入变动0。正式报告及产物保留于
`build/test/gzip_header_8baac82b7e504d25aca76f03806074b8`；生命周期
子报告为 `build/test/native_globals_92745b063d7c46df9e0b4abfe53b0395`。

Linux完整门禁使用原生快照 `/var/tmp/xlang-gzip-header-src-PeO005`。
四头组合、C ASan/UBSan、139项互通、13个内存/48个文件故障点、
七份旧AOT及双语输出均先通过，最后在新顶层AOT退出时报错，整体
退出1。逐阶段生命周期现场在 `tmp/xlang-native-globals-53ulQH`，
父门禁与外层源件/快照复核一致；全部失败现场保留。

同轮的Gzip声明头模块污染/包含顺序问题已独立修正并验证先红后绿，
它不是这一退出期问题的修复。M2已实测涉及19增至20包，Gzip由G
转M；仍只证明同一可观察边界，不证明20包内部已全部同根。主线
修复方向仍为全局对象、模块、代码/类型及错误作用域的有序退役。
文件双故障没有在本轮实测，不从其他压缩包静态相似路径把它计为
Gzip已确认RFS，也不把旧单点OOM通过当成双故障已验收。

## 2026-10-29 七包顶层生命周期专项

继续逐包实测，而不是根据相似析构声明推断：LZ4、BZ2、LZMA、miniz、
Snappy、xxHash、Zstd 各新增 `test/top_level.xl`。六个压缩包在全局
创建一个真实压缩器，xxHash 创建真实 XXH64 哈希器；main 内断言对象
有效并打印本包 PASS，退出时自然退役，不主动销毁、不搬入函数。

| 范围 | JIT | 构建独立 EXE | 独立 EXE 运行 |
| --- | --- | --- | --- |
| Windows 七包 | 全部退出0并打印各自PASS | 全部退出0 | 全部打印PASS后报同一状态错误、退出1 |
| Linux x64 七包 | 全部退出0并打印各自PASS | 全部退出0 | 全部打印PASS后报同一状态错误、退出1 |

原始错误均为
`uncaught xlang error: RuntimeError: operation is not valid in the current state`。
每平台21个实际阶段是7次JIT、7次构建、7次EXE运行；没有把七个退出1
改成“预期成功”。两平台使用本矩阵固定的 d64672903 发布物与 XRT，
未升级主线、运行库或算法，也未为了该补测重跑整组格式/算法认证。

从 demo6 运行完整专项，或指定一个包：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tools/check_extlib_native_globals.ps1
powershell -NoProfile -ExecutionPolicy Bypass -File tools/check_extlib_native_globals.ps1 -Package lz4
```

```sh
bash tools/check_extlib_native_globals.sh
bash tools/check_extlib_native_globals.sh lz4
```

Windows 正式结果为
`build/test/native_globals_6163e0c3ee4940398f48138d04d0d5cf/results.json`：
14个阶段通过、7个AOT运行失败、输入变动0，全部EXE保留。
Linux 在原生文件系统快照
`/var/tmp/xlang-native-globals-src-kQetJP` 运行，详细逐阶段命令、
stdout/stderr、真实退出码、输入前后指纹保留于
`tmp/xlang-native-globals-xPQdP7`；外层源件/快照复核一致，整体退出1。
随后只更新文档与测试工具的UTF-8控制台输出配置，未改变语言用例、
包实现或发布物。最终工具的Windows单包复验仍为xxHash JIT0/构建0/
AOT1，现场 `build/test/native_globals_21bd7dd0bda8411fb030543dde077a6a`。

为验证默认接线，另外只选代表性包完整执行，不七包重复全量回归：
Windows xxHash 默认门禁53项，50个正向阶段和两项预期访问拒绝符合
预期，25个生成原型、旧JIT/AOT与双语对照均过；只有最后生命周期
子门禁失败。报告
`build/test/xxhash_guard/results_050f6dc1a63346df8272a872053fe2ed.json`
及其同名run目录均保留。Linux Snappy默认完整门禁在原生快照
`/var/tmp/xlang-snappy-lifecycle-src-DQVhNv` 中先过严格C ASan/UBSan、
分配故障、语言JIT、七份旧AOT和双语输出，最后同样在新顶层AOT
失败，整体退出1；内外输入无变动，父/子门禁现场均保留。

各包默认完整门禁已经接入同一专项；Windows快速 `-SkipAot` 只做JIT，
报告明确AOT跳过，不能当作发布验收。LZ4/BZ2仍保留此前更早报红的
独立RFS关闭态回滚用例，不能因为默认门禁先停在RFS而漏记本次M2；
单独跑本专项可以不重跑算法/C/OOM完整门禁地复验该生命周期边界。
失败不删除生命周期EXE/诊断；不把正常析构改成显式提前释放来换绿。

当前M2已实测涉及包数12增至19。五包G转M、LZ4/BZ2由R转M，但
RFS涉及包数仍为4，风险没有因状态优先级变化而消失。只是证明同一
可观察退出边界，不声称19包内部已全部定位为同根。主线建议继续
核对全局对象、module fini、xlUnit、代码/类型描述与错误作用域的
退役顺序；不能无条件允许失活模块调用或直接吞掉清理期错误。

## 2026-10-29 Brotli 扩大已验证覆盖

固定 d64672903 发布版上新增
`release/extlibs/brotli/test/top_level.xl`：顶层保存压缩器和解压器，
main内完成真实往返并校验数据。Windows/Linux JIT均退出0；独立
EXE均打印 `brotli top-level: PASS` 后，在模块退出期报
`RuntimeError: operation is not valid in the current state`，退出1。
更小的 `dev/extlib_blockers/brotli_global_native_aot_fini.xl` 仅在顶层
创建一个压缩器并打印 `brotli global ready`，不更新或完成流；两平台
同样为JIT退出0、独立EXE打印后退出1，排除了必须处理数据才能触发。

Windows默认完整门禁80项中，77正例和两项预期访问拒绝符合预期，
仅最后top-level-aot失败。四种C头组合、26个实际生成C原型、116个
内存故障点、94个文件故障点、旧C/XL双语JIT/AOT及新顶层JIT都过；
输入无变化。完整命令、输出、EXE和报告保留于
`build/test/brotli_header_3dc59ff59b7941c395681901dde995ea`；两份最小
Windows EXE现场为 `build/test/brotli_top_abe9ccb4f434426fb2e515dc4a053e01`。

Linux默认门禁在原生文件系统快照
`/var/tmp/xlang-brotli-header-src-qaTe8g` 同样仅在最后顶层AOT失败，
退出1并保留现场。此前C ASan/UBSan、四种头组合、116个内存故障点、
76个文件故障点、六份旧语言EXE、C文件EXE和双语输出均过；独立
单对象探针亦复现，内外输入指纹复核一致。没有靠挂载盘重试或
提高超时换绿，也没有修改主线、XRT、算法或原生析构函数。

这些结果把已实测的M2涉及包由11增加为12，Brotli从G转M；只是
同一退出边界的可观察证据，不声称12包的内部因果已全部证明。
建议主线先核对生成入口中全局槽释放、module fini、xlUnit和代码/
类型描述退役的次序，以及清理期原生析构的调用/错误作用域权限；
不能吞掉异常、无条件放宽失活模块调用，或把全局对象搬进main。

恢复时保留单对象最小源和真实双对象用例，分别跑JIT与独立EXE，
再跑两平台Brotli默认完整门禁。C声明头的模块污染/包含顺序问题已
独立修复，不能把该包内修复当作退出期主线问题已经解决。

2026-10-26 `consistent_hash` 的 Windows 默认门禁通过严格 C、线程、
语言 JIT、核心及公开 C/XLang 范例 AOT，随后顶层环对象边界 EXE
打印 `consistent_hash boundaries: PASS`，在退出期报
`RuntimeError: operation is not valid in the current state`，退出 1。
Linux 包级 `test/check.sh` 现也构建核心、C/XLang 范例及顶层边界
独立 EXE：C ASan/UBSan、语言 JIT 与前三条 AOT 均通过，最后一条
同样打印 PASS 后报该错误，默认门禁退出 1。对应的 `boundaries.xl`
在两平台 JIT 均退出 0。此症状与其他包同形，但仍须由主线定位真正
根因；本任务不在包侧更改析构顺序或搬移顶层对象。

2026-10-26 `daemon` 追加独立最小路径：包内
`release/extlibs/daemon/test/top_level.xl` 在顶层持有
`daemon.create("top-level")`，Windows/Linux JIT 均打印
`daemon top-level: PASS` 后退出 0；两平台独立 EXE 均打印同一行，
随后报 `RuntimeError: operation is not valid in the current state` 并
退出 1。默认包门禁先通过严格 C、FFI/中央边界及 C/XLang 双语
AOT，再在该退出边界报红。该类只在包内命名，由公开工厂返回；
不能因包外不能命名类型就忽略顶层对象持有。主线应检查模块退役期
原生析构和错误作用域；修复后重跑两平台默认门禁，不移动顶层用例。

2026-10-26 `skiplist` 加入同症状回归：Windows 当前发布版
`release/extlibs/skiplist/test/check.ps1` 先通过 C/ABI、JIT、双语输出、
核心及 C/XLang 公开范例 AOT，再在顶层分配故障用例 AOT 退出时报
`RuntimeError: operation is not valid in the current state`，门禁返回 1。
Linux `test/check.sh` 的 C ASan/UBSan、语言 JIT、核心/中央用例及
双语公开范例 AOT 也先通过，随后在同一顶层用例退出时报同错。
`dev/extlib_blockers/skiplist_aot_top_level.xl` 只导入包、在顶层
创建一个 `SkipList` 并打印 `created`；Windows `xl run` 退出 0，
独立 EXE 打印该行后退出 1。该包的 `extern destroy` 与其他受影响
包相似，但仅凭症状不能断言完全同根；主线应核查模块退役顺序、
原生析构和错误作用域，修复后重跑双平台默认门禁。不得把顶层对象
搬入 `main` 以换取绿色结果。

2026-10-26 当前发布物复验 `tabulate`：Windows 默认包门禁的严格 C、
线程、XLang JIT、私有入口负例及无输出核心 AOT 通过，新增的
`release/extlibs/tabulate/test/boundaries.xl` 独立 EXE 在退出阶段报
`RuntimeError: operation is not valid in the current state`，门禁退出 1。
Linux 默认 `test/check.sh` 也在 C ASan/UBSan、线程与 XLang JIT 通过后，
于同一边界 EXE 打印 PASS 后退出 1。最小源
`dev/extlib_blockers/tabulate_aot_top_level.xl` 在 Windows/Linux
均先打印 `created`，JIT 退出 0，独立 EXE 则在模块清理时报同错并退出 1。
同一表对象操作放在 `main` 局部时，Windows 独立 EXE 可正常退出；
症状指向顶层 native-backed class 退役顺序，但未证明与其他包同根。
主线应检查模块退役时原生析构及错误作用域，修复后重跑两平台默认
包门禁；不能把顶层边界用例挪进函数以换取绿色结果。

2026-10-26 `hyperloglog` 新门禁复验：Windows 当前发布版的严格 C、
线程、XLang JIT、私有入口负例、双语黄金输出，以及中央/公开范例
AOT 已通过；新增 `release/extlibs/hyperloglog/test/boundaries.xl` AOT
构建成功，运行打印 `hyperloglog boundaries: PASS`，随后在退出期报
`RuntimeError: operation is not valid in the current state`，退出 1。
从 `demo6` 运行 `release/xl.exe run release/extlibs/hyperloglog/test/boundaries.xl`
正常退出；`release/xl.exe build` 同文件为独立 EXE 后则复现。
Linux 发布版独立构建、运行同一文件也在打印 PASS 后报同错并退出 1；
更新后的默认 `hyperloglog/test/check.sh` 完整门禁亦在此阶段退出 1，
此前的 C ASan/UBSan、线程和 XLang JIT 阶段均通过。
现行 Windows 发布版的本文件最小用例再次验证 JIT 退出 0、独立 EXE
退出 1。症状与已有多包顶层对象案例一致，但未证明原生根因完全相同。
主线修复后须重跑双平台 `hyperloglog/test/check.*` 默认门禁；不可把
顶层对象挪到函数局部以掩盖退出清理边界。本普通扩展包任务不改主线。

2026-10-25 发布版复验：`release/xlc.dll` SHA-256 为
`70A40D58A996B558B91A030799B82EC0C3EB7A88D258717A34FF1A6010B69BBA`。
从 `demo6` 运行 `powershell -NoProfile -ExecutionPolicy Bypass -File
release/extlibs/lru/test/check.ps1`，严格 C、线程、XLang JIT、双语
范例及边界 AOT 构建均通过；边界 EXE 打印
`lru boundaries: PASS` 后在退出阶段抛
`RuntimeError: operation is not valid in the current state`，退出 1。
包级门禁仍未签收，不应通过搬移顶层对象掩盖问题。

2026-10-25 当前 Windows 发布版复验：
`release/xl.exe run dev/extlib_blockers/global_native_class_aot_fini.xl`
打印 `ready` 并退出 0；同一文件以 `release/xl.exe build` 生成独立 EXE，
运行时先打印 `ready`，随后报
`RuntimeError: operation is not valid in the current state`，退出 1。
此阻断尚未解除，不能以包内局部对象范例通过替代顶层对象生命周期验收。

2026-10-24 使用当前源码构建的 `public_source.exe` 验证，不使用旧发布版。

从 `demo6` 目录设置 `$env:XLANG_PACKAGE_PATH = (Resolve-Path release/extlibs).Path`，
分别对以下三个文件执行 `run` 和 `exe`，然后运行生成的 EXE：

| 文件 | 内存运行 | 独立 EXE |
| --- | --- | --- |
| `global_native_class_aot_fini.xl`：顶层保存 `blake3.hasher()` | 打印 `ready`，退出 0 | 打印 `ready`，随后抛 `RuntimeError: operation is not valid in the current state`，退出 1 |
| `native_class_import_aot_fini_control.xl`：仅导入 | 退出 0 | 退出 0 |
| `native_class_local_aot_fini_control.xl`：函数局部 hasher | 退出 0 | 退出 0 |

公开 `blake3_basic.xl` 与 `blake3.xl` 同样在独立 EXE 打印完正确结果后失败，
而源码驱动的内存运行通过。BLAKE2 公开范例也出现相同的退出错误，
但尚未证明其最小根因相同。

生成的 `module.c` 在 `xlir_module_fini_body` 中释放顶层的 `xvalue*`
对象槽；报错发生在用户代码执行完毕后的模块退役阶段。需要主线检查
顶层 native-backed class 的所有权、析构调用与模块退役顺序，特别是
清理时是否仍允许调用所属代码及原生析构。修复后应分别复验三份最小
文件，以及 BLAKE2/BLAKE3 公开范例的 JIT、独立 EXE；不能仅把范例
移进 `main` 来掩盖全局对象缺陷。本普通扩展包任务不修改主线。

2026-10-24 当前发布版复验：`release/xl.exe` SHA-256 为
`CCF98FF05BAAA71C1827EAA0C8B7A011A9A17EAB1AECD593CD89848D227C5A2B`。
`xl run dev/extlib_blockers/global_native_class_aot_fini.xl` 打印 `ready`
并退出 0；同文件 `xl build` 的独立 EXE 打印 `ready` 后仍抛上述状态
错误并退出 1。SQLite 包本轮修正了普通 class 的析构期字段写入，
但 Blake3 使用原生 `extern destroy`，不能把两者视为已证实的同一根因。
应在主线排查模块退役时的 native-backed class 析构及错误作用域。

同日 `consistent_hash` 的包级默认 Windows 门禁提供第二个受影响路径：
`release/extlibs/consistent_hash/test/boundaries.xl` 在顶层创建两个
`ConsistentHash` 对象。JIT 检查通过并退出 0，独立 EXE 也先打印
`consistent_hash boundaries: PASS`，随后模块退役时报相同的运行时状态
错误并退出 1；而对象放在函数局部的公开范例 EXE 正常退出 0。
核心/公开范例 AOT 均已越过旧的 `xl6ValueDataSnapshotV1` 缺符号点。
这强化了顶层对象退役边界的风险，但尚不能仅凭相同症状断定与 BLAKE3
完全同根。修复后保留此顶层用例，重跑完整包门禁，不把测试移到局部。

同日 `lru` 默认 `test/check.ps1` 的 C、JIT、双语范例与边界 AOT 构建
通过。`release/extlibs/lru/test/boundaries.xl` 在顶层持有多个原生句柄；
独立 EXE 打印 `lru boundaries: PASS` 后退出阶段仍报
`RuntimeError: operation is not valid in the current state`，退出码 1。
这又增加一个同症状路径，尚未通过底层跟踪证明与 BLAKE3 同根；
主线修复后应复跑 LRU 默认包门禁，并保留顶层对象测试。

同日从当前源码重建 Windows 发布版后，`floatEnv` 默认包门禁的
严格 C、语言 JIT 边界/分配、四项包外访问负例及双语范例通过，
但独立 EXE 运行 `test/cases/stdlib_crt_float_env.xl` 时，顶层
`floatEnv.Snapshot` 的操作完成后于退出期报相同状态错误并退出 1。
同文件 JIT 正常退出。此用例还涵盖跨线程恢复拒绝，不能把快照
移到局部来掩盖退出期故障；修复主线后重跑默认包门禁。此处只确认
可观察症状，尚未证明与哈希器、缓存类的内部根因完全相同。

2026-10-26 `rtree` 最小复现见 `rtree_global_native_aot_fini.xl`：
顶层仅创建一个 `rtree.RTree` 并打印 `rtree ready`。当前 Windows 和
Linux 发布版 `xl run` 均打印后正常退出；同文件 `xl build` 的独立
EXE 均先打印相同内容，再抛
`RuntimeError: operation is not valid in the current state` 并退出 1。
Windows 默认 `rtree/test/check.ps1` 已越过严格 C、查询 oracle、
边界 AOT，在 `allocations.xl` 独立 EXE 的退役阶段失败；Linux 默认
`test/check.sh` 通过 native/narrow 两档 C oracle 与分裂回归后亦
在新增语言 AOT 阶段失败。旧的文本快照缺符号不再是本轮阻断。
这些只是同症状证据，不能在未跟踪析构调用前断言与其他包同根。
主线应检查顶层 native-backed class 对象的所有权、模块退役顺序与
错误作用域，并以这个最小文件和两平台默认包门禁作回归；不要把
测试对象挪入函数局部来掩盖问题。本扩展包任务不修改主线。

## 2026-10-30 LRU 空缓存范围对照

新增 [global](lru_global_native_scope.xl) 与 [local](lru_local_native_scope.xl)
两份最小源：同样只 create(1)、检查 valid/count 并打印 lru scope ready，
不调用 put/get/contains/remove 的字符串校验，不写入条目或触发淘汰。
Windows/Linux固定发布物下，两份JIT与build均0；仅global独立程序打印
后报 operation is not valid in the current state、退出1，local为0。
这把LRU症状缩小到无需文本读写的顶层对象退役，但还不是与26包完全
相同内部根因的证明；不在包侧新增强制释放或挪动顶层变量绕过。

本轮仅优化输入校验的正文副本，原生C实现/头/ABI不变。更新后的两平台
默认门禁均50阶段：前49满足预期，含原C模型/线程/故障、新C32/XL60
预算、十一真实原型与C头、双语黄金输出及十条可运行独立程序；最后
未改的 boundaries.xl 顶层正例仍真实失败。原 allocations.xl 的JIT/AOT
正常，不能把所有用例一概描述为退出失败。Linux原门禁曾只到JIT，现已
补强AOT并保留这项失败；没有把它当成预期非零或删除正例。

Windows完整报告为
build/test/lru_guard/run_db12dfab2f2d453ca4bbff65b8df8bdd.json，
44输入变化0。Linux原生快照/var/tmp/xlang-lru-final-src-DzurYs，
默认现场tmp/xlang-lru-rERuyF，42门禁输入、2445复制源与原件变化0，
C含ASan/UBSan/泄漏；两平台编译警告均0。Scope对照保存在Windows
build/test/lru_text_before_ce9052ff9792499ca842e4fbc269360c/windows-scope.json
和Linux快照scope/results.tsv。八项固定发布物/单头库未换。

真实门禁的失效探针另验证：Windows静默编译器内部37/脚本外层1，
Linux缺编译器原始127，均保留命令、状态与失败现场。Linux的timeout
诊断不一定带文件名，探针应核对保存的command，而不是假定本地化
stderr文本包含路径。它们不是库BUG，也不是默认门禁签收通过。

## 2026-10-30 R-tree 完整门禁复核

原allocations.xl未改，依然顶层持有tree/many；两平台JIT正常，独立程序
构建成功，运行到退出期报operation is not valid in the current state并
退出1。默认门禁把这项原正例留在最后且要求0，不转成预期失败。前面的
旧查询oracle/极值分裂、新多层回滚、八个生成原型、双语golden及七条
普通独立程序均通过；不把这些局部结果外推为顶层退役已修。

Windows完整42阶段（前41符合预期）的报告为
build/test/rtree_guard/run_d897ee9e86ef45b9bc09554464b56c20.json，
42输入不变、0警告。Linux原生快照/var/tmp/xlang-rtree-final-src-dkHOgx，
48阶段前47符合预期，最后original-global-run为1；40门禁输入、76复制
源与原件前后不变，native/narrow两档C含sanitizer，0警告。现场为
tmp/xlang-rtree-vhJCWB。两个非零记录中另一个是私有访问的正常拒绝。

本轮没有修改算法/ABI或主线，主要补全多层回滚和失败留档；历史最小源
rtree_global_native_aot_fini.xl继续保留为主线修复入口。Windows静默
编译器内部37/外层1、Linux缺工具原始127的实测均保存现场，不当作门禁
通过。证据索引build/test/rtree_audit_676f28c4c6a34d36b8b0c4e9fb0f5f29。

## 2026-10-30 SkipList 完整门禁复核

原allocations.xl未改，两平台JIT正常、独立程序构建成功；最后运行仍报
operation is not valid in the current state并退出1。九条普通独立程序
先通过，含旧核心/双语、新三结果跨函数快照、二进制双语与C故障夹具。
本轮不修改算法/绑定/ABI，C范例OOM漏报修复与这项全局退役问题独立。

Windows默认49阶段前48符合预期，报告
build/test/skiplist_guard/run_dbb2db91d97647d3b5dc60672d937e83.json，
44输入不变、0警告。Linux原生快照/var/tmp/xlang-skiplist-final-src-f2EIuw，
48阶段前47符合预期，现场tmp/xlang-skiplist-wXl8aM；42门禁输入、78复制
源与原件前后不变，C含sanitizer、0警告。私有访问的1为正常拒绝，最后
original-global-run的1仍是真实失败，默认要求0，不据局部绿灯签收。
历史最小源skiplist_aot_top_level.xl继续保留，修复责任仍在主线退役顺序。

Windows真实静默编译器内部37/外层1、Linux缺工具原始127均保留现场。
本轮证据索引build/test/skiplist_audit_99ba8c387776482f907d29a31e07ccc9。

## 2026-10-30 ConsistentHash 三顶层正例复核

原boundaries/allocations/layout均未改。默认门禁现在独立构建并运行
三份原顶层正例，每项仍要求退出0，汇总失败只是为不漏掉后续用例。
两平台三项均构建成功、先打印各自PASS，再于退出期报state错误1；
JIT与九条普通独立程序都通过。并未把顶层对象挪进main、手动释放或
把1当作预期。新去返回副本仅改变包内声明/返回写法，C算法/ABI未改，
该优化不证明模块退役问题已修，也不据症状断言所有26包完全同根。

Windows默认54阶段51符合预期（含私有访问拒绝），报告为
build/test/consistent_hash_guard/run_65de3842baa242979a3c1e765002a2c8.json，
45输入不变、0警告。Linux原生快照/var/tmp/xlang-chash-final-src-kkIdb5，
53阶段50符合预期，43门禁输入、79复制源与原件前后不变，C含sanitizer、
0警告，现场tmp/xlang-consistent-hash-WNKegJ。三个全局原始1在phases及
global-failures.tsv逐项保留，外层为失败1；不是只见PASS输出便算成功。
修复主线后须保持这三份正例，并复跑完整门禁和固定映射，不改变布局。

证据索引build/test/chash_audit_415b441b24b640f6b96c268ec72fa532。

## 2026-10-30 HyperLogLog 三顶层正例复核

原boundaries/named_type/allocations均未改；默认门禁分别构建运行三份
顶层正例，并聚合真实失败，每项仍要求0。两平台均先打印各自PASS，
再在退出期报operation is not valid in the current state、退出1；
同文件JIT和七条普通独立程序均过。不能根据输出PASS或局部对象正常，
签收顶层对象退役；聚合不是把三个1改成预期通过。

两平台各49阶段46符合预期（含两私有访问拒绝）。Windows报告
build/test/hyperloglog_guard/run_a96a88e2e0df4bc2a0c8de7c2c13c9db.json，
45输入不变、0警告。Linux原生快照/var/tmp/xlang-hll-final-src-4YF7Dk，
现场tmp/xlang-hll-zIl55I，43门禁输入、79复制源与原件前后不变，C含
ASan/UBSan/float-cast-overflow/泄漏、0警告，三份原始1各自保留在
phases/global-failures.tsv中。本轮仅补测试/双语范例/门禁，没有改算法、
绑定、ABI或主线。既有最小复现继续保留，修复主线后复跑全部原正例。

证据索引build/test/hll_audit_f7af61fe6e5f457698d26178479b3747。

## 2026-10-30 CSV 顶层对象与原文文档

新增 `release/extlibs/csv/test/global_lifecycle.xl` 保持真实顶层 Writer/Reader，
正常逐行读写并关闭 Reader。Windows/Linux 均 JIT 返回 0、独立 EXE 先打印
`csv globals: PASS`，退出时报 state 错误并返回 1；相同操作进入局部 main
后返回 0。没有手动清空全局、替换为 C 对象或把 1 当成预期。

Windows 综合门禁还保留 README 两段和官网源两段原文：四份 AOT 均完整输出
后返回 1，四份相同正文的局部 main 对照均返回 0。原文没有为通过测试改写。
本轮 CSV 是 M2 第 27 实测包，不据相同症状断言所有包内部完全同根。

Windows 默认 88 阶段、Linux 77 阶段仍分别有 M5、M3 等独立失败；CSV
关闭态回滚 RFS 也另列，不与本问题合并。报告与现场为
`build/test/csv_audit_1793320836319/windows-final/results.json`、
`/var/tmp/xlang-csv-final-src-uLgSv6/tmp/xlang-csv-qIwZjg`。
修复主线退役顺序后须重跑原顶层文件及四份原文，不能仅用局部 main 签收。

## 2026-10-30 ZIP 顶层对象

ZIP 是第 28 个逐包实测的 M2 包，不因声明相似自动归类。原官网快速开始
代码未修改：Windows JIT 输出“你好”并返回 0；AOT 构建返回 0，程序
打印同样内容后报 `operation is not valid in the current state`、退出 1。
原文保存在 `build/test/zip_commit_audit_1793364258/website.xl`，原始进程
记录在同目录 `website.windows.json`。

新增包内 `test/global_lifecycle.xl` 保留顶层 writer、Buffer、reader 的
真实创建、提交、读取和关闭，不提前清空全局或搬入 main。Windows 同样
JIT 0，独立程序先打印 `zip globals: PASS` 后退出 1。九条局部对象的
正常 AOT 路径另行通过，不能替代这个顶层正例。默认门禁汇总 M2 和
M3/M12，仍将顶层程序的正确退出要求设为 0。

Linux 最终原生快照 `/var/tmp/xlang-zip-commit-audit-vTSMUrPs` 同样复现
包内正例与官网原文：JIT 0，AOT 完整打印后 state 错误、退出 1。
Windows 最终默认门禁报告为
`build/test/zip_guard_77b92a54f8194de68a03e070756de133.report.json`；
Linux 对应 `tmp/xlang-zip-LWdcv7`，两平台没有修改原文以避开顶层退役。

## 2026-12-03 Windows 原样复验

使用 `release/win_x64/xl.exe`（SHA-256 `ff7e5c7d531a7a157e262b341cea39fbed472d57722f1f4f610cccb45345ba1d`）分别 `run` 和 `build` 下列原源，
再执行生成的 EXE：

- `release/win_x64/extlibs/dotenv/test/top_level.xl`：JIT 0、build 0，EXE 打印 `dotenv top-level: PASS` 后退出 1。
- `dev/extlib_blockers/global_native_class_aot_fini.xl`：JIT 0、build 0，EXE 打印 `ready` 后退出 1。

两个独立程序均报 `operation is not valid in the current state`。继续由主线检查
全局对象正常退出时的析构、模块与错误作用域退役顺序；不将对象迁入函数或在包中提前清空。
此处只补 Windows 现行发布物证据，不改变 M2 涉及包数或此前 Linux 结论。
