/* Compiled in the activity adapter, never in an ordinary Android .so.
 * Retain the application context, not the Activity or another thread's env. */
#include <android/native_activity.h>
#include <pthread.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static pthread_mutex_t xl_android_lock=PTHREAD_MUTEX_INITIALIZER;
static JavaVM* xl_vm;
static jobject xl_context;
static const char* xl_state="unknown";

typedef struct XL_Jni {
    JavaVM* vm;
    JNIEnv* env;
    jobject app;
    int attached, frame;
} XL_Jni;

static void xl_jni_end(XL_Jni* scope)
{
    JNIEnv* env=scope->env;
    if (env && (*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env);
    if (scope->frame) (*env)->PopLocalFrame(env,NULL);
    if (scope->attached) (*scope->vm)->DetachCurrentThread(scope->vm);
}

static int xl_jni_start(XL_Jni* scope, JavaVM* vm)
{
    memset(scope,0,sizeof(*scope));
    if (!vm) return 0;
    scope->vm=vm;
    int status=(*vm)->GetEnv(vm,(void**)&scope->env,JNI_VERSION_1_6);
    if (status==JNI_EDETACHED) {
        if ((*vm)->AttachCurrentThread(vm,&scope->env,NULL)!=JNI_OK) return 0;
        scope->attached=1;
    } else if (status!=JNI_OK) return 0;
    JNIEnv* env=scope->env;
    if ((*env)->PushLocalFrame(env,48)<0) {xl_jni_end(scope);return 0;}
    scope->frame=1;
    return 1;
}

static int xl_jni_open(XL_Jni* scope)
{
    pthread_mutex_lock(&xl_android_lock);
    JavaVM* vm=xl_vm;
    pthread_mutex_unlock(&xl_android_lock);
    if (!xl_jni_start(scope,vm)) return 0;
    JNIEnv* env=scope->env;
    pthread_mutex_lock(&xl_android_lock);
    if (xl_context) scope->app=(*env)->NewLocalRef(env,xl_context);
    pthread_mutex_unlock(&xl_android_lock);
    if (scope->app) return 1;
    xl_jni_end(scope);
    return 0;
}

static jmethodID xl_method(JNIEnv* e, jobject object, const char* name, const char* signature)
{
    if (!object || (*e)->ExceptionCheck(e)) return NULL;
    jclass type=(*e)->GetObjectClass(e,object);
    return type?(*e)->GetMethodID(e,type,name,signature):NULL;
}

static jobject xl_get(JNIEnv* e, jobject object, const char* name, const char* signature)
{
    jmethodID method=xl_method(e,object,name,signature);
    if (!method) return NULL;
    jobject value=(*e)->CallObjectMethod(e,object,method);
    return (*e)->ExceptionCheck(e)?NULL:value;
}

/* JNI's modified UTF-8 cannot represent a supplementary scalar as four
 * bytes. Use the Java UTF-8 codec in both directions. */
static jstring xl_to_java(JNIEnv* e, const char* text)
{
    size_t size=strlen(text);
    if (size>INT32_MAX || (*e)->ExceptionCheck(e)) return NULL;
    jbyteArray bytes=(*e)->NewByteArray(e,(jsize)size);
    if (!bytes) return NULL;
    if (size) (*e)->SetByteArrayRegion(e,bytes,0,(jsize)size,(const jbyte*)text);
    if ((*e)->ExceptionCheck(e)) return NULL;
    jclass type=(*e)->FindClass(e,"java/lang/String");
    if (!type) return NULL;
    jmethodID ctor=(*e)->GetMethodID(e,type,"<init>","([BLjava/lang/String;)V");
    if (!ctor) return NULL;
    jstring charset=(*e)->NewStringUTF(e,"UTF-8");
    return charset?(*e)->NewObject(e,type,ctor,bytes,charset):NULL;
}

static char* xl_from_java(JNIEnv* e, jstring text, char* (*copy)(const char*))
{
    jmethodID method=xl_method(e,text,"getBytes","(Ljava/lang/String;)[B");
    if (!method) return NULL;
    jstring charset=(*e)->NewStringUTF(e,"UTF-8");
    if (!charset) return NULL;
    jbyteArray bytes=(*e)->CallObjectMethod(e,text,method,charset);
    if ((*e)->ExceptionCheck(e) || !bytes) return NULL;
    jsize size=(*e)->GetArrayLength(e,bytes);
    char* buffer=malloc((size_t)size+1);
    if (!buffer) return NULL;
    if (size) (*e)->GetByteArrayRegion(e,bytes,0,size,(jbyte*)buffer);
    buffer[size]=0;
    char* result=(*e)->ExceptionCheck(e) || memchr(buffer,0,(size_t)size)?NULL:copy(buffer);
    free(buffer);
    return result;
}

static void xl_android_state(const char* state)
{
    pthread_mutex_lock(&xl_android_lock);
    xl_state=state;
    pthread_mutex_unlock(&xl_android_lock);
}

static void xl_android_bind(ANativeActivity* activity)
{
    XL_Jni scope;
    if (!xl_jni_start(&scope,activity->vm)) return;
    JNIEnv* e=scope.env;
    jobject app=xl_get(e,activity->clazz,"getApplicationContext","()Landroid/content/Context;");
    jobject global=app?(*e)->NewGlobalRef(e,app):NULL;
    if (global) {
        pthread_mutex_lock(&xl_android_lock);
        jobject old=xl_context;
        xl_vm=activity->vm;
        xl_context=global;
        xl_state="created";
        pthread_mutex_unlock(&xl_android_lock);
        if (old) (*e)->DeleteGlobalRef(e,old);
        jobject cache=xl_get(e,app,"getCacheDir","()Ljava/io/File;");
        jstring path=xl_get(e,cache,"getAbsolutePath","()Ljava/lang/String;");
        char* dir=xl_from_java(e,path,strdup);
        if (dir && *dir=='/') setenv("XLANG_CACHE_DIR",dir,1);
        free(dir);
    }
    xl_jni_end(&scope);
}

static void xl_android_unbind(void)
{
    pthread_mutex_lock(&xl_android_lock);
    JavaVM* vm=xl_vm;
    jobject app=xl_context;
    xl_context=NULL;
    xl_state="destroyed";
    pthread_mutex_unlock(&xl_android_lock);
    XL_Jni scope;
    if (app && xl_jni_start(&scope,vm)) {
        (*scope.env)->DeleteGlobalRef(scope.env,app);
        xl_jni_end(&scope);
    }
}

int xlAndroidHasService(const char* key)
{
    if (!strcmp(key,"lifecycleState")) return 1;
    pthread_mutex_lock(&xl_android_lock);
    int ready=xl_context!=NULL;
    pthread_mutex_unlock(&xl_android_lock);
    return ready && (!strcmp(key,"clipboardText") || !strcmp(key,"setClipboardText") ||
                     !strcmp(key,"hasPermission") || !strcmp(key,"openUri"));
}

static jobject xl_clipboard(XL_Jni* scope)
{
    JNIEnv* e=scope->env;
    jmethodID get=xl_method(e,scope->app,"getSystemService","(Ljava/lang/String;)Ljava/lang/Object;");
    if (!get) return NULL;
    jstring service=(*e)->NewStringUTF(e,"clipboard");
    if (!service) return NULL;
    jobject value=(*e)->CallObjectMethod(e,scope->app,get,service);
    return (*e)->ExceptionCheck(e)?NULL:value;
}

char* xlAndroidReadText(const char* key, char* (*copy)(const char*))
{
    if (!strcmp(key,"lifecycleState")) {
        pthread_mutex_lock(&xl_android_lock);
        const char* state=xl_state;
        pthread_mutex_unlock(&xl_android_lock);
        return copy(state);
    }
    XL_Jni scope;
    if (strcmp(key,"clipboardText") || !xl_jni_open(&scope)) return NULL;
    JNIEnv* e=scope.env;
    jobject manager=xl_clipboard(&scope);
    jobject clip=xl_get(e,manager,"getPrimaryClip","()Landroid/content/ClipData;");
    char* result=NULL;
    if (manager && !clip && !(*e)->ExceptionCheck(e)) result=copy("");
    if (clip) {
        jmethodID itemAt=xl_method(e,clip,"getItemAt","(I)Landroid/content/ClipData$Item;");
        jobject item=itemAt?(*e)->CallObjectMethod(e,clip,itemAt,0):NULL;
        jobject value=xl_get(e,item,"getText","()Ljava/lang/CharSequence;");
        if (item && !value && !(*e)->ExceptionCheck(e)) result=copy("");
        if (value) result=xl_from_java(e,xl_get(e,value,"toString","()Ljava/lang/String;"),copy);
    }
    xl_jni_end(&scope);
    return result;
}

static int xl_android_copy(XL_Jni* scope, jstring value)
{
    JNIEnv* e=scope->env;
    jobject manager=xl_clipboard(scope);
    jmethodID set=xl_method(e,manager,"setPrimaryClip","(Landroid/content/ClipData;)V");
    if (!set) return 0;
    jclass type=(*e)->FindClass(e,"android/content/ClipData");
    if (!type) return 0;
    jmethodID make=(*e)->GetStaticMethodID(e,type,"newPlainText",
        "(Ljava/lang/CharSequence;Ljava/lang/CharSequence;)Landroid/content/ClipData;");
    if (!make) return 0;
    jobject clip=(*e)->CallStaticObjectMethod(e,type,make,NULL,value);
    if ((*e)->ExceptionCheck(e) || !clip) return 0;
    (*e)->CallVoidMethod(e,manager,set,clip);
    return !(*e)->ExceptionCheck(e);
}

static int xl_android_open(XL_Jni* scope, jstring value)
{
    JNIEnv* e=scope->env;
    jclass uri=(*e)->FindClass(e,"android/net/Uri");
    if (!uri) return 0;
    jmethodID parse=(*e)->GetStaticMethodID(e,uri,"parse","(Ljava/lang/String;)Landroid/net/Uri;");
    if (!parse) return 0;
    jobject target=(*e)->CallStaticObjectMethod(e,uri,parse,value);
    if ((*e)->ExceptionCheck(e) || !target) return 0;
    jclass type=(*e)->FindClass(e,"android/content/Intent");
    if (!type) return 0;
    jmethodID ctor=(*e)->GetMethodID(e,type,"<init>","(Ljava/lang/String;Landroid/net/Uri;)V");
    if (!ctor) return 0;
    jstring action=(*e)->NewStringUTF(e,"android.intent.action.VIEW");
    if (!action) return 0;
    jobject intent=(*e)->NewObject(e,type,ctor,action,target);
    jmethodID flags=xl_method(e,intent,"addFlags","(I)Landroid/content/Intent;");
    if (!flags) return 0;
    (*e)->CallObjectMethod(e,intent,flags,0x10000000); /* FLAG_ACTIVITY_NEW_TASK */
    jmethodID start=xl_method(e,scope->app,"startActivity","(Landroid/content/Intent;)V");
    if (!start) return 0;
    (*e)->CallVoidMethod(e,scope->app,start,intent);
    return !(*e)->ExceptionCheck(e);
}

int xlAndroidCommand(const char* key, const char* text)
{
    XL_Jni scope;
    if (!xl_jni_open(&scope)) return 0;
    JNIEnv* e=scope.env;
    jstring value=xl_to_java(e,text);
    int result=0;
    if (value && !(*e)->ExceptionCheck(e)) {
        if (!strcmp(key,"hasPermission")) {
            jmethodID check=xl_method(e,scope.app,"checkCallingOrSelfPermission","(Ljava/lang/String;)I");
            if (check) result=(*e)->CallIntMethod(e,scope.app,check,value)==0 && !(*e)->ExceptionCheck(e);
        } else if (!strcmp(key,"openUri")) result=xl_android_open(&scope,value);
        else if (!strcmp(key,"setClipboardText")) result=xl_android_copy(&scope,value);
    }
    xl_jni_end(&scope);
    return result;
}
