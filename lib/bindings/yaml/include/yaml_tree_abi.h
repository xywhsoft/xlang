#pragma once

#include <libfyaml/libfyaml-path-exec.h>

struct XlYamlParser;
struct XlYamlDocument;
struct XlYamlExpression;
struct XlYamlExecutor;

void *xl_yaml_open_flags(const char *input, size_t length, unsigned flags);
struct fy_document *xl_yaml_tree(void *handle);
struct fy_node *xl_yaml_json_pointer(struct fy_node *node, const char *path, size_t length,
                                     bool relative, bool uri_encoded);
void *xl_yaml_expression_document(struct XlYamlExpression *expression);
struct fy_node *xl_yaml_item_next(struct fy_node *node, struct fy_node *previous, bool reverse);
struct fy_node_pair *xl_yaml_pair_next(struct fy_node *node, struct fy_node_pair *previous, bool reverse);
void xl_yaml_anchor_next(struct fy_document *document, void *previous, void **cursor, void **anchor);
int xl_yaml_kind(struct fy_node *node);
int xl_yaml_count(struct fy_node *node);
struct fy_node *xl_yaml_node(void *document, const char *path, size_t length);
size_t xl_yaml_scalar_length(struct fy_node *node);
int xl_yaml_sequence_insert(void *handle, struct fy_node *sequence,
                            int index, const char *text, size_t length);
int xl_yaml_sequence_remove(struct fy_node *sequence, int index);
int xl_yaml_mapping_set(void *handle, struct fy_node *mapping,
                        const char *key, size_t key_length, const char *text, size_t length);
int xl_yaml_mapping_remove(void *handle, struct fy_node *mapping, const char *key, size_t length);
int xl_yaml_node_style(struct fy_node *node);
int xl_yaml_node_set_tag(void *handle, struct fy_node *node, const char *text, size_t length);
int xl_yaml_node_set_anchor(struct fy_node *node, const char *text, size_t length);
void *xl_yaml_alias_path(struct fy_node *node);
void *xl_yaml_copy_scalar(struct fy_node *node);
void *xl_yaml_node_tag(struct fy_node *node);
void *xl_yaml_node_anchor(struct fy_node *node);

struct XlYamlParser *xl_yaml_path_parser(unsigned flags);
void xl_yaml_path_parser_close(struct XlYamlParser *parser);
int xl_yaml_path_parser_reset(struct XlYamlParser *parser);
struct XlYamlExpression *xl_yaml_path_compile(struct XlYamlParser *parser, const char *source,
                                               size_t length, unsigned flags);
struct fy_path_expr *xl_yaml_expression_value(struct XlYamlExpression *expression);
const char *xl_yaml_expression_error(struct XlYamlExpression *expression);
void xl_yaml_expression_close(struct XlYamlExpression *expression);
void *xl_yaml_expression_dump(struct XlYamlExpression *expression, int severity, const char *banner);
struct XlYamlExecutor *xl_yaml_path_executor(unsigned flags);
void xl_yaml_path_executor_close(struct XlYamlExecutor *executor);
int xl_yaml_path_executor_reset(struct XlYamlExecutor *executor);
int xl_yaml_path_execute(struct XlYamlExecutor *executor, struct XlYamlExpression *expression, struct fy_node *node);
const char *xl_yaml_path_error(struct XlYamlExecutor *executor);
struct fy_node *xl_yaml_path_next(struct XlYamlExecutor *executor);

/* Match xlang's opaque pointers and integer enum arguments at compile time.
 * Keep upstream return types and conversions checked by the pinned headers. */
static inline void *xly_document_get_document_state(struct fy_document *doc)
{
    return fy_document_get_document_state(doc);
}

static inline void *xly_document_lookup_anchor(struct fy_document *doc, const char *text, size_t length)
{
    return fy_document_lookup_anchor(doc, text, length);
}

static inline struct fy_node *xly_anchor_node(void *anchor)
{
    return fy_anchor_node(anchor);
}

static inline void *xly_document_tag_directive_lookup(struct fy_document *doc, const char *handle)
{
    return fy_document_tag_directive_lookup(doc, handle);
}

static inline void *xly_emit_document_to_string(struct fy_document *doc, unsigned flags)
{
    return fy_emit_document_to_string(doc, flags);
}

static inline void *xly_emit_node_to_string(struct fy_node *node, unsigned flags)
{
    return fy_emit_node_to_string(node, flags);
}

static inline int xly_node_get_style(struct fy_node *node)
{
    return fy_node_get_style(node);
}

static inline int xly_node_set_style(struct fy_node *node, int style)
{
    return fy_node_set_style(node, style);
}

static inline void *xly_node_get_scalar_token(struct fy_node *node)
{
    return fy_node_get_scalar_token(node);
}

static inline void *xly_node_get_tag_token(struct fy_node *node)
{
    return fy_node_get_tag_token(node);
}

static inline const char *xly_node_get_comment(struct fy_node *node, int placement)
{
    return fy_node_get_comment(node, placement);
}

static inline void *xly_node_get_nearest_anchor(struct fy_node *node)
{
    return fy_node_get_nearest_anchor(node);
}

static inline struct fy_node *xly_node_by_path(struct fy_node *node, const char *path, size_t length, unsigned flags)
{
    return fy_node_by_path(node, path, length, flags);
}

static inline void *xly_node_get_parent_address(struct fy_node *node)
{
    return fy_node_get_parent_address(node);
}

static inline void *xly_node_get_path(struct fy_node *node)
{
    return fy_node_get_path(node);
}

static inline void *xly_node_get_short_path(struct fy_node *node)
{
    return fy_node_get_short_path(node);
}

static inline void *xly_node_get_path_relative_to(struct fy_node *base, struct fy_node *node)
{
    return fy_node_get_path_relative_to(base, node);
}

static inline void *xly_node_get_reference(struct fy_node *node)
{
    return fy_node_get_reference(node);
}

static inline void *xly_node_get_relative_reference(struct fy_node *base, struct fy_node *node)
{
    return fy_node_get_relative_reference(base, node);
}
