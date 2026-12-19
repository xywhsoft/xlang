#ifndef XLANG_XSSH_REPLY_QUEUE_H
#define XLANG_XSSH_REPLY_QUEUE_H

#include "xlang_xssh.h"
#include <__xl_runtime/xl6_foreign_view.h>

extern const XL6_ForeignViewDescriptorV1 xl6SshReplyQueuePolicy;

int xl6SshReplyQueueOpen(size_t capacity, xsshreplyqueue** output);
void xl6SshReplyQueueDrop(xsshreplyqueue* queue);
xsshcode xl6SshReplyQueueResize(xsshreplyqueue* queue, size_t capacity);

/* The native queue leaves the output untouched on failure. */
static inline xsshcode xl6SshReplyQueueFront(const xsshreplyqueue* queue, uint64* token)
{
    *token = 0;
    return xrtSshReplyQueueFront(queue, token);
}

static inline xsshcode xl6SshReplyQueuePop(xsshreplyqueue* queue, uint64* token)
{
    *token = 0;
    return xrtSshReplyQueuePop(queue, token);
}

#endif
