#include <stdint.h>

#if defined(__ANDROID__) || defined(XL_MOBILE_HOST_TEST)
#include <jni.h>
#include <pthread.h>
#include <string.h>

/* Publish only a class reference. Activities and callbacks stay in Java.
 * Never pass a JNIEnv or a borrowed local reference across native threads. */
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static JavaVM* vm;
static jclass host;
static jmethodID command_method, path_method;

JNIEXPORT void JNICALL Java_org_xlang_mobile_MobileActivity_bind(
    JNIEnv* env, jclass caller, jclass type)
{
    (void)caller;
    JavaVM* machine;
    if ((*env)->GetJavaVM(env, &machine) != JNI_OK) return;
    pthread_mutex_lock(&lock);
    if (!host) {
        jmethodID command = (*env)->GetStaticMethodID(env, type, "command", "(IJ[B)J");
        jmethodID path = command ? (*env)->GetStaticMethodID(env, type, "path", "(J)[B") : NULL;
        if (path) {
            host = (*env)->NewGlobalRef(env, type);
            if (host) {
                command_method = command;
                path_method = path;
                vm = machine;
            }
        }
    }
    pthread_mutex_unlock(&lock);
}

static JNIEnv* enter(int* attached)
{
    pthread_mutex_lock(&lock);
    JavaVM* machine = vm;
    pthread_mutex_unlock(&lock);
    if (!machine) return NULL;
    JNIEnv* env = NULL;
    jint status = (*machine)->GetEnv(machine, (void**)&env, JNI_VERSION_1_6);
    if (status == JNI_EDETACHED) {
        if ((*machine)->AttachCurrentThread(machine, &env, NULL) != JNI_OK) return NULL;
        *attached = 1;
    } else if (status != JNI_OK) return NULL;
    return env;
}

static int leave(JNIEnv* env, int attached)
{
    int ok = !(*env)->ExceptionCheck(env);
    if (!ok) (*env)->ExceptionClear(env);
    if (attached) (*vm)->DetachCurrentThread(vm);
    return ok;
}

int64_t xl_mobile_command_v1(int64_t op, int64_t id, const char* text)
{
    int attached = 0;
    JNIEnv* env = enter(&attached);
    if (!env) return 0;
    jbyteArray data = NULL;
    jlong result = 0;
    if (text && *text) {
        size_t n = strlen(text);
        if (n > 4095) goto done;
        data = (*env)->NewByteArray(env, (jsize)n);
        if (!data) goto done;
        (*env)->SetByteArrayRegion(env, data, 0, (jsize)n, (const jbyte*)text);
        if ((*env)->ExceptionCheck(env)) goto done;
    }
    result = (*env)->CallStaticLongMethod(env, host, command_method, (jint)op, (jlong)id, data);
done:
    if (data) (*env)->DeleteLocalRef(env, data);
    return leave(env, attached) ? result : 0;
}

/* XLang copies an extern string immediately. Cache paths are absolute UTF-8. */
const char* xl_mobile_path_v1(int64_t id)
{
    static _Thread_local char path[4096];
    int attached = 0;
    JNIEnv* env = enter(&attached);
    if (!env) return "";
    path[0] = 0;
    jbyteArray data = (*env)->CallStaticObjectMethod(env, host, path_method, (jlong)id);
    if (!(*env)->ExceptionCheck(env) && data) {
        jsize n = (*env)->GetArrayLength(env, data);
        if (n > 0 && n < (jsize)sizeof(path)) {
            (*env)->GetByteArrayRegion(env, data, 0, n, (jbyte*)path);
            path[n] = 0;
        }
        (*env)->DeleteLocalRef(env, data);
    }
    return leave(env, attached) ? path : "";
}
#else
int64_t xl_mobile_command_v1(int64_t op, int64_t id, const char* text)
{
    (void)op;
    (void)id;
    (void)text;
    return 0;
}

const char* xl_mobile_path_v1(int64_t id)
{
    (void)id;
    return "";
}
#endif
