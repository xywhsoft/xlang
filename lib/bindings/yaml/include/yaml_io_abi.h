#pragma once

#include <stdint.h>
#include <stddef.h>
#include <__xl_runtime/xrt_decl.h>

struct fy_node;
void xl_yaml_scan_field_ex(struct fy_node *base, const char *format, size_t size, size_t offset, int exact,
                           int *kind, size_t *next, int64_t *s, uint64_t *u, double *real, xbytesview *bytes);
void xl_yaml_scan_field(struct fy_node *base, const char *format, size_t size, size_t offset,
                        int *kind, size_t *next, int64_t *s, uint64_t *u, double *real, xbytesview *bytes);

typedef struct {
    xrtownershipref reference;
    bool (*Hold)(const void *);
    bool (*Drop)(const void *);
} XlYamlOwner;

typedef int (*XlYamlInput)(void *buffer, int capacity, void *context);
typedef int (*XlYamlOutput)(int kind, const char *text, size_t length, void *context);

size_t xl_yaml_set_minimum(unsigned bucket_bits, unsigned bloom_bits);
void *xl_yaml_set_indexed(size_t capacity, unsigned bucket_bits, unsigned bloom_bits);
int64_t xl_yaml_set_unused(void *handle);
void *xl_yaml_set_open(size_t capacity);
void xl_yaml_set_close(void *handle);
unsigned xl_yaml_set_caps(void *handle);
size_t xl_yaml_set_count(void *handle);
int xl_yaml_set_key(void *handle, const uint8_t *a, size_t n, const uint8_t *b, size_t m, int add);
int xl_yaml_set_reset(void *handle);

const char *xl_yaml_blake3_backend(const char *previous);
int xl_yaml_blake3_open(const char *backend, int threads, int mode, const uint8_t *seed, size_t size, void **out);
void xl_yaml_blake3_close(void *hasher);
void xl_yaml_blake3_reset(void *hasher);
void xl_yaml_blake3_update(void *hasher, const uint8_t *data, size_t size);
void xl_yaml_blake3_finish(void *hasher, xbytesview *out);
void xl_yaml_blake3_hash(void *hasher, const uint8_t *data, size_t size, xbytesview *out);
int xl_yaml_blake3_file(void *hasher, const char *path);

const char *xl_yaml_allocator_next(const char *previous);
int xl_yaml_allocator_available(const char *name);
int64_t xl_yaml_aligned_size(size_t size, size_t alignment);
void *xl_yaml_heap_create(void);
void *xl_yaml_heap_limited(unsigned max_groups);
void *xl_yaml_heap_mapped(size_t minimum, unsigned max_groups);
void *xl_yaml_heap_segmented(size_t minimum, unsigned max_groups);
unsigned xl_yaml_heap_caps(void *handle);
int xl_yaml_heap_usage(void *handle, int all, size_t *groups, size_t *blocks, size_t *payload,
                       size_t *units, size_t *used, size_t *available, size_t *total);
int xl_yaml_heap_dump(void *handle);
int xl_yaml_heap_segments(void *handle, size_t *count, size_t *used, size_t *reserved);
void *xl_yaml_heap_group(void *handle);
unsigned xl_yaml_heap_capacity(void *handle);
int xl_yaml_heap_set_limit(void *handle, unsigned limit);
unsigned xl_yaml_heap_groups(void *handle);
void xl_yaml_heap_close(void *handle);
size_t xl_yaml_heap_count(void *handle);
size_t xl_yaml_heap_reset(void *handle);
void xl_yaml_heap_trim(void *handle);
int xl_yaml_block_valid(void *handle);
void *xl_yaml_heap_allocate(void *handle, size_t length, size_t alignment);
int xl_yaml_block_write(void *handle, size_t offset, const uint8_t *data, size_t length);
void xl_yaml_block_snapshot(void *handle, xbytesview *view);
void xl_yaml_block_close(void *handle);
void *xl_yaml_arena_aligned(size_t capacity, size_t alignment);
void *xl_yaml_arena_open(size_t capacity, int in_place);
void xl_yaml_arena_close(void *handle);
unsigned xl_yaml_arena_caps(void *handle);
size_t xl_yaml_arena_available(void *handle);
int xl_yaml_arena_store(void *handle, const uint8_t *a, size_t n, const uint8_t *b, size_t m,
                        size_t alignment, int pair, size_t *offset);
int xl_yaml_arena_reserve(void *handle, size_t n, size_t alignment, size_t *offset);
int xl_yaml_arena_write(void *handle, size_t offset, const uint8_t *data, size_t count);
void xl_yaml_arena_snapshot(void *handle, int *ok, xbytesview *view);
void xl_yaml_arena_reset(void *handle);
void xl_yaml_arena_trim(void *handle);
void xl_yaml_arena_dump(void *handle);

int xl_yaml_input_copy(void *buffer, int capacity, const void *data, size_t length);
void *xl_yaml_reader_input(unsigned flags, XlYamlInput input, void *context, const XlYamlOwner *owner);
void *xl_yaml_trees_open(unsigned flags);
void *xl_yaml_trees_output(unsigned flags, unsigned extra, XlYamlOutput output,
                           void *context, const XlYamlOwner *owner);
void xl_yaml_trees_close(void *writer);
int xl_yaml_trees_failed(void *writer);
int xl_yaml_trees_busy(void *writer);
void *xl_yaml_trees_take(void *writer);
struct fy_node;
int xl_yaml_fragment_write(struct fy_node *node, unsigned flags, unsigned extra, XlYamlOutput output, void *context);
struct fy_document_iterator;
int xl_yaml_walk_write(struct fy_document_iterator *walk, unsigned flags, unsigned extra, XlYamlOutput output, void *context);
int xl_yaml_reader_write(void *reader, unsigned flags, unsigned extra, XlYamlOutput output, void *context);
void *xl_yaml_writer_output(unsigned flags, unsigned extra, XlYamlOutput output, void *context, const XlYamlOwner *owner);
int xl_yaml_writer_end_output(void *emitter);
int xl_yaml_reader_reset_input(void *reader, XlYamlInput input, void *context, const XlYamlOwner *owner);
int xl_yaml_reader_busy(void *reader);
int xl_yaml_writer_busy(void *emitter);
