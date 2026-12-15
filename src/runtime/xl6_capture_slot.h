#ifndef XL6_CAPTURE_SLOT_H
#define XL6_CAPTURE_SLOT_H

/* Detach the value and clear its live flag in the same mutation scope.
 * Free storage only after the owning slot has become empty. */
static void xl6CaptureSlotTake(void* target, void* output, const void* empty, size_t bytes, unsigned char* initialized)
{
    xrtownershipscope mutation = {0};
    if (!xrtOwnershipMutationBegin(&mutation)) abort();
    memcpy(output, target, bytes); memcpy(target, empty, bytes);
    if (initialized) *initialized = 0;
    if (!xrtOwnershipScopeEnd(&mutation)) abort();
}

#define XL6_CAPTURE_DROP_STRING(Target, Initialized) do { \
    xstrview xl6_item, xl6_empty = {0}; \
    xl6CaptureSlotTake((Target), &xl6_item, &xl6_empty, sizeof(xl6_item), (Initialized)); \
    xrtFree((void*)xl6_item.Data); \
} while (0)

#define XL6_CAPTURE_DROP_REFERENCE(Target, Initialized, Type, Drop) do { \
    Type xl6_item; Type xl6_empty = NULL; \
    xl6CaptureSlotTake((Target), &xl6_item, &xl6_empty, sizeof(xl6_item), (Initialized)); \
    Drop(xl6_item); \
} while (0)

#endif
