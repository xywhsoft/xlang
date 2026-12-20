/* Connector/C owns each key/value string. The arrays borrow those strings
 * only while the caller copies them or installs them on a fresh client. */
typedef struct {
    unsigned count;
    char **keys;
    char **values;
} MysqlAttributeList;

API void xl_mysql_attributes_free(void *list)
{
    MysqlAttributeList *attrs = list;
    if (attrs) {
        free(attrs->keys);
        free(attrs);
    }
}

API void *xl_mysql_attributes_snapshot(void *client)
{
    unsigned count = 0;
    if (!client || mysql_get_optionv(client, MYSQL_OPT_CONNECT_ATTRS, NULL, (char **)NULL, &count))
        return NULL;
    MysqlAttributeList *attrs = calloc(1, sizeof(*attrs));
    if (!attrs) return NULL;
    if (count) {
        attrs->keys = calloc(count, 2 * sizeof(char *));
        if (!attrs->keys) {
            free(attrs);
            return NULL;
        }
        attrs->values = attrs->keys + count;
        /* 3.4.11 reads a char ** vararg and dereferences its address as
         * char ***. Both destinations must point at preallocated arrays. */
        if (mysql_get_optionv(client, MYSQL_OPT_CONNECT_ATTRS, &attrs->keys,
                              (char **)&attrs->values, &attrs->count) || attrs->count != count) {
            xl_mysql_attributes_free(attrs);
            return NULL;
        }
    }
    return attrs;
}

API unsigned xl_mysql_attributes_count(void *list)
{
    return ((MysqlAttributeList *)list)->count;
}

API const char *xl_mysql_attribute_text(void *list, unsigned index, int value)
{
    MysqlAttributeList *attrs = list;
    if (!attrs || index >= attrs->count) return NULL;
    return value ? attrs->values[index] : attrs->keys[index];
}

API void *xl_mysql_attributes_new(void)
{
    return ensure_library() ? NULL : mysql_init(NULL);
}

API void xl_mysql_attributes_close(void *client)
{
    if (client) mysql_close(client);
}

API int xl_mysql_attribute_add(void *client, const char *key, const char *value)
{
    if (!client || !key || !*key || !value || !*value) return -1;
    MysqlAttributeList *attrs = xl_mysql_attributes_snapshot(client);
    if (!attrs) return 0;
    int duplicate = 0;
    for (unsigned i = 0; i < attrs->count; ++i) {
        if (!strcmp(attrs->keys[i], key)) {
            duplicate = 1;
            break;
        }
    }
    xl_mysql_attributes_free(attrs);
    if (duplicate) return -1;
    return mysql_options4(client, MYSQL_OPT_CONNECT_ATTR_ADD, key, value) ? 0 : 1;
}

API int xl_mysql_attribute_remove(void *client, const char *key)
{
    return client && key && *key && !mysql_optionsv(client, MYSQL_OPT_CONNECT_ATTR_DELETE, (void *)key);
}

API int xl_mysql_attributes_reset(void *client)
{
    return client && !mysql_optionsv(client, MYSQL_OPT_CONNECT_ATTR_RESET, (void *)NULL);
}

static int install_attributes(MYSQL *client, void *attributes)
{
    if (!attributes) return 0;
    MysqlAttributeList *attrs = xl_mysql_attributes_snapshot(attributes);
    if (!attrs) return 1;
    int failed = 0;
    for (unsigned i = 0; i < attrs->count; ++i) {
        if (mysql_options4(client, MYSQL_OPT_CONNECT_ATTR_ADD, attrs->keys[i], attrs->values[i])) {
            failed = 1;
            break;
        }
    }
    xl_mysql_attributes_free(attrs);
    return failed;
}
