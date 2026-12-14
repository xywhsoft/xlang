# xbot.ocr（可选源码包）

依赖 `rapidocr` 0.1.0 / ABI 1；该包当前间接依赖 OpenCV 和 ONNX Runtime。独立导入本包才引入 OCR 依赖；不修改基础 xbot。实际运行还需要匹配的运行时、原生依赖和 RapidOCR 默认模型及字典。

```xlang
import xbot.ocr

xbot.ocr.OCRResult result = xbot.ocr.OCRImage("picture.png")
array<xbot.ocr.OCRBox> boxes = result.boxes
for box in boxes
    println(box.text)
    println(box.score)
end
```

`OCRResult.text` 是 RapidOCR 的完整文本，`boxes` 中每项有 `text`、识别 `score` 和浮点像素坐标 `x`, `y`, `width`, `height`。框是原四点框的轴对齐外接矩形，不是四边形。条目由 RapidOCR `to_ocr_json(0.0)` 转换，丢弃空文字，分数阈值为零；默认 RapidOCR 推理本身可能已按其阈值过滤。空白图成功返回空文本及空数组。模型不可用、打开图片或推理失败抛 `RuntimeError`；包含 NUL 的路径由 RapidOCR 抛 `ValueError`，其余依赖异常也会传播。每次调用创建引擎，调用结束或异常时释放引擎和输出；结果不依赖其句柄。调用方不需要 release。此接口未提供模型路径/引擎复用配置。

`result.FindText(query, minScore=0.0)` 在已有结果的每个框内按大小写敏感的子串查找，不跨框拼接，按原 OCR 顺序返回全部框；空查询或阈值不在 [0,1] 抛 `ValueError`。`result.FindTextInRegion(query, x, y, width, height, minScore=0.0)` 在相同结果上进一步按正面积相交过滤，区域为非负、整数坐标的半开矩形；仅过滤已有结果，**不裁剪或重新识别**，返回坐标仍是源图片坐标。负坐标、非正尺寸及超出 C int 的各个区域参数报错。返回数组独立，元素是原结果的框，不应假定修改元素后原结果不变。

`result.Translate(dx, dy)` 创建独立结果，按整数偏移平移所有框，不改变原结果；适合将局部结果映射到帧坐标系，但它本身不执行识别或读取设备帧。

## 固定帧集成缺口

本包的旧接口**尚不能对 xbot.Image 或 AutomationDevice 帧执行 OCR**；实验性的独立包 `xbot.ocr.memory` 已提供 DeviceFrame 内存入口，但尚未完成真实设备与多场景验收；`OCRImage` 只接受路径，切勿将本包查字方法描述为设备集成。`xbot.Image` 现在可通过 `CopyRgba` 获取独立像素副本、通过 `Stride` 获取行步长；`ximage.FromRgba` 支持在内存中显式合成背景并转 RGB。截图函数返回拥有型、独立的 Image。实查现有 RapidOCR `RapidOCREngine.op_call` 及 native `rapidocr_call_native` 均仅接收路径，其 xlang 后备流水线以 `opencv.imread_flags` 开始；现有 OpenCV 绑定也无从缓冲区构造图像或解码入口。因而当前公开 API 没有安全、直接的无临时文件帧 OCR 路径。

未通过逐像素生成文件绕过这一缺口：截图可能敏感，XRT `xrtFileTemp` 排他创建虽可避免名称抢占，但 Windows ACL 继承父目录，且 RapidOCR 按路径另行打开；安全父目录、名称替换/并发、异常时 `xrtFileDeleteOpen`/关闭及清理失败报告、进程异常退出残留均须明确设计和验证。用户已明确禁止截图落盘；不得以文件方案绕过；实验性内存核心的能力和限制见 `xbot.ocr.memory/README.md`。

## 内存识别原型（尚未接入公开 API）

内存检测、分类、识别与帧入口已转移至独立的实验性 `xbot.ocr.memory` 包；请查阅该包 README 和测试结果。旧 `OCRImage` 保持原样，仍依赖 OpenCV。

## Windows 验证

从仓库根运行：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File lib/bindings/xbot.ocr/test/check.ps1
```

脚本以 `XLANG_PACKAGE_PATH=<repo>\lib\bindings;<runtime>\extlibs` 解析命名包，对离线查字测试和真实模型测试分别 check、JIT 和 AOT；使用 `test/fixtures/` 内固定的 HELLO 123 和空白 PNG，临时可执行文件完成后删除。固定图片由本目录 `make_fixtures.ps1` 在 Windows 上绘制，生成脚本仅用于记录来源，不在测试运行时重绘。默认 runtime 为 `release/win_x64`；可通过 `-Runtime <path>` 指向匹配安装。AOT 测试从 runtime 目录启动，因为此版本 RapidOCR 根据进程位置或当前目录查找 `extlibs/rapidocr`，`XLANG_PACKAGE_PATH` 本身不配置运行时模型路径。必须保留相应模型及后端。真实识别受模型、字体及平台影响；此脚本仅验证所使用的 Windows 环境，不代表跨平台或识别精度保证。
