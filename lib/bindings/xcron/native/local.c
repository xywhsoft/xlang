#include "xlang_xcron_local.h"
#include <limits.h>
#include <string.h>

/* Preserve the five numeric fields and original spelling for describe().
 * Parsing and civil calendar arithmetic belong to the XRT implementation. */
enum { LOCAL_LIMIT = 1024, LOCAL_DAY = 86400, LOCAL_WINDOW = 8 * 366 * LOCAL_DAY };

typedef struct LocalRule {
    xstrview field[5];
    xcronexpression schedule;
} LocalRule;

static bool localBlank(char ch) { return ch == ' ' || ch == '\t'; }

static bool localCompile(xstrview source, LocalRule* rule)
{
    static const char* const last[] = {"59", "23", "31", "12", "7"};
    /* Every input byte emits at most four bytes, including a separator
     * for each nonempty run of whitespace. No terminator is needed. */
    char text[4 * LOCAL_LIMIT];
    size_t pos = 0, n = 0;
    if (!source.Data || !source.Size || source.Size > LOCAL_LIMIT) return false;
    for (int field = 0; field < 5; ++field) {
        while (pos < source.Size && localBlank(source.Data[pos])) ++pos;
        if (pos == source.Size) return false;
        if (field) text[n++] = ' ';
        const size_t start = pos;
        bool plainNumber = true;
        int value = 0;
        while (pos < source.Size && !localBlank(source.Data[pos])) {
            char ch = source.Data[pos++];
            if (ch >= '0' && ch <= '9') {
                int digit = ch - '0';
                if (value > (INT_MAX - digit) / 10) return false;
                value = value * 10 + digit;
            } else {
                if (ch != ',' && ch != '*' && ch != '-' && ch != '/') return false;
                /* Older crontab accepts N/S as N-maximum/S. XRT requires a
                 * range or a star before the step, and validates both ends. */
                if (ch == '/' && plainNumber) {
                    text[n++] = '-';
                    text[n++] = last[field][0];
                    if (last[field][1]) text[n++] = last[field][1];
                }
                value = 0;
                plainNumber = ch == ',';
            }
            text[n++] = ch;
        }
        rule->field[field] = (xstrview){source.Data + start, pos - start};
    }
    while (pos < source.Size && localBlank(source.Data[pos])) ++pos;
    if (pos != source.Size) return false;
    if (!xcronExpressionCompile((xstrview){text, n}, XCRON_UNIX5, &rule->schedule, NULL)) {
        xrtClearError();
        return false;
    }
    /* The legacy day rule treats only a leading star as a wildcard. */
    rule->schedule.Flags = (rule->field[2].Data[0] == '*' ? XCRON_DAY_MONTH_STAR : 0) |
        (rule->field[4].Data[0] == '*' ? XCRON_DAY_WEEK_STAR : 0);
    return true;
}

bool xl6XcronLocalValid(xstrview source)
{
    LocalRule rule;
    return localCompile(source, &rule);
}

static bool localDate(int64 seconds, xdatetime* date)
{
    xtime instant;
    if (xrtTimeFromUnix(seconds, &instant) && xrtTimeLocal(instant, date)) return true;
    xrtClearError();
    return false;
}

static bool localMatches(const LocalRule* rule, xdatetime when)
{
    bool found;
    when.Second = 0;
    when.Millisecond = 0;
    if (xcronCalendarMatchCivil(&rule->schedule, &when, &found, NULL)) return found;
    xrtClearError();
    return false;
}

bool xl6XcronLocalMatches(xstrview source, int64 seconds)
{
    LocalRule rule;
    xdatetime date;
    return localCompile(source, &rule) && localDate(seconds, &date) && localMatches(&rule, date);
}

/* A local label is less than one day from its UTC representation. Ask XRT
 * for the first possible label, skipping only times that cannot match under
 * any such offset. The remaining search always advances in absolute time. */
static bool localAdvance(const LocalRule* rule, int64* previous, int64 limit)
{
    xtime start, end, label;
    if (!xrtTimeFromUnix(*previous - LOCAL_DAY, &start) ||
        !xrtTimeFromUnix(limit + LOCAL_DAY, &end)) {
        xrtClearError();
        return true;
    }
    switch (xcronCalendarNext(&rule->schedule, start, end, 0, &label, NULL)) {
    case XCRON_CALENDAR_NONE: return false;
    case XCRON_CALENDAR_FOUND: {
        int64 floor = xrtTimeUnix(label) - LOCAL_DAY;
        if (floor > *previous) *previous = floor;
        return *previous < limit;
    }
    default:
        xrtClearError();
        return true;
    }
}

int64 xl6XcronLocalNext(xstrview source, int64 after)
{
    LocalRule rule;
    xdatetime date;
    if (!localCompile(source, &rule) || !localDate(after, &date)) return -1;
    /* A timestamp representable in XRT milliseconds has ample headroom for
     * the eight-year legacy horizon and the one-day offsets in localAdvance. */
    int64 limit = after + LOCAL_WINDOW;
    int64 previous = after, refresh = after;
    bool restricted = rule.field[2].Size != 1 || rule.field[2].Data[0] != '*' ||
        rule.field[3].Size != 1 || rule.field[3].Data[0] != '*' ||
        rule.field[4].Size != 1 || rule.field[4].Data[0] != '*';
    while (previous < limit) {
        if (restricted && previous >= refresh) {
            int64 prior = previous;
            if (!localAdvance(&rule, &previous, limit)) return -1;
            if (prior != previous && !localDate(previous, &date)) return -1;
            refresh = previous + LOCAL_DAY;
        }
        int offset = date.Offset;
        int64 candidate = previous + (60 - date.Second);
        if (candidate > limit) candidate = limit;
        if (!localDate(candidate, &date)) return -1;
        if (date.Offset != offset) {
            /* A historical offset change can place a local minute boundary
             * inside the interval, including changes smaller than one minute. */
            for (int64 t = previous + 1; t < candidate; ++t) {
                xdatetime crossing;
                if (!localDate(t, &crossing)) return -1;
                if (!crossing.Second && localMatches(&rule, crossing)) return t;
            }
        }
        if (!date.Second && localMatches(&rule, date)) return candidate;
        previous = candidate;
    }
    return -1;
}

char* xl6XcronLocalDescribe(xstrview source)
{
    static const char* const labels[] = {"minute=", "; hour=", "; day=", "; month=", "; weekday="};
    LocalRule rule;
    if (!localCompile(source, &rule)) return xrtMemDup("invalid", sizeof("invalid"));
    size_t size = 1;
    bool every = true;
    for (int i = 0; i < 5; ++i) {
        size += strlen(labels[i]) + rule.field[i].Size;
        if (rule.field[i].Size != 1 || rule.field[i].Data[0] != '*') every = false;
    }
    if (every) return xrtMemDup("every minute", sizeof("every minute"));
    char* result = xrtMalloc(size);
    if (!result) return NULL;
    char* cursor = result;
    for (int i = 0; i < 5; ++i) {
        size_t length = strlen(labels[i]);
        memcpy(cursor, labels[i], length);
        cursor += length;
        memcpy(cursor, rule.field[i].Data, rule.field[i].Size);
        cursor += rule.field[i].Size;
    }
    *cursor = 0;
    return result;
}
