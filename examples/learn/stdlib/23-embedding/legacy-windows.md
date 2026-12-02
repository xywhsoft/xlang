# Windows 原版嵌入范例

原版脚本位于 Windows 发布目录的 `examples/embedding/`。短课先练单项用法，原版保留完整的宿主调用路径。

| 原版脚本 | 先做的短课 | 原版运行时观察什么 |
| --- | --- | --- |
| `script_embed_xlang.xl` | [运行源码](01_run_xlang_source_text.xl)、[传递参数](02_pass_arguments_to_nested_xlang.xl)、[读取 Context 诊断](04_read_and_clear_a_context_error.xl) | 全局入口和 `XLangContext` 各打印一条固定消息，最后打印 `script_embed_xlang=ok`。 |
| `script_embed_tcc.xl` | [读取 C 返回值](05_read_the_status_from_embedded_c.xl)、[分开编译与运行](06_define_a_macro_before_compiling_c.xl)、[运行内存文件](08_compile_c_from_a_virtual_file.xl) | 直接运行、Context 和动态 VFS 三条路径各输出一条 C 消息，最后打印 `script_embed_tcc=ok`。 |
| `stdlib_tcc_xlang_embed.xl` | [运行相对路径的子文件](03_run_a_file_relative_to_the_context.xl)、[运行内存文件](08_compile_c_from_a_virtual_file.xl)、[构建独立 C 程序](09_build_and_run_a_c_program.xl) | 原版会生成两个 `.exe`，并以当前工作目录为基准读取 `../../test/cases/xlang_nested_child.xl`。单独发布目录缺少这个仓库测试文件，读文件时会抛出 `FileError`。在隔离目录补齐文件后，原版运行到 `stdlib tcc xlang embed ok`。 |
| `c_export.xl` | [导出函数供 C 调用](../../language/08-interop/02_export_function.xl) | `app_add_i64` 是导出的符号。断言核对相加结果，之后打印 `c_export ok`。 |
| `class_c_export.xl` | [类方法](../../language/06-objects/02_method.xl)、[从 C 接收两个返回值](../../language/08-interop/03_export_pair.xl) | 累加后用断言核对 `41` 和 `82`，随后打印 `class_c_export ok`。源码与 Linux 顶层范例相同，提取声明后可以生成 C 头文件。 |

要运行混合范例，在临时目录中保留 `examples/embedding/stdlib_tcc_xlang_embed.xl` 和 `test/cases/xlang_nested_child.xl` 两条相对路径。从临时目录的 `examples/embedding` 调用发布目录的 `xl.exe`。生成的程序位于该工作目录下的 `build/test/`。

[从 C 使用 xlang 共享库](../../language/08-interop/README.md) · [类导出声明提取步骤](../../legacy-linux-root.md)
