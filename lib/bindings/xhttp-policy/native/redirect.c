#include "xlang_xhttp_redirect.h"

int xl6XhttpRedirectOutcomeAllocate(XL6XhttpRedirectOutcome** output)
{
    *output = xrtCalloc(1, sizeof(**output));
    return *output ? 0 : -1;
}

void xl6XhttpRedirectOutcomeDestroy(XL6XhttpRedirectOutcome* outcome)
{
    if (!outcome) return;
    xrtErrorFree(outcome->Cause);
    xrtFree(outcome);
}

static bool destroyOutcome(void* raw)
{
    xl6XhttpRedirectOutcomeDestroy(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6XhttpRedirectOutcomePolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1),
    .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp-policy.redirect-outcome",
    .watchAlignment = 1,
    .callAlignment = 1,
    .Destroy = destroyOutcome
};
