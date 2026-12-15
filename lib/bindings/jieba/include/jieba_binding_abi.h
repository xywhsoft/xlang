#pragma once
#include <__xl_runtime/xrt_decl.h>

#ifdef __cplusplus
extern "C" {
#endif

int xl_jieba_load_words(void *segmenter, const char *const *words, int count);
int xl_jieba_load_set(void *segmenter, const char *const *words, int count);
int xl_jieba_dict_load_words(void *dictionary, const char *const *words, int count);
int xl_jieba_dict_load_set(void *dictionary, const char *const *words, int count);
xstrview xl_jieba_graph_text(void *graph, const char *text, size_t start, size_t end);
void xl_jieba_graph_node(void *graph, size_t index, unsigned int *scalar,
                         unsigned int *offset, unsigned int *length, size_t *edges);

#ifdef __cplusplus
}
#endif
