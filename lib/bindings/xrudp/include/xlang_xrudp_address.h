#ifndef XLANG_XRUDP_ADDRESS_H
#define XLANG_XRUDP_ADDRESS_H

#include "xlang_xrudp.h"
#include <__xl_runtime/xl6_foreign_view.h>

/* Status tuples require an exact C int. The transaction is a 12-byte
 * inline value. Its element pointer stays valid for this call only. */
static inline int xl6RudpStunDecode(const void* data, size_t size, xrudpstunmessage* message)
{
    return xrtRudpStunDecode(data, size, message);
}

static inline int xl6RudpStunRequest(const unsigned char* transaction, bool fingerprint,
                                     void* output, size_t capacity, size_t* written)
{
    return xrtRudpStunRequest(transaction, fingerprint, output, capacity, written);
}

static inline int xl6RudpStunIndication(const unsigned char* transaction, bool fingerprint,
                                        void* output, size_t capacity, size_t* written)
{
    return xrtRudpStunIndication(transaction, fingerprint, output, capacity, written);
}

static inline int xl6RudpStunResponse(const unsigned char* transaction, const xrudpaddress* mapped,
                                      bool fingerprint, void* output, size_t capacity, size_t* written)
{
    return xrtRudpStunResponse(transaction, mapped, fingerprint, output, capacity, written);
}

static inline int xl6RudpStunError(const unsigned char* transaction, unsigned short code,
                                   const unsigned short* unknown, size_t count, bool fingerprint,
                                   void* output, size_t capacity, size_t* written)
{
    return xrtRudpStunError(transaction, code, unknown, count, fingerprint, output, capacity, written);
}

extern const XL6_ForeignViewDescriptorV1 xl6RudpDiscoveryPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6RudpPunchPolicy;
static inline void xl6RudpDiscoveryRollback(xrudpdiscovery* job) { (void)job; }
static inline void xl6RudpPunchRollback(xrudppunch* job) { (void)job; }

static inline int xl6RudpDiscoveryOpen(xrudpdiscovery* job, const xrudpaddress* server,
                                      uint64 now, unsigned int timeout, bool fingerprint)
{
    return xrtRudpDiscoveryInit(job, server, now, timeout, fingerprint);
}

static inline int xl6RudpDiscoveryNext(xrudpdiscovery* job, uint64 now, void* output, size_t capacity,
                                      size_t* written, uint64* next)
{
    return xrtRudpDiscoveryNext(job, now, output, capacity, written, next);
}

static inline int xl6RudpDiscoveryState(const xrudpdiscovery* job, xrudpdiscoverystate* state)
{
    return xrtRudpDiscoveryState(job, state);
}

static inline int xl6RudpPunchOpen(xrudppunch* job, const xrudpaddress* candidates, size_t count,
                                  uint64 now, unsigned int timeout)
{
    return xrtRudpPunchInit(job, candidates, count, now, timeout);
}

static inline int xl6RudpPunchNext(xrudppunch* job, uint64 now, void* output, size_t capacity,
                                  size_t* written, xrudpaddress* target, unsigned int* index, uint64* next)
{
    return xrtRudpPunchNext(job, now, output, capacity, written, target, index, next);
}

static inline int xl6RudpPunchState(const xrudppunch* job, xrudppunchstate* state)
{
    return xrtRudpPunchState(job, state);
}

#endif
