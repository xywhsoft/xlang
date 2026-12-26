#pragma once
#include <__xl_runtime/xrt_decl.h>

#ifdef __cplusplus
extern "C" {
#endif

void *xl_spm_load(const char *data, size_t size);
void xl_spm_close(void *handle);
int xl_spm_size(void *handle);
int xl_spm_special(void *handle, int kind);
int xl_spm_lookup(void *handle, const char *piece, size_t size);
xstrview xl_spm_piece(void *handle, int id);
void *xl_spm_encode(void *handle, const char *text, size_t size);
void *xl_spm_normalize(void *handle, const char *text, size_t size);
void *xl_spm_decode(void *handle, const int *ids, int count);
void *xl_spm_buffer(void);
int xl_spm_append(void *result, const char *piece, size_t size);
int xl_spm_decode_pieces(void *handle, void *result);
int xl_spm_count(void *result);
int xl_spm_field(void *result, int index, int field);
xstrview xl_spm_text(void *result, int index, int field);
void xl_spm_free(void *result);

#ifdef __cplusplus
}
#endif
