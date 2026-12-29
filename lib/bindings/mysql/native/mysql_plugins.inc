/* mysql_client_find_plugin may load a file when the name is not registered.
 * Set MYSQL_PLUGIN_DIR even for lookups and never pass a path as the name. */
#include <stdarg.h>

typedef struct {
    MYSQL *client;
    struct st_mysql_client_plugin *plugin;
    int status;
} MysqlPluginLookup;

static int plugin_name_ok(const char *name, int type)
{
    if (!name || !name[0] || (type != 2 && (type < 100 || type > 104))) return 0;
    for (size_t i = 0; name[i]; ++i) {
        char ch = name[i];
        if (i >= 255 || !((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
                          (ch >= '0' && ch <= '9') || ch == '_' || ch == '-')) return 0;
    }
    return 1;
}

/* Connector/C holds a non-recursive mutex during plugin initialization. */
static _Thread_local int plugin_busy;
#include "mysql_plugin_table.inc"

/* The pinned connector has a 512-byte filename buffer. On Windows it uses
 * the ANSI loader, so reject any path that cannot round-trip unchanged. */
static int plugin_directory(const char *input, char *path, size_t size)
{
    static const char anchor;
#ifdef _WIN32
    WCHAR wide[512], check[512];
    if (!input[0]) {
        HMODULE module;
        if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)&anchor, &module))
            return 0;
        DWORD length = GetModuleFileNameW(module, wide, 512);
        if (!length || length >= 512) return 0;
        WCHAR *slash = wcsrchr(wide, L'\\');
        if (!slash) return 0;
        *slash = 0;
    } else if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, input, -1, wide, 512)) return 0;
    if (!((wide[0] >= 'a' && wide[0] <= 'z') || (wide[0] >= 'A' && wide[0] <= 'Z')) ||
        wide[1] != ':' || (wide[2] != '\\' && wide[2] != '/')) return 0;
    if (!WideCharToMultiByte(CP_ACP, 0, wide, -1, path, (int)size, NULL, NULL) ||
        !MultiByteToWideChar(CP_ACP, 0, path, -1, check, 512) || wcscmp(wide, check)) return 0;
#else
    if (!input[0]) {
        Dl_info module;
        if (!dladdr(&anchor, &module) || !module.dli_fname) return 0;
        char *resolved = realpath(module.dli_fname, NULL);
        if (!resolved) return 0;
        const char *slash = strrchr(resolved, '/');
        size_t length = slash ? (size_t)(slash - resolved) + 1 : 0;
        if (length && length < size) {
            memcpy(path, resolved, length);
            path[length] = '\0';
        }
        free(resolved);
        return length && length < size;
    }
    if (input[0] != '/' || strlen(input) >= size) return 0;
    memcpy(path, input, strlen(input) + 1);
#endif
    return 1;
}

static struct st_mysql_client_plugin *plugin_with_text(MYSQL *client, const char *name, int type, ...)
{
    va_list args;
    va_start(args, type);
    struct st_mysql_client_plugin *plugin = mysql_load_plugin_v(client, name, type, 1, args);
    va_end(args);
    return plugin;
}

API void *xl_mysql_plugin_open(const char *name, int type, const char *directory, int mode, const char *text)
{
    MysqlPluginLookup *lookup = calloc(1, sizeof(*lookup));
    if (!lookup) return NULL;
    lookup->status = -1;
    char path[512];
    if (!plugin_name_ok(name, type) || !directory || mode < 0 || mode > 2 ||
        (mode && !directory[0]) || (mode == 2 && !text) ||
        !plugin_directory(directory, path, sizeof(path)) ||
        strlen(path) + strlen(name) + 6 > sizeof(path)) return lookup;
    if (plugin_busy) {
        lookup->status = -3;
        return lookup;
    }
    plugin_busy = 1;
    lookup->status = -2;
    MYSQL *client = lookup->client = ensure_library() ? NULL : mysql_init(NULL);
    if (client && !mysql_options(client, MYSQL_PLUGIN_DIR, path)) {
        if (mode == 0) lookup->plugin = mysql_client_find_plugin(client, name, type);
        else if (mode == 1) lookup->plugin = mysql_load_plugin(client, name, type, 0);
        else lookup->plugin = plugin_with_text(client, name, type, text);
        lookup->status = lookup->plugin ? 1 : 0;
    }
    plugin_busy = 0;
    return lookup;
}

API void xl_mysql_plugin_close(void *handle)
{
    MysqlPluginLookup *lookup = handle;
    if (!lookup) return;
    if (lookup->client) mysql_close(lookup->client);
    /* The process-wide registry owns the plugin. */
    free(lookup);
}

API int xl_mysql_plugin_status(void *handle)
{
    return handle ? ((MysqlPluginLookup *)handle)->status : -2;
}

API unsigned int xl_mysql_plugin_number(void *handle, int field)
{
    MysqlPluginLookup *lookup = handle;
    if (!lookup) return 0;
    const struct st_mysql_client_plugin *plugin = lookup->plugin;
    if (!plugin) return field == 0 && lookup->client ? mysql_errno(lookup->client) : 0;
    if (field == 0) return (unsigned int)plugin->type;
    if (field == 1) return plugin->interface_version;
    return field >= 2 && field <= 4 ? plugin->version[field - 2] : 0;
}

API const char *xl_mysql_plugin_text(void *handle, int field)
{
    MysqlPluginLookup *lookup = handle;
    if (!lookup) return NULL;
    const struct st_mysql_client_plugin *plugin = lookup->plugin;
    if (!plugin) {
        if (!lookup->client) return NULL;
        if (field == 0) return mysql_sqlstate(lookup->client);
        return field == 1 ? mysql_error(lookup->client) : NULL;
    }
    switch (field) {
        case 0: return plugin->name;
        case 1: return plugin->author;
        case 2: return plugin->desc;
        case 3: return plugin->license;
        default: return NULL;
    }
}
