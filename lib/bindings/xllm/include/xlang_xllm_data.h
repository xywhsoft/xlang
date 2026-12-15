#ifndef XLANG_XLLM_DATA_H
#define XLANG_XLLM_DATA_H

#include "xlang_xllm.h"
#include <__xl_runtime/xl6_foreign_view.h>

extern const XL6_ForeignViewDescriptorV1 xl6XllmPartPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6XllmMessagePolicy;
static inline void xl6XllmPartData(const xllm_part* part, xbytesview* value)
{
    *value = (xbytesview){part->iDataSize ? part->pData : (const uint8_t*)"", part->iDataSize};
}

/* A mutation can replace the part or tool array. Check and copy the requested
 * field in the same admitted call, without publishing any element pointer. */
static inline int xl6XllmIndex(size_t index, size_t count)
{
    if (index < count) return 1;
    xrtSetErrorKind(XERR_RANGE);
    return 0;
}

static inline int xl6XllmPartKindAt(const xllm_message* message, size_t index, unsigned int* kind)
{
    if (!xl6XllmIndex(index, message->iPartCount)) return 0;
    *kind = message->pParts[index].eKind;
    return 1;
}

static inline int xl6XllmPartDataAt(const xllm_message* message, size_t index, xbytesview* value)
{
    if (!xl6XllmIndex(index, message->iPartCount)) return 0;
    xl6XllmPartData(&message->pParts[index], value);
    return 1;
}

#define XL6_XLLM_TEXT_AT(name, count, items, member)                                    \
    static inline int name(const xllm_message* message, size_t index, const char** text) \
    {                                                                                   \
        if (!xl6XllmIndex(index, message->count)) return 0;                              \
        *text = message->items[index].member;                                            \
        return 1;                                                                       \
    }

XL6_XLLM_TEXT_AT(xl6XllmPartTextAt, iPartCount, pParts, sText)
XL6_XLLM_TEXT_AT(xl6XllmPartNativeTypeAt, iPartCount, pParts, sNativeType)
XL6_XLLM_TEXT_AT(xl6XllmPartMediaTypeAt, iPartCount, pParts, sMediaType)
XL6_XLLM_TEXT_AT(xl6XllmPartSourceUrlAt, iPartCount, pParts, sSourceUrl)
XL6_XLLM_TEXT_AT(xl6XllmPartDetailAt, iPartCount, pParts, sDetail)
XL6_XLLM_TEXT_AT(xl6XllmToolIdAt, iToolCallCount, pToolCalls, sId)
XL6_XLLM_TEXT_AT(xl6XllmToolNameAt, iToolCallCount, pToolCalls, sName)
XL6_XLLM_TEXT_AT(xl6XllmToolArgumentsAt, iToolCallCount, pToolCalls, sArgumentsJson)

#undef XL6_XLLM_TEXT_AT

#endif
