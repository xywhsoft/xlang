# jieba

Chinese text segmentation using CppJieba over a C ABI. Create a
`Segmenter` with a directory containing `jieba.dict.utf8`,
`hmm_model.utf8`, `user.dict.utf8`, `idf.utf8` and `stop_words.utf8`.
The delivered resources directory contains the matched upstream inputs.
`cut`, `cutAll`, `cutForSearch`, `cutHMM` and `cutSmall` return tokens with
UTF-8 byte offsets and Unicode scalar positions relative to the source string.
Use the optional HMM parameter to choose dictionary-only segmentation in the
normal and search modes.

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
  the base entry in this instance. The trie retains nodes until close.

Run `examples/dictionary.xl` with `XLANG_JIEBA_DICT` set as above. For the
dictionary tests also set `XLANG_JIEBA_USER_DICT_FIXTURE` and point
`XLANG_JIEBA_BAD_DICT` at `test/bad-dict.utf8`. The package test runner
sets all three automatically. Keep operations on the same instance serialized.
Use `tools/prepare_jieba_sdk.py` to apply the pinned dictionary, TextRank,
trie and keyword fixes before building with `tools/stage_service_extlib.py jieba --cxx`.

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
operations support embedded NUL. Regular dictionary and full-text string
arguments use C strings and reject embedded NUL.

`decodeRune(bytes)` returns the first scalar and consumed byte count from
CppJieba. Zero bytes consumed means no rune was decoded. `isSingleWord`
uses the same SDK length rule, including its true result for empty text.
These operations follow the upstream decoder's permissive byte rules.

`Trie()` needs no files. Use `insert(key, weight, tag, text)` for an
explicit weight and optional replacement spelling or `Trie.fromEntries`
for parallel key and entry arrays. Duplicate keys replace the old value.
`lookup` and `graph` return copied values, so an alias retains its
replacement spelling after removal or close. `remove` returns false for
missing keys. See `test/trie.xl` and `test/unicode.xl`.
