# embeddings 1.1.0

用本地静态词向量进行查词、均值池化和 L2 归一化。语料已经分词时，直接传词数组。没有分词的中文需要调用方先切词。这里不下载权重，也不执行 Transformer 推理。旧接口 `model`、`dim`、`maxTokens` 和 `pooling` 仅提供原有元数据。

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

使用带首行的 word2vec 文本格式。第一行是正整数词数和维度，其余各行是单个词及指定数量的有限浮点数。支持空格、制表符、LF 和 CRLF。空行忽略，词按原样匹配，重复词或行数、维度不符会抛出错误。整个 UTF-8 文件读入内存，适合能容纳于内存的小型词表。

```xlang
import embeddings

auto words = embeddings.WordVectors("2 2\n茶 1 0\n牛奶 0 1\n")
auto mean = words.encode(["茶", "牛奶"], false)
assert mean[0] == 0.5 and mean[1] == 0.5
auto direction = words.encodeText("茶 牛奶")
assert direction[0] > 0.7
```

- `load(filename)` 从文件加载，`WordVectors(source)` 直接解析字符串。
- `size()`、`dimensions()`、`contains(token)` 查询模型。 `vector(token)` 返回独立副本。
- `encode(tokens, normalizeResult = true, skipUnknown = false)` 逐词计算均值，每次重复都计入。默认拒绝未知词，开启跳过后分母只计已知词。没有已知词时抛出错误。
- `encodeText(text, normalizeResult = true, skipUnknown = false)` 按空格、制表符和换行拆词。
- `unit(values)` 返回独立的单位向量，拒绝空向量、零向量和非有限值。池化后的零向量可用 `normalizeResult = false` 取回。
- `normalize(vec)` 保留旧 CSV 输入和四位小数输出，兼容空串和全零向量，支持负数、小数、科学计数与超过 32 维的输入。

## 回归

运行 `python -B tools/check_core_extlibs.py --suite vectors`。覆盖[数值及副本](test/vectors.xl)、[非法输入](test/errors.xl)、旧版用例、既有教学课程和跨包检索。
