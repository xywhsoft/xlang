#ifndef XLANG_XCRON_LOCAL_H
#define XLANG_XCRON_LOCAL_H

#include "xlang_xcron.h"

bool xl6XcronLocalValid(xstrview source);
bool xl6XcronLocalMatches(xstrview source, int64 seconds);
int64 xl6XcronLocalNext(xstrview source, int64 after);
char* xl6XcronLocalDescribe(xstrview source);

#endif
