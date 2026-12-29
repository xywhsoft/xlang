#pragma once

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

void *xl_hnsw_create(int width, int capacity, int inner, int degree, int construction, int ef);
int xl_hnsw_save(void *handle, const char *path);
void *xl_hnsw_load(const char *path, int width, int metric, int ef, long long maxBytes);
void xl_hnsw_close(void *handle);
int xl_hnsw_count(void *handle);
int xl_hnsw_contains(void *handle, long long id);
int xl_hnsw_put(void *handle, long long id, const float *values, int width);
int xl_hnsw_remove(void *handle, long long id);
int xl_hnsw_grow(void *handle, int capacity);
void xl_hnsw_ef(void *handle, int ef);
void *xl_hnsw_query(void *handle, const float *query, int width, int k);
// Labels contain the permitted prefix followed by exclusions. A negative
// prefix length means unrestricted selection before applying exclusions.
void *xl_hnsw_batch(void *handle, const float *values, int length, int k,
                    const size_t *labels, int count, int allowed);
// Rows are borrowed from the batch and must not be freed separately.
void *xl_hnsw_batch_row(void *batch, int index);
void xl_hnsw_batch_free(void *batch);
int xl_hnsw_size(void *hits);
long long xl_hnsw_label(void *hits, int index);
double xl_hnsw_distance(void *hits, int index);
void xl_hnsw_free(void *hits);

#ifdef __cplusplus
}
#endif
