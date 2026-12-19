#ifndef XL_APP_HOST_V1_H
#define XL_APP_HOST_V1_H
/* Install before the first app.* call, on the application thread. The host
 * retains its context and returned UTF-8 until shutdown. All reads are
 * synchronous. A host accepting a URI owns any necessary UI dispatch. */
typedef struct XL_AppHostV1 {
    unsigned size;
    unsigned version;
    void* context;
    const char* (*directory)(void* context, const char* service);
    int (*hasService)(void* context, const char* service);
    int (*openUri)(void* context, const char* uri);
} XL_AppHostV1;
#ifdef __cplusplus
extern "C" {
#endif
int xlAppInstallV1(const XL_AppHostV1* host);
#ifdef __cplusplus
}
#endif
#endif

#if defined(XL_APP_IMPLEMENTATION) && !defined(XL_APP_DEFINED)
#define XL_APP_DEFINED
#include <string.h>
static XL_AppHostV1 xl_app;

int xlAppInstallV1(const XL_AppHostV1* host)
{
    if (xl_app.version || !host || host->size < sizeof(xl_app) || host->version != 1) return 0;
    xl_app = *host;
    return 1;
}

static int xl_app_has(const char* service)
{
    if (!service || !*service) return 0;
    if (xl_app.hasService) return xl_app.hasService(xl_app.context, service);
    if (!strcmp(service, "openUri")) {
#if defined(__ANDROID__)
        return xl_app.openUri != NULL;
#else
        return 1;
#endif
    }
    if (strcmp(service,"resourceDir") && strcmp(service,"dataDir") && strcmp(service,"cacheDir")) return 0;
#if defined(__ANDROID__)
    if (xl_app.directory) return 1;
    char* value=xrtEnvGet(!strcmp(service,"resourceDir")?"XLANG_RESOURCE_DIR":"XLANG_DATA_DIR");
    int available=value && xrtPathIsAbs(value);
    xrtFree(value);
    return available;
#else
    return 1;
#endif
}

static char* xl_app_directory(const char* service, int portable)
{
    if (xl_app.directory) {
        const char* value=xl_app.directory(xl_app.context,service);
        if (value && xrtPathIsAbs(value)) return xrtStrDup(value);
        xrtSetErrorKind(XERR_UNSUPPORTED);
        return NULL;
    }
    int resource=!strcmp(service,"resourceDir"), cache=!strcmp(service,"cacheDir");
#if defined(__ANDROID__)
    (void)portable;
    char* root=xrtEnvGet(resource?"XLANG_RESOURCE_DIR":"XLANG_DATA_DIR");
    if (!root || !xrtPathIsAbs(root)) {
        xrtFree(root);
        xrtSetErrorKind(XERR_UNSUPPORTED);
        return NULL;
    }
    if (!cache) return root;
    char* path=xrtPathJoin(root,"cache");
    xrtFree(root);
    return path;
#else
    if (resource || portable) return xrtPathAppDir();
    char* exe=xrtPathExecutable();
    char* name=exe?xrtPathName(exe):NULL;
    xrtFree(exe);
    if (!name) return NULL;
#ifdef _WIN32
    char* base=xrtEnvGet("LOCALAPPDATA");
    if (!base) base=xrtPathHome();
#else
    char* base=xrtEnvGet(cache?"XDG_CACHE_HOME":"XDG_DATA_HOME");
    if (!base || !xrtPathIsAbs(base)) {
        xrtFree(base);
        char* home=xrtPathHome();
        base=home?xrtPathJoin(home,cache?".cache":".local/share"):NULL;
        xrtFree(home);
    }
#endif
    char* path=base && xrtPathIsAbs(base)?xrtPathJoin(base,name):NULL;
    xrtFree(name);
    xrtFree(base);
#ifdef _WIN32
    if (cache && path) {
        char* child=xrtPathJoin(path,"cache");
        xrtFree(path);
        path=child;
    }
#endif
    if (!path && !xrtGetError()) xrtSetErrorKind(XERR_STATE);
    return path;
#endif
}

#ifdef XL_APP_URI
static int xl_app_uri(const char* uri)
{
    if (!uri || !*uri || strpbrk(uri,"\r\n") ||
        (strncmp(uri,"https://",8) && strncmp(uri,"http://",7) && strncmp(uri,"mailto:",7))) {
        xrtSetErrorKind(XERR_ARGUMENT);
        return 0;
    }
    if (!xl_app_has("openUri")) return 0;
    if (xl_app.openUri) return xl_app.openUri(xl_app.context,uri);
#if defined(__ANDROID__)
    return 0;
#else
    return xrtProcessOpen(uri);
#endif
}
#endif
#endif
