# 脉冲台 · 数字电路模拟器的 XUI 实验工作台

项目直接使用本机数字电路模拟器 demo2 的数字引擎、路径初始化和 vanilla 器件包。仿真由原工程的 digital.c 及配套头文件处理，xlang 负责元件操作、实验、单步控制和存档。两者通过 [bridge.xl](bridge.xl) 和同名 [C 接口](bridge.c) 连接。实验台为独立桌面程序，使用自己的保存目录。

## 准备

需要 Windows x64 xlang SDK 和一份带芯片工作台的 demo2 源码。默认路径为 D:\game_git\数字电路模拟器\demo2。可用环境变量 CIRCUIT_DEMO2 或命令行 --source 更换。XLANG_HOME 可指定其他包含 xl.exe 的 SDK 目录。使用 Python 3 运行 [prepare.py](prepare.py)，仓库本机 SDK 也提供独立 Python。

~~~powershell
$py = ".\release\win_x64\toolchains\apk\python\python.exe"
$lab = ".\examples\showcase\circuit\prepare.py"
& $py -I -B $lab check
~~~

脚本只读 demo2 的 game 目录，不需要已编译的游戏。依赖副本和清单放在 build/showcase/circuit 下。只需刷新副本时用 prepare。不会构建或修改原游戏，不读原游戏存档，不加载个人模块。因为本次上游含有未提交的新文件，只有 demo2 的旧 Git 提交可能不足以构建。可用 [验收时的依赖指纹](tested-inputs.json) 对照脚本产生的 inputs.json。工作台依赖三个 1.0 器件包及匹配的数字核心。

## 核心回归

[测试程序](check.xl)在含中文和空格的独立安装目录实际运行，先用 [半加器](experiments.xl) 核对四种输入，验证断线、悬空、多驱动拒绝和移除器件。第二块板连接 D 触发器、时钟和两个探头，测试组合环拒绝时保留电路与时钟现场。保存第 2 拍时，时钟和 Q 为高，D 已变为低。换工作目录并启动第二个进程后，Q 保持到第 5 拍，第 6 拍上升沿才更新为低。损坏数据、错误版本和缺失器件的载入会回滚。

Windows x64 已单独跑过 demo2 自带的 tests/digital_test.xl，使用 build.py 的 prepare_tests 在隔离目录准备测试安装，检查器件、课程、封装、程序控制、夜巡和存档。随后对本工作台运行了双进程回归。预期看到 board OK 和 resume OK。测试故意载入一次缺失器件，原版解码器会输出 Missing device or version。
