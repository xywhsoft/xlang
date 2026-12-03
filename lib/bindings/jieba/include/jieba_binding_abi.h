#pragma once

#ifdef __cplusplus
extern "C" {
#endif

int xl_jieba_load_words(void *segmenter, const char *const *words, int count);

#ifdef __cplusplus
}
#endif
