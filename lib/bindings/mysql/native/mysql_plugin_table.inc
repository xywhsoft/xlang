/* Connector/C retains the descriptor pointer, including the callbacks. Keep
 * one module reference after successful registration, even if the temporary
 * MYSQL is closed or the client that requested the plugin goes out of scope. */
#include "../include/mysql_client_plugins.h"
#include <stdatomic.h>

#ifdef _WIN32
typedef HMODULE PluginLibrary;

static PluginLibrary plugin_library_open(const char *path, int *valid)
{
    WCHAR wide[32768];
    int count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, wide, 32768);
    if (count < 9 || !((wide[0] >= 'a' && wide[0] <= 'z') || (wide[0] >= 'A' && wide[0] <= 'Z')) ||
        wide[1] != ':' || (wide[2] != '\\' && wide[2] != '/') ||
        _wcsicmp(wide + count - 5, L".dll") || wcschr(wide + 2, L':')) return NULL;
    *valid = 1;
    return LoadLibraryExW(wide, NULL, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
}

static const XlMysqlPluginTable *plugin_table(PluginLibrary lib)
{
    return (const XlMysqlPluginTable *)(void *)GetProcAddress(lib, "xlang_mysql_plugins_v1");
}

static void plugin_library_close(PluginLibrary lib) { FreeLibrary(lib); }
#else
typedef void *PluginLibrary;

static PluginLibrary plugin_library_open(const char *path, int *valid)
{
    if (path[0] != '/' || !path[1]) return NULL;
    *valid = 1;
    return dlopen(path, RTLD_NOW | RTLD_LOCAL);
}

static const XlMysqlPluginTable *plugin_table(PluginLibrary lib)
{
    return dlsym(lib, "xlang_mysql_plugins_v1");
}

static void plugin_library_close(PluginLibrary lib) { dlclose(lib); }
#endif

typedef struct PluginModule {
    PluginLibrary library;
    struct PluginModule *next;
} PluginModule;

static _Atomic(PluginModule *) plugin_modules;

/* The list is append-only. Nothing calls the loader or a user callback with
 * the SDK's registration lock held by this code. */
static int plugin_keep_module(PluginModule *node)
{
    PluginModule *first = atomic_load(&plugin_modules);
    do {
        for (PluginModule *p = first; p; p = p->next)
            if (p->library == node->library) return 0;
        node->next = first;
    } while (!atomic_compare_exchange_weak(&plugin_modules, &first, node));
    return 1;
}

static int plugin_register(MysqlPluginLookup *lookup, const char *name, int type, const char *path)
{
    int valid = 0;
    PluginLibrary lib = plugin_library_open(path, &valid);
    if (!lib) return valid ? -4 : -1;
    int status = -5;
    const XlMysqlPluginTable *table = plugin_table(lib);
    struct st_mysql_client_plugin *selected = NULL;
    if (!table || table->version != 1 || !table->entries || !table->count || table->count > 4096)
        goto done;
    for (uint32_t i = 0; i < table->count; ++i) {
        struct st_mysql_client_plugin *entry = table->entries[i];
        if (!entry || !entry->name) goto done;
        if (entry->type != type || strcmp(entry->name, name)) continue;
        if (selected) goto done;
        selected = entry;
    }
    if (!selected) {
        status = -6;
        goto done;
    }

    /* Allocate before registration. The SDK has no unregister operation. */
    status = -2;
    if (ensure_library() || !(lookup->client = mysql_init(NULL))) goto done;
    PluginModule *node = malloc(sizeof(*node));
    if (!node) goto done;
    node->library = lib;
    lookup->plugin = mysql_client_register_plugin(lookup->client, selected);
    if (lookup->plugin == selected && plugin_keep_module(node)) return 1;
    /* A duplicate can resolve to a descriptor owned by a different module. */
    status = lookup->plugin ? 1 : 0;
    free(node);
done:
    plugin_library_close(lib);
    return status;
}

API void *xl_mysql_plugin_register(const char *name, int type, const char *path)
{
    MysqlPluginLookup *lookup = calloc(1, sizeof(*lookup));
    if (!lookup) return NULL;
    lookup->status = -1;
    if (!plugin_name_ok(name, type) || !path || !*path) return lookup;
    if (plugin_busy) {
        lookup->status = -3;
        return lookup;
    }
    plugin_busy = 1;
    lookup->status = plugin_register(lookup, name, type, path);
    plugin_busy = 0;
    return lookup;
}
