# ncnn 2.1.0

加载 [ncnn 20261020](https://github.com/Tencent/ncnn/releases/tag/20261020) 文本参数和二进制权重。支持单输入或多输入的 CPU F32 推理，可一次获取多个输出。动态库内置 ncnn，运行时不需要 Python 或额外的 ncnn 安装。

## 从文件推理

以下代码对应[验收模型](test/inference.xl)。测试工具在外部验证目录生成这两个文件，输入为 4×4 的单通道图像，输出为两个卷积特征平面和三个类别概率。

```xl
import ncnn

func main(...) as int
    auto model = ncnn.load("卷积.param", "卷积.bin")
    try
        array<float> pixels = [0.0, 0.1, 0.2, 0.3, 0.1, 0.2, 0.3, 0.4,
                               0.2, 0.3, 0.4, 0.5, 0.3, 0.4, 0.5, 0.6]
        auto result = model.infer(pixels, 4, 4, 1, "prob")
        println(result.values())
        result.close()
    finally
        model.close()
    end
    return 0
end
```

[离线范例](examples/probabilities.xl) 直接构造 ReLU 和 Softmax 组成的小网络，可独立执行。

## 按名称输入多个张量

[双输入范例](examples/pair.xl) 用同一批输入求和与差。以下代码假定已按范例创建 `net`。

```xl
auto left = ncnn.Input([1.0, 2.0, 3.0, 4.0, 5.0, 6.0], 3, 1, 2)
auto right = ncnn.Input([6.0, 5.0, 4.0, 3.0, 2.0, 1.0], 3, 1, 2)
auto pair = net.inferMany({"rhs": right, "lhs": left})
try
    println(pair["sum"].values())
    println(pair["delta"].values())
finally
    pair["sum"].close()
    pair["delta"].close()
end
```

- `inputNames()` 按模型声明顺序返回输入名称，`inputName(index=0)` 按下标读取。用 `outputNames()` 查看终端输出名称。
- `Input(data, width, height=0, channels=0)` 接受浮点数组或紧凑的小端 F32 字节。数组只在构造时转换一次，同一输入可复用。可以用 `Input(output.bytesF32(), 3, 1, 2)` 把已有结果传给形状一致的输入。
- `inferMany(inputs, outputs=null)` 按名称匹配所有输入，字典顺序不限。省略输出列表时取得全部终端输出，也可用 `["delta"]` 选择子集。一次调用共用一个提取器，返回以输出名为键的字典。缺少或多出输入、形状不符、非有限值、未知输出、输出列表为空或重复都会抛出 `ValueError`。

## 使用约定

- `load(paramPath, weightsPath)` 读取文件。`Model(parameters, weights=b"")` 接受文本和字节，适用于已读入内存的模型。只加载可信模型。参数最多 8 MiB，权重最多 256 MiB。使用有界读取，权重由模型持有，截断和尾部多余数据都会报错。
- 单输入模型可直接调用 `infer`。仅有一个输出时可以省略输出名，否则需指定一个终端输出。
- `infer(values, width, height=0, channels=0, output="")` 接受连续、按行展开的浮点数组。只传宽度表示向量，传宽高表示矩阵。图像须给出宽、高、通道数，并按 CHW 排列，先给出第一个通道的全部像素，再给下一个通道。颜色空间、缩放和归一化由调用方按模型要求处理。单次调用的输入总数和输出总数分别限制为 16777216 个元素。
- 返回的 `Output` 独立持有数据。用 `rank()`、`width()`、`height()`、`channels()`、`count()` 读取形状，用 `value(index)`、`values()` 或 `bytesF32()` 读取结果。索引从 0 开始。字节结果不包含通道间的对齐填充。大批量结果推荐字节接口。
- 模型和输出均支持重复 `close()`，关闭后访问会抛出 `RuntimeError`。关闭模型不影响已返回的输出。建议同一模型串行调用。加载失败、非法形状、权重长度错误和不存在的输出名抛出 `ValueError`。
- 保留原有 5 个辅助函数。卷积与池化尺寸计算会拒绝零步长和非法参数。设备枚举提供名称映射，当前构建未启用 Vulkan。暂不支持光栅图像文件解码或二进制参数文件。

## 验证

使用 Python 3.12 以上、CMake、GCC 和 G++，从仓库根目录执行。工作目录放在仓库外。

```powershell
python -B tools/core_package_store.py --store D:/xlang-dev-materials/core-extlibs/packages --check ncnn --fetch
```

验证器按 SHA-256 校验上游源码，开启模型校验，构建 CPU 动态库并保留许可。解压后运行静态检查、JIT 和 AOT。Python 独立生成[参数和权重](https://github.com/Tencent/ncnn/wiki/param-and-model-file-structure)，对 24 份输入逐项核对卷积输出和分类概率。另对 32 组双输入逐字节核对两路输出，检查 F32 回传、权重截断、错误输入、模型关闭及结果生命周期。最后在新目录重复构建并比较完整归档。

本地已缓存源码时可以用 `--input D:/xlang-dev-materials/core-extlibs/downloads/ncnn-20261020.tar.gz` 替换 `--fetch`。验证结束后自动删除编译和测试目录，保留候选包与验证记录。AOT 程序需能从程序旁或动态库搜索路径加载包内动态库。
