# Sciter 2.45.0 的无窗口 D3D11 纹理

[标准版位图接口](../lib/bindings/sciter/src/bitmap.xl)可在 Windows 请求
`SL_TARGET_DX11_TEXTURE`。[冷库警示带](../lib/bindings/sciter/examples/cold_display.xl)
用区域读回更新小屏。普通内存位图保留原有调用方式。经典版 `Window` 的 DirectX 接口独立。

标准版 SDK 在 WARP 上连续更换两个设备时，第二次创建、设置尺寸和加载均成功，
绘制返回 0。复用同一设备的连续绘制和穿插内存位图的绘制成功。因此绑定按引擎保留
设备，拒绝切换驱动和跨线程复用，每个视图保有独立的纹理。测试只覆盖软件设备。
经典版的 GDI、WARP、D2D、SKIA 和 AUTO 五种图层各尝试透明和不透明模式，
本机锁定的 Windows 引擎在十次独立进程中均拒绝 `SXM_CREATE`。经典版无窗口
接口、OpenGL 和硬件驱动均未据此验收。

# Sciter 2.44.0 的 GTK 子控件

[子控件接口](../lib/bindings/sciter/native/sciter_gtk.inc)调用经典版 Linux 专有的
`SciterCreateWidget`。[补货看板](../lib/bindings/sciter/examples/reorder_tile.xl)
演示如何构造面板和更新内容。[GTK 宿主测试](../lib/bindings/sciter/test/gtk_widget.cpp)
检查控件重新装入、宿主和控件分别先关闭、额外引用、DOM 失效和宿主事件循环。

Windows 两个引擎的可用表项和编译引用数量与下表一致。绑定导出 302 个函数，
其中 301 个由 xlang 声明，另保留 `xl_sciter_run`。Windows 只验证 GTK 入口拒绝创建。
适配器和宿主测试已交叉编译为 Linux x64 目标文件。Linux 图形会话的结果另行记录。

# Sciter 2.43.1 接口表复核

[Windows 编译记录](../dev/release-materials/provenance/extlib-api-parity-sciter-compiler-references-20261228.json)按 ABI 9、ABI 10 分别编译适配器，再与[双端运行时探针](../dev/release-materials/provenance/extlib-api-parity-sciter-styles-20261228.json)对照。检查覆盖主表、图形表和请求表。

| 引擎 | 主表 | 图形表 | 请求表 | 合计 |
| --- | ---: | ---: | ---: | ---: |
| Windows 经典版 | 174 / 177 | 70 / 70 | 28 / 28 | 272 / 275 |
| Windows 标准版 | 172 / 174 | 72 / 72 | 29 / 29 | 273 / 275 |

分母是探针读取到非空地址的项数。分子是其中在 GCC 中间表示里找到成员读取或成员指针模板实例的项数。同一项只计算一次。标准引擎的 `SciterProc` 和 `SciterGetViewExpando` 可见引用，但地址为空，已排除在分母之外。

`mentioned` 沿用源码标识符检查，共享文件可能含有两个分支。启用 `--compile-references` 后，`compilerReferences.tables` 还会列出 `memberRead`、`templateArgument`、`noReference`。读取函数指针做空值判断也会产生引用。报告不能证明每条调用都执行过，或每个返回值都有对应的 xlang 行为。

## 需要分别处理的接口

- 两套 `sciter-x-dom.h` 用 `void *` 接收 `SciterGetObject` 和 `SciterGetElementNamespace` 的输出，注释指定旧的 `tiscript::value`。配套 SDK 没有提供该类型和脚本执行期间的保活设施。读取普通扩展对象的 `SciterGetExpando` 使用另一种 `VALUE` 类型，不能据此推断前两个函数的所有权。
- 经典版主表的 `SciterProcX` 有地址。当前位图消息使用标准版 ABI 10，经典版尺寸及绘制消息的结构不同。
- Linux 经典版的 `SciterCreateWidget` 在 2.43.1 的运行时探针中有地址，在适配器源码中没有匹配的引用。这里没有重新编译 Linux 引擎。

## 复核方法

使用 [check_sciter_api.py](../tools/check_sciter_api.py) 和匹配的头文件、动态库。先按工具说明用 `--generate` 生成两份 C++17 探针，分别在对应平台的图形会话中运行，得到 `legacy.txt` 和 `standard.txt`。下例在 Windows 的仓库根目录使用 PowerShell。变量分别指向包含两套 SDK 的目录、候选适配器 DLL、探针输出目录和 xlang 运行时头文件目录。

```powershell
python tools/check_sciter_api.py --sdk $sdk --runtime $dll --measure $probes `
    --compile-references $runtimeInclude --output compiler-api.json
python -m unittest tools.test_check_sciter_api
```

编译检查使用 GCC 的 GIMPLE 输出。本次 Windows 检查使用 GCC 15.2.0。编译器输出格式改变时，请先核对各表中的遗漏项和模板参数。临时目标文件和编译转储均不随运行包分发。
