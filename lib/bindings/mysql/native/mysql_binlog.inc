#include <mariadb_rpl.h>

/* Checkpoint options are local. No connection, plugin, file or replica thread
 * is started here. Use a fresh SDK allocation for each round trip. */
API void *xl_mysql_replica_new(void)
{
    return mariadb_rpl_init_ex(NULL, MARIADB_RPL_VERSION);
}

API void xl_mysql_replica_close(void *handle)
{
    if (handle) mariadb_rpl_close(handle);
}

API int xl_mysql_replica_set(void *handle, const char *name, unsigned position,
                             unsigned replica, unsigned flags, int semi)
{
    MARIADB_RPL *rpl = handle;
    if (!rpl || !name || !*name || strlen(name) > UINT32_MAX ||
        position < RPL_BINLOG_MAGIC_SIZE || !replica || flags > UINT16_MAX || (semi != 0 && semi != 1)) return -1;
    /* Length zero selects the SDK's NUL-terminated copy. An explicit
     * nonzero length stores exactly that many bytes without a terminator. */
    if (mariadb_rpl_optionsv(rpl, MARIADB_RPL_FILENAME, (char *)name, (size_t)0) ||
        mariadb_rpl_optionsv(rpl, MARIADB_RPL_START, (unsigned long)position) ||
        mariadb_rpl_optionsv(rpl, MARIADB_RPL_SERVER_ID, replica) ||
        mariadb_rpl_optionsv(rpl, MARIADB_RPL_FLAGS, flags) ||
        mariadb_rpl_optionsv(rpl, MARIADB_RPL_SEMI_SYNC, (uint32_t)semi)) return -1;
    return 0;
}

API int xl_mysql_replica_get(void *handle, unsigned long *position, unsigned *replica,
                             unsigned *flags, unsigned *semi)
{
    MARIADB_RPL *rpl = handle;
    if (!rpl || !position || !replica || !flags || !semi) return -1;
    if (mariadb_rpl_get_optionsv(rpl, MARIADB_RPL_START, position) ||
        mariadb_rpl_get_optionsv(rpl, MARIADB_RPL_SERVER_ID, replica) ||
        mariadb_rpl_get_optionsv(rpl, MARIADB_RPL_FLAGS, flags) ||
        mariadb_rpl_get_optionsv(rpl, MARIADB_RPL_SEMI_SYNC, semi)) return -1;
    return 0;
}

API const char *xl_mysql_replica_name(void *handle)
{
    char *name = NULL;
    size_t length = 0;
    if (!handle || mariadb_rpl_get_optionsv(handle, MARIADB_RPL_FILENAME, &name, &length) ||
        !name || strlen(name) != length) return "";
    return name;
}

API unsigned xl_mysql_replica_errno(void *handle)
{
    return handle ? mariadb_rpl_errno(handle) : 0;
}

API const char *xl_mysql_replica_error(void *handle)
{
    const char *text = handle ? mariadb_rpl_error(handle) : NULL;
    return text ? text : "";
}

static uint32_t binlog_le32(const unsigned char *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

/* Framing only, on a caller-supplied plain v4 file image. The SDK's
 * network status byte is not present in a file. Never consume the next
 * header as part of this event, even when its payload is empty. */
API int xl_mysql_binlog_header(const char *data, size_t size, size_t offset,
                               unsigned *timestamp, unsigned *server, unsigned *length,
                               unsigned *next, unsigned *flags, uint64_t *transaction)
{
    if (!data || size < 4 || memcmp(data, "\xfe" "bin", 4) || offset < 4 || offset > size ||
        !timestamp || !server || !length || !next || !flags || !transaction) return -1;
    if (offset == size) return 0;
    if (size - offset < 19) return -2;
    const unsigned char *p = (const unsigned char *)data + offset;
    unsigned kind = p[4];
    uint32_t bytes = binlog_le32(p + 9);
    if (!kind || bytes < 19 || bytes > size - offset) return -2;
    uint64_t xid = 0;
    if (kind == XID_EVENT) {
        if (bytes != 27 && bytes != 31) return -3;
        xid = (uint64_t)binlog_le32(p + 19) | ((uint64_t)binlog_le32(p + 23) << 32);
    }
    *timestamp = binlog_le32(p);
    *server = binlog_le32(p + 5);
    *length = bytes;
    *next = binlog_le32(p + 13);
    *flags = (unsigned)p[17] | ((unsigned)p[18] << 8);
    *transaction = xid;
    return (int)kind;
}
