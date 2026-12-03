# 用 Jieba 分词和查找词项

使用 xlang 0.6.2 和 Windows x64 或 Linux x64 发行目录中的 `jieba` 2.0.0（ABI 1）。程序从可执行文件旁的 `extlibs/jieba/resources/` 读取随包提供的五份词典和模型文件。运行下列任意一课时可从课首复制命令。独立构建后，词典目录仍需按相同的相对路径放在程序旁。

## 从句子到词项

1. [切分一句短句](01_cut_a_short_sentence.xl)
2. [读出混合文本中的 UTF-8 字节偏移](02_read_utf8_byte_offsets.xl)
3. [展开适合搜索的短词](03_expand_terms_for_search.xl)
4. [比较全模式与搜索模式](04_compare_full_and_search_modes.xl)
5. [比较词典模式和 HMM 模式](05_compare_dictionary_and_hmm.xl)

`cut` 返回一组切分词。搜索和全模式可以返回覆盖同一段原文的多个词项。每个 `Token` 都保留词项文字和从零开始的 UTF-8 字节偏移。课例以随发行包提供的词典为准。 `cut` 和 `cutForSearch` 默认启用 HMM，可以传入 `false` 仅用词典。 [CppJieba v5.6.7 用法](https://github.com/yanyiwu/cppjieba/tree/v5.6.7)

## 处理多条文本

6. [复用一个分词器读取多个标题](06_reuse_one_segmenter_for_multiple_titles.xl)
7. [关闭词典后读取已有词项](07_read_tokens_after_close.xl)
8. [处理空文本](08_handle_an_empty_input.xl)
9. [处理文本中间的零字节并继续分词](09_recover_from_text_with_a_nul_byte.xl)
10. [根据词项匹配标题](10_search_two_titles_by_term.xl)

原版示例在两端的 `examples/extlibs/data_format/jieba.xl` 与 `extlibs/jieba/examples/cut.xl`。这两份脚本从 `XLANG_JIEBA_DICT` 读取词典目录，演示切分句子和核对词项位置，对应第 1、2 课。
