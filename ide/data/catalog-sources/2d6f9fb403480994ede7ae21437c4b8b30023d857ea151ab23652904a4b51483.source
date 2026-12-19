# jieba

Chinese text segmentation using CppJieba over a C ABI. Create a
`Segmenter` with a directory containing `jieba.dict.utf8`,
`hmm_model.utf8`, `user.dict.utf8`, `idf.utf8` and `stop_words.utf8`.
The delivered resources directory contains the matched upstream inputs.
`cut`, `cutAll` and `cutForSearch` return tokens with UTF-8 byte offsets
relative to the source string. Token text remains live after the segmenter
is closed. Use the optional HMM parameter to choose dictionary-only
segmentation in the normal and search modes.

Set `XLANG_JIEBA_DICT` to the staged resource directory to run
`examples/cut.xl` and `test/integration.xl`.
