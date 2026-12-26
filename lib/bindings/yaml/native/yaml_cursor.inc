/* The scanner owns the current token. A single live iterator pins the reader,
 * including its callback owner and source, until the cursor is closed. */
XL_YAML_API int xl_yaml_reader_pinned(void *handle)
{
    XlYamlReader *reader = handle;
    return reader && reader->cursor;
}

static int reader_replace(XlYamlReader *reader, char *source, size_t size, XlYamlInput input,
                          void *context, XlYamlOwner next)
{
    reader->busy = true;
    /* 0.9.6 leaves scanner state from an interrupted flow collection on reset.
     * Reuse the parser only at a clean end boundary. Prepare its replacement
     * before dropping the current input so allocation failure is non-destructive. */
    // A .json suffix only applies to the current file. In 0.9.6 even a
    // completed JSON stream can reject valid scalars after fy_parser_reset.
    bool complete = !fy_parser_is_in_json_mode(reader->parser) &&
        fy_parser_get_cfg(reader->parser)->flags == (reader->requested_flags | FYPCF_QUIET) &&
        !reader->input_error && !fy_parser_get_stream_error(reader->parser) &&
        ((reader->event && fy_event_get_type(reader->event) == FYET_STREAM_END) ||
         (reader->token && fy_token_get_type(reader->token) == FYTT_STREAM_END));
    XlYamlReader *fresh = complete ? NULL : new_reader(reader->requested_flags);
    if (fresh && reader->shared_log && fy_parser_set_diag(fresh->parser, yaml_log_sink(reader->shared_log))) {
        xl_yaml_reader_close(fresh);
        fresh = NULL;
    }
    if (!complete && !fresh) {
        if (next.Drop) next.Drop(next.reference.Data);
        free(source);
        reader->busy = false;
        return -1;
    }
    discard_composition(reader);
    discard_checkpoint(reader);
    fy_document_builder_destroy(reader->builder);
    reader->builder = NULL;
    reader->builder_failed = false;
    if (reader->event) fy_parser_event_free(reader->parser, reader->event);
    if (reader->token) fy_scan_token_free(reader->parser, reader->token);
    reader->event = NULL;
    reader->token = NULL;
    int status = 0;
    if (fresh) {
        fy_parser_destroy(reader->parser);
        fy_diag_destroy(reader->diag);
        reader->parser = fresh->parser;
        reader->diag = fresh->diag;
        free(fresh);
    } else {
        fy_diag_reset_error(reader->diag);
        status = fy_parser_reset(reader->parser);
    }
    if (status) {
        if (next.Drop) next.Drop(next.reference.Data);
        free(source);
        reader->input_error = "Unable to reset the YAML parser";
        reader->busy = false;
        return -2;
    }
    if (reader->file) {
        fclose(reader->file);
        reader->file = NULL;
    }
    XlYamlOwner previous = reader->owner;
    xl_yaml_close(reader->source_bank);
    reader->source_bank = NULL;
    free(reader->source);
    reader->source = source;
    reader->input = input;
    reader->context = context;
    reader->owner = next;
    reader->input_error = NULL;
    if (previous.Drop) previous.Drop(previous.reference.Data);
    status = input ? fy_parser_set_input_callback(reader->parser, reader, read_input)
                   : fy_parser_set_string(reader->parser, source, size);
    if (status) reader->input_error = "Unable to set the new YAML input";
    reader->busy = false;
    return status ? -2 : 0;
}

XL_YAML_API int xl_yaml_reader_reset(void *handle, const char *source, size_t size)
{
    XlYamlReader *reader = handle;
    if (!reader || reader->cursor || reader->busy || !source || size == SIZE_MAX ||
        memchr(source, '\0', size)) return -1;
    char *copy = malloc(size + 1);
    if (!copy) return -1;
    memcpy(copy, source, size);
    copy[size] = '\0';
    return reader_replace(reader, copy, size, NULL, NULL, (XlYamlOwner){0});
}

XL_YAML_API int xl_yaml_reader_reset_input(void *handle, XlYamlInput input, void *context,
                                            const XlYamlOwner *owner)
{
    XlYamlReader *reader = handle;
    XlYamlOwner next = {0};
    if (!reader || reader->cursor || reader->busy || !input || !hold_callback(&next, owner)) return -1;
    return reader_replace(reader, NULL, 0, input, context, next);
}

XL_YAML_API void xl_yaml_reader_diagnostic(void *handle, void *previous, void **cursor, void **diagnostic)
{
    XlYamlReader *reader = handle;
    *cursor = previous;
    *diagnostic = fy_diag_errors_iterate(reader->diag, cursor);
}

XL_YAML_API int xl_yaml_diag_field(const struct fy_diag_error *error, int field)
{
    switch (field) {
    case 0: return error->type;
    case 1: return error->module;
    case 2: return error->line;
    default: return error->column;
    }
}

XL_YAML_API const char *xl_yaml_diag_text(const struct fy_diag_error *error, int filename)
{
    return filename ? error->file : error->msg;
}

XL_YAML_API struct fy_token *xl_yaml_diag_token(const struct fy_diag_error *error)
{
    return error->fyt;
}

XL_YAML_API void *xl_yaml_cursor_open(XlYamlReader *reader)
{
    if (!reader || reader->busy || reader->cursor || !reader->token) return NULL;
    reader->cursor = fy_token_iter_create(reader->token);
    reader->pushed = false;
    return reader->cursor ? reader : NULL;
}

XL_YAML_API void xl_yaml_cursor_close(XlYamlReader *reader)
{
    if (!reader || !reader->cursor) return;
    fy_token_iter_destroy(reader->cursor);
    reader->cursor = NULL;
    if (reader->retired) xl_yaml_reader_close(reader);
}

XL_YAML_API void xl_yaml_cursor_rewind(XlYamlReader *reader)
{
    fy_token_iter_finish(reader->cursor);
    fy_token_iter_start(reader->token, reader->cursor);
    reader->pushed = false;
}

static const struct fy_iter_chunk *cursor_chunk(struct fy_token_iter *cursor, int *error)
{
    /* In the atom path a new chunk_next(NULL) discards any unread chunks.
     * Only refill once the currently materialized run has been consumed. */
    const struct fy_iter_chunk *chunk = fy_token_iter_peek_chunk(cursor);
    if (!chunk) chunk = fy_token_iter_chunk_next(cursor, NULL, error);
    return chunk && chunk->len ? chunk : NULL;
}

XL_YAML_API int xl_yaml_cursor_block(void *opaque, int operation, size_t count, void **data, size_t *length)
{
    XlYamlReader *reader = opaque;
    *data = NULL;
    *length = 0;
    if (reader->pushed) return -2;
    struct fy_token_iter *cursor = reader->cursor;
    if (operation == 2) {
        if (!count) return 0;
        if (count > INT_MAX) return -1;
        void *copy = malloc(count);
        if (!copy) return -1;
        /* In 0.9.6 a single atom read spanning several chunks writes every
         * run at offset zero. Pass at most one run and advance our own buffer. */
        int error = 0;
        size_t used = 0;
        const struct fy_iter_chunk *chunk;
        while (used < count && (chunk = cursor_chunk(cursor, &error))) {
            size_t step = count - used < chunk->len ? count - used : chunk->len;
            if (fy_token_iter_read(cursor, (char *)copy + used, step) != (ssize_t)step) {
                error = -1;
                break;
            }
            used += step;
        }
        if (error || !used) {
            free(copy);
            return error ? -1 : 0;
        }
        *data = copy;
        *length = used;
        return 1;
    }
    int error = 0;
    const struct fy_iter_chunk *chunk;
    if (operation == 3) {
        while (count && (chunk = cursor_chunk(cursor, &error))) {
            size_t step = count < chunk->len ? count : chunk->len;
            fy_token_iter_advance(cursor, step);
            count -= step;
            *length += step;
        }
        return error ? -1 : 0;
    }
    chunk = cursor_chunk(cursor, &error);
    if (!chunk) return error ? -1 : 0;
    *data = malloc(chunk->len);
    if (!*data) return -1;
    memcpy(*data, chunk->str, chunk->len);
    *length = chunk->len;
    if (operation == 1) fy_token_iter_advance(cursor, *length);
    return 1;
}

XL_YAML_API int xl_yaml_cursor_unit(XlYamlReader *reader, int operation, int value)
{
    struct fy_token_iter *cursor = reader->cursor;
    int result;
    switch (operation) {
    case 0:
        result = fy_token_iter_getc(cursor);
        /* libfyaml's direct path uses plain char. Preserve all UTF-8 octets. */
        if (result < -1) result = (unsigned char)result;
        if (result >= 0) reader->pushed = false;
        return result;
    case 1:
        if (!reader->pushed) {
            int error = 0;
            const struct fy_iter_chunk *chunk = cursor_chunk(cursor, &error);
            if (!chunk) return error ? -2 : -1;
            unsigned char first = (unsigned char)chunk->str[0];
            /* The upstream single-byte pushback slot accepts ASCII only. */
            if (first >= 0x80) return first;
        }
        result = fy_token_iter_peekc(cursor);
        break;
    case 2:
        if (value < 0 || value > 0x7f) return -1;
        result = fy_token_iter_ungetc(cursor, value);
        break;
    case 3:
        result = fy_token_iter_utf8_get(cursor);
        if (result >= 0) reader->pushed = false;
        return result;
    case 4:
        result = fy_token_iter_utf8_peek(cursor);
        break;
    default:
        if (value < 0) return -1;
        result = fy_token_iter_utf8_unget(cursor, value);
        break;
    }
    if (result >= 0) reader->pushed = true;
    return result;
}
