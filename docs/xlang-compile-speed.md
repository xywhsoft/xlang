# xlang 编译提速

## XGE 与 XUI 第二阶段

2026 年 12 月 15 日在 Windows x64 上用同一套 XGE、XUI、XRT 和命令行工具交替测试四轮。基线是本轮开始时的本机发行目录，已包含第一阶段优化。每次 `xl build` 使用新进程和独立的输出目录。系统同时有其他编译任务，表内同时列出实际等待时间和进程 CPU 时间的中位数。请在同一行内比较，两个阶段使用的 SDK 和系统负载有差异。

| 示例 | 原版等待 | 新版等待 | 等待减少 | CPU 时间减少 |
| --- | ---: | ---: | ---: | ---: |
| XUI 复选框 | 12.607 秒 | 7.795 秒 | 38.2% | 39.3% |
| XGE 2048 | 3.642 秒 | 2.103 秒 | 42.3% | 40.5% |
| XGE 功能查询 | 1.873 秒 | 1.542 秒 | 17.7% | 14.3% |

开发者继续使用原有导入和构建命令。独立程序仍按需链接 `libxge3_static.a` 和 `libgcc-mingw-code.a`。这一轮减少了编译器内部的三类重复工作。

1. 生成中间表示时，大型模块按语义类型 ID、名称和别名索引声明。只保留首次匹配，已有 ID 的类型不会回退到同名声明。索引在当前语法树导入结束时释放。
2. 一次独立构建中的运行库符号选择、原生模块选择和 C 输出共享同一份已校验的分析结果。入口所有权仍在依赖确定后校验。再次调用编译接口时重新分析，避免复用已经变更的中间表示。
3. Windows PE 链接器按节类型稳定排序，合并节时直接追加到链表末尾。两个步骤均随输入节数线性增长。

将两版编译器轮流放在同一路径下后，三个示例的生成 C 代码和 EXE 均逐字节一致。XUI 复选框在两版的独立程序及 `xl run` 下渲染的 800 × 600 像素数据完全相同。发布目录另验收了代码编辑示例的选区替换、缩进、撤销和注释。

`xl run` 不经过 PE 文件输出。XGE 功能查询的四轮直接运行时间减少 4.0%，另一次八轮测试的 CPU 时间减少 7.4%。短程序的等待时间受并发负载影响较大，暂不据此推断稳定收益。详见[第二阶段数据及验收边界](../dev/release-materials/provenance/xlang-graphics-compile-20261215.json)。

## 第一阶段

本阶段针对 Windows x64 的 `xl build` 和 `xl run`。现有项目无需更改导入语句或增加编译参数。交付包带有目标文件，用户机器无需安装 GCC。详细数据见[阶段验收记录](../dev/release-materials/provenance/xlang-compile-speed-20261214.json)。

## 本机测量

以下是 2026 年 12 月 14 日在 Windows x64 上用同一套 SDK 交替执行四轮 `xl build` 的中位耗时。每次都启动新进程并写入新目录。百分比按未舍入的时间计算。

| 输入 | 优化前 | 优化后 | 耗时减少 |
| --- | ---: | ---: | ---: |
| XUI 复选框 | 35.129 秒 | 11.131 秒 | 68.3% |
| XGE 2048 | 4.114 秒 | 2.593 秒 | 37.0% |
| XGE 功能查询 | 2.292 秒 | 0.991 秒 | 56.8% |
| XHTTP 来源解析 | 2.520 秒 | 0.978 秒 | 61.2% |
| XACME 基础示例 | 0.998 秒 | 0.806 秒 | 19.2% |
| JSON 文件处理 | 0.318 秒 | 0.182 秒 | 42.6% |
| 控制台输出 | 0.179 秒 | 0.072 秒 | 60.0% |

`xl run` 另计 JIT 编译和程序执行的总时间。XHTTP 来源解析从 1.920 秒降至 0.467 秒，XGE 功能查询从 0.991 秒降至 0.565 秒。短程序更易受系统调度影响，控制台示例的直接运行耗时仅减少 3.6%。

## 哪些工作会被省去

| 路径 | 改动 | 边界 |
| --- | --- | --- |
| 标准库 | 作用域改写后遍历一次语法树，按类型名和成员名分别记录依赖 | 泛型实例、构造调用和成员访问保持各自的选择规则 |
| 导入 | 用 XRT 映射表查询声明、别名和重复导入。没有编译包声明的程序跳过逐调用查找 | 保留重载计数、别名的插入次序和模块初始化顺序 |
| IR 校验 | 按来源节点组织退出计划，复用首次定义和初始化器的索引，按所属声明检查外部调用参数 | 无序表和重复初始化器仍走原来的查找路径 |
| Windows 链接 | 给频繁查询 COMDAT 的 COFF 对象建立临时节名索引，按原顺序选择第一个匹配项 | 单个对象处理完即释放，节回收前清空 |
| XGE 与 XUI | 加快大型导入、IR 校验和现有 `libxge3_static.a` 的链接 | 按需编译的宿主胶水和动态 XGE 提供程序仍保留 |
| XHTTP | 打包时用 GCC 编译 19 个适配文件，静态和动态入口分别归档 | Windows 静态程序保留 `windows_static_stdio.c`，由最终编译器选择对应的 C 运行库 |
| 常用 XRT 组合 | 在 Windows 编译器内嵌控制台和 JSON 文件处理两种裁剪后的 TinyCC 对象 | 仅适用于匹配的普通静态独立程序。JIT 和其他模块组合沿用现有生成方式 |

XRT 根据完整实现单元的 SHA-256 匹配对象，包括其中的宏、顺序和模块组合。生成对象时使用配套头文件。打包和继承对象时复核配方。调试、分节、节回收、额外包含目录或不透明的原生依赖都会绕过这条捷径。未命中时仍按项目需要编译，已命中但对象加载失败时终止本次链接，避免使用不完整的链接状态。

## 定位依据

初始 XUI 采样中，导入和标准库依赖分析占据了大量时间。仅标准库阶段就从约 2.09 秒持续到 6.54 秒。另一次 XGE 小程序的计数显示，链接器为寻找重复的 COFF 节，累计比较了约 1.55 亿次节名。因此这两个路径都减少了重复搜索。采样版含额外计数开销，下面的复测使用普通构建。

## 维护预编译包

Windows 按仓库流程运行 `build_dll.bat` 即可生成编译器内的对象。新增 XRT 组合前，先用 `xl build 输入文件.xl --save-temps` 确认真实的 `xl6_xrt_impl.c`。命中预编译时，同目录的 `xl6_xrt_object.txt` 会列出对象路径。配方保存在 `tools/xrt-profiles/`。应先评估该组合的使用率、编译收益和编译器体积增量。

XHTTP 在目标平台上单独打包。以下 PowerShell 示例将结果放入一个空的开发目录。使用与目标编译器一致的 SDK，准备好 GCC、ar、nm 和 objdump。

```powershell
$work = Join-Path $PWD ("build/xhttp-" + [guid]::NewGuid())
python -B tools/stage_xhttp_native.py --sdk release/win_x64/include --package-root "$work/extlibs" --out "$work/native"
```

先在测试用的完整运行目录装入整个 `extlibs/xhttp` 包，保留原包备份，再进行验收。动态链接同时需要适配归档和动态库。静态归档内含实现和静态初始化入口。两者共用宿主的分配器。需要复测旧的源码方式时，向打包命令增加 `--source-adapters` 并指定新的空目录。Linux x64 使用同一脚本和对应的 Linux SDK 生成本平台归档。

## 复测

在仓库根目录准备两个使用相同 SDK 的运行目录。以下示例通过 `XL_BASELINE` 指定旧版 `xl.exe` 的完整路径。测试会启动新进程，交替交换前后顺序，每次构建都写到独立目录。报告记录逐次耗时、进程 CPU 时间、文件摘要和中位数。构建后的执行验证单独计时。图形程序的自动启动验证需要独立设置帧数上限。

```powershell
$xl = (Resolve-Path release/win_x64/xl.exe).Path
$out = Join-Path $PWD ("build/compile-check-" + [guid]::NewGuid())
python -B tools/check_xrt_profiles.py --xl $xl --out "$out/profiles"
python -B tools/check_xhttp_native.py --xl $xl --out "$out/http"
& tools/check_compiled_packages.ps1 -RuntimeDirectory release/win_x64 -Directory "$out/packages"
python -B tools/benchmark_xlang_compile.py --baseline $env:XL_BASELINE --candidate $xl --release release/win_x64 --out "$out/timings" --rounds 4 --actions build run
```

基准需要 `examples` 下的标准库、游戏和 XUI 示例，以及 XACME 的 `test/basic.xl` 和 XHTTP 的 `examples/derive_origin_from_url.xl`。也可通过 `--cases hello json acme http xge game checkbox` 选择其中一部分。建议将计时和大规模回归分开运行。新进程能排除进程内缓存复用，操作系统的文件缓存仍然生效。

本次使用同一套 SDK、命令行程序和运行库，单独还原优化前的编译器逻辑及 XHTTP 源码适配方式。对照中没有混入 XGE 版本升级。验收记录的 `evidenceRoot` 下保存了 `before` 和 `current` 两套匹配的工具链，`serial-pairs/results.json` 记录独立计时，`matched-pairs/results.json` 记录与其他测试并行时的结果。需要重现本轮计时时，把 `--release` 和 `--candidate` 分别指向 `current` 和 `current/xl.exe`。

回归期间本机 XGE 和 XUI 发生过更新。受影响的用例和一次基线内存分配失败所在的用例均在固定 SDK 上成对重跑。另用更新后的发布目录执行了全部六个运行示例。便携验证包保留测速时的版本，仅用于验证编译器与所选扩展。

有一项已知的旧测试冲突。`test/cases/foreign_pack_ir.c` 要求 IR 在同一 C 入口的另一种投影采用不同字段名时拒绝它。优化前后都接受该标识符，实际 C 编译阶段都会拒绝不存在的成员。原测试和[多种输入投影规则](foreign-projection-overloads.md)均保留，未改变语言语义。

## 下一步

优先测量 XUI 多文件导入时重复解析的成本，并验证能否复用不受当前作用域改写影响的声明。继续保留不同项目的别名、可见性、诊断位置和包初始化顺序。单独的导入符号表试验仅使复选框检查耗时减少 6.9%，已撤回。
