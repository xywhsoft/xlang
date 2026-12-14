# XGE 与 XUI 本地同步验收

2026 年 12 月 15 日，Windows x64 与 Linux x64 的 XGE、3D、XUI、Document 和 Document UI 已安装到各自的 `release/` 子目录。[交付清单](../dev/release-materials/provenance/xge-xui-68ed1e1e-20261215.json)记录各包哈希、ABI、运行依赖、命令目录、复测结果和回退位置。本次没有线上发布。

## 基准和范围

采用 XGE 本地 master `68ed1e1e`。最终复核时远端 master 仍为 `014cefc7`。本地三个提交分别加入 CodeEdit 行内提示与可见行查询、同步 XRT、补齐桌面运行时模块。与 Windows IDE 公共 `xge.dll` 相同，构建包含工作区已有的粒子加载适配。Windows 扩展构建副本另外引入了 Win32 COM 所需的 `objbase.h`。没有修改上游仓库。

| 平台 | 动态和静态配置 | 已安装复测 |
| --- | --- | --- |
| Windows x64 | 默认、Debug | 每项均通过 JIT、动态与静态 AOT。默认自动链接选择静态库 |
| Linux x64 | 默认、Debug、EGL | 同上。WSL Ubuntu 下使用 Xvfb 和软件渲染，EGL 另测无窗口离屏绘制 |

两端各完成 56 项代表范例检查、9 个游戏的 36 项检查和 57 个画廊场景。Linux 另通过 14 项 EGL 检查。公开头共解析 5,967 条函数声明，含条件编译分支。原差异清单的 14 个接口和此次新增的 2 个接口均已逐项核对 xlang 声明、十份原生产物和桌面 DLL 的符号。

动态包从宿主解析 XRT，静态包直接引用语言运行时。IDE 公共 DLL 自带匹配的 XRT。保留了两端编译器 SDK 原有的 XRT 头。Linux 的 `xrt_decl.h` 与此次原生源码中的声明头仅有数值格式化功能宏检查差异，函数声明一致。

## 复测入口

在仓库根目录执行以下 PowerShell 命令。C 对照测试使用 MinGW GCC 与仓库里的桌面 SDK，测试程序写到临时目录。xlang 程序使用已安装的扩展包。

```powershell
$sdk = (Resolve-Path release/win_x64).Path
$env:Path = "$sdk;" + $env:Path
$env:XUI_EXAMPLE_FONT = "$sdk/data/fonts/Consolas-with-Yahei_Nerd_Font.ttf"
gcc -O1 -DXGE_DLL -DXUI_DLL -DXGE_DEBUGMODE=0 -Iide/third_party/xge_sdk -Iide/third_party/xge_sdk/extlibs/xrt test/xui_xge_sdk_sync.c ide/third_party/xge_sdk/xge.lib -o "$env:TEMP/xui-sync.exe"
& "$env:TEMP/xui-sync.exe"
& "$sdk/xl.exe" run test/cases/xui_xge_sdk_sync.xl
& "$sdk/xl.exe" run test/cases/xui_xge_backend_sync.xl
& "$sdk/xl.exe" build test/cases/xui_xge_sdk_sync.xl --native-linkage static --gc-sections -o "$env:TEMP/xui-static.exe"
& "$env:TEMP/xui-static.exe"
```

Linux 从仓库根目录执行 `xvfb-run -a release/linux_x64/xl run test/cases/xui_xge_sdk_sync.xl`。后端测试可通过 `XUI_EXAMPLE_FONT` 指定 TTF 文件。两类程序的成功标记分别为 `XUI_XGE_SDK_SYNC_OK` 和 `XUI_XGE_BACKEND_OK`。

- [C 对照](../test/xui_xge_sdk_sync.c)和 [xlang 测试](../test/cases/xui_xge_sdk_sync.xl)核对翻译 ID、布局和表格合并。传入空列表会停用合并回调，调用 `clearMergeSpans()` 会恢复回调。还覆盖裁剪、重叠优先级、模型刷新与失败回滚。
- [后端测试](../test/cases/xui_xge_backend_sync.xl)检查 SVG 长度、终端滚动、默认 XGE 上下文、字体、表面绘制和资源释放。
- [CodeEdit 示例](../lib/bindings/xui/examples/codeedit.xl)展示行内提示。[接口说明](../lib/bindings/xui/README.md)说明文档版本、UTF-8 偏移、可见行区间与缓冲区容量。

## IDE 和验收边界

Windows 使用 `xlang_ide.exe`、`xlangs.exe` 和公共 `xge.dll`。首次 F5 遇到输入变更保护，第二次程序成功但诊断等待超时。随后在全新项目中验证了代码生成、静态链接、运行回调、独立预览和正常退出。最后一次使用当前编译器复测，程序输出 `FORM_F5_NATIVE_CODE_EDIT`。语言服务的四组行内提示检查和原生 CodeEdit 的折叠、折行、滚动、隐藏状态及生命周期测试均通过。

IDE 帮助目录含 25,205 条命令、163 篇文档和 700 份源码快照。已验证安装的编译器三件套哈希、公开 API、扩展输入和源码快照。严格发布检查 `ide/tools/check_catalog_coverage.py` 还要求 Git 中的编译器源码完全匹配基准提交。现场存在并行源码修改，这项检查未通过。完整发布前需要在匹配的编译器源码上重新验收。

## 回退

交付清单中的 `rollback.filePlan` 列出 94 项替换。恢复前逐项核对当前文件的 `to` 哈希和备份的 `from` 哈希，遇到并行修改时保留现场。将匹配的备份按原相对路径恢复到 `release/`。帮助的两次更新各有事务记录，按逆序恢复 `commands.json` 与 `catalog-sources` 配对副本。编译器与 IDE 的并行更新不在这份回退清单内。
