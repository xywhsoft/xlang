#include <__xl_runtime/xl_app_host.h>
#include <stdint.h>
#include <string.h>

#ifdef _WIN32
#define ROOT "C:/fixture/"
#else
#define ROOT "/fixture/"
#endif

static char text[128];
static int writes, picks;

static const char* directory(void* context, const char* key)
{
    if (!strcmp(key,"configDir")) return ROOT "config";
    if (!strcmp(key,"tempDir")) return ROOT "temp";
    return NULL;
}

static int has(void* context, const char* key)
{
    return context==text && strcmp(key,"openUri")!=0;
}

static const char* read_text(void* context, const char* key)
{
    if (!strcmp(key,"clipboardText")) return (const char*)context;
    if (!strcmp(key,"lifecycleState")) return "paused";
    if (strcmp(key,"pickFile")) return NULL;
    ++picks;
    if (picks==1) return ROOT "chosen.txt";
    if (picks==2) return "";
    return "relative.txt";
}

static int write_text(void* context, const char* value)
{
    ++writes;
    if (strlen(value)>=sizeof(text)) return 0;
    strcpy((char*)context,value);
    return 1;
}

static int permission(void* context, const char* name)
{
    return context==text && !strcmp(name,"test.granted");
}

int64_t install_services(void)
{
    XL_AppHostV2 host = {{sizeof(XL_AppHostV1),2,text,directory,has,NULL},read_text,write_text,permission};
    if (xlAppInstallV2(&host)) return 0;
    host.base.size=sizeof(host);
    if (xlAppInstallV1(&host.base) || !xlAppInstallV2(&host)) return 0;
    host.base.version=1;
    return !xlAppInstallV1(&host.base);
}

int64_t service_writes(void) { return writes; }
