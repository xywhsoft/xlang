#include "xhttp_cache_lookup_projection.h"

struct LookupItem { int value; };
static int lastStatus;
static bool lastPublished;

int xlTestLookupStore(LookupItem** slot)
{
    *slot = xrtMalloc(sizeof(**slot));
    if (!*slot) return -1;
    (*slot)->value = 1;
    return 0;
}

void xlTestLookupDrop(LookupItem* item) { xrtFree(item); }

int xlTestLookupCall(LookupCallback callback, void* data, bool hit)
{
    LookupItem* record = NULL;
    lastStatus = callback(&record, hit, data);
    lastPublished = record != NULL;
    if (record) xlTestLookupDrop(record);
    return lastStatus;
}

int xlTestLookupStatus(void) { return lastStatus; }
bool xlTestLookupPublished(void) { return lastPublished; }

static int nativeLookup(LookupItem** slot, bool hit, void* data)
{
    (void)data;
    if (!hit) return 0;
    return xlTestLookupStore(slot) == 0 ? 1 : -1;
}

bool xlTestLookupNative(void)
{
    return xlTestLookupCall(nativeLookup, NULL, true) == 1 && lastPublished &&
        xlTestLookupCall(nativeLookup, NULL, false) == 0 && !lastPublished;
}
