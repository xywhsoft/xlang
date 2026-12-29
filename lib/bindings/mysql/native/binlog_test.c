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

/* The reference file was independently read by mariadb-binlog with
 * checksum verification enabled. The XID is 137. */
static void checksums(void)
{
    unsigned char data[] = {
        0xfe, 0x62, 0x69, 0x6e, 0x00, 0xf1, 0x53, 0x65, 0x0f, 0x17, 0x00, 0x00,
        0x00, 0x7a, 0x00, 0x00, 0x00, 0x7e, 0x00, 0x00, 0x00, 0x00, 0x00, 0x04,
        0x00, 0x38, 0x2e, 0x30, 0x2e, 0x33, 0x36, 0x2d, 0x6c, 0x6f, 0x67, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0xf1, 0x53, 0x65, 0x13, 0x38, 0x0d, 0x00, 0x08,
        0x00, 0x12, 0x00, 0x04, 0x04, 0x04, 0x04, 0x12, 0x00, 0x00, 0x62, 0x00,
        0x04, 0x1a, 0x08, 0x00, 0x00, 0x00, 0x08, 0x08, 0x08, 0x02, 0x00, 0x00,
        0x00, 0x0a, 0x0a, 0x0a, 0x2a, 0x2a, 0x00, 0x12, 0x34, 0x00, 0x0a, 0x28,
        0x00, 0x01, 0x7b, 0x93, 0xac, 0x69, 0x00, 0xf1, 0x53, 0x65, 0x10, 0x17,
        0x00, 0x00, 0x00, 0x1f, 0x00, 0x00, 0x00, 0x9d, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x89, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xa3, 0x72, 0xce,
        0xa3, 0x00, 0xf1, 0x53, 0x65, 0x03, 0x17, 0x00, 0x00, 0x00, 0x17, 0x00,
        0x00, 0x00, 0xb4, 0x00, 0x00, 0x00, 0x00, 0x00, 0xfc, 0xcd, 0xe7, 0x5e,
    };
    unsigned crc = 0;
#define VERIFY(n, o, mode) xl_mysql_binlog_verify((const char *)data, n, o, mode, &crc)
    assert(binlog_crc32((const unsigned char *)"123456789", 9, 0) == 0xcbf43926);
    for (size_t n = 0; n <= sizeof(data); ++n) {
        assert(VERIFY(n, 4, -1) == (n < 126 ? -1 : 1));
        assert(VERIFY(n, 126, 1) == (n < 157 ? -1 : 1));
        assert(VERIFY(n, 157, 1) == (n < 180 ? -1 : 1));
    }
    assert(VERIFY(sizeof(data), SIZE_MAX, 1) == -1);
    assert(VERIFY(sizeof(data), 126, -1) == -2);
    assert(VERIFY(sizeof(data), 126, 0) == -1);
    assert(VERIFY(sizeof(data), 157, 0) == -1);
    assert(VERIFY(sizeof(data), 4, 2) == -1);
    assert(VERIFY(sizeof(data), 4, -1) == 1);
    assert(crc == 0x69ac937bu);
    data[21] |= LOG_EVENT_BINLOG_IN_USE_F;
    assert(VERIFY(sizeof(data), 4, -1) == 1 && data[21] == 1);
    data[21] = 0;
    for (size_t i = 0; i < sizeof(data); ++i) {
        /* No newly computed checksum for a modified byte. */
        data[i] ^= 4;
        crc = 123;
        int status = i < 126 ? VERIFY(sizeof(data), 4, -1) :
                     VERIFY(sizeof(data), i < 157 ? 126 : 157, 1);
        assert(status < 0 && crc == 123);
        data[i] ^= 4;
    }
    data[130] = START_ENCRYPTION_EVENT;
    assert(VERIFY(sizeof(data), 126, 1) == -4);
    data[130] = XID_EVENT;
    memset(data + 153, 0, 4);
    assert(VERIFY(sizeof(data), 126, 1) == -5);
#undef VERIFY
}

int main(void)
{
    for (unsigned i = 0; i < 64; ++i) options();
    checksums();
    frames();
    puts("MySQL checkpoint ownership and 51 binlog prefixes ok");
    return 0;
}
