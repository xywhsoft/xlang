# llama 2.1.0

通过 [llama.cpp b7551](https://github.com/ggml-org/llama.cpp/releases/tag/b7551) 在 CPU 上加载 GGUF 自回归解码模型。提供分词、还原、下一词元的原始分数、整段续写和逐词元流式续写。模型由调用者提供，不随扩展包分发。

## 运行

[独立示例](examples/story.xl) 接收一个本地模型路径。它每读到一个词元就把字节写到标准输出。下面假定已设置扩展包路径，模型位于本机下载缓存。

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

## 按需读取和提前停止

`model.stream(prompt, maxTokens, temperature=0.0, topK=40, topP=0.95, seed=0)` 先处理提示，返回一个 `Generation`。预算和采样规则同 `generate`。后续读取复用这次提示的 KV 缓存和采样器。生成到需要的位置即可停止，此后的词元不会预先生成。

```xl
import llama

func preview(llama.Model model, string prompt) as bytes
    auto job = model.stream(prompt, 64)
    try
        auto head = job.next(4)
        if head == null then return b"" end
        return head.data
    finally
        job.close()
    end
end
```

- `job.next(count=1)` 每次返回至多 count 个新词元组成的 `Completion`，可在 1 到 32768 之间调整读取量。无更多词元或手动关闭后返回 null。每个分块的 `tokens` 和 `data` 可以独立保存。一个 UTF-8 字符可能横跨多个词元，建议拼接字节后再解码。
- `job.promptTokens()` 是提示长度，`job.count()` 是已返回的词元数。`job.closed()` 表示流已经结束或关闭。只有读到模型的结束标记时 `job.stopped()` 才为真。标记恰好在块边界后时，最后一次 `next()` 返回 null，此时请查看流的状态。达到预算或提前关闭不会伪造标记。
- 完成、推理失败或 `job.close()` 后会释放流占用的上下文。提前退出时请在 finally 中关闭。无效的读取量会抛出 `ValueError`，不消耗词元。累计输出仍受 4 MiB 限制。
- 每个模型同时只允许一次推理。流未关闭时，同一模型上的 `generate`、`stream` 和 `nextLogitsF32` 抛出 `RuntimeError`，仍可串行调用分词与还原。模型和流均需由调用方串行访问。已经打开的流可在模型关闭后继续读取，模型文件应保持可读直到该流关闭。

## 构建和复查

从仓库根目录使用 Python 3.12+、NumPy、CMake、MinGW-w64 GCC / G++ 和当前平台的 xl 执行下列命令。下例使用仓库外的独立验证目录，验证完成后自动清理。

```powershell
python -B tools/core_package_store.py --store D:/xlang-dev-materials/core-extlibs/packages --check llama --fetch
```

验证器校验上游源代码和 [TinyStories 测试权重](https://huggingface.co/ggml-org/models-moved/tree/499bc8821c6b12b4e53c5bffcb21ec206f212d81/tinyllamas) 的摘要。用 NumPy 独立读取 stories260K 的浮点权重并执行完整前向计算，比较 3 个提示的全部分数和逐步贪心词元。另用 stories15M Q4_0 检查量化模型输出。两种小模型验证接口和数值，不代表实际应用的生成质量。[流式测试](test/stream.xl)还覆盖不同块宽、固定种子采样、提前关闭、模型结束标记、占用冲突和模型复用。当前仅验证 Windows x64 CPU，未覆盖 Linux、GPU 和聊天模板。
