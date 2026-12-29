#ifndef XLANG_MYSQL_CLIENT_PLUGINS_H
#define XLANG_MYSQL_CLIENT_PLUGINS_H

#include <stdint.h>

/* Compile the provider with the matching Connector/C mysql.h. Every descriptor,
 * callback and referenced string must live at least as long as this module. */
struct st_mysql_client_plugin;
typedef struct {
    uint32_t version;
    uint32_t count;
    struct st_mysql_client_plugin *const *entries;
} XlMysqlPluginTable;

#ifdef _WIN32
#define XL_MYSQL_TABLE_EXPORT __declspec(dllexport)
#else
#define XL_MYSQL_TABLE_EXPORT __attribute__((visibility("default")))
#endif

#ifdef __cplusplus
#define XL_MYSQL_TABLE_LINKAGE extern "C" {
#define XL_MYSQL_TABLE_END }
#else
#define XL_MYSQL_TABLE_LINKAGE
#define XL_MYSQL_TABLE_END
#endif

/* Supply a static array of descriptor pointers, not a pointer to an array. */
#define XL_MYSQL_CLIENT_PLUGINS(array) \
    XL_MYSQL_TABLE_LINKAGE XL_MYSQL_TABLE_EXPORT XlMysqlPluginTable xlang_mysql_plugins_v1 = { \
        1, (uint32_t)(sizeof(array) / sizeof((array)[0])), (array) \
    }; XL_MYSQL_TABLE_END

#endif
