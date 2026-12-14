# xbot.ocr.memory（实验性 Windows 内存 OCR）

`MemoryOCR` 使用显式 ONNX Runtime DLL、PP-OCRv4 检测/识别模型、PP-OCRv2 分类模型和 6625 类字典，基于 stb 缩放、ximage、自研检测后处理与 ONNX Runtime C API；该包不依赖旧 `rapidocr` 或 OpenCV。`Image` 接收 ximage.RGBImage，`Frame` 接收 xbot.DeviceFrame、将 RGBA 与指定背景合成，并把识别框由局部坐标平移至帧坐标；不写入截图或中间图像。

```xlang
import xbot.ocr.memory
// 路径由调用方配置；示例省略平台部署细节。
auto engine = xbot.ocr.memory.MemoryOCR(dllPath, detPath, clsPath, recPath, dictPath)
try
    auto result = engine.Frame(frame)
    println(result.text)
finally
    engine.Close()
end
```

引擎串行使用，不可并发或并发关闭；`Close` 可重复调用，调用者必须保证正常和异常路径均关闭。`MemoryOCR` 是可共享引用，不能在任一别名释放后继续调用其他别名；无自动终结器。结果为独立拥有的 `xbot.ocr.memory.OCRResult`，框为四点的轴对齐外接矩形。默认白色背景，可指定 `Frame(frame, 0xRRGGBB)`。显式模型名和输出 ABI 固定，并非通用 OCR 后端。检测阈值、图像限制和分类阈值暂不可配置。检测输出最多 256 框、帧 RGB 不大于 64 MiB，其他工作量边界见源码。检测算法使用分量均值评分而不是旧版矩形区域评分；resize、字典空格等也与旧版有差异，不能声称结果等价。

在本机 Windows 的固定图片与模拟 DeviceFrame 上，真实三模型 JIT/AOT 验证识别 `HELLO 123`、空白图、负帧偏移、缺 DLL 与关闭后调用。固定图片不是设备截屏，尚未验收真实设备、倾斜/多框/Unicode/透明截图、资源失败及旧 OpenCV 逐项对照。依赖 `onnx.memory` 的上游头来源和许可尚待完整核验，不作为发布版本。
