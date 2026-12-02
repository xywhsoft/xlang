# 用 ONNX Runtime 运行第一个模型

[返回扩展库路线](../README.md)

从 Windows x64 发行目录使用 `xl` 运行，需安装 `onnxruntime` 0.1.0（ABI 1）。各课在临时目录写出同一个 98 字节模型并在退出前清理。模型含一个 `Identity` 节点，读取 `samples` 后原样写到 `echo`，两端的形状都是 `[1,2]`，元素为 `float32`。[ONNX Identity 算子](https://onnx.ai/onnx/operators/onnx__Identity.html)

1. [查看模型声明](01_read_model_signature.xl)，从输入和输出的元数据中核对名字、元素类型和形状。
2. [传入非零浮点数据并执行推理](02_run_echo_model.xl)，按输出名取回实际结果并逐项核对。
3. [修正形状后重试](03_recover_from_wrong_shape.xl)，先确认运行返回错误，再用同一会话执行形状正确的请求。

例如从发行目录运行第二课。

```powershell
.\xl.exe run examples/learn/extlibs/onnxruntime/02_run_echo_model.xl
```

源码旁的 `echo_fixture.xl` 保存这个教学模型的字节。单独运行 AOT 程序时，在可执行文件所在目录下保持 `extlibs/onnxruntime/bin/` 的相对位置，放入发行包的 `onnxruntime_xlang.dll`、`onnxruntime.dll` 和 `onnxruntime_providers_shared.dll`。课程验收器在临时目录按此布局验证独立程序。
