#pragma once
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

void *xl_faiss_create(int width, int inner, int lists);
void *xl_faiss_load(const char *filename);
int xl_faiss_save(void *handle, const char *filename);
void xl_faiss_close(void *handle);
int xl_faiss_width(void *handle);
int xl_faiss_lists(void *handle);
int xl_faiss_inner(void *handle);
int xl_faiss_trained(void *handle);
int xl_faiss_probes(void *handle, int probes);
long long xl_faiss_count(void *handle);
int xl_faiss_contains(void *handle, long long id);
int xl_faiss_remove(void *handle, long long id);
int xl_faiss_train(void *handle, const float *data, int length);
int xl_faiss_add(void *handle, const size_t *ids, int count, const float *data, int length);
void *xl_faiss_search(void *handle, const float *data, int length, int k);
void *xl_faiss_subset(void *handle, const float *data, int length, int k,
                      const size_t *labels, int count, int allowed);
int xl_faiss_stride(void *result);
long long xl_faiss_id(void *result, int row, int column);
double xl_faiss_score(void *result, int row, int column);
void xl_faiss_free(void *result);

#ifdef __cplusplus
}
#endif
