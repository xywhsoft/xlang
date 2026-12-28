#ifndef XLANG_XCRON_SCHEDULE_REFERENCE_H
#define XLANG_XCRON_SCHEDULE_REFERENCE_H

#include <xlang_xcron.h>

void xcronBenchScheduleStart(void);
void xcronBenchScheduleEnd(void);
int64 xcronBenchSchedule(int mode, int count, xstrview rule);

#endif
