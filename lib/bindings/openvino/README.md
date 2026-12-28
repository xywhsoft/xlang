# openvino 2.1.0

在 Windows x64 上用 [OpenVINO 2025.4.1](https://pypi.org/project/openvino/2025.4.1/) 的 [C 接口](https://docs.openvino.ai/2025/api/c_cpp_api/group__ov__core__c__api.html)编译和执行 CPU 模型。支持 IR 的 XML 与 BIN 文件、内嵌权重的 ONNX，输入输出为 F32 张量。可在加载时为动态轴指定具体大小。

## 开始使用

[独立范例](examples/relu.xl) 在内存里创建一个 ReLU 网络。以下代码使用验证器在工作目录生成的两行四列输入分类模型，每行返回三个概率。

```xl
import openvino

func main(...) as int
    auto model = openvino.load("分类.xml", "分类.bin")
    try
        println(model.inputShape())
        auto result = model.infer([1.0, 0.5, 0.2, 0.1, 0.0, 1.0, 0.3, 0.6])
        println(result.values())
        result.close()
    finally
        model.close()
    end
    return 0
end
```

## 指定动态输入

加载[动态形状模型](https://docs.openvino.ai/2025/openvino-workflow/running-inference/model-input-output/dynamic-shapes.html)时，按端口顺序给出每个输入的完整形状。下面使用验证器生成的双输入 ONNX 模型。两个输入的首维可变，末维都是 3。

```xl
import openvino

func main(...) as int
    auto model = openvino.load("dynamic.onnx", "", [[1, 3], [1, 3]])
    try
        auto result = model.inferMany([[1.0, 2.0, 3.0], [4.0, 5.0, 6.0]])
        println(result.values())
        println(result.values(1))
        result.close()
    finally
        model.close()
    end
    return 0
end
```

两个输出依次为加法和减法结果。也可以从内存加载，见[动态 ReLU 范例](examples/relu.xl)。带权重的 IR 则可用 `openvino.load("批量.xml", "分类.bin", [[4, 4]])`。详见[多批量分类](test/dynamic.xl)。

- `inputShapes` 是可选的第三个参数。指定时必须给所有输入提供形状，包括固定形状的端口。标量写作 `[]`。固定维度必须与模型声明一致，动态维度必须在声明的上下限内。每个轴都要传正整数，不能用 -1 代替。
- 库在编译前一次性设置所有动态输入，并复查输入和输出形状。每个模型实例使用一组固定尺寸。改变批量时按新形状另行加载，重复推理时可复用同一实例。未指定形状时仍按原模型编译，若端口含未确定的维度则抛出 `ValueError`。

## 调用约定

- `load(path, weightsPath="", inputShapes=null)` 读取模型。ONNX 或没有常量的 IR 只传第一个路径。带权重的 IR 显式提供 BIN 路径。已在内存中的数据可用 `Model(graph, weights=b"", inputShapes=null)`，两项都是 bytes，分别限制为 256 MiB。仅加载可信来源的模型。
- `inputCount()` 和 `outputCount()` 给出端口数。用 `inputName(port)`、`outputName(port)`、`inputShape(port)` 和 `outputShape(port)` 读取元数据。端口从 0 开始，省略时取第一个。没有名称时返回空字符串。标量的形状为空数组。
- `infer(values)` 用于单输入。按模型的维度顺序展开，最右侧维度连续。多输入使用 `inferMany([left, right])`，每个端口一个浮点数组。也可按端口顺序拼接小端 F32 字节并调用 `inferF32(data)`。模型会复用编译结果和推理请求，请串行调用同一个模型。预处理、通道顺序和归一化由调用方决定。
- 推理完成后返回独立的 `Result`。通过 `outputCount()`、`count(port)`、`value(index, port)`、`values(port)` 或 `bytesF32(port)` 读出结果。新一轮推理或关闭模型后仍能读取此前的输出。[双输入示例](test/multi.xl)展示了端口顺序和两种输入方式。
- 不支持外部 ONNX 权重、依赖输入数值才能确定大小的输出、非 F32 端口、空维度、GPU 和 NPU。输入和输出各自最多 256 个端口、合计最多 16777216 个元素，单张量最多 16 个维度。模型编译失败、非法端口、数据不匹配、非有限值或推理失败抛出 `ValueError`。模型与结果允许重复 `close()`，关闭后访问抛出 `RuntimeError`。
- 保留 `device`、`precision`、`layout`、`perfMode`、`modelFormat` 和 `tensorBytes`。枚举名称仅供查表。字节数计算会拒绝负尺寸与整数溢出。

## 构建和复验

需要 Windows x64、Python 3.12 以上、MinGW G++ 和 x64 MSVC 运行库。从仓库根目录执行。

```powershell
python -B tools/check_openvino_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild
```

工具核对上游 wheel 的 SHA-256，取出编译需要的头文件与导入库，随包保留 CPU 插件、两种模型前端、运行依赖和许可。已缓存时可省略 `--fetch`。不会安装 Python 包或修改本地发布目录。运行时无需 Python。

将 `XLANG_PACKAGE_PATH` 指向该次构建的 `unpacked/extlibs` 运行范例。部署 AOT 程序时把 `openvino/native` 下全部 7 个 DLL 放到程序旁，保持同一版本。前端和 CPU 插件由 OpenVINO 按需加载。

验证器在独立目录运行旧接口、范例、课程和测试的静态检查、JIT 与 AOT，独立核对固定输入 32 批和动态输入五种批量各 4 轮的分类概率。另测双输入 ONNX 加减、错误权重、动态维度越界、整数端口、输入纠错及资源释放。最后从另一目录重新构建并比对完整归档。
