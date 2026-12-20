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
