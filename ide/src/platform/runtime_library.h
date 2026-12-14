#ifndef XIDE_RUNTIME_LIBRARY_H
#define XIDE_RUNTIME_LIBRARY_H

/* One matched public XGE runtime owns the UI and its XRT objects. */
#define XIDE_RUNTIME_DLL_BASENAME "xge.dll"
#define XIDE_RUNTIME_WIDEN_IMPL(value) L##value
#define XIDE_RUNTIME_WIDEN(value) XIDE_RUNTIME_WIDEN_IMPL(value)
#define XIDE_RUNTIME_DLL_BASENAME_W XIDE_RUNTIME_WIDEN(XIDE_RUNTIME_DLL_BASENAME)

#endif
