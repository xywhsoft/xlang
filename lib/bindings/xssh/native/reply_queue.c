#include "xlang_xssh_reply_queue.h"

void xl6SshReplyQueueDrop(xsshreplyqueue* queue)
{
    if (!queue) return;
    if (queue->Tokens) xrtFree(queue->Tokens);
    xrtFree(queue);
}

static bool destroyReplyQueue(void* raw)
{
    xl6SshReplyQueueDrop(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6SshReplyQueuePolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1),
    .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xssh.reply_queue",
    .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyReplyQueue, .DestroyUnadopted = destroyReplyQueue
};

int xl6SshReplyQueueOpen(size_t capacity, xsshreplyqueue** output)
{
    *output = NULL;
    if (capacity > SIZE_MAX / sizeof(uint64)) {
        xrtSetErrorKind(XERR_RANGE);
        return -1;
    }
    xsshreplyqueue* queue = xrtMalloc(sizeof(*queue));
    if (!queue) return -1;
    uint64* tokens = capacity ? xrtMalloc(capacity * sizeof(*tokens)) : NULL;
    if ((capacity && !tokens) || !xrtSshReplyQueueInit(queue, tokens, capacity)) {
        if (tokens) xrtFree(tokens);
        xrtFree(queue);
        return -1;
    }
    *output = queue;
    return 0;
}

xsshcode xl6SshReplyQueueResize(xsshreplyqueue* queue, size_t capacity)
{
    if (capacity < queue->Count || capacity > SIZE_MAX / sizeof(uint64)) return XSSH_ERROR_ARGUMENT;
    uint64* previous = queue->Tokens;
    if (capacity == queue->Capacity) return xrtSshReplyQueueRebind(queue, previous, capacity);

    /* Rebind copies in logical order, including when the ring wraps. */
    uint64* next = capacity ? xrtMalloc(capacity * sizeof(*next)) : NULL;
    if (capacity && !next) return XSSH_ERROR_SPACE;
    xsshcode status = xrtSshReplyQueueRebind(queue, next, capacity);
    uint64* unused = status == XSSH_OK ? previous : next;
    if (unused) xrtFree(unused);
    return status;
}
