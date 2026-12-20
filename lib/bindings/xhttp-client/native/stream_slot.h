#ifndef XLANG_HTTP_STREAM_SLOT_H
#define XLANG_HTTP_STREAM_SLOT_H

#include "xlang_http_upgrade.h"

/* The slot address cannot be a transport. Reserve with a single CAS so
 * concurrent transfers see an occupied slot until rollback or commit. */
struct XL6XhttpUpgradeSlot {
    xatomicptr Tcp;
    xatomicptr Tls;
};

static inline void* xl6XhttpSlotExchange(XL6XhttpUpgradeSlot* slot, bool tls, void* replacement)
{
    xatomicptr* location = tls ? &slot->Tls : &slot->Tcp;
    void* value = xrtAtomicPtrLoad(location, XMEMORY_ACQUIRE);
    while (value && value != slot) {
        if (xrtAtomicPtrCompareExchange(location, &value, replacement, XMEMORY_ACQ_REL, XMEMORY_ACQUIRE))
            return value;
    }
    return NULL;
}

static inline void* xl6XhttpSlotReserve(XL6XhttpUpgradeSlot* slot, bool tls)
{
    return xl6XhttpSlotExchange(slot, tls, slot);
}

static inline void xl6XhttpSlotPublish(XL6XhttpUpgradeSlot* slot, bool tls, void* stream)
{
    xrtAtomicPtrStore(tls ? &slot->Tls : &slot->Tcp, stream, XMEMORY_RELEASE);
}

#endif
