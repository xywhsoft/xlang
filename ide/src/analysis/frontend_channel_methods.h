#ifndef XLANG_ANALYSIS_FRONTEND_CHANNEL_METHODS_H
#define XLANG_ANALYSIS_FRONTEND_CHANNEL_METHODS_H
#include <stddef.h>
/* Owned by the active completion scope. Never shared across documents. */
void xlsFrontendEnableChannelLibrary(void);
int xlsFrontendChannelLibraryAvailable(void);
const char* xlsFrontendChannelMethodNext(size_t* cursor);
#endif
