/* A local trace plugin with no server, network, or file operations. */
#include <mysql.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#ifdef _WIN32
#define EXPORT __declspec(dllexport)
#else
#define EXPORT __attribute__((visibility("default")))
#endif

#ifdef EXPECT_OPTION
#define FIXTURE_NAME "xl_trace_label"
#else
#define FIXTURE_NAME "xl_trace_plain"
#endif

static int check_init(char *message, size_t size, int count, va_list arguments)
{
#ifdef EXPECT_OPTION
    if (count == 1 && !strcmp(va_arg(arguments, const char *), "dock-3")) return 0;
#else
    (void)arguments;
    if (!count) return 0;
#endif
    snprintf(message, size, "Expected fixture arguments");
    return 1;
}

EXPORT struct st_mysql_client_plugin _mysql_client_plugin_declaration_ = {
    102, 0x0100, FIXTURE_NAME, "xlang", "Shipping trace test", {4, 3, 2}, "test",
    NULL, check_init, NULL, NULL
};
