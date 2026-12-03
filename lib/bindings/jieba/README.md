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

Set `XLANG_JIEBA_DICT` to the staged resource directory to run
`examples/cut.xl` and `test/integration.xl`.
