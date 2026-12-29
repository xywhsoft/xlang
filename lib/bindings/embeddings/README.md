# embeddings 1.8.0

从本机文本或 word2vec 二进制词表逐条读取静态向量，支持查词、均值和加权均值池化、L2 归一化、近邻检索和词类比。语料已经分词时，直接传词数组。没有分词的中文需要调用方先切词。可选启用本地 Transformer 句向量推理。程序运行时不下载权重。旧接口 `model`、`dim`、`maxTokens` 和 `pooling` 仅提供原有元数据。

## 从本地词表检索饮品

在仓库根目录打开 PowerShell，运行[联测范例](examples/drinks.xl)。它使用手写的[六行教学词表](examples/drinks.vec)和 [vectordb](../vectordb/README.md)。换用自己的词表时，菜单和查询词也应出现在词表中。

```powershell
$env:XLANG_PACKAGE_PATH = (Resolve-Path lib/bindings).Path
release/win_x64/xl.exe run lib/bindings/embeddings/examples/drinks.xl -- lib/bindings/embeddings/examples/drinks.vec
```

```text
茶 牛奶 -> 奶茶
咖啡 牛奶 -> 拿铁
茶 -> 绿茶
```

## 使用自己的词向量

默认使用带表头的 word2vec 文本格式。第一行是正整数词数和维度，其余各行是单个词及指定数量的有限浮点数。读取 GloVe 等无表头文本时传入 `header=false`，第一条记录的分量数量决定维度。支持 UTF-8、文件起始 BOM、空格、制表符、LF、CRLF 和没有结尾换行符的最后一行。忽略空行，按大小写和原文精确匹配。无效字节、行数不符、维度不符和非有限数值会抛出异常。

```xlang
import embeddings

auto words = embeddings.WordVectors("2 2\n茶 1 0\n牛奶 0 1\n")
auto mean = words.encode(["茶", "牛奶"], false)
assert mean[0] == 0.5 and mean[1] == 0.5
auto direction = words.encodeText("茶 牛奶")
assert direction[0] > 0.7
auto weighted = words.encodeWeighted(["茶", "牛奶"], [3.0, 1.0], false)
assert weighted[0] == 0.75 and weighted[1] == 0.25
```

- `load(filename)` 按行读取并保留完整词典，拒绝重复词。`WordVectors(source)` 直接解析字符串，可选 `header=false`。
- `size()`、`dimensions()`、`contains(token)` 查询模型。 `vector(token)` 返回独立副本。
- `encode(tokens, normalizeResult = true, skipUnknown = false)` 逐词计算均值，每次重复都计入。默认拒绝未知词，开启跳过后分母只计已知词。没有已知词时抛出错误。
- `encodeWeighted(tokens, weights, normalizeResult=true, skipUnknown=false)` 按权重求均值。每个词对应一个非负有限权重，跳过未知词后仍须有正权重。计算前分别缩放权重和各维分量，求和时补偿浮点抵消误差。
- `encodeText(text, normalizeResult = true, skipUnknown = false)` 按空格、制表符和换行拆词。
- `unit(values)` 返回独立的单位向量，拒绝空向量、零向量和非有限值。池化后的零向量可用 `normalizeResult = false` 取回。
- `normalize(vec)` 保留旧 CSV 输入和四位小数输出，兼容空串和全零向量，支持负数、小数、科学计数与超过 32 维的输入。

## 在词表中直接查相似词

[近邻和类比范例](examples/analogy.xl)用六个手写向量演示以下操作。查询只遍历已加载的词条，无需另建向量索引。

- `words.mostSimilar(token, k=10, minScore=-1.0)` 按词查询，结果自动排除该词。
- `words.nearest(query, k=10, exclude=null, minScore=-1.0)` 接收浮点向量，可直接传入 `encode` 的结果。可选的排除词数组允许重复和词表外的词。
- `words.analogy(a, b, c, k=10, minScore=-1.0)` 查找与 a 到 b 的关系相似、起点为 c 的词。分别单位化三个向量，按 b − a + c 的方向查询，并排除输入词。结果依赖训练语料和模型，分数代表余弦相似度。

返回最多 k 个 `Neighbor`，按 `score` 降序，同分按 `token` 升序。最低分包含边界。候选中跳过零向量，全部过滤时返回空数组。未知查询词、无效向量、维度不符、零查询方向、非正 k 或超出 [−1, 1] 的最低分会抛出 `ValueError`。

查询逐行计算余弦分数，只保留前 k 个结果。点积累加时补偿正负项抵消造成的舍入误差。接近同向或反向时，通过单位向量的平方距离计算余弦，减少 `minScore` 在端点附近的误判。分数仍受浮点精度限制。n 行 d 维的词表，排除项有 e 个，时间复杂度为 O(e + n × (d + log(k+1)))，额外空间为 O(d + e + min(n, k))。如果经常重复查询同一份大型词表，可用 `VectorReader` 逐条构建专门的向量索引。

## 大词表

只需要部分词时，使用 `loadSubset(filename, ["茶", "牛奶"], requireAll=true)`。目标列表非空，重复请求只保留一份。默认忽略不存在的词，未命中时返回有维度的空词典。开启 `requireAll` 后缺词会抛出异常。读取过程仍会校验未选行的形状和数值，重复词检查只覆盖需要保留的词。这样可以避免为所有未选词保存索引。

如果只需处理一遍，使用 `VectorReader(filename)`。下面的例子以字符串模拟文件输入。实际文件读取只需传文件名，省略 `fromText`。

```xlang
import embeddings

auto stream = embeddings.VectorReader("tea 1 0\nmilk 0 1", header=false, fromText=true)
try
    assert stream.dimensions() == 2
    while true
        auto row = stream.next()
        if row == null then break end
        assert row.token != "" and row.values.length == 2
    end
    assert stream.rowsRead() == 2
finally
    stream.close()
end
```

`declaredRows()` 返回表头词数，无表头时返回 -1。每次 `next()` 返回独立的 `VectorRow`，读完后返回 null。读完或出错时自动关闭，提前停止请在 finally 中调用 `close()`。提前停止不会检查文件剩余部分。逐行读取不保存词典，也不检查全局重复。需要建索引时可参考[直接写入 vectordb 的示例](examples/index.xl)，它使用与饮品范例相同的词表参数。

读取器和加载函数可指定 `maxLineBytes`、`maxRows`、`maxDimensions`。单行默认最多 1048576 字节，后两项默认 0 表示不另设限制。表头有行数声明时会立即检查上限。无表头时逐行检查。文件流只保留当前行和解析所需数据，完整加载仍需容纳全部词向量，子集加载只保存指定词典。

## word2vec 二进制词表

`loadBinary(filename)` 从文件加载全部向量。`loadBinarySubset(filename,tokens,requireAll=false)` 只保留所需词，仍校验全部记录。两者都返回可直接查询、池化的 WordVectors。文件格式参照 [word2vec 的输出](https://github.com/tmikolov/word2vec/blob/master/word2vec.c) 和 [Gensim 的二进制词表](https://radimrehurek.com/gensim/models/keyedvectors.html)。要求带换行的 ASCII 词数和维度表头，每个 UTF-8 词后接一个空格以及指定数量的 **小端 float32** 分量。相邻记录可紧接，也可用 LF 或 CRLF 分隔。词不能包含 ASCII 控制字符或空格。fastText 模型文件和其他同为 .bin 后缀的格式需要先转换。

```xlang
import embeddings

string work = dir.temp(prefix="word2vec-")
try
    string filename = path.join(work,"words.bin")
    bytes raw = string.bytes("2 1\n茶 ") + b"\x00\x00\x80\x3f" + string.bytes("水 ") + b"\x00\x00\x00\x3f"
    assert file.writeBytes(filename,raw)
    auto model = embeddings.loadBinarySubset(filename,["茶","水"],true)
    assert model.encode(["茶","水"],false)[0] == 0.75
finally
    assert dir.delete(work)
end
```

逐条处理大文件时使用 `BinaryVectorReader(filename)`，用法与文本迭代器相同。读完或遇到异常自动关闭，提前停止请手动关闭。按块读取时保留 64 KiB 输入缓冲区以及当前词和向量。三个二进制入口均可指定 `maxTokenBytes`、`maxRows` 和 `maxDimensions`。词长上限默认 1 MiB，后两项默认 0 表示不另设限制。加载外部文件时建议按模型设置上限。遇到截断、表头计数不符、非有限分量或尾随数据会报错。

## 用 MiniLM 编码句子

[完整检索范例](integration/sentences.xl)一次编码三句话，写入 vectordb，再查询含有相近含义的句子。需在 Windows x64 运行目录备齐 `onnxruntime` 0.1.0 及配套 DLL，并在当前扩展目录备齐 `tokenizers` 2.1.0。使用 `-DXL_EMBEDDINGS_ONNX` 启用可选接口。只使用静态词向量时无需此参数或这些依赖。

验证使用 [all-MiniLM-L6-v2 固定版本](https://huggingface.co/sentence-transformers/all-MiniLM-L6-v2/tree/1110a243fdf4706b3f48f1d95db1a4f5529b4d41)的 `onnx/model.onnx` 和 `tokenizer.json`。仅加载可信模型。下面的路径对应验证工具的本地文件，`XLANG_PACKAGE_PATH` 指向包含 embeddings、tokenizers 和 vectordb 的预览目录。

```powershell
$d = "E:/xlang-dev-materials/core-extlibs/downloads"
.\release\win_x64\xl.exe run lib/bindings/embeddings/integration/sentences.xl -DXL_EMBEDDINGS_ONNX -- "$d/all-MiniLM-L6-v2-model.onnx" "$d/all-MiniLM-L6-v2-tokenizer.json"
```

- `embeddings.SentenceEncoder(graph, vocabulary, maxTokens=256, pooling="mean", outputName="")` 加载本地 ONNX 和 BERT 分词器，使用 CPU 推理。要求动态二维 int64 输入 `input_ids`、`attention_mask`，可选 `token_type_ids`。分词器需要 `[PAD]`。默认读取 `last_hidden_state`，按有效词元求均值。
- `dimensions()` 返回维度。上述模型为 384 维。maxTokens 包含特殊词元，超过限制时截断，取值 3 到 512。请按训练时使用的上下文长度设置。
- `encode(text, normalizeResult=true)` 返回浮点数组。`encodeBatch(texts, normalizeResult=true, batchSize=4096)` 按输入顺序返回多条，右侧补齐到本批最长长度。mean 和 max 只使用有效词元，cls 取首个词元。默认做 L2 归一化。空文本也按分词器的特殊词元编码。
- `encodePair(first, second, normalizeResult=true)` 用分词器的句对格式联合编码两段文字，返回一条向量。`encodePairBatch(first, second, normalizeResult=true, batchSize=4096)` 接收等长的字符串数组，按下标配对。传入空字符串也会保留句对分隔符。句对中的两段共享 maxTokens，需为特殊词元和正文预留空间。该 MiniLM 分词器的句对至少需要 4 个位置。此接口提供联合表示。若要比较两句话的相似度，请分别编码再比较向量。
- `batchSize` 限定每次分词和推理处理的条数，范围 1 到 4096。输入条数可以超过该值。每批独立右侧补齐，结果按原始顺序拼接。每批需要同时容纳整批隐藏状态，长文本建议调小批次。同一实例请按顺序使用，`close()` 释放分词器和推理会话。独立 EXE 需要 `xlang_tokenizers.dll` 和同版本的 ONNX Runtime 依赖。可保留运行目录中 `extlibs/onnxruntime/bin` 的相对布局，或用当前进程的 `ONNXRUNTIME_XLANG_DLL` 指向该目录内的 `onnxruntime_xlang.dll` 并将该目录加入进程 PATH。

例如将标题与正文联合编码，下面的函数会按两条一批执行推理。见[可运行的句对及分批测试](integration/transformer.xl)。

```xl
import embeddings

func documents(embeddings.SentenceEncoder encoder) as array<array<float>>
    return encoder.encodePairBatch(["Weather", "Nature", "Travel"],
        ["It is raining.", "The birds are singing.", "We took the train."], batchSize=2)
end
```

## 读取模型直接输出的句向量

部分 ONNX 图已经在内部完成池化或投影。先查看模型的输出名称与形状，选择相应模式。上面的原版 MiniLM 只有逐词元输出。

| 模型的 float32 输出 | pooling | 默认输出名 |
| --- | --- | --- |
| 每个词元一条向量，形状为 [批次, 词元, 维度] | `mean`、`cls`、`max` | `last_hidden_state` |
| 每段输入一条向量，形状为 [批次, 维度] | `model` | `sentence_embedding` |

以下函数使用模型提供的二维输出。若你的模型将该输出命名为 `pooler_output`，就在第三个参数传入这个名称。请按训练和导出说明选取合适的表示。

```xl
import embeddings

func encodeTitles(string graph, string tokenizer, string outputName="sentence_embedding") as array<array<float>>
    auto encoder = embeddings.SentenceEncoder(graph, tokenizer, pooling="model", outputName=outputName)
    try
        return encoder.encodeBatch(["北京的春天", "一场春雨"], batchSize=2)
    finally
        encoder.close()
    end
end
```

- 指定 `outputName` 时只读取同名输出。批次和词元轴需动态，向量维度需固定且为正。未找到输出或类型、形状不符时抛出 `ValueError`。不会自动选择图中的第一项。
- `model` 模式直接使用该输出，不再按词元求均值。默认仍进行 L2 归一化。需要保留输出的原始长度时传 `normalizeResult=false`。单句、句对、批量和长文窗口都遵循这些设置。
- [可运行的多输出测试](integration/model_output.xl)使用验证脚本在临时目录里生成的图。该图在 MiniLM 的最后隐藏层上计算掩码均值，并额外输出首个词元每隔三列取一列的 128 维向量。后者用于检查输出选择与维度，未评估其检索质量。

## 检索长文中的片段

单句 `encode` 会截断超出上下文的词元。需要检索全文时，使用 `encoder.encodeWindows(text, overlap=0, normalizeResult=true, batchSize=8)`。它按文中出现次序返回 `array<embeddings.TextWindow>`，可将每段的向量写入 vectordb，把命中 ID 对应的原文展示给读者。

[长文检索范例](integration/documents.xl)用小窗口演示如何检索到文末一句话。沿用上面的模型目录和依赖配置。可选的最后两个参数为本地 UTF-8 文件路径和查询文本，传入后使用 128 个词元的窗口，相邻窗口重叠 24 个正文词元。

```powershell
.\release\win_x64\xl.exe run lib/bindings/embeddings/integration/documents.xl -DXL_EMBEDDINGS_ONNX -- "$d/all-MiniLM-L6-v2-model.onnx" "$d/all-MiniLM-L6-v2-tokenizer.json"
```

- `start`、`stop` 是从零起算的 UTF-8 字节位置，包含起点、不含终点。每段的 `text` 为正文词元覆盖的原文，保留其中的标点、大小写和空白。两端可能省略分词器跳过的空白，也可能位于一个词的子词边界。不要直接拼接窗口来还原全文。
- `tokenCount` 是本段的正文词元数。窗口长度取自构造时的 maxTokens，包括分词器添加的特殊词元。overlap 为非负的重叠词元数，必须小于窗口能容纳的正文词元数。例如 MiniLM 用 10 个位置编码一段时有 8 个正文位置，overlap 最大为 7。没有正文词元时返回空数组。
- `vector` 使用实例指定的池化方式，包含模型所需的特殊词元，跳过补齐位置。默认逐段做 L2 归一化。分段从原有词元直接推理，单独编码一段切出的文本时可能得到不同分词结果。
- batchSize 为每次推理的窗口数上限，取值 1 到 4096。输入文本、分词后的全部窗口和输出向量仍驻留内存。重叠越大，额外的计算量和内存占用也越大。同一实例请串行调用，返回结果在关闭后仍可读。

## 回归

从仓库根目录运行 `python -B tools/core_package_store.py --store D:/xlang-dev-materials/core-extlibs/packages --check embeddings --transformer --fetch` 可重建并验证候选。验证脚本在独立目录按摘要解压 ONNX 1.19.1 和配套 Python 依赖，构造多输出图，使用原图的隐藏状态和 NumPy 对照两个输出。退出后自动清理临时模型与解包目录。使用扩展库时无需 Python。

运行 `python -B tools/check_core_extlibs.py --suite vectors`。覆盖[数值及副本](test/vectors.xl)、[流式读取](test/stream.xl)、[流式异常](test/stream_errors.xl)、[二进制边界与错误](test/binary.xl)、[权重与精度](test/weighted.xl)、[相似词、排除词和边界输入](test/neighbors.xl)、旧版用例、教学课程和跨包检索。

运行 `python -B tools/core_package_store.py --store D:/xlang-dev-materials/core-extlibs/packages --check embeddings --fetch`，在仓库外解包复验，完成后自动清理编译目录。脚本校验 [Gensim 4.3.3 的三份词向量样本](https://github.com/piskvorky/gensim/tree/4.3.3/gensim/test/test_data)的摘要，逐项对比向量、均值方向、近邻 ID 和余弦得分。其中 euclidean_vectors.bin 由独立 Python struct 读取，逐项核对 2,747 个向量的全部分量与三个词的加权池化结果。三份词表各自做直查，JIT 和独立程序各与 Python 核对 15 次查询的 120 项结果。另用 200 位十进制计算核对 36 组正负项抵消和 96 组接近同向或反向的余弦分数。生成 10 万行 16 维词表，在独立进程分别测量完整加载并查前八名、仅保留三个词的内存。模型数据不随包发布。

Windows 上在上面的验证命令后增加 `--transformer` 会额外运行[句向量对照](integration/transformer.xl)和跨包检索。需 CPython 3.12、NumPy、Pillow 和已验收的 tokenizers 2.1.0 归档。可用 `--tokenizers` 指向相同摘要的归档。验证工具会检查模型、分词器及两个 Python 参考包的 SHA-256，用 Python ONNX Runtime 和 NumPy 独立执行分词后的前向计算与池化，逐项对照 56 条向量，包括 18 条句对结果和额外的 7 条分批结果。另用[窗口测试](integration/windows.xl)对照三种池化下 27 条分段向量、原文、词元数和 UTF-8 字节范围，检查空白、非法重叠、最大重叠、参数恢复和关闭后的行为。模型和外部依赖不打进词向量源码包。
