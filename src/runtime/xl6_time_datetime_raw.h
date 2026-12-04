#ifndef XL6_TIME_DATETIME_RAW_H
#define XL6_TIME_DATETIME_RAW_H
#include "xl6_text_utf8_raw.h"
#include <limits.h>

/* An immutable native leaf: no language references, borrowed buffers, host
 * timezone state, or thread affinity. All calendar rules remain in XRT. */
typedef struct XL6_DateTime { xdatetime fields; } XL6_DateTime;
static inline bool xl6TimeComponent(int64_t value, int* result)
{
    if (value < INT_MIN || value > INT_MAX) {
        xrtSetErrorKind(XERR_RANGE);
        return false;
    }
    *result = (int)value;
    return true;
}
static inline bool xl6TimeFields(xdatetime* fields, int64_t year, int64_t month,
    int64_t day, int64_t hour, int64_t minute, int64_t second,
    int64_t millisecond, int64_t offset)
{
    *fields = (xdatetime){0};
    fields->Year = year;
    return xl6TimeComponent(month, &fields->Month) && xl6TimeComponent(day, &fields->Day) &&
        xl6TimeComponent(hour, &fields->Hour) && xl6TimeComponent(minute, &fields->Minute) &&
        xl6TimeComponent(second, &fields->Second) && xl6TimeComponent(millisecond, &fields->Millisecond) &&
        xl6TimeComponent(offset, &fields->Offset);
}
static inline bool xl6DateTimeSplitRaw(int64_t value, int64_t offset, XL6_DateTime* result)
{
    int seconds;
    return xl6TimeComponent(offset, &seconds) && xrtTimeSplitAt(value, seconds, &result->fields);
}

static inline bool xl6DateTimeFieldsRaw(int64_t year, int64_t month, int64_t day,
    int64_t hour, int64_t minute, int64_t second, int64_t millisecond, int64_t offset, XL6_DateTime* result)
{
    xdatetime* fields = &result->fields;
    xtime value;
    return xl6TimeFields(fields, year, month, day, hour, minute, second, millisecond, offset) &&
        xrtTimeMake(fields, &value) && xrtTimeSplitAt(value, fields->Offset, fields);
}

static inline bool xl6DateTimeParseRaw(xstrview text, xstrview pattern,
    int64_t size, int64_t patternSize, XL6_DateTime* result)
{
    return xl6TextSelect(&text, size) && xl6TextSelect(&pattern, patternSize) &&
        xrtDateTimeParse(text, pattern, &result->fields);
}

static inline bool xl6DateTimeLocalRaw(int64_t value, bool local, XL6_DateTime* result)
{
    return local ? xrtTimeLocal(value, &result->fields) : xrtTimeSplit(value, &result->fields);
}

static inline int64_t xl6DateTimeToTimeRaw(const XL6_DateTime* value)
{
    xtime result = 0;
    (void)xrtTimeMake(&value->fields, &result);
    return result;
}
#endif
