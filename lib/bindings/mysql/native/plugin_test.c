/* Check unload and initializer reentry against the actual client SDK. */
#ifndef _WIN32
#define _GNU_SOURCE
#include <dlfcn.h>
#else
#include <winsock2.h>
#include <windows.h>
#endif
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <mysql.h>
#include "../include/mysql_binding_abi.h"

static int fail_library;
static int fail_lookup;
static int fail_node;
static int ensure_library(void) { return fail_library; }

#define API
#define malloc(n) (fail_node ? NULL : malloc(n))
#define calloc(n, size) (fail_lookup ? NULL : calloc(n, size))
#include "mysql_plugins.inc"
#undef calloc
#undef malloc

static int resident(const char *path)
{
#ifdef _WIN32
    WCHAR wide[32768];
    assert(MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, wide, 32768));
    return GetModuleHandleW(wide) != NULL;
#else
    void *handle = dlopen(path, RTLD_NOW | RTLD_NOLOAD);
    if (!handle) return 0;
    dlclose(handle);
    return 1;
#endif
}

static const char *provider;
static int callbacks;

static int check_reentry(char *error, size_t length, int argc, va_list unused)
{
    (void)unused;
    assert(argc == 0);
    void *nested = xl_mysql_plugin_register("xl_scan", 102, provider);
    assert(xl_mysql_plugin_status(nested) == -3);
    xl_mysql_plugin_close(nested);
    nested = xl_mysql_plugin_open("pvio_socket", 101, "", 0, NULL);
    assert(xl_mysql_plugin_status(nested) == -3);
    xl_mysql_plugin_close(nested);
    ++callbacks;
    snprintf(error, length, "Registration declined");
    return 1;
}

static void verify(const char *path, const char *name, int expected)
{
    void *lookup = xl_mysql_plugin_register(name, 102, path);
    assert(xl_mysql_plugin_status(lookup) == expected);
    if (expected == 1) {
        assert(!strcmp(xl_mysql_plugin_text(lookup, 0), name));
        assert(xl_mysql_plugin_number(lookup, 2) == 2);
    }
    if (!expected) assert(xl_mysql_plugin_number(lookup, 0) != 0);
    xl_mysql_plugin_close(lookup);
    assert(!plugin_busy);
}

int main(int argc, char **argv)
{
    assert(argc == 3 && !mysql_library_init(0, NULL, NULL));
    provider = argv[1];
    const char *other = argv[2];
    assert(!resident(provider) && !resident(other));
    fail_lookup = 1;
    verify(provider, "xl_scan", -2);
    fail_lookup = 0;
    fail_library = 1;
    verify(provider, "xl_scan", -2);
    fail_library = 0;
    fail_node = 1;
    verify(provider, "xl_scan", -2);
    fail_node = 0;
    assert(!resident(provider));
    verify(provider, "xl_offline", 0);
    verify(provider, "xl_repeated", -5);
    verify(provider, "xl_missing", -6);
    assert(!resident(provider));

    int valid = 0;
    PluginLibrary lib = plugin_library_open(provider, &valid);
    assert(valid && lib);
    const XlMysqlPluginTable *table = plugin_table(lib);
    assert(table && table->count == 5 && !strcmp(table->entries[0]->name, "xl_scan"));
    table->entries[0]->init = check_reentry;
    verify(provider, "xl_scan", 0);
    assert(callbacks == 1);
    plugin_library_close(lib);
    assert(!resident(provider));

    verify(provider, "xl_scan", 1);
    verify(provider, "xl_print", 1);
    for (int i = 0; i < 64; ++i) {
        verify(provider, "xl_scan", 1);
        verify(other, "xl_scan", 1);
        assert(!resident(other));
    }
    PluginModule *first = atomic_load(&plugin_modules);
    assert(resident(provider) && first && !first->next);
    void *found = xl_mysql_plugin_open("xl_scan", 102, "", 0, NULL);
    assert(xl_mysql_plugin_status(found) == 1 && xl_mysql_plugin_number(found, 2) == 2);
    xl_mysql_plugin_close(found);
    mysql_library_end();
    /* This dedicated process owns the whole SDK lifetime. */
    plugin_library_close(first->library);
    free(first);
    assert(!resident(provider));
    puts("MySQL plugin ownership and reentry ok");
    return 0;
}
