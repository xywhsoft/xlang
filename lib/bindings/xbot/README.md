# xbot 重设计源码候选（实施中）

设计合同见 [xbot 设计](../../../docs/xbot-redesign.md)。本目录维护源码候选，发布目录单独交付。当前包提供基础坐标类型、RGBA 图像解码、取色、模板匹配和统一设备对象，覆盖 Windows 桌面、窗口、DXGI、ADB 与浏览器页面。通过 [xbot.web](../xbot.web/README.md) 使用网页定位、输入和断言。OCR、VLX 等能力由可选子包提供，具体限制见下文。

## 当前公开图像接口

`Image(Buffer rgba, width, height, stride=0)` 复制 RGBA8；`LoadImage` / `DecodeImage` 使用 `stb_image` 解码，`GetColor` 返回 `0xRRGGBB`。`FindImage` 返回最佳单结果；`FindImages` 支持多模板、多结果、RGB 容差和单条 RGB 区间二值规则。`BinaryMask` 用 RGB/HSV 多规则生成二值源图，`BinaryTemplate` 独立二值化模板，可结合二值多尺度搜索。空前景模板不会命中。搜索使用穷举和最近邻缩放，有全局预算；大图可能返回预算错误。`FindImagesNms` 提供可配置 IoU 重叠抑制；普通 `FindImages` 只去除相同矩形。尚未进行轮廓匹配或真实素材识别率验收；少量性能试测不代表生产性能。

`Image.GetHue/GetSaturation/GetBrightness` 及 `GetRegionHSV/GetRegionHue/GetRegionSaturation/GetRegionBrightness` 已接入；对无有效色相 `GetHue/GetRegionHue` 返回 null，区域色相采用 S*V 加权，过滤 S/V<0.05，亮度范围 0–1。`Image.GetHistogram` 提供 RGB/Rec.709 灰度各 256 桶；`Histogram.Bin` 返回原始计数、`Compare` 按像素数归一化并计算直方图交集。HSV 直方图及其他比较算法尚未实现。

`UseDesktop()`、`UseWindow(hwnd)`、`UseAndroid(adbPath, serial, timeoutMs)` 返回拥有型设备句柄；可查询 Windows `Bounds`、截图 `CaptureRgba`、ADB `ScreenshotPng` 和基础输入，`Close` 可重复调用。`CaptureRegion(device, x, y, w, h)` 将 Windows 截图转成独立 `Image`，`AndroidFrame(device)` 对 ADB 截图解码；参数与状态见 `src/device.xl`。Windows 可用 `FindWindow(title, className, pid)`（严格、区分大小写的完整匹配，空条件跳过）、`UseWindow(hwnd)` 绑定；`CapturePrintRegion` 显式选择 PrintWindow，`MessageMouse/MessageKey/MessageText` 向绑定窗口异步投递消息。成功仅表示调用/消息已提交，不证明真实画面或目标已处理；PrintWindow 可能无限阻塞，后台消息可能被忽略。前台输入使用现有 `Mouse/WinKey`。截图不保证遮挡、最小化及 GPU 画面。`UseDxgi(adapter, output)` 实验性绑定指定输出，`DxgiBounds` 获取物理桌面矩形，`CaptureDxgiRegion` 返回区域 Image；仅支持未旋转的输出，超时或 GPU 忙时不返回旧帧，失效后需 `DxgiReset` 并重新确认输出。当前 readback 按 ROI 复用 staging 并在 GPU 忙时保留待发布帧；须用相同 ROI 重试，切换 ROI 前需 reset。真实 GPU 场景与性能尚未验收。xlang 截图失败通过异常传播，暂未公开超时与忙的结构化状态。D3D/WGL hook 尚未接入。ADB 原生底座通过 XRT 进程运行 adb，设备端动作超时后不自动重试；普通文本入口仅支持安全 ASCII，`TextUtf8(ime,text)` 要求调用方预先设置兼容输入法，发送前检查当前 IME，不安装或切换。没有完成真机验证。`xbot.ocr` 已独立接入 RapidOCR 并提供结果查字（当前间接依赖 OpenCV），`xbot.vlx.Locate` 显式接收用户 Key 并发送 HTTPS 图片请求，禁止重定向和重试；本地 HTTPS mock 已验证，真实服务尚未验收；`xbot.hash` 基于现有 `imagehash` 提供 aHash/dHash/pHash 和相似度。它们尚未与设备类的画面和找字流程集成。

## 浏览器设备

`UseWeb(page)` 把满足 `WebPageDevice` 协议的页面绑定为 `AutomationDevice`。网页设备的 `Kind()` 为 `XBOT_DEVICE_WEB`。已有的 `UseDesktop`、`UseWindow`、`UseAndroid` 和 `UseDxgi` 保留原调用方式。设备对象在 xlang 层选择后端，原生资源仍由内部的 `NativeDevice` 管理。更换候选包后需重新编译使用旧设备类型的应用。

- `Bounds()` 和 `Snapshot()` 使用视口左上角原点。网页后端默认截图期限为 15000 毫秒，DXGI 保留 100 毫秒。`CaptureRegion` 在独立截图上截取指定矩形。`DeviceFrame` 可以交给原有找图、取色与内存 OCR。
- `Click`、`Key` 和 `Text` 只允许模式 0。坐标超出视口、扩展键标记和空文本会被拒绝。输入失败不重放，不回退到桌面。网页设备需串行使用。
- `Close()` 只解除绑定，可以重复调用。页面、上下文和浏览器由创建方关闭。设备关闭前取得的图像仍可读。
- 其他页面宿主可通过 `WebCallbacks(...).bind()` 提供同步回调。参见[离线适配测试](test/web_device_test.xl)。仅使用本包无需安装 CDP 客户端或浏览器。

## 本机验证

`python tools/check_xbot_redesign.py` 在 Windows 上运行 xlang check/JIT/AOT 和原生离线测试；OCR 另运行其独立测试。也可从仓库根目录设置 `XLANG_PACKAGE_PATH=<repo>/lib/bindings`，逐项运行：

```
release/win_x64/xl.exe run lib/bindings/xbot/test/types_test.xl
release/win_x64/xl.exe run lib/bindings/xbot/test/image_api_test.xl
release/win_x64/xl.exe run lib/bindings/xbot/test/device_api_test.xl
release/win_x64/xl.exe run lib/bindings/xbot/test/web_device_test.xl
release/win_x64/xl.exe run lib/bindings/xbot.vlx/test/offline.xl
release/win_x64/xl.exe run lib/bindings/xbot.hash/test/hash_test.xl
powershell -NoProfile -ExecutionPolicy Bypass -File lib/bindings/xbot.ocr/test/check.ps1
```

图像测试使用运行时的 `stb_image` 与测试图片；OCR 测试使用当前 Windows 运行时的模型。原生图片测试需 C11 编译器及 math 库：`gcc -std=c11 -Wall -Wextra -Werror -pedantic lib/bindings/xbot/native/xbot_image.c lib/bindings/xbot/test/image_test.c -lm -o build/tmp/xbot-image-test.exe`。Windows 后端测试使用自建窗口验证枚举和后台消息，PrintWindow 通过确定性 stub 验证；不触碰用户正在使用的窗口。尚未验证真实目标窗口 PrintWindow 成像或跨进程消息响应。ADB 测试使用模拟进程，不接触真实设备。
