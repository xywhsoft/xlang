# COM Windows x64 验收

固定发布宿主上的原始数组投影复现先通过 JIT/AOT。扩展包继续使用公开只读接口，
不解释编译器内部表示。API、ABI 和 IDE 命令目录不变。

包内修复：只有原派发方式找不到成员时才改用方法派发，不重新执行已抛出异常的调用。
`invoke_out` 或 SAFEARRAY 组装失败只返回错误，释放拆包时已经取得而未交付的
COM 引用；不回滚服务端已经执行的操作。C 测试对受控分配逐个注入失败，验证对象
引用数和下一次调用；XLang 测试用夹具记录发生异常的调用次数。

Windows 命令：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File release/win_x64/extlibs/com/test/check.ps1 -RealServer
```

32 个进程阶段、8 个独立 XLang 程序通过。包括 GCC 严格头文件与 C 测试、双语范例
输出对照、真实 `Scripting.Dictionary`，以及 C/XLang 句柄释放、UTF-8、命名参数和
输出参数等边界。33 项输入指纹在门禁前后未变。COM 不支持 Linux/macOS；不承诺
任意接口和事件接收器，也不自动跨 apartment 封送。

`release/` 不进入 Git；`package.patch` 相对于 `release/win_x64/extlibs/com`，
用 `git -c core.autocrlf=false apply --check --unidiff-zero --directory=<包目录> <补丁>`
核对基线。完整 ZIP 的字节已做往返核对，路径和 SHA-256 见
[发布证据](../../../release-materials/provenance/com-extension-runtime-20261203.json)。
