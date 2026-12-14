# ONNX 内存推理探针（未完成、不可发布）

这是为 xbot 纯内存 OCR 调研的 Windows x64 C 探针，不是公开 xlang 扩展。它使用用户本机 `D:/GIT/auto_test_ide/lib/xllm/dev/v1/lib/` 提供的 ONNX Runtime C API 24 头文件，经 `LoadLibraryW` 加载调用方指定的 ONNX Runtime DLL；不调用 opencv 或 onnxruntime_xlang 的私有 tensor 句柄。输入 float32 被 XRT 复制并对齐，保持到 OrtValue 释放后才释放；输出复制到调用方缓冲。使用本机 1.24.1 和现有方向分类模型，GCC、xlang C JIT/AOT 的零输入探针，以及 RGB→NCHW→真实分类模型的 xlang C JIT/AOT 组合测试通过。

会话由调用者独占，禁止与推理或关闭并发；`xort_open_ex`/`xort_run_ex` 将错误写入调用方缓冲，后者返回 float32 输出形状和元素数，容量不足返回 -2。每次重试会重新推理。测试覆盖无效 DLL、模型、输入名、输入大小以及输出容量；不足以覆盖分配失败和资源故障。组合测试仅验证 C 层交接，不是完整 OCR。此探针仍缺多个输入输出、xlang 扩展集成及 RapidOCR 检测和识别流程；不能作为生产接口，无法声称已完成帧 OCR。DLL、模型均由调用者明确指定；未测试其他版本/平台。`vendor/` 头的版权声明保留在文件头，但源头仅为本机副本，正式发布前需核对上游版本与完整许可/来源；不能把本机路径当作发行合同。源码不会写入图像文件。
