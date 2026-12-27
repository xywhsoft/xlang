/* xl run 把本文件与同目录的示例一起编译。所有数据只保存在本进程。 */
#include <__xl_runtime/xl_app_host.h>
#include <stdint.h>
#include <string.h>

/* 宿主会在回调结束后继续使用 context，所以用静态存储。 */
typedef struct {
    char clipboard[128];
    int selections;
} DemoState;

static DemoState state;

static int available(void *context, const char *service)
{
    if (context != &state) return 0;
    return !strcmp(service, "lessonHost") || !strcmp(service, "openUri") ||
           !strcmp(service, "clipboardText") || !strcmp(service, "setClipboardText") ||
           !strcmp(service, "pickFile");
}

/* 只比较字符串。没有浏览器调用或网络请求。 */
static int accept_uri(void *context, const char *uri)
{
    return context == &state && !strcmp(uri, "https://example.invalid/lesson");
}

static int save_text(void *context, const char *value)
{
    DemoState *demo = (DemoState *)context;
    size_t length = strlen(value);
    if (length >= sizeof(demo->clipboard)) return 0;
    memcpy(demo->clipboard, value, length + 1);
    return 1;
}

static const char *read_text(void *context, const char *service)
{
    DemoState *demo = (DemoState *)context;
    if (!strcmp(service, "clipboardText")) return demo->clipboard;
    if (strcmp(service, "pickFile")) return NULL;

    /* 第一次模拟选择，第二次模拟取消。不访问这个路径。 */
    if (demo->selections++ != 0) return "";
#ifdef _WIN32
    return "C:/lesson/stock.json";
#else
    return "/lesson/stock.json";
#endif
}

int64_t install_lesson_host(void)
{
    XL_AppHostV2 host = {
        {sizeof(XL_AppHostV2), 2, &state, NULL, available, accept_uri},
        read_text, save_text, NULL
    };
    return xlAppInstallV2(&host);
}
