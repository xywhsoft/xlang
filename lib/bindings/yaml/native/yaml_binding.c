#include "yaml_binding.h"
#include "../include/yaml_tree_abi.h"

#include <libfyaml.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct FragmentSource {
    struct FragmentSource *next;
    char bytes[];
} FragmentSource;

typedef struct XlYamlDocument {
    char *input;
    FragmentSource *fragments;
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

XL_YAML_API void *xl_yaml_open_flags(const char *input, size_t length, unsigned flags)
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
        .flags = FYPCF_QUIET | flags,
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

/* In 0.9.6 an array index consumes the next slash before recursion, but
 * the recursive JSON lookup requires that slash. Walk each segment once.
 * Node.find still exposes fy_node_by_path with its exact native flags. */
XL_YAML_API struct fy_node *xl_yaml_json_pointer(struct fy_node *node, const char *path, size_t length,
                                                bool relative, bool uri_encoded)
{
    if (!node || !path || length == SIZE_MAX) return NULL;
    unsigned flags = FYNWF_PTR_JSON | (uri_encoded ? FYNWF_URI_ENCODED : 0);
    const char *end = path + length;
    int index;
    if (relative) {
        const char *slash = memchr(path, '/', length);
        const char *limit = slash ? slash : end;
        if (!pointer_index(path, (size_t)(limit - path), &index)) return NULL;
        while (node && index-- > 0) node = fy_node_get_parent(node);
        path = limit;
    }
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

void xl_yaml_close(void *handle)
{
    XlYamlDocument *document = handle;
    if (!document) return;
    fy_document_destroy(document->document);
    fy_diag_destroy(document->diag);
    free(document->input);
    while (document->fragments) {
        FragmentSource *source = document->fragments;
        document->fragments = source->next;
        free(source);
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
        retain_source(document, source);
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
    if (!xl_yaml_valid(document) || !fy_node_is_mapping(mapping)) return -1;
    FragmentSource *key_source;
    struct fy_node *key = build_fragment(document, key_text, key_length, &key_source);
    if (!key) return -1;
    FragmentSource *value_source;
    struct fy_node *value = build_fragment(document, value_text, value_length, &value_source);
    if (!value) return finish_edit(document, key, key_source, -1);
    struct fy_node_pair *pair = fy_node_mapping_lookup_pair(mapping, key);
    if (pair) {
        finish_edit(document, key, key_source, -1);
        return finish_edit(document, value, value_source, fy_node_pair_set_value(pair, value));
    }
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

XL_YAML_API int xl_yaml_resolve(XlYamlDocument *document)
{
    if (!xl_yaml_valid(document)) return -1;
    struct fy_document *copy = fy_document_clone(document->document);
    if (!copy) return -1;
    if (fy_document_resolve(copy)) {
        fy_document_destroy(copy);
        return -1;
    }
    fy_document_destroy(document->document);
    document->document = copy;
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
