# Clipboard 文件列表与 Windows 验收

文件路径仅在持有公开只读数组视图时读取，两遍处理后直接转码入
Windows 接管的 `CF_HDROP`。64 项固定输入的 XRT 临时分配 65→0；
仍有一次系统 `HGLOBAL` 分配。非法路径和未完成打包不会发布，
保持旧剪贴板。未改变 Win32 发布中途故障的非事务行为。

Windows x64 54 个阶段、11 个独立程序；C 用真实 `DragQueryFileW`
校验顺序、非 BMP 字符、头与双 NUL，XLang 原数组/类型化数组通过。
保留 BMP、图形快照、两组双语对照、26 条 C 原型和 FLS 用例。
隔离窗口站，不碰交互剪贴板；无 Linux/macOS 后端，也不承诺支持
任意第三方剪贴板格式。

`release/` 不进 Git。`package.patch` 相对于 `release/win_x64/extlibs/clipboard`。
用 `git -c core.autocrlf=false apply --check --unidiff-zero --directory=<包目录> <补丁>`
验证基线后应用。运行包内 `test/check.ps1`，需要 GCC 和同一发布 SDK。
恢复归档和验证证据见 `dev/release-materials/provenance/clipboard-extension-runtime-20261203.json`。
