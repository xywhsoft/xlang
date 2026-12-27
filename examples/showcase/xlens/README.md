# 工尺 · XLens

一个用 xlang 编写的 Windows x64 工程命令行工具。它把工程清单管理、编辑中源码的检查、编译器索引与构建运行放在同一个工作流程里，适用于终端和编辑器任务。工程目录以输入的 .xlp 所在位置为准。

## 构建与试用

在 x-lang 仓库根目录运行 Windows PowerShell。使用本机完整 SDK，包含 xl.exe、xlc.dll、xlangs.exe 和配套头文件。默认安装在 build/showcase/xlens，放在其他位置时请将 XLANG_HOME 设置为受信任的 SDK 目录。

~~~powershell
$env:XLANG_HOME = (Resolve-Path .\release\win_x64).Path
$xl = Join-Path $env:XLANG_HOME xl.exe
$src = (Resolve-Path .\examples\showcase\xlens).Path
$bin = New-Item -ItemType Directory -Force .\build\showcase\xlens
$lens = Join-Path $bin.FullName xlens.exe
& $xl build "$src\xlens.xlp" -o $lens
$demo = Join-Path $bin.FullName ("demo-" + [guid]::NewGuid().ToString("N"))
& $lens new $demo 山茶
$p = Join-Path $demo project.xlp
& $lens info $p
& $lens add $p weather
& $lens check $p
& $lens index $p
& $lens run $p "张 三"
& $lens build $p "$demo\hello.exe"
& "$demo\hello.exe" 星辰
~~~

工程包含 main.xl 和 greeting.xl。两次执行应分别得到「山茶 / 张 三」和「山茶 / 星辰」。add 将模块登记到 IDE 文件列表。还需在源码中显式 import，编译器才会从入口加载它。

- new 只接受全新目录。info 列举登记文件，缺失时返回 1。支持带本地 .xl 入口的 JSON 格式 xlang-project-1 清单。
- add 后跟不含扩展名的模块名，可用 ASCII 字母、数字和下划线，首字符不能是数字。已有同名源码会原样登记。新模块创建在工程根目录。清单更新前保留 .before-随机编号.bak，重新排版 JSON 并保留其他字段。拒绝重复登记。
- build 使用指定的新 .exe 路径。run 运行可信工程，传入的参数不经 shell 拼接。面向有界的非交互式控制台任务，等待上限 300 秒，分别收集最多 8 MiB 标准输出和 2 MiB 错误输出。普通退出码透传。
- 检查通过返回 0，发现工程诊断返回 1，调用或参数错误返回 2。index 将版本为 1 的 JSON 摘要写到标准输出。命令行用法见 [main.xl](main.xl)。

## 从编辑器传入未保存的内容

在上面的示例后执行。第一个文件相对工程根目录，第二个是草稿文件路径。

~~~powershell
$copy = Join-Path $demo draft.txt
[IO.File]::WriteAllText($copy, "export func hello(string who) as string" + [Environment]::NewLine + "    return 42" + [Environment]::NewLine + "end")
& $lens check $p greeting.xl $copy
& $lens index $p greeting.xl $copy
& $lens check $p
~~~

前两个命令指出 greeting.xl 第 2 行返回类型不符。最后一次从磁盘重查应通过。工尺不会将草稿写回工程。

[原生桥接](compiler.c)和[同名 xlang 文件](compiler.xl)调用 xlcCreateContext、xlcAddSourceFile、xlcSetSourceOverlay、xlcCheckWithIndex、xlcCheck 与 xlcDestroyContext。DLL 保持到工具进程退出。入口源文件按编译器的默认设置分析，[工程检查](actions.xl)另用 xl check 读取完整清单。工程结论以 ok 和 diagnostics 为准，apiOk 和 apiDiagnostics 是源文件视角。清单包含自定义选项时这两组结果可能不同。报告上限 64 MiB，读取单个文本文件的上限为 8 MiB。

SDK 0.8.0 将直接传给 xlcAddSourceFile 的 .xlp 解析成表达式，因此先从清单取得真正入口。入口草稿可直接生成索引。对于导入文件的草稿，带来源报告的检查会因同一文件同时出现磁盘与内存快照而失败。此时先以磁盘清单确认导入关系，再用 xlcCheck 和工程命令分别检查草稿。摘要标记 loadedScope 为 disk-baseline，draft 指出替换目标，definitions 留空，防止沿用过期位置。未从入口加载的目标会被拒绝。

## 验收

~~~powershell
& $xl run "$src\verify.xl" -- $lens $env:XLANG_HOME
~~~

[黑盒测试](verify.xl)创建临时中文路径，运行独立 EXE，核对新建、拒绝覆盖、保留已有源码与清单字段、备份、模块登记、两类编译诊断及退出码。它会先检查一份临时错误草稿，再将测试工程写成相同错误，修复后重查，最后带参数执行并构建，直接运行构建产物。

在 Windows x64 上已实测 TCC 默认构建和 Clang -O0 构建。两者均输出 project OK、API OK、run and build OK、xlens OK，退出码 0。两次独立构建和运行使用不同临时目录。
