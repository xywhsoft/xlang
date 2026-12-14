#ifndef XLANG_ANALYSIS_FRONTEND_STRING_METHODS_H
#define XLANG_ANALYSIS_FRONTEND_STRING_METHODS_H
#include <stddef.h>
/* Entries borrow static text from the compiler's implicit method table. */
int xlsFrontendStringMethodNext(size_t* cursor,const char** name,const char** internal,const char** source);
#endif
