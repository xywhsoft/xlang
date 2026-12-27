# 在运行中执行 xlang 和 C

用 xlang 0.6.2 的 `xlang` 和 `tcc` 标准库模块执行固定的源码。先读取执行结果，再传递参数、定位子文件和处理诊断。子程序与宿主共享进程权限。

各课从 Windows 或 Linux 发布目录的根目录运行。用 `./xl.exe run` 或 `./xl run` 加上课首的源码路径。第三课和第九课使用可写临时目录。第九课还需要允许启动该目录中的可执行文件。[启动命令](../../README.md#开始运行)

## 先检查脚本上下文

从仓库根目录检查第一课，确认这套编译器和运行时可以一起使用。下面以 Windows x64 为例。

```powershell
./release/win_x64/xl.exe check examples/learn/stdlib/23-embedding/01_run_xlang_source_text.xl
```

检查通过后按顺序学习。若同时看到 `xl6_xlang_context_destroy` 和 `has no exact compiler-runtime bridge ABI`，说明检查在脚本上下文的编译器与运行时接口处停止，示例中的脚本还没有执行。在一套 Windows x64 的 xlang 0.8.0 发行文件上复现过这个诊断。

遇到此诊断时，本章第 1 至 4 课需要支持该接口的配套编译器和运行时。可以先做[运行内嵌 C](#运行内嵌-c)，或继续[从源码包导入](../25-compiled-packages/README.md#从源码包导入)和[读取项目生成计划](../26-project-templates/README.md#读取表单和生成计划)。这些练习不依赖脚本上下文。之后再用上面的命令复查。

## 执行 xlang 源码

1. [运行一段 xlang 源码并检查成功标志](01_run_xlang_source_text.xl)
2. [把参数数组传给子程序](02_pass_arguments_to_nested_xlang.xl)
3. [按 Context 的工作目录运行相对路径](03_run_a_file_relative_to_the_context.xl)
4. [读取并清除 Context 的编译错误](04_read_and_clear_a_context_error.xl)

`XLangContext.run(source, args)` 将数组元素按原下标交给子程序。用命令行启动程序时，`arg[0]` 通常由命令行提供程序名。子文件的相对路径由 `setWorkDir` 确定。源码编译失败时可读 `lastError`，通过 `runFile` 打开不存在的文件会抛出 `FileError`。

## 运行内嵌 C

1. [获取 C 的 main 返回值](05_read_the_status_from_embedded_c.xl)
2. [在编译前设置宏](06_define_a_macro_before_compiling_c.xl)
3. [把参数传到 C 的 argv](07_pass_arguments_to_embedded_c.xl)
4. [从已挂载的内存文件读取并运行源码](08_compile_c_from_a_virtual_file.xl)
5. [编译并启动一个独立的 C 程序](09_build_and_run_a_c_program.xl)

`compileString` 的 `0` 表示编译成功。`run` 返回 C 程序自己的结果。内存文件课在结束时清除动态 VFS 挂载。独立程序课用 `tcc.EXE` 生成文件，通过 `process.cmd` 启动并核对它的退出码。

[Windows 原版嵌入与 C 互操作范例](legacy-windows.md)

需要让子脚本调用宿主已经编译的包时，继续学习[预编译包](../25-compiled-packages/README.md)。
