#include "xlang_xcron.h"

#define XCRON_IMPLEMENTATION
#include "../vendor/xcron.h"

/* The callback owner must be installed before the native registration is
 * published. Return the actual next slot, including the serial limit. */
uint32 xl6XcronNextSlotV1(const xcronscheduler* scheduler)
{
    return scheduler->Serial == UINT32_MAX ? UINT32_MAX : scheduler->Free;
}

/* On the final occurrence the native scheduler frees its slot before
 * invoking the callback. Do not retain the closure beyond that call. */
bool xl6XcronSlotLiveV1(const xcronscheduler* scheduler, uint32 index, const void* context)
{
    return index < scheduler->Capacity && scheduler->Jobs[index].Context == context;
}
