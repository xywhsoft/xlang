#ifndef XLANG_XHTTP_REDIRECT_H
#define XLANG_XHTTP_REDIRECT_H

#include "xlang_xhttp_policy.h"
#include <__xl_runtime/xl6_foreign_view.h>

typedef struct XL6XhttpRedirectOutcome {
    xhttpredirecterror Code;
    xerror* Cause;
} XL6XhttpRedirectOutcome;

extern const XL6_ForeignViewDescriptorV1 xl6XhttpRedirectOutcomePolicy;

int xl6XhttpRedirectOutcomeAllocate(XL6XhttpRedirectOutcome**);
void xl6XhttpRedirectOutcomeDestroy(XL6XhttpRedirectOutcome*);

static inline bool xl6XhttpRedirectHasCause(const XL6XhttpRedirectOutcome* outcome)
{
    return outcome->Cause != NULL;
}

static inline bool xl6XhttpRedirectRaiseCause(const XL6XhttpRedirectOutcome* outcome)
{
    if (!outcome->Cause) return true;
    xrtSetError(outcome->Cause);
    return false;
}

static inline int xl6XhttpRedirectRequest(const xhttprequest* request, uint16 status, xstrview location,
    uint32 flags, XL6XhttpRedirectOutcome* outcome, xhttprequest** next)
{
    xhttpredirecterror code = XHTTP_REDIRECT_INVALID;
    *next = xrtHttpRedirectRequest(request, status, location, flags, &code);
    xerror* error = xrtTakeError();
    xrtErrorFree(outcome->Cause);
    outcome->Code = code;
    outcome->Cause = error;
    return 0;
}

static inline int xl6XhttpRedirectRequestBytes(const xhttprequest* request, uint16 status, xbytesview location,
    uint32 flags, XL6XhttpRedirectOutcome* outcome, xhttprequest** next)
{
    return xl6XhttpRedirectRequest(request, status, (xstrview){(const char*)location.Data, location.Size},
        flags, outcome, next);
}

#endif
