/* Local trace descriptors for a shipping terminal. This example checks
 * registration and initialization only. It does not attach a network hook. */
#include <mysql.h>
#include <stdarg.h>
#include <stdio.h>
#include "mysql_client_plugins.h"

#ifdef OTHER_VERSION
#define MAJOR 9
#else
#define MAJOR 2
#endif

static int scan_init(char *message, size_t size, int argc, va_list args)
{
    (void)args;
    static int initialized;
    if (!argc && !initialized++) return 0;
    snprintf(message, size, "Unexpected scan initialization");
    return 1;
}

static int reject_init(char *message, size_t size, int argc, va_list args)
{
    (void)argc;
    (void)args;
    snprintf(message, size, "Terminal trace is offline");
    return 1;
}

#define TRACE(id, title, init) \
    {102, 0x0100, id, "xlang", title, {MAJOR, 1, 0}, "test", NULL, init, NULL, NULL}

static struct st_mysql_client_plugin scanner = TRACE("xl_scan", "Scan log", scan_init);
static struct st_mysql_client_plugin printer = TRACE("xl_print", "Label log", NULL);
static struct st_mysql_client_plugin offline = TRACE("xl_offline", "Disabled", reject_init);
static struct st_mysql_client_plugin repeated = TRACE("xl_repeated", "Duplicate", NULL);
static struct st_mysql_client_plugin *const plugins[] = {
    &scanner, &printer, &offline, &repeated, &repeated
};
XL_MYSQL_CLIENT_PLUGINS(plugins);
