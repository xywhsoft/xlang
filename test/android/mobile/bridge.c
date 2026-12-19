#include <jni.h>
#include <stdint.h>
#include <string.h>

extern int64_t xl_mobile_command_v1(int64_t op, int64_t id, const char* text);
extern const char* xl_mobile_path_v1(int64_t id);

JNIEXPORT jlong JNICALL Java_org_xlang_mobile_HostTest_call(
    JNIEnv* env, jclass type, jint op, jlong id, jbyteArray input)
{
    (void)type;
    jsize n = (*env)->GetArrayLength(env, input);
    char buffer[4096];
    if (n >= (jsize)sizeof(buffer)) return 0;
    (*env)->GetByteArrayRegion(env, input, 0, n, (jbyte*)buffer);
    buffer[n] = 0;
    return xl_mobile_command_v1(op, id, buffer);
}

JNIEXPORT jbyteArray JNICALL Java_org_xlang_mobile_HostTest_path(
    JNIEnv* env, jclass type, jlong id)
{
    (void)type;
    const char* name = xl_mobile_path_v1(id);
    jsize n = (jsize)strlen(name);
    jbyteArray result = (*env)->NewByteArray(env, n);
    if (result) (*env)->SetByteArrayRegion(env, result, 0, n, (const jbyte*)name);
    return result;
}
