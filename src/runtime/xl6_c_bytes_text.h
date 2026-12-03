#ifndef XL6_C_BYTES_TEXT_H
#define XL6_C_BYTES_TEXT_H

/* Match the default XLON writer's stable diagnostics for one bytes tag. */
static inline xstrview xl6CBytesTextError(xerrkind kind, xxlonerror code, const char* message)
{
    xerrordesc desc = {
        .Kind = kind, .Code = code, .Domain = "xrt.xlon",
        .Operation = "write", .Message = message
    };
    xerror* error = xrtErrorBuild(&desc);
    if (error) xrtSetErrorTake(error);
    return (xstrview){0};
}

static inline xstrview xl6CBytesTextV1(xbytesview bytes)
{
    static const char prefix[] = "bytes(\"";
    static const char suffix[] = "\")";
    const size_t prefixSize = sizeof(prefix) - 1u;
    const size_t suffixSize = sizeof(suffix) - 1u;
    const size_t tagSize = prefixSize + suffixSize;

    if (!bytes.Data && bytes.Size)
        return xl6CBytesTextError(XERR_ARGUMENT, XXLON_ERROR_UNSUPPORTED, "Base64 tag input is invalid");
    /* The cap bounds both the input rounding and the result allocation. */
    if (bytes.Size > ((XXLON_INPUT_DEFAULT - tagSize) / 4u) * 3u)
        return xl6CBytesTextError(XERR_RANGE, XXLON_ERROR_LIMIT, "output exceeds configured limit");

    size_t encodedSize = ((bytes.Size + 2u) / 3u) * 4u;
    char* text = xrtMalloc(tagSize + encodedSize + 1u);
    if (!text) return (xstrview){0};

    size_t written;
    if (!xrtBase64Encode(bytes.Data, bytes.Size, text + prefixSize, encodedSize + 1u, &written, NULL)) {
        xerror* error = xrtTakeError();
        xrtFree(text);
        xrtClearError();
        xrtSetErrorTake(error);
        return (xstrview){0};
    }

    memcpy(text, prefix, prefixSize);
    memcpy(text + prefixSize + written, suffix, sizeof(suffix));
    return (xstrview){text, tagSize + written};
}

#endif
