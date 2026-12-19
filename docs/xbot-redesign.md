# xbot 设备自动化与图色设计（实施中）

## 目标与边界

xbot 以设备截图、输入和本地视觉分析为核心。首批设备为 Windows 桌面、Windows 窗口和 Android ADB。公开命名尽量沿用 Python `cyou.py`（`UseDesktop`、`UseWindow`、`Snapshot`、`Click`、`FindImage`、`OCR` 等）。既有 Python 是行为参考，不是要求逐行移植或保留隐式全局副作用。

移除 XFeat、DINO 和通用 LLM 实现；VLX 是显式启用的在线语义定位，用户提供密钥，不内置凭据。图色和本地找图自研，不依赖 OP 或 OpenCV。Windows 所需窗口、输入和截图核心吸收 OP 的相关实现或其设计，不以 OP 包作为运行依赖。OCR 暂复用 RapidOCR；现有 RapidOCR 自身间接依赖 OpenCV 和 ONNX Runtime，属于有意保留的阶段性限制，并不代表 OCR 已去除 OpenCV。

本文件描述目标合同与尚在实施的部分；实现和验收进度以 `lib/bindings/xbot/README.md` 及各测试为准，不将设计目标冒充完成能力。源码放在受版本管理的 `lib/bindings/`；`release/` 是独立交付产物，不作为源码真相。

## 现有包与浏览器扩展

本机 Windows x64 的 `release/win_x64/extlibs/` 和 `lib/bindings/` 中，两个 `xbot` 清单都标为 0.1.0，导出的接口不同。核对功能时请同时检查实际解析的包路径和清单中的源码列表。

| 范围 | 已有功能 | 限制 |
|---|---|---|
| 本机发布包 `xbot` | `XBOT_VERSION`、`OpResult`、`Size`、`Pixel`、`Ratio` | 清单只加载 `src/xbot_core_types.xl`，默认导入无法获取 `AutomationDevice` 和 `Image` |
| 本机发布包 `xbot.agent` | 工具定义、注册和调用、权限策略、工作区、JSONL 记录。内置文件工具支持列目录、读取、写入、查看元数据、建目录和删除 | [离线示例](../examples/learn/extlibs/xbot-agent/01_register_a_tool_and_read_its_schema.xl)使用独立工具包 |
| [候选 xbot 设备层](../lib/bindings/xbot/src/device.xl) | Windows 桌面、窗口、实验性 DXGI 截图，Android ADB 截图与输入。统一入口有 `Snapshot`、`Click`、`Key`、`Text` | 各设备支持的操作不同。后台消息提交成功不保证目标已处理。DXGI 仅用于捕获 |
| [候选 xbot 图像层](../lib/bindings/xbot/src/image.xl) | RGBA 图像、RGB/HSV 取色、区域统计、直方图、二值掩码、多模板匹配、有限多尺度查找和重叠抑制 | 枚举搜索受计算预算约束，真实素材准确率待验收 |
| [xbot.hash](../lib/bindings/xbot.hash/README.md) 和 [xbot.ocr](../lib/bindings/xbot.ocr/README.md) | 感知哈希与相似度，RapidOCR 图片识别、文字框和区域过滤 | 各自独立导入。区域过滤只筛选已有结果 |
| [xbot.ocr.memory](../lib/bindings/xbot.ocr.memory/README.md) | Windows 内存 OCR，支持 `ximage.RGBImage` 与 `xbot.DeviceFrame`，可平移识别框坐标 | 实验性实现，需要指定 ONNX Runtime、模型和字典 |
| [xbot.vlx](../lib/bindings/xbot.vlx/README.md) | 构造视觉定位请求、显式调用 HTTPS 服务、解析并换算返回框 | 本次仅核对离线请求和响应，未调用真实服务 |

后四个独立视觉包属于候选源码。[xbot.capture](xbot-capture-hooks.md) 目前只有独立的原生实验和测试，没有可导入的 xlang 包。[延期区](../dev/deferred/xbot.full/README.md) 的历史完整栈不计入现有接口。

复核时，默认环境运行发布包的 `xbot_test.xl` 和前三个 `xbot.agent` 课例。验证候选源码时，在仓库根目录将 `XLANG_PACKAGE_PATH` 指向 `lib/bindings` 的绝对路径，使用 `release/win_x64/xl.exe run`。本机已通过[离线检查脚本](../tools/check_xbot_redesign.py)列出的七个 xlang 用例、[OCR 离线查字](../lib/bindings/xbot.ocr/test/offline.xl)、[固定图片推理](../lib/bindings/xbot.ocr/test/real_inference.xl)和[内存帧推理](../lib/bindings/xbot.ocr.memory/test/frame.xl)。固定图片的环境变量设置见 [OCR 检查脚本](../lib/bindings/xbot.ocr/test/check.ps1)。基础类型、图像、设备和网页回调适配另通过独立编译运行，未覆盖 Android 真机、真实 GPU 捕获或在线服务。

**浏览器自动化归入 [xbot.web](xbot-web-design.md)。** [xcdp](../lib/bindings/xcdp/README.md) 独立提供协议通信，[xbot.web](../lib/bindings/xbot.web/README.md) 实现页面对象。候选 `xbot` 使用 `UseWeb(page)` 接入统一的 `AutomationDevice`，可读取网页视口图像和区域，点击、按键与输入文字。关闭绑定后页面仍由创建方持有。[离线后端](../lib/bindings/xbot/test/web_device_test.xl)与[真实页面](../lib/bindings/xbot.web/test/device.xl)分别验证绑定和 CDP 操作。

## 设备、帧与坐标

设备对象拥有自己的连接和后端资源；关闭应明确且重复关闭安全。截图产生确定的固定帧，图色算法操作该帧；操作设备不会修改已有帧。设备局部坐标和区域局部坐标必须明确区分。矩形按左上包含、右下不包含的 `[x,x+w) × [y,y+h)` 计算；尺寸、stride、缓冲区长度和整数运算必须验证。设备输入结果未知时不得自动重放可能非幂等的点击、输入、安装等操作。Windows 多屏、DPI、窗口遮挡和最小化、ADB 旋转与断连按能力及平台单独验收。

## 图色合同

公开 RGB 颜色按 `0xRRGGBB` 解释；内部图像格式、步长和 Alpha 必须明确。HSV 色相以角度 `[0,360)` 表示，饱和度和 V 为 `[0,1]`；无有效色相应明确表达。区域色相采用环形均值且排除不可靠像素；亮度明确为 Rec.709 加权亮度，不与 HSV V 混同。直方图参数、区间、归一化和比较方法需固定；直方图不表达空间布局。

## 本地找图合同

提供普通彩色、灰度、二值固定尺寸及有限范围多尺度二值找图。查找区域、透明/有效 mask、阈值、单/多结果、结果数上限、参考点排序与结果去重为显式参数；没有匹配是正常空结果，输入非法或资源不足是明确错误。不同算法分数不能混用。普通/灰度逐像素容差与有效像素通过率分开定义；二值评分采用有效区域内前景交集的 precision、recall 和 F1，不把大面积背景匹配误算为前景相似。

多尺度搜索是有限范围内的模板尺度枚举，返回实际尺度；预处理、候选预算、去重、插值与小目标行为必须可复验，不声称对任意缩放、旋转、透视或遮挡不变。粗筛不应无提示地漏掉满足合同的匹配。需要用真实图像评估误报、召回和耗时，单一固定合成样本不能代表实际效果。

## OCR 与 VLX

OCR 按固定帧调用 RapidOCR，保留无文字与失败的区别，区域过滤与裁剪识别需区分并正确映射坐标。VLX 仅显式调用才上传截图，要求 HTTPS 和调用方密钥；密钥、请求正文、截图不写日志。结构化框按实际上传图片尺寸映射到源坐标，协议错误不能伪装成未找到。非幂等付费请求的网络超时不得盲目重试。

## 交付与验证

新增包与源码需通过 xlang 真正的包解析、check、JIT/AOT 测试，原生接口需独立 C 测试和失败路径覆盖。设备真机、窗口后端和在线 VLX 各自独立验证；没有设备或凭据时仅报告离线范围。不得修改用户已有工作或将 `release/` 强行纳入 Git。
