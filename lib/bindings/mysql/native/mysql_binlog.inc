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

/* Only the connected-client path is used here. The caller transfers an
 * idle session and must close it after the replication handle, even on error.
 * A returned handle always belongs to the caller, including failed opens. */
API int xl_mysql_replica_start(void *client, const char *name, unsigned position,
                               unsigned replica, unsigned flags, void **out)
{
    const unsigned allowed = MARIADB_RPL_BINLOG_DUMP_NON_BLOCK | MARIADB_RPL_BINLOG_SEND_ANNOTATE_ROWS;
    if (!out) return -1;
    *out = NULL;
    if (!client || !name || !*name || strlen(name) > 512 || position < RPL_BINLOG_MAGIC_SIZE ||
        !replica || (flags & ~allowed)) return -1;
    MARIADB_RPL *rpl = mariadb_rpl_init_ex(client, MARIADB_RPL_VERSION);
    if (!rpl) return -2;
    *out = rpl;
    if (mysql_errno(client) ||
        xl_mysql_replica_set(rpl, name, position, replica, flags | MARIADB_RPL_BINLOG_DUMP_NON_BLOCK, 0) ||
        mariadb_rpl_optionsv(rpl, MARIADB_RPL_VERIFY_CHECKSUM, (uint32_t)1)) return -3;
    /* Negotiate checksums as in the pinned Connector/C replication tests.
     * Disable an earlier session's opt-in to semi-sync acknowledgements. */
    if (mysql_query(client, "SET @master_binlog_checksum=@@global.binlog_checksum, @rpl_semi_sync_slave=0"))
        return -4;
    return mariadb_rpl_open(rpl) ? -5 : 0;
}

#include "mysql_replication_rows.inc"

/* Take a fresh event for every read. Copy the common header before freeing
 * its arena, and inspect both error channels on a null result. */
API int xl_mysql_replica_read(void *stream, void *filter, unsigned *kind, unsigned *timestamp,
                              unsigned *server, unsigned *length, unsigned *position,
                              unsigned *flags, uint64_t *xid)
{
    MARIADB_RPL *rpl = stream;
    if (!rpl || !rpl->mysql || !kind || !timestamp || !server || !length ||
        !position || !flags || !xid) return -1;
    *kind = *timestamp = *server = *length = *position = *flags = 0;
    *xid = 0;
    xl_mysql_replica_clear(filter);
    MARIADB_RPL_EVENT *event = mariadb_rpl_fetch(rpl, NULL);
    if (!event) return mariadb_rpl_errno(rpl) || mysql_errno(rpl->mysql) ? -1 : 0;
    *kind = event->event_type;
    *timestamp = event->timestamp;
    *server = event->server_id;
    *length = event->event_length;
    *position = event->next_event_pos;
    *flags = event->flags;
    if (event->event_type == XID_EVENT) *xid = event->event.xid.transaction_nr;
    int accepted = filter ? mysql_binlog_accept(filter, rpl, event) : 0;
    if (accepted <= 0) mariadb_free_rpl_event(event);
    return accepted < 0 ? accepted : 1;
}

API int xl_mysql_replica_next(void *stream, unsigned *kind, unsigned *timestamp,
                              unsigned *server, unsigned *length, unsigned *position,
                              unsigned *flags, uint64_t *xid)
{
    return xl_mysql_replica_read(stream, NULL, kind, timestamp, server, length, position, flags, xid);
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

/* Reflected CRC-32, two nibbles per byte. The file's in-use flag can be
 * cleared on shutdown without rewriting the format description's CRC. */
static uint32_t binlog_crc32(const unsigned char *data, size_t size, int description)
{
    static const uint32_t table[16] = {
        0x00000000, 0x1db71064, 0x3b6e20c8, 0x26d930ac,
        0x76dc4190, 0x6b6b51f4, 0x4db26158, 0x5005713c,
        0xedb88320, 0xf00f9344, 0xd6d6a3e8, 0xcb61b38c,
        0x9b64c2b0, 0x86d3d2d4, 0xa00ae278, 0xbdbdf21c
    };
    uint32_t crc = UINT32_MAX;
    for (size_t i = 0; i < size; ++i) {
        unsigned byte = data[i];
        if (description && i == 17) byte &= ~LOG_EVENT_BINLOG_IN_USE_F;
        crc ^= byte;
        crc = (crc >> 4) ^ table[crc & 15];
        crc = (crc >> 4) ^ table[crc & 15];
    }
    return ~crc;
}

/* The first event sets the checksum policy. Always verify the format
 * description, even when it announces unchecksummed subsequent events. */
API int xl_mysql_binlog_verify(const char *data, size_t size, size_t offset,
                               int policy, unsigned *checksum)
{
    if (!data || !checksum || offset < 4 || offset > size || size - offset < 19 ||
        memcmp(data, "\xfe" "bin", 4) || policy < -1 || policy > 1) return -1;
    const unsigned char *p = (const unsigned char *)data + offset;
    unsigned kind = p[4];
    uint32_t length = binlog_le32(p + 9);
    if (!kind || length < 19 || length > size - offset) return -1;
    int description = kind == FORMAT_DESCRIPTION_EVENT;
    if (description) {
        /* Connector/C requires at least 98 payload bytes, a 19-byte
         * common header and a 57-byte fixed format section. */
        if (length < 19 + 98 || p[19] != 4 || p[20] != 0 || p[19 + 56] != 19) return -2;
        policy = p[length - 5];
        if (policy > 1) return -3;
    } else if (policy == -1) {
        return -2;
    }
    if (kind == START_ENCRYPTION_EVENT) return -4;
    uint32_t tail = (description || policy) ? 4 : 0;
    if (length < 19 + tail || (kind == XID_EVENT && length != 27 + tail) ||
        (kind == STOP_EVENT && length != 19 + tail)) return -1;
    uint32_t expected = tail ? binlog_le32(p + length - 4) : 0;
    if (tail && binlog_crc32(p, length - 4, description) != expected) return -5;
    *checksum = expected;
    return policy;
}
