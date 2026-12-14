# 本机验证记录

Windows x64；`release/win_x64/xl.exe --version --json` = 0.6.2；`gcc --version` = w64devkit GCC 16.2.0。所有下列命令 exit 0（特意注明失败的除外）。`build/` 为本地忽略的生成物。命令从仓库根目录运行。

1. `python lib/bindings/minhook/build_native.py` 编译 5 个 TU 并生成静态档案。`nm -g --defined-only lib/bindings/minhook/build/libxlminhook.a` 只见 `xlmh_*` 和 `xlminhook_private_*` 定义，无未改名的 `MH_*`、`hde64_table` 等。
2. 设置 `XLANG_PACKAGE_PATH` 为 `lib/bindings` 绝对路径后，运行 README 的 JIT、AOT 构建和 AOT 可执行程序。`test/hook.xl` 断言实际代码的原结果 4、启用后 103、trampoline 原结果 4、停用和移除恢复、无效参数、重复创建和再次创建。它们是本进程专门分配的 x64 机器码，不涉及系统函数。
3. 独立 vendor 实例共存测试：

```powershell
gcc -std=c11 -O2 -Ilib/bindings/minhook/include -Ilib/bindings/minhook/test lib/bindings/minhook/test/coexist.c lib/bindings/minhook/test/fixture.c lib/bindings/minhook/vendor/minhook/src/hook.c lib/bindings/minhook/vendor/minhook/src/buffer.c lib/bindings/minhook/vendor/minhook/src/trampoline.c lib/bindings/minhook/vendor/minhook/src/hde/hde64.c lib/bindings/minhook/build/libxlminhook.a -o lib/bindings/minhook/build/coexist.exe
lib/bindings/minhook/build/coexist.exe
```

测试对两个不同自有目标分别建立原版和私有实例 hook，扩展删除自己的 hook 后验证原版仍启用，再由原版关闭和 uninitialize。不是同目标多库 patch 安全性证明。

4. 源码编译探针：包最初使用 `cSources` 直接编译时，`xl run ...` 在 `hook.c:30` 报 `include file 'tlhelp32.h' not found`。下列附加外部 SDK 后的直接源代码实际 hook 可运行：

```powershell
release/win_x64/xl.exe run lib/bindings/minhook/test/probe_source.c --inc-path E:/software/w64devkit/include --inc-path lib/bindings/minhook/include
release/win_x64/xl.exe build lib/bindings/minhook/test/probe_source.c --inc-path E:/software/w64devkit/include --inc-path lib/bindings/minhook/include -o lib/bindings/minhook/build/probe.exe
lib/bindings/minhook/build/probe.exe
```

该路径是本机环境示例，非仓库依赖承诺。探针合并 TU 仅用于证明工具链，正式包使用独立 GCC TU 和静态链接。

5. Python 逐文件 SHA-256 比对 `vendor/minhook` 与 OP 原始交付副本：11/11 一致；许可证 SHA-256 `4f21f857550d7be854da6ea5f2da4e6775ca4e3fbb535e4f3d961c47d0bf3335`。
