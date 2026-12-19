#ifndef XL_APP_HOST_V1_H
#define XL_APP_HOST_V1_H
/* Install once on the application thread before using app.*. The host owns
 * its context for the lifetime of the program. All callbacks are synchronous. */
typedef struct XL_AppHostV1 {
    unsigned size;
    unsigned version;
    void* context;
    const char* (*directory)(void* context, const char* service);
    int (*hasService)(void* context, const char* service);
    int (*openUri)(void* context, const char* uri);
} XL_AppHostV1;

/* Set base.size to sizeof(XL_AppHostV2), base.version to 2. A returned
 * UTF-8 string is copied immediately, and must remain valid until the next
 * callback on this thread. Return "" for empty text or a cancelled picker,
 * NULL for failure. Hosts own UI dispatch and platform permissions. */
typedef struct XL_AppHostV2 {
    XL_AppHostV1 base;
    const char* (*readText)(void* context, const char* service);
    int (*setClipboardText)(void* context, const char* text);
    int (*hasPermission)(void* context, const char* name);
} XL_AppHostV2;
#ifdef __cplusplus
extern "C" {
#endif
int xlAppInstallV1(const XL_AppHostV1* host);
int xlAppInstallV2(const XL_AppHostV2* host);
#ifdef __cplusplus
}
#endif
#endif

#if defined(XL_APP_IMPLEMENTATION) && !defined(XL_APP_DEFINED)
#define XL_APP_DEFINED
#include <string.h>
#include "xl_app_platform.h"

static XL_AppHostV2 xl_app_host;
#define xl_app xl_app_host.base

int xlAppInstallV1(const XL_AppHostV1* host)
{
    if (xl_app.version || !host || host->size < sizeof(*host) || host->version != 1) return 0;
    xl_app = *host;
    return 1;
}

int xlAppInstallV2(const XL_AppHostV2* host)
{
    if (xl_app.version || !host || host->base.size < sizeof(*host) || host->base.version != 2) return 0;
    xl_app_host = *host;
    return 1;
}

static int xl_app_has(const char* service)
{
    if (!service || !*service) return 0;
    if (xl_app.hasService) return xl_app.hasService(xl_app.context,service);
    if (!strcmp(service,"openUri")) {
#ifdef __ANDROID__
        return xl_app.openUri || xl_platform_has(service);
#else
        return 1;
#endif
    }
    if (!strcmp(service,"clipboardText") || !strcmp(service,"pickFile") || !strcmp(service,"lifecycleState"))
        return xl_app_host.readText || xl_platform_has(service);
    if (!strcmp(service,"setClipboardText"))
        return xl_app_host.setClipboardText || xl_platform_has(service);
    if (!strcmp(service,"hasPermission"))
        return xl_app_host.hasPermission || xl_platform_has(service);
    if (strcmp(service,"resourceDir") && strcmp(service,"dataDir") && strcmp(service,"cacheDir") &&
        strcmp(service,"configDir") && strcmp(service,"tempDir")) return 0;
#ifdef __ANDROID__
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
#ifdef __ANDROID__
    (void)portable;
    cache=cache || !strcmp(service,"tempDir");
    if (cache) {
        char* value=xrtEnvGet("XLANG_CACHE_DIR");
        if (value && xrtPathIsAbs(value)) return value;
        xrtFree(value);
    }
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
    if (!strcmp(service,"tempDir")) {
        char* path=xrtPathTemp();
        if (path && xrtPathIsAbs(path)) return path;
        xrtFree(path);
#ifdef _WIN32
        xrtSetErrorKind(XERR_STATE);
        return NULL;
#else
        return xrtStrDup("/tmp");
#endif
    }
    int config=!strcmp(service,"configDir");
    char* exe=xrtPathExecutable();
    char* name=exe?xrtPathName(exe):NULL;
    xrtFree(exe);
    if (!name) return NULL;
#ifdef _WIN32
    char* base=xrtEnvGet(config?"APPDATA":"LOCALAPPDATA");
    if (!base || !xrtPathIsAbs(base)) {
        xrtFree(base);
        base=xrtPathHome();
    }
#else
    char* base=xrtEnvGet(config?"XDG_CONFIG_HOME":cache?"XDG_CACHE_HOME":"XDG_DATA_HOME");
    if (!base || !xrtPathIsAbs(base)) {
        xrtFree(base);
        char* home=xrtPathHome();
        base=home?xrtPathJoin(home,config?".config":cache?".cache":".local/share"):NULL;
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

static char* xl_app_read(const char* service)
{
    if (!xl_app_has(service)) {
        xrtSetErrorKind(XERR_UNSUPPORTED);
        return NULL;
    }
    char* result;
    if (xl_app_host.readText) {
        const char* value=xl_app_host.readText(xl_app.context,service);
        result=value?xrtStrDup(value):NULL;
    } else result=xl_platform_read(service);
    if (result && !strcmp(service,"pickFile") && *result && !xrtPathIsAbs(result)) {
        xrtFree(result);
        result=NULL;
    }
    if (!result && !xrtGetError()) xrtSetErrorKind(XERR_STATE);
    return result;
}

static int xl_app_set_clipboard(const char* text)
{
    if (!text || !xl_app_has("setClipboardText")) return 0;
    if (xl_app_host.setClipboardText) return xl_app_host.setClipboardText(xl_app.context,text);
    return xl_platform_write(text);
}

static int xl_app_permission(const char* name)
{
    if (!name || !*name || !xl_app_has("hasPermission")) return 0;
    if (xl_app_host.hasPermission) return xl_app_host.hasPermission(xl_app.context,name);
    return xl_platform_permission(name);
}

static char* xl_app_state(void)
{
    if (!xl_app_has("lifecycleState")) return xrtStrDup("unknown");
    return xl_app_read("lifecycleState");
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
#ifdef __ANDROID__
    return xl_platform_open(uri);
#else
    return xrtProcessOpen(uri);
#endif
}
#endif
#undef xl_app
#endif
