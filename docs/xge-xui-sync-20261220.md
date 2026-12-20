# XGE 3da627a4 与 IDE 同步记录

2026 年 12 月 20 日，XGE 本地与远端 master 均为 `3da627a4`，版本号保持 3.0.0。已更新 `release/win_x64` 下的 IDE、默认和 Debug 扩展包及三套 Clang 目标包。[交付清单](../dev/release-materials/provenance/xge-xui-3da627a4-20261220.json)记录输入、安装哈希、测试和本机回退位置。未对外发布。

## 运行时

XGE 与 xlang 使用同一个 XRT 提交 `a0423366`。XGE 的版本还含有 `0c469848` 的正则搜索修复。IDE 使用原版 XGE 默认 SDK 和配套的 `xge.dll`。扩展构建在独立副本中使用 xlang 的 `lib/xrt/xrt.h`，与宿主运行时匹配。复核了 3,697 个文件，扩展副本仅此一处差异。没有改动 XGE 源仓库。

| 配置 | 实际验证 |
| --- | --- |
| Windows x64 默认 | JIT、动态 AOT 和静态 AOT 运行九控件用例。复测 SDK、绘制后端、3D 相机和碰撞。 |
| Windows x64 Debug | 三种运行方式均通过九控件用例和 `xgeDebug` 能力查询。 |
| Clang Windows x64 | 完成编译、链接和运行。 |
| Clang Linux x64、Android arm64 | 完成交叉编译、链接和 ELF 架构核对。未在目标设备上运行。 |

两套 Windows 静态包都按[静态打包说明](xge3-static-packages.md)处理 BigObj 和线程局部存储。已备份并移除旧安装中不再适用的自定义渲染代理文件。使用旧 `xui.Proxy` 的工程需要改用 XGE 绘制接口。

## 控件与 IDE

设计器增加环形进度、加载动画、快捷键输入、曲线编辑、树形表格、穿梭框、多选、树选择和差异视图。支持工具箱创建、属性编辑、预览、保存加载及生成 xlang 工厂调用。[API 清单](xge3-xui3-api-map.md)说明参数与生命周期。[九控件用例](../test/cases/xui_controls_sync.xl)在离屏窗口中运行。

已重编译 213 个 IDE 对象，核对 1,427 个输入。使用根目录 GUI 验证窗体预览和命令帮助，重新载入生成的窗体并用 JIT 执行。原生输入测试覆盖 C 和 xlang 编辑、中文输入法、撤销、删除及点击聚焦。

本次按[扩展目录刷新流程](../ide/docs/catalog-update.md)保留了现有编译器绑定。两份目录都通过扩展校验，核对了 734 份来源材料、公开签名和编译器哈希。全量校验 `check_catalog_coverage.py` 在源码一致性检查停止。现有编译器绑定为 `53d3584f`，此后仓库更新了 XRT 快照与 `src/cgen/xl6_ir_cgen_foreign_array.c`。本次未更换编译器或语言服务器。

Clang 指出上游 `xge_ime_win32_tsf.c` 中 `CreateDocumentMgr` 失败时可能在清理阶段读取尚未初始化的 `pContext`。普通输入法测试通过，未注入该 COM 初始化故障。
