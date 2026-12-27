# embeddings 1.2.0

从本机文本词表按行读取静态向量，支持查词、均值和加权均值池化、L2 归一化。语料已经分词时，直接传词数组。没有分词的中文需要调用方先切词。运行时不下载权重，也不执行 Transformer 推理。旧接口 `model`、`dim`、`maxTokens` 和 `pooling` 仅提供原有元数据。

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

## 回归

运行 `python -B tools/check_core_extlibs.py --suite vectors`。覆盖[数值及副本](test/vectors.xl)、[流式读取](test/stream.xl)、[流式异常](test/stream_errors.xl)、[权重与精度](test/weighted.xl)、旧版用例、教学课程和跨包检索。

运行 `python -B tools/check_embeddings_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild`，在仓库外解包复验。脚本校验 [Gensim 4.3.3 的两份词向量样本](https://github.com/piskvorky/gensim/tree/4.3.3/gensim/test/test_data)的摘要，逐项对比向量、均值方向、近邻 ID 和余弦得分。另生成 10 万行 16 维词表，在独立进程测量全部加载和只保留 3 个词时的内存。模型数据不随包发布。
