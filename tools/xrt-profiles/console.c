/* Generated XRT implementation for a verified xlang artifact. */
#define XRT_MODULE_MEMORY
#define XRT_MODULE_ATOMIC
#define XRT_MODULE_THREAD
#define XRT_MODULE_ONCE
#define XRT_MODULE_ERROR
#define XRT_MODULE_STRING
#define XRT_MODULE_TEMP_MEMORY
#define XRT_MODULE_THREAD_KEY
#define XRT_MODULE_CONSOLE
#if defined(_WIN32) && defined(XL6_BUILD_SHARED)
struct xerror;
__declspec(dllexport) void xrtErrorFree(struct xerror*);
#endif
#include <__xl_runtime/xruntime_features.h>
#if defined(_WIN32) && defined(XL6_BUILD_SHARED)
#include <__xl_runtime/xl6_shared_threads.h>
#endif
#define XRT_IMPLEMENTATION
#include <__xl_runtime/xrt.h>
#if defined(_WIN32) && defined(XL6_BUILD_SHARED) && defined(XRT_FEATURE_THREAD)
#undef CreateThread
#endif
#define XRUNTIME_IMPLEMENTATION
#include <__xl_runtime/xruntime.h>
