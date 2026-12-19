#ifndef XLANG_XCRON_H
#define XLANG_XCRON_H

#include <xrt.h>
#define XCRON_MODULE_XCRON
#define XCRON_MODULE_XCRON_SCHEDULER
#include "../vendor/xcron.h"
#include <__xl_runtime/xl6_foreign_view.h>

/* XRT declares these extension dependencies in its implementation section. */
XRT_API xtime __xrtNowWithSubMs(uint32* subNs);
XRT_API xwaitresult __xrtEventWaiterWaitUntil(xeventwaiter* waiter, double deadline);

/* Private queries keep the pinned scheduler layout inside the provider. */
uint32 xl6XcronNextSlotV1(const xcronscheduler* scheduler);
bool xl6XcronSlotLiveV1(const xcronscheduler* scheduler, uint32 index, const void* context);

static inline int xl6XcronCompile(xstrview source, int dialect,
    xcronexpression* output, xcronexpressionissue* issue)
{
    return xcronExpressionCompile(source, (xcrondialect)dialect, output, issue);
}

static inline int xl6XcronMatch(const xcronexpression* expression, xtime when,
    bool* matches, xcroncalendarissue* issue)
{
    return xcronCalendarMatch(expression, when, matches, issue);
}

static inline int xl6XcronMatchCivil(const xcronexpression* expression, const xdatetime* when,
    bool* matches, xcroncalendarissue* issue)
{
    return xcronCalendarMatchCivil(expression, when, matches, issue);
}

static inline int xl6XcronNext(const xcronexpression* expression, xtime begin, xtime end,
    uint32 flags, xtime* next, xcroncalendarissue* issue)
{
    return xcronCalendarNext(expression, begin, end, flags, next, issue);
}

static inline int xl6XcronNextCivil(const xcronexpression* expression,
    const xdatetime* begin, const xdatetime* end, uint32 flags, xdatetime* next,
    xcroncalendarissue* issue)
{
    return xcronCalendarNextCivil(expression, begin, end, flags, next, issue);
}

int xl6XcronDiagnose(xstrview source, int dialect, xcronexpressionissue* issue);

typedef struct XL6XcronCursor XL6XcronCursor;
extern const XL6_ForeignViewDescriptorV1 xl6XcronCursorPolicy;
void xl6XcronCursorFree(XL6XcronCursor* cursor);
int xl6XcronCursorCreate(const xcronexpression* expression, xtime begin, xtime end,
    uint32 flags, XL6XcronCursor** output);
int xl6XcronCursorCreateCivil(const xcronexpression* expression,
    const xdatetime* begin, const xdatetime* end, uint32 flags, XL6XcronCursor** output);
int xl6XcronCursorReset(XL6XcronCursor* cursor, const xcronexpression* expression,
    xtime begin, xtime end, uint32 flags, xcroncalendarissue* issue);
int xl6XcronCursorResetCivil(XL6XcronCursor* cursor, const xcronexpression* expression,
    const xdatetime* begin, const xdatetime* end, uint32 flags, xcroncalendarissue* issue);
int xl6XcronCursorStep(XL6XcronCursor* cursor, uint32 budget, xtime* next, xcroncalendarissue* issue);
int xl6XcronCursorStepCivil(XL6XcronCursor* cursor, uint32 budget, xdatetime* next, xcroncalendarissue* issue);

#endif
