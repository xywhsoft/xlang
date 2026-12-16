# Windows x64 可选 C 语言服务

在仓库根目录运行以下命令，使用现有的 xlang 语言服务构建启用 cpp_ls 的 IDE。

```powershell
.\ide\build.bat -Configuration Release -GuiOnly -EnableCLsp -LanguageServerPath .\release\win_x64\xlangs.exe -ReleaseDirectory .\release\win_x64
```

- `-EnableCLsp` 为所有 IDE 模块统一设置 `XIDE_ENABLE_C_LSP=1`。默认仍为 0。切换开关时重新构建整个 IDE。
- 关闭时不显示 C 语言服务器菜单和分析配置。C 和 xlang 仍可编辑、编译运行，xlang 语义服务照常工作。项目中的 `cAnalysis` 字段继续保留。旧的个人 `toolchain.cServer` 偏好在关闭功能的构建中被忽略，并在下次保存设置时移除。
- 构建脚本优先复用校验通过的本机服务程序，缺失时获取 [cpp_ls 0.6.1](https://github.com/CppCXY/cpp_ls/releases/tag/0.6.1) 的 `cpp_ls-win32-x64.zip`。离线构建可添加 `-CppLsArchive <本地文件路径>`。`-CandidateOnly` 只生成候选，不会部署服务。
- [安装脚本](../tools/install_cpp_ls.py) 固定归档、程序与 MIT 许可证的 SHA-256。单独补齐本地文件可执行 `python -B ide/tools/install_cpp_ls.py --release release/win_x64`。这条命令不改变已编译的 IDE 功能开关。
- 保留 `data/cpp_ls/cpp_ls.exe`、`include/cpp_ls/`（来自仓库 `res/tcc/win64/x86_64/include/`）和 `notices/cpp_ls/LICENSE`。这三处属于更新器管理范围。请勿将工作区缓存、测试程序和下载归档放进发布目录。
- `tools/build_current.ps1 -EnableCLsp` 把开关写入构建报告，`package_current.py` 依此选取运行文件。手动调用 `tools/package.ps1` 时，为已启用的构建加上 `-WithCLsp`，关闭时省略。关闭的便携包排除 C 服务和专用头文件。
- 官方 Windows x64 服务程序依赖系统的 Visual C++ x64 运行库以及较新的系统 API，不能在 Windows 7 上运行。服务与 IDE 分进程，缺失服务时仍可使用基础编辑及 xlang 编译运行。

回归入口为 `ide/tools/test.ps1 -EnableCLsp`。测试覆盖 stdio、配置、并发草稿、单文件、项目、工作空间、SDK 成员补全、错误恢复和缺失服务。原生视图测试默认使用测试运行目录中的服务。详见 [C 语言服务](c-language-service.md)。
