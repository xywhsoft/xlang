#ifndef XL6_TARGET_H
#define XL6_TARGET_H
#include <stddef.h>

/* Stable target IDs also used by xlcPreprocess. Host paths never enter the ABI. */
enum { XL6_TARGET_HOST, XL6_TARGET_WIN, XL6_TARGET_LINUX, XL6_TARGET_ANDROID };
#if defined(_WIN32)
# define XL6_HOST_TARGET XL6_TARGET_WIN
#else
# define XL6_HOST_TARGET XL6_TARGET_LINUX
#endif

static const char* xl6TargetName(int target)
{
    switch (target) {
    case XL6_TARGET_WIN: return "win_x64";
    case XL6_TARGET_LINUX: return "linux_x64";
    case XL6_TARGET_ANDROID: return "android_arm64";
    default: return NULL;
    }
}

/* Private CLI handoff. The caller owns the strings for the scope of the build. */
typedef struct XL6_ClangOptions {
    int target, apiLevel, lto, strip, activity;
    int analyzeClang, isolated;
    const char *common, *plan, *profile, *cache;
    const char *compiler, *sysroot, *optimization, *include, *extensions;
} XL6_ClangOptions;
#endif
