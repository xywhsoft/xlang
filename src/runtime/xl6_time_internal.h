#ifndef XL6_TIME_INTERNAL_H
#define XL6_TIME_INTERNAL_H
#include "xl6_text_value.h"
#include "xl6_time_datetime_raw.h"

static inline void* xl6DateTimeTake(const xdatetime* fields)
{
    XL6_DateTime* value = xrtMalloc(sizeof(*value));
    if (value) value->fields = *fields;
    return value;
}
#endif
