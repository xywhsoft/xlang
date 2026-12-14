# minhook（Windows x64，实验性）

独立的进程内 native hook 扩展，与 OP/xbot 无依赖。`vendor/minhook/` 为当前交付树 `release/win_x64/extlibs/op/hooks/third_party/minhook` 的原样 11 个文件；包含原始 BSD 许可证 `LICENSE.txt`，分发二进制时必须随附其版权和许可。桥接构建通过宏对 MinHook 的外部符号及全局状态改名，**没有改动 vendored C**。不能仅凭不同实例断言允许同一个目标被多个 hook 库同时 patch：调用方必须协调全进程目标所有权。

## 构建和验证

在 Windows x64 上将 MinGW-w64 GCC、ar 加入 PATH，先运行：

```powershell
python lib/bindings/minhook/build_native.py
$env:XLANG_PACKAGE_PATH = (Resolve-Path lib/bindings).Path
release/win_x64/xl.exe run lib/bindings/minhook/test/hook.xl lib/bindings/minhook/test/fixture.c --inc-path lib/bindings/minhook/test
release/win_x64/xl.exe build lib/bindings/minhook/test/hook.xl lib/bindings/minhook/test/fixture.c --inc-path lib/bindings/minhook/test -o lib/bindings/minhook/build/hook-test.exe
lib/bindings/minhook/build/hook-test.exe
```

源码包 manifest 使用本地生成的 GCC AMD64 COFF 静态档案 `build/libxlminhook.a`，不提交或预装二进制。已在本机 xl 0.6.2、w64devkit GCC 16.2.0 验证 JIT 和 AOT 都能选择并链接该档案，但不承诺其他 TCC provider/COFF 档案特性。源文件直接交给此 xl 的自带头环境失败：缺少 `tlhelp32.h`；并非 TCC 必然不能编译 MinHook：额外指定本机 `E:\software\w64devkit\include` 后，`test/probe_source.c` 的直接源码 JIT、AOT 和实际 hook 测试均通过。外部头集与其他 SDK/TCC 的兼容性未保证。GCC 不在 PATH 时构建失败，不自动下载工具或修改 release。

## 合同与限制

- `Hook.install(target, detour)` 返回 `(MH_STATUS, trampoline)`，仅成功时发布 trampoline；`enable`、`disable`、`remove` 返回状态。0 成功，正数为 vendor `MinHook.h` 的 MH_STATUS，负数为包装层参数、忙、状态或所有权错误。所有地址是 `uint64` 本进程地址，不是自动安全的函数对象。`install` 实际只创建禁用的 hook，需显式 enable；重复创建、空地址及不匹配的 target 均拒绝。一次最多一个活动的包装层 hook。调用端必须在异常路径自行 disable/remove；没有析构器或 RAII，不能忘记清理。
- 包装层状态不分配内存，因此不另建 CRT 分配器；MinHook 使用自有 Windows heap 与可执行页面。私有实例首次初始化后保留至进程退出，**不调用 MH_Uninitialize**，不使用 `MH_ALL_HOOKS`，也不会关闭其他 MinHook 实例。若私有实例已被外部初始化则拒绝接管。私有符号并非进程安全边界：不要直接调用或与其他私有副本合并/干预。禁止在 hook 活跃时卸载包含代码的模块/JIT；不能保证跨独立 JIT 模块共享一个包装状态。
- 调用方必须确保代码可执行、函数签名/Windows x64 ABI 相同、目标和 detour 存活、明确拥有目标且没有其他 patch。创建、启停、移除外还需协调其他线程执行；MinHook 会冻结线程，但包装 gate 只防止重叠的包装操作，不保证回调线程安全或调用静止。移除会释放 trampoline，调用方须先使**所有**目标、detour、trampoline 调用静止，确保后续不会再使用旧 trampoline；否则可能崩溃。启停失败应检查状态并保留所有资源，不可假设复原。
- 不支持注入、跨进程地址、远程线程、DLL 注入，或 DllMain/loader lock 内安装和移除。没有将任意 xlang 闭包变成可安全从任意线程调用的 detour 的保证；仅接受由调用方管理 ABI、线程和生命周期的原生地址。平台安全策略、线程冻结失败、不可重定位指令等均可能使 hook 失败。没有覆盖并发压测、动态卸载、真实系统 API、CFG/CET 等安全策略。测试仅对自有 VirtualAlloc 测试机器码进行实际 patch、trampoline、恢复及独立 MinHook 共存，不等于对任意目标或生产场景的保证。

`test/coexist.c` 可用 GCC 结合未重命名的原版 MinHook 编译，验证一个独立 hook 未受扩展操作影响，详见 `TESTS.md`。
