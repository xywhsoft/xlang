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
    XlMysqlLocalRead reader;
    void *user;
    int eof;
    int callback_failed;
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

// The destination belongs to Connector/C for exactly one read. Copy the
// bytes while the language callback still owns its return value.
typedef struct {
    char *data;
    int capacity;
    int used;
} MysqlLocalBlock;

API int xl_mysql_local_chunk(void *handle, const char *data, size_t bytes)
{
    MysqlLocalBlock *block = handle;
    if (!block || block->used || !data || !bytes || bytes > (size_t)block->capacity) return -1;
    memcpy(block->data, data, bytes);
    block->used = (int)bytes;
    return block->used;
}

static int local_input_read(void *info, char *buffer, unsigned int capacity)
{
    MysqlLocalInput *input = info;
    if (!input || !input->requested || input->rejected || input->ended) return -1;
    if (input->reader) {
        if (input->eof) return 0;
        if (!buffer || !capacity) {
            input->rejected = 1;
            return -1;
        }
        MysqlLocalBlock block = {buffer, capacity > INT_MAX ? INT_MAX : (int)capacity, 0};
        int count = input->reader(input->user, &block, block.capacity);
        if (count < 0 || count != block.used) {
            input->callback_failed = 1;
            input->rejected = 1;
            return -1;
        }
        input->eof = count == 0;
        return count;
    }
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

// The session wrappers pass an idle MYSQL*. Keep all four callbacks set:
// Connector/C reinstalls its file reader if even one is missing. A NULL
// input makes local_input_init reject every name before any read.
API int xl_mysql_local_file_policy(void *handle, int operation)
{
    MYSQL *client = handle;
    if (!client) return -1;
    switch (operation) {
    case 0:
        break;
    case 1:
        mysql_set_local_infile_handler(client, local_input_init, local_input_read,
                                       local_input_end, local_input_error, NULL);
        break;
    case 2:
        // Match mysql_handle_local_infile's lazy initialization. The SDK
        // helper changes the callbacks but leaves any old userdata intact.
        client->options.local_infile_userdata = client;
        mysql_set_local_infile_default(client);
        break;
    default:
        return -1;
    }
    const struct st_mysql_options *opt = &client->options;
    return opt->local_infile_init == local_input_init &&
           opt->local_infile_read == local_input_read &&
           opt->local_infile_end == local_input_end &&
           opt->local_infile_error == local_input_error &&
           opt->local_infile_userdata == NULL;
}

API int xl_mysql_local_input_enabled(void *handle)
{
    unsigned int enabled = 0;
    MYSQL *client = ((MysqlConnection *)handle)->client;
    if (mysql_get_option(client, MYSQL_OPT_LOCAL_INFILE, &enabled)) return -1;
    return enabled != 0;
}

API void xl_mysql_dispose(void *handle);

static void *run_local_input(void *handle, const char *sql, size_t length, MysqlLocalInput *input)
{
    MysqlConnection *session = handle;
    if (!session || session->active || !input->name || !*input->name) return NULL;
    MYSQL *client = session->client;
    const struct st_mysql_options saved = client->options;
    mysql_set_local_infile_handler(client, local_input_init, local_input_read,
                                   local_input_end, local_input_error, input);
    // Reserve the wire during a user callback. A statement dropped there
    // queues COM_STMT_CLOSE until the connector has consumed the reply.
    MysqlQuery guard = {.session = session};
    if (input->reader) session->active = &guard;
    MysqlQuery *query = xl_mysql_query(session, sql, length);
    /* Restore all five fields, including userdata, even on allocation error.
     * The default-handler helper alone leaves userdata pointing into this frame. */
    mysql_set_local_infile_handler(client, saved.local_infile_init, saved.local_infile_read,
                                   saved.local_infile_end, saved.local_infile_error,
                                   saved.local_infile_userdata);
    if (input->reader) release_cursor(&guard);
    if (input->callback_failed) {
        // The synchronous trampoline propagates the original exception.
        // No result pointer can be transferred to the VM on that path.
        xl_mysql_dispose(query);
        return NULL;
    }
    if (query && !query->error_code &&
        (!input->requested || input->rejected || !input->ended ||
         (input->reader ? !input->eof : input->position != input->length)))
        copy_error(query, 1, "HY000", "MySQL did not consume the requested local input");
    return query;
}

API void *xl_mysql_load_local(void *handle, const char *sql, size_t length, const char *name,
                              const char *data, size_t bytes)
{
    if (bytes && !data) return NULL;
    MysqlLocalInput input = {.name = name, .data = data, .length = bytes};
    return run_local_input(handle, sql, length, &input);
}

API void *xl_mysql_load_local_stream(void *handle, const char *sql, size_t length, const char *name,
                                     XlMysqlLocalRead reader, void *user)
{
    if (!reader) return NULL;
    MysqlLocalInput input = {.name = name, .reader = reader, .user = user};
    return run_local_input(handle, sql, length, &input);
}
