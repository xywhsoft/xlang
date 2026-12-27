# 脉冲台 · 数字电路模拟器的 XUI 实验工作台

项目直接使用本机数字电路模拟器 demo2 的数字引擎、路径初始化和 vanilla 器件包。仿真由原工程的 digital.c 及配套头文件处理，xlang 负责元件操作、实验、单步控制和存档。两者通过 [bridge.xl](bridge.xl) 和同名 [C 接口](bridge.c) 连接。实验台为独立桌面程序，使用自己的保存目录。

## 准备

需要 Windows x64 xlang SDK 和一份带芯片工作台的 demo2 源码。默认路径为 D:\game_git\数字电路模拟器\demo2。可用环境变量 CIRCUIT_DEMO2 或命令行 --source 更换。XLANG_HOME 可指定其他包含 xl.exe 的 SDK 目录。使用 Python 3 运行 [prepare.py](prepare.py)，仓库本机 SDK 也提供独立 Python。

~~~powershell
$py = ".\release\win_x64\toolchains\apk\python\python.exe"
$lab = ".\examples\showcase\circuit\prepare.py"
& $py -I -B $lab check
~~~

脚本只读 demo2 的 game 目录，不需要已编译的游戏。依赖副本和清单放在 build/showcase/circuit 下。只需刷新副本时用 prepare。不会构建或修改原游戏，不读原游戏存档，不加载个人模块。脚本从 digital.c 和 digital.h 递归收集同目录的引号头文件。当前 execution.h 引用了 micro.h，源目录缺少此文件时会报出路径，旧副本无法掩盖缺失。可用 [验收时的依赖指纹](tested-inputs.json) 对照脚本产生的 inputs.json。工作台依赖三个 1.0 器件包及匹配的数字核心。

## 打开工作台

在仓库根目录运行下列命令。desktop 编译 [scope.xlp](scope.xlp)，只启动工作台时直接运行最后一行即可。复制程序时请一并带上同目录的 assets，包括字体、许可信息与器件包。独立程序无需连接原工程。

~~~powershell
$py = ".\release\win_x64\toolchains\apk\python\python.exe"
$lab = ".\examples\showcase\circuit\prepare.py"
& $py -I -B -X utf8 $lab desktop
& .\build\showcase\circuit\desktop\pulse.exe
~~~

1. 首次打开会看到英文半加器。点右上角「中文」即可切换语言。点 A1 和 A3 的 IN 中部翻转两个输入。E1 是和，E3 是进位。两个输入都为 1 时，E1 为 0，E3 为 1。
2. 点「清空电路」，在左侧选器件后点加号。可放输入开关、逻辑探头、四种逻辑门、半加器、时钟和 D 触发器。工作区为 5 列 4 行。字母标列，数字标行。
3. 点右侧输出圆点再点另一个器件左侧的输入圆点接线。同一个输出可以驱动多个输入。选中输出时，所有接收脚和路径一起高亮。再点同一输出取消选择。未选输出时，点已连接的输入脚可断线。交叉处不会自动连接。
4. 选「移除器件」并点器件中部即可连同邻接线一起移除。更换工具后可继续放置。撤销保留最近 16 次编辑、输入翻转、模板切换或读档前的现场。单步和连续运行不逐拍记入撤销。
5. 点「D 触发器」模板，翻转 A2，再点两次「单步」。E2 是输出 Q，E4 是时钟。此时翻回 A2，Q 会保持到下一个上升沿。点「运行」每秒推进 4 拍。编辑和单步都会暂停。改动接线和器件后，重新从初始时钟起算。
6. 波形从左向右，保留最近 32 次采样。输入翻转也会追加一次采样。X 表示未知，Z 表示悬空。结构变化、撤销或读档时从当前值开始新波形。三个以上的探头可以翻页观察。

点「保存」写入程序旁的 save/scope.xlon，再次保存会替换这个文件。保存包括电路、当前输入、时钟和触发器状态。点击「读取」或重新启动会恢复这个现场。程序只自动记录语言到 save/language.txt，关窗前请主动保存设计。撤销历史、波形和运行开关不写入存档。仅支持本工作台的单板设计，不用原游戏的进度、封装芯片或私人模块。

## 核心回归

[测试程序](check.xl)在含中文和空格的独立安装目录实际运行，先用 [半加器](experiments.xl) 核对四种输入，验证断线、悬空、多驱动拒绝和移除器件。第二块板连接 D 触发器、时钟和两个探头，测试组合环拒绝时保留电路与时钟现场。保存第 2 拍时，时钟和 Q 为高，D 已变为低。换工作目录并启动第二个进程后，Q 保持到第 5 拍，第 6 拍上升沿才更新为低。损坏数据、错误版本和缺失器件的载入会回滚。

Windows x64 已单独跑过 demo2 自带的 tests/digital_test.xl，使用 build.py 的 prepare_tests 在隔离目录准备测试安装，检查器件、课程、封装、程序控制、夜巡和存档。随后对本工作台运行了双进程回归。预期看到 board OK 和 resume OK。测试故意载入一次缺失器件，原版解码器会输出 Missing device or version。

## 界面与安装验收

~~~powershell
& $py -I -B -X utf8 $lab check-ui
& $py -I -B -X utf8 $lab all --frames .\build\showcase\circuit\my-review
~~~

check 运行核心测试，check-ui 编译并执行 [XUI 测试入口](check_ui.xl)，all 依次执行两者并构建桌面版。可省略 --frames 让临时目录自动清理。保留输出时请给一个不存在的新目录。五张 1280 × 838 RGBA 图分别为 half、truth、edit、resume 和 scope，另有测试存档与语言文件。

在 Windows x64 上实测，[触点回放](exercise.xl)经过 XUI 的布局、命中测试和控件事件，覆盖半加器四组输入、从空板放置和接线、断线、删除与撤销、四探头翻页、时钟扇出追踪、高电平读档、暂停与滚动采样。第 42 拍仍保留最近 32 次采样。Clang 静态版与配套 xge3_host.dll 的 TCC 动态版输出五帧逐像素一致。加载图形时有 libpng 色彩配置警告，渲染统计未报告恢复错误。

另将正式程序与 assets 复制到带中文和空格的新目录，放入测试存档，从不同工作目录启动。实际 Windows 窗口客户区从 1280 × 838 调整到 976 × 682 后正常关闭，退出码 0，存档字节未改变。按键和引脚操作在离屏回放中验证。本工程仅验收 Windows x64。
