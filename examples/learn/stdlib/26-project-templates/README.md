# 项目模板与生成计划

使用 Windows 或 Linux x64 的 xlang 0.6.2。源码与 `greeting_plan.xl` 放在同一目录，按课首命令运行。课程在终端调用模板函数，并在内存中读取生成结果。 [启动命令](../../README.md#开始运行)

## 读取表单和生成计划

1. [按字段编号报告模板校验错误](01_validate_a_required_template_field.xl)
1. [从生成计划查找程序入口](02_find_the_entry_in_a_generation_plan.xl)
1. [按表单选项加入可选文件](03_add_an_optional_file_to_a_generation_plan.xl)
1. [把项目名称写入计划里的 README](04_read_the_project_name_in_generated_text.xl)

表单值以字段编号放入 `fields`。校验通过时返回 `null`，需要修正时按字段编号返回错误。生成计划的 `entry` 指向 `files` 中的一个源码文件，`kind` 表示项目目标，每个文件还有自己的 `kind` 和 `content`。文件写入由调用方完成。

## 生成和运行源码

先在第 5 课核对生成出来的文本，再于第 6 课执行它。只有第 6 课依赖脚本上下文。如果遇到 `xl6_xlang_context_destroy` 的 ABI 不匹配，可先[检查脚本上下文](../23-embedding/README.md#先检查脚本上下文)。

1. [编码带引号和反斜杠的欢迎语](05_escape_a_quoted_greeting_in_generated_source.xl)
1. [在内存中运行生成计划的程序](06_run_the_generated_welcome_program_in_memory.xl)

`json.stringify` 将欢迎语编码成带引号的字面量。第六课用 `xlang.Context` 执行计划中生成的固定教学源码。

[Windows 原版项目模板对照](legacy-windows.md)
