#include <libfyaml/libfyaml-thread.h>
#ifndef _WIN32
#include "fy-thread.h"
#endif

// One reference for the caller, plus one for each outstanding reservation.
// No xlang values or callbacks are accessed from a libfyaml worker.
typedef struct {
    struct fy_thread_pool *pool;
    atomic_uint refs;
} XlYamlPool;

typedef struct {
    XlYamlDocument *document;
    size_t length;
    unsigned flags;
} XlYamlParseItem;

typedef struct {
    size_t count, filled;
    bool started;
    XlYamlPool *owner;
    struct fy_thread *thread;
    struct fy_thread_work work;
    XlYamlParseItem items[];
} XlYamlBatch;

XL_YAML_API void *xl_yaml_pool_create(unsigned threads)
{
    if (!threads || threads > 64) return NULL;
    XlYamlPool *pool = calloc(1, sizeof(*pool));
    if (!pool) return NULL;
    atomic_init(&pool->refs, 1);
    struct fy_thread_pool_cfg cfg = { .num_threads = threads, .userdata = pool };
    pool->pool = fy_thread_pool_create(&cfg);
    if (!pool->pool) {
        free(pool);
        return NULL;
    }
    return pool;
}

XL_YAML_API void xl_yaml_pool_release(void *handle)
{
    XlYamlPool *pool = handle;
    if (!pool || atomic_fetch_sub_explicit(&pool->refs, 1, memory_order_acq_rel) != 1) return;
#ifndef _WIN32
    // 0.9.6 joins the POSIX workers but omits pthread_key_delete on cleanup.
    // Only read this field from the pinned build's own private header.
    pthread_key_t key = pool->pool->key;
#endif
    fy_thread_pool_destroy(pool->pool);
#ifndef _WIN32
    pthread_key_delete(key);
#endif
    free(pool);
}

XL_YAML_API int xl_yaml_pool_size(void *handle)
{
    XlYamlPool *pool = handle;
    if (!pool) return 0;
    const struct fy_thread_pool_cfg *cfg = fy_thread_pool_get_cfg(pool->pool);
    return cfg && cfg->userdata == pool ? fy_thread_pool_get_num_threads(pool->pool) : 0;
}

XL_YAML_API int xl_yaml_pool_reserved(void *handle, int all)
{
    XlYamlPool *pool = handle;
    return pool && (all ? fy_thread_pool_are_all_reserved(pool->pool) :
                          fy_thread_pool_is_any_reserved(pool->pool));
}

XL_YAML_API void *xl_yaml_batch_new(unsigned count)
{
    if (!count || count > 64) return NULL;
    XlYamlBatch *batch = calloc(1, sizeof(*batch) + count * sizeof(*batch->items));
    if (batch) batch->count = count;
    return batch;
}

XL_YAML_API int xl_yaml_batch_add(void *handle, const char *source, size_t length, unsigned flags)
{
    XlYamlBatch *batch = handle;
    if (!batch || batch->started || batch->filled >= batch->count) return 0;
    XlYamlParseItem *item = &batch->items[batch->filled];
    item->document = prepare_document(source, length);
    if (!item->document) return 0;
    item->length = length;
    item->flags = flags;
    batch->filled++;
    return 1;
}

static void parse_item(void *opaque)
{
    XlYamlParseItem *item = opaque;
    item->document = parse_prepared(item->document, item->length, item->flags, true);
}

XL_YAML_API int xl_yaml_batch_start(void *handle, void *parent, int asynchronous)
{
    XlYamlBatch *batch = handle;
    XlYamlPool *pool = parent;
    if (!pool || !batch || batch->started || batch->filled != batch->count) return -1;
    if (asynchronous) {
        if (batch->count != 1) return -1;
        struct fy_thread *t = fy_thread_reserve(pool->pool);
        if (!t) return 0;
        batch->work.fn = parse_item;
        batch->work.arg = &batch->items[0];
        if (fy_thread_submit_work(t, &batch->work)) {
            fy_thread_unreserve(t);
            return -1;
        }
        atomic_fetch_add_explicit(&pool->refs, 1, memory_order_relaxed);
        batch->thread = t;
        batch->owner = pool;
    } else {
        // The upstream join helper uses stack arrays sized by count.
        // Batches are capped at 64, including the caller's share of work.
        fy_thread_arg_array_join(pool->pool, parse_item, NULL,
                                 batch->items, sizeof(*batch->items), batch->count);
    }
    batch->started = true;
    return 1;
}

static void wait_batch(XlYamlBatch *batch)
{
    if (!batch->thread) return;
    fy_thread_wait_work(batch->thread);
    fy_thread_unreserve(batch->thread);
    batch->thread = NULL;
    xl_yaml_pool_release(batch->owner);
    batch->owner = NULL;
}

XL_YAML_API void *xl_yaml_batch_take(void *handle, unsigned index)
{
    XlYamlBatch *batch = handle;
    if (!batch || !batch->started || index >= batch->count) return NULL;
    wait_batch(batch);
    XlYamlDocument *doc = batch->items[index].document;
    batch->items[index].document = NULL;
    return doc;
}

XL_YAML_API void xl_yaml_batch_close(void *handle)
{
    XlYamlBatch *batch = handle;
    if (!batch) return;
    wait_batch(batch);
    for (size_t i = 0; i < batch->filled; ++i)
        xl_yaml_close(batch->items[i].document);
    free(batch);
}
