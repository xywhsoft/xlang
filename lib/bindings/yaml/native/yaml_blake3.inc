#include <libfyaml/libfyaml-blake3.h>

XL_YAML_API const char *xl_yaml_blake3_backend(const char *previous)
{
    if (previous && !*previous) previous = NULL;
    return fy_blake3_backend_iterate(&previous);
}

XL_YAML_API int xl_yaml_blake3_open(const char *backend, int threads, int mode,
                                   const uint8_t *seed, size_t size, void **out)
{
    *out = NULL;
    if (threads < -1 || threads > 64 || (size && !seed)) return -1;
    struct fy_blake3_hasher_cfg config = {.num_threads = threads};
    if (backend && *backend) {
        const char *name = NULL;
        while (fy_blake3_backend_iterate(&name) && strcmp(backend, name)) {}
        if (!name) return -1;
        config.backend = name;
    }
    // The pinned implementation consumes key or context bytes during creation.
    if (mode == 1 && size == FY_BLAKE3_KEY_LEN) {
        config.key = seed;
    } else if (mode == 2 && size) {
        config.context = seed;
        config.context_len = size;
    } else if (mode || size) return -1;
    *out = fy_blake3_hasher_create(&config);
    return *out ? 0 : -2;
}

XL_YAML_API void xl_yaml_blake3_close(void *hasher)
{
    fy_blake3_hasher_destroy(hasher);
}

XL_YAML_API void xl_yaml_blake3_reset(void *hasher)
{
    fy_blake3_hasher_reset(hasher);
}

XL_YAML_API void xl_yaml_blake3_update(void *hasher, const uint8_t *data, size_t size)
{
    if (size) fy_blake3_hasher_update(hasher, data, size);
}

// The xlang boundary copies each view before the next operation can reuse it.
XL_YAML_API void xl_yaml_blake3_finish(void *hasher, xbytesview *out)
{
    out->Data = fy_blake3_hasher_finalize(hasher);
    out->Size = FY_BLAKE3_OUT_LEN;
}

XL_YAML_API void xl_yaml_blake3_hash(void *hasher, const uint8_t *data, size_t size, xbytesview *out)
{
    static const uint8_t empty = 0;
    out->Data = fy_blake3_hash(hasher, size ? data : &empty, size);
    out->Size = FY_BLAKE3_OUT_LEN;
}

// Use the existing UTF-8 binary file opener. One FILE owns the descriptor,
// including the stream fallback path, and read errors discard partial results.
XL_YAML_API int xl_yaml_blake3_file(void *hasher, const char *path)
{
    fy_blake3_hasher_reset(hasher);
    FILE *file = open_yaml_file(path, YAML_READ);
    if (!file) return -1;
    uint8_t buffer[16384];
    size_t count;
    while ((count = fread(buffer, 1, sizeof(buffer), file)) != 0)
        fy_blake3_hasher_update(hasher, buffer, count);
    int failed = ferror(file) || !feof(file);
    if (fclose(file) || failed) {
        fy_blake3_hasher_reset(hasher);
        return -1;
    }
    return 0;
}
