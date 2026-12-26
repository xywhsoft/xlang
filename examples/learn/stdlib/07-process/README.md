# 环境与进程

先查看当前程序收到的参数与环境，再让它启动另一个程序。只想运行一个子进程时，可以直接从[第一条命令](#第一条命令)开始。

## 当前程序

用课首命令运行，`--` 之后的内容会传给示例。读取程序自己的参数用 `main` 的 `arg`，查看整个进程的启动参数用 `os.args()`。需要区分空值和缺失值时，用 `env.get` 和 `env.has`。查看当前机器的平台与指针宽度，可到[运行环境](../24-runtime-foundations/README.md)。

- [读取命令行中传入的两个参数](11_read_args.xl)
- [修改参数副本再重新读取](12_arg_copy.xl)
- [在当前进程读写环境变量](01_environment.xl)
- [为缺失的环境变量指定默认值](13_env_default.xl)
- [区分环境变量为空和不存在](04_distinguish_empty_environment.xl)
- [判断当前工作目录与相对路径的关系](14_current_directory.xl)
- [临时切换工作目录并在结束时恢复](15_switch_directory.xl)

## 第一条命令

`echo` 和 `exit` 是固定的 shell 命令。先看文字，再检查退出码，最后从一次运行中同时取回两者。要传入文件名等数据，使用[独立参数](#传入参数与输入)，不要将外部输入拼入 shell 命令。

- [只收集一条固定命令的输出](16_echo_text.xl)
- [只检查成功状态或退出码](17_short_status.xl)
- [从一次运行同时读取输出和状态](18_finished_result.xl)
- [运行子进程并读取标准输出](02_capture_output.xl)
- [读取子进程的退出码和成功状态](03_check_exit_code.xl)
- [通过 os 接口获取文本和完整结果](22_os_shortcuts.xl)

## 读取结果与限制

错误输出与退出码各自表达不同含义。区分三种情况，程序主动返回非零、输出过长被截断，以及启动前已经取消。试着预测其中哪些有可用的退出码。

- [分别读取标准输出和错误输出](19_separate_error_text.xl)
- [只读取已收集输出的前几个字节](20_read_output_prefix.xl)
- [检查正常退出和信号终止的区别](21_exit_status.xl)
- [分开检查等待结果和程序退出码](25_wait_and_exit.xl)
- [限制收集的输出并检查截断标记](23_limit_output.xl)
- [在启动前请求取消并判断结果](24_cancel_before_start.xl)

## 传入参数与输入

文件名可以作为单独的参数，也可以直接将数据送入程序的标准输入。涉及排序的课程要求系统的 `sort` 命令在 PATH 中可用。

- [把含空格的文件名作为单独参数](26_filename_argument.xl)
- [把输入字节传给子进程](05_pass_bytes_to_child.xl)
- [只改变子进程的工作目录](27_child_directory.xl)
- [单独设置子进程的环境变量](28_child_environment.xl)

## 管道

先观察成功时数据怎样流动，再让第一段失败。练习时可以把失败放到最后一段，比较整个管道与其中每段的退出码。

- [连接进程管道的两个阶段](06_connect_pipeline_stages.xl)
- [找出进程管道中失败的阶段](07_find_failed_pipeline_stage.xl)

## 启动目标与信号

第一课只检查无效目标。后面的信号示例只作用于运行课程的进程。先检查当前平台是否支持，再练习回调。

- [捕捉无效启动目标导致的参数错误](08_reject_invalid_open_target.xl)
- [查询信号支持与名称](09_read_signal_name.xl)
- [显式分派一次性信号回调](10_dispatch_one_signal_callback.xl)

[返回标准库](../README.md#环境与进程)
