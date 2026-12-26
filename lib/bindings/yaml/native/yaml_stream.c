#include "yaml_binding.h"
#include "../include/yaml_stream_abi.h"
#include "../include/yaml_io_abi.h"
#include "../include/yaml_tree_abi.h"

#include <errno.h>
#include <float.h>
#include <locale.h>
#include <math.h>
#include <limits.h>
#include <libfyaml.h>
#include <stdio.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <fcntl.h>
#include <io.h>
#include <sys/stat.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef struct XlYamlReader {
    struct fy_parser *parser;
    unsigned requested_flags;
    struct fy_document_builder *builder;
    bool builder_failed;
    void *shared_log;
    struct fy_diag *diag;
    FILE *file;
    char *source;
    void *source_bank;
    struct fy_event *event;
    struct fy_event *marked_event;
    struct fy_parser_checkpoint *checkpoint;
    struct fy_token *token;
    XlYamlInput input;
    void *context;
    XlYamlOwner owner;
    bool busy;
    const char *input_error;
    struct fy_token_iter *cursor;
    bool retired;
    bool pushed;
} XlYamlReader;

static bool hold_callback(XlYamlOwner *storage, const XlYamlOwner *owner)
{
    if (!owner || !owner->reference.Data || !owner->Hold || !owner->Drop ||
        !owner->Hold(owner->reference.Data)) return false;
    *storage = *owner;
    return true;
}

XL_YAML_API int xl_yaml_reader_busy(void *handle)
{
    return handle && ((XlYamlReader *)handle)->busy;
}

static const char *reader_error(XlYamlReader *reader, int *line, int *column)
{
    if (reader->file && ferror(reader->file)) return "Unable to read the YAML file";
    if (reader->input_error) return reader->input_error;
    void *cursor = NULL;
    struct fy_diag_error *error;
    while ((error = fy_diag_errors_iterate(reader->diag, &cursor))) {
        if (error->type < FYET_ERROR || !error->msg) continue;
        if (line) *line = error->line;
        if (column) *column = error->column;
        return error->msg;
    }
    return "libfyaml could not read the stream";
}

static void discard_checkpoint(XlYamlReader *reader)
{
    if (!reader->checkpoint) return;
    fy_parser_checkpoint_destroy(reader->checkpoint);
    if (reader->marked_event != reader->event)
        fy_parser_event_free(reader->parser, reader->marked_event);
    reader->checkpoint = NULL;
    reader->marked_event = NULL;
}

static void consume_event(XlYamlReader *reader)
{
    if (reader->event && reader->event != reader->marked_event)
        fy_parser_event_free(reader->parser, reader->event);
    reader->event = NULL;
}

XL_YAML_API void xl_yaml_reader_close(XlYamlReader *reader)
{
    if (!reader) return;
    if (reader->cursor) {
        reader->retired = true;
        return;
    }
    discard_checkpoint(reader);
    fy_document_builder_destroy(reader->builder);
    if (reader->event) fy_parser_event_free(reader->parser, reader->event);
    if (reader->token) fy_scan_token_free(reader->parser, reader->token);
    if (reader->parser) fy_parser_destroy(reader->parser);
    if (reader->file) fclose(reader->file);
    if (reader->diag) fy_diag_destroy(reader->diag);
    xl_yaml_log_close(reader->shared_log);
    if (reader->owner.Drop) reader->owner.Drop(reader->owner.reference.Data);
    xl_yaml_close(reader->source_bank);
    free(reader->source);
    free(reader);
}

XL_YAML_API void *xl_yaml_reader_log(XlYamlReader *reader)
{
    if (!reader || reader->busy || reader->retired) return NULL;
    struct fy_diag *diag = fy_parser_get_diag(reader->parser);
    void *owner = yaml_log_owner(diag);
    if (diag) fy_diag_unref(diag);
    return owner;
}

XL_YAML_API int xl_yaml_reader_set_log(XlYamlReader *reader, void *log)
{
    if (!reader || reader->busy || reader->cursor || reader->retired) return -1;
    if (reader->shared_log == log) return 0;
    if (log && !xl_yaml_log_retain(log)) return -1;
    if (fy_parser_set_diag(reader->parser, log ? yaml_log_sink(log) : reader->diag)) {
        xl_yaml_log_close(log);
        return -1;
    }
    xl_yaml_log_close(reader->shared_log);
    reader->shared_log = log;
    return 0;
}

static XlYamlReader *new_reader(unsigned flags)
{
    XlYamlReader *reader = calloc(1, sizeof(*reader));
    if (!reader) return NULL;
    reader->requested_flags = flags;
    reader->diag = fy_diag_create(NULL);
    if (!reader->diag) goto fail;
    fy_diag_set_collect_errors(reader->diag, true);
    struct fy_parse_cfg config = {.flags = flags | FYPCF_QUIET, .diag = reader->diag};
    reader->parser = fy_parser_create(&config);
    if (!reader->parser) goto fail;
    return reader;
fail:
    xl_yaml_reader_close(reader);
    return NULL;
}

enum yaml_file_mode { YAML_READ, YAML_CREATE, YAML_REPLACE };

static FILE *open_yaml_file(const char *path, enum yaml_file_mode mode)
{
#ifdef _WIN32
    int length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, NULL, 0);
    if (length <= 0) return NULL;
    wchar_t *wide = malloc((size_t)length * sizeof(*wide));
    if (!wide) return NULL;
    FILE *file = NULL;
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, wide, length)) {
        if (mode == YAML_CREATE) {
            // Request exclusive creation in the open itself, without a separate existence check.
            int fd = _wopen(wide, _O_CREAT | _O_EXCL | _O_WRONLY | _O_BINARY | _O_NOINHERIT,
                            _S_IREAD | _S_IWRITE);
            if (fd >= 0) {
                file = _wfdopen(fd, L"wb");
                if (!file) _close(fd);
            }
        } else {
            file = _wfopen(wide, mode == YAML_READ ? L"rb" : L"wb");
        }
    }
    free(wide);
    return file;
#else
    return fopen(path, mode == YAML_READ ? "rb" : mode == YAML_CREATE ? "wbx" : "wb");
#endif
}

// Borrow the caller's position, never ownership. A private binary stream
// also avoids libfyaml 0.9.6 mapping a regular file from byte zero or
// closing a descriptor that is still in use by the caller.
static FILE *descriptor_stream(int fd, bool writing)
{
    if (fd < 0) return NULL;
#ifdef _WIN32
    int copy = _dup(fd);
    if (copy < 0) return NULL;
    FILE *file = _setmode(copy, _O_BINARY) < 0 ? NULL : _fdopen(copy, writing ? "wb" : "rb");
    if (!file) _close(copy);
#else
    int flags = fcntl(fd, F_GETFL);
    // The SDK retries EAGAIN indefinitely on a nonblocking descriptor.
    if (flags < 0 || (flags & O_NONBLOCK)) return NULL;
    int copy = fcntl(fd, F_DUPFD_CLOEXEC, 0);
    if (copy < 0) return NULL;
    FILE *file = fdopen(copy, writing ? "wb" : "rb");
    if (!file) close(copy);
#endif
    return file;
}

static int close_output(FILE *file, int rc)
{
    // The SDK borrows the stream. A buffered write may only fail at flush or close.
    if (fflush(file) || ferror(file)) rc = -1;
    if (fclose(file)) rc = -1;
    return rc ? -3 : 0;
}

static int emit_and_close(struct fy_document *doc, unsigned flags, FILE *file)
{
    if (!file) return -2;
    return close_output(file, fy_emit_document_to_fp(doc, flags, file));
}

XL_YAML_API int xl_yaml_emit_fd(struct fy_document *doc, int fd, unsigned flags)
{
    if (!doc || fd < 0 || (flags & FYECF_EXTENDED_CFG)) return -1;
    return emit_and_close(doc, flags, descriptor_stream(fd, true));
}

XL_YAML_API int xl_yaml_emit_file(struct fy_document *doc, const char *path, unsigned flags, int overwrite)
{
    if (!doc || !path || !*path || (flags & FYECF_EXTENDED_CFG)) return -1;
    return emit_and_close(doc, flags, open_yaml_file(path, overwrite ? YAML_REPLACE : YAML_CREATE));
}

XL_YAML_API XlYamlReader *xl_yaml_reader_file(const char *path, unsigned flags)
{
    if (!path || !*path) return NULL;
    // In 0.9.6 automatic JSON selection checks the last extension only for
    // fyit_file. Our UTF-8 path adapter supplies a FILE stream instead.
    const char *extension = strrchr(path, '.');
    unsigned effective = flags;
    if ((flags & (FYPCF_JSON_MASK << FYPCF_JSON_SHIFT)) == FYPCF_JSON_AUTO &&
        extension && !strcmp(extension, ".json"))
        effective |= FYPCF_JSON_FORCE;
    XlYamlReader *reader = new_reader(effective);
    if (!reader) return NULL;
    reader->requested_flags = flags;
    // libfyaml duplicates the input name and borrows the FILE. Both sides
    // are compiled into this module, so no CRT stream crosses the ABI.
    reader->file = open_yaml_file(path, YAML_READ);
    if (!reader->file || fy_parser_set_input_fp(reader->parser, path, reader->file)) {
        xl_yaml_reader_close(reader);
        return NULL;
    }
    return reader;
}

XL_YAML_API XlYamlReader *xl_yaml_reader_fd(int fd, unsigned flags)
{
    if (fd < 0) return NULL;
    XlYamlReader *reader = new_reader(flags);
    if (!reader) return NULL;
    reader->file = descriptor_stream(fd, false);
    if (!reader->file || fy_parser_set_input_fp(reader->parser, "<descriptor>", reader->file)) {
        xl_yaml_reader_close(reader);
        return NULL;
    }
    return reader;
}

static int replace_stream(XlYamlReader *reader, XlYamlReader *fresh)
{
    if (!fresh) return -1;
    if (reader->shared_log && xl_yaml_reader_set_log(fresh, reader->shared_log)) {
        xl_yaml_reader_close(fresh);
        return -1;
    }
    // Commit only after the new stream and parser are ready. Keep the existing
    // reader address stable while dropping the previous callback or file.
    XlYamlReader previous = *reader;
    *reader = *fresh;
    *fresh = previous;
    reader->busy = true;
    xl_yaml_reader_close(fresh);
    reader->busy = false;
    return 0;
}

XL_YAML_API int xl_yaml_reader_reset_file(void *handle, const char *path)
{
    XlYamlReader *reader = handle;
    if (!reader || reader->busy || reader->retired || reader->cursor) return -1;
    return replace_stream(reader, xl_yaml_reader_file(path, reader->requested_flags));
}

XL_YAML_API int xl_yaml_reader_reset_fd(void *handle, int fd)
{
    XlYamlReader *reader = handle;
    if (!reader || reader->busy || reader->retired || reader->cursor) return -1;
    return replace_stream(reader, xl_yaml_reader_fd(fd, reader->requested_flags));
}

XL_YAML_API XlYamlReader *xl_yaml_reader_open(const char *source, size_t size, unsigned flags)
{
    if (!source || size == SIZE_MAX) return NULL;
    XlYamlReader *reader = new_reader(flags);
    if (!reader) return NULL;
    reader->source = malloc(size + 1);
    if (!reader->source) goto fail;
    memcpy(reader->source, source, size);
    reader->source[size] = '\0';
    if (fy_parser_set_string(reader->parser, reader->source, size)) goto fail;
    return reader;
fail:
    xl_yaml_reader_close(reader);
    return NULL;
}

XL_YAML_API int xl_yaml_input_copy(void *buffer, int capacity, const void *data, size_t length)
{
    if (capacity < 0 || length > (size_t)capacity) return -2;
    if (!length) return 0;
    if (!buffer || !data) return -1;
    if (memchr(data, 0, length)) return -3;
    memcpy(buffer, data, length);
    return (int)length;
}

static ssize_t read_input(void *context, void *buffer, size_t length)
{
    XlYamlReader *reader = context;
    if (reader->input_error) return 0;
    int capacity = length > INT_MAX ? INT_MAX : (int)length;
    bool busy = reader->busy;
    reader->busy = true;
    int result = reader->input(buffer, capacity, reader->context);
    reader->busy = busy;
    if (result >= 0 && result <= capacity) return result;
    /* libfyaml 0.9.6 stores the return value in a size_t. Stop with EOF and
       report the callback error separately, even if the prefix was valid. */
    reader->input_error = result == -3 ? "YAML input contains an embedded NUL" :
                          result == -2 || result > capacity ? "YAML input chunk exceeds capacity" :
                          "YAML input callback failed";
    return 0;
}

XL_YAML_API void *xl_yaml_reader_input(unsigned flags, XlYamlInput input, void *context, const XlYamlOwner *owner)
{
    if (!input) return NULL;
    XlYamlReader *reader = new_reader(flags);
    if (!reader) return NULL;
    reader->input = input;
    reader->context = context;
    if (!hold_callback(&reader->owner, owner) || fy_parser_set_input_callback(reader->parser, reader, read_input)) {
        xl_yaml_reader_close(reader);
        return NULL;
    }
    return reader;
}

#include "yaml_tree_builder.inc"
#include "yaml_blake3.inc"
#include "yaml_arena.inc"
#include "yaml_size.inc"
#include "yaml_scan.inc"
#include "yaml_cursor.inc"

XL_YAML_API int xl_yaml_reader_failed(XlYamlReader *reader)
{
    return reader->input_error || reader->builder_failed || (reader->file && ferror(reader->file)) ||
           fy_parser_get_stream_error(reader->parser);
}

XL_YAML_API const char *xl_yaml_reader_error(XlYamlReader *reader)
{
    return reader_error(reader, NULL, NULL);
}

XL_YAML_API int xl_yaml_reader_error_line(XlYamlReader *reader)
{
    int line = 0;
    reader_error(reader, &line, NULL);
    return line;
}

XL_YAML_API int xl_yaml_reader_error_column(XlYamlReader *reader)
{
    int column = 0;
    reader_error(reader, NULL, &column);
    return column;
}

static bool retain_input(XlYamlReader *reader)
{
    /* String inputs are borrowed by the SDK. Callback buffers are already
     * refcounted by fy_input, so they need no extra lifetime management. */
    if (reader->source) {
        reader->source_bank = xl_yaml_source_bank(reader->source);
        if (!reader->source_bank) {
            reader->input_error = "Unable to retain YAML input";
            return false;
        }
        reader->source = NULL;
    }
    return true;
}

static void *receive_document(XlYamlReader *reader, struct fy_document *tree)
{
    if (!tree) return NULL;
    if (xl_yaml_reader_failed(reader)) {
        fy_document_destroy(tree);
        return NULL;
    }
    void *result = xl_yaml_receive_tree(tree, reader->source_bank);
    if (!result) reader->input_error = "Unable to retain YAML document";
    return result;
}

XL_YAML_API void *xl_yaml_reader_document(XlYamlReader *reader)
{
    if (!reader || reader->busy || reader->cursor || reader->builder ||
        xl_yaml_reader_failed(reader) || !retain_input(reader)) return NULL;
    return receive_document(reader, fy_parse_load_document(reader->parser));
}

XL_YAML_API struct fy_event *xl_yaml_reader_event(XlYamlReader *reader)
{
    if (reader->cursor) return NULL;
    consume_event(reader);
    reader->event = reader->input_error ? NULL : fy_parser_parse(reader->parser);
    if (!reader->event || reader->event->type == FYET_DOCUMENT_END || reader->event->type == FYET_STREAM_END)
        discard_checkpoint(reader);
    return reader->input_error ? NULL : reader->event;
}

XL_YAML_API int xl_yaml_reader_parser_mode(XlYamlReader *reader)
{
    return fy_parser_get_mode(reader->parser);
}

XL_YAML_API int xl_yaml_reader_is_yaml(XlYamlReader *reader)
{
    return fy_parser_is_in_yaml_mode(reader->parser);
}

XL_YAML_API int xl_yaml_reader_is_json(XlYamlReader *reader)
{
    return fy_parser_is_in_json_mode(reader->parser);
}

XL_YAML_API int xl_yaml_mode_is_yaml(int mode)
{
    return fy_parser_mode_is_yaml((enum fy_parser_mode)mode);
}

XL_YAML_API const struct fy_event *xl_yaml_reader_peek(XlYamlReader *reader)
{
    if (!reader || reader->busy || reader->cursor || xl_yaml_reader_failed(reader)) return NULL;
    const struct fy_event *next = fy_parser_parse_peek(reader->parser);
    return reader->input_error ? NULL : next;
}

XL_YAML_API int xl_yaml_reader_skip_next(XlYamlReader *reader)
{
    const struct fy_event *next = xl_yaml_reader_peek(reader);
    if (!next || (next->type != FYET_SCALAR && next->type != FYET_SEQUENCE_START &&
                  next->type != FYET_MAPPING_START)) return 0;
    consume_event(reader);
    int status = fy_parser_skip(reader->parser);
    if (status && !xl_yaml_reader_failed(reader)) reader->input_error = "Cannot skip next YAML node";
    return status || xl_yaml_reader_failed(reader) ? -1 : 1;
}

static bool at_collection(XlYamlReader *reader)
{
    /* The pinned checkpoint code cannot restore a live alias expansion stack.
     * External callbacks and streaming alias resolution are forward-only. */
    return reader && !reader->busy && !reader->input && !reader->cursor && reader->event &&
        !(fy_parser_get_cfg(reader->parser)->flags & FYPCF_RESOLVE_DOCUMENT) &&
        !xl_yaml_reader_failed(reader) &&
        (reader->event->type == FYET_SEQUENCE_START || reader->event->type == FYET_MAPPING_START);
}

XL_YAML_API int xl_yaml_reader_mark(XlYamlReader *reader)
{
    if (!at_collection(reader) || reader->checkpoint) return 0;
    reader->checkpoint = fy_parser_checkpoint_create(reader->parser);
    if (!reader->checkpoint) return 0;
    reader->marked_event = reader->event;
    return 1;
}

XL_YAML_API int xl_yaml_reader_unmark(XlYamlReader *reader)
{
    if (!reader || reader->busy || !reader->checkpoint) return 0;
    discard_checkpoint(reader);
    return 1;
}

XL_YAML_API int xl_yaml_reader_rollback(XlYamlReader *reader)
{
    if (!reader || reader->busy || !reader->checkpoint || xl_yaml_reader_failed(reader)) return 0;
    if (fy_parser_rollback(reader->parser, reader->checkpoint)) {
        reader->input_error = "Unable to restore YAML checkpoint";
        return -1;
    }
    consume_event(reader);
    reader->event = reader->marked_event;
    discard_checkpoint(reader);
    return 1;
}

XL_YAML_API int xl_yaml_reader_item_count(XlYamlReader *reader)
{
    if (!at_collection(reader)) return -2;
    /* The SDK restores its own checkpoint only on success. On an alias it
     * can stop after consuming earlier items without setting a stream error. */
    struct fy_parser_checkpoint *backup = fy_parser_checkpoint_create(reader->parser);
    if (!backup) return -2;
    int count = reader->event->type == FYET_SEQUENCE_START
        ? fy_parser_count_sequence_items(reader->parser)
        : fy_parser_count_mapping_items(reader->parser);
    if (count < 0 && !xl_yaml_reader_failed(reader) && fy_parser_rollback(reader->parser, backup))
        reader->input_error = "Unable to restore YAML item count";
    fy_parser_checkpoint_destroy(backup);
    return count;
}

#include "yaml_compose.inc"

/* A builder consumes only events produced by this parser. In particular,
 * do not pass reconstructed xlang event snapshots back to libfyaml. */
static struct fy_document_builder *reader_builder(XlYamlReader *reader)
{
    if (!reader || reader->busy || reader->cursor || xl_yaml_reader_failed(reader)) return NULL;
    if (!reader->builder) {
        struct fy_document_builder_cfg cfg = {
            .parse_cfg = *fy_parser_get_cfg(reader->parser),
            .diag = fy_diag_ref(reader->diag)
        };
        reader->builder = fy_document_builder_create(&cfg);
        if (!reader->builder) {
            fy_diag_unref(cfg.diag);
            reader->input_error = "Unable to allocate YAML document builder";
        }
    }
    return reader->builder;
}

/* The caller has already received a snapshot of the first event. Consume
 * that event and its descendants, leaving the next sibling unread. */
static bool at_node_start(XlYamlReader *reader)
{
    if (!reader || reader->busy || reader->cursor || !reader->event ||
        xl_yaml_reader_failed(reader) || fy_document_builder_get_document(reader->builder))
        return false;
    switch (fy_event_get_type(reader->event)) {
    case FYET_SCALAR: case FYET_ALIAS: case FYET_SEQUENCE_START: case FYET_MAPPING_START:
        return true;
    default:
        return false;
    }
}

static bool next_inside_node(XlYamlReader *reader)
{
    if (xl_yaml_reader_event(reader)) return true;
    if (!xl_yaml_reader_failed(reader)) reader->input_error = "Unexpected end of YAML subtree";
    return false;
}

XL_YAML_API void *xl_yaml_take_subtree(XlYamlReader *reader)
{
    if (!at_node_start(reader) || !retain_input(reader)) return NULL;
    if (!reader->builder) {
        reader->builder = fy_document_builder_create_on_parser(reader->parser);
        if (!reader->builder) {
            reader->input_error = "Unable to allocate YAML subtree builder";
            return NULL;
        }
    }
    struct fy_document_builder *builder = reader->builder;
    /* create_on_parser enters single-document mode when the parser already
     * has a document state. Reused builders must be positioned again. */
    if (!fy_document_builder_is_in_document(builder) &&
        fy_document_builder_set_in_document(builder, fy_parser_get_document_state(reader->parser), true))
        goto fail;
    for (;;) {
        if (fy_document_builder_process_event(builder, reader->event) < 0) goto fail;
        if (fy_document_builder_is_document_complete(builder)) break;
        if (!next_inside_node(reader)) goto fail;
    }
    consume_event(reader);
    return receive_document(reader, fy_document_builder_take_document(builder));
fail:
    fy_document_builder_reset(builder);
    reader->builder_failed = true;
    return NULL;
}

XL_YAML_API int xl_yaml_skip_subtree(XlYamlReader *reader)
{
    if (!at_node_start(reader)) return 0;
    size_t depth = 0;
    for (;;) {
        switch (fy_event_get_type(reader->event)) {
        case FYET_SEQUENCE_START: case FYET_MAPPING_START:
            ++depth;
            break;
        case FYET_SEQUENCE_END: case FYET_MAPPING_END:
            --depth;
            break;
        case FYET_SCALAR: case FYET_ALIAS:
            break;
        default:
            reader->input_error = "Unexpected boundary in YAML subtree";
            return -1;
        }
        if (!depth) break;
        if (!next_inside_node(reader)) return -1;
    }
    consume_event(reader);
    return 1;
}

XL_YAML_API int xl_yaml_builder_state(XlYamlReader *reader)
{
    struct fy_document_builder *builder = reader ? reader->builder : NULL;
    if (!builder) return 0;
    if (fy_document_builder_is_document_complete(builder)) return 3;
    if (fy_document_builder_is_in_document(builder)) return 2;
    return fy_document_builder_is_in_stream(builder) ? 1 : 0;
}

XL_YAML_API struct fy_event *xl_yaml_builder_step(XlYamlReader *reader)
{
    struct fy_document_builder *builder = reader_builder(reader);
    if (!builder || fy_document_builder_is_document_complete(builder)) return NULL;
    struct fy_event *event = xl_yaml_reader_event(reader);
    if (!event) return NULL;
    if (fy_document_builder_process_event(builder, event) < 0) {
        reader->builder_failed = true;
        return NULL;
    }
    return event;
}

XL_YAML_API void *xl_yaml_builder_load(XlYamlReader *reader)
{
    struct fy_document_builder *builder = reader_builder(reader);
    if (!builder || !retain_input(reader)) return NULL;
    struct fy_document *tree;
    if (fy_document_builder_is_document_complete(builder)) {
        tree = fy_document_builder_take_document(builder);
    } else {
        if (reader->event) fy_parser_event_free(reader->parser, reader->event);
        reader->event = NULL;
        tree = fy_document_builder_load_document(builder, reader->parser);
    }
    return receive_document(reader, tree);
}

XL_YAML_API void *xl_yaml_reader_built_document(XlYamlReader *reader)
{
    if (!reader || reader->busy || reader->cursor || reader->builder ||
        xl_yaml_reader_failed(reader) || !retain_input(reader)) return NULL;
    return receive_document(reader, fy_parse_load_document_with_builder(reader->parser));
}

XL_YAML_API int xl_yaml_builder_can_preview(XlYamlReader *reader)
{
    return reader && !reader->busy && reader->event && !xl_yaml_reader_failed(reader) &&
        fy_document_builder_get_document(reader->builder) &&
        fy_event_get_type(reader->event) != FYET_DOCUMENT_START;
}

XL_YAML_API void *xl_yaml_builder_preview(XlYamlReader *reader)
{
    if (!reader || reader->busy || reader->cursor || !reader->builder ||
        xl_yaml_reader_failed(reader) || !retain_input(reader)) return NULL;
    return xl_yaml_snapshot_builder(reader->builder, reader->source_bank);
}

XL_YAML_API int xl_yaml_builder_skip(XlYamlReader *reader)
{
    if (!reader || reader->busy || xl_yaml_reader_failed(reader)) return -1;
    struct fy_document_builder *builder = reader->builder;
    if (!builder || !fy_document_builder_get_document(builder)) return 0;
    bool complete = fy_document_builder_is_document_complete(builder);
    /* Drop partial nodes before scanning the rest. No tree is constructed for
     * the skipped tail. Parser syntax and input errors are still reported. */
    fy_document_builder_set_in_stream(builder);
    if (!complete) {
        struct fy_event *event;
        do {
            event = xl_yaml_reader_event(reader);
            if (!event || fy_event_get_type(event) == FYET_STREAM_END) {
                if (!xl_yaml_reader_failed(reader)) reader->input_error = "Missing YAML document end";
                return -1;
            }
        } while (fy_event_get_type(event) != FYET_DOCUMENT_END);
    }
    return 1;
}

/* These reports use the parser's own diagnostics. The parser and event
 * helpers take a token reference, unlike the isolated scanner callback. */
XL_YAML_API int xl_yaml_reader_log_message(void *handle, int part, int severity,
                                           const char *message, size_t length)
{
    XlYamlReader *reader = handle;
    if (!reader || reader->busy || reader->retired || reader->cursor || xl_yaml_reader_failed(reader))
        return -1;
    if (!message || !length || length > 4096 || memchr(message, 0, length) ||
        severity < 0 || severity >= FYET_MAX) return -2;

    struct fy_token *token = NULL;
    switch (part) {
    case -2:
        // fy_parser_log writes text even in collection mode. Never redirect
        // application messages to the SDK's implicit stderr sink.
        if (!reader->shared_log) return -3;
        fy_parser_log(reader->parser, severity, "%.*s", (int)length, message);
        return 0;
    case -1:
        token = reader->token;
        break;
    case FYEP_VALUE:
        if (reader->event) token = fy_event_get_token(reader->event);
        break;
    case FYEP_TAG:
        if (reader->event) token = fy_event_get_tag_token(reader->event);
        break;
    case FYEP_ANCHOR:
        if (reader->event) token = fy_event_get_anchor_token(reader->event);
        break;
    default:
        return -2;
    }
    if (!token || !fy_token_start_mark(token) || !fy_token_end_mark(token)) return -4;
    if (part == -1)
        fy_parser_report(reader->parser, severity, token, "%.*s", (int)length, message);
    else
        fy_event_report(reader->parser, reader->event, part, severity, "%.*s", (int)length, message);
    return 0;
}

XL_YAML_API int xl_yaml_reader_report(void *handle, int part, int severity, const char *message, size_t size,
                                      const char *filename, size_t length, int line, int column, int color,
                                      XlYamlDiagnosticOutput output, void *user)
{
    XlYamlReader *reader = handle;
    if (!reader || reader->busy || reader->cursor || reader->input_error) return -3;
    if (part < -1 || part > FYEP_ANCHOR || (part >= 0 && length)) return -2;
    reader->busy = true;
    int rc = xl_yaml_diagnostic(NULL, part == -1 ? &reader->token : NULL, part == -1 ? NULL : reader->event,
                                part, severity, message, size, filename, length, line, column, color, output, user);
    reader->busy = false;
    return rc;
}

XL_YAML_API struct fy_token *xl_yaml_reader_token(XlYamlReader *reader)
{
    if (reader->cursor) return NULL;
    if (reader->token) fy_scan_token_free(reader->parser, reader->token);
    reader->token = reader->input_error ? NULL : fy_scan(reader->parser);
    return reader->input_error ? NULL : reader->token;
}

XL_YAML_API int xl_yaml_event_type(struct fy_event *event) { return fy_event_get_type(event); }
XL_YAML_API int xl_yaml_event_style(struct fy_event *event) { return fy_event_get_node_style(event); }
XL_YAML_API int xl_yaml_event_implicit(struct fy_event *event) { return fy_event_is_implicit(event); }
XL_YAML_API int xl_yaml_event_document_implicit(void *event)
{
    return event && fy_document_event_is_implicit(event);
}
XL_YAML_API const char *xl_yaml_event_comments(void *event) { return fy_event_get_comments(event); }
XL_YAML_API int xl_yaml_event_tag_implicit(struct fy_event *event)
{
    return event->type == FYET_SCALAR && event->scalar.tag_implicit;
}
XL_YAML_API const char *xl_yaml_event_name(int type) { return fy_event_type_get_text(type); }
XL_YAML_API const struct fy_mark *xl_yaml_event_style_start(struct fy_event *event) { return fy_event_style_start_mark(event); }
XL_YAML_API const struct fy_mark *xl_yaml_event_style_end(struct fy_event *event) { return fy_event_style_end_mark(event); }
XL_YAML_API struct fy_token *xl_yaml_event_main_token(struct fy_event *event) { return fy_event_get_token(event); }
XL_YAML_API struct fy_token *xl_yaml_event_anchor_token(struct fy_event *event) { return fy_event_get_anchor_token(event); }
XL_YAML_API struct fy_token *xl_yaml_event_tag_token(struct fy_event *event) { return fy_event_get_tag_token(event); }
XL_YAML_API const struct fy_mark *xl_yaml_event_start(struct fy_event *event) { return fy_event_start_mark(event); }
XL_YAML_API const struct fy_mark *xl_yaml_event_end(struct fy_event *event) { return fy_event_end_mark(event); }
XL_YAML_API int xl_yaml_token_class(int kind, int group)
{
    enum fy_token_type type = (enum fy_token_type)kind;
    switch (group) {
    case 0: return fy_token_type_is_valid(type);
    case 1: return fy_token_type_is_yaml(type);
    case 2: return fy_token_type_is_content(type);
    case 3: return fy_token_type_is_path_expr(type);
    case 4: return fy_token_type_is_scalar_expr(type);
    default: return 0;
    }
}

XL_YAML_API int xl_yaml_token_type(struct fy_token *token) { return fy_token_get_type(token); }
XL_YAML_API int xl_yaml_token_scalar_style(struct fy_token *token) { return fy_token_scalar_style(token); }
XL_YAML_API int xl_yaml_token_collection_style(struct fy_token *token) { return fy_token_collection_style(token); }
XL_YAML_API int xl_yaml_token_scalar_null(struct fy_token *token) { return fy_token_scalar_is_null(token); }
XL_YAML_API const struct fy_mark *xl_yaml_token_style_start(struct fy_token *token) { return fy_token_style_start_mark(token); }
XL_YAML_API const struct fy_mark *xl_yaml_token_style_end(struct fy_token *token) { return fy_token_style_end_mark(token); }
XL_YAML_API const char *xl_yaml_token_comment(void *token, int placement) { return fy_token_get_comment(token, placement); }
XL_YAML_API const char *xl_yaml_token_comments(void *token) { return fy_token_get_comments(token); }
XL_YAML_API const char *xl_yaml_token_handle(void *token)
{
    return fy_token_get_type(token) == FYTT_TAG_DIRECTIVE ?
        fy_tag_directive_token_handle0(token) : fy_tag_token_handle0(token);
}
XL_YAML_API const char *xl_yaml_token_prefix(void *token) { return fy_tag_directive_token_prefix0(token); }
XL_YAML_API const char *xl_yaml_token_suffix(void *token) { return fy_tag_token_suffix0(token); }
XL_YAML_API const char *xl_yaml_token_short(void *token) { return fy_tag_token_short0(token); }
XL_YAML_API const struct fy_version *xl_yaml_token_version(struct fy_token *token)
{
    return fy_version_directive_token_version(token);
}
XL_YAML_API const struct fy_mark *xl_yaml_token_start(struct fy_token *token) { return fy_token_start_mark(token); }
XL_YAML_API const struct fy_mark *xl_yaml_token_end(struct fy_token *token) { return fy_token_end_mark(token); }
XL_YAML_API int xl_yaml_mark_line(const struct fy_mark *mark) { return mark->line; }
XL_YAML_API int xl_yaml_mark_column(const struct fy_mark *mark) { return mark->column; }
XL_YAML_API size_t xl_yaml_mark_offset(const struct fy_mark *mark) { return mark->input_pos; }
XL_YAML_API int xl_yaml_version_major(const struct fy_version *version) { return version->major; }
XL_YAML_API int xl_yaml_version_minor(const struct fy_version *version) { return version->minor; }

XL_YAML_API const struct fy_version *xl_yaml_event_version(struct fy_event *event)
{
    return event->type == FYET_DOCUMENT_START ? fy_document_start_event_version(event) : NULL;
}

XL_YAML_API const struct fy_version *xl_yaml_version_default(void) { return fy_version_default(); }
XL_YAML_API int xl_yaml_version_supported(int major, int minor)
{
    return fy_version_is_supported(fy_version_make(major, minor));
}
XL_YAML_API int xl_yaml_version_compare(int am, int an, int bm, int bn)
{
    return fy_version_compare(fy_version_make(am, an), fy_version_make(bm, bn));
}
XL_YAML_API void xl_yaml_next_version(void *previous, void **cursor, void **version)
{
    *cursor = previous;
    *version = (void *)fy_version_supported_iterate(cursor);
}
XL_YAML_API struct fy_document_state *xl_yaml_event_state(struct fy_event *event)
{
    return event->type == FYET_DOCUMENT_START ? event->document_start.document_state : NULL;
}
XL_YAML_API const struct fy_mark *xl_yaml_state_start(void *state) { return fy_document_state_start_mark(state); }
XL_YAML_API const struct fy_mark *xl_yaml_state_end(void *state) { return fy_document_state_end_mark(state); }
XL_YAML_API const struct fy_version *xl_yaml_state_version(void *state) { return fy_document_state_version(state); }
XL_YAML_API int xl_yaml_state_version_explicit(void *state) { return fy_document_state_version_explicit(state); }
XL_YAML_API int xl_yaml_state_tags_explicit(void *state) { return fy_document_state_tags_explicit(state); }
XL_YAML_API int xl_yaml_state_start_implicit(void *state) { return fy_document_state_start_implicit(state); }
XL_YAML_API int xl_yaml_state_end_implicit(void *state) { return fy_document_state_end_implicit(state); }
XL_YAML_API int xl_yaml_state_json_mode(void *state) { return fy_document_state_json_mode(state); }
XL_YAML_API void *xl_yaml_next_directive(struct fy_document *doc, void *previous)
{
    return fy_document_tag_directive_iterate(doc, &previous);
}

XL_YAML_API void *xl_yaml_state_tags(void *state)
{
    return fy_document_state_tag_directives(state);
}

XL_YAML_API void *xl_yaml_tag_at(void *tags, size_t index)
{
    return ((struct fy_tag **)tags)[index];
}

XL_YAML_API int xl_yaml_node_style_from_scalar(int style)
{
    return fy_node_style_from_scalar_style((enum fy_scalar_style)style);
}

XL_YAML_API int xl_yaml_scalar_node_style(void *token)
{
    return fy_scalar_token_get_style(token);
}

XL_YAML_API void xl_yaml_state_next_tag(void *state, void *previous, void **cursor, void **tag)
{
    *cursor = previous;
    *tag = (void *)fy_document_state_tag_directive_iterate(state, cursor);
}
XL_YAML_API int xl_yaml_state_default_tag(void *state, const struct fy_tag *tag)
{
    return fy_document_state_tag_is_default(state, tag);
}
XL_YAML_API const char *xl_yaml_tag_handle(const struct fy_tag *tag) { return tag->handle; }
XL_YAML_API const char *xl_yaml_tag_prefix(const struct fy_tag *tag) { return tag->prefix; }

XL_YAML_API size_t xl_yaml_token_length(struct fy_token *token)
{
    return fy_token_get_text_length(token);
}

/* Length-bearing token views can include decoded zero bytes. Never use a
 * borrowed field after the token has been released by the reader. */
XL_YAML_API int xl_yaml_token_part(void *token, int part, void **data, size_t *length)
{
    const char *source = NULL;
    size_t n = 0;
    *data = NULL;
    *length = 0;
    if (!token) return 0;
    if (fy_token_get_type(token) == FYTT_TAG_DIRECTIVE) {
        if (part == 0) source = fy_tag_directive_token_handle(token, &n);
        if (part == 1) source = fy_tag_directive_token_prefix(token, &n);
    } else if (fy_token_get_type(token) == FYTT_TAG) {
        if (part == 0) source = fy_tag_token_handle(token, &n);
        if (part == 2) source = fy_tag_token_suffix(token, &n);
        if (part == 4) {
            /* In 0.9.6 fy_tag_token_tag()->prefix contains the suffix.
             * The expanded token is prefix + decoded suffix, byte for byte.
             * Verbatim tags have an empty prefix. */
            size_t total = 0, suffix_size = 0;
            if (!fy_tag_token_suffix(token, &suffix_size)) return 0;
            source = fy_token_get_text(token, &total);
            if (!source || total == SIZE_MAX || suffix_size > total) return -1;
            n = total - suffix_size;
        }
        if (part == 3) {
            /* In 0.9.6 the cached short form does not write lenp. The short
             * byte string is the exact concatenation of handle and suffix. */
            size_t handle_size = 0, suffix_size = 0;
            if (!fy_tag_token_handle(token, &handle_size) || !fy_tag_token_suffix(token, &suffix_size))
                return 0;
            if (handle_size >= SIZE_MAX - suffix_size) return -1;
            n = handle_size + suffix_size;
            source = fy_tag_token_short(token, NULL);
            if (!source) return -1;
        }
    }
    if (!source) return 0;
    if (n == SIZE_MAX) return -1;
    char *copy = malloc(n + 1);
    if (!copy) return -1;
    if (n) memcpy(copy, source, n);
    copy[n] = '\0';
    *data = copy;
    *length = n;
    return 1;
}

XL_YAML_API void xl_yaml_token_snapshot(void *token, void **data, size_t *length)
{
    size_t size = 0;
    const char *source = fy_token_get_text(token, &size);
    *data = NULL;
    *length = 0;
    if (size == SIZE_MAX || !source) return;
    char *copy = malloc(size + 1);
    if (!copy) return;
    if (size) memcpy(copy, source, size);
    copy[size] = '\0';
    *length = size;
    *data = copy;
}

XL_YAML_API char *xl_yaml_token_copy(struct fy_token *token)
{
    size_t length;
    void *copy;
    xl_yaml_token_snapshot(token, &copy, &length);
    return copy;
}

XL_YAML_API const char *xl_yaml_library_version(void) { return fy_library_version(); }

typedef struct {
    XlYamlOutput output;
    void *context;
    XlYamlOwner owner;
    bool busy;
    bool failed;
} XlYamlSink;

static int write_chunk(struct fy_emitter *emitter, enum fy_emitter_write_type kind,
                       const char *data, int length, void *user)
{
    (void)emitter;
    XlYamlSink *sink = user;
    if (sink->failed) return -1;
    sink->busy = true;
    int n = length < 0 ? -1 : sink->output(kind, data, (size_t)length, sink->context);
    sink->busy = false;
    sink->failed = n < 0 || n != length;
    return sink->failed ? -1 : n;
}

static bool valid_output(unsigned flags, unsigned extra)
{
    const unsigned allowed = FYEXCF_VISIBLE_WS | FYEXCF_EXTENDED_INDICATORS |
                             FYEXCF_INDENTED_SEQ_IN_MAP | FYEXCF_PRESERVE_FLOW_LAYOUT;
    return !(extra & ~allowed) && !(flags & FYECF_EXTENDED_CFG);
}

XL_YAML_API int xl_yaml_display(struct fy_document *doc, int fd, unsigned flags, unsigned extra)
{
    const unsigned color_mask = FYEXCF_COLOR_MASK << FYEXCF_COLOR_SHIFT;
    unsigned color = extra & color_mask;
    if (!doc || fd < 0 || !valid_output(flags, extra & ~color_mask) ||
        (color != FYEXCF_COLOR_AUTO && color != FYEXCF_COLOR_NONE && color != FYEXCF_COLOR_FORCE))
        return -1;
    FILE *file = descriptor_stream(fd, true);
    if (!file) return -2;
    if (!flags && !extra)
        return close_output(file, fy_document_default_emit_to_fp(doc, file));

    // The SDK callback borrows both the display settings and the stream
    // until emitter teardown. In automatic mode inspect the actual target.
#ifdef _WIN32
    bool terminal = _isatty(_fileno(file)) != 0;
#else
    bool terminal = isatty(fileno(file)) != 0;
#endif
    struct fy_emitter_default_output_data display = {
        .fp = file, .visible = !!(extra & FYEXCF_VISIBLE_WS),
        .colorize = color == FYEXCF_COLOR_FORCE || (color == FYEXCF_COLOR_AUTO && terminal)
    };
    struct fy_emitter_xcfg config = {
        .cfg = {.flags = flags | FYECF_EXTENDED_CFG,
                .output = fy_emitter_default_output, .userdata = &display},
        .xflags = extra | FYEXCF_EXTENDED_INDICATORS,
    };
    struct fy_emitter *emitter = fy_emitter_create(&config.cfg);
    int rc = -1;
    if (emitter) {
        rc = fy_emit_document(emitter, doc);
        fy_emitter_destroy(emitter);
    }
    return close_output(file, rc);
}

static struct fy_emitter *create_output(XlYamlSink *sink, unsigned flags, unsigned extra)
{
    if (!sink->output || !valid_output(flags, extra)) return NULL;
    struct fy_emitter_xcfg config = {
        .cfg = {.flags = (flags ? flags : FYECF_DEFAULT) | FYECF_EXTENDED_CFG,
                .output = write_chunk, .userdata = sink},
        .xflags = extra,
    };
    return fy_emitter_create(&config.cfg);
}

/* Raw fragments use the SDK's node emitter, with no document or stream
 * boundaries. A short write is sticky even when fy_emit_node returns zero. */
XL_YAML_API int xl_yaml_fragment_write(struct fy_node *node, unsigned flags, unsigned extra,
                                       XlYamlOutput output, void *context)
{
    if (!node) return -1;
    XlYamlSink sink = {.output = output, .context = context};
    struct fy_emitter *emitter = create_output(&sink, flags, extra);
    if (!emitter) return -1;
    int rc = fy_emit_node(emitter, node);
    fy_emitter_destroy(emitter);
    return sink.failed ? -2 : rc;
}

#include "yaml_tree_writer.inc"

static XlYamlSink *writer_sink(struct fy_emitter *emitter)
{
    const struct fy_emitter_cfg *cfg = fy_emitter_get_cfg(emitter);
    return cfg && cfg->output == write_chunk ? cfg->userdata : NULL;
}

XL_YAML_API int xl_yaml_writer_busy(void *emitter)
{
    XlYamlSink *sink = writer_sink(emitter);
    return sink && sink->busy;
}

static bool transfer_stream(XlYamlReader *reader, struct fy_emitter *emitter, XlYamlSink *sink)
{
    struct fy_event *event;
    while ((event = fy_parser_parse(reader->parser))) {
        if (reader->input_error) {
            fy_parser_event_free(reader->parser, event);
            return false;
        }
        bool last = event->type == FYET_STREAM_END;
        if (fy_emit_event_from_parser(emitter, reader->parser, event) || (sink && sink->failed)) return false;
        if (last) return !xl_yaml_reader_failed(reader);
    }
    return false;
}

XL_YAML_API int xl_yaml_reader_write(void *handle, unsigned flags, unsigned extra, XlYamlOutput output, void *context)
{
    XlYamlReader *reader = handle;
    XlYamlSink sink = {.output = output, .context = context};
    struct fy_emitter *emitter = create_output(&sink, flags, extra);
    if (!emitter) return -1;
    reader->busy = true;
    bool ok = transfer_stream(reader, emitter, &sink);
    fy_emitter_destroy(emitter);
    reader->busy = false;
    return sink.failed ? -2 : ok ? 0 : -1;
}

/* The parser borrows the iterator and must go away before the tree is
 * unpinned. Using the parser here also reuses stream output error handling. */
XL_YAML_API int xl_yaml_walk_write(struct fy_document_iterator *walk, unsigned flags, unsigned extra,
                                   XlYamlOutput output, void *context)
{
    if (!walk || !output) return -1;
    XlYamlReader *reader = new_reader(0);
    if (!reader) return -1;
    int status = -1;
    if (!fy_parser_set_document_iterator(reader->parser, FYPEGF_GENERATE_ALL_EVENTS, walk))
        status = xl_yaml_reader_write(reader, flags, extra, output, context);
    xl_yaml_reader_close(reader);
    return status;
}

// Input callbacks can run while the emitter is alive. Keep its destination
// independent of xlang buffers and transfer ownership only after collection.
XL_YAML_API int xl_yaml_reader_bounded(void *handle, unsigned flags, size_t limit, void **output)
{
    *output = NULL;
    if (!handle || limit >= INT_MAX) return -1;
    char *data = malloc(limit + 1);
    if (!data) return -1;
    struct fy_emitter *emitter = fy_emit_to_buffer(flags ? flags : FYECF_DEFAULT, data, limit + 1);
    if (!emitter) {
        free(data);
        return -1;
    }
    size_t length = 0;
    bool success = transfer_stream(handle, emitter, NULL) &&
                   fy_emit_to_buffer_collect(emitter, &length) == data && length <= limit;
    fy_emitter_destroy(emitter);
    if (!success) {
        free(data);
        return -2;
    }
    *output = data;
    return 0;
}

XL_YAML_API char *xl_yaml_reader_format(XlYamlReader *reader, unsigned flags)
{
    struct fy_emitter *emitter = fy_emit_to_string(flags ? flags : FYECF_DEFAULT);
    if (!emitter) return NULL;
    char *result = NULL;
    if (transfer_stream(reader, emitter, NULL)) {
        size_t size;
        result = fy_emit_to_string_collect(emitter, &size);
    }
    fy_emitter_destroy(emitter);
    return result;
}

static int emit_status(struct fy_emitter *emitter, int rc)
{
    XlYamlSink *sink = writer_sink(emitter);
    return sink && sink->failed ? -2 : rc;
}

static int emit_event(struct fy_emitter *emitter, struct fy_event *event)
{
    return emit_status(emitter, event ? fy_emit_event(emitter, event) : -1);
}

XL_YAML_API int xl_yaml_writer_body(void *writer, struct fy_document *doc, struct fy_node *root)
{
    struct fy_emitter *emitter = writer;
    if (!emitter || !doc || (root && fy_node_document(root) != doc)) return -1;
    const struct fy_emitter_cfg *cfg = fy_emitter_get_cfg(emitter);
    struct fy_document_state *state = fy_emitter_get_document_state(emitter);
    if (!state || !cfg || !tree_format(cfg->flags & ~FYECF_EXTENDED_CFG)) return -5;
    if (!root) root = fy_document_root(doc);
    if (!root) return -1;
    XlYamlSink *sink = writer_sink(emitter);
    if (sink && (sink->busy || sink->failed)) return -2;
    int rc = check_tree_fragment(root, cfg->flags, state);
    if (rc) return rc;

    /* Like fy_emit_body_node, but 0.9.6 treats iterator failure as EOF and
     * keeps emitting after a short write. Check both before accepting it. */
    const struct fy_document_iterator_cfg options = {
        .flags = FYDICF_WANT_BODY_EVENTS, .fyd = doc, .iterate_root = root
    };
    struct fy_document_iterator *it = fy_document_iterator_create_cfg(&options);
    if (!it) return -1;
    struct fy_event *event;
    while ((event = fy_document_iterator_generate_next(it))) {
        rc = emit_event(emitter, event);
        if (rc) break;
    }
    if (!rc && fy_document_iterator_get_error(it)) rc = -1;
    fy_document_iterator_destroy(it);
    return rc;
}

static const char *optional_symbol(const char *symbol) { return symbol && *symbol ? symbol : NULL; }

XL_YAML_API struct fy_emitter *xl_yaml_writer_open(unsigned flags)
{
    struct fy_emitter *emitter = fy_emit_to_string(flags ? flags : FYECF_DEFAULT);
    if (emitter && emit_event(emitter, fy_emit_event_create(emitter, FYET_STREAM_START))) {
        fy_emitter_destroy(emitter);
        return NULL;
    }
    return emitter;
}

XL_YAML_API void *xl_yaml_writer_log(struct fy_emitter *emitter)
{
    if (!emitter) return NULL;
    struct fy_diag *diag = fy_emitter_get_diag(emitter);
    void *owner = yaml_log_owner(diag);
    if (diag) fy_diag_unref(diag);
    return owner;
}

XL_YAML_API int xl_yaml_writer_set_log(struct fy_emitter *emitter, void *log)
{
    if (!emitter) return -1;
    void *old = xl_yaml_writer_log(emitter);
    if (old == log) return 0;
    if (log && !xl_yaml_log_retain(log)) return -1;
    /* Passing NULL lets 0.9.6 create a diagnostic without releasing the
     * constructor reference. Supply a fresh one and balance it explicitly. */
    struct fy_diag *diag = log ? yaml_log_sink(log) : fy_diag_create(NULL);
    int rc = diag ? fy_emitter_set_diag(emitter, diag) : -1;
    if (!log && diag) fy_diag_unref(diag);
    xl_yaml_log_close(rc ? log : old);
    return rc;
}

/* Only the persistent output writer owns its sink. Buffered emitters
 * already have a libfyaml finalizer and synchronous writes borrow a sink. */
static void release_writer_output(struct fy_emitter *emitter)
{
    XlYamlSink *sink = writer_sink(emitter);
    sink->busy = true;
    sink->owner.Drop(sink->owner.reference.Data);
    free(sink);
}

XL_YAML_API void xl_yaml_writer_close(struct fy_emitter *emitter)
{
    if (!emitter || xl_yaml_writer_busy(emitter)) return;
    void *log = xl_yaml_writer_log(emitter);
    fy_emitter_destroy(emitter);
    xl_yaml_log_close(log);
}

XL_YAML_API void *xl_yaml_writer_output(unsigned flags, unsigned extra, XlYamlOutput output,
                                        void *context, const XlYamlOwner *owner)
{
    XlYamlSink *sink = calloc(1, sizeof(*sink));
    if (!sink) return NULL;
    sink->output = output;
    sink->context = context;
    if (!hold_callback(&sink->owner, owner)) {
        free(sink);
        return NULL;
    }
    struct fy_emitter *emitter = create_output(sink, flags, extra);
    if (!emitter) {
        sink->owner.Drop(sink->owner.reference.Data);
        free(sink);
        return NULL;
    }
    fy_emitter_set_finalizer(emitter, release_writer_output);
    if (emit_event(emitter, fy_emit_event_create(emitter, FYET_STREAM_START))) {
        xl_yaml_writer_close(emitter);
        return NULL;
    }
    return emitter;
}

XL_YAML_API int xl_yaml_writer_end_output(void *emitter)
{
    if (!writer_sink(emitter)) return -1;
    return emit_event(emitter, fy_emit_event_create(emitter, FYET_STREAM_END));
}

XL_YAML_API int xl_yaml_writer_document(void *writer, int implicit, int major, int minor,
                                       const char *const *handles, const char *const *prefixes, int count)
{
    if (count < 0) return -1;
    struct fy_emitter *emitter = writer;
    struct fy_version version = {major, minor};
    if (major && !fy_version_is_supported(&version)) return -1;
    struct fy_tag *tags = NULL;
    const struct fy_tag **list = NULL;
    if (count) {
        tags = calloc((size_t)count, sizeof(*tags));
        list = calloc((size_t)count + 1, sizeof(*list));
        if (!tags || !list) {
            free(tags);
            free(list);
            return -1;
        }
        for (int i = 0; i < count; ++i) {
            tags[i].handle = handles[i];
            tags[i].prefix = prefixes[i];
            list[i] = &tags[i];
        }
    }
    struct fy_event *event = fy_emit_event_create(emitter, FYET_DOCUMENT_START,
                                                  implicit, major ? &version : NULL, list);
    free(tags);
    free(list);
    return emit_event(emitter, event);
}

XL_YAML_API int xl_yaml_writer_end_document(struct fy_emitter *emitter, int implicit)
{
    return emit_event(emitter, fy_emit_event_create(emitter, FYET_DOCUMENT_END, implicit));
}

XL_YAML_API int xl_yaml_writer_scalar(struct fy_emitter *emitter, int style, const char *text,
                                     size_t length, const char *anchor, const char *tag)
{
    return emit_status(emitter, fy_emit_scalar_write(emitter, (enum fy_scalar_style)style,
                       optional_symbol(anchor), optional_symbol(tag), text, length));
}

/* Keep the format fixed and match its promoted argument exactly. No
 * conversion through double, including for unsigned values above 2^63. */
XL_YAML_API int xl_yaml_writer_integer(void *writer, long long value, const char *anchor, const char *tag)
{
    return emit_status(writer, fy_emit_scalar_printf(writer, FYSS_PLAIN,
                       optional_symbol(anchor), optional_symbol(tag), "%lld", value));
}

XL_YAML_API int xl_yaml_writer_unsigned(void *writer, unsigned long long value, const char *anchor, const char *tag)
{
    return emit_status(writer, fy_emit_scalar_printf(writer, FYSS_PLAIN,
                       optional_symbol(anchor), optional_symbol(tag), "%llu", value));
}

/* The YAML decimal point is always '.', even for callers using a comma
 * locale. Restore the thread's locale before the first output callback. */
static int format_real(char *text, size_t size, double value, int decimals)
{
    int length = -1;
    int saved_errno = errno;
#ifdef _WIN32
    _locale_t numeric = _create_locale(LC_NUMERIC, "C");
    if (!numeric) return -1;
#else
    locale_t numeric = newlocale(LC_NUMERIC_MASK, "C", (locale_t)0);
    if (!numeric) return -1;
    locale_t previous = uselocale(numeric);
    if (!previous) {
        freelocale(numeric);
        return -1;
    }
#endif
    /* Try increasing significant digit counts until the original binary64
     * is recovered. Fixed-point output instead honors the requested scale. */
    const char *format = decimals < 0 ? "%.*g" : "%.*f";
    for (int digits = decimals < 0 ? 1 : decimals; digits <= DBL_DECIMAL_DIG; ++digits) {
#ifdef _WIN32
        length = _snprintf_l(text, size, format, numeric, digits, value);
#else
        length = snprintf(text, size, format, digits, value);
#endif
        if (length < 0 || (size_t)length >= size) {
            length = -1;
            break;
        }
        if (decimals >= 0) break;
        char *end = NULL;
#ifdef _WIN32
        double parsed = _strtod_l(text, &end, numeric);
#else
        double parsed = strtod(text, &end);
#endif
        if (end == text + length && parsed == value) {
            char *exponent = strchr(text, 'e');
            if (!exponent) break;
            /* Prefer 120.0 to 1.2e+02. Normalize two/three-digit exponents
             * from the different C runtimes for deterministic output. */
            int power = atoi(exponent + 1);
            if (power >= digits && power < 16) {
                digits = power;
                continue;
            }
            char *start = exponent + 2;
            char *significant = start;
            while (*significant == '0' && significant[1]) ++significant;
            memmove(start, significant, strlen(significant) + 1);
            length -= (int)(significant - start);
            break;
        }
        length = -1;
    }
#ifdef _WIN32
    _free_locale(numeric);
#else
    uselocale(previous);
    freelocale(numeric);
#endif
    errno = saved_errno;
    if (length > 0 && decimals < 0 && !strpbrk(text, ".e")) {
        if ((size_t)length + 3 > size) return -1;
        memcpy(text + length, ".0", 3);
        length += 2;
    }
    return length;
}

XL_YAML_API int xl_yaml_writer_real(void *writer, double value, int decimals, const char *anchor, const char *tag)
{
    if (decimals < -1 || decimals > DBL_DECIMAL_DIG) return -3;
    /* One sign, up to 309 integer digits, a point, 17 decimals and NUL. */
    char text[DBL_MAX_10_EXP + DBL_DECIMAL_DIG + 5];
    const char *token = text;
    int length;
    if (!isfinite(value)) {
        const struct fy_emitter_cfg *cfg = fy_emitter_get_cfg(writer);
        unsigned int mode = cfg->flags & FYECF_MODE(FYECF_MODE_MASK);
        if (mode == FYECF_MODE_JSON || mode == FYECF_MODE_JSON_TP ||
            mode == FYECF_MODE_JSON_ONELINE || mode == FYECF_MODE_JSON_COMPACT) return -4;
        token = isnan(value) ? ".nan" : signbit(value) ? "-.inf" : ".inf";
        length = (int)strlen(token);
    } else {
        length = format_real(text, sizeof(text), value, decimals);
        if (length < 0) return -5;
    }
    return xl_yaml_writer_scalar(writer, FYSS_PLAIN, token, (size_t)length, anchor, tag);
}

/* libfyaml uses stack storage when rendering each comment. Reject disallowed
 * control characters and bound the formatted size. */
static int valid_comment(const char *text, size_t size)
{
    if (!text || size > 4096) return 0;
    for (size_t i = 0; i < size; ++i) {
        unsigned char c = (unsigned char)text[i];
        if ((c < 32 && c != '\n' && c != '\t') || c == 127) return 0;
    }
    return 1;
}

XL_YAML_API int xl_yaml_writer_annotated(struct fy_emitter *emitter, int style, const char *text,
                                        size_t length, const char *anchor, const char *tag,
                                        const char *above, size_t above_size, const char *right, size_t right_size)
{
    const struct fy_emitter_cfg *cfg = fy_emitter_get_cfg(emitter);
    if (!cfg || !(cfg->flags & FYECF_OUTPUT_COMMENTS) ||
        (cfg->flags & FYECF_MODE(FYECF_MODE_MASK)) != FYECF_MODE_BLOCK ||
        !valid_comment(above, above_size) || !valid_comment(right, right_size) ||
        (right_size && (memchr(text, '\n', length) || memchr(text, '\r', length)))) return -3;

    struct fy_event *event = fy_emit_event_create(emitter, FYET_SCALAR,
        (enum fy_scalar_style)style, text, length, optional_symbol(anchor), optional_symbol(tag));
    if (!event) return -1;
    /* Each placement is set only once on a fresh, private token. */
    struct fy_token *token = fy_event_get_token(event);
    if (!token || (above_size && fy_token_set_comment(token, fycp_top, above, above_size)) ||
        (right_size && fy_token_set_comment(token, fycp_right, right, right_size))) {
        fy_emit_event_free(emitter, event);
        return -1;
    }
    return emit_event(emitter, event);
}

XL_YAML_API int xl_yaml_writer_mapping(struct fy_emitter *emitter, int style, const char *anchor, const char *tag)
{
    return emit_event(emitter, fy_emit_event_create(emitter, FYET_MAPPING_START,
                      (enum fy_node_style)style, optional_symbol(anchor), optional_symbol(tag)));
}

XL_YAML_API int xl_yaml_writer_sequence(struct fy_emitter *emitter, int style, const char *anchor, const char *tag)
{
    return emit_event(emitter, fy_emit_event_create(emitter, FYET_SEQUENCE_START,
                      (enum fy_node_style)style, optional_symbol(anchor), optional_symbol(tag)));
}

XL_YAML_API int xl_yaml_writer_end_mapping(struct fy_emitter *emitter)
{
    return emit_event(emitter, fy_emit_event_create(emitter, FYET_MAPPING_END));
}

XL_YAML_API int xl_yaml_writer_end_sequence(struct fy_emitter *emitter)
{
    return emit_event(emitter, fy_emit_event_create(emitter, FYET_SEQUENCE_END));
}

XL_YAML_API int xl_yaml_writer_alias(struct fy_emitter *emitter, const char *name)
{
    return emit_status(emitter, fy_emit_eventf(emitter, FYET_ALIAS, name));
}

XL_YAML_API char *xl_yaml_writer_finish(struct fy_emitter *emitter)
{
    if (writer_sink(emitter)) return NULL;
    if (emit_event(emitter, fy_emit_event_create(emitter, FYET_STREAM_END))) return NULL;
    size_t size;
    return fy_emit_to_string_collect(emitter, &size);
}
