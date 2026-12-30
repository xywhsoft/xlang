# XGE 与 XUI 同步记录 · 2026-12-31

xlang 本地运行目录 `release/win_x64` 使用 XGE 3.0.0 的 `3aa84781`，上一版为 `3da627a4`。本次更新包括 IDE 及七套原生扩展包。代码与小型验收记录分批提交，运行文件保留在本地。详见[交付清单](../dev/release-materials/provenance/xge-xui-3aa84781-20261231.json)。

## 运行库与接口

XGE 和 xlang 使用同一份 XRT 主线提交 `6c39a9ab`。IDE 采用 XGE 的标准 SDK，`xge.dll` 提供 XRT 实现，保留 XGE 引入的 BBRE 修复。扩展包构建时仅将引擎源码中的 `extlibs/xrt/xrt.h` 换为 xlang 的当前单头文件，保留本地 DER 补丁。两边的 XRT 公共声明一致。编译器、语言服务器和已有用户设置均不在替换范围内。

XGE 的 8 个公共头文件未变。更新存储生命周期审查中 108 项实现依赖的指纹，并复核列表控件两个设置函数委托内部实现后的返回值。新增的 [ListView 用例](../test/cases/xui_controls_sync.xl) 覆盖设置、读回、拒绝非法高度及失败后保持原值。1,440 项审查检查通过，隔离重生成后 9 组声明均保留。生成结果有顺序或文本差异，未覆盖现有绑定源码。

## 验收范围

| 交付项 | 运行或核对结果 |
| --- | --- |
| Windows x64 IDE | 核对 SDK 清单中 520 个文件，确认 DLL 的 7,004 个导出名称不变，重新链接 Release GUI。验证隐藏启动、命令搜索、表单生成和预览、属性往返及输入。 |
| Windows x64 默认和 Debug 扩展包 | 两种配置均保留 3D。XUI 控件在 JIT、动态链接和静态链接下通过，Debug 能力检查覆盖相同三条路径。默认配置另验 SDK、后端、3D 摄像机和碰撞。 |
| Clang Windows x64 | 使用安装后的包构建并运行 [graphics.xl](../test/cross/graphics.xl)。 |
| Clang Linux x64 | 交叉链接并核对 ELF x86-64 格式。 |
| Clang Android arm64 | 交叉链接并核对 ELF AArch64 与 `ANativeActivity_onCreate` 入口。 |

七套原生交付配置合计核对 3,232 个文件。IDE 启动和输入测试中出现了 libpng 的 iCCP 颜色配置警告，未阻止渲染或测试完成。

三套 Clang 目标包沿用各自原有的功能配置，未开启 3D。Linux 和 Android 未在目标设备上运行。符号比较覆盖原生文件中以 `xge`、`xui`、`xnative` 开头的已定义外部符号或 DLL 导出，用于检查旧符号是否缺失。该检查不验证所有接口的运行行为。
