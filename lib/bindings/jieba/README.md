# jieba

Chinese text segmentation using CppJieba over a C ABI. Create a
`Segmenter` with a directory containing `jieba.dict.utf8`,
`hmm_model.utf8`, `user.dict.utf8`, `idf.utf8` and `stop_words.utf8`.
The delivered resources directory contains the matched upstream inputs.
`cut`, `cutAll`, `cutForSearch`, `cutHMM` and `cutSmall` return tokens with
UTF-8 byte offsets and Unicode scalar positions relative to the source string.
Use the optional HMM parameter to choose dictionary-only segmentation in the
normal and search modes.

Segmentation, part-of-speech tagging, tag lookup, TF-IDF and TextRank now
pass the complete UTF-8 string to the SDK, including embedded NUL. Each
byte offset is relative to the start of the original input. Paths and dictionary record lines still require NUL-free strings. The old native exports still accept NUL-terminated
text for existing binaries. Use the counted declarations for new programs.

With `XLANG_JIEBA_DICT` set, run `examples/index_text.xl` to build a search
posting list for a title and body joined by a NUL byte. The example checks
both locations after closing the segmenter. `test/counted_text.xl` verifies
leading, trailing and internal NULs, supplementary characters, repeated
keyword positions and shared models.

The pinned SDK patch also handles Windows CRLF endings in dictionary,
IDF and stop word files on Linux. Model lines already use the SDK trim
operation. The staged CRLF fixtures exercise user tags, TF-IDF and TextRank
regardless of Git checkout settings.

`tag` adds part-of-speech tags and `lookupTag` looks up a token directly.
`extractKeywords` returns TF-IDF weights and UTF-8 byte offsets for each
occurrence. Use `find`, `insertUserWord`, `deleteUserWord`, and
`loadUserDictionary` for a segmenter's dictionary. Tokens, tags and keywords
remain usable after the segmenter closes.

Pass `DictionaryFiles` to choose each resource separately. `loadUserWords`
loads in-memory dictionary lines using the same format as dictionary files.
`resetSeparators` updates segmentation boundaries. The HMM probability
methods expose the model's log weights for the four published states.
`TextRank` is an independently owned keyword extractor with configurable
co-occurrence span and iteration count.

Set `XLANG_JIEBA_DICT` to the staged resource directory to run
`examples/cut.xl` and `test/integration.xl`. The integration fixture also
uses `XLANG_JIEBA_USER_DICT_FIXTURE` to load `test/extra-user-dict.utf8`
after constructing the dictionary.

## 分词和检索共用词典

运行 `xl run examples/dispatch_terms.xl`。[调度词条](examples/dispatch_terms.xl)给分单和检索各建一个分词器。
在编辑端加入“冷链直送”后，关闭编辑端。分单仍能识别完整词条和 `express` 标签，检索也能建立索引。

- `Dictionary`、`Segmenter`、`MPSegment` 和 `MixSegment` 均提供 `dictionaryView()`。
  得到的 `DictionaryView` 可以查词、读词图、查询最小权重和单字标记。
  每次调用都会保留同一份词典。编辑端插入、替换或删除词条后，下一次查询可见更新。
  已经返回的词条和词图仍是原来的副本。
- `MPSegment(view)`、`FullSegment(view)` 可以直接读取视图。
  `MixSegment` 和 `QuerySegment` 还需传入 `HMMModel`。
  `KeywordExtractor` 和 `TextRank` 可将原有构造函数的第一个 `Dictionary` 参数换成视图，
  模型、词频和停用词路径的传法保持不变。
- 新对象保留自己的引用。先关闭视图或原分词器，不影响其他对象。
  从文件构造的分词器可能持有自己的词典，视图会连同这个分词器一起保留。
  最后一个引用关闭后才释放资源。关闭可以重复执行，使用已关闭的对象会抛出 `RuntimeError`。
- 视图仅提供读取操作。多个使用者共用一份可变词典时，调用方需要串行安排读写。

## 保留扫码字段的词界

[扫描到货标签](examples/scan_fields.xl)把 `冷链|配送|A-17|005` 当作四个字段处理。
词典给货号 `A-17` 登记了 `sku` 标记。数量仍然保留三位原文。使用包内小词典时，
程序输出 `A-17 005 units n v`。

```xl
jieba.WordCutter fields = func(string text) as array<string>
    return string.split(text, "|")
end
auto tagged = dictionary.tagWith("冷链|配送|A-17|005", fields)
```

- 已有分词结果时，调用 `dictionary.tagWords(words)`。传入的顺序、重复项、空词和
  词中零字节均保留。返回独立的 `TaggedWord` 数组，空输入对应空数组。
- `dictionary.tagWith(text, cut)` 同步调用一次分词函数，再逐词调用上游
  `PosTagger.LookupTag`。词典优先，词条没有标签时使用上游的数字、英文或其他词性规则。
  这对应 `PosTagger.Tag` 接收自定义 `SegmentTagged` 的处理步骤。返回值只包含本次的
  标注结果，原生接口的非空标志可用 `tagged.length > 0` 判断。
- 回调可以查询词典或添加当前批次的新货号。回调的异常会传给调用方。
  词典已关闭时不会调用回调，回调内关闭词典会使后续标注抛出 `RuntimeError`。
  已返回的标注可以在词典关闭后继续使用。接口没有开放任意 C++ 虚函数替换。

## 切换库位和称重记录的分隔符

[库位与重量](examples/bin_code.xl)先按小数点拆出 A17 货架和 32 号库位，再改用空白分隔，保留重量 17.32 的小数点。将 `XLANG_JIEBA_DICT` 指向包内 `resources` 后运行 `xl run examples/bin_code.xl`，预期输出 `Aisle A17 slot 32, weight 17.32`。

`resetSeparators(text)` 替换当前分词器的分隔符集合。重复字符会触发 `ValueError`，分配失败会触发 `RuntimeError`。两种错误都保留原来的规则。随包的 CppJieba 5.6.7 补丁在临时集合中准备规则，五个内部模式都准备成功后才交换。单独创建的分词器和此前得到的词条副本不受影响。不要并发修改同一个分词器。

## 交班时更新主词典

[两班配送](examples/route_snapshot.xl)给当前班次增加临时用词。交班时刷新磁盘主词典，新建的词典只含主词条。原班次的分词器仍能使用临时用词，即使创建它的词典句柄已经关闭。

- CppJieba 默认按文件路径缓存主词典。只替换文件不会改变已缓存的数据。以下两个入口为 xlang 扩展，使用和打开时完全相同的路径字符串，推荐使用绝对路径。
- `jieba.refreshDictionary(path)` 先加载、检查并计算整份词典的权重，再替换缓存。也可用于预加载。文件缺失、解析失败或分配失败时抛出 `RuntimeError`，已有缓存保持可用。建议在写好新文件后再替换并刷新。
- `jieba.evictDictionary(path)` 移除指定缓存项并返回是否找到该项。下一次打开会重新读盘。两种操作都不会修改现有实例、用户词条、分隔符或 HMM 模型。最后一个使用旧数据的对象关闭后才能回收旧词表。
- 不同实例可以在缓存更新时打开。刷新使用临时副本，期间需要同时容纳新旧数据。调用方仍需协调对同一分词器或同一文件的并发修改。
- [刷新与回滚测试](test/dictionary_refresh.xl)需要 `XLANG_JIEBA_CACHE_FIXTURE` 指向尚不存在的临时文件。仓库检查工具为 JIT 和独立程序分别指定路径。

## 临时线路下线后如何重新选路

运行 [route_rules.xl](examples/route_rules.xl) 即可，无需词典文件。
范例用 `Trie.graph` 只查看起点为零的边，按最长匹配选出线路。
按顺序撤销冷链专线和南京市规则，输出 `冷链专线 -> 华东干线 -> 全国干线`。
苏州的同级规则照常命中。图查询的默认词长上限为 512 个字符，
若前缀可能更长，请传入合适的 `maxWordLength`。精确查找没有这个限制。

同一组解码字符对应一个键。覆盖或删除后，以前复制出的词条和词图仍然可用。
移除最后一个后缀时，释放不再使用的树节点。关闭时迭代释放剩余节点，
不随词长增加调用栈深度。主词典缓存和 `Dictionary` 的用户词存储分别按
SDK 的进程和实例生命周期保留，删除索引也不会强制归还这些存储。
这里的字符解码沿用 CppJieba 行为，不提供严格 UTF-8 校验。

## 为物流目录调整分词

将 `XLANG_JIEBA_DICT` 设为包内的 `resources` 路径，再运行
[route_terms.xl](examples/route_terms.xl)。[小词典](examples/logistics.utf8)
中“冷链”和“配送”各自的频率较高。提高合并词的频率后，结果变为
`冷链 / 配送 -> 冷链配送`。修改只作用于当前词典及复用它的分词器。

主词典要求三个字段，依次为词、正数词频和词性。小数点固定为英文句点，
支持十进制科学计数法。非法数值、零、非有限数或总频率溢出会使加载失败。
词频比例超出浮点数表示范围时，分别取对数再求差。用户词典的三字段记录
仍使用正整数词频，格式有误的行会跳过。主词典按路径缓存，更新文件时请使用新路径。

## 按物流工单中的关键词排序

将 `XLANG_JIEBA_DICT` 指向包里的 `resources`，运行 `xl run examples/ticket_keywords.xl`。范例从相邻的 `examples/ticket.idf` 加载两条业务权重，输出 `超温报警 / 配送站点`。应用可将自己的 IDF 文件路径直接传给 `KeywordExtractor`，与分词词典、停用词表分别配置。

在这张工单中，“超温报警”出现一次，权重是 9。“运单编号”出现三次，每次权重为 1，总分为 3。“配送站点”没有列入 IDF 表，沿用两条记录的平均值 5。词典决定分词边界，IDF 表影响关键词排序。相同词条有多条记录时，查词用最后一条的值，均值仍计入每一行。

在 UTF-8 文件中每行写一个词和一个十进制权重，用空格分开。和 HMM 模型一样，数字可以带正负号和指数。适配后的 5.6.7 会拒绝截断、溢出、下溢、非有限数字和内嵌 NUL 后缀。旧版使用 `atof` 时可忽略尾部错误。文件总体均值必须有限且为正。空行和字段数量不符的行沿用上游的跳过及行数统计规则。构造失败会抛出 `RuntimeError`，可继续使用原来的提取器。

## Check a model update

With `XLANG_JIEBA_DICT` pointing to the package resources, run
[the weight update example](examples/weight_update.xl). It rejects a damaged
row for 冷 and 链, checks that the old weights are intact and retries with
valid decimal values. The update affects the in-memory model only.

The prepared 5.6.7 SDK reads initial, transition and emission weights as
finite decimal numbers with an optional sign and exponent. It accepts
scientific notation such as `-3.14e+100` regardless of the process locale.
A nonnumeric field, trailing data, an out-of-range exponent, NaN or infinity
now fails parsing. This deliberately tightens upstream's `atof` behavior
for bad model data. Direct numeric setters retain their original behavior.

Opening or reloading an invalid model raises `RuntimeError`. A malformed
emission row makes `loadEmissions` return `false`. Both update paths keep
existing shared segmenters on the old data when parsing fails. On success
the supplied entries replace matching keys and other entries survive.

## 分块导入班次词条

[班次词条](examples/import_terms.xl)从三个数据块拼出两行临时词条，分别核对“夜间班车”和
“紧急补货”的标签。示例只修改当前词典实例。回调可以改为读取压缩包、内存资源或其他输入源。

- `DictionaryInput(data)` 接受 `bytes` 并保留独立副本，支持 `rewind()`。
  `DictionaryInput(reader)` 按需调用无参的 `InputReader`。每次返回非空字节块，返回
  `null` 表示结束。回调只在调用线程上执行，流式输入不可倒带。
- `nextLine()` 读取到 LF，默认去掉末尾的单个 CR。内存和回调按字节处理，不做平台文本转换。
  一行能跨越多个块，最后一行可以没有换行符。处理模型文件时可改用 `nextModelLine(model)`，
  由 CppJieba 的 `GetLine` 去掉首尾空白，跳过空行和注释。二者交替调用时共享读取位置。
- 回调抛出异常或返回空块时，之前已接收的半行仍保留，下一次读取会重新请求数据。
  回调中不能读取、关闭或倒带本输入对象。回调捕获的资源在结束或显式关闭时释放。
  默认保留未完成的行和当前批次。缓冲分配失败时会报错，调用者需要自行恢复已从外部输入源
  取走的数据。字节分行不会验证 UTF-8 或词条格式。

## 报告词典源文件的行号

[导入回执](examples/intake_report.xl)读取供应商分块发送的四行词条。第二行为空，第三行超过
24 字节。程序记录第三行被拒绝，跳过跨块的剩余内容，装入第一行和第四行。

- `lineNumber()` 从 0 开始，读出第一行后为 1。空行和注释也计数，即使
  `nextModelLine(model)` 跳过它们。末行不需要换行符。到达输入末尾后反复读取不会增加计数。
- 遇到超长行时，捕获 `RangeError` 后就能取得该行的行号。下次读取跳过余下内容，
  同一行只计一次。倒带成功后计数归零。
- 回调本身抛错时可以重试。尚未读完的行不计入行数。回调不能重入同一输入对象查询行号。
  如果原生缓冲分配或底层流读取失败，不再接收后续数据，避免跨越丢失的数据拼接词条。
  此时关闭输入，或对文件、内存输入执行 `rewind()` 后重读。

## 控制词条的行长度

[供应商词条](examples/term_intake.xl)把每行限制为 24 字节。首尾两行进入词典，中间超长的一行
只计一次拒收。末尾即使包含合法词条，也会随整行丢弃。

- 文件、内存和回调三种构造方式都接受第二个参数 `maxLineBytes`。省略或传 0 沿用无限制读取。
  负数抛出 `ValueError`。正数按 LF 之前的字节计数，包含 NUL、空白和保留下来的 CR。
  Windows 文件流先完成系统文本转换。内存和回调保留原始字节。
- `nextLine` 和 `nextModelLine` 都在去除 CR、裁剪空白或过滤注释之前检查长度。
  第一个超额字节立即触发 `RangeError`。再次读取会丢弃该行余下的字节，直到 LF 或输入结束。
  期间回调报错后仍可重试。没有换行且不会结束的输入应当直接关闭。
- 上限约束的是单行累积量。回调仍需控制单个数据块的大小，内存构造仍复制全部输入。
  无论是否设置上限，原生缓冲分配或底层读取失败都会暂停读取，需要关闭或成功倒带后再用。
  倒带清除半行和丢弃状态，回调输入不支持倒带。

## Stream dictionary and model files

Run `examples/dictionary_review.xl` with `XLANG_JIEBA_DICT` set to the package
resources directory. It counts tags and explicit frequencies one line at a
time using the three record shapes in the shipped user dictionary. It expects space-separated entries.

`DictionaryInput(path)` opens the SDK's text input stream. `nextLine()` strips
the line terminator and one trailing carriage return. An empty string is an
empty line. Null indicates end of input. Embedded NUL bytes are preserved in
the returned text. Paths must be nonempty and contain no NUL.
`nextLine(false)` leaves any carriage return that survives the system's text
mode. Windows normally converts CRLF to LF while reading.

`nextModelLine(model)` uses the same position and the SDK's HMM reader, which
trims text and skips blank or comment lines. `rewind()` clears the stream
state and seeks back to the start. Failed opens, read errors and use after
close raise RuntimeError. Close the input explicitly when finished. Returned
strings stay usable after rewinding and closing.

On Windows, `windowsPathUnits(path)` returns the SDK's UTF-16 code units
without a terminator. Supplementary characters occupy two units.
On Linux the conversion helper is absent and the function returns null.

## Dictionary and word graph

`Dictionary(path, user="", defaultWeight=WEIGHT_MEDIAN)` opens a base
dictionary without loading the HMM, IDF or stop words. Supply a dictionary
file path, e.g. `DictionaryFiles(directory).dictionary`. The optional user
file list accepts the upstream separators `|` and `;`. Set `WEIGHT_MIN`,
`WEIGHT_MEDIAN` or `WEIGHT_MAX` to choose the log weight of entries without
an explicit frequency. The base dictionary is cached by file path in the
SDK. Updated entries and separators belong to each instance.

Use `cut(text, maxWordLength=MAX_WORD_LENGTH)` for maximum-probability
segmentation and `cutAll(text)` for full segmentation. The upstream default
limit is 512 Unicode scalars. `tag` and `lookupTag` use the dictionary
segmenter and the upstream part-of-speech rules. `resetSeparators` affects
both segmentation modes. The graph query uses the original text directly.

Both `Dictionary` and `Segmenter` expose the following operations.

- `lookup(word)` returns an independent entry with text, raw dictionary
  tag and log weight, or null for an unknown word. `minimumWeight()` returns
  the base dictionary minimum. `isUserScalar(codePoint)` checks single
  characters registered in the user dictionary.
- `graph(text, maxWordLength=MAX_WORD_LENGTH)` returns one node per Unicode
  scalar. Each node carries the scalar, byte offset and length, rune offset
  and length, and outgoing edges. The edge's `last` is a zero-based inclusive
  scalar index. Its `entry` is null for an unknown single-character fallback.
  The graph and its entries survive edits and closure. Raw lookup returns
  the initial values of `selected`, `weight` and `nextPosition`. The SDK
  computes a best route only inside the MP segmenter.
- `loadUserWords` preserves input order. `loadUserSet` sorts and deduplicates
  complete lines using the SDK's set overload. `Dictionary.loadUserLine`
  accepts a single line. The formats are `word`, `word tag` and
  `word positiveFrequency tag`. Invalid lines are skipped. The upstream
  loaders apply edits incrementally, so an error can leave earlier edits
  visible. `deleteUserWord` accepts missing words, ignores the optional tag,
  and removes only the exact spelling. Deleting an override also hides
  the base entry in this instance. Unshared suffixes are pruned. Previously
  published entry storage lives until the owning dictionary closes.

Run `examples/dictionary.xl` with `XLANG_JIEBA_DICT` set as above. For the
dictionary tests also set `XLANG_JIEBA_USER_DICT_FIXTURE` and point
`XLANG_JIEBA_BAD_DICT` at `test/bad-dict.utf8`. The package test runner
sets all three automatically. Keep operations on the same instance serialized.
Run `python tools/prepare_jieba_sdk.py --limonp original-include --output prepared`
with the original limonp 1.0.2 headers under `original-include/limonp/`.
Pass `--cxx --headers prepared/include` when staging. The prepared directory
contains both patched header sets. Use it for both `--headers` and `--limonp`
with `tools/check_jieba_api.py`. The standalone probe in
`test/dictionary_native.cpp` injects allocation failures through the C ABI.

## 装箱标签与临时词条

运行 `examples/unit_labels.xl` 可以看到三批货物使用的包装标签。首批
保存“箱”的词条副本，第二批把标签从 `carton` 改为 `crate`。移除这个
临时词条以后，“冷链箱”仍可独立查询。已经生成的词条和词图可以继续使用。

- `Dictionary` 和 `Segmenter` 的单个用户词写入会同步更新词条和单字标记。
  写入时内存分配失败会抛出 `RuntimeError`，原条目、单字标记和共享前缀
  均保留，可以在同一实例上重试。词频超出允许范围会在调用前抛出 `ValueError`。
- 文件读取中断会报错。导入文件、数组或集合时，错误发生前已成功写入的
  行会保留。如需整批切换，请在独立实例上完成导入并验证，再替换使用中的实例。
- 本包使用 CppJieba 5.6.7 和 limonp 1.0.2 的配套补丁。长词或词图的
  数组扩容失败会保留旧内容。不要对同一实例并发读写。

## Inspect search terms

Run `examples/search_trace.xl` with `XLANG_JIEBA_DICT` pointing at the supplied
resources. It traces overlapping search terms and compares a repeated term's
TF-IDF and TextRank positions after the segmenters close.

`Token.debugText()`, `Rune.debugText()` and `Keyword.debugText()` use the
SDK's stream operators with the classic locale and default precision. The
output shows UTF-8 byte positions. `Keyword.fromTextRank` selects the TextRank
operator on ranked results. Quotes, control characters and embedded zero
bytes pass through verbatim. Use the fields directly for serialization,
escaping and full numeric precision. Invalid unsigned positions throw
`ValueError` and a native formatting failure throws `RuntimeError`.

## Separate segmenters

Run `examples/segments.xl` with `XLANG_JIEBA_DICT` pointing at the supplied
resources. The model tests also use `XLANG_JIEBA_FIXTURES` pointing at `test`.

| Class | File inputs | Shared inputs |
| --- | --- | --- |
| `MPSegment` | dictionary and optional user files | Dictionary |
| `FullSegment` | dictionary | Dictionary |
| `HMMSegment` | HMM file | HMMModel |
| `MixSegment`, `QuerySegment` | dictionary, model and optional user files | Dictionary, HMMModel |
| `KeywordExtractor` | dictionary, model, IDF, stop words and optional user files | Dictionary, HMMModel, IDF and stop words |
| `TextRank` | dictionary, model, stop words and optional user files, or DictionaryFiles | Dictionary and HMMModel or Segmenter, followed by stop words |

Shared instances see subsequent edits to the dictionary and model. Closing
the input handles releases the caller's references. Consumers keep their
inputs alive until they close. Serialize access across all instances that
share state. Each segmenter has independent separators. Use `cut` for full
text, `tag` and `lookupTag` on MP and mixed segmenters, and `extract` on
keyword extractors. Empty IDF or stop word files raise an error.

`HMMModel(path)` exposes the four labels as byte values and their start,
transition and emission log weights. Use the `HMM_*` state constants.
`Segmenter.copyModel()` produces an independent editable copy. A successful
`loadModel(path)` replaces start and transition weights and merges supplied
emissions into each map, preserving other keys. Failed reloads leave all
live consumers unchanged. `modelLines(path)` skips blank and comment lines.
`loadEmissions(state, line)` accepts comma-separated `character:weight`
pairs. It returns false on SDK parse rejection. The SDK uses C numeric
conversion and may interpret invalid numbers as zero. `emissions(state)`
returns an unordered snapshot. See `test/model.xl`.

## Raw text and trie

`RuneText(text)` decodes once. Its `at`, `word`, `isAllAscii` and segmenter
`cutRange(input, first, limit)` operations use zero-based scalar indexes.
The limit is exclusive. Range cuts bypass separator splitting, preserve
the original offsets and allow empty ranges. A single word or ASCII test
requires a nonempty range. `PreFilter` iterates runs and individual
separators. At exhaustion, `next()` returns null. Text views for these
operations and the full-text APIs accept embedded NUL. The same applies
to lookups, inserted keys and tags, trie replacements, word graphs and
custom separators. For example, a zero byte can separate a category from a
product name in a trie key. Run `xl run examples/taxonomy.xl` to see how the
category changes the normalization of a term. File paths, dictionary
lines, bulk dictionary records and model configuration lines still reject
embedded NUL. Use `insertUserWord` for a length-delimited key and tag.

`decodeRune(bytes)` returns the first scalar and consumed byte count from
CppJieba. Zero bytes consumed means no rune was decoded. `isSingleWord`
uses the same SDK length rule, including its true result for empty text.
These operations follow the upstream decoder's permissive byte rules.

### Decode a byte stream and copy search hits

`decodeRunes(data)` returns a success flag and a copied array of `Rune`
records. Empty input succeeds. A truncated final rune rejects the whole
sequence, including any complete prefix. CppJieba also accepts some
malformed byte sequences. Do not use this decoder for UTF-8 validation.

Use `RuneText.words(ranges)` to copy multiple hits from a decoded string.
Each `WordRange(first, limit)` is a nonempty half-open rune interval.
Bounds are checked at extraction time, including after edits to a range.
The output preserves overlaps, repetitions and input order. The original
byte and rune offsets survive closing the source. Use `stringsFromWords`
when only the labels are needed. Run `xl run examples/highlights.xl` to
see how to display three ranked hits after a four-byte emoji.

`Trie()` needs no files. Use `insert(key, weight, tag, text)` for an
explicit weight and optional replacement spelling or `Trie.fromEntries`
for parallel key and entry arrays. Duplicate keys replace the old value.
`lookup` and `graph` return copied values, so an alias retains its
replacement spelling after removal or close. `remove` returns false for
missing keys. See `test/trie.xl` and `test/unicode.xl`.
