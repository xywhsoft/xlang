/* This fixture records a URI request without opening a browser. */
#include <__xl_runtime/xl_app_host.h>
#include <stdint.h>
#include <string.h>

static int calls;

static int available(void* context, const char* name)
{
    return context == &calls && (!strcmp(name, "openUri") ||
        !strcmp(name, "resourceDir") || !strcmp(name, "dataDir") || !strcmp(name, "cacheDir"));
}

static int open_test_uri(void* context, const char* uri)
{
    ++*(int*)context;
    return !strcmp(uri, "https://example.invalid/test");
}

static const char* directory(void* context, const char* name)
{
#ifdef _WIN32
#define ROOT "C:/fixture/"
#else
#define ROOT "/fixture/"
#endif
    if (context != &calls) return NULL;
    if (!strcmp(name, "resourceDir")) return ROOT "assets";
    if (!strcmp(name, "dataDir")) return ROOT "data";
    if (!strcmp(name, "cacheDir")) return ROOT "cache";
    return NULL;
}

int64_t install_test_host(void)
{
    XL_AppHostV1 host = {sizeof(host), 2, &calls, directory, available, open_test_uri};
    if (xlAppInstallV1(&host)) return 0;
    host.version = 1;
    return xlAppInstallV1(&host) && !xlAppInstallV1(&host);
}

int64_t test_uri_calls(void)
{
    return calls;
}
