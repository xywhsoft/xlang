#include <limits.h>
#ifdef _WIN32
#include <windows.h>
#endif
#include <libfyaml/libfyaml-align.h>
#include <libfyaml/libfyaml-allocator.h>

typedef struct {
    struct fy_allocator *allocator;
    int tag;
    uint8_t *storage;
    uint8_t *base;
    size_t capacity, used;
    size_t alignment, prefix;
} XlYamlArena;

XL_YAML_API const char *xl_yaml_allocator_next(const char *previous)
{
    if (previous && !*previous) previous = NULL;
    return fy_allocator_iterate(&previous);
}

XL_YAML_API int xl_yaml_allocator_available(const char *name)
{
    return name && *name && fy_allocator_is_available(name);
}

XL_YAML_API void xl_yaml_arena_close(void *handle)
{
    XlYamlArena *arena = handle;
    if (!arena) return;
    if (arena->allocator) {
        if (arena->tag >= 0) fy_allocator_release_tag(arena->allocator, arena->tag);
        fy_allocator_destroy(arena->allocator);
    }
    if (arena->alignment == FY_CACHELINE_SIZE) fy_cacheline_free(arena->storage);
    else if (arena->alignment) fy_align_free(arena->storage);
    else free(arena->storage);
    free(arena);
}

XL_YAML_API int64_t xl_yaml_aligned_size(size_t size, size_t alignment)
{
    if (!alignment || (alignment & (alignment - 1)) || alignment > PTRDIFF_MAX ||
        size > (size_t)PTRDIFF_MAX - (alignment - 1)) return -1;
    return (int64_t)fy_size_t_align(size, alignment);
}

static XlYamlArena *arena_create(size_t capacity, int in_place, size_t alignment)
{
    if (capacity < FY_LINEAR_ALLOCATOR_IN_PLACE_MIN_SIZE || capacity > PTRDIFF_MAX) return NULL;
    XlYamlArena *arena = calloc(1, sizeof(*arena));
    if (!arena) return NULL;
    arena->tag = FY_ALLOC_TAG_ERROR;
    arena->alignment = alignment;
    if (alignment == FY_CACHELINE_SIZE) arena->storage = fy_cacheline_alloc(capacity);
    else if (alignment) arena->storage = fy_align_alloc(alignment, capacity);
    else arena->storage = calloc(1, capacity);
    if (!arena->storage) goto fail;
    struct fy_linear_allocator_cfg cfg = { .buf = arena->storage, .size = capacity };
    arena->allocator = in_place ? fy_linear_allocator_create_in_place(arena->storage, capacity)
                                : fy_allocator_create("linear", &cfg);
    if (!arena->allocator || fy_allocator_set_tag_count(arena->allocator, 1) ||
        fy_allocator_get_tag_count(arena->allocator) != 1) goto fail;
    arena->tag = fy_allocator_get_tag(arena->allocator);
    if (arena->tag < 0) goto fail;
    // The pinned linear allocator stores its control block at the front.
    // Its public linear view starts immediately after that block.
    size_t size = 0;
    arena->base = (uint8_t *)fy_allocator_get_tag_single_linear(arena->allocator, arena->tag, &size);
    if (!arena->base || size || arena->base < arena->storage || arena->base >= arena->storage + capacity)
        goto fail;
    arena->capacity = capacity - (size_t)(arena->base - arena->storage);
    return arena;
fail:
    xl_yaml_arena_close(arena);
    return NULL;
}

XL_YAML_API void *xl_yaml_arena_open(size_t capacity, int in_place)
{
    return arena_create(capacity, in_place, 0);
}

/* Align the payload after the SDK's hidden control block. Keep its padding
 * out of snapshots and count only the requested capacity as available. */
XL_YAML_API void *xl_yaml_arena_aligned(size_t capacity, size_t alignment)
{
    if (!capacity || alignment < sizeof(void *)) return NULL;
    int64_t head = xl_yaml_aligned_size(FY_LINEAR_ALLOCATOR_IN_PLACE_MIN_SIZE, alignment);
    if (head < 0 || capacity > (size_t)PTRDIFF_MAX - (size_t)head) return NULL;
    int64_t size = xl_yaml_aligned_size(capacity + (size_t)head, alignment);
    if (size < 0) return NULL;
    XlYamlArena *arena = arena_create((size_t)size, 1, alignment);
    if (!arena) return NULL;
    uint8_t *base = fy_ptr_align(arena->base, alignment);
    arena->prefix = (size_t)(base - arena->base);
    if (arena->prefix > arena->capacity || capacity > arena->capacity - arena->prefix) {
        xl_yaml_arena_close(arena);
        return NULL;
    }
    arena->base = base;
    arena->capacity = capacity;
    return arena;
}

XL_YAML_API unsigned xl_yaml_arena_caps(void *handle)
{
    XlYamlArena *arena = handle;
    return fy_allocator_get_caps(arena->allocator);
}

XL_YAML_API size_t xl_yaml_arena_available(void *handle)
{
    XlYamlArena *arena = handle;
    return arena->capacity - arena->used;
}

// Check alignment and size before allowing the SDK to do pointer arithmetic.
static bool arena_room(XlYamlArena *arena, size_t n, size_t alignment)
{
    if (!alignment || (alignment & (alignment - 1))) return false;
    size_t left = arena->capacity - arena->used;
    size_t padding = (-(uintptr_t)(arena->base + arena->used)) & (alignment - 1);
    return n <= left && padding <= left - n;
}

static int arena_record(XlYamlArena *arena, const void *ptr, size_t n, size_t *offset)
{
    if (!ptr || !fy_allocator_contains(arena->allocator, arena->tag, ptr)) return 0;
    if ((const uint8_t *)ptr < arena->base) return 0;
    *offset = (size_t)((const uint8_t *)ptr - arena->base);
    if (*offset < arena->used || *offset > arena->capacity || n > arena->capacity - *offset) return 0;
    /* Aligned allocations do not zero their storage. Clear every gap
     * before it becomes visible, including after a reset. */
    if (*offset > arena->used) memset(arena->base + arena->used, 0, *offset - arena->used);
    arena->used = *offset + n;
    return 1;
}

XL_YAML_API int xl_yaml_arena_store(void *handle, const uint8_t *a, size_t n, const uint8_t *b, size_t m,
                                    size_t alignment, int pair, size_t *offset)
{
    XlYamlArena *arena = handle;
    *offset = 0;
    if ((!a && n) || (!b && m) || (!pair && m) || n > SIZE_MAX - m || !arena_room(arena, n + m, alignment))
        return 0;
    if (!n && !m) {
        *offset = arena->used;
        return 1;
    }
    /* The first allocation also skips any prefix after the control block.
     * The allocator repeats this step after reset. */
    if (!arena->used && alignment < arena->alignment) alignment = arena->alignment;
    const void *ptr;
    if (pair && n && m) {
        struct iovec parts[] = { { (void *)a, n }, { (void *)b, m } };
        ptr = fy_allocator_storev(arena->allocator, arena->tag, parts, 2, alignment);
    } else {
        ptr = fy_allocator_store(arena->allocator, arena->tag, n ? a : b, n + m, alignment);
    }
    return arena_record(arena, ptr, n + m, offset);
}

XL_YAML_API int xl_yaml_arena_reserve(void *handle, size_t n, size_t alignment, size_t *offset)
{
    XlYamlArena *arena = handle;
    *offset = 0;
    if (!n || !arena_room(arena, n, alignment)) return 0;
    if (!arena->used && alignment < arena->alignment) alignment = arena->alignment;
    void *ptr = fy_allocator_alloc(arena->allocator, arena->tag, n, alignment);
    if (!arena_record(arena, ptr, n, offset)) return 0;
    memset(ptr, 0, n);
    return 1;
}

XL_YAML_API int xl_yaml_arena_write(void *handle, size_t offset, const uint8_t *data, size_t count)
{
    XlYamlArena *arena = handle;
    if ((!data && count) || offset > arena->used || count > arena->used - offset) return 0;
    if (count) memcpy(arena->base + offset, data, count);
    return 1;
}

XL_YAML_API void xl_yaml_arena_snapshot(void *handle, int *ok, xbytesview *view)
{
    XlYamlArena *arena = handle;
    *ok = 0;
    view->Data = NULL;
    view->Size = 0;
    size_t physical = arena->used ? arena->prefix + arena->used : 0;
    if (fy_allocator_get_tag_linear_size(arena->allocator, arena->tag) != (ssize_t)physical)
        return;
    view->Data = arena->base;
    view->Size = arena->used;
    *ok = 1;
}

XL_YAML_API void xl_yaml_arena_reset(void *handle)
{
    XlYamlArena *arena = handle;
    // Clear previously used bytes so alignment gaps cannot expose old data.
    if (arena->used) memset(arena->base, 0, arena->used);
    fy_allocator_reset_tag(arena->allocator, arena->tag);
    arena->used = 0;
}

XL_YAML_API void xl_yaml_arena_trim(void *handle)
{
    XlYamlArena *arena = handle;
    fy_allocator_trim_tag(arena->allocator, arena->tag);
}

XL_YAML_API void xl_yaml_arena_dump(void *handle)
{
    XlYamlArena *arena = handle;
    fy_allocator_dump(arena->allocator);
}

// Private layouts and implementations are pinned by stage_yaml_extlib.py.
#include "fy-allocator-malloc.h"
#include "fy-allocator-mremap.h"

_Static_assert(FY_MALLOC_TAG_MAX == FY_MREMAP_TAG_MAX, "Review group limits");

// libfyaml reserves tag zero. Each open group owns a separate tag and
// retains the pool until close and release of its last outstanding block.
typedef struct {
    struct fy_allocator *allocator;
    unsigned groups;
    unsigned limit;
    size_t live, payload;
    bool segmented;
    bool mapped;
} XlYamlHeapPool;

typedef struct {
    XlYamlHeapPool *pool;
    int tag;
    bool closed;
    size_t live, payload;
    struct XlYamlBlock *first;
} XlYamlHeap;

typedef struct XlYamlBlock {
    XlYamlHeap *owner;
    struct fy_malloc_entry *entry;
    uint8_t *data;
    size_t length;
    struct XlYamlBlock *prev, *next;
} XlYamlBlock;

static void destroy_heap(XlYamlHeap *heap)
{
    XlYamlHeapPool *pool = heap->pool;
    fy_allocator_release_tag(pool->allocator, heap->tag);
    free(heap);
    if (--pool->groups == 0) {
        fy_allocator_destroy(pool->allocator);
        free(pool);
    }
}

static XlYamlHeap *heap_group(XlYamlHeapPool *pool)
{
    if (pool->groups >= pool->limit) return NULL;
    XlYamlHeap *heap = calloc(1, sizeof(*heap));
    if (!heap) return NULL;
    heap->tag = fy_allocator_get_tag(pool->allocator);
    if (heap->tag < 0) {
        free(heap);
        return NULL;
    }
    heap->pool = pool;
    pool->groups++;
    return heap;
}

static void *create_heap(unsigned max_groups, const struct fy_mremap_allocator_cfg *segments)
{
    // Keep the SDK's default table. Shrinking the 0.9.6 malloc table
    // discards higher tags, even those with live entries. Enforce a quota
    // on reservations so that resizing cannot relocate or free user data.
    if (!max_groups || max_groups >= FY_MALLOC_TAG_MAX) return NULL;
    XlYamlHeapPool *pool = calloc(1, sizeof(*pool));
    if (!pool) return NULL;
    pool->segmented = segments != NULL;
    pool->mapped = segments && segments->arena_type == FYMRAT_MMAP;
    pool->allocator = fy_allocator_create(segments ? "mremap" : "malloc", segments);
    unsigned required = segments ? FYACF_CAN_FREE_TAG : FYACF_CAN_FREE_INDIVIDUAL;
    if (pool->allocator &&
        (fy_allocator_get_caps(pool->allocator) & required) &&
        fy_allocator_get_tag_count(pool->allocator) == FY_MALLOC_TAG_MAX) {
        pool->limit = max_groups;
        XlYamlHeap *first = heap_group(pool);
        if (first) return first;
    }
    if (pool->allocator) fy_allocator_destroy(pool->allocator);
    free(pool);
    return NULL;
}

XL_YAML_API void *xl_yaml_heap_limited(unsigned max_groups)
{
    return create_heap(max_groups, NULL);
}

XL_YAML_API void *xl_yaml_heap_segmented(size_t minimum, unsigned max_groups)
{
    if (!minimum || minimum > INT_MAX) return NULL;
    // In 0.9.6 reset_tag drops the arenas but retains the geometric growth
    // target. Use the requested size (at least minimum) on every miss.
    const struct fy_mremap_allocator_cfg cfg = {
        .minimum_arena_size = minimum, .big_alloc_threshold = 1, .arena_type = FYMRAT_MALLOC,
    };
    return create_heap(max_groups, &cfg);
}

XL_YAML_API void *xl_yaml_heap_mapped(size_t minimum, unsigned max_groups)
{
    if (!minimum || minimum > INT_MAX) return NULL;
    // A threshold of one prevents growth or relocation after trimming.
    // The default balloon ratio is 32. Ask for the smallest practical
    // over-allocation because Windows commits the initial mapping in full.
    const struct fy_mremap_allocator_cfg cfg = {
        .minimum_arena_size = minimum, .big_alloc_threshold = 1,
        .arena_type = FYMRAT_MMAP, .balloon_ratio = 1.000001f,
    };
    return create_heap(max_groups, &cfg);
}

XL_YAML_API unsigned xl_yaml_heap_caps(void *handle)
{
    XlYamlHeap *heap = handle;
    return heap && !heap->closed ? fy_allocator_get_caps(heap->pool->allocator) : 0;
}

// Use the tag totals for both scopes. Top-level totals also include
// allocator internals, and are not filtered when a single tag is requested.
XL_YAML_API int xl_yaml_heap_usage(void *handle, int all, size_t *groups, size_t *blocks,
                                   size_t *payload, size_t *units, size_t *used, size_t *available,
                                   size_t *total)
{
    XlYamlHeap *heap = handle;
    if (!groups || !blocks || !payload || !units || !used || !available || !total) return 0;
    *groups = *blocks = *payload = *units = *used = *available = *total = 0;
    if (!heap || heap->closed) return 0;
    XlYamlHeapPool *pool = heap->pool;
    struct fy_allocator_info *info = fy_allocator_get_info(pool->allocator, all ? FY_ALLOC_TAG_NONE : heap->tag);
    if (!info) return 0;
    size_t count = 0, allocations = 0, occupied = 0, unused = 0, reserved = 0;
    for (unsigned i = 0; i < info->num_tag_infos; ++i) {
        const struct fy_allocator_tag_info *tag = &info->tag_infos[i];
        if (!tag->tag) continue;  // Reserved by the SDK, never handed to a ByteAllocator.
        if (!all && tag->tag != heap->tag) continue;
        ++count;
        allocations += tag->num_arena_infos;
        occupied += tag->used;
        unused += tag->free;
        reserved += tag->total;
    }
    free(info);
    if (count != (all ? pool->groups : 1)) return 0;
    *groups = count;
    *blocks = all ? pool->live : heap->live;
    *payload = all ? pool->payload : heap->payload;
    *units = allocations;
    *used = occupied;
    *available = unused;
    *total = reserved;
    return 1;
}

XL_YAML_API int xl_yaml_heap_dump(void *handle)
{
    XlYamlHeap *heap = handle;
    if (!heap || heap->closed) return 0;
    if (!heap->pool->segmented) {
        fy_allocator_dump(heap->pool->allocator);
        return 1;
    }

    // The pinned mremap dump divides by zero for unused tags. Emit the
    // group sizes from the same allocator, including empty active groups.
    struct fy_allocator_info *info = fy_allocator_get_info(heap->pool->allocator, FY_ALLOC_TAG_NONE);
    if (!info) return 0;
    int ok = fprintf(stderr, "mremap: %u groups\n", heap->pool->groups) >= 0;
    for (unsigned i = 0; ok && i < info->num_tag_infos; ++i) {
        const struct fy_allocator_tag_info *tag = &info->tag_infos[i];
        if (!tag->tag) continue;
        ok = fprintf(stderr, "  %d: count %u used %zu free %zu total %zu\n",
                     tag->tag, tag->num_arena_infos, tag->used, tag->free, tag->total) >= 0;
    }
    free(info);
    return ok;
}

XL_YAML_API int xl_yaml_heap_segments(void *handle, size_t *count, size_t *used, size_t *reserved)
{
    XlYamlHeap *heap = handle;
    if (!count || !used || !reserved) return -1;
    *count = *used = *reserved = 0;
    if (!heap || heap->closed) return -1;
    if (!heap->pool->segmented) return 0;
    struct fy_allocator_info *info = fy_allocator_get_info(heap->pool->allocator, heap->tag);
    if (!info) return -1;
    // The top-level totals span every tag, even when filtering by id.
    int rc = -1;
    if (info->num_tag_infos == 1 && info->tag_infos[0].tag == heap->tag) {
        *count = info->tag_infos[0].num_arena_infos;
        *used = info->tag_infos[0].used;
        *reserved = info->tag_infos[0].total;
        rc = 1;
    }
    free(info);
    return rc;
}

XL_YAML_API void *xl_yaml_heap_create(void)
{
    return xl_yaml_heap_limited(FY_MALLOC_TAG_MAX - 1);
}

XL_YAML_API void *xl_yaml_heap_group(void *handle)
{
    XlYamlHeap *heap = handle;
    return heap && !heap->closed ? heap_group(heap->pool) : NULL;
}

XL_YAML_API unsigned xl_yaml_heap_capacity(void *handle)
{
    XlYamlHeap *heap = handle;
    return heap ? heap->pool->limit : 0;
}

XL_YAML_API int xl_yaml_heap_set_limit(void *handle, unsigned limit)
{
    XlYamlHeap *heap = handle;
    if (!heap || heap->closed || !limit || limit >= FY_MALLOC_TAG_MAX) return -1;
    // A closed group still owns its tag until the final block is released.
    if (limit < heap->pool->groups) return 0;
    heap->pool->limit = limit;
    return 1;
}

XL_YAML_API unsigned xl_yaml_heap_groups(void *handle)
{
    XlYamlHeap *heap = handle;
    return heap ? heap->pool->groups : 0;
}

XL_YAML_API void xl_yaml_heap_close(void *handle)
{
    XlYamlHeap *heap = handle;
    if (!heap) return;
    heap->closed = true;
    if (!heap->live) destroy_heap(heap);
}

XL_YAML_API size_t xl_yaml_heap_count(void *handle)
{
    XlYamlHeap *heap = handle;
    return heap ? heap->live : 0;
}

XL_YAML_API void *xl_yaml_heap_allocate(void *handle, size_t length, size_t alignment)
{
    XlYamlHeap *heap = handle;
    if (!heap || heap->closed || !alignment || (alignment & (alignment - 1)) ||
        length > INT_MAX || alignment > INT_MAX) return NULL;
    XlYamlBlock *block = malloc(sizeof(*block));
    if (!block) return NULL;
    size_t size = length ? length : 1;
    struct fy_malloc_entry *entry = NULL;
    uint8_t *data;
    if (heap->pool->segmented) {
        // The SDK aligns offsets relative to a malloc base. Align the real
        // address within the zeroed range instead, even across page sizes.
        uint8_t *raw = fy_allocator_alloc(heap->pool->allocator, heap->tag, size + alignment - 1, 1);
        if (!raw) {
            free(block);
            return NULL;
        }
        data = raw + (-(uintptr_t)raw & (alignment - 1));
    } else {
        data = fy_allocator_alloc(heap->pool->allocator, heap->tag, size, alignment);
        if (!data) {
            free(block);
            return NULL;
        }
        // fy_malloc_tag_alloc places the entry after the aligned payload.
        // Verify the entry before keeping it. On failure tag cleanup owns it.
        size_t offset = fy_size_t_align(size, _Alignof(struct fy_malloc_entry));
        entry = (void *)(data + offset);
        if (entry->mem != data || entry->size != size || ((uintptr_t)data & (alignment - 1))) {
            free(block);
            return NULL;
        }
        memset(data, 0, size);
    }
    *block = (XlYamlBlock){heap, entry, data, length, NULL, heap->first};
    if (heap->first) heap->first->prev = block;
    heap->first = block;
    heap->live++;
    heap->payload += length;
    heap->pool->live++;
    heap->pool->payload += length;
    return block;
}

XL_YAML_API int xl_yaml_block_write(void *handle, size_t offset, const uint8_t *data, size_t length)
{
    XlYamlBlock *block = handle;
    if (!block || !block->owner || (!data && length) || offset > block->length || length > block->length - offset)
        return 0;
    if (length) memmove(block->data + offset, data, length);
    return 1;
}

XL_YAML_API void xl_yaml_block_snapshot(void *handle, xbytesview *view)
{
    XlYamlBlock *block = handle;
    view->Data = block && block->owner ? block->data : NULL;
    view->Size = block ? block->length : 0;
}

XL_YAML_API int xl_yaml_block_valid(void *handle)
{
    XlYamlBlock *block = handle;
    return block && block->owner;
}

// A reset invalidates the payload but leaves each wrapper to its own close.
static void detach_block(XlYamlBlock *block)
{
    XlYamlHeap *heap = block->owner;
    if (block->prev) block->prev->next = block->next;
    else heap->first = block->next;
    if (block->next) block->next->prev = block->prev;
    // fy_malloc_tag_free in 0.9.6 uses container_of(data, ..., mem) and
    // frees entry->mem. It takes the address of that field for this backend.
    if (block->entry) fy_allocator_free(heap->pool->allocator, heap->tag, &block->entry->mem);
    heap->pool->live--;
    heap->pool->payload -= block->length;
    heap->payload -= block->length;
    *block = (XlYamlBlock){0};
    heap->live--;
    if (heap->closed && !heap->live) destroy_heap(heap);
}

XL_YAML_API void xl_yaml_block_close(void *handle)
{
    XlYamlBlock *block = handle;
    if (block && block->owner) detach_block(block);
    free(block);
}

XL_YAML_API size_t xl_yaml_heap_reset(void *handle)
{
    XlYamlHeap *heap = handle;
    if (!heap || heap->closed) return 0;
    size_t count = heap->live;
    // fy_malloc_reset_tag in 0.9.6 frees the trailing entry itself. Use
    // individual release to free each aligned payload and retain this tag.
    while (heap->first) detach_block(heap->first);
    // Segments belong to the tag, including storage of already closed blocks.
    if (heap->pool->segmented) fy_allocator_reset_tag(heap->pool->allocator, heap->tag);
    return count;
}

XL_YAML_API void xl_yaml_heap_trim(void *handle)
{
    XlYamlHeap *heap = handle;
    if (!heap || heap->closed) return;
#ifdef _WIN32
    if (heap->pool->mapped) {
        // In the pinned SDK, anonymous mappings use VirtualAlloc. Its
        // munmap shim can release only whole mappings. Decommit unused
        // pages here and publish the shorter writable extent on success.
        // The SDK still owns the base and releases it on tag reset.
        _Static_assert(offsetof(struct fy_mremap_allocator, a) == 0, "Review mapped allocator layout");
        struct fy_mremap_allocator *pool = (struct fy_mremap_allocator *)heap->pool->allocator;
        struct fy_mremap_tag *tag = &pool->tags[heap->tag];
        SYSTEM_INFO info;
        GetSystemInfo(&info);
        size_t page = info.dwPageSize;
        for (struct fy_mremap_arena *a = fy_atomic_load(&tag->arenas); a; a = a->next_arena) {
            size_t next = fy_atomic_load(&a->next);
            size_t keep = fy_size_t_align(next, page);
            if (keep >= next && keep < a->size &&
                VirtualFree((uint8_t *)a + keep, a->size - keep, MEM_DECOMMIT))
                a->size = keep;
        }
        return;
    }
#endif
    fy_allocator_trim_tag(heap->pool->allocator, heap->tag);
}

// Keep the index, descriptors and key bytes inside a single owned block.
typedef struct {
    struct fy_allocator *allocator;
    int tag;
    void *storage;
    uint8_t *aligned;
    size_t capacity, count;
    unsigned bucket_bits, bloom_bits;
} XlYamlSet;

XL_YAML_API void xl_yaml_set_close(void *handle)
{
    XlYamlSet *set = handle;
    if (!set) return;
    if (set->allocator) {
        if (set->tag >= 0) fy_allocator_release_tag(set->allocator, set->tag);
        fy_allocator_destroy(set->allocator);
    }
    free(set->storage);
    free(set);
}

// Reserve the SDK minimum for control blocks and alignment in addition to
// the bucket array, its occupancy bitmap and the Bloom filter.
XL_YAML_API size_t xl_yaml_set_minimum(unsigned bucket_bits, unsigned bloom_bits)
{
    if (bucket_bits < 7 || bucket_bits > 24 || bloom_bits < bucket_bits || bloom_bits > 30)
        return 0;
    size_t buckets = (size_t)1 << bucket_bits;
    return FY_DEDUP_ALLOCATOR_IN_PLACE_MIN_SIZE + buckets * sizeof(void *) +
           buckets / 8 + ((size_t)1 << (bloom_bits - 3));
}

static XlYamlSet *yaml_set_create(size_t capacity, unsigned bucket_bits, unsigned bloom_bits)
{
    if (capacity < FY_DEDUP_ALLOCATOR_IN_PLACE_MIN_SIZE ||
        capacity > PTRDIFF_MAX - (FY_CACHELINE_SIZE - 1)) return NULL;
    XlYamlSet *set = calloc(1, sizeof(*set));
    if (!set) return NULL;
    // The SDK aligns its linear control block to a cache line. Give it
    // exactly capacity bytes after alignment so a reset keeps the budget.
    set->storage = calloc(1, capacity + FY_CACHELINE_SIZE - 1);
    if (!set->storage) goto fail;
    set->aligned = fy_ptr_align(set->storage, FY_CACHELINE_SIZE);
    set->capacity = capacity;
    if (!bucket_bits) {
        set->allocator = fy_dedup_allocator_create_in_place(set->aligned, capacity);
    } else {
        // Match the 0.9.6 in-place constructor: both the index and all
        // key storage must use the same linear parent, including on reset.
        struct fy_allocator *parent = fy_linear_allocator_create_in_place(set->aligned, capacity);
        if (!parent) goto fail;
        struct fy_dedup_allocator_cfg cfg = {
            .parent_allocator = parent,
            .bucket_count_bits = bucket_bits,
            .bloom_filter_bits = bloom_bits,
            .chain_length_grow_trigger = UINT_MAX,
            .minimum_bucket_occupancy = 1.0f,
        };
        set->allocator = fy_allocator_create_internal("dedup", parent, 0, &cfg);
        set->bucket_bits = bucket_bits;
        set->bloom_bits = bloom_bits;
    }
    if (!set->allocator) goto fail;
    set->tag = fy_allocator_get_tag(set->allocator);
    if (set->tag < 0) goto fail;
    return set;
fail:
    xl_yaml_set_close(set);
    return NULL;
}

XL_YAML_API void *xl_yaml_set_open(size_t capacity)
{
    return yaml_set_create(capacity, 0, 0);
}

XL_YAML_API void *xl_yaml_set_indexed(size_t capacity, unsigned bucket_bits, unsigned bloom_bits)
{
    size_t minimum = xl_yaml_set_minimum(bucket_bits, bloom_bits);
    if (!minimum || capacity < minimum) return NULL;
    return yaml_set_create(capacity, bucket_bits, bloom_bits);
}

XL_YAML_API int64_t xl_yaml_set_unused(void *handle)
{
    XlYamlSet *set = handle;
    size_t used = 0;
    const uint8_t *base = fy_allocator_get_tag_single_linear(set->allocator, set->tag, &used);
    const uint8_t *start = set->aligned;
    if (!base || base < start || base > start + set->capacity) return -1;
    size_t total = set->capacity - (size_t)(base - start);
    return used <= total ? (int64_t)(total - used) : -1;
}

XL_YAML_API unsigned xl_yaml_set_caps(void *handle)
{
    XlYamlSet *set = handle;
    return fy_allocator_get_caps(set->allocator);
}

XL_YAML_API size_t xl_yaml_set_count(void *handle)
{
    return ((XlYamlSet *)handle)->count;
}

// For lookup, return presence. For insertion, return whether a new key was stored.
XL_YAML_API int xl_yaml_set_key(void *handle, const uint8_t *a, size_t n, const uint8_t *b, size_t m, int add)
{
    XlYamlSet *set = handle;
    if ((!a && n) || (!b && m)) return -1;
    if (n > set->capacity || m > set->capacity - n) return add ? -1 : 0;
    struct fy_allocator *allocator = set->allocator;
    int tag = set->tag;
    const void *ptr;
    if (n && m) {
        struct iovec parts[] = { { (void *)a, n }, { (void *)b, m } };
        ptr = fy_allocator_lookupv(allocator, tag, parts, 2, 1);
        if (!add) return ptr != NULL;
        if (ptr) return 0;
        ptr = fy_allocator_storev(allocator, tag, parts, 2, 1);
    } else {
        const void *data = n ? (const void *)a : m ? (const void *)b : (const void *)"";
        ptr = fy_allocator_lookup(allocator, tag, data, n + m, 1);
        if (!add) return ptr != NULL;
        if (ptr) return 0;
        ptr = fy_allocator_store(allocator, tag, data, n + m, 1);
    }
    if (!ptr) return -1;
    ++set->count;
    return 1;
}

XL_YAML_API int xl_yaml_set_reset(void *handle)
{
    XlYamlSet *set = handle;
    // The in-place parent cannot reset a dedup tag. Retain the original on failure.
    XlYamlSet *next = yaml_set_create(set->capacity, set->bucket_bits, set->bloom_bits);
    if (!next) return 0;
    XlYamlSet previous = *set;
    *set = *next;
    *next = previous;
    xl_yaml_set_close(next);
    return 1;
}
