#include "xmail_host.h"
#include <string.h>

static unsigned attempts;

static XL6_HostXrtFunctionV1 missing(const char* symbol)
{
    if (symbol && *symbol) ++attempts;
    return NULL;
}

static void wrongRuntime(void) {}

static XL6_HostXrtFunctionV1 different(const char* symbol)
{
    if (symbol && *symbol) ++attempts;
    return wrongRuntime;
}

bool xmailRejectBadHost(void)
{
    XmailContract good = XL6_XMAIL_CONTRACT_INIT;
    XmailContract bad = good;
    const char* absent = NULL;
    uint32 layout[sizeof(xl6MailLayout) / sizeof(uint32)];
    memcpy(layout, good.layout, sizeof(layout));
    layout[0]++;
    bad.layout = layout;
    attempts = 0;
    if (xl6XmailNativeBindV1(&bad, missing, &absent) != XMAIL_HOST_CONTRACT ||
        attempts || absent) return false;
    bad = good;
    --bad.revision;
    if (xl6XmailNativeBindV1(&bad, missing, &absent) != XMAIL_HOST_CONTRACT ||
        attempts || absent) return false;
    bad = good;
    bad.mailSha256 = "different-xmail";
    if (xl6XmailNativeBindV1(&bad, missing, &absent) != XMAIL_HOST_CONTRACT ||
        attempts || absent) return false;
    bad = good;
    bad.xrtSha256 = "different-xrt";
    if (xl6XmailNativeBindV1(&bad, missing, &absent) != XMAIL_HOST_CONTRACT ||
        attempts || absent) return false;
    if (xl6XmailNativeBindV1(&good, missing, &absent) != XMAIL_HOST_SYMBOL ||
        attempts != 1 || !absent) return false;
    return xl6XmailNativeBindV1(&good, different, &absent) == XMAIL_HOST_RUNTIME &&
        attempts > 1 && absent == NULL;
}
