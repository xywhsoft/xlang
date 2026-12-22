#include <libfyaml/libfyaml-atomics.h>
#include <libfyaml/libfyaml-thread.h>
#ifndef _WIN32
#include "fy-thread.h"
#endif

// One reference for the caller, plus one for each outstanding reservation.
// No xlang values or callbacks are accessed from a libfyaml worker.
typedef struct {
    struct fy_thread_pool *pool;
    FY_ATOMIC(uint64_t) completed;
    atomic_uint refs;
} XlYamlPool;

typedef struct {
    XlYamlPool *pool;
    atomic_bool ready;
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
    atomic_init(&pool->completed, 0);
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

XL_YAML_API uint64_t xl_yaml_pool_take_completed(void *handle)
{
    XlYamlPool *pool = handle;
    // One consumer on the control thread. Increments between the SDK's
    // load and subtraction remain in the next sample.
    return pool ? fy_atomic_get_and_clear_counter(&pool->completed) : 0;
}

XL_YAML_API int xl_yaml_batch_ready(void *handle, unsigned spins)
{
    XlYamlBatch *batch = handle;
    if (!batch || !batch->thread || spins > 4096) return -1;
    while (!atomic_load_explicit(&batch->items[0].ready, memory_order_acquire)) {
        if (!spins) return 0;
        --spins;
        fy_cpu_relax();
    }
    return 1;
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
    atomic_init(&item->ready, false);
    item->length = length;
    item->flags = flags;
    batch->filled++;
    return 1;
}

static void assign_pool(XlYamlBatch *batch, XlYamlPool *pool)
{
    for (size_t i = 0; i < batch->count; i++)
        batch->items[i].pool = pool;
}

static void parse_item(void *opaque)
{
    XlYamlParseItem *item = opaque;
#ifdef XL_YAML_TEST_PARSE_GATE
    extern void xl_yaml_test_before_parse(void);
    xl_yaml_test_before_parse();
#endif
    item->document = parse_prepared(item->document, item->length, item->flags, true);
    fy_atomic_fetch_add(&item->pool->completed, 1);
    atomic_store_explicit(&item->ready, true, memory_order_release);
}

XL_YAML_API int xl_yaml_batch_start(void *handle, void *parent, int asynchronous)
{
    XlYamlBatch *batch = handle;
    XlYamlPool *pool = parent;
    if (!pool || !batch || batch->started || batch->filled != batch->count) return -1;
    assign_pool(batch, pool);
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

// The join helpers wait for both local and submitted work. Nothing below
// outlives the calling stack. Results stay in their original batch slots.
typedef struct {
    XlYamlBatch *batch;
    atomic_uint next;
} XlYamlQueue;

static void parse_queue(void *opaque)
{
    XlYamlQueue *queue = opaque;
    for (;;) {
        unsigned i = atomic_fetch_add_explicit(&queue->next, 1, memory_order_relaxed);
        if (i >= queue->batch->count) break;
        parse_item(&queue->batch->items[i]);
    }
}

typedef struct {
    XlYamlParseItem *item;
    size_t minimum;
} XlYamlTask;

static void parse_task(void *opaque)
{
    parse_item(((XlYamlTask *)opaque)->item);
}

static bool may_offload(const void *opaque)
{
    const XlYamlTask *task = opaque;
    return task->item->length >= task->minimum;
}

XL_YAML_API int xl_yaml_batch_join(void *handle, void *parent, int policy, size_t min_worker_bytes)
{
    XlYamlBatch *batch = handle;
    XlYamlPool *pool = parent;
    if (!pool || !batch || batch->started || batch->filled != batch->count ||
        min_worker_bytes > 16777216 || (policy != 3 && min_worker_bytes)) return 0;
    assign_pool(batch, pool);
    switch (policy) {
    case 1: {
        XlYamlQueue queue = { .batch = batch };
        atomic_init(&queue.next, 0);
        size_t runners = (size_t)xl_yaml_pool_size(parent) + 1;
        if (runners > batch->count) runners = batch->count;
        fy_thread_arg_join(pool->pool, parse_queue, NULL, &queue, runners);
        break;
    }
    case 2: {
        // Stable descending order. Move pointers, never prepared documents.
        void *ordered[64];
        for (size_t i = 0; i < batch->count; ++i) {
            XlYamlParseItem *item = &batch->items[i];
            size_t j = i;
            while (j && ((XlYamlParseItem *)ordered[j - 1])->length < item->length) {
                ordered[j] = ordered[j - 1];
                --j;
            }
            ordered[j] = item;
        }
        fy_thread_args_join(pool->pool, parse_item, NULL, ordered, batch->count);
        break;
    }
    case 3: {
        struct fy_thread_work works[64] = {0};
        XlYamlTask tasks[64];
        for (size_t i = 0; i < batch->count; ++i) {
            tasks[i] = (XlYamlTask){ &batch->items[i], min_worker_bytes };
            works[i].fn = parse_task;
            works[i].arg = &tasks[i];
        }
        fy_thread_work_join(pool->pool, works, batch->count, may_offload);
        break;
    }
    default:
        return 0;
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
