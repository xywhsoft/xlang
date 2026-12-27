# mnn 2.0.0

使用 [MNN 3.6.2](https://github.com/alibaba/MNN/releases/tag/3.6.2) 的 CPU 解释器在本地运行带内嵌权重的 `.mnn` 模型。Windows x64 候选包内含原生库，调用者无需运行转换器或安装 Python。支持固定形状的 float32 输入和输出。

## 开始使用

直接运行 [ReLU 示例](examples/relu.xl) 可得到 0、0.5、3 三个数。示例内嵌的 268 字节模型由仓库的 `tools/mnn_fixtures.cc` 生成。也可以运行下列程序读取验证目录下的 `classifier.mnn`，一次计算两行各三个类别的概率。

```xl
import mnn

func main(...) as int
    auto model = mnn.load("classifier.mnn")
    try
        println(model.inputName())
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

## 使用约定

- `load(path)` 读取文件，`Model(bytes)` 从内存创建解释器。每个模型复用一个单线程 CPU 会话。对同一模型请串行调用。
- 用 `inputCount()`、`outputCount()` 查询端口数量。输入与输出分别按名称的 UTF-8 字节顺序排列，索引从 0 开始。`inputName(i)`、`outputName(i)` 返回名称，`inputShape(i)`、`outputShape(i)` 返回调用者所见的形状。默认访问第 0 个端口。
- `infer(values)` 接受单个输入，`inferMany([left, right])` 接受多个输入。每个输入都要按形状展开，四维图像使用连续 NCHW。模型内部的 NHWC 或分块布局由 MNN 拷贝时转换。调用者负责像素归一化、通道顺序及后处理。
- `inferF32(data)` 按端口顺序接收拼接的小端 float32 字节流，不带长度头。结果提供 `outputCount()`、`count(port)`、`value(index, port)`、`values(port)` 和 `bytesF32(port)`。每个结果独立保存，下一轮推理和关闭模型都不会改写它。
- 端口数量、形状、数据长度、索引不合法，模型加载或推理失败，出现非有限值时抛出 `ValueError`。文件读取错误由文件接口抛出。模型和结果都可重复 `close()`，关闭后访问抛出 `RuntimeError`。
- 仅加载可信模型。限制为 256 MiB 模型、每侧至多 256 个端口及合计 16,777,216 个元素。FlatBuffers 结构检查不能保证任意算子参数合法，也不能限制中间张量的内存开销。不支持外置权重、动态输入、整数端口、GPU 和训练。
- 兼容旧版 `backend`、`precision`、`power`、`memory`、`forwardType`、`convFlops`。旧版枚举仅用于名称查询。卷积尺寸为负或乘积溢出时抛出 `ValueError`。

## 构建和复查

从仓库根目录使用 Python 3.12+、CMake 3.31、MinGW-w64 GCC / G++ 和当前平台的 xl 执行下列命令。首次下载后可以省略 `--fetch`。

```powershell
python -B tools/check_mnn_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild
```

验证器校验上游源码 SHA-256，在外部目录将 CPU 特性诊断转到标准错误，编译静态 CPU 后端和动态绑定。包保留上游许可。测试覆盖分类概率与 Python 双精度计算的对照、双输入双输出、图像通道、错误恢复和旧版调用。第二次在独立目录构建并比较归档。Linux 与其他硬件后端尚未验证。
