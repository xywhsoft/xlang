/* One detached entry per process. Activity instances may be recreated while
 * the worker continues. Only the newest instance may publish state changes. */
#include "xl_android_assets.h"
#include "xl_android_services.h"

#ifdef XL_ANDROID_ARGV
extern int xl_android_main(int,char**);
#else
extern int xl_android_main(void);
#endif

static uintptr_t xl_instance;
static void xl_activity_event(ANativeActivity* a, const char* state)
{
    if ((uintptr_t)a->instance==xl_instance) xl_android_state(state);
}

static void xl_activity_start(ANativeActivity* a) { xl_activity_event(a,"started"); }
static void xl_activity_resume(ANativeActivity* a) { xl_activity_event(a,"active"); }
static void xl_activity_pause(ANativeActivity* a) { xl_activity_event(a,"paused"); }
static void xl_activity_stop(ANativeActivity* a) { xl_activity_event(a,"stopped"); }
static void xl_activity_destroy(ANativeActivity* a)
{
    if ((uintptr_t)a->instance==xl_instance) xl_android_unbind();
}

static void* xl_activity_worker(void* unused)
{
    (void)unused;
#ifdef XL_ANDROID_ARGV
    char name[]="xlang";
    char* argv[]={name,NULL};
    int code=xl_android_main(1,argv);
#else
    int code=xl_android_main();
#endif
    __android_log_print(ANDROID_LOG_INFO,"xlang","exit %d",code);
    return NULL;
}

static void xl_activity_launch(void)
{
    pthread_t thread;
    if (!pthread_create(&thread,NULL,xl_activity_worker,NULL)) pthread_detach(thread);
    else __android_log_write(ANDROID_LOG_ERROR,"xlang","cannot create script thread");
}

void ANativeActivity_onCreate(ANativeActivity* a,void* saved,size_t length)
{
    static pthread_once_t once=PTHREAD_ONCE_INIT;
    (void)saved;
    (void)length;
    if (!xlAssetSetup(a)) {ANativeActivity_finish(a);return;}
    a->instance=(void*)(++xl_instance);
    a->callbacks->onStart=xl_activity_start;
    a->callbacks->onResume=xl_activity_resume;
    a->callbacks->onPause=xl_activity_pause;
    a->callbacks->onStop=xl_activity_stop;
    a->callbacks->onDestroy=xl_activity_destroy;
    xl_android_bind(a);
    pthread_once(&once,xl_activity_launch);
}
