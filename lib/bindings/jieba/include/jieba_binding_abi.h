#pragma once
#include <__xl_runtime/xrt_decl.h>

#ifdef __cplusplus
extern "C" {
#endif

int xl_jieba_load_words(void *segmenter, const char *const *words, int count);
int xl_jieba_load_set(void *segmenter, const char *const *words, int count);
int xl_jieba_dict_load_words(void *dictionary, const char *const *words, int count);
int xl_jieba_dict_load_set(void *dictionary, const char *const *words, int count);
void *xl_jieba_runes_open(xstrview source);
void xl_jieba_rune_info(void *handle, size_t index, unsigned int *scalar,
                        unsigned int *offset, unsigned int *length);
void xl_jieba_decode_rune(xbytesview data, unsigned int *scalar, unsigned int *length);
int xl_jieba_single_word(xstrview text);
xstrview xl_jieba_word_view(void *items, size_t index);
void *xl_jieba_filter_open(xstrview text, xstrview symbols);
xstrview xl_jieba_graph_text(void *graph, const char *text, size_t start, size_t end);
void xl_jieba_graph_node(void *graph, size_t index, unsigned int *scalar,
                         unsigned int *offset, unsigned int *length, size_t *edges);

#ifdef __cplusplus
}
#endif
