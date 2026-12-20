// libfyaml's variable-length sizes use seven data bits per byte except
// at maximum width, where the last byte carries eight data bits.
#include <libfyaml/libfyaml-vlsize.h>

XL_YAML_API unsigned xl_yaml_size_width(int bits, unsigned long long value)
{
    switch (bits) {
    case 32: return value > UINT32_MAX ? 0 : fy_encode_size32_bytes((uint32_t)value);
    case 64: return fy_encode_size64_bytes(value);
    case 0:  return value > SIZE_MAX ? 0 : fy_encode_size_bytes((size_t)value);
    default: return 0;
    }
}

XL_YAML_API int xl_yaml_size_encode(int bits, unsigned long long value, void *target, size_t capacity)
{
    unsigned width = xl_yaml_size_width(bits, value);
    if (!target || !width || width > capacity) return 0;
    uint8_t *end;
    switch (bits) {
    case 32: end = fy_encode_size32(target, width, (uint32_t)value); break;
    case 64: end = fy_encode_size64(target, width, value); break;
    default: end = fy_encode_size(target, width, (size_t)value); break;
    }
    return end ? (int)(end - (uint8_t *)target) : 0;
}

// The unchecked SDK readers are safe only when a whole maximum-width
// prefix is accessible. On shorter tails use checked readers and preserve
// the actual byte count, even though the scratch array has more space.
static int read_yaml_size(int bits, const uint8_t *data, size_t count, size_t offset,
                          unsigned long long *output)
{
    if (!data || offset >= count) return 0;
    size_t max;
    switch (bits) {
    case 32: max = FYVL_SIZE_ENCODING_MAX_32; break;
    case 64: max = FYVL_SIZE_ENCODING_MAX_64; break;
    case 0:  max = FYVL_SIZE_ENCODING_MAX; break;
    default: return 0;
    }
    uint8_t tail[FYVL_SIZE_ENCODING_MAX_64];
    size_t available = count - offset;
    const uint8_t *start = data + offset;
    int full = available >= max;
    if (!full) {
        memcpy(tail, start, available);
        start = tail;
    }
    const uint8_t *end;
    if (bits == 32) {
        if (output) {
            if (full) {
                // In 0.9.6 only the unchecked 32-bit decoder takes uint64_t*.
                uint64_t wide;
                end = fy_decode_size32_nocheck(start, &wide);
                if (end) *output = (uint32_t)wide;
            } else {
                uint32_t value;
                end = fy_decode_size32(start, available, &value);
                if (end) *output = value;
            }
        } else {
            end = full ? fy_skip_size32_nocheck(start) : fy_skip_size32(start, available);
        }
    } else if (bits == 64) {
        if (output) {
            uint64_t value;
            end = full ? fy_decode_size64_nocheck(start, &value) : fy_decode_size64(start, available, &value);
            if (end) *output = value;
        } else {
            end = full ? fy_skip_size64_nocheck(start) : fy_skip_size64(start, available);
        }
    } else {
        if (output) {
            size_t value;
            end = full ? fy_decode_size_nocheck(start, &value) : fy_decode_size(start, available, &value);
            if (end) *output = value;
        } else {
            end = full ? fy_skip_size_nocheck(start) : fy_skip_size(start, available);
        }
    }
    return end ? (int)(end - start) : 0;
}

XL_YAML_API int xl_yaml_size_decode(int bits, const uint8_t *data, size_t count, size_t offset,
                                   unsigned long long *output)
{
    *output = 0;
    return read_yaml_size(bits, data, count, offset, output);
}

XL_YAML_API int xl_yaml_size_skip(int bits, const uint8_t *data, size_t count, size_t offset)
{
    return read_yaml_size(bits, data, count, offset, NULL);
}
