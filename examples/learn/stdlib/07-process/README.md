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

## 调整启动选项

后几课单独介绍环境设置与终端参数。伪终端和控制台选项依赖平台，例子都无需打开交互窗口。

- [清除命令的环境设置后重新指定值](43_command_environment.xl)
- [查询终端支持并验证尺寸参数](44_check_terminal.xl)
- [配置不弹出新窗口的后台命令](45_quiet_command.xl)
- [只接收固定子命令的退出码](46_return_status.xl)

## 等待进程

需要先得到子进程对象，再决定何时等待时，可以用 `start`。同步等待设置了时间上限。最后一课使用[异步函数](../../language/09-async/01_await_value.xl)。

- [启动一个子进程并在限定时间内等待](29_start_and_wait.xl)
- [在进程结束后再次读取退出状态](30_read_exit_again.xl)
- [异步等待子进程结束](31_wait_async.xl)

## 读写子进程的流

先用结束输入通知排序程序，再分次发送两行。示例只读写少量已知数据。输出较大时应当同时处理各条流，通常可以先选用 [run](05_pass_bytes_to_child.xl)，避免等待期间管道被写满。

- [用关闭标准输入通知排序程序结束](32_close_input.xl)
- [分两次给排序程序写入数据](33_write_live_input.xl)
- [从已结束进程的错误流取出文字](34_read_error_stream.xl)
- [按参数数组启动程序并读取输出流](35_start_file.xl)

## 文件重定向

回顾[文件流](../03-files/README.md#文件流和标准流)。从文件读取时要注意当前位置，写入文件后则等子进程结束再检查结果。

- [把已打开的临时文件交给子进程读取](36_redirect_input.xl)
- [把标准输出重定向到临时文件](37_redirect_output.xl)
- [单独保存错误流并忽略标准输出](38_redirect_stderr.xl)

## 管道

先观察成功时数据怎样流动，再让第一段失败。练习时可以把失败放到最后一段，比较整个管道与其中每段的退出码。

- [连接进程管道的两个阶段](06_connect_pipeline_stages.xl)
- [找出进程管道中失败的阶段](07_find_failed_pipeline_stage.xl)

- [清空管道后继续查看上一次结果](39_saved_pipeline.xl)
- [向排序管道传入字节并读取结果](40_pipeline_output.xl)
- [在管道中区分每一段的错误输出](41_pipeline_errors.xl)
- [核对管道退出码与等待状态](42_pipeline_status.xl)

## 启动目标与信号

[检查无效启动目标](08_reject_invalid_open_target.xl)只触发参数校验。后面的信号示例都在独立进程中运行，只向已经订阅或明确忽略该信号的当前进程发送事件。请保留订阅、清理和恢复操作。

先检查平台支持，再观察订阅从创建到关闭的状态。首次运行可以只读前四课。

- [查询信号支持与名称](09_read_signal_name.xl)
- [查看订阅状态并关闭订阅](47_signal_subscription.xl)
- [从订阅读取一次信号事件](48_read_signal.xl)
- [显式分派一次性信号回调](10_dispatch_one_signal_callback.xl)

## 处理多次事件

回调要由所有者显式分派。先试着不再发送新信号，看看第二次分派会返回什么。分步消费一课可以留作选读。

- [重复分派信号并检查回调状态](51_repeat_callback.xl)
- [读取与清除信号累计次数](52_signal_counts.xl)
- [检查信号的时间、系统编号和合并状态](49_signal_details.xl)
- [分步查看事件再确认消费](50_prepare_event.xl)
- [在当前程序中临时忽略信号](53_ignore_and_restore.xl)

## 转交给并发任务

先复习[通道](../15-concurrent/01_channel_value.xl)、[任务组](../15-concurrent/10_join_task_group.xl)和[取消令牌](../15-concurrent/14_propagate_cancellation.xl)。容量小的通道能帮助观察尚未交付的事件。最后一课只观察取消请求，无需启动长时间任务。

- [把信号事件转交给通道](54_signal_channel.xl)
- [通道已满时取出旧事件再重试](55_signal_channel_full.xl)
- [让信号向任务组发出取消请求](56_signal_cancel.xl)

[返回标准库](../README.md#环境与进程)
