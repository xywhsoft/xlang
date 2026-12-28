# tokenizers 2.1.0

用 [Hugging Face Tokenizers 0.22.2](https://github.com/huggingface/tokenizers/tree/v0.22.2) 的 Rust 库加载完整的 `tokenizer.json`，执行规范化、预分词、模型编码、特殊符号处理和解码。运行时只需要 xlang 和包内原生库。构建和验收才需要 Rust、Cargo 和 Python。

## 试用

在仓库根目录构建候选包。Windows x64 使用 CPython 3.10+、Rust 1.88.0 的 `x86_64-pc-windows-gnu` 工具链（含 rust-mingw）、MinGW GCC 和仓库根运行目录。Linux x64 GNU 构建路径尚待实机验证。

```powershell
python -B tools/check_tokenizers_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild
```

依赖下载完成后可省略 `--fetch` 离线运行。Cargo 依赖由 `native/Cargo.lock` 锁定。脚本会在仓库外构建，解包验收，最后打印候选包目录。将它的父目录 `extlibs` 设为当前终端的 `XLANG_PACKAGE_PATH`。例如将脚本最后打印的包目录赋给 PowerShell 变量 `$package` 后执行以下命令。

```powershell
$env:XLANG_PACKAGE_PATH = Split-Path -Parent $package
release/win_x64/xl.exe run lib/bindings/tokenizers/examples/encode.xl -- lib/bindings/tokenizers/examples/wordpiece.json "Hello reading!"
```

[示例](examples/encode.xl)从[小词表](examples/wordpiece.json)得到 `[CLS] hello read ##ing ! [SEP]`，默认跳过特殊符号后解码为 `hello reading!`。Windows 独立程序要将候选包内的 `native/xlang_tokenizers.dll` 放在 EXE 旁。

## 处理句对

以下代码在含示例词表的目录运行。

```xlang
import tokenizers

auto model = tokenizers.Tokenizer("wordpiece.json")
model.setPadding(10, model.tokenToId("[PAD]"), "left")
auto pair = model.encodePair("你好", "Café")
assert pair.tokens[5] == "你"
assert pair.beginBytes[6] == 3 and pair.endBytes[6] == 6
assert pair.sequenceIds[8] == 1
assert pair.attentionMask[0] == 0
model.close()
```

- `Tokenizer(filename)` 从文件读取，`Tokenizer(data)` 从 bytes 读取。使用来源可信的完整 JSON。单独的模型权重、词表或 SentencePiece 二进制文件需要各自对应的加载方式。
- `encode(text, addSpecialTokens = true)` 编码一段文本。`encodePair(first, second, addSpecialTokens = true)` 编码句对，第二句可以为空。是否添加起止符、使用什么分隔符由模型的后处理器定义。
- `decode(ids, skipSpecialTokens = true)` 解码 ID，遇到词表外 ID 抛出 ValueError。规范化、未知词和空格处理都可能改变还原文本。空数组返回空串。
- `vocabSize(withAddedTokens = true)` 查询词表大小。`tokenToId(token)` 对缺失项返回 -1。`idToToken(id)` 对无效 ID 抛出 ValueError。
- `toJson()` 返回包含当前填充和截断配置的完整 JSON。`save(filename)` 使用原子写入。模型按顺序使用，`close()` 可重复调用，已经返回的结果仍可读取。库内部禁用 Rayon 并行迭代，避免 JIT 卸载 DLL 后遗留工作线程。

### 读取 Encoding

各数组按同一位置对齐。第一个位置的下标为 0。

| 字段 | 含义 |
| --- | --- |
| `ids`、`tokens` | 模型 ID 和词片字符串 |
| `typeIds`、`attentionMask` | 模型的类型 ID、注意力掩码。填充位的注意力为 0 |
| `specialTokensMask` | 后处理器添加的特殊符号和填充位置标记 |
| `wordIds`、`sequenceIds` | 所属的词和原始句子编号，无对应项为 -1 |
| `beginBytes`、`endBytes` | 在对应原始句子内的 UTF-8 字节区间，含起点、不含终点。字节级模型的不同词片可能指向同一字符 |
| `overflowing` | 截断后由上游返回的额外窗口，每项也是 Encoding |

### 批量编码

[批量范例](examples/padded.xl)从同一词表编码两条不同长度的文本，将短句补齐到最长句的长度。下面的命令会输出两行，每行六个词片。

```powershell
release/win_x64/xl.exe run lib/bindings/tokenizers/examples/padded.xl -- lib/bindings/tokenizers/examples/wordpiece.json
```

- `encodeBatch(texts, addSpecialTokens=true)` 和 `encodePairBatch(first, second, addSpecialTokens=true)` 调用 Rust 的 `encode_batch`，按输入顺序返回 `array<Encoding>`。句对的两个数组必须等长，同下标的两句构成一对。允许空字符串，空批次返回空数组。每批最多 4096 条。输入通过带长度的字符串视图传递。
- `setBatchPadding(padId, direction="right", typeId=0, multiple=0)` 按当前批次最长序列填充。设 `multiple=8` 时，长度向上取整到 8 的倍数。0 表示不取整，可指定 1 到 4096 的正整数。再次设置固定填充会替换此配置。用 `disablePadding()` 关闭填充。
- 每条结果保留各自的额外窗口。填充位置的 `attentionMask` 为 0，偏移量为 0，`wordIds` 和 `sequenceIds` 为 -1。结果复制到 xlang 后不依赖分词器的生命周期。参见[批次及异常测试](test/batch.xl)。
- 内存消耗随批次大小、填充长度和额外窗口增长。处理长文本时先设置截断，尽量将相近长度的文本分在同一批。批次共用一个模型和一次原生调用，内部保持串行，避免 JIT 卸载后遗留工作线程。

### 截断和填充

用 `setTruncation(maxLength, stride = 0, strategy = "longest_first", direction = "right")` 控制窗口。策略还有 `only_first` 和 `only_second`，方向可以改为 `left`。最大长度包含特殊符号，应用重叠步长后仍需为正文保留空间。用 `disableTruncation()` 恢复不限长度。

`setPadding(length, padId, direction = "right", typeId = 0)` 将短序列补齐到目标长度，填充词片由词表中的 padId 决定。长序列需要另设截断。`disablePadding()` 关闭填充。窗口和掩码都会分配内存，请根据模型上下文长度设置。参考[滑动窗口和句对测试](test/model.xl)与[配置保存测试](test/persistence.xl)。

## 兼容和验收范围

保留模块级 `model`、`normalizer`、`padding`、`truncation` 和 `specialToken` 名称查询。旧 `countTokens` 按空格、制表和换行分段，`charCount` 返回 UTF-8 字节数。需要实际模型词片数时读取 `model.encode(text).ids.length`。

工具使用锁定版本和哈希的 [BERT 英文模型](https://huggingface.co/google-bert/bert-base-uncased/tree/86b5e0934494bd15c9632b12f734a8a67f723594)和 [GPT-2 模型](https://huggingface.co/openai-community/gpt2/tree/607a30d783dfa663caf39e06633721c8d4cfcd7e)的分词器文件，另建 WordLevel 与 Unigram 小词表。对照端为同一版本的官方 Python 二进制包，逐项核对单条输入、107 条批量输入及导出文件。该检查验证绑定与上游的兼容性。模型文件和 Python 包留在外部工作目录，候选包仅带示例小词表、上游许可和依赖声明。当前支持已有模型的推理，训练和动态扩词仍待建设。
