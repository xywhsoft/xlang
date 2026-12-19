/* Private adapters. Never try a desktop helper from a mobile activity. */
#if defined(__ANDROID__)
/* Plain .so builds have no default host and can install XL_AppHostV2. */
extern int xlAndroidHasService(const char*) __attribute__((weak));
extern char* xlAndroidReadText(const char*,char* (*)(const char*)) __attribute__((weak));
extern int xlAndroidCommand(const char*,const char*) __attribute__((weak));
static int xl_platform_has(const char* key)
{ return xlAndroidHasService && xlAndroidHasService(key); }
static char* xl_platform_read(const char* key)
{ return xlAndroidReadText?xlAndroidReadText(key,xrtStrDup):NULL; }
static int xl_platform_write(const char* value)
{ return xlAndroidCommand && xlAndroidCommand("setClipboardText",value); }
static int xl_platform_permission(const char* value)
{ return xlAndroidCommand && xlAndroidCommand("hasPermission",value); }
static int xl_platform_open(const char* value)
{ return xlAndroidCommand && xlAndroidCommand("openUri",value); }
#else
static int xl_platform_permission(const char* name) { (void)name; return 0; }
#ifdef _WIN32
#include "xl_app_win.h"
#else
#include "xl_app_posix.h"
#endif
#endif
