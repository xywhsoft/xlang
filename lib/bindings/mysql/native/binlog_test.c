/* Offline replication options and v4 file frames. No server is contacted. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <winsock2.h>
#include <windows.h>
#endif
#include <mysql.h>
#include "../include/mysql_binding_abi.h"
#define API
#include "mysql_binlog.inc"

static void options(void)
{
    char name[] = "stock.000008";
    void *rpl = xl_mysql_replica_new();
    assert(rpl);
    assert(!xl_mysql_replica_set(rpl, name, UINT32_MAX, UINT32_MAX, UINT16_MAX, 1));
    name[0] = 'x';
    assert(!strcmp(xl_mysql_replica_name(rpl), "stock.000008"));
    unsigned long start = 0;
    unsigned replica = 0, flags = 0, semi = 0;
    assert(!xl_mysql_replica_get(rpl, &start, &replica, &flags, &semi));
    assert(start == UINT32_MAX && replica == UINT32_MAX && flags == UINT16_MAX && semi == 1);
    assert(xl_mysql_replica_set(rpl, name, 3, 17, 0, 0) == -1);
    assert(xl_mysql_replica_set(rpl, name, 4, 0, 0, 0) == -1);
    assert(xl_mysql_replica_set(rpl, name, 4, 17, 65536u, 0) == -1);
    assert(xl_mysql_replica_set(rpl, name, 4, 17, 0, 2) == -1);
    assert(xl_mysql_replica_set(rpl, "", 4, 17, 0, 0) == -1);
    assert(!strcmp(xl_mysql_replica_name(rpl), "stock.000008"));
    assert(!xl_mysql_replica_errno(rpl) && !*xl_mysql_replica_error(rpl));
    xl_mysql_replica_close(rpl);
    xl_mysql_replica_close(NULL);
}

static void frames(void)
{
    unsigned char data[50] = {0xfe, 'b', 'i', 'n'};
    data[8] = XID_EVENT;
    data[13] = 27;
    data[23] = 101;
    data[30] = 0x80;
    data[35] = STOP_EVENT;
    data[40] = 19;
    unsigned ts, server, size, next, flags;
    uint64_t xid;
#define HEADER(n, o) xl_mysql_binlog_header((const char *)data, n, o, &ts, &server, &size, &next, &flags, &xid)
    for (size_t i = 0; i <= sizeof(data); ++i) {
        int code = HEADER(i, 4);
        if (i < 4) assert(code == -1);
        else if (i == 4) assert(code == 0);
        else if (i < 31) assert(code == -2);
        else {
            assert(code == XID_EVENT && size == 27 && xid == UINT64_C(0x8000000000000065));
            code = HEADER(i, 31);
            if (i == 31) assert(code == 0);
            else if (i < 50) assert(code == -2);
            else assert(code == STOP_EVENT && size == 19 && xid == 0);
        }
    }
    assert(HEADER(50, SIZE_MAX) == -1 && HEADER(50, 50) == 0);
    data[13] = 26;
    assert(HEADER(50, 4) == -3);
#undef HEADER
}

int main(void)
{
    for (unsigned i = 0; i < 64; ++i) options();
    frames();
    puts("MySQL checkpoint ownership and 51 binlog prefixes ok");
    return 0;
}
