#ifndef XL6_CLI_RETRY_CLOSE_H
#define XL6_CLI_RETRY_CLOSE_H
#include <__xl_runtime/xl6_foreign_view.h>
#include <stdio.h>

struct RetryClose { unsigned turns; };

static inline int retryCreate(struct RetryClose** output)
{
    static struct RetryClose ticket;
    *output = &ticket;
    return 0;
}

static inline void retryRollback(struct RetryClose* ticket) { (void)ticket; }

/* More retries than the last language call can possibly make. The
 * descriptor retains its actual code lease until the host drives it. */
static inline bool retryDestroy(void* raw)
{
    struct RetryClose* ticket = raw;
    if (++ticket->turns < 32) return false;
    puts("RETRY_CLOSE_32");
    return true;
}

static inline const XL6_ForeignViewDescriptorV1* retryPolicy(void)
{
    static const XL6_ForeignViewDescriptorV1 policy = {
        .size = sizeof(policy), .abiTag = XL6_FOREIGN_VIEW_V1_TAG, .family = "test.cli.retry",
        .watchAlignment = 1, .callAlignment = 1, .Destroy = retryDestroy,
        .flags = XL6_FOREIGN_VIEW_DESTROY_REPORTS_FAILURE
    };
    return &policy;
}
#define retryClosePolicy (*retryPolicy())
#endif
