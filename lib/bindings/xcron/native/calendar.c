#include "xlang_xcron.h"

/* The diagnostic-only operation returns the caller-owned issue and restores
 * the ambient XRT diagnostic. Ordinary compile uses the native raise path. */
int xl6XcronDiagnose(xstrview source, int dialect, xcronexpressionissue* issue)
{
    xerror* saved = NULL;
    if (!xrtTrySwapErrorTake(NULL, &saved)) return 0;

    xcronexpression scratch;
    xcronexpressionissue result = {XCRON_EXPRESSION_ARGUMENT, XCRON_FIELD_NONE, 0};
    (void)xcronExpressionCompile(source, (xcrondialect)dialect, &scratch, &result);

    xerror* reported = NULL;
    if (!xrtTrySwapErrorTake(saved, &reported)) {
        xrtErrorFree(saved);
        return 0;
    }
    if (reported != NULL) xrtErrorFree(reported);
    *issue = result;
    return 1;
}

struct XL6XcronCursor {
    xcroncalendarcursor native;
    xatomic32 busy;
};

void xl6XcronCursorFree(XL6XcronCursor* cursor)
{
    xrtFree(cursor);
}

static bool destroyCursor(void* raw)
{
    xl6XcronCursorFree(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6XcronCursorPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1),
    .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xcron.calendar_cursor",
    .watchAlignment = 1,
    .callAlignment = 1,
    .Destroy = destroyCursor,
    .flags = XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF
};

static XL6XcronCursor* allocCursor(void)
{
    XL6XcronCursor* cursor = xrtMalloc(sizeof(*cursor));
    if (cursor != NULL) xrtAtomic32Init(&cursor->busy, 0);
    return cursor;
}

int xl6XcronCursorCreate(const xcronexpression* expression, xtime begin, xtime end,
    uint32 flags, XL6XcronCursor** output)
{
    *output = NULL;
    XL6XcronCursor* cursor = allocCursor();
    if (cursor == NULL) return -1;
    if (!xcronCalendarCursorInit(&cursor->native, expression, begin, end, flags, NULL)) {
        xl6XcronCursorFree(cursor);
        return -1;
    }
    *output = cursor;
    return 0;
}

int xl6XcronCursorCreateCivil(const xcronexpression* expression,
    const xdatetime* begin, const xdatetime* end, uint32 flags, XL6XcronCursor** output)
{
    *output = NULL;
    XL6XcronCursor* cursor = allocCursor();
    if (cursor == NULL) return -1;
    if (!xcronCalendarCursorInitCivil(&cursor->native, expression, begin, end, flags, NULL)) {
        xl6XcronCursorFree(cursor);
        return -1;
    }
    *output = cursor;
    return 0;
}

/* The managed leaf pins the allocation; this gate serializes mutation and
 * permits an initialized union to move between threads at the same address. */
static bool beginCursor(XL6XcronCursor* cursor)
{
    if (xrtAtomic32Exchange(&cursor->busy, 1, XMEMORY_ACQUIRE) == 0) return true;
    xrtSetErrorInfo(XERR_STATE, "xrt.cron", XCRON_CALENDAR_STATE, "cron calendar cursor is busy");
    return false;
}

static void endCursor(XL6XcronCursor* cursor)
{
    xrtAtomic32Store(&cursor->busy, 0, XMEMORY_RELEASE);
}

int xl6XcronCursorReset(XL6XcronCursor* cursor, const xcronexpression* expression,
    xtime begin, xtime end, uint32 flags, xcroncalendarissue* issue)
{
    if (!beginCursor(cursor)) return 0;
    bool ok = xcronCalendarCursorInit(&cursor->native, expression, begin, end, flags, issue);
    endCursor(cursor);
    return ok;
}

int xl6XcronCursorResetCivil(XL6XcronCursor* cursor, const xcronexpression* expression,
    const xdatetime* begin, const xdatetime* end, uint32 flags, xcroncalendarissue* issue)
{
    if (!beginCursor(cursor)) return 0;
    bool ok = xcronCalendarCursorInitCivil(&cursor->native, expression, begin, end, flags, issue);
    endCursor(cursor);
    return ok;
}

int xl6XcronCursorStep(XL6XcronCursor* cursor, uint32 budget, xtime* next, xcroncalendarissue* issue)
{
    if (!beginCursor(cursor)) return XCRON_CALENDAR_ERROR;
    int status = xcronCalendarCursorStep(&cursor->native, budget, next, issue);
    endCursor(cursor);
    return status;
}

int xl6XcronCursorStepCivil(XL6XcronCursor* cursor, uint32 budget, xdatetime* next, xcroncalendarissue* issue)
{
    if (!beginCursor(cursor)) return XCRON_CALENDAR_ERROR;
    int status = xcronCalendarCursorStepCivil(&cursor->native, budget, next, issue);
    endCursor(cursor);
    return status;
}
