/* A transfer exists only for the synchronous call below. The server can
 * request the agreed logical name once. No callback ever opens a path. */
typedef struct {
    const char *name;
    const char *data;
    size_t length;
    size_t position;
    int requested;
    int rejected;
    int ended;
} MysqlLocalInput;

static int local_input_init(void **info, const char *name, void *opaque)
{
    MysqlLocalInput *input = opaque;
    *info = input;
    if (!input) return 1;
    if (input->requested || input->rejected || !name || strcmp(name, input->name)) {
        input->rejected = 1;
        return 1;
    }
    input->requested = 1;
    return 0;
}

static int local_input_read(void *info, char *buffer, unsigned int capacity)
{
    MysqlLocalInput *input = info;
    if (!input || !input->requested || input->rejected || input->ended) return -1;
    size_t n = input->length - input->position;
    if (!n) return 0;
    if (!buffer || !capacity) {
        input->rejected = 1;
        return -1;
    }
    if (n > capacity) n = capacity;
    if (n > INT_MAX) n = INT_MAX;
    memcpy(buffer, input->data + input->position, n);
    input->position += n;
    return (int)n;
}

static int local_input_error(void *info, char *buffer, unsigned int capacity)
{
    (void)info;
    static const char message[] = "Unexpected MySQL local input request";
    if (buffer && capacity) {
        size_t n = capacity < sizeof(message) ? capacity - 1 : sizeof(message) - 1;
        memcpy(buffer, message, n);
        buffer[n] = 0;
    }
    return 2000; /* Connector/C CR_UNKNOWN_ERROR */
}

static void local_input_end(void *info)
{
    MysqlLocalInput *input = info;
    if (input) input->ended = 1;
}

API int xl_mysql_local_input_enabled(void *handle)
{
    unsigned int enabled = 0;
    MYSQL *client = ((MysqlConnection *)handle)->client;
    if (mysql_get_option(client, MYSQL_OPT_LOCAL_INFILE, &enabled)) return -1;
    return enabled != 0;
}

API void *xl_mysql_load_local(void *handle, const char *sql, size_t length, const char *name,
                              const char *data, size_t bytes)
{
    MYSQL *client = ((MysqlConnection *)handle)->client;
    if (!name || !*name || (bytes && !data)) return NULL;
    MysqlLocalInput input = {.name = name, .data = data, .length = bytes};
    const struct st_mysql_options saved = client->options;
    mysql_set_local_infile_handler(client, local_input_init, local_input_read,
                                   local_input_end, local_input_error, &input);
    MysqlQuery *query = xl_mysql_query(handle, sql, length);
    /* Restore all five fields, including userdata, even on allocation error.
     * The default-handler helper alone leaves userdata pointing into this frame. */
    mysql_set_local_infile_handler(client, saved.local_infile_init, saved.local_infile_read,
                                   saved.local_infile_end, saved.local_infile_error,
                                   saved.local_infile_userdata);
    if (query && !query->error_code &&
        (!input.requested || input.rejected || !input.ended || input.position != bytes))
        copy_error(query, 1, "HY000", "MySQL did not consume the requested local input");
    return query;
}
