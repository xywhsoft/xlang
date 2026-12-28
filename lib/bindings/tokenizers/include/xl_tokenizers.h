#pragma once
#include <__xl_runtime/xrt_decl.h>

#ifdef __cplusplus
extern "C" {
#endif

void *xl_tok_load(const char *data, size_t size);
int xl_tok_ready(void *model);
void xl_tok_close(void *model);
xstrview xl_tok_text(void *model);
long long xl_tok_size(void *model, int added);
long long xl_tok_lookup(void *model, const char *token, size_t size);
int xl_tok_name(void *model, long long id);
int xl_tok_json(void *model);
int xl_tok_truncate(void *model, int length, int stride, int strategy, int left);
int xl_tok_pad(void *model, int length, long long id, int left, int type_id);
void *xl_tok_encode(void *model, const char *first, size_t first_len,
                    const char *second, size_t second_len, int pair, int special);
typedef struct xl_tok_input {
    xstrview first;
    xstrview second;
} xl_tok_input;

int xl_tok_batch_pad(void *model, long long id, int left, int type_id, int multiple);
void *xl_tok_batch(void *model, const xl_tok_input *items, int count, int pair, int special);
/* Each item is borrowed from the batch. Only xl_tok_batch_free releases it. */
void *xl_tok_batch_item(void *batch, int index);
void xl_tok_batch_free(void *batch);
int xl_tok_decode(void *model, const size_t *ids, int count, int skip);
int xl_tok_windows(void *result);
int xl_tok_length(void *result, int window);
long long xl_tok_field(void *result, int window, int index, int field);
xstrview xl_tok_token(void *result, int window, int index);
void xl_tok_free(void *result);

#ifdef __cplusplus
}
#endif
