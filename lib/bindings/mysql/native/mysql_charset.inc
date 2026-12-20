#include <errno.h>

/* Preserve a partial output even on an iconv error. Connector/C updates
 * both lengths to the number of bytes remaining, not the bytes used. */
API int xl_mysql_convert(const char *data, size_t length, const char *source, const char *target,
                         size_t capacity, void **output, size_t *written, size_t *consumed, int *code)
{
    *output = NULL;
    *written = *consumed = 0;
    *code = 0;
    if ((!data && length) || !source || !*source || !target || !*target) return -2;
    if (ensure_library()) return -1;
    MARIADB_CHARSET_INFO *from = mariadb_get_charset_by_name(source);
    MARIADB_CHARSET_INFO *to = mariadb_get_charset_by_name(target);
    if (!from || !to) return -2;
    char *buffer = malloc(capacity ? capacity : 1);
    if (!buffer) return -1;
    size_t src_left = length, dst_left = capacity;
    size_t result = mariadb_convert_string(data ? data : "", &src_left, from, buffer, &dst_left, to, code);
    if (src_left > length || dst_left > capacity ||
        (result != SIZE_MAX && result != capacity - dst_left)) {
        free(buffer);
        return -1;
    }
    *output = buffer;
    *written = capacity - dst_left;
    *consumed = length - src_left;
    if (result != SIZE_MAX) return 0;
    if (*code == ENOTSUP) return 2;
    if (*code == E2BIG) return 3;
    return 1;
}

/* Null selects the legacy library default. Only a live connection knows
 * the session charset and SERVER_STATUS_NO_BACKSLASH_ESCAPES. */
API int xl_mysql_escape(void *client, const char *data, size_t length, void **output, size_t *written)
{
    *output = NULL;
    *written = 0;
    if ((!data && length) || length > (SIZE_MAX - 1) / 2 || length > ULONG_MAX / 2) return -2;
    if (ensure_library()) return -1;
    char *buffer = malloc(2 * length + 1);
    if (!buffer) return -1;
    const char *input = data ? data : "";
    unsigned long size = client ? mysql_real_escape_string(client, buffer, input, (unsigned long)length)
                                : mysql_escape_string(buffer, input, (unsigned long)length);
    if (size > 2 * length) {
        free(buffer);
        return -1;
    }
    *output = buffer;
    *written = size;
    return 0;
}

/* Views borrow stable driver strings until the xlang call copies them.
 * For a live session preserve the exact values of MY_CHARSET_INFO. */
API void xl_mysql_character_set_info(void *client, const char *lookup, unsigned number, int *status,
                                     unsigned *id, unsigned *state, unsigned *min_bytes, unsigned *max_bytes,
                                     unsigned *code_page, const char **name, const char **collation,
                                     const char **directory, const char **encoding, const char **comment)
{
    const MARIADB_CHARSET_INFO *entry;
    *id = *state = *min_bytes = *max_bytes = *code_page = 0;
    *name = *collation = *directory = *encoding = *comment = NULL;
    *status = -1;
    if (ensure_library()) return;
    if (client) {
        MY_CHARSET_INFO info = {0};
        mysql_get_character_set_info(client, &info);
        *id = info.number;
        *state = info.state;
        *min_bytes = info.mbminlen;
        *max_bytes = info.mbmaxlen;
        *name = info.csname;
        *collation = info.name;
        *directory = info.dir;
        *comment = info.comment;
        entry = mariadb_get_charset_by_nr(info.number);
    } else {
        entry = lookup && *lookup ? mariadb_get_charset_by_name(lookup) : mariadb_get_charset_by_nr(number);
        if (!entry) {
            *status = 0;
            return;
        }
        *id = entry->nr;
        *state = entry->state;
        *min_bytes = entry->char_minlen;
        *max_bytes = entry->char_maxlen;
        *name = entry->csname;
        *collation = entry->name;
        *directory = entry->dir;
    }
    if (entry) {
        *code_page = entry->codepage;
        *encoding = entry->encoding;
    }
    *status = 1;
}

API void *xl_mysql_hex_string(const char *data, size_t length)
{
    if ((!data && length) || length > (SIZE_MAX - 1) / 2 || length > ULONG_MAX / 2) return NULL;
    char *out = malloc(2 * length + 1);
    if (!out) return NULL;
    if (mysql_hex_string(out, data ? data : "", (unsigned long)length) != 2 * length) {
        free(out);
        return NULL;
    }
    return out;
}

API const char *xl_mysql_last_info(void *client)
{
    return mysql_info(client);
}

API const char *xl_mysql_tls_cipher(void *client)
{
    return mysql_get_ssl_cipher(client);
}

API int xl_mysql_is_mariadb(void *client)
{
    return mariadb_connection(client) != 0;
}
