# llama 2.0.0

通过 [llama.cpp b7551](https://github.com/ggml-org/llama.cpp/releases/tag/b7551) 在 CPU 上加载 GGUF 自回归解码模型。提供分词、还原、下一词元的原始分数和带采样参数的文本续写。模型由调用者提供，不随扩展包分发。

## 运行

[独立示例](examples/story.xl) 接收一个本地模型路径。验证目录的 `downloads` 下有本次测试使用的两个模型。

```powershell
xl run examples/story.xl -- D:/xlang-dev-materials/core-extlibs/downloads/stories260K.gguf
```

```xl
import llama

func main(...) as int
    auto model = llama.Model(string(arg[1]), 128, 1)
    try
        string prompt = "Once upon a time"
        auto ids = model.tokenize(prompt)
        println(model.detokenize(ids))
        auto result = model.generate(prompt, 16, 0.8, 20, 0.95, 42)
        println(prompt + result.text())
    finally
        model.close()
    end
    return 0
end
```

## 约定

- `Model(path, context=0, threads=1)` 打开可信 GGUF 文件并分配 CPU 上下文。默认取模型训练上下文与 2048 的较小值。显式上下文不超过 32768 和模型训练长度，线程数为 1 到 64。支持的模型结构取决于所用 llama.cpp 版本。保持文件可读且不改写，直到模型关闭。
- `vocabSize()` 和 `contextSize()` 返回词表大小和当前可用上下文长度。`tokenize(text, addSpecial=true)` 使用模型自带的词表，按模型规则添加起始等特殊标记，提示中的特殊标记字符串按普通文本处理。`detokenize(tokens)` 还原文本，`detokenizeBytes(tokens)` 返回原始字节。
- `generate(prompt, maxTokens, temperature=0.0, topK=40, topP=0.95, seed=0)` 计算续写。温度为零时贪心选择，非零时依次应用 top-k、温度、top-p 和带种子的随机采样。topK 为 0 可关闭该过滤步骤。maxTokens 必须为正，提示与生成预算之和不超过上下文长度。
- 返回的 `Completion` 包含 `promptTokens`、新生成的 `tokens` 和 `data`。遇到模型结束标记时 `stopped` 为真，不把结束标记加入结果。`text()` 按 UTF-8 解码续写。按词元截断时可能停在多字节字符中间，需要保留原文时请使用 `data`。
- `nextLogitsF32(prompt)` 返回最后一个提示位置预测下一词元的全部分数。按词元 ID 排序，每项 4 字节，小端 float32，未经 softmax。
- 单次文本输入和解码输出各限 4 MiB，分词与还原最多 32768 个词元。同一模型请串行调用。每次推理清空上一轮缓存，模型权重和上下文可复用。同一轮内连续解码复用 KV 缓存。结果可以在关闭模型后读取。
- 加载、参数、预算和推理错误抛出 `ValueError`。可重复 `close()`，关闭后调用抛出 `RuntimeError`。文件头与张量检查不能替代对模型来源的确认。
- 旧版模型和量化名称、采样器、池化、温度、困惑度和 `topPIndex` 接口继续可用。空概率表返回 -1，非法字段抛出 `ValueError`。

## 构建和复查

从仓库根目录使用 Python 3.12+、NumPy、CMake、MinGW-w64 GCC / G++ 和当前平台的 xl 执行下列命令。首次下载后可省略 `--fetch`。

```powershell
python -B tools/check_llama_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild
```

验证器校验上游源代码和 [TinyStories 测试权重](https://huggingface.co/ggml-org/models-moved/tree/499bc8821c6b12b4e53c5bffcb21ec206f212d81/tinyllamas) 的摘要。用 NumPy 独立读取 stories260K 的浮点权重并执行完整前向计算，比较 3 个提示的全部分数和逐步贪心词元。另用 stories15M Q4_0 检查量化模型输出。两种小模型验证接口和数值，不代表实际应用的生成质量。当前仅验证 Windows x64 CPU，未覆盖 Linux、GPU、聊天模板和流式输出。
