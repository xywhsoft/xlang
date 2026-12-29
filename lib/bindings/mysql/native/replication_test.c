/* Check transfer and EOF/error handling without connecting to a server. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <winsock2.h>
#include <windows.h>
#endif
#include <mysql.h>
#include <mariadb_rpl.h>
#include "../include/mysql_binding_abi.h"

static MYSQL client;
static MARIADB_RPL_EVENT row;
static unsigned client_error, parse_error, requests, fetches, freed;
static int init_failed, query_failed, open_failed, at_end;

static MARIADB_RPL *new_stream(void *c, unsigned version)
{
    assert(c == &client);
    if (init_failed) return NULL;
    MARIADB_RPL *rpl = mariadb_rpl_init_ex(NULL, version);
    assert(rpl);
    rpl->mysql = c;
    return rpl;
}

static int setup(void *c, const char *sql)
{
    assert(c == &client && strstr(sql, "@master_binlog_checksum") && strstr(sql, "@rpl_semi_sync_slave=0"));
    return query_failed;
}

static int start(MARIADB_RPL *rpl)
{
    assert(rpl && rpl->mysql == &client);
    assert(rpl->flags == 3 && rpl->server_id == 29 && rpl->start_position == 4);
    assert(!strcmp(rpl->filename, "batch.000004") && rpl->verify_checksum);
    requests++;
    return open_failed;
}

static MARIADB_RPL_EVENT *fetch(MARIADB_RPL *rpl, MARIADB_RPL_EVENT *previous)
{
    assert(rpl && !previous);
    fetches++;
    return at_end ? NULL : &row;
}

static void discard(MARIADB_RPL_EVENT *event)
{
    assert(event == &row);
    memset(event, 0, sizeof(*event));
    freed++;
}

#define mysql_errno(c) client_error
#define mysql_query setup
#define mariadb_rpl_init_ex new_stream
#define mariadb_rpl_open start
#define mariadb_rpl_fetch fetch
#define mariadb_free_rpl_event discard
#define mariadb_rpl_errno(r) parse_error
#define API
#include "mysql_binlog.inc"

int main(void)
{
    void *handle = &row;
    const char *name = "batch.000004";
    assert(xl_mysql_replica_start(NULL, name, 4, 29, 2, &handle) < 0 && !handle);
    assert(xl_mysql_replica_start(&client, name, 4, 29, 4, &handle) < 0 && !handle);
    assert(xl_mysql_replica_start(&client, name, 4, 29, 2, NULL) < 0);
    init_failed = 1;
    assert(xl_mysql_replica_start(&client, name, 4, 29, 2, &handle) == -2 && !handle);
    init_failed = 0;
    client_error = 1;
    assert(xl_mysql_replica_start(&client, name, 4, 29, 2, &handle) == -3 && handle);
    xl_mysql_replica_close(handle);
    client_error = 0;
    query_failed = 1;
    assert(xl_mysql_replica_start(&client, name, 4, 29, 2, &handle) == -4 && handle);
    xl_mysql_replica_close(handle);
    assert(!requests);
    query_failed = 0;
    open_failed = 1;
    assert(xl_mysql_replica_start(&client, name, 4, 29, 2, &handle) == -5 && handle);
    xl_mysql_replica_close(handle);
    open_failed = 0;
    assert(!xl_mysql_replica_start(&client, name, 4, 29, 2, &handle) && handle);
    unsigned kind, when, server, length, position, flags;
    uint64_t xid;
#define READ() xl_mysql_replica_next(handle, &kind, &when, &server, &length, &position, &flags, &xid)
    row.event_type = XID_EVENT;
    row.timestamp = UINT32_MAX;
    row.server_id = UINT32_MAX;
    row.event_length = 31;
    row.next_event_pos = UINT32_MAX;
    row.flags = UINT16_MAX;
    row.event.xid.transaction_nr = UINT64_MAX;
    assert(READ() == 1 && freed == 1 && kind == XID_EVENT && xid == UINT64_MAX);
    assert(when == UINT32_MAX && server == UINT32_MAX && length == 31);
    assert(position == UINT32_MAX && flags == UINT16_MAX);
    row.event_type = QUERY_EVENT;
    assert(READ() == 1 && freed == 2 && kind == QUERY_EVENT && !xid);
    at_end = 1;
    assert(READ() == 0 && !kind && !length);
    client_error = 2;
    assert(READ() < 0);
    client_error = 0;
    parse_error = 3;
    assert(READ() < 0 && fetches == 5 && freed == 2 && requests == 2);
    xl_mysql_replica_close(handle);
    puts("MySQL replication open, errors and event ownership ok");
    return 0;
}
