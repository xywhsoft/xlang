#include "xlang_xwork.h"
#include "xllm_time.h"

#if defined(__TINYC__) && !defined(__GNUC__) && !defined(__clang__) && !defined(_MSC_VER)
/* The source provider is built with TinyCC. The upstream default uses
 * non-atomic volatile operations, even for shared snapshot refcounts.
 * Load every system header before selecting the six GCC atomic branches. */
#include <ctype.h>
#include <errno.h>
#include <inttypes.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <dirent.h>
#include <strings.h>
#include <sys/stat.h>
#endif

#ifdef _WIN32
typedef xatomic32 XL6WorkAtomic;
typedef uint32 XL6WorkBits;
#define XL6_WORK_OP(fn) xrtAtomic32##fn
#else
typedef xatomic64 XL6WorkAtomic;
typedef uint64 XL6WorkBits;
#define XL6_WORK_OP(fn) xrtAtomic64##fn
#endif
_Static_assert(sizeof(long) == sizeof(XL6WorkAtomic) &&
               _Alignof(long) >= _Alignof(XL6WorkAtomic) &&
               offsetof(XL6WorkAtomic, Value) == 0, "xwork atomic long ABI");
_Static_assert(sizeof(uint64_t) == sizeof(xatomic64) &&
               _Alignof(uint64_t) >= _Alignof(xatomic64) &&
               offsetof(xatomic64, Value) == 0, "xwork atomic counter ABI");

static bool xl6WorkCompare(volatile long *target, long *expected, long value)
{
    XL6WorkBits bits = (XL6WorkBits)*expected;
    bool ok = XL6_WORK_OP(CompareExchange)((XL6WorkAtomic *)target, &bits, (XL6WorkBits)value,
                                          XMEMORY_SEQ_CST, XMEMORY_SEQ_CST);
    if (!ok) *expected = (long)bits;
    return ok;
}

/* Only the two upstream add sites, both with side-effect-free operands. */
#define XL6_WORK_TCC_ATOMICS
#define __GNUC__ 0
#define __atomic_add_fetch(p, v, order) \
    (sizeof(*(p)) == 8 ? xrtAtomic64FetchAdd((xatomic64 *)(p), (uint64)(v), XMEMORY_SEQ_CST) + (uint64)(v) : \
                         XL6_WORK_OP(FetchAdd)((XL6WorkAtomic *)(p), (XL6WorkBits)(v), XMEMORY_SEQ_CST) + (XL6WorkBits)(v))
#define __atomic_sub_fetch(p, v, order) \
    (XL6_WORK_OP(FetchSub)((XL6WorkAtomic *)(p), (XL6WorkBits)(v), XMEMORY_SEQ_CST) - (XL6WorkBits)(v))
#define __atomic_load_n(p, order) XL6_WORK_OP(Load)((const XL6WorkAtomic *)(p), XMEMORY_SEQ_CST)
#define __atomic_store_n(p, v, order) XL6_WORK_OP(Store)((XL6WorkAtomic *)(p), (XL6WorkBits)(v), XMEMORY_SEQ_CST)
#define __atomic_compare_exchange_n(p, e, v, weak, success, failure) xl6WorkCompare((p), (e), (v))
#endif

/* This XWORK revision also counts optional JSON arrays (notably the
 * MCP schema's "required" field) when they are absent. XRT returns zero
 * but leaves XERR_ARGUMENT set for a null value. Keep the same count
 * without creating that error. Do not clear errors from real operations. */
static inline size_t xl6WorkOptionalCount(const xvalue* items)
{
    return items ? xrtValueCount(items) : 0;
}
#ifdef xrtValueCount
/* The hosted provider routes XRT through a host-owned function table.
 * The helper above already captured that definition. */
#pragma push_macro("xrtValueCount")
#undef xrtValueCount
#define XL6_WORK_RESTORE_COUNT
#endif
#define xrtValueCount(items) xl6WorkOptionalCount(items)
/* Optional file probes must not leak a handled miss into the next callback.
 * The document opener reads the error kind to distinguish a new file from
 * an I/O failure. In that function consume a miss only after that read. */
static inline bool xl6WorkProbe(const char* path, bool follow, xfileinfo* info, const char* caller)
{
    bool clean = !xrtGetError();
    bool found = xrtPathStat(path, follow, info);
    if (!found && clean && xrtGetError() && xrtErrorKind(xrtGetError()) == XERR_NOT_FOUND &&
        strcmp(caller, "xwork__document_open")) xrtClearError();
    return found;
}

static inline xerrkind xl6WorkProbeKind(const xerror* error, const char* caller)
{
    xerrkind kind = xrtErrorKind(error);
    if (kind == XERR_NOT_FOUND && !strcmp(caller, "xwork__document_open") && error == xrtGetError())
        xrtClearError();
    return kind;
}
#ifdef xrtErrorKind
#pragma push_macro("xrtErrorKind")
#undef xrtErrorKind
#define XL6_WORK_RESTORE_KIND
#endif
#define xrtErrorKind(error) xl6WorkProbeKind(error, __func__)
#ifdef xrtPathStat
#pragma push_macro("xrtPathStat")
#undef xrtPathStat
#define XL6_WORK_RESTORE_STAT
#endif
#define xrtPathStat(path, follow, info) xl6WorkProbe(path, follow, info, __func__)
#define XWORK_IMPLEMENTATION
#include "../vendor/xwork.h"
#undef xrtErrorKind
#ifdef XL6_WORK_RESTORE_KIND
#pragma pop_macro("xrtErrorKind")
#undef XL6_WORK_RESTORE_KIND
#endif
#undef xrtPathStat
#ifdef XL6_WORK_RESTORE_STAT
#pragma pop_macro("xrtPathStat")
#undef XL6_WORK_RESTORE_STAT
#endif
#undef xrtValueCount
#ifdef XL6_WORK_RESTORE_COUNT
#pragma pop_macro("xrtValueCount")
#undef XL6_WORK_RESTORE_COUNT
#endif

#ifdef XL6_WORK_TCC_ATOMICS
#undef __atomic_compare_exchange_n
#undef __atomic_store_n
#undef __atomic_load_n
#undef __atomic_sub_fetch
#undef __atomic_add_fetch
#undef __GNUC__
#undef XL6_WORK_TCC_ATOMICS
#undef XL6_WORK_OP
#endif
