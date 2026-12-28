#ifndef XL_TEST_XCRON_COST_H
#define XL_TEST_XCRON_COST_H

#include "xlang_xcron_scheduler.h"
#include <xl_foreign_error.h>

int64 xcronCostBatch(XL6XcronScheduler*, XL6XcronEntry*, xstrview, int);
int64 xcronCostChecked(XL6_ForeignView*, XL6_ForeignView*, xstrview, int);

#endif
