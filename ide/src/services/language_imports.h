#ifndef XLANG_IDE_LANGUAGE_IMPORTS_H
#define XLANG_IDE_LANGUAGE_IMPORTS_H
#include "services/language_check.h"

/* With a cursor, return the definition at that import or NULL to continue
 * ordinary identifier lookup. Without one, return all document links. NULL
 * also means no current snapshot. A construction failure sets *failed.
 * A queued import header sets *waiting until the guard worker wakes us. */
xvalue* xideLanguageCheckImports(xide_language_check* check,const char* path,int version,
 const xls_position* cursor,int proof,int* failed,int* waiting);
#endif
