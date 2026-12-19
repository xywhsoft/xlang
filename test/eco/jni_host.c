/* A real host JVM exercises the Android adapter's thread and string helpers.
 * Use a Java string as the retained object. No Android service is emulated. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <assert.h>
#include <stdio.h>
#define setenv(name,value,replace) _putenv_s(name,value)
#include "xl_android_services.h"

static const char *sample="xlang 跨平台\n剪贴板 😀🚀";

static void verify_strings(XL_Jni* f) {
    JNIEnv* e=f->env;
    for (int i=0;i<2;i++) {
        const char* input=i?sample:"";
        jstring s=xl_to_java(e,input);
        assert(s && !(*e)->ExceptionCheck(e));
        char* out=xl_from_java(e,s,strdup);
        assert(out && !strcmp(out,input));
        free(out);
    }
    jchar invalid[]={0x61,0,0x62};
    jstring z=(*e)->NewString(e,invalid,3);
    assert(!xl_from_java(e,z,strdup));
}

static void* worker(void* arg) {
    XL_Jni f;
    JNIEnv* env=NULL;
    assert((*xl_vm)->GetEnv(xl_vm,(void**)&env,JNI_VERSION_1_6)==JNI_EDETACHED);
    assert(xl_jni_open(&f));
    assert(f.attached);
    verify_strings(&f);
    char* text=xl_from_java(f.env,f.app,strdup);
    assert(text && !strcmp(text,sample));
    free(text);
    xl_jni_end(&f);
    assert((*xl_vm)->GetEnv(xl_vm,(void**)&env,JNI_VERSION_1_6)==JNI_EDETACHED);
    return NULL;
}

int wmain(int argc, wchar_t** argv) {
    if (argc!=2) return 2;
    HMODULE module=LoadLibraryExW(argv[1],NULL,LOAD_WITH_ALTERED_SEARCH_PATH);
    if (!module) {printf("JVM not loaded %lu\n",GetLastError());return 1;}
    typedef jint (*Create)(JavaVM**, JNIEnv**,void*);
    Create create=(Create)GetProcAddress(module,"JNI_CreateJavaVM");
    assert(create);
    JavaVMOption opt[]={{"-Xcheck:jni",NULL},{"-Xmx64m",NULL}};
    JavaVMInitArgs a={JNI_VERSION_1_6,2,opt,JNI_FALSE};
    JNIEnv* e;
    assert(create(&xl_vm,&e,&a)==0);
    XL_Jni f;
    assert(xl_jni_start(&f,xl_vm) && !f.attached);
    verify_strings(&f);
    jstring s=xl_to_java(e,sample);
    assert(!(*e)->ExceptionCheck(e) && s);
    xl_context=(*e)->NewGlobalRef(e,s);
    xl_jni_end(&f);
    xl_android_state("active");
    assert(xlAndroidHasService("clipboardText"));
    pthread_t threads[4];
    for(int i=0;i<4;i++) assert(!pthread_create(&threads[i],0,worker,NULL));
    for(int i=0;i<4;i++) assert(!pthread_join(threads[i],NULL));
    xl_android_unbind();
    assert(!xlAndroidHasService("clipboardText"));
    char* state=xlAndroidReadText("lifecycleState",strdup);
    assert(state && !strcmp(state,"destroyed"));free(state);
    assert((*xl_vm)->DestroyJavaVM(xl_vm)==JNI_OK);
    printf("JNI_UTF8_THREADS_OK\n");
    return 0;
}
