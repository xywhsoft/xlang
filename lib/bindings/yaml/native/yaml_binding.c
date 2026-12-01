#include "yaml_binding.h"

#include <libfyaml.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    char *input;
    struct fy_document *document;
    struct fy_diag *diag;
    int line;
    int column;
    char error[512];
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

void *xl_yaml_open(const char *input, size_t length)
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
    struct fy_diag *diag = result->diag = fy_diag_create(NULL);
    if (!result->input || !diag) {
        xl_yaml_close(result);
        return NULL;
    }
    fy_diag_set_collect_errors(diag, true);
    struct fy_parse_cfg config = {
        .flags = FYPCF_QUIET | FYPCF_DEFAULT_VERSION_1_2,
        .diag = diag,
    };
    struct fy_parser *parser = fy_parser_create(&config);
    if (!parser) {
        xl_yaml_close(result);
        return NULL;
    }

    if (!fy_parser_set_string(parser, result->input, length)) {
        result->document = fy_parse_load_document(parser);
        if (result->document) {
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
    fy_diag_reset_error(diag);
    return result;
}

void xl_yaml_close(void *handle)
{
    XlYamlDocument *document = handle;
    if (!document) return;
    fy_document_destroy(document->document);
    fy_diag_destroy(document->diag);
    free(document->input);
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

void *xl_yaml_node(void *handle, const char *path, size_t length)
{
    XlYamlDocument *document = handle;
    if (!xl_yaml_valid(document) || (length && !path)) return NULL;
    struct fy_node *root = fy_document_root(document->document);
    return length && root ? fy_node_by_path(root, path, length, FYNWF_DONT_FOLLOW) : root;
}

int xl_yaml_kind(void *node)
{
    if (!node) return -1;
    if (fy_node_is_alias(node)) return 3;
    return fy_node_get_type(node);
}

int xl_yaml_count(void *node)
{
    if (fy_node_is_mapping(node)) return fy_node_mapping_item_count(node);
    if (fy_node_is_sequence(node)) return fy_node_sequence_item_count(node);
    return -1;
}

size_t xl_yaml_scalar_length(void *node)
{
    return fy_node_get_scalar_length(node);
}

void *xl_yaml_copy_scalar(void *node)
{
    size_t length = 0;
    const char *scalar = fy_node_get_scalar(node, &length);
    return scalar ? copy_bytes(scalar, length) : NULL;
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
