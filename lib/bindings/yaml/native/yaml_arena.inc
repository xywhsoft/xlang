#include <libfyaml/libfyaml-allocator.h>

typedef struct {
    struct fy_allocator *allocator;
    int tag;
    uint8_t *storage;
    uint8_t *base;
    size_t capacity, used;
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
    free(arena->storage);
    free(arena);
}

XL_YAML_API void *xl_yaml_arena_open(size_t capacity, int in_place)
{
    if (capacity < FY_LINEAR_ALLOCATOR_IN_PLACE_MIN_SIZE || capacity > PTRDIFF_MAX) return NULL;
    XlYamlArena *arena = calloc(1, sizeof(*arena));
    if (!arena) return NULL;
    arena->tag = FY_ALLOC_TAG_ERROR;
    arena->storage = calloc(1, capacity);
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
    *offset = (size_t)((const uint8_t *)ptr - arena->base);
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
    if (fy_allocator_get_tag_linear_size(arena->allocator, arena->tag) != (ssize_t)arena->used)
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
