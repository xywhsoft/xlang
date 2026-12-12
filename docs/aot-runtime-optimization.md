# Windows AOT 运行时优化

在 Windows x64 上，`xl build` 可用 MinGW GCC 的 `-O2` 编译应用选中的
XRT/xruntime 模块。生成的应用代码仍由 TCC 编译和链接，`--gc-sections`
可以同时使用。GCC 读取本次编译器内嵌的 SDK 头文件。

准备与 TinyCC 的 MSVCRT 兼容的 x86_64 MinGW GCC，例如 w64devkit，再用同一套工具生成支持库。
以下命令假设支持库的输出目录已存在。

```powershell
python tools/prepare_aot_xrt_support.py --gcc C:/toolchain/bin/gcc.exe --out C:/toolchain/xrt-support.a
xl build app.xl --xrt-cc C:/toolchain/bin/gcc.exe --xrt-support C:/toolchain/xrt-support.a -o app.exe
```

支持库保留 GCC 和 MinGW 所需的 COFF 代码成员，Windows DLL 仍由 TCC 的导入定义提供。
两个工具链路径都必须为绝对路径。此模式适用于使用独立裁剪运行时的 xlang 可执行文件。
静态库、共享库、C 入口、嵌入宿主的程序以及 `--input-report` 构建使用现有构建路径。
省略这两个参数时，`xl build` 使用随 xlang 提供的 TCC 工具链。
