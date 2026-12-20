#ifndef XL6_THREAD_EXIT_H
#define XL6_THREAD_EXIT_H
#include <stdbool.h>
/* Private resident hook, not user registration or a source-module callback.
 * ThreadLocal and foreign views publish permanent entries only if linked.
 * A thread without those providers does not need to pull them in. */
#if defined(__GNUC__) && !defined(_WIN32)
#define XL6_THREAD_EXIT_PRIVATE __attribute__((visibility("hidden")))
#else
#define XL6_THREAD_EXIT_PRIVATE
#endif
typedef bool (*XL6_ThreadLocalExitV1)(void);
XL6_THREAD_EXIT_PRIVATE bool xl6ThreadExitRegisterLocalV1(XL6_ThreadLocalExitV1);
XL6_THREAD_EXIT_PRIVATE bool xl6ThreadExitRegisterViewsV1(XL6_ThreadLocalExitV1);
/* One bounded pass for the current host thread. Leaves thread locals intact. */
XL6_THREAD_EXIT_PRIVATE bool xl6ThreadDrainViewsV1(void);
XL6_THREAD_EXIT_PRIVATE bool xl6ThreadExitCurrentV1(void);
#endif
