/* Compiled once in the Android XGE activity adapter, separate from the
 * portable module. Sokol owns the Activity and graphics callbacks. */
#include <android/asset_manager.h>
#include <android/log.h>
#include <android/native_activity.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

extern int xl_android_finalize(int ok);
extern void xl_android_shutdown(void) __attribute__((weak));
#ifdef XL_ANDROID_ARGV
extern int xl_android_main(int, char**);
#else
extern int xl_android_main(void);
#endif

static int entered, success;

#include "xl_android_assets.h"
#include "xl_android_services.h"

int xgeAndroidStartV1(ANativeActivity* a)
{
    if (!xlAssetSetup(a)) return 1;
    xl_android_bind(a);
    xl_android_state("active");
    entered=1;
#ifdef XL_ANDROID_ARGV
    char name[]="xlang";
    char* argv[]={name,NULL};
    int result=xl_android_main(1,argv);
#else
    int result=xl_android_main();
#endif
    success=result==0;
    return result;
}

void xgeAndroidSuspendV1(void) { xl_android_state("paused"); }
void xgeAndroidResumeV1(void) { xl_android_state("active"); }

void xgeAndroidStopV1(void)
{
    xl_android_state("stopped");
    if (success && xl_android_shutdown) xl_android_shutdown();
}

void xgeAndroidFinalizeV1(void)
{
    if (entered && xl_android_finalize(success))
        __android_log_write(ANDROID_LOG_ERROR,"xlang","Activity entry or shutdown failed");
    if (entered) xl_android_unbind();
    entered=success=0;
}
