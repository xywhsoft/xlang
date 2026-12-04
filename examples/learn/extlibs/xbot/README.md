# 坐标、结果与本地工具

在带 `op` 1.0.0、`xbot` 和 `xbot.agent` 0.1.0 的 Windows x64 发行目录运行。从确定的坐标和结果对象开始，再读工具参数、执行本地函数、查看日志。本路线使用固定值和课例自己的临时文件。

## XBot 的坐标和结果对象

尺寸、像素坐标和相对位置各有一个数据类型。后两课用同一个结果对象分别承载给人看的简短消息和给程序处理的测量值。

- [分别读取矩形尺寸与像素坐标](01_read_dimensions_and_pixel_coordinates.xl)
- [把相对位置换算成矩形中的坐标](02_project_a_ratio_into_a_rectangle.xl)
- [按操作结果选择普通消息或错误信息](03_choose_the_message_for_an_operation_result.xl)
- [把结构化测量值放入操作结果](04_attach_structured_measurements_to_a_result.xl)

## OP 的状态、尺寸和随机值

查询新建上下文的绑定状态和 Windows 报告的显示尺寸。尺寸课打印字段数和判断结果，输出与显示器型号无关。随后用小范围观察闭区间和错误输入。

- [读取新建操作上下文的绑定状态](../op/01_read_an_unbound_context_state.xl)
- [把显示尺寸拆成宽高字段](../op/02_read_a_display_extent_as_dimensions.xl)
- [验证闭区间里的随机整数](../op/03_sample_an_inclusive_integer_interval.xl)
- [处理随机整数区间的上下界顺序错误](../op/04_handle_a_reversed_random_interval.xl)

接着从 [Windows OP 窗口、图像与本进程样本](../op/README.md)练习窗口绑定、GDI 截图和颜色匹配。

## XBot Agent 的本地工具

从注册表查看参数描述，再把一份固定 JSON 交给本地计算函数。策略课用内存计数验证拒绝发生在回调之前。其余课练习保留调用编号、读取自建样本的元数据，以及核对执行记录和关闭后的返回值。各课在程序内直接发起固定调用。

- [注册一个工具并查看参数声明](../xbot-agent/01_register_a_tool_and_read_its_schema.xl)
- [用固定 JSON 参数调用本地计算工具](../xbot-agent/02_call_a_tool_with_fixed_json_arguments.xl)
- [确认策略拒绝发生在工具回调之前](../xbot-agent/03_confirm_policy_rejects_before_the_handler_runs.xl)
- [在工具消息中保留原调用编号](../xbot-agent/04_preserve_the_call_id_in_a_tool_message.xl)
- [用内置工具读取本地样本的元数据](../xbot-agent/05_read_metadata_for_a_local_fixture.xl)
- [按顺序读取本地工具的运行记录](../xbot-agent/06_read_the_trace_of_a_local_tool_call.xl)

下面的命令可在 Windows 发行目录运行。

```powershell
.\xl.exe run examples/learn/extlibs/xbot-agent/02_call_a_tool_with_fixed_json_arguments.xl
```
