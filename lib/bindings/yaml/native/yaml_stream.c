#include "yaml_binding.h"
#include "../include/yaml_stream_abi.h"

#include <libfyaml.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef struct XlYamlReader {
    struct fy_parser *parser;
    struct fy_diag *diag;
    char *source;
    struct fy_event *event;
    struct fy_token *token;
} XlYamlReader;

static const char *reader_error(XlYamlReader *reader, int *line, int *column)
{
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

XL_YAML_API void xl_yaml_reader_close(XlYamlReader *reader)
{
    if (!reader) return;
    if (reader->event) fy_parser_event_free(reader->parser, reader->event);
    if (reader->token) fy_scan_token_free(reader->parser, reader->token);
    if (reader->parser) fy_parser_destroy(reader->parser);
    if (reader->diag) fy_diag_destroy(reader->diag);
    free(reader->source);
    free(reader);
}

XL_YAML_API XlYamlReader *xl_yaml_reader_open(const char *source, size_t size, unsigned flags)
{
    if (!source || size == SIZE_MAX) return NULL;
    XlYamlReader *reader = calloc(1, sizeof(*reader));
    if (!reader) return NULL;
    reader->source = malloc(size + 1);
    reader->diag = fy_diag_create(NULL);
    if (!reader->source || !reader->diag) goto fail;
    memcpy(reader->source, source, size);
    reader->source[size] = '\0';
    fy_diag_set_collect_errors(reader->diag, true);
    struct fy_parse_cfg config = {.flags = flags | FYPCF_QUIET, .diag = reader->diag};
    reader->parser = fy_parser_create(&config);
    if (!reader->parser || fy_parser_set_string(reader->parser, reader->source, size)) goto fail;
    return reader;
fail:
    xl_yaml_reader_close(reader);
    return NULL;
}

XL_YAML_API int xl_yaml_reader_failed(XlYamlReader *reader)
{
    return fy_parser_get_stream_error(reader->parser);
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

XL_YAML_API struct fy_event *xl_yaml_reader_event(XlYamlReader *reader)
{
    if (reader->event) fy_parser_event_free(reader->parser, reader->event);
    return reader->event = fy_parser_parse(reader->parser);
}

XL_YAML_API struct fy_token *xl_yaml_reader_token(XlYamlReader *reader)
{
    if (reader->token) fy_scan_token_free(reader->parser, reader->token);
    return reader->token = fy_scan(reader->parser);
}

XL_YAML_API int xl_yaml_event_type(struct fy_event *event) { return fy_event_get_type(event); }
XL_YAML_API int xl_yaml_event_style(struct fy_event *event) { return fy_event_get_node_style(event); }
XL_YAML_API int xl_yaml_event_implicit(struct fy_event *event) { return fy_event_is_implicit(event); }
XL_YAML_API struct fy_token *xl_yaml_event_main_token(struct fy_event *event) { return fy_event_get_token(event); }
XL_YAML_API struct fy_token *xl_yaml_event_anchor_token(struct fy_event *event) { return fy_event_get_anchor_token(event); }
XL_YAML_API struct fy_token *xl_yaml_event_tag_token(struct fy_event *event) { return fy_event_get_tag_token(event); }
XL_YAML_API const struct fy_mark *xl_yaml_event_start(struct fy_event *event) { return fy_event_start_mark(event); }
XL_YAML_API const struct fy_mark *xl_yaml_event_end(struct fy_event *event) { return fy_event_end_mark(event); }
XL_YAML_API int xl_yaml_token_type(struct fy_token *token) { return fy_token_get_type(token); }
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

XL_YAML_API size_t xl_yaml_token_length(struct fy_token *token)
{
    return fy_token_get_text_length(token);
}

XL_YAML_API char *xl_yaml_token_copy(struct fy_token *token)
{
    size_t size = 0;
    const char *source = fy_token_get_text(token, &size);
    if (size == SIZE_MAX || (!source && size)) return NULL;
    char *copy = malloc(size + 1);
    if (!copy) return NULL;
    if (size) memcpy(copy, source, size);
    copy[size] = '\0';
    return copy;
}

XL_YAML_API const char *xl_yaml_library_version(void) { return fy_library_version(); }

XL_YAML_API char *xl_yaml_reader_format(XlYamlReader *reader, unsigned flags)
{
    struct fy_emitter *emitter = fy_emit_to_string(flags ? flags : FYECF_DEFAULT);
    if (!emitter) return NULL;
    bool ended = false;
    struct fy_event *event;
    while ((event = fy_parser_parse(reader->parser))) {
        bool last = event->type == FYET_STREAM_END;
        if (fy_emit_event_from_parser(emitter, reader->parser, event)) break;
        if (last) {
            ended = true;
            break;
        }
    }
    char *result = NULL;
    if (ended && !fy_parser_get_stream_error(reader->parser)) {
        size_t size;
        result = fy_emit_to_string_collect(emitter, &size);
    }
    fy_emitter_destroy(emitter);
    return result;
}

static int emit_event(struct fy_emitter *emitter, struct fy_event *event)
{
    return event ? fy_emit_event(emitter, event) : -1;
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

XL_YAML_API void xl_yaml_writer_close(struct fy_emitter *emitter)
{
    if (emitter) fy_emitter_destroy(emitter);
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
    return emit_event(emitter, fy_emit_event_create(emitter, FYET_SCALAR,
                      (enum fy_scalar_style)style, text, length, optional_symbol(anchor), optional_symbol(tag)));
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
    return emit_event(emitter, fy_emit_event_create(emitter, FYET_ALIAS, name));
}

XL_YAML_API char *xl_yaml_writer_finish(struct fy_emitter *emitter)
{
    if (emit_event(emitter, fy_emit_event_create(emitter, FYET_STREAM_END))) return NULL;
    size_t size;
    return fy_emit_to_string_collect(emitter, &size);
}
