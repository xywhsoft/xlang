# sentencepiece 2.1.0

直接使用 [SentencePiece 0.2.1](https://github.com/google/sentencepiece/tree/v0.2.1) 加载二进制 `.model`。支持确定性分词、规范化、ID 和词片两种编解码方式，以及原始文本位置查询。可从句子数组训练 Unigram 或 BPE 模型，按模型类型获取候选切分或随机采样。

## 运行范例

在仓库根目录使用 Python 3.10+、g++ 和本机 x64 的 xlang 运行目录。首次构建会获取并校验上游源码，编译推理库、训练库和两个独立命令行程序。已缓存源码时可省略 `--fetch`。

```powershell
python -B tools/check_ml_extlibs.py sentencepiece --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild
```

在当前终端将 `XLANG_PACKAGE_PATH` 设为脚本最后输出的包目录的父目录 `extlibs`。给[示例程序](examples/tokenize.xl)传入自己的模型路径和输入文本即可。Windows 独立程序需将包内 `native/xlang_sentencepiece.dll` 放在 EXE 旁。

```powershell
release/win_x64/xl.exe run lib/bindings/sentencepiece/examples/tokenize.xl -- "D:/models/tokenizer.model" "今天的天气"
```

```xlang
import sentencepiece

auto model = sentencepiece.Processor("tokenizer.model")
string text = "今天的天气"
auto ids = model.encode(text)
println(model.decode(ids))
auto pieces = model.encodePieces(text)
println(model.decodePieces(pieces))
for token in model.tokenize(text)
    println(string(token.beginByte) + " " + token.surface)
end
model.close()
```

## 从语料训练

[训练范例](examples/train.xl)不依赖外部模型。下面的代码直接从内存中的句子构建模型，保存的字节可以供上游工具使用。

```xlang
import sentencepiece

array<string> sentences = ["red tea and green tea", "red tea with milk", "绿茶和红茶", "红茶和奶茶"]
bytes data = sentencepiece.train(sentences, 32, "bpe")
auto model = sentencepiece.Processor(data)
println(model.decode(model.encode("红茶和奶茶")))
model.close()
assert file.writeBytes("tea.model",data)
```

- `train(sentences, vocabSize, kind="unigram")` 返回序列化的模型字节。每项为独立的非空句子，不能含换行或零字节，单句不超过 4096 个 UTF-8 字节。语料和中间结果都要能放入内存。每次使用一个训练线程，字符覆盖率设为 1.0。
- kind 为 `unigram` 或 `bpe`。词表目标至少为 4，并要容纳语料所需字符和特殊符号。语料较小时实际词表可能小于目标，请用 `vocabSize()` 查询。语料无效或目标过小会抛出 `ValueError`。

## 候选切分和采样

- `kind()` 读取已加载模型的实际类型，返回 `unigram`、`bpe`、`word` 或 `char`。
- Unigram 的 `nbest(text, limit=5)` 按上游顺序返回最多 limit 个 Candidate，每项包括 `ids`、`pieces` 和上游分值 `score`。limit 取 1 到 1024。分值不代表归一化概率。候选独立于模型生命周期，未知词片的内容可用 `decodePieces` 保留。
- `sample(text, alpha=0.1, limit=-1)` 返回一条随机切分的 ID 数组。Unigram 的 limit 为 -1 时从全部切分路径采样，1 到 512 时从指定数量的最佳候选中采样。alpha 为 0 到 1,000,000 的有限数，控制采样时对高分路径的偏好。BPE 使用 -1，alpha 表示 0 到 1 的合并丢弃概率。BPE 不提供多候选排名。
- 规范化后为空的文本返回空数组。使用未支持的模型类型或越界参数会抛出 `ValueError`。随机采样不保证两次调用相同，固定输出用 `encode`。

## 接口与限制

- `Processor(filename)` 或 `Processor(modelBytes)` 加载可信来源的完整模型。处理器持有已解析的模型，读取后可以关闭源文件。空模型和错误格式会抛出异常。建议重复使用同一实例，按顺序调用。`close()` 可以重复执行。
- `vocabSize()` 返回当前模型的词表大小。`idToPiece(id)` 要求 ID 在 0 到词表大小减一之间。`pieceToId(piece)` 遇到词表外的词片返回未知符号 ID。用 `unkId()`、`bosId()`、`eosId()`、`padId()` 获取特殊 ID，未定义的返回 -1。编码不会自动添加起止符。
- `normalize(text)` 按模型规则规范化，结果可能包含词首标记 `▁`。`encode(text)` 返回整数 ID 数组，`decode(ids)` 还原文本。若某个字符只能编码为未知 ID，解码时无法用 ID 恢复它。
- `encodePieces(text)` 和 `decodePieces(pieces)` 直接传递词片字符串，可保留未知词片的内容。规范化仍可能合并空白或转换全角字符。空序列解码为空串，单个空词片会被拒绝。
- `tokenize(text)` 返回 Token 数组，含 `id`、`piece`、`surface` 和原文 UTF-8 字节区间 `[beginByte, endByte)`。起点从 0 计，词首标记可能对应零长度区间。原始片段 `surface` 与规范化后的 `piece` 可以不同。结果在关闭处理器后仍可用。

保留旧版模块级 `modelType`、`controlSymbol`、`vocabSize`、`encode`、`countPieces`。这些函数只查询预设名称和大小或按 ASCII 空格标记边界。需要真实分词时应创建 Processor。

## 验证依据

构建脚本从锁定版本的源码归档提取 `test_model.model` 和 `test_ja_model.model`，在独立工作目录与上游 `spm_encode`、`spm_decode` 对照英文、中文、日文、重音、全角字符、表情、空白和空串。另测字节位置、内嵌零字节、长文本、无效模型和越界 ID。测试模型及命令行程序不随候选包分发。包内附带上游及所用第三方组件的许可文件。

[采样测试](test/choices.xl)检查候选顺序、随机样本是否属于候选集、边界参数及关闭后的数据。[训练导出测试](test/train_export.xl)由验证脚本传入文件名前缀，分别用 JIT 和 AOT 训练两种模型。上游工具逐项核对四句中英文输入的 ID 和解码结果，并用两份上游模型的前四种候选复核 ID 和词片。
