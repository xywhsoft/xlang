# ximage 内存图像源码候选（实施中）

当前仅提供独立拥有的紧密 RGB8 图像、带步长输入复制、stb_image 内存/路径解码、stb_image_resize2 的线性缩放、180 度旋转与右侧补边。无 OpenCV 依赖；Decode 从编码数据读入，无临时图片文件。尺寸不超过 16384，紧密图像不超过 64 MiB。输出缓冲区为复制，不暴露可变借用。

`Perspective` 已提供 TL、TR、BR、BL 四点映射、双线性插值及非法几何拒绝；测试覆盖单位映射、中点、交叉四边形和缓冲边界。当前要求坐标全部位于源图内且目标宽高至少 2，边界外不支持。该算法尚未与 OpenCV 的裁剪结果对照或用于模型推理。

`TensorBytes` 提供 RGB/BGR HWC → 独立 float32 NCHW 字节，支持缩放和归一化；原生测试覆盖通道顺序、数值、非法参数及输出不变。C 层已验证生成的 Tensor 字节可交给 `onnx.memory` 运行真实分类模型；尚未与旧 OpenCV 张量做数值对照，也未接入 xlang OCR 流水线。

**不是完整 OCR 实现。** `FromRgba` 可在内存中将 RGBA 与显式背景色合成为 RGB；`xbot.Image.CopyRgba` 和 `Stride` 返回独立副本与原行步长。实验性 `xbot.ocr.memory` 已将 ximage 接入独立 ONNX 三模型管线和 DeviceFrame；尚未完成真实设备、多场景及旧结果对照验收。resizeLinear 与旧 OpenCV resize 的数值/识别率尚未对照，不能声称结果等价。当前部分高层像素循环尚未做性能验证。

从仓库根目录设置 `XLANG_PACKAGE_PATH=<repo>/lib/bindings`，运行 `release/win_x64/xl.exe run lib/bindings/ximage/test/image.xl`。测试依赖当前发行版 stb 包与固定资源；本机 Windows JIT/AOT 已验证，不代表其他平台及真实 OCR 通过。
