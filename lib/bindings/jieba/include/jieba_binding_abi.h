#pragma once
#include <stdint.h>
#include <__xl_runtime/xrt_decl.h>

#ifdef __cplusplus
extern "C" {
#endif

void *xl_jieba_debug_word(xstrview text, unsigned int offset);
void *xl_jieba_debug_rune(unsigned int scalar, unsigned int offset, unsigned int length);
void *xl_jieba_debug_keyword(xstrview text, double weight, int rank, const size_t *offsets, int count);
xstrview xl_jieba_input_value(void *input);
void *xl_jieba_input_buffer(xbytesview source, int chunks);
int xl_jieba_input_feed(void *handle, xbytesview source, int finished);
int xl_jieba_wide_path(const char *path, void **output);
int xl_jieba_load_words(void *segmenter, const char *const *words, int count);
int xl_jieba_load_set(void *segmenter, const char *const *words, int count);
int xl_jieba_dict_load_words(void *dictionary, const char *const *words, int count);
int xl_jieba_dict_load_set(void *dictionary, const char *const *words, int count);
void *xl_jieba_cut_precise_view(void *handle, xstrview text, int hmm);
void *xl_jieba_cut_all_view(void *handle, xstrview text);
void *xl_jieba_cut_search_view(void *handle, xstrview text, int hmm);
void *xl_jieba_cut_hmm_view(void *handle, xstrview text);
void *xl_jieba_cut_small_view(void *handle, xstrview text, size_t limit);
void *xl_jieba_tag_view(void *handle, xstrview text);
void *xl_jieba_lookup_tag_view(void *handle, xstrview text);
void *xl_jieba_extract_view(void *handle, xstrview text, size_t limit);
void *xl_jieba_text_rank_extract_view(void *handle, xstrview text, size_t limit, size_t span, size_t rounds);
void *xl_jieba_mp_cut_view(void *handle, xstrview text, size_t limit);
void *xl_jieba_mp_tag_view(void *handle, xstrview text);
void *xl_jieba_mp_lookup_view(void *handle, xstrview text);
void *xl_jieba_full_cut_view(void *handle, xstrview text);
void *xl_jieba_hmm_cut_view(void *handle, xstrview text);
void *xl_jieba_mix_cut_view(void *handle, xstrview text, int hmm);
void *xl_jieba_mix_tag_view(void *handle, xstrview text);
void *xl_jieba_mix_lookup_view(void *handle, xstrview text);
void *xl_jieba_query_cut_view(void *handle, xstrview text, int hmm);
void *xl_jieba_tfidf_extract_view(void *handle, xstrview text, size_t limit);
xstrview xl_jieba_tag_text_view(void *items, size_t index);
xstrview xl_jieba_keyword_view(void *items, size_t index);
int xl_jieba_find_view(void *handle, xstrview word_view);
int xl_jieba_insert_view(void *handle, xstrview word_view, int frequency, xstrview tag_view);
int xl_jieba_delete_view(void *handle, xstrview word_view, xstrview tag_view);
int xl_jieba_reset_separators_view(void *handle, xstrview symbols_view);
xstrview xl_jieba_tag_name_view(void *handle, size_t index);
xstrview xl_jieba_string_data_view(void *handle);
int xl_jieba_refresh_dictionary(const char *path);
int xl_jieba_evict_dictionary(const char *path);
int xl_jieba_dict_find_view(void *handle, xstrview word_view);
int xl_jieba_dict_insert_view(void *handle, xstrview word_view, int frequency, xstrview tag_view);
int xl_jieba_dict_delete_view(void *handle, xstrview word_view, xstrview tag_view);
int xl_jieba_dict_separators_view(void *handle, xstrview symbols_view);
void *xl_jieba_dict_cut_view(void *handle, xstrview text_view, size_t limit);
void *xl_jieba_dict_full_view(void *handle, xstrview text_view);
void *xl_jieba_dict_tag_view(void *handle, xstrview text_view);
void *xl_jieba_dict_lookup_tag_view(void *handle, xstrview text_view);
int xl_jieba_lookup_view(void *handle, xstrview text_view, void **out);
xstrview xl_jieba_entry_tag_view(void *handle);
void *xl_jieba_graph_view(void *handle, xstrview text_view, size_t limit);
int xl_jieba_trie_insert_view(void *handle, xstrview key_view, xstrview text_view, double weight, xstrview tag_view);
int xl_jieba_trie_delete_view(void *handle, xstrview key_view);
int xl_jieba_trie_lookup_view(void *handle, xstrview key_view, void **out);
void *xl_jieba_trie_graph_view(void *handle, xstrview text_view, size_t limit);
xstrview xl_jieba_trie_text_view(void *handle);
int xl_jieba_mp_reset_view(void *handle, xstrview symbols_view);
int xl_jieba_full_reset_view(void *handle, xstrview symbols_view);
int xl_jieba_hmm_reset_view(void *handle, xstrview symbols_view);
int xl_jieba_mix_reset_view(void *handle, xstrview symbols_view);
int xl_jieba_query_reset_view(void *handle, xstrview symbols_view);
void *xl_jieba_runes_open(xstrview source);
void xl_jieba_decode_runes(xbytesview source, void **items, int *valid);
void *xl_jieba_words_in_ranges(void *handle, const uint32_t *bounds, int count);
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
