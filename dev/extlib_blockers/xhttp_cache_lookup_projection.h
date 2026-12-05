#ifndef XLANG_TEST_CACHE_LOOKUP_PROJECTION_H
#define XLANG_TEST_CACHE_LOOKUP_PROJECTION_H

#include <__xl_runtime/xrt_decl.h>

typedef struct LookupItem LookupItem;
typedef int (*LookupCallback)(LookupItem**, bool, void*);
int xlTestLookupStore(LookupItem** slot);
void xlTestLookupDrop(LookupItem* item);
int xlTestLookupCall(LookupCallback callback, void* data, bool hit);
int xlTestLookupStatus(void);
bool xlTestLookupPublished(void);
bool xlTestLookupNative(void);

#endif
