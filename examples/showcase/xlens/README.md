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

## 语言服务器

每次查询使用同一 SDK 的 xlangs.exe 和 xl.exe。工尺以标准输入输出发送 LSP 消息，初始化后打开文件、请求 xlang/check，再针对同一版本的检查结果查询符号、定义或悬停信息。结束时发送 shutdown 和 exit。单次会话的等待上限为 60 秒。[语言服务客户端](language.xl)会将终端中从 1 起算的 Unicode 字符列转换成从 0 起算的 UTF-16 单元。制表符计一个字符，补充平面字符也计一个字符。

~~~powershell
& $lens outline $p
& $lens outline $p greeting.xl
& $lens where $p 6 22
& $lens hover $p 6 22
~~~

新工程第 6 行第 22 列是 hello 调用。where 会输出 greeting.xl 第 1 行第 13 列及声明，hover 会显示函数签名和推导类型。末尾可追加工程内相对文件名，默认分析入口。文件必须是本机盘符路径。语言服务以所选源码为根，使用磁盘内容。项目有特殊编译选项时以 check 的工程结果为准。

## 检查 IDE 文件覆盖情况

~~~powershell
& $lens plugin $p "$src\plugins\coverage\plugin.json"
~~~

示例中的 weather.xl 已在 IDE 登记，入口尚未导入它，因此会产生一条提示。若把模块导入入口并从 IDE 登记中移除，则会得到未登记警告。已登记的文件缺失时产生错误。它只对本次加载的工程内源文件做比较，不推断其他构建配置下的可达性。

**只执行可信的本机插件。** 一次命令只运行显式指定的插件，不会自动发现或执行项目提供的代码。独立进程使用当前账户权限，能够读写文件。检查、编译和运行工程本身也应选用可信源码和依赖。

- 新建一个插件目录，参照[清单](plugins/coverage/plugin.json)和[示例源码](plugins/coverage/audit.xl)。清单包含 protocol、name、entry，协议版本为 1，入口为同目录或子目录的 .xl 文件。
- [宿主](plugins.xl)从插件目录执行 xl run，向标准输入写一行 index 同格式的 UTF-8 JSON。files 是 IDE 登记项，loaded 是入口实际加载的文件，definitions 是编译器索引位置。输入不包含整份源码。
- 标准输出写一个 JSON 对象，protocol 为 1，issues 为数组。每项包含 file、line、column、severity、message。路径相对工程目录，行列从 1 起算，级别为 info、warning 或 error。错误或未通过工程检查时返回 1，无效响应返回 2。
- 一次最多 500 条诊断。输入上限 4 MiB，标准输出上限 1 MiB，错误输出上限 16 KiB，等待上限 60 秒。每次调用的信任不延续到下一次启动。

## 发布前盘点 IDE 登记

使用 xlens inventory PROJECT.xlp 输出 JSON。命令只读工程，将目录内的 .xl、.c 与 IDE 登记路径逐一核对。unlisted 列出磁盘上未登记的源文件，missing 是登记后缺失的文件，duplicates 是重复登记路径。显示相对路径，Windows 按不区分大小写比较。跳过 .git、.xlang、build、out 和 node_modules 子目录。工程范围外的共享库不参与源文件计数。

退出码 0 表示入口存在且三张清单都为空，1 表示存在差异，2 表示工程读取错误。盘点不编译代码，也不自动改写清单。可先在持续集成中运行 inventory，再用 batch 检查编译诊断。

## 一次检查多个工程

~~~powershell
& $lens batch .\examples\showcase\dbdesk\dbdesk.xlp .\examples\showcase\xlens\xlens.xlp
~~~

按命令行顺序依次检查清单、已登记文件和编译诊断。标准输出是一份 JSON，包含 passed、failed、errors 和有序的 projects。单项保留清单绝对路径、项目名、缺失文件、编译器 API 状态和工程诊断。调用有误或清单损坏时在对应位置记录 error，后续工程继续检查。调用不会自动构建、运行程序或加载插件。

全部通过返回 0。存在编译错误或登记文件缺失返回 1。只要存在调用错误就返回 2。Windows x64 黑盒测试已核对双工程通过、类型错误、登记文件缺失和坏清单后的继续执行。

## 验收

~~~powershell
& $xl run "$src\verify.xl" -- $lens $env:XLANG_HOME
~~~

[黑盒测试](verify.xl)创建临时中文路径，运行独立 EXE，核对新建、拒绝覆盖、保留已有源码与清单字段、备份、模块登记、两类编译诊断及退出码。它会先检查一份临时错误草稿，再将测试工程写成相同错误，修复后重查，最后带参数执行并构建，直接运行构建产物。

在 Windows x64 上已实测 TCC 默认构建和 Clang -O0 构建。两者均输出 project OK、API OK、run and build OK、LSP OK、plugin OK、xlens OK，退出码 0。两次独立构建和运行使用不同临时目录。实际启动 SDK 的 xlangs.exe，在目录名中包含中文、空格和井号、源码调用点前包含汉字及表情的情况下核对了跨文件跳转、悬停类型、大纲和越界列号。还测试了登记差异、普通检查不会启动插件、显式启动与损坏输出拒绝。

## 工程源码统计

运行 `xlens stats 工程.xlp`，JSON 列出每个已登记的 `.xl` 和 `.c` 文件、总行数、非空行数和两种语言的文件数。CRLF 和 LF 等价，文件末尾换行不多算一行，注释计入非空行。统计沿用 inventory 的范围，不读取生成目录。先核对登记，缺失、重复或漏登时返回 2，避免把不完整的数字当成项目总量。

## 第五期 · 比较两份工程

运行 xlens compare 旧版/project.xlp 新版/project.xlp，查看 added、removed、changed 以及未变化的文件数 unchanged。两边清单必须通过 inventory，未登记的文件不会被误报成已删除。相对路径统一用 /，Windows 忽略路径大小写，按原始字节的 SHA-256 比较每个不超过 8 MiB 的 .xl、.c 文件。manifestChanged 单独比较解码后的清单文本；未比较外部依赖或资源文件。

## 第六期 · 单文件行数上限

`xlens budget PROJECT.xlp 300` 遍历清单里的 xlang 和 C 文件，输出 `checked`、`limit` 和超限文件 `over`。空行和纯空白不计，注释计入非空行。全部达标返回 0，超限返回 1，参数非法或工程登记不完整返回 2。可用于持续集成中的代码评审提示。
