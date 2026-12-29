#include "yaml_binding.h"
#include "../include/yaml_tree_abi.h"

#include <libfyaml.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

typedef struct FragmentSource {
    struct FragmentSource *next;
    char bytes[];
} FragmentSource;

/* A copied token retains its fy_input, but that input borrows our bytes.
 * Freeze each batch on first sharing. No document owns another document,
 * even when A imports from B and B subsequently imports from A. */
typedef struct SourceBank {
    atomic_size_t references;
    char *input;
    FragmentSource *fragments;
} SourceBank;

typedef struct SourceLink {
    struct SourceLink *next;
    SourceBank *bank;
} SourceLink;

typedef struct XlYamlDocument {
    SourceLink *shared;
    char *input;
    FragmentSource *fragments;
    struct fy_document *document;
    struct fy_diag *diag;
    struct fy_diag *parse_diag;
    int line;
    int column;
    char error[512];
    bool meta_registered;
} XlYamlDocument;

enum { YAML_INPUT_LIMIT = 16 * 1024 * 1024 };

/* Keep the input alive for libfyaml's borrowed tokens. */
static char *copy_bytes(const char *text, size_t length)
{
    if (length == SIZE_MAX) return NULL;
    char *copy = malloc(length + 1);
    if (!copy) return NULL;
    memcpy(copy, text, length);
    copy[length] = '\0';
    return copy;
}

static void parse_error(XlYamlDocument *result, struct fy_diag *diag,
                        const char *fallback)
{
    void *position = NULL;
    struct fy_diag_error *error;
    while (diag && (error = fy_diag_errors_iterate(diag, &position))) {
        if (error->type < FYET_ERROR || !error->msg) continue;
        result->line = error->line;
        result->column = error->column;
        fallback = error->msg;
        break;
    }
    snprintf(result->error, sizeof(result->error), "%s", fallback);
}

static XlYamlDocument *prepare_document(const char *input, size_t length)
{
    XlYamlDocument *result = calloc(1, sizeof(*result));
    if (!result) return NULL;
    if (length > YAML_INPUT_LIMIT) {
        parse_error(result, NULL, "YAML source exceeds 16 MiB");
        return result;
    }
    if (!input || memchr(input, '\0', length)) {
        parse_error(result, NULL, "YAML source contains an embedded NUL byte");
        return result;
    }
    result->input = copy_bytes(input, length);
    if (!result->input) {
        free(result);
        return NULL;
    }
    return result;
}

static XlYamlDocument *parse_input(XlYamlDocument *result, size_t length, unsigned flags, bool preserve,
                                   int block, size_t *consumed)
{
    if (!result || result->error[0]) return result;
    struct fy_diag *diag = result->diag = fy_diag_create(NULL);
    if (!diag) {
        xl_yaml_close(result);
        return NULL;
    }
    fy_diag_set_collect_errors(diag, true);
    struct fy_parse_cfg config = {
        .flags = FYPCF_QUIET | flags,
        .diag = diag,
    };
    struct fy_parser *parser = fy_parser_create(&config);
    if (!parser) {
        xl_yaml_close(result);
        return NULL;
    }

    if (!fy_parser_set_string(parser, result->input, length)) {
        if (consumed) {
            size_t bytes = 0;
            result->document = xl_yaml_parse_prefix(parser, block, &bytes);
            if (result->document && fy_document_root(result->document) && bytes && bytes <= length &&
                !fy_parser_get_stream_error(parser) && !fy_diag_got_error(diag)) {
                *consumed = bytes;
            } else {
                fy_document_destroy(result->document);
                result->document = NULL;
            }
        } else {
            result->document = fy_parse_load_document(parser);
        }
        if (result->document && !consumed) {
            struct fy_document *extra = fy_parse_load_document(parser);
            if (extra || fy_parser_get_stream_error(parser)) {
                parse_error(result, diag, "Expected exactly one YAML document");
                fy_document_destroy(extra);
                fy_document_destroy(result->document);
                result->document = NULL;
            }
        }
    }
    if (!result->document && !result->error[0]) {
        parse_error(result, diag, "Expected one valid YAML document");
    }
    fy_parser_destroy(parser);
    if (!preserve) fy_diag_reset_error(diag);
    return result;
}

static XlYamlDocument *parse_prepared(XlYamlDocument *result, size_t length, unsigned flags, bool preserve)
{
    return parse_input(result, length, flags, preserve, 0, NULL);
}

XL_YAML_API void xl_yaml_open_prefix(const char *input, size_t length, unsigned flags,
                                     int block, void **result, size_t *bytes)
{
    *bytes = 0;
    *result = NULL;
    if (block != 0 && block != 1) return;
    *result = parse_input(prepare_document(input, length), length, flags, true, block, bytes);
}

#include "yaml_pool.inc"

static void *open_document(const char *input, size_t length, unsigned flags, bool preserve)
{
    return parse_prepared(prepare_document(input, length), length, flags, preserve);
}

XL_YAML_API void *xl_yaml_open_flags(const char *input, size_t length, unsigned flags)
{
    return open_document(input, length, flags, false);
}

XL_YAML_API void *xl_yaml_open_reports(const char *input, size_t length, unsigned flags)
{
    return open_document(input, length, flags, true);
}

XL_YAML_API void xl_yaml_document_diagnostic(void *handle, void *previous, void **cursor, void **diagnostic)
{
    XlYamlDocument *doc = handle;
    *cursor = previous;
    *diagnostic = doc && doc->diag ? fy_diag_errors_iterate(doc->diag, cursor) : NULL;
}

XL_YAML_API void xl_yaml_finish_reports(void *handle)
{
    XlYamlDocument *doc = handle;
    if (doc && doc->diag) fy_diag_reset_error(doc->diag);
}

/* libfyaml owns the formatted buffer for the duration of output_fn only.
 * No xlang callback or borrowed input is stored between writes. */
typedef struct {
    struct fy_diag *diag;
    char *text;
    size_t length;
    bool failed;
    unsigned owners;
    bool rendering;
    char *pending;
    size_t used, capacity;
    bool lost;
} YamlLog;

static void log_capture(struct fy_diag *diag, void *opaque, const char *data, size_t length)
{
    YamlLog *log = opaque;
    (void)diag;
    if (!log->rendering) {
        /* A parser diagnostic can write the location, message, input
         * excerpt and caret separately. Keep those writes in order. */
        if (log->lost || !length) return;
        if (length > INT_MAX - log->used) {
            log->lost = true;
            return;
        }
        size_t needed = log->used + length + 1;
        if (needed > log->capacity) {
            size_t capacity = log->capacity ? log->capacity * 2 : 256;
            if (capacity < needed) capacity = needed;
            char *buffer = malloc(capacity);
            if (!buffer) {
                log->lost = true;
                return;
            }
            if (log->used) memcpy(buffer, log->pending, log->used);
            free(log->pending);
            log->pending = buffer;
            log->capacity = capacity;
        }
        memcpy(log->pending + log->used, data, length);
        log->used += length;
        log->pending[log->used] = 0;
        return;
    }
    /* The pinned fy_diag_printf and fy_diagf each issue a single write. */
    if (log->text || log->failed || !(log->text = copy_bytes(data, length))) {
        log->failed = true;
        return;
    }
    log->length = length;
}

XL_YAML_API void *xl_yaml_log_create(void)
{
    YamlLog *log = calloc(1, sizeof(*log));
    if (!log) return NULL;
    struct fy_diag_cfg cfg;
    fy_diag_cfg_default(&cfg);
    cfg.fp = NULL;
    cfg.output_fn = log_capture;
    cfg.user = log;
    cfg.colorize = false;
    log->owners = 1;
    log->diag = fy_diag_create(&cfg);
    if (!log->diag) {
        free(log);
        return NULL;
    }
    return log;
}

/* A libfyaml reference protects fy_diag itself but not its callback data.
 * Retain the complete owner on behalf of each attached reader or writer. */
XL_YAML_API void *xl_yaml_log_retain(void *opaque)
{
    YamlLog *log = opaque;
    if (!log || log->owners == UINT_MAX) return NULL;
    ++log->owners;
    return log;
}

struct fy_diag *yaml_log_sink(void *opaque)
{
    YamlLog *log = opaque;
    return log ? log->diag : NULL;
}

void *yaml_log_owner(struct fy_diag *diag)
{
    if (!diag) return NULL;
    const struct fy_diag_cfg *cfg = fy_diag_get_cfg(diag);
    return cfg && cfg->output_fn == log_capture ? cfg->user : NULL;
}

XL_YAML_API int xl_yaml_log_take(void *opaque, void **data, size_t *length)
{
    YamlLog *log = opaque;
    *data = NULL;
    *length = 0;
    if (!log) return -1;
    bool failed = log->lost;
    if (failed) {
        free(log->pending);
    } else {
        *data = log->pending;
        *length = log->used;
    }
    log->pending = NULL;
    log->used = log->capacity = 0;
    log->lost = false;
    return failed ? -1 : *data ? 1 : 0;
}

XL_YAML_API void xl_yaml_log_close(void *opaque)
{
    YamlLog *log = opaque;
    if (!log || --log->owners) return;
    fy_diag_destroy(log->diag);
    free(log->pending);
    free(log->text);
    free(log);
}

XL_YAML_API int xl_yaml_log_format(void *opaque, XlYamlLogFormat *result)
{
    YamlLog *log = opaque;
    if (!log || !result) return -2;
    const struct fy_diag_cfg *cfg = fy_diag_get_cfg(log->diag);
    *result = (XlYamlLogFormat){cfg->level, cfg->module_mask, cfg->colorize, cfg->show_source,
        cfg->show_position, cfg->show_type, cfg->show_module, cfg->source_width, cfg->position_width,
        cfg->type_width, cfg->module_width};
    return 0;
}

static bool log_width_valid(int width)
{
    return width >= -256 && width <= 256;
}

XL_YAML_API int xl_yaml_log_configure(void *opaque, XlYamlLogFormat format)
{
    YamlLog *log = opaque;
    if (!log || (unsigned)format.level >= FYET_MAX || format.moduleMask >= (1U << FYEM_MAX) ||
        (unsigned)format.colorize > 1 || (unsigned)format.showSource > 1 ||
        (unsigned)format.showPosition > 1 || (unsigned)format.showType > 1 ||
        (unsigned)format.showModule > 1 || !log_width_valid(format.sourceWidth) ||
        !log_width_valid(format.positionWidth) || !log_width_valid(format.typeWidth) ||
        !log_width_valid(format.moduleWidth)) return -2;
    struct fy_diag_cfg cfg = *fy_diag_get_cfg(log->diag);
    cfg.level = format.level;
    cfg.module_mask = format.moduleMask;
    cfg.colorize = format.colorize;
    cfg.show_source = format.showSource;
    cfg.show_position = format.showPosition;
    cfg.show_type = format.showType;
    cfg.show_module = format.showModule;
    cfg.source_width = format.sourceWidth;
    cfg.position_width = format.positionWidth;
    cfg.type_width = format.typeWidth;
    cfg.module_width = format.moduleWidth;
    fy_diag_set_cfg(log->diag, &cfg);
    return 0;
}

XL_YAML_API int xl_yaml_log_level(void *opaque, int level)
{
    YamlLog *log = opaque;
    if (!log || (unsigned)level >= FYET_MAX) return -2;
    fy_diag_set_level(log->diag, level);
    return 0;
}

XL_YAML_API void xl_yaml_log_color(void *opaque, int color)
{
    YamlLog *log = opaque;
    if (log) fy_diag_set_colorize(log->diag, color != 0);
}

XL_YAML_API int xl_yaml_log_error(void *opaque)
{
    YamlLog *log = opaque;
    return log && fy_diag_got_error(log->diag);
}

XL_YAML_API void xl_yaml_log_set_error(void *opaque, int error)
{
    YamlLog *log = opaque;
    if (log) fy_diag_set_error(log->diag, error != 0);
}

XL_YAML_API void xl_yaml_log_reset(void *opaque)
{
    YamlLog *log = opaque;
    if (log) fy_diag_reset_error(log->diag);
}

XL_YAML_API int xl_yaml_log_write(void *opaque, const char *text, size_t size, int severity, int module,
                                  int line, int column, const char *source, int source_line, const char *function,
                                  void **data, size_t *length)
{
    YamlLog *log = opaque;
    *data = NULL;
    *length = 0;
    if (!log || !text || size > 4096 || memchr(text, 0, size) ||
        severity < -1 || severity >= FYET_MAX || (unsigned)module >= FYEM_MAX ||
        line < -1 || column < -1 || (line == -1) != (column == -1) ||
        !source || !function || source_line < 0 || strlen(source) > 1024 || strlen(function) > 256)
        return -2;
    struct fy_diag_ctx context = {
        .level = severity == -1 ? FYET_DEBUG : (enum fy_error_type)severity,
        .module = module, .source_file = source, .source_func = function, .source_line = source_line,
        .line = line, .column = column
    };
    log->failed = false;
    log->length = 0;
    /* The SDK returns a different count for formatted calls. The callback
     * supplies the actual length, including trailing newlines and escapes. */
    log->rendering = true;
    int rc = severity == -1 ? fy_diag_printf(log->diag, "%.*s", (int)size, text)
                            : fy_diagf(log->diag, &context, "%.*s", (int)size, text);
    log->rendering = false;
    if (rc < 0 || log->failed) {
        free(log->text);
        log->text = NULL;
        return -1;
    }
    if (!log->text) return 0;
    *data = log->text;
    *length = log->length;
    log->text = NULL;
    return 1;
}

XL_YAML_API const char *xl_yaml_diag_name(int module, int value)
{
    if (value < 0 || value >= (module ? (int)FYEM_MAX : (int)FYET_MAX)) return NULL;
    // 0.9.6 declares FYEM_REFLECTION but its name table stops at FYEM_ENCODE.
    if (module && value == FYEM_REFLECTION) return "reflection";
    return module ? fy_error_module_to_string((enum fy_error_module)value)
                  : fy_error_type_to_string((enum fy_error_type)value);
}

XL_YAML_API int xl_yaml_diag_number(int module, const char *text, size_t length)
{
    int invalid = module ? (int)FYEM_MAX : (int)FYET_MAX;
    if (!text || !length || memchr(text, 0, length)) return invalid;
    if (!module && *text >= '0' && *text <= '9') {
        // The SDK accepts a decimal prefix. Bound the conversion before
        // the next multiplication, including strings of leading zeroes.
        int n = 0;
        for (size_t i = 0; i < length && text[i] >= '0' && text[i] <= '9'; ++i) {
            n = n * 10 + text[i] - '0';
            if (n >= FYET_MAX) return invalid;
        }
        return n;
    }
    for (int i = 0; i < invalid; ++i) {
        const char *name = xl_yaml_diag_name(module, i);
        if (!name || strlen(name) != length || memcmp(name, text, length)) continue;
        if (module && i == FYEM_REFLECTION) return i;
        return module ? (int)fy_string_to_error_module(name) : (int)fy_string_to_error_type(name);
    }
    return invalid;
}

typedef struct {
    XlYamlDiagnosticOutput output;
    void *user;
    int status;
} DiagnosticSink;

static void diagnostic_output(struct fy_diag *diag, void *opaque, const char *data, size_t length)
{
    DiagnosticSink *sink = opaque;
    (void)diag;
    if (sink->status > 0 && length) sink->status = sink->output(data, length, sink->user);
}

/* The SDK formats reports on the stack. Keep percent signs literal and
 * limit both user-supplied strings before entering either reporting path. */
static bool report_arguments(int severity, const char *message, size_t size,
                             const char *filename, size_t length, int line, int column)
{
    return severity >= 0 && severity < FYET_MAX && message && size && size <= 4096 &&
           !memchr(message, 0, size) && length <= 1024 &&
           (length ? filename && !memchr(filename, 0, length) && line > 0 && column > 0
                   : !line && !column);
}

/* Isolate an application diagnostic from the document's parse and edit
 * diagnostics. The node report is synchronous and never calls xlang. */
XL_YAML_API int xl_yaml_node_diagnostic(struct fy_node *node, int severity,
                                        const char *message, size_t size, const char *filename,
                                        size_t length, int line, int column, void **owner, void **record)
{
    *owner = NULL;
    *record = NULL;
    if (!node || !report_arguments(severity, message, size, filename, length, line, column)) return -2;

    struct fy_document *tree = fy_node_document(node);
    struct fy_diag *previous = fy_document_get_diag(tree);
    if (!previous) return -1;
    struct fy_diag *capture = fy_diag_create(NULL);
    if (!capture) {
        fy_diag_unref(previous);
        return -1;
    }
    fy_diag_set_collect_errors(capture, true);
    if (!fy_diag_get_collect_errors(capture) || fy_document_set_diag(tree, capture)) {
        fy_diag_unref(previous);
        fy_diag_destroy(capture);
        return -1;
    }
    if (length) {
        char file[1025];
        memcpy(file, filename, length);
        file[length] = '\0';
        fy_node_override_report(node, severity, file, line, column, "%.*s", (int)size, message);
    } else {
        fy_node_report(node, severity, "%.*s", (int)size, message);
    }
    /* In 0.9.6, restoring a non-null reference is allocation-free. */
    fy_document_set_diag(tree, previous);
    fy_diag_unref(previous);

    void *cursor = NULL;
    *record = fy_diag_errors_iterate(capture, &cursor);
    if (!*record) {
        fy_diag_destroy(capture);
        return -1;
    }
    *owner = capture;
    return 0;
}

XL_YAML_API void xl_yaml_diagnostic_close(void *owner)
{
    fy_diag_destroy(owner);
}

XL_YAML_API int xl_yaml_node_report(struct fy_node *node, int severity, const char *message, size_t size,
                                    const char *filename, size_t length, int line, int column, int color,
                                    XlYamlDiagnosticOutput output, void *user)
{
    if (!node) return -2;
    return xl_yaml_diagnostic(node, NULL, NULL, 0, severity, message, size, filename, length,
                              line, column, color, output, user);
}

/* Exactly one source is present. Reports on an event take their own
 * reference. Token reports consume the scanner's reference in 0.9.6. */
int xl_yaml_diagnostic(struct fy_node *node, struct fy_token **scanned, struct fy_event *event, int part,
                       int severity, const char *message, size_t size, const char *filename, size_t length,
                       int line, int column, int color, XlYamlDiagnosticOutput output, void *user)
{
    if (!output || !report_arguments(severity, message, size, filename, length, line, column)) return -2;
    struct fy_token *token = NULL;
    if (event) {
        switch (part) {
        case FYEP_VALUE: token = fy_event_get_token(event); break;
        case FYEP_ANCHOR: token = fy_event_get_anchor_token(event); break;
        case FYEP_TAG: token = fy_event_get_tag_token(event); break;
        default: return -2;
        }
    } else if (scanned) {
        token = *scanned;
    }
    if (!node && (!token || !fy_token_start_mark(token) || !fy_token_end_mark(token))) return -3;
    DiagnosticSink sink = {output, user, 1};
    struct fy_diag_cfg cfg;
    fy_diag_cfg_default(&cfg);
    cfg.fp = NULL;
    cfg.output_fn = diagnostic_output;
    cfg.user = &sink;
    cfg.level = FYET_DEBUG;
    cfg.colorize = color != 0;
    struct fy_diag *diag = fy_diag_create(&cfg);
    if (!diag) return -1;
    if (scanned) *scanned = NULL;
    if (event) {
        fy_diag_event_report(diag, event, part, severity, "%.*s", (int)size, message);
    } else if (length) {
        char file[1025];
        memcpy(file, filename, length);
        file[length] = '\0';
        if (scanned)
            fy_diag_token_override_report(diag, token, severity, file, line, column, "%.*s", (int)size, message);
        else
            fy_diag_node_override_report(diag, node, severity, file, line, column, "%.*s", (int)size, message);
    } else if (scanned) {
        fy_diag_token_report(diag, token, severity, "%.*s", (int)size, message);
    } else {
        fy_diag_node_report(diag, node, severity, "%.*s", (int)size, message);
    }
    fy_diag_destroy(diag);
    return sink.status;
}

void *xl_yaml_open(const char *input, size_t length)
{
    return xl_yaml_open_flags(input, length, FYPCF_DEFAULT_VERSION_1_2);
}

XL_YAML_API struct fy_document *xl_yaml_tree(void *handle)
{
    return handle ? ((XlYamlDocument *)handle)->document : NULL;
}

static bool pointer_index(const char *data, size_t length, int *index)
{
    if (!length || (length > 1 && *data == '0')) return false;
    int value = 0;
    for (size_t i = 0; i < length; ++i) {
        int digit = data[i] - '0';
        if (digit < 0 || digit > 9 || value > (INT_MAX - digit) / 10) return false;
        value = value * 10 + digit;
    }
    *index = value;
    return true;
}

/* Node identity matters when a sequence contains several equal values. */
static int pointer_position(struct fy_node *sequence, struct fy_node *node)
{
    void *cursor = NULL;
    struct fy_node *item;
    int position = 0;
    while ((item = fy_node_sequence_iterate(sequence, &cursor))) {
        if (item == node) return position;
        if (position == INT_MAX) break;
        ++position;
    }
    return -1;
}

static bool pointer_number(const char **cursor, const char *end, int *value)
{
    const char *start = *cursor;
    while (*cursor != end && **cursor >= '0' && **cursor <= '9') ++*cursor;
    return pointer_index(start, (size_t)(*cursor - start), value);
}

/* Resolve the common origin for a relative node lookup or a trailing '#'.
 * Never pass a negative subscript to libfyaml: it indexes from the end. */
static struct fy_node *pointer_origin(struct fy_node *node, const char **cursor, const char *end)
{
    int levels, distance;
    if (!pointer_number(cursor, end, &levels)) return NULL;
    while (node && levels > 0) {
        node = fy_node_get_parent(node);
        --levels;
    }
    if (!node || *cursor == end || (**cursor != '+' && **cursor != '-')) return node;
    bool forward = **cursor == '+';
    ++*cursor;
    if (!pointer_number(cursor, end, &distance) || distance == 0) return NULL;
    struct fy_node *sequence = fy_node_get_parent(node);
    if (!sequence || !fy_node_is_sequence(sequence)) return NULL;
    int position = pointer_position(sequence, node);
    if (position < 0 || (forward ? distance > INT_MAX - position : distance > position)) return NULL;
    return fy_node_sequence_get_by_index(sequence, forward ? position + distance : position - distance);
}

/* 1 for a copied key or a sequence position, 0 for no match, -1 for a
 * failed copy. The result does not retain a document or a native node. */
XL_YAML_API int xl_yaml_pointer_location(struct fy_node *node, const char *path, size_t length,
                                        void **key, size_t *size, int *index)
{
    *key = NULL;
    *size = 0;
    *index = -1;
    if (!node || !path || length < 2 || length > PTRDIFF_MAX || path[length - 1] != '#') return 0;
    const char *end = path + length - 1;
    node = pointer_origin(node, &path, end);
    if (!node || path != end) return 0;
    struct fy_node *parent = fy_node_get_parent(node);
    if (!parent) return 0;
    if (fy_node_is_sequence(parent)) {
        *index = pointer_position(parent, node);
        return *index >= 0;
    }
    if (!fy_node_is_mapping(parent)) return 0;
    void *cursor = NULL;
    struct fy_node_pair *pair;
    while ((pair = fy_node_mapping_iterate(parent, &cursor))) {
        if (fy_node_pair_value(pair) != node) continue;
        struct fy_node *name = fy_node_pair_key(pair);
        if (!name || !fy_node_is_scalar(name) || fy_node_is_alias(name) || fy_node_is_null(name)) return 0;
        size_t n = 0;
        const char *data = fy_node_get_scalar(name, &n);
        if (!data || !(*key = copy_bytes(data, n))) return -1;
        *size = n;
        return 1;
    }
    return 0;
}

/* In 0.9.6 an array index consumes the next slash before recursion, but
 * the recursive JSON lookup requires that slash. Walk each segment once.
 * Node.find still exposes fy_node_by_path with its exact native flags. */
XL_YAML_API struct fy_node *xl_yaml_json_pointer(struct fy_node *node, const char *path, size_t length,
                                                bool relative, bool uri_encoded)
{
    if (!node || !path || length > PTRDIFF_MAX) return NULL;
    unsigned flags = FYNWF_PTR_JSON | (uri_encoded ? FYNWF_URI_ENCODED : 0);
    const char *end = path + length;
    int index;
    if (relative) node = pointer_origin(node, &path, end);
    while (node && path != end) {
        if (*path != '/') return NULL;
        const char *slash = memchr(path + 1, '/', (size_t)(end - path - 1));
        const char *limit = slash ? slash : end;
        if (fy_node_is_sequence(node)) {
            if (!pointer_index(path + 1, (size_t)(limit - path - 1), &index)) return NULL;
            node = fy_node_sequence_get_by_index(node, index);
        } else if (fy_node_is_mapping(node)) {
            node = fy_node_by_path(node, path, (size_t)(limit - path), flags);
        } else {
            return NULL;
        }
        path = limit;
    }
    return node;
}

XL_YAML_API void *xl_yaml_expression_document(struct XlYamlExpression *expression)
{
    XlYamlDocument *document = calloc(1, sizeof(*document));
    if (!document) return NULL;
    document->diag = fy_diag_create(NULL);
    if (!document->diag) goto fail;
    fy_diag_set_collect_errors(document->diag, true);
    document->document = fy_path_expr_to_document(xl_yaml_expression_value(expression));
    if (!document->document || fy_document_set_diag(document->document, document->diag)) goto fail;
    return document;
fail:
    xl_yaml_close(document);
    return NULL;
}

static void free_sources(char *input, FragmentSource *head)
{
    free(input);
    while (head) {
        FragmentSource *next = head->next;
        free(head);
        head = next;
    }
}

static int share_sources(XlYamlDocument *target, XlYamlDocument *source)
{
    if (source->input || source->fragments) {
        SourceLink *link = malloc(sizeof(*link));
        if (!link) return -1;
        SourceBank *bank = malloc(sizeof(*bank));
        if (!bank) {
            free(link);
            return -1;
        }
        atomic_init(&bank->references, 1);
        bank->input = source->input;
        bank->fragments = source->fragments;
        source->input = NULL;
        source->fragments = NULL;
        *link = (SourceLink){source->shared, bank};
        source->shared = link;
    }
    SourceLink *existing = target->shared;
    for (SourceLink *item = source->shared; item; item = item->next) {
        SourceLink *old = existing;
        while (old && old->bank != item->bank) old = old->next;
        if (old) continue;
        SourceLink *copy = malloc(sizeof(*copy));
        if (!copy) return -1;
        atomic_fetch_add_explicit(&item->bank->references, 1, memory_order_relaxed);
        *copy = (SourceLink){target->shared, item->bank};
        target->shared = copy;
    }
    return 0;
}

XL_YAML_API struct fy_document_iterator *xl_yaml_events(struct fy_document *doc,
                                                       struct fy_node *root, int scope)
{
    if (scope == FYDICF_WANT_STREAM_DOCUMENT_BODY_EVENTS) {
        if (root) return fy_document_iterator_create_on_node(root);
        return fy_document_iterator_create_on_document(doc);
    }
    if (scope != FYDICF_WANT_BODY_EVENTS && scope != FYDICF_WANT_DOCUMENT_BODY_EVENTS)
        return NULL;
    struct fy_document_iterator_cfg cfg = {0};
    cfg.flags = (enum fy_document_iterator_cfg_flags)scope;
    cfg.fyd = doc;
    cfg.iterate_root = root ? root : fy_document_root(doc);
    return fy_document_iterator_create_cfg(&cfg);
}

XL_YAML_API void xl_yaml_drop_event(struct fy_document_iterator *walk, void *event)
{
    fy_document_iterator_event_free(walk, (struct fy_event *)event);
}

void *xl_yaml_source_bank(char *source)
{
    XlYamlDocument *bank = calloc(1, sizeof(*bank));
    if (bank) bank->input = source;
    return bank;
}

void *xl_yaml_receive_tree(struct fy_document *tree, void *bank)
{
    if (!tree) return NULL;
    XlYamlDocument *result = calloc(1, sizeof(*result));
    if (!result) {
        fy_document_destroy(tree);
        return NULL;
    }
    result->document = tree;
    /* set_diag changes the live diagnostic, not the original parse_cfg.
     * Keep both references valid when the reader goes away before the tree. */
    result->parse_diag = fy_diag_ref(fy_document_get_cfg(tree)->diag);
    result->diag = fy_diag_create(NULL);
    if (!result->diag || fy_document_set_diag(tree, result->diag) ||
        (bank && share_sources(result, bank))) {
        xl_yaml_close(result);
        return NULL;
    }
    fy_diag_set_collect_errors(result->diag, true);
    return result;
}

/* The owner has checked the whole family and will close the root next.
 * Each input, diagnostic and source bank stays live until its own close.
 * If attachment is refused, leave the tree owned by its original wrapper. */
void xl_yaml_close_with(void *parent, void *child)
{
    XlYamlDocument *root = parent, *item = child;
    if (root && item && root != item && root->document && item->document &&
        fy_document_set_parent(root->document, item->document) == 0)
        item->document = NULL;
}

void xl_yaml_close(void *handle)
{
    XlYamlDocument *document = handle;
    if (!document) return;
    fy_document_destroy(document->document);
    fy_diag_destroy(document->diag);
    fy_diag_unref(document->parse_diag);
    free_sources(document->input, document->fragments);
    while (document->shared) {
        SourceLink *link = document->shared;
        document->shared = link->next;
        SourceBank *bank = link->bank;
        if (atomic_fetch_sub_explicit(&bank->references, 1, memory_order_acq_rel) == 1) {
            free_sources(bank->input, bank->fragments);
            free(bank);
        }
        free(link);
    }
    free(document);
}

int xl_yaml_valid(void *handle)
{
    XlYamlDocument *document = handle;
    return document && document->document;
}

const char *xl_yaml_error(void *handle)
{
    XlYamlDocument *document = handle;
    return document ? document->error : "Unable to allocate YAML document";
}

int xl_yaml_error_line(void *handle)
{
    XlYamlDocument *document = handle;
    return document ? document->line : 0;
}

int xl_yaml_error_column(void *handle)
{
    XlYamlDocument *document = handle;
    return document ? document->column : 0;
}

struct fy_node *xl_yaml_node(void *handle, const char *path, size_t length)
{
    XlYamlDocument *document = handle;
    if (!xl_yaml_valid(document) || (length && !path)) return NULL;
    struct fy_node *root = fy_document_root(document->document);
    return length && root ? fy_node_by_path(root, path, length, FYNWF_DONT_FOLLOW) : root;
}

int xl_yaml_kind(struct fy_node *node)
{
    if (!node) return -1;
    if (fy_node_is_alias(node)) return 3;
    return fy_node_get_type(node);
}

int xl_yaml_count(struct fy_node *node)
{
    if (fy_node_is_mapping(node)) return fy_node_mapping_item_count(node);
    if (fy_node_is_sequence(node)) return fy_node_sequence_item_count(node);
    return -1;
}

size_t xl_yaml_scalar_length(struct fy_node *node)
{
    return fy_node_get_scalar_length(node);
}

void *xl_yaml_copy_scalar(struct fy_node *node)
{
    size_t length = 0;
    const char *scalar = fy_node_get_scalar(node, &length);
    return scalar ? copy_bytes(scalar, length) : NULL;
}

int xl_yaml_lookup_scalar(struct fy_node *mapping, const char *key, size_t key_length,
                          void **data, size_t *length)
{
    size_t size = 0;
    *data = NULL;
    *length = 0;
    if (!mapping || !key || key_length == SIZE_MAX) return -1;
    const char *text = fy_node_mapping_lookup_scalar_by_simple_key(mapping, &size, key, key_length);
    if (!text) return 0;
    if (size == SIZE_MAX) return -1;
    void *copy = copy_bytes(text, size);
    if (!copy) return -1;
    *data = copy;
    *length = size;
    return 1;
}

void *xl_yaml_emit(void *handle)
{
    XlYamlDocument *document = handle;
    if (!xl_yaml_valid(document)) return NULL;
    return fy_emit_document_to_string(document->document, FYECF_DEFAULT);
}

void xl_yaml_free(void *output)
{
    free(output);
}

XL_YAML_API void *xl_yaml_empty(void)
{
    XlYamlDocument *document = calloc(1, sizeof(*document));
    if (!document) return NULL;
    document->diag = fy_diag_create(NULL);
    if (document->diag) {
        fy_diag_set_collect_errors(document->diag, true);
        struct fy_parse_cfg config = {
            .flags = FYPCF_QUIET | FYPCF_DEFAULT_VERSION_1_2,
            .diag = document->diag,
        };
        document->document = fy_document_create(&config);
    }
    if (document->document) return document;
    xl_yaml_close(document);
    return NULL;
}

static FragmentSource *copy_source(const char *text, size_t length)
{
    if (!text || length > SIZE_MAX - sizeof(FragmentSource) - 1 || memchr(text, 0, length))
        return NULL;
    FragmentSource *source = malloc(sizeof(*source) + length + 1);
    if (!source) return NULL;
    memcpy(source->bytes, text, length);
    source->bytes[length] = '\0';
    return source;
}

static void retain_source(XlYamlDocument *document, FragmentSource *source)
{
    source->next = document->fragments;
    document->fragments = source;
}

static struct fy_node *build_fragment(XlYamlDocument *document, const char *text, size_t length,
                                     FragmentSource **retained)
{
    *retained = NULL;
    FragmentSource *source = copy_source(text, length);
    if (!source) return NULL;
    struct fy_node *node = fy_node_build_from_string(document->document, source->bytes, length);
    if (node) {
        *retained = source;
    } else {
        parse_error(document, document->diag, "Invalid YAML fragment");
        fy_diag_reset_error(document->diag);
        free(source);
    }
    return node;
}

static int finish_edit(XlYamlDocument *document, struct fy_node *node, FragmentSource *source, int status)
{
    if (status == 0) {
        if (source) retain_source(document, source);
    } else {
        fy_node_free(node);
        fy_diag_reset_error(document->diag);
        free(source);
    }
    return status;
}

XL_YAML_API int xl_yaml_replace_root(XlYamlDocument *document, const char *text, size_t length)
{
    if (!xl_yaml_valid(document)) return -1;
    FragmentSource *source;
    struct fy_node *node = build_fragment(document, text, length, &source);
    if (!node) return -1;
    return finish_edit(document, node, source, fy_document_set_root(document->document, node));
}

/* Build owned nodes from data, without interpreting either the value or
 * the key as a YAML fragment. Quoting keeps strings such as "null" textual. */
static struct fy_node *text_node(struct fy_document *doc, const char *text, size_t length)
{
    if (!text || length > YAML_INPUT_LIMIT || memchr(text, 0, length)) return NULL;
    struct fy_node *node = fy_node_create_scalar_copy(doc, text, length);
    if (!node) return NULL;
    size_t size = 0;
    const char *data = fy_node_get_scalar(node, &size);
    if (data && size == length && !memcmp(text, data, size) &&
        fy_node_set_style(node, FYNS_DOUBLE_QUOTED) == FYNS_DOUBLE_QUOTED) return node;
    fy_node_free(node);
    return NULL;
}

/* The SDK calls the destructor on replacement, clearing, unregistering
 * and node destruction. It never needs an xlang object or a document
 * wrapper address (commit_copy swaps the wrappers). */
typedef struct NodeMetadata {
    size_t length;
    char bytes[];
} NodeMetadata;

static void release_metadata(struct fy_node *node, void *payload, void *user)
{
    (void)node;
    (void)user;
    free(payload);
}

XL_YAML_API int xl_yaml_set_metadata(void *handle, struct fy_node *node, const char *text, size_t length)
{
    XlYamlDocument *owner = handle;
    if (!xl_yaml_valid(owner) || !node || fy_node_document(node) != owner->document ||
        length > YAML_INPUT_LIMIT || (length && !text)) return -1;
    NodeMetadata *item = malloc(sizeof(*item) + length);
    if (!item) return -2;
    item->length = length;
    if (length) memcpy(item->bytes, text, length);
    if (!owner->meta_registered) {
        if (fy_document_register_meta(owner->document, release_metadata, NULL)) goto fail;
        owner->meta_registered = true;
    }
    if (!fy_node_set_meta(node, item)) return 0;
fail:
    free(item);
    return -2;
}

XL_YAML_API int xl_yaml_metadata_length(struct fy_node *node)
{
    NodeMetadata *item = fy_node_get_meta(node);
    return item ? (int)item->length : -1;
}

XL_YAML_API void *xl_yaml_copy_metadata(struct fy_node *node)
{
    NodeMetadata *item = fy_node_get_meta(node);
    return item ? copy_bytes(item->bytes, item->length) : NULL;
}

XL_YAML_API void xl_yaml_clear_metadata(void *handle)
{
    XlYamlDocument *owner = handle;
    if (!xl_yaml_valid(owner) || !owner->meta_registered) return;
    fy_document_unregister_meta(owner->document);
    owner->meta_registered = false;
}

enum { YAML_ALIAS = 3 };

/* Aliases are emitted verbatim. Reject blanks, controls and flow delimiters
 * which would terminate the token or introduce another node on reparse. */
static bool alias_name(const char *data, size_t size)
{
    if (!data || !size || size > YAML_INPUT_LIMIT || data[0] == '*') return false;
    for (size_t i = 0; i < size; ++i) {
        unsigned char c = (unsigned char)data[i];
        if (c <= 0x20 || c == 0x7f || strchr("[]{},", c)) return false;
    }
    return true;
}

/* A reference descriptor must not keep either the temporary SDK node or
 * a loan from its source document. Check the generated spelling as well:
 * a path containing '/' can refer to a different anchor or subtree. */
XL_YAML_API void *xl_yaml_reference_name(struct fy_node *target, struct fy_node *base)
{
    if (!target || (base && fy_node_document(base) != fy_node_document(target))) return NULL;
    struct fy_node *alias = base ? fy_node_create_relative_reference(base, target)
                                 : fy_node_create_reference(target);
    if (!alias) return NULL;
    size_t size = 0;
    const char *data = fy_node_get_scalar(alias, &size);
    char *result = alias_name(data, size) && fy_node_dereference(alias) == target
                 ? copy_bytes(data, size) : NULL;
    fy_node_free(alias);
    return result;
}

static bool contains_node(struct fy_node *parent, struct fy_node *node)
{
    for (; node; node = fy_node_get_document_parent(node))
        if (node == parent) return true;
    return false;
}

/* The target must precede the new alias in serialization order. 'before'
 * is the first item/key displaced or replaced, NULL means append. */
static bool precedes_alias(struct fy_node *target, struct fy_node *parent, struct fy_node *before)
{
    if (!target || !parent || contains_node(target, parent)) return false;
    if (!before && contains_node(parent, target)) return true;
    struct fy_node *stop = before ? before : parent;
    struct fy_document_iterator *it = fy_document_iterator_create();
    if (!it) return false;
    fy_document_iterator_node_start(it, fy_document_root(fy_node_document(parent)));
    struct fy_node *node;
    bool found = false;
    while ((node = fy_document_iterator_node_next(it)) != NULL) {
        if (node == stop) break;
        if (node == target) found = true;
    }
    fy_document_iterator_destroy(it);
    return found && node == stop;
}

static struct fy_node *value_node(struct fy_document *doc, int kind, const char *text, size_t length,
                                  struct fy_node *parent, struct fy_node *before)
{
    switch (kind) {
    case FYNT_SCALAR: return text_node(doc, text, length);
    case FYNT_SEQUENCE: return fy_node_create_sequence(doc);
    case FYNT_MAPPING: return fy_node_create_mapping(doc);
    case YAML_ALIAS: {
        if (!parent || !alias_name(text, length)) return NULL;
        struct fy_node *node = fy_node_create_alias_copy(doc, text, length);
        if (!node) return NULL;
        if (precedes_alias(fy_node_dereference(node), parent, before)) return node;
        fy_node_free(node);
        return NULL;
    }
    default: return NULL;
    }
}

XL_YAML_API int xl_yaml_root_value(void *handle, int kind, const char *text, size_t length)
{
    XlYamlDocument *owner = handle;
    if (!xl_yaml_valid(owner)) return -1;
    struct fy_node *node = value_node(owner->document, kind, text, length, NULL, NULL);
    if (!node) return -1;
    int rc = fy_document_set_root(owner->document, node);
    if (rc) fy_node_free(node);
    return rc;
}

XL_YAML_API int xl_yaml_sequence_value(void *handle, struct fy_node *sequence, int index,
                                       int kind, const char *text, size_t length)
{
    XlYamlDocument *owner = handle;
    if (!xl_yaml_valid(owner) || !fy_node_is_sequence(sequence) ||
        fy_node_document(sequence) != owner->document) return -1;
    int count = fy_node_sequence_item_count(sequence);
    if (index == -1) index = count;
    if (index < 0 || index > count) return -1;
    struct fy_node *node = value_node(owner->document, kind, text, length, sequence,
                                      kind == YAML_ALIAS && index < count ? fy_node_sequence_get_by_index(sequence, index) : NULL);
    if (!node) return -1;
    int rc;
    if (index == count) rc = fy_node_sequence_append(sequence, node);
    else if (!index) rc = fy_node_sequence_prepend(sequence, node);
    else rc = fy_node_sequence_insert_after(sequence, fy_node_sequence_get_by_index(sequence, index - 1), node);
    if (rc) fy_node_free(node);
    return rc;
}

enum { YAML_FRAGMENT = -1 };
static int replace_pair(XlYamlDocument *document, struct fy_node *mapping, struct fy_node_pair *pair,
                        int kind, const char *text, size_t length);

static int mapping_value(void *handle, struct fy_node *mapping, const char *key, size_t key_length,
                         int kind, const char *text, size_t length, bool first, bool replace)
{
    XlYamlDocument *owner = handle;
    if (!xl_yaml_valid(owner) || !fy_node_is_mapping(mapping) ||
        fy_node_document(mapping) != owner->document) return -1;
    struct fy_node *name = text_node(owner->document, key, key_length);
    if (!name) return -1;
    struct fy_node_pair *pair = fy_node_mapping_lookup_pair(mapping, name);
    if (pair) {
        fy_node_free(name);
        if (!replace) return -2;
        if (kind == YAML_FRAGMENT) return -1;
        return replace_pair(owner, mapping, pair, kind, text, length);
    }
    void *pos = NULL;
    struct fy_node_pair *head = first && kind == YAML_ALIAS ? fy_node_mapping_iterate(mapping, &pos) : NULL;
    struct fy_node *value = value_node(owner->document, kind, text, length, mapping,
                                       head ? fy_node_pair_key(head) : NULL);
    if (!value) {
        fy_node_free(name);
        return -1;
    }
    int rc = first ? fy_node_mapping_prepend(mapping, name, value) : fy_node_mapping_append(mapping, name, value);
    if (rc) {
        fy_node_free(name);
        fy_node_free(value);
    }
    return rc;
}

XL_YAML_API int xl_yaml_mapping_value(void *handle, struct fy_node *mapping, const char *key, size_t key_length,
                                      int kind, const char *text, size_t length, int first)
{
    return mapping_value(handle, mapping, key, key_length, kind, text, length, first != 0, false);
}

XL_YAML_API int xl_yaml_mapping_put(void *handle, struct fy_node *mapping, const char *key, size_t key_length,
                                    int kind, const char *text, size_t length)
{
    return mapping_value(handle, mapping, key, key_length, kind, text, length, false, true);
}

XL_YAML_API int xl_yaml_sequence_insert(void *handle, struct fy_node *sequence, int index,
                                      const char *text, size_t length)
{
    XlYamlDocument *document = handle;
    if (!xl_yaml_valid(document) || !fy_node_is_sequence(sequence)) return -1;
    int count = fy_node_sequence_item_count(sequence);
    if (index < 0 || index > count) return -1;
    FragmentSource *source;
    struct fy_node *node = build_fragment(document, text, length, &source);
    if (!node) return -1;
    int status = index == count ? fy_node_sequence_append(sequence, node) :
                 fy_node_sequence_insert_before(sequence, fy_node_sequence_get_by_index(sequence, index), node);
    return finish_edit(document, node, source, status);
}

XL_YAML_API int xl_yaml_sequence_remove(struct fy_node *sequence, int index)
{
    if (!fy_node_is_sequence(sequence) || index < 0) return -1;
    struct fy_node *node = fy_node_sequence_get_by_index(sequence, index);
    if (!node) return 0;
    struct fy_node *removed = fy_node_sequence_remove(sequence, node);
    if (!removed) return -1;
    fy_node_free(removed);
    return 1;
}

XL_YAML_API int xl_yaml_mapping_set(void *handle, struct fy_node *mapping,
                                  const char *key_text, size_t key_length, const char *value_text, size_t value_length)
{
    XlYamlDocument *document = handle;
    if (!xl_yaml_valid(document) || !fy_node_is_mapping(mapping) ||
        fy_node_document(mapping) != document->document) return -1;
    FragmentSource *key_source;
    struct fy_node *key = build_fragment(document, key_text, key_length, &key_source);
    if (!key) return -1;
    struct fy_node_pair *pair = fy_node_mapping_lookup_pair(mapping, key);
    if (pair) {
        finish_edit(document, key, key_source, -1);
        return replace_pair(document, mapping, pair, YAML_FRAGMENT, value_text, value_length);
    }
    FragmentSource *value_source;
    struct fy_node *value = build_fragment(document, value_text, value_length, &value_source);
    if (!value) return finish_edit(document, key, key_source, -1);
    int status = fy_node_mapping_append(mapping, key, value);
    finish_edit(document, key, key_source, status);
    return finish_edit(document, value, value_source, status);
}

XL_YAML_API int xl_yaml_mapping_remove(void *handle, struct fy_node *mapping,
                                     const char *text, size_t length)
{
    XlYamlDocument *document = handle;
    if (!xl_yaml_valid(document) || !fy_node_is_mapping(mapping)) return -1;
    FragmentSource *source;
    struct fy_node *key = build_fragment(document, text, length, &source);
    if (!key) return -1;
    bool found = fy_node_mapping_lookup_pair(mapping, key) != NULL;
    if (found) fy_node_free(fy_node_mapping_remove_by_key(mapping, key));
    finish_edit(document, key, source, -1);
    return found;
}

XL_YAML_API int xl_yaml_node_style(struct fy_node *node)
{
    return fy_node_get_style(node);
}

XL_YAML_API void *xl_yaml_node_tag(struct fy_node *node)
{
    size_t size = 0;
    const char *text = fy_node_get_tag(node, &size);
    return text ? copy_bytes(text, size) : NULL;
}

XL_YAML_API int xl_yaml_node_set_tag(void *handle, struct fy_node *node,
                                    const char *text, size_t length)
{
    XlYamlDocument *document = handle;
    if (!xl_yaml_valid(document) || !node || !length) return -1;
    FragmentSource *source = copy_source(text, length);
    if (!source) return -1;
    /* Like a fragment token, the tag can retain a view of the supplied text. */
    int status = fy_node_set_tag(node, source->bytes, length);
    if (status == 0) {
        retain_source(document, source);
    } else {
        fy_diag_reset_error(document->diag);
        free(source);
    }
    return status;
}

XL_YAML_API void *xl_yaml_node_anchor(struct fy_node *node)
{
    struct fy_anchor *anchor = fy_node_get_anchor(node);
    size_t size = 0;
    const char *text = anchor ? fy_anchor_get_text(anchor, &size) : NULL;
    return text ? copy_bytes(text, size) : NULL;
}

XL_YAML_API int xl_yaml_node_set_anchor(struct fy_node *node, const char *text, size_t length)
{
    return fy_node_set_anchor_copy(node, text, length);
}

XL_YAML_API void *xl_yaml_alias_path(struct fy_node *node)
{
    struct fy_node *target = fy_node_is_alias(node) ? fy_node_resolve_alias(node) : NULL;
    return target ? fy_node_get_path(target) : NULL;
}

/* libfyaml 0.9.6 fy_document_clone shares tag directives, and leaves
 * the copied root detached. Use the state copier from the pinned static
 * archive, the public state setter and fy_document_set_root instead. */
struct fy_document_state *fy_document_state_copy(struct fy_document_state *);
void fy_document_state_unref(struct fy_document_state *);
int fy_document_state_merge(struct fy_document_state *, struct fy_document_state *);

struct fy_atom;
struct fy_atom *fy_token_atom(struct fy_token *);
const char *fy_atom_data(const struct fy_atom *);

/* A copied tag would otherwise retain the original document's directive.
 * Reparse its exact spelling (including percent escapes) against the new
 * state. Input and fragment bytes are retained by share_sources(). */
static int bind_tags(struct fy_node *node)
{
    if (!node) return 0;
    struct fy_token *tag = fy_node_get_tag_token(node);
    if (tag) {
        const struct fy_mark *start = fy_token_start_mark(tag), *end = fy_token_end_mark(tag);
        const char *text = fy_atom_data(fy_token_atom(tag));
        if (!text || !start || !end || end->input_pos <= start->input_pos ||
            fy_node_set_tag(node, text, end->input_pos - start->input_pos)) return -1;
    }
    void *pos = NULL;
    if (fy_node_is_mapping(node)) {
        struct fy_node_pair *pair;
        while ((pair = fy_node_mapping_iterate(node, &pos))) {
            if (bind_tags(fy_node_pair_key(pair)) || bind_tags(fy_node_pair_value(pair))) return -1;
        }
    } else if (fy_node_is_sequence(node)) {
        struct fy_node *item;
        while ((item = fy_node_sequence_iterate(node, &pos))) if (bind_tags(item)) return -1;
    }
    return 0;
}

static int set_copied_root(struct fy_document *dest, struct fy_node *root)
{
    struct fy_node *copy = fy_node_copy(dest, root);
    if (!copy) return -1;
    if (!bind_tags(copy) && !fy_document_set_root(dest, copy)) return 0;
    fy_node_free(copy);
    return -1;
}

static void *copy_document(struct fy_document *tree, XlYamlDocument *bank, struct fy_node *root)
{
    XlYamlDocument *copy = calloc(1, sizeof(*copy));
    if (!copy) return NULL;
    if (bank && share_sources(copy, bank)) goto fail;
    copy->diag = fy_diag_create(NULL);
    if (!copy->diag) goto fail;
    fy_diag_set_collect_errors(copy->diag, true);
    struct fy_parse_cfg cfg = *fy_document_get_cfg(tree);
    cfg.diag = copy->diag;
    copy->document = fy_document_create(&cfg);
    if (!copy->document) goto fail;
    struct fy_document_state *state = fy_document_state_copy(fy_document_get_document_state(tree));
    if (!state) goto fail;
    int rc = fy_document_set_document_state(copy->document, state);
    fy_document_state_unref(state);
    if (rc) goto fail;
    if (!root) root = fy_document_root(tree);
    if (root && set_copied_root(copy->document, root)) goto fail;
    return copy;
fail:
    xl_yaml_close(copy);
    return NULL;
}

XL_YAML_API void *xl_yaml_clone(void *handle, struct fy_node *root)
{
    XlYamlDocument *source = handle;
    if (!xl_yaml_valid(source) || (root && fy_node_document(root) != source->document)) return NULL;
    return copy_document(source->document, source, root);
}

void *xl_yaml_copy_preview(struct fy_document *tree, void *bank)
{
    return copy_document(tree, bank, NULL);
}

static void commit_copy(XlYamlDocument *target, XlYamlDocument *copy)
{
    XlYamlDocument prior = *target;
    *target = *copy;
    *copy = prior;
    xl_yaml_close(copy);
}

/* Match nodes by document order. Paths can be ambiguous for compound keys
 * or identical subtrees. Both trees have the same shape until the edit. */
static struct fy_node *matching_node(struct fy_node *target, struct fy_document *copy)
{
    struct fy_node *original = fy_document_root(fy_node_document(target));
    struct fy_node *cloned = fy_document_root(copy);
    if (original == target) return cloned;
    struct fy_document_iterator *left = fy_document_iterator_create();
    struct fy_document_iterator *right = fy_document_iterator_create();
    struct fy_node *match = NULL;
    if (left && right) {
        fy_document_iterator_node_start(left, original);
        fy_document_iterator_node_start(right, cloned);
        struct fy_node *a, *b;
        while ((a = fy_document_iterator_node_next(left)) && (b = fy_document_iterator_node_next(right))) {
            if (a == target) {
                match = b;
                break;
            }
        }
    }
    if (left) fy_document_iterator_destroy(left);
    if (right) fy_document_iterator_destroy(right);
    return match;
}

/* In 0.9.6 fy_node_pair_set_value attaches the replacement without assigning
 * its parent. Copying the edited tree rebuilds all parent links. Only commit
 * once both copies and the replacement have succeeded. */
static int replace_pair(XlYamlDocument *document, struct fy_node *mapping, struct fy_node_pair *pair,
                        int kind, const char *text, size_t length)
{
    XlYamlDocument *draft = xl_yaml_clone(document, NULL);
    if (!draft) return -1;
    struct fy_node *target = matching_node(mapping, draft->document);
    if (!fy_node_is_mapping(target)) goto fail;
    struct fy_node_pair *slot = fy_node_mapping_lookup_pair(target, fy_node_pair_key(pair));
    if (!slot) goto fail;
    FragmentSource *source = NULL;
    struct fy_node *value = kind == YAML_FRAGMENT ? build_fragment(draft, text, length, &source)
                                                  : value_node(draft->document, kind, text, length, target, fy_node_pair_key(slot));
    if (!value) {
        if (draft->error[0]) {
            memcpy(document->error, draft->error, sizeof(document->error));
            document->line = draft->line;
            document->column = draft->column;
        }
        goto fail;
    }
    if (finish_edit(draft, value, source, fy_node_pair_set_value(slot, value))) goto fail;
    XlYamlDocument *fixed = xl_yaml_clone(draft, NULL);
    if (!fixed) goto fail;
    xl_yaml_close(draft);
    commit_copy(document, fixed);
    return 0;
fail:
    xl_yaml_close(draft);
    return -1;
}

/* Replacing an anchored key would silently break references outside the
 * mapping. A fragment may have anchors on its children as well. */
static bool independent_key(struct fy_node *key)
{
    if (!key) return false;
    struct fy_document_iterator *it = fy_document_iterator_create();
    if (!it) return false;
    fy_document_iterator_node_start(it, key);
    struct fy_node *item;
    bool visited = false;
    while ((item = fy_document_iterator_node_next(it))) {
        if (fy_node_is_alias(item) || fy_node_get_anchor(item)) break;
        visited = true;
    }
    fy_document_iterator_destroy(it);
    return visited && !item;
}

/* Like set_value, fy_node_pair_set_key in 0.9.6 attaches a node but does
 * not set its parent. Rebuild the links and the key index before publishing. */
static int replace_key(XlYamlDocument *document, struct fy_node *mapping, int index,
                       const char *text, size_t length, bool fragment)
{
    if (!xl_yaml_valid(document) || !fy_node_is_mapping(mapping) ||
        fy_node_document(mapping) != document->document || index < 0) return -1;
    struct fy_node_pair *original = fy_node_mapping_get_by_index(mapping, index);
    if (!original || !independent_key(fy_node_pair_key(original))) return -1;
    XlYamlDocument *draft = xl_yaml_clone(document, NULL);
    if (!draft) return -1;
    struct fy_node *target = matching_node(mapping, draft->document);
    if (!fy_node_is_mapping(target)) goto fail;
    struct fy_node_pair *slot = fy_node_mapping_get_by_index(target, index);
    if (!slot) goto fail;
    FragmentSource *source = NULL;
    struct fy_node *key = fragment ? build_fragment(draft, text, length, &source)
                                   : text_node(draft->document, text, length);
    if (!key) {
        if (draft->error[0]) {
            memcpy(document->error, draft->error, sizeof(document->error));
            document->line = draft->line;
            document->column = draft->column;
        }
        goto fail;
    }
    int status = independent_key(key) ? fy_node_pair_set_key(slot, key) : -1;
    if (finish_edit(draft, key, source, status)) goto fail;
    XlYamlDocument *fixed = xl_yaml_clone(draft, NULL);
    if (!fixed) goto fail;
    xl_yaml_close(draft);
    commit_copy(document, fixed);
    return 0;
fail:
    xl_yaml_close(draft);
    return -1;
}

XL_YAML_API int xl_yaml_mapping_replace_key(void *handle, struct fy_node *mapping, int index,
                                            const char *source, size_t length)
{
    return replace_key(handle, mapping, index, source, length, true);
}

XL_YAML_API int xl_yaml_mapping_rename(void *handle, struct fy_node *mapping,
                                      const char *from, size_t from_length, const char *to, size_t to_length)
{
    XlYamlDocument *document = handle;
    if (!xl_yaml_valid(document) || !fy_node_is_mapping(mapping) ||
        fy_node_document(mapping) != document->document) return -1;
    if (!to || to_length > YAML_INPUT_LIMIT || memchr(to, 0, to_length)) return -1;
    struct fy_node *key = text_node(document->document, from, from_length);
    if (!key) return -1;
    struct fy_node_pair *pair = fy_node_mapping_lookup_pair(mapping, key);
    fy_node_free(key);
    if (!pair) return 0;
    if (from_length == to_length && !memcmp(from, to, from_length)) return 0;
    int index = fy_node_mapping_get_pair_index(mapping, pair);
    return replace_key(document, mapping, index, to, to_length, false) ? -1 : 1;
}

static int insert_copy(struct fy_document *doc, struct fy_node *sequence, int index,
                       struct fy_node *source)
{
    if (!fy_node_is_sequence(sequence)) return -1;
    int count = fy_node_sequence_item_count(sequence);
    if (index < 0 || index > count) return -1;
    struct fy_node *copy = fy_node_copy(doc, source);
    if (!copy) return -1;
    if (bind_tags(copy)) {
        fy_node_free(copy);
        return -1;
    }
    int status = index == count ? fy_node_sequence_append(sequence, copy) :
        fy_node_sequence_insert_before(sequence, fy_node_sequence_get_by_index(sequence, index), copy);
    if (status) fy_node_free(copy);
    return status;
}

/* Work on a separate tree even for self-insertion. An upstream merge can
 * fail after appending several keys. A failed edit must preserve ALL loans. */
XL_YAML_API int xl_yaml_edit_node(void *handle, const char *path, size_t length, void *owner,
                                  struct fy_node *source, int operation, int index)
{
    enum { MERGE, DELETE_NODE, INSERT_ITEM, REPLACE_ROOT };
    XlYamlDocument *dest = handle, *other = owner;
    if (!xl_yaml_valid(dest) || !path || length == SIZE_MAX || memchr(path, 0, length)) return -1;
    if (operation < MERGE || operation > REPLACE_ROOT) return -1;
    if (operation != DELETE_NODE && (!xl_yaml_valid(other) || !source ||
                                    fy_node_document(source) != other->document)) return -1;
    if (operation == DELETE_NODE && (source || owner)) return -1;
    XlYamlDocument *draft = xl_yaml_clone(dest, NULL);
    if (!draft) return -1;
    struct fy_node *target = xl_yaml_node(draft, path, length);
    if (!target && length) goto fail;
    if (operation == DELETE_NODE) {
        if (!target || fy_node_delete(target)) goto fail;
    } else {
        if (dest != other && (share_sources(draft, other) ||
            fy_document_state_merge(fy_document_get_document_state(draft->document),
                                    fy_document_get_document_state(other->document)))) goto fail;
        if (operation == INSERT_ITEM) {
            if (!target || insert_copy(draft->document, target, index, source)) goto fail;
        } else if (!target || operation == REPLACE_ROOT) {
            if (fy_document_set_root(draft->document, NULL) || set_copied_root(draft->document, source)) goto fail;
        } else {
            /* fy_document_insert_at consumes its input. Never give it a borrowed
             * node. Insert directly, then rebuild parent and attached flags:
             * 0.9.6 skips them in its scalar / unlike-type replacement branch. */
            /* Merge rewrites shared tag tokens. Give it an isolated donor. */
            XlYamlDocument *donor = xl_yaml_clone(other, source);
            if (!donor) goto fail;
            int rc = fy_node_insert(target, fy_document_root(donor->document));
            xl_yaml_close(donor);
            if (rc) goto fail;
            XlYamlDocument *fixed = xl_yaml_clone(draft, NULL);
            if (!fixed) goto fail;
            xl_yaml_close(draft);
            draft = fixed;
        }
    }
    commit_copy(dest, draft);
    return 0;
fail:
    xl_yaml_close(draft);
    return -1;
}

/* libfyaml's Windows fallback stores the active qsort context globally.
 * Never call user code from that comparator. Compute a stable permutation
 * first. If a callback fails the original YAML list is still untouched. */
typedef struct {
    const void *key;
    int rank;
} SortSlot;

typedef struct {
    SortSlot *slots;
    size_t mask;
} SortOrder;

static SortSlot *sort_slot(SortOrder *order, const void *key)
{
    size_t i = ((uintptr_t)key >> 3) * 2654435761u;
    while (order->slots[i & order->mask].key && order->slots[i & order->mask].key != key) ++i;
    return &order->slots[i & order->mask];
}

static int compare_pairs(const struct fy_node_pair *left, const struct fy_node_pair *right, void *arg)
{
    return sort_slot(arg, left)->rank - sort_slot(arg, right)->rank;
}

static int compare_items(struct fy_node *left, struct fy_node *right, void *arg)
{
    return sort_slot(arg, left)->rank - sort_slot(arg, right)->rank;
}

static int order_indices(int *ids, int *tmp, int start, int end, XlYamlCompare compare, void *user)
{
    if (end - start <= 1) return 0;
    int mid = start + (end - start) / 2;
    if (order_indices(ids, tmp, start, mid, compare, user) ||
        order_indices(ids, tmp, mid, end, compare, user)) return -1;
    int l = start, r = mid;
    for (int out = start; out < end; ++out) {
        if (l == mid) tmp[out] = ids[r++];
        else if (r == end) tmp[out] = ids[l++];
        else {
            int result = compare(ids[l], ids[r], user);
            if (result < -1 || result > 1) return -1;
            tmp[out] = result <= 0 ? ids[l++] : ids[r++];
        }
    }
    memcpy(ids + start, tmp + start, (size_t)(end - start) * sizeof(*ids));
    return 0;
}

/* On platforms without qsort_r, 0.9.6 stores its active mapping sort
 * context in a global. Never enter an application callback from that sort.
 * Reorder only temporary indices, and delegate scalar and alias equality
 * (including empty-token and identity shortcuts) to the SDK. */
typedef struct {
    XlYamlTreeOrder compare;
    void *user;
    bool failed;
} TreeOrder;

typedef struct {
    TreeOrder *order;
    struct fy_node_pair **pairs;
    int side;
} EntryOrder;

static int compare_scalars(struct fy_node *a, struct fy_node *b, void *arg)
{
    TreeOrder *order = arg;
    int rc = order->compare(0, a, b, 0, 0, order->user);
    if (rc < -1 || rc > 1) order->failed = true;
    return rc;
}

static int compare_entries(int a, int b, void *arg)
{
    EntryOrder *entries = arg;
    TreeOrder *order = entries->order;
    return order->compare(entries->side, entries->pairs[a], entries->pairs[b], a, b, order->user);
}

static int ordered_pairs(struct fy_node *node, int count, int *ids, int *tmp, EntryOrder *entries)
{
    void *cursor = NULL;
    for (int i = 0; i < count; ++i) {
        ids[i] = i;
        entries->pairs[i] = fy_node_mapping_iterate(node, &cursor);
        if (!entries->pairs[i]) return -1;
    }
    return order_indices(ids, tmp, 0, count, compare_entries, entries) ? -2 : 0;
}

static int compare_tree(struct fy_node *left, struct fy_node *right, TreeOrder *order)
{
    if (left == right) return 1;
    if (!left || !right || fy_node_is_scalar(left) || fy_node_is_scalar(right)) {
        bool equal = fy_node_compare_user(left, right, NULL, NULL, compare_scalars, order);
        return order->failed ? -2 : (int)equal;
    }
    if (fy_node_is_sequence(left)) {
        if (!fy_node_is_sequence(right)) return 0;
        void *l = NULL, *r = NULL;
        for (;;) {
            struct fy_node *a = fy_node_sequence_iterate(left, &l);
            struct fy_node *b = fy_node_sequence_iterate(right, &r);
            if (!a || !b) return a == b;
            int rc = compare_tree(a, b, order);
            if (rc != 1) return rc;
        }
    }
    if (!fy_node_is_mapping(left) || !fy_node_is_mapping(right)) return 0;
    int n = fy_node_mapping_item_count(left);
    if (n < 0) return -1;
    if (n != fy_node_mapping_item_count(right)) return 0;
    if (!n) return 1;
    size_t count = (size_t)n;
    if (count > SIZE_MAX / (3 * sizeof(int)) ||
        count > SIZE_MAX / (2 * sizeof(struct fy_node_pair *))) return -1;
    struct fy_node_pair **pairs = malloc(2 * count * sizeof(*pairs));
    if (!pairs) return -1;
    int *ids = malloc(3 * count * sizeof(*ids));
    if (!ids) {
        free(pairs);
        return -1;
    }
    EntryOrder a = {order, pairs, 1}, b = {order, pairs + count, 2};
    int *other = ids + count, *tmp = other + count;
    int rc = ordered_pairs(left, n, ids, tmp, &a);
    if (!rc) rc = ordered_pairs(right, n, other, tmp, &b);
    if (!rc) {
        for (int i = 0; i < n; ++i) {
            struct fy_node_pair *x = a.pairs[ids[i]], *y = b.pairs[other[i]];
            rc = compare_tree(fy_node_pair_key(x), fy_node_pair_key(y), order);
            if (rc != 1) break;
            rc = compare_tree(fy_node_pair_value(x), fy_node_pair_value(y), order);
            if (rc != 1) break;
        }
    }
    free(ids);
    free(pairs);
    return rc;
}

XL_YAML_API int xl_yaml_compare_tree(struct fy_node *left, struct fy_node *right,
                                    XlYamlTreeOrder compare, void *user)
{
    if (!compare || !left || !right) return -1;
    TreeOrder order = {compare, user, false};
    return compare_tree(left, right, &order);
}

static atomic_flag sorting = ATOMIC_FLAG_INIT;

XL_YAML_API int xl_yaml_sort_custom(struct fy_node *node, XlYamlCompare compare, void *user)
{
    bool mapping = fy_node_is_mapping(node);
    if (!compare || (!mapping && !fy_node_is_sequence(node))) return -1;
    int n = mapping ? fy_node_mapping_item_count(node) : fy_node_sequence_item_count(node);
    if (n <= 1) return n < 0 ? -1 : 0;
    size_t cap = 4;
    while (cap < 2 * (size_t)n) cap *= 2;
    int *ids = malloc(2 * (size_t)n * sizeof(*ids));
    if (!ids) return -1;
    SortOrder order = {calloc(cap, sizeof(SortSlot)), cap - 1};
    int result = -1;
    if (!order.slots) goto done;
    for (int i = 0; i < n; ++i) ids[i] = i;
    if (order_indices(ids, ids + n, 0, n, compare, user)) {
        result = -2;
        goto done;
    }
    int *ranks = ids + n;
    for (int i = 0; i < n; ++i) ranks[ids[i]] = i;
    void *cursor = NULL;
    for (int i = 0; i < n; ++i) {
        void *key = mapping ? (void *)fy_node_mapping_iterate(node, &cursor) :
                              (void *)fy_node_sequence_iterate(node, &cursor);
        if (!key) goto done;
        *sort_slot(&order, key) = (SortSlot){key, ranks[i]};
    }
    if (atomic_flag_test_and_set(&sorting)) goto done;
    result = mapping ? fy_node_mapping_sort(node, compare_pairs, &order) :
                       fy_node_sequence_sort(node, compare_items, &order);
    atomic_flag_clear(&sorting);
done:
    free(order.slots);
    free(ids);
    return result;
}

XL_YAML_API int xl_yaml_sort_default(void *handle, const char *path, size_t length, bool recursive)
{
    XlYamlDocument *copy = xl_yaml_clone(handle, NULL);
    if (!copy) return -1;
    struct fy_node *node = xl_yaml_node(copy, path, length);
    int result = -1;
    if (node && (recursive || fy_node_is_mapping(node)) && !atomic_flag_test_and_set(&sorting)) {
        result = recursive ? fy_node_sort(node, NULL, NULL) : fy_node_mapping_sort(node, NULL, NULL);
        atomic_flag_clear(&sorting);
    }
    if (result) xl_yaml_close(copy);
    else commit_copy(handle, copy);
    return result;
}

XL_YAML_API int xl_yaml_resolve(XlYamlDocument *document)
{
    if (!xl_yaml_valid(document)) return -1;
    XlYamlDocument *copy = xl_yaml_clone(document, NULL);
    if (!copy) return -1;
    if (fy_document_resolve(copy->document)) {
        xl_yaml_close(copy);
        return -1;
    }
    commit_copy(document, copy);
    return 0;
}

/* The iteration state is the previous node or pair in the 0.9.6 ABI. */
XL_YAML_API struct fy_node *xl_yaml_item_next(struct fy_node *node, struct fy_node *previous, bool reverse)
{
    void *cursor = previous;
    return reverse ? fy_node_sequence_reverse_iterate(node, &cursor) : fy_node_sequence_iterate(node, &cursor);
}

XL_YAML_API struct fy_node_pair *xl_yaml_pair_next(struct fy_node *node, struct fy_node_pair *previous, bool reverse)
{
    void *cursor = previous;
    return reverse ? fy_node_mapping_reverse_iterate(node, &cursor) : fy_node_mapping_iterate(node, &cursor);
}

XL_YAML_API void xl_yaml_anchor_next(struct fy_document *document, void *previous, void **cursor, void **anchor)
{
    *cursor = previous;
    *anchor = fy_document_anchor_iterate(document, cursor);
}
