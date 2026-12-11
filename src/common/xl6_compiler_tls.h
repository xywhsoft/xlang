#ifndef XL6_COMPILER_TLS_H
#define XL6_COMPILER_TLS_H

#include "src/common/xl6_xrt.h"

#if defined(_WIN32) && defined(__TINYC__)
#include <windows.h>

/* TinyCC emits ELF TLS relocations for _Thread_local. The Windows linker
 * cannot turn those accesses into native PE static TLS. Compiler scratch
 * indexes in an embedded Windows compiler use a Windows process TLS slot. */
typedef struct XL6_CompilerTls {
    xonce once;
    DWORD slot;
} XL6_CompilerTls;

static bool xl6CompilerTlsInit(ptr raw)
{
    XL6_CompilerTls* tls = raw;
    tls->slot = TlsAlloc();
    return tls->slot != TLS_OUT_OF_INDEXES;
}

static inline void* xl6CompilerTlsGet(XL6_CompilerTls* tls)
{
    return xrtOnce(&tls->once, xl6CompilerTlsInit, tls) ? TlsGetValue(tls->slot) : NULL;
}

static inline bool xl6CompilerTlsSet(XL6_CompilerTls* tls, void* value)
{
    return xrtOnce(&tls->once, xl6CompilerTlsInit, tls) && TlsSetValue(tls->slot, value);
}
#endif

#endif
