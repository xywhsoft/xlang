# 从仓库重建 xlang-ls

适用于语言服务 0.147 至 0.177 和引擎前端 0.6.2。在仓库根目录运行以下命令。需要本地 Git 历史、Python 3.11 以上版本、GCC 和配套的 binutils。Windows GUI 还需要 PowerShell、windres 和成套的 XGE SDK。

复现原始 0.177 随包组合（Windows 旧文件名为 `xlang-ls.exe`）时，使用源码提交 `a48d32838` 和[支持行内提示的配套 XGE SDK](inlay-hints.md)。重新编译可能改变程序摘要。打包时使用本次构建记录的 SHA-256，按[当前交付说明](lsp-development.md#当前目标与随包版本)复测实际文件。

## 仅构建语言服务

Windows 和 Linux 使用同一入口。每次指定一个尚不存在的输出目录。并行数按机器可用内存选择，省略 `--jobs` 时使用一个编译进程。

```sh
python -B -X utf8 ide/tools/build_lsp_core.py --server --pinned-frontend --configuration Release --skip-tests --jobs 2 --output ide/build/Release/ls-0147
```

Linux 可将 `python` 换成 `python3`。成功后，输出目录包含 `xlangs.exe` 或 `xlang-ls`、静态分析核心、前端输入目录 `frontend-inputs` 和构建记录 `build-result.json`。这个命令只编译，保留现有 `release/`。

- 用 `--build-only` 替换 `--skip-tests` 可以编译并链接原生测试。去掉这两个选项会同时执行测试。完整原生测试还读取根目录 `test/cases/` 中的 25 个语言用例以及 `ide/tests/`。
- 已有经过校验的前端源码时，可将 `--pinned-frontend` 换为 `--frontend-root <目录>`。两个选项互斥。省略两者时仍校验本地源码，发现前端版本混用会停止。
- 单独检查源码恢复和错误处理可运行 `python -B -X utf8 ide/tools/test_native_pinned_frontend.py -v`。

## 分开构建和执行原生测试

需要保留构建产物、排查多个失败或在同一构建上复测时，用下面的命令。第二步需要已有的 `release/win_x64` 或 `release/linux_x64`。证据目录应位于构建和发行目录之外，每次执行使用新目录。

```sh
python -B -X utf8 ide/tools/build_lsp_core.py --server --pinned-frontend --configuration Release --build-only --jobs 2 --output ide/build/Release/ls-0148
python -B -X utf8 ide/tools/run_lsp_native_tests.py --build ide/build/Release/ls-0148 --output ide/build/Release/ls-0148-tests
```

工具核对编译输入、目标文件、静态库和程序的摘要，并将链接命令与程序清单逐项比对。每项测试通过发行目录内的临时程序副本运行，工作目录和临时文件按用例分开。执行后移除副本。测试退出码为零且输出包含完成标记才算通过。失败和超时会保留日志，其他用例继续执行。

查看证据目录中的 `result.json`，确认 `status` 为 `passed`、`runs` 条数与 `expected` 一致。可将该文件传给 `build_lsp_lifecycle_profile.py --native-acceptance` 复核构建身份。该记录只证明本次构建的原生测试结果，协议、IDE 和性能仍需单独验收。

## Windows 同时编译 IDE 候选

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File ide/tools/build.ps1 -Configuration Release -PinnedFrontend -CandidateOnly
```

默认使用 `ide/third_party/xge_sdk`。需要其他版本时，用 `-XgeSdkRoot` 指向与 GUI 源码匹配的整套 SDK。IDE 直接导入公共运行库 `xge.dll`。验证候选时，使用构建记录中匹配的 SDK DLL，避免混用已有安装中的 DLL。

在 `ide/build/Release/gui-candidate-build-inputs.json` 中读取 `languageServerPath` 和 `languageServerBuild.report`，可找到同次构建的服务和完整校验记录。GUI 候选为同目录中的 `xlang_ide.link.exe`。构建不会替换用户运行目录，也不会发布命令目录或资源。候选模式下不加 `-Tests`。已有独立服务可用 `-GuiOnly -LanguageServerPath <程序>` 替换 `-PinnedFrontend`。

去掉 `-CandidateOnly` 会进入原有的[发布流程](build-publication.md)，涉及命令目录、编译器、资源和程序替换。需另行核对运行库和 IDE 编辑回归。单次构建通过不能证明通过了性能验收。

## 输入来源和核对

在[双平台重建验收记录](../../dev/release-materials/provenance/lsp-pinned-frontend-20261213.json)中，Windows 候选通过 62 组协议和 19 项 GUI 检查，Linux 候选通过 61 组协议检查。Windows 完整构建还链接了 248 个原生测试程序，实际执行了其中 19 个。发布目录沿用此前的 0.147。

当前锁定的引擎提交为 `9ac7cb783acd1554af8a6dd49c73af2eee1743ed`。可先运行 `git cat-file -e "9ac7cb783acd1554af8a6dd49c73af2eee1743ed^{commit}"` 检查本地是否有该提交。浅克隆或缺少对象时，先补齐这段历史，或使用上面的显式前端目录。构建脚本不会切换分支、重置工作区或主动下载引擎。

[恢复工具](../tools/native_pinned_frontend.py) 从该提交读取 466 个编译器和 XRT 文件，以及同一提交中 `dev/release-materials/sources/lsp-current-async-frontend-20261103/frontend/release/include/` 的 6 个 SDK 头文件。生成的 SDK 不随运行目录纳入 Git。工具只在临时目录中应用[头文件差异](../tools/native_current_currency_sdk.patch)，更新 `xl.h`、`xl_version.h`、`xrt_decl.h` 和 `xruntime_decl.h`。

工具先校验补丁，再按[前端清单](../tools/native_current_currency_pins_20261202.json)及其父清单逐文件校验全部 472 个输入。构建结束时再次核对源码和工具链。检查 `build-result.json` 中的 `status`、`frontendMaterials.engineSourceRevision`、`frontendMaterials.sdkPatchSha256`、`inputs` 和 `outputs`。源码哈希一致只说明输入可复现，编译器版本、路径和链接时间戳仍可能改变二进制哈希。

更新前端时应同时审查解析器、AST、语义、IR、XRT 和 SDK 的变化。重新生成头文件差异时，将旧版和已审核的新版六个头文件按 LF 分别放入 `orig/` 和 `now/`，用 `git -c core.autocrlf=false diff --no-index --minimal --unified=0 orig now` 生成原始差异。同步维护清单、补丁哈希和两平台的回归记录。不要用当前工作区哈希直接覆盖校验清单。
