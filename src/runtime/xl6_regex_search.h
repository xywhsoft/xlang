#ifndef XL6_REGEX_SEARCH_H
#define XL6_REGEX_SEARCH_H
#include "xl6_text_internal.h"

static inline bool xl6RegexInput(void* regex, xstrview* text, int64_t start, int64_t size)
{
    if (!regex) { xrtSetErrorKind(XERR_ARGUMENT); return false; }
    if (!xl6TextSelect(text, size)) return false;
    if (start < 0 || (uint64_t)start > text->Size ||
        ((uint64_t)start < text->Size && ((unsigned char)text->Data[start] & 0xC0) == 0x80)) {
        xrtSetErrorKind(XERR_RANGE); return false;
    }
    return true;
}

#if !defined(XRT_SINGLE_HEADER) || defined(XRT_FEATURE_REGEX_MATCH)
/* The adapters pass locals and share the same dispatch, including the
 * byte offset on search and anchored matches. */
#define XL6_REGEX_MATCH_MODE_INVALID(mode, start) \
    ((mode) < 0 || (mode) > 2 || ((mode) == 2 && (start) != 0))
#define XL6_REGEX_MATCH_SEARCH(matcher, text, mode, start) \
    ((mode) == 0 ? xrtRegexMatcherFind((matcher), (text), (size_t)(start)) : \
     (mode) == 1 ? xrtRegexMatcherAt((matcher), (text), (size_t)(start)) : xrtRegexMatcherFull((matcher), (text)))

static inline bool xl6RegexMatchPresent(void* regex, xstrview text, int64_t mode, int64_t start,
    int64_t size, bool* output)
{
    if (XL6_REGEX_MATCH_MODE_INVALID(mode, start)) { xrtSetErrorKind(XERR_RANGE); return false; }
    if (!xl6RegexInput(regex, &text, start, size)) return false;
    xregexmatcher* matcher = xrtRegexMatcherCreate(regex);
    if (!matcher) return false;
    xregexresult result = XL6_REGEX_MATCH_SEARCH(matcher, text, mode, start);
    xrtRegexMatcherFree(matcher);
    if (result == XREGEX_ERROR) return false;
    *output = result == XREGEX_MATCH;
    return true;
}

typedef enum XL6_RegexCaptureDetail {
    XL6_REGEX_CAPTURE_NONE,
    XL6_REGEX_CAPTURE_GROUPS,
    XL6_REGEX_CAPTURE_SPANS
} XL6_RegexCaptureDetail;

/* Capture metadata is materialized while the matcher borrows the input.
 * The compiler selects a header, one byte per group, or spans. */
typedef struct XL6_RegexOffsets {
    size_t count;
    bool matched;
    xregexspan spans[];
} XL6_RegexOffsets;

static inline bool xl6RegexOffsetsBuild(void* regex, xstrview text,
    int64_t mode, int64_t start, int64_t size, bool nullable, void** output)
{
    *output = NULL;
    if (XL6_REGEX_MATCH_MODE_INVALID(mode, start)) { xrtSetErrorKind(XERR_RANGE); return false; }
    if (!xl6RegexInput(regex, &text, start, size)) return false;
    xregexmatcher* matcher = xrtRegexMatcherCreate(regex);
    if (!matcher) return false;
    xregexresult result = XL6_REGEX_MATCH_SEARCH(matcher, text, mode, start);
    XL6_RegexOffsets* offsets = NULL;
    if (result == XREGEX_MATCH || (result != XREGEX_ERROR && !nullable)) {
        size_t count = xrtRegexCaptureCount(regex);
        if (count > (SIZE_MAX - sizeof(*offsets)) / sizeof(offsets->spans[0])) {
            xrtSetErrorKind(XERR_RANGE);
        } else {
            bool matched = result == XREGEX_MATCH;
            offsets = xrtMalloc(sizeof(*offsets) + (matched ? count : 0) * sizeof(offsets->spans[0]));
            if (offsets) {
                offsets->count = count;
                offsets->matched = matched;
                for (size_t index = 0; matched && index < count; ++index) {
                    xregexcapture capture;
                    if (!xrtRegexMatcherCapture(matcher, index, &capture)) {
                        xrtFree(offsets);
                        offsets = NULL;
                        break;
                    }
                    offsets->spans[index] = capture.Matched ? capture.Span : (xregexspan){SIZE_MAX, SIZE_MAX};
                }
            }
        }
    }
    xrtRegexMatcherFree(matcher);
    if (xrtGetError()) {
        xrtFree(offsets);
        return false;
    }
    *output = offsets;
    return offsets || (nullable && result == XREGEX_NONE);
}

static inline void* xl6RegexOffsetsCreate(void* regex, xstrview text,
    int64_t mode, int64_t start, int64_t size)
{
    void* output;
    return xl6RegexOffsetsBuild(regex, text, mode, start, size, false, &output) ? output : NULL;
}

/* A successful search with no match has no snapshot to allocate or release. */
static inline bool xl6RegexOffsetsSearch(void* regex, xstrview text,
    int64_t mode, int64_t start, int64_t size, void** output)
{
    return xl6RegexOffsetsBuild(regex, text, mode, start, size, true, output);
}

static inline bool xl6RegexMetadataBuild(void* regex, xstrview text,
    int64_t mode, int64_t start, int64_t size, bool nullable, XL6_RegexCaptureDetail detail, void** output)
{
    *output = NULL;
    if (XL6_REGEX_MATCH_MODE_INVALID(mode, start)) { xrtSetErrorKind(XERR_RANGE); return false; }
    if (!xl6RegexInput(regex, &text, start, size)) return false;
    xregexmatcher* matcher = xrtRegexMatcherCreate(regex);
    if (!matcher) return false;
    xregexresult result = XL6_REGEX_MATCH_SEARCH(matcher, text, mode, start);
    XL6_RegexOffsets* offsets = NULL;
    if (result == XREGEX_MATCH || (result != XREGEX_ERROR && !nullable)) {
        size_t count = xrtRegexCaptureCount(regex);
        bool matched = result == XREGEX_MATCH;
        size_t recorded = matched && detail == XL6_REGEX_CAPTURE_GROUPS ? count : 0;
        if (recorded > SIZE_MAX - sizeof(*offsets)) {
            xrtSetErrorKind(XERR_RANGE);
        } else {
            offsets = xrtMalloc(sizeof(*offsets) + recorded);
            if (offsets) {
                offsets->count = count;
                offsets->matched = matched;
                unsigned char* groups = (unsigned char*)offsets + sizeof(*offsets);
                for (size_t index = 0; index < recorded; ++index) {
                    xregexcapture capture;
                    if (!xrtRegexMatcherCapture(matcher, index, &capture)) {
                        xrtFree(offsets);
                        offsets = NULL;
                        break;
                    }
                    groups[index] = capture.Matched;
                }
            }
        }
    }
    xrtRegexMatcherFree(matcher);
    if (xrtGetError()) {
        xrtFree(offsets);
        return false;
    }
    *output = offsets;
    return offsets || (nullable && result == XREGEX_NONE);
}

static inline void* xl6RegexMetadataCreate(void* regex, xstrview text,
    int64_t mode, int64_t start, int64_t size, XL6_RegexCaptureDetail detail)
{
    void* output;
    return xl6RegexMetadataBuild(regex, text, mode, start, size, false, detail, &output) ? output : NULL;
}

/* A successful search with no match has no snapshot to allocate or release. */
static inline bool xl6RegexMetadataSearch(void* regex, xstrview text,
    int64_t mode, int64_t start, int64_t size, XL6_RegexCaptureDetail detail, void** output)
{
    return xl6RegexMetadataBuild(regex, text, mode, start, size, true, detail, output);
}

/* Text snapshots put the original input beside the capture metadata. One
 * allocation owns both, leaving the offset-only representation unchanged. */
_Static_assert(sizeof(xstrview) % _Alignof(XL6_RegexOffsets) == 0, "regex snapshot metadata alignment");

static inline const XL6_RegexOffsets* xl6RegexTextOffsets(const void* handle)
{
    return handle ? (const void*)((const unsigned char*)handle + sizeof(xstrview)) : NULL;
}

static inline bool xl6RegexTextBuild(void* regex, xstrview text,
    int64_t mode, int64_t start, int64_t size, bool nullable, XL6_RegexCaptureDetail detail, void** output)
{
    *output = NULL;
    if (XL6_REGEX_MATCH_MODE_INVALID(mode, start)) { xrtSetErrorKind(XERR_RANGE); return false; }
    if (!xl6RegexInput(regex, &text, start, size)) return false;
    xregexmatcher* matcher = xrtRegexMatcherCreate(regex);
    if (!matcher) return false;
    xregexresult result = XL6_REGEX_MATCH_SEARCH(matcher, text, mode, start);
    xstrview* snapshot = NULL;
    if (result == XREGEX_MATCH || (result != XREGEX_ERROR && !nullable)) {
        const bool matched = result == XREGEX_MATCH;
        const size_t count = xrtRegexCaptureCount(regex);
        const size_t recorded = matched && detail != XL6_REGEX_CAPTURE_NONE ? count : 0;
        const size_t width = detail == XL6_REGEX_CAPTURE_SPANS ? sizeof(xregexspan) : 1;
        const size_t header = sizeof(*snapshot) + sizeof(XL6_RegexOffsets);
        if (text.Size >= SIZE_MAX - header || recorded > (SIZE_MAX - header - text.Size - 1) / width) {
            xrtSetErrorKind(XERR_RANGE);
        } else {
            const size_t textOffset = header + recorded * width;
            snapshot = xrtMalloc(textOffset + text.Size + 1);
            if (snapshot) {
                unsigned char* bytes = (unsigned char*)snapshot;
                XL6_RegexOffsets* offsets = (void*)(bytes + sizeof(*snapshot));
                unsigned char* groups = (unsigned char*)offsets + sizeof(*offsets);
                offsets->count = count;
                offsets->matched = matched;
                for (size_t index = 0; index < recorded; ++index) {
                    xregexcapture capture;
                    if (!xrtRegexMatcherCapture(matcher, index, &capture)) {
                        xrtFree(snapshot);
                        snapshot = NULL;
                        break;
                    }
                    if (detail == XL6_REGEX_CAPTURE_SPANS)
                        offsets->spans[index] = capture.Matched ? capture.Span : (xregexspan){SIZE_MAX, SIZE_MAX};
                    else
                        groups[index] = capture.Matched;
                }
                if (snapshot) {
                    char* data = (char*)bytes + textOffset;
                    if (text.Size) memcpy(data, text.Data, text.Size);
                    data[text.Size] = '\0';
                    *snapshot = (xstrview){data, text.Size};
                }
            }
        }
    }
    xrtRegexMatcherFree(matcher);
    if (xrtGetError()) {
        xrtFree(snapshot);
        return false;
    }
    *output = snapshot;
    return snapshot || (nullable && result == XREGEX_NONE);
}

static inline void* xl6RegexTextCreate(void* regex, xstrview text,
    int64_t mode, int64_t start, int64_t size, XL6_RegexCaptureDetail detail)
{
    void* output;
    return xl6RegexTextBuild(regex, text, mode, start, size, false, detail, &output) ? output : NULL;
}

static inline bool xl6RegexTextSearch(void* regex, xstrview text,
    int64_t mode, int64_t start, int64_t size, XL6_RegexCaptureDetail detail, void** output)
{
    return xl6RegexTextBuild(regex, text, mode, start, size, true, detail, output);
}

/* The retained regex precedes the same payload used by other local matches. */
_Static_assert(sizeof(xregex*) % _Alignof(xstrview) == 0 &&
    sizeof(xregex*) % _Alignof(XL6_RegexOffsets) == 0, "named regex snapshot alignment");

static inline const void* xl6RegexNamedPayload(const void* handle)
{
    return handle ? (const unsigned char*)handle + sizeof(xregex*) : NULL;
}

static inline const XL6_RegexOffsets* xl6RegexNamedOffsets(const void* handle, bool keepText)
{
    return handle ? (const void*)((const unsigned char*)handle + sizeof(xregex*) +
        (keepText ? sizeof(xstrview) : 0)) : NULL;
}

static inline void xl6RegexNamedDestroy(void* handle)
{
    if (!handle) return;
    xrtRegexRelease(*(xregex**)handle);
    xrtFree(handle);
}

static inline bool xl6RegexNamedBuild(void* regex, xstrview text,
    int64_t mode, int64_t start, int64_t size, bool nullable, XL6_RegexCaptureDetail detail,
    bool keepText, void** output)
{
    *output = NULL;
    if (XL6_REGEX_MATCH_MODE_INVALID(mode, start)) { xrtSetErrorKind(XERR_RANGE); return false; }
    if (!xl6RegexInput(regex, &text, start, size)) return false;
    xregexmatcher* matcher = xrtRegexMatcherCreate(regex);
    if (!matcher) return false;
    xregexresult result = XL6_REGEX_MATCH_SEARCH(matcher, text, mode, start);
    xregex** snapshot = NULL;
    if (result == XREGEX_MATCH || (result != XREGEX_ERROR && !nullable)) {
        const bool matched = result == XREGEX_MATCH;
        const size_t count = xrtRegexCaptureCount(regex);
        const size_t recorded = matched && detail != XL6_REGEX_CAPTURE_NONE ? count : 0;
        const size_t width = detail == XL6_REGEX_CAPTURE_SPANS ? sizeof(xregexspan) : 1;
        const size_t descriptor = sizeof(*snapshot) + (keepText ? sizeof(xstrview) : 0);
        const size_t header = descriptor + sizeof(XL6_RegexOffsets);
        const size_t textBytes = keepText ? text.Size + 1 : 0;
        if (textBytes > SIZE_MAX - header || recorded > (SIZE_MAX - header - textBytes) / width) {
            xrtSetErrorKind(XERR_RANGE);
        } else {
            const size_t textOffset = header + recorded * width;
            snapshot = xrtMalloc(textOffset + textBytes);
            if (snapshot) {
                *snapshot = xrtRegexRef(regex);
                if (!*snapshot) {
                    xrtFree(snapshot);
                    snapshot = NULL;
                }
            }
            if (snapshot) {
                unsigned char* bytes = (unsigned char*)snapshot;
                XL6_RegexOffsets* offsets = (void*)(bytes + descriptor);
                unsigned char* groups = (unsigned char*)offsets + sizeof(*offsets);
                offsets->count = count;
                offsets->matched = matched;
                for (size_t index = 0; index < recorded; ++index) {
                    xregexcapture capture;
                    if (!xrtRegexMatcherCapture(matcher, index, &capture)) {
                        xl6RegexNamedDestroy(snapshot);
                        snapshot = NULL;
                        break;
                    }
                    if (detail == XL6_REGEX_CAPTURE_SPANS)
                        offsets->spans[index] = capture.Matched ? capture.Span : (xregexspan){SIZE_MAX, SIZE_MAX};
                    else
                        groups[index] = capture.Matched;
                }
                if (snapshot && keepText) {
                    char* data = (char*)bytes + textOffset;
                    if (text.Size) memcpy(data, text.Data, text.Size);
                    data[text.Size] = '\0';
                    xstrview* input = (void*)(bytes + sizeof(*snapshot));
                    *input = (xstrview){data, text.Size};
                }
            }
        }
    }
    xrtRegexMatcherFree(matcher);
    if (xrtGetError()) {
        xl6RegexNamedDestroy(snapshot);
        return false;
    }
    *output = snapshot;
    return snapshot || (nullable && result == XREGEX_NONE);
}

static inline void* xl6RegexNamedCreate(void* regex, xstrview text,
    int64_t mode, int64_t start, int64_t size, XL6_RegexCaptureDetail detail, bool keepText)
{
    void* output;
    return xl6RegexNamedBuild(regex, text, mode, start, size, false, detail, keepText, &output) ? output : NULL;
}

static inline bool xl6RegexNamedSearch(void* regex, xstrview text,
    int64_t mode, int64_t start, int64_t size, XL6_RegexCaptureDetail detail, bool keepText, void** output)
{
    return xl6RegexNamedBuild(regex, text, mode, start, size, true, detail, keepText, output);
}

static inline const XL6_RegexOffsets* xl6RegexOffsetsCheck(const void* handle)
{
    if (!handle) xrtSetErrorKind(XERR_ARGUMENT);
    return handle;
}

static inline bool xl6RegexOffsetsMatched(const void* handle)
{
    const XL6_RegexOffsets* offsets = xl6RegexOffsetsCheck(handle);
    return offsets && offsets->matched;
}

static inline int64_t xl6RegexOffsetsCount(const void* handle)
{
    const XL6_RegexOffsets* offsets = xl6RegexOffsetsCheck(handle);
    return offsets ? (int64_t)offsets->count : 0;
}

static inline bool xl6RegexOffsetsIndex(const XL6_RegexOffsets* offsets, int64_t index)
{
    if (!xl6RegexOffsetsCheck(offsets)) return false;
    if (index < 0 || (uint64_t)index >= offsets->count) { xrtSetErrorKind(XERR_RANGE); return false; }
    return true;
}

static inline xstrview xl6RegexNamedCaptureName(const void* handle, const XL6_RegexOffsets* offsets, int64_t index)
{
    if (!xl6RegexOffsetsIndex(offsets, index)) return xl6TextFailure;
    xregex* const* regex = handle;
    xstrview name;
    return xrtRegexCaptureName(*regex, (size_t)index, &name) ? xl6TextCopy(name) : xl6TextFailure;
}

static inline int64_t xl6RegexNamedCaptureIndex(const void* handle, xstrview name, int64_t size)
{
    if (!handle) { xrtSetErrorKind(XERR_ARGUMENT); return -1; }
    if (!xl6TextSelect(&name, size) || !name.Size) return -1;
    xregex* const* regex = handle;
    size_t index = xrtRegexCaptureIndex(*regex, name);
    return index == XRT_NPOS ? -1 : (int64_t)index;
}

static inline bool xl6RegexOffsetsGroupMatched(const void* handle, int64_t index)
{
    const XL6_RegexOffsets* offsets = handle;
    return xl6RegexOffsetsIndex(offsets, index) && offsets->matched &&
        offsets->spans[index].Begin != SIZE_MAX;
}

static inline bool xl6RegexMetadataGroupMatched(const void* handle, int64_t index)
{
    const XL6_RegexOffsets* offsets = handle;
    if (!xl6RegexOffsetsIndex(offsets, index) || !offsets->matched) return false;
    const unsigned char* groups = (const unsigned char*)offsets + sizeof(*offsets);
    return groups[index] != 0;
}

static inline xstrview xl6RegexTextInput(const void* handle)
{
    const xstrview* text = handle;
    if (!text) { xrtSetErrorKind(XERR_ARGUMENT); return xl6TextFailure; }
    return xl6TextCopy(*text);
}

static inline xstrview xl6RegexTextCapture(const void* handle, int64_t index)
{
    const XL6_RegexOffsets* offsets = xl6RegexTextOffsets(handle);
    if (!xl6RegexOffsetsIndex(offsets, index) || !offsets->matched) return xl6TextFailure;
    const xregexspan span = offsets->spans[index];
    if (span.Begin == SIZE_MAX) return xl6TextFailure;
    const xstrview* input = handle;
    xstrview text = {input->Data + span.Begin, span.End - span.Begin};
    return xl6TextSelect(&text, -1) ? xl6TextCopy(text) : xl6TextFailure;
}

static inline int64_t xl6RegexOffsetsRead(const void* handle, int64_t index, bool end)
{
    const XL6_RegexOffsets* offsets = handle;
    if (!offsets) { xrtSetErrorKind(XERR_ARGUMENT); return -1; }
    if (index < 0 || (uint64_t)index >= offsets->count) { xrtSetErrorKind(XERR_RANGE); return -1; }
    if (!offsets->matched) return -1;
    const xregexspan span = offsets->spans[index];
    return span.Begin == SIZE_MAX ? -1 : (int64_t)(end ? span.End : span.Begin);
}
#endif
#endif
