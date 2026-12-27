# ggml 2.0.0

使用 [ggml 1.3.0](https://github.com/ggml-org/ggml/releases/tag/v1.3.0) 在 CPU 上构造和执行二维 F32 计算图。支持从 GGUF 加载 F32 和 F16 权重、复用图、替换输入和批量推理。动态库静态包含 ggml 的基础库与 CPU 后端。

## 两类分类器

```xl
import ggml

func main(...) as int
    auto graph = ggml.Graph()
    try
        auto x = graph.tensor(1, 2, [2.0, 1.0])
        auto w = graph.tensor(2, 2, [1.0, -1.0, -1.0, 1.0])
        auto probabilities = x.linear(w).softmax()
        println(float.format(probabilities.values()[0], ".4f"))
        x.assign([1.0, 2.0])
        println(float.format(probabilities.values()[0], ".4f"))
    finally
        graph.close()
    end
    return 0
end
```

[范例](examples/classifier.xl) 依次输出 0.8808 和 0.1192。替换输入后，沿用已构造的节点。[权重加载用例](test/inference.xl) 展示两层网络、偏置、ReLU、Softmax 及 32 批重复推理。

## 图、权重与计算

- `Graph(memoryMiB=16, threads=1)` 建立固定容量的计算图。内存可设为 1 到 512 MiB，CPU 线程为 1 到 32。图最多保存 512 个公开张量。每个张量保持图存活，显式 `close()` 后所有张量失效，允许重复关闭。同一张图的操作请串行执行。
- `tensor(rows, cols, values)` 接收按行展开的浮点数组。维度为正，元素总数最多 16777216，值须为有限的 F32 可表示范围内的数。用 `rows()` 和 `cols()` 查询维度。`assign(values)` 只允许更新输入和权重，尺寸必须保持不变。
- `loadGGUF(file.readBytes(path), name)` 从可信的 [GGUF](https://github.com/ggml-org/ggml/blob/v1.3.0/docs/gguf.md) 字节串取一个具名向量或矩阵。文件上限 128 MiB，第一维为列数，第二维为行数，向量按单行处理。F16 读取时转为 F32。每次调用重新解析元数据，原始文件由调用方管理。
- `x.matmul(y)` 计算普通矩阵乘法。`x.linear(w)` 使用每行代表一个输出特征的权重矩阵，等价于 x 乘以 w 的转置。两者均返回新张量。连接多层时用 `x.linear(w).add(bias).relu()`。
- `add` 和 `multiply` 执行逐元素运算，右侧可以是同形张量或等列数的一行。支持 `transpose()`、`reshape(rows, cols)`、`relu()`、`gelu()`、逐行 `softmax()` 以及按行减均值并除以标准差的 `norm(epsilon=1.0e-5)`，其中 epsilon 加在方差上。
- 读取 `values()` 或 `bytesF32()` 时从指定输出反向收集依赖并执行整张子图。前者返回按行展开的浮点数组，后者一次复制连续的本机 F32 字节。两者的返回值都能在图关闭后继续使用。需要大批量结果时建议使用字节接口。
- `usedBytes()` 返回 ggml 上下文当前用量，不含临时计算空间、权重文件和 xlang 对象。节点一直保留到图关闭。反复推理应更新输入，避免每次追加节点。跨图连接、维度错误与不支持的权重会抛出 `ValueError`，图已关闭或空间不足时抛出 `RuntimeError`。

原有 6 个标量和名称辅助接口保留历史编号。`typeSize` 对部分量化格式仍为旧估算值，不可用于计算权重文件偏移。`backend` 和 `dtype` 是名称映射。当前计算图仅支持 CPU 与 F32 运算，不含 GPU、量化推理或模型训练。

## 验证

在仓库根目录使用 Python 3.12 以上、CMake、GCC 和 G++ 运行。工作目录放在仓库外。

```powershell
python -B tools/check_ggml_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild
```

脚本校验 ggml 源码 SHA-256，关闭按本机 CPU 优化和 OpenMP，构建动态库并保留上游许可。解包后执行检查、JIT 和 AOT。Python 独立写出 GGUF v3 测试权重，按相同输入计算 256 个参考概率，逐项核对绝对误差不超过 0.000002。另测图容量、错误参数、资源释放和重复构建。缓存齐全后可省略 `--fetch`，`--jobs` 控制构建并发。试用时将 `XLANG_PACKAGE_PATH` 指向对应批次的 `unpacked/extlibs`。AOT 程序需能在程序旁或动态库搜索路径加载包内的动态库。
