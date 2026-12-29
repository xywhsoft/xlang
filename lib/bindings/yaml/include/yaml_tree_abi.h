#pragma once

#include <limits.h>
#include <libfyaml/libfyaml-path-exec.h>
#include <libfyaml/libfyaml-dociter.h>

/* Opaque event loans are only live until the snapshot has been taken. */
struct fy_document_iterator *xl_yaml_events(struct fy_document *doc, struct fy_node *root, int scope);
void xl_yaml_drop_event(struct fy_document_iterator *walk, void *event);

static inline void *xly_generate_next(struct fy_document_iterator *walk)
{
    return fy_document_iterator_generate_next(walk);
}

static inline void *xly_stream_start(struct fy_document_iterator *walk)
{
    return fy_document_iterator_stream_start(walk);
}

static inline void *xly_stream_end(struct fy_document_iterator *walk)
{
    return fy_document_iterator_stream_end(walk);
}

static inline void *xly_document_start(struct fy_document_iterator *walk, struct fy_document *doc)
{
    return fy_document_iterator_document_start(walk, doc);
}

static inline void *xly_document_end(struct fy_document_iterator *walk)
{
    return fy_document_iterator_document_end(walk);
}

static inline void *xly_body_next(struct fy_document_iterator *walk)
{
    return fy_document_iterator_body_next(walk);
}

struct XlYamlParser;
struct XlYamlDocument;
struct XlYamlExpression;
struct XlYamlExecutor;

/* Side 0 carries scalar nodes from the two documents. Sides 1 and 2
 * carry two mapping pairs from the same document and their source indices. */
typedef int (*XlYamlTreeOrder)(int side, void *a, void *b, int i, int j, void *user);
int xl_yaml_compare_tree(struct fy_node *left, struct fy_node *right, XlYamlTreeOrder compare, void *user);

static inline struct fy_node *xly_compare_node(void *node) { return node; }
static inline struct fy_node_pair *xly_compare_pair(void *pair) { return pair; }

static inline bool xly_compare_scalar_token(struct fy_node *node, struct fy_node *source)
{
    return fy_node_compare_token(node, fy_node_get_scalar_token(source));
}

typedef int (*XlYamlCompare)(int left, int right, void *user);
int xl_yaml_sort_custom(struct fy_node *node, XlYamlCompare compare, void *user);
int xl_yaml_sort_default(void *handle, const char *path, size_t length, bool recursive);
void *xl_yaml_pool_create(unsigned threads);
void xl_yaml_pool_release(void *pool);
int xl_yaml_pool_size(void *pool);
int xl_yaml_pool_reserved(void *pool, int all);
uint64_t xl_yaml_pool_take_completed(void *pool);
int xl_yaml_batch_ready(void *batch, unsigned spins);
void *xl_yaml_batch_new(unsigned count);
int xl_yaml_batch_add(void *batch, const char *source, size_t length, unsigned flags);
int xl_yaml_batch_start(void *batch, void *pool, int asynchronous);
int xl_yaml_batch_join(void *batch, void *pool, int policy, size_t min_worker_bytes);
void *xl_yaml_batch_take(void *batch, unsigned index);
void xl_yaml_batch_close(void *batch);
void *xl_yaml_open_reports(const char *input, size_t length, unsigned flags);
void xl_yaml_document_diagnostic(void *document, void *previous, void **cursor, void **diagnostic);
void xl_yaml_finish_reports(void *document);

typedef int (*XlYamlDiagnosticOutput)(const char *data, size_t length, void *user);
int xl_yaml_reader_report(void *reader, int part, int severity, const char *message, size_t size,
                          const char *filename, size_t length, int line, int column, int color,
                          XlYamlDiagnosticOutput output, void *user);
int xl_yaml_node_diagnostic(struct fy_node *node, int severity, const char *message, size_t size,
                            const char *filename, size_t length, int line, int column,
                            void **owner, void **record);
void xl_yaml_diagnostic_close(void *owner);
int xl_yaml_node_report(struct fy_node *node, int severity, const char *message, size_t size,
                        const char *filename, size_t length, int line, int column, int color,
                        XlYamlDiagnosticOutput output, void *user);
typedef struct XlYamlLogFormat {
    int level;
    unsigned moduleMask;
    int colorize, showSource, showPosition, showType, showModule;
    int sourceWidth, positionWidth, typeWidth, moduleWidth;
} XlYamlLogFormat;

void *xl_yaml_log_create(void);
void *xl_yaml_log_retain(void *log);
int xl_yaml_log_take(void *log, void **data, size_t *length);
void xl_yaml_log_close(void *log);
int xl_yaml_log_format(void *log, XlYamlLogFormat *format);
int xl_yaml_log_configure(void *log, XlYamlLogFormat format);
int xl_yaml_log_level(void *log, int level);
void xl_yaml_log_color(void *log, int color);
int xl_yaml_log_error(void *log);
void xl_yaml_log_set_error(void *log, int error);
void xl_yaml_log_reset(void *log);
int xl_yaml_log_write(void *log, const char *text, size_t size, int severity, int module,
                      int line, int column, const char *source, int source_line, const char *function,
                      void **data, size_t *length);

const char *xl_yaml_diag_name(int module, int value);
int xl_yaml_diag_number(int module, const char *text, size_t length);
void xl_yaml_open_prefix(const char *input, size_t length, unsigned flags, int block, void **result, size_t *bytes);
void *xl_yaml_open_flags(const char *input, size_t length, unsigned flags);
int xl_yaml_writer_body(void *writer, struct fy_document *doc, struct fy_node *root);
int xl_yaml_trees_write(void *writer, struct fy_document *doc, struct fy_node *root);
void *xl_yaml_node_document_text(struct fy_node *root, unsigned flags);
int xl_yaml_display(struct fy_document *doc, int fd, unsigned flags, unsigned extra);
int xl_yaml_emit_fd(struct fy_document *doc, int fd, unsigned flags);
int xl_yaml_emit_file(struct fy_document *doc, const char *path, unsigned flags, int overwrite);
struct fy_document *xl_yaml_tree(void *handle);
void *xl_yaml_clone(void *handle, struct fy_node *root);
int xl_yaml_edit_node(void *handle, const char *path, size_t length, void *owner,
                      struct fy_node *source, int operation, int index);
int xl_yaml_pointer_location(struct fy_node *node, const char *path, size_t length,
                             void **key, size_t *size, int *index);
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
int xl_yaml_root_value(void *handle, int kind, const char *text, size_t length);
int xl_yaml_sequence_value(void *handle, struct fy_node *sequence, int index,
                           int kind, const char *text, size_t length);
int xl_yaml_mapping_put(void *handle, struct fy_node *mapping, const char *key, size_t key_length,
                        int kind, const char *text, size_t length);
int xl_yaml_mapping_value(void *handle, struct fy_node *mapping, const char *key, size_t key_length,
                          int kind, const char *text, size_t length, int first);
int xl_yaml_sequence_insert(void *handle, struct fy_node *sequence,
                            int index, const char *text, size_t length);
int xl_yaml_sequence_remove(struct fy_node *sequence, int index);
int xl_yaml_mapping_replace_key(void *handle, struct fy_node *mapping, int index,
                                            const char *source, size_t length);
int xl_yaml_mapping_rename(void *handle, struct fy_node *mapping,
                                      const char *from, size_t from_length, const char *to, size_t to_length);
int xl_yaml_mapping_set(void *handle, struct fy_node *mapping,
                        const char *key, size_t key_length, const char *text, size_t length);
int xl_yaml_node_set_comment(struct fy_node *node, int placement, const char *text, size_t length);
int xl_yaml_mapping_remove_at(struct fy_node *mapping, int index);
int xl_yaml_mapping_remove(void *handle, struct fy_node *mapping, const char *key, size_t length);
int xl_yaml_node_style(struct fy_node *node);
int xl_yaml_node_set_tag(void *handle, struct fy_node *node, const char *text, size_t length);
int xl_yaml_node_set_anchor(struct fy_node *node, const char *text, size_t length);
int xl_yaml_set_metadata(void *document, struct fy_node *node, const char *text, size_t length);
int xl_yaml_metadata_length(struct fy_node *node);
void *xl_yaml_copy_metadata(struct fy_node *node);
void xl_yaml_clear_metadata(void *document);
void *xl_yaml_reference_name(struct fy_node *target, struct fy_node *base);
void *xl_yaml_alias_path(struct fy_node *node);
void *xl_yaml_copy_scalar(struct fy_node *node);
int xl_yaml_lookup_scalar(struct fy_node *mapping, const char *key, size_t key_length,
                          void **data, size_t *length);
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

static inline void *xly_document_lookup_anchor_by_token(struct fy_document *doc, void *token)
{
    return fy_document_lookup_anchor_by_token(doc, token);
}

static inline void *xly_document_lookup_anchor_by_node(struct fy_document *doc, struct fy_node *node)
{
    return fy_document_lookup_anchor_by_node(doc, node);
}

static inline struct fy_node *xly_anchor_node(void *anchor)
{
    return fy_anchor_node(anchor);
}

void *xl_yaml_next_directive(struct fy_document *doc, void *previous);

static inline void *xly_node_get_start_token(struct fy_node *node)
{
    return fy_node_get_start_token(node);
}

static inline void *xly_node_get_end_token(struct fy_node *node)
{
    return fy_node_get_end_token(node);
}

static inline void *xly_document_tag_directive_lookup(struct fy_document *doc, const char *handle)
{
    return fy_document_tag_directive_lookup(doc, handle);
}

// The upstream return count excludes the terminator. Never treat a zero
// length span as an unbounded destination.
static inline int xly_emit_document_to_buffer(struct fy_document *doc, unsigned flags,
                                             void *data, size_t size)
{
    if (!doc || !data || !size || size > INT_MAX) return -1;
    return fy_emit_document_to_buffer(doc, flags, data, size);
}

static inline int xly_emit_node_to_buffer(struct fy_node *node, unsigned flags,
                                         void *data, size_t size)
{
    if (!node || !data || !size || size > INT_MAX) return -1;
    return fy_emit_node_to_buffer(node, flags, data, size);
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
