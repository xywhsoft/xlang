#ifndef XLANG_YAML_BINDING_H
#define XLANG_YAML_BINDING_H

#include <stddef.h>

#if defined(_WIN32) && defined(XL_YAML_BUILD_DLL)
#define XL_YAML_API __declspec(dllexport)
#elif defined(__GNUC__)
#define XL_YAML_API __attribute__((visibility("default")))
#else
#define XL_YAML_API
#endif

int yaml_valid_comment(const char *text, size_t size);

struct XlYamlDocument;
struct XlYamlReader;
struct fy_parser;
struct fy_diag;
struct fy_diag *yaml_log_sink(void *opaque);
void *yaml_log_owner(struct fy_diag *diag);

struct fy_node;
struct fy_node_pair;
void xl_yaml_discard_pair(struct fy_node_pair *pair);
int xl_yaml_complete_pair(struct fy_node_pair *pair, struct fy_node *value);
struct fy_document;
/* On success the bank owns source. The receiver always consumes the tree. */
void *xl_yaml_source_bank(char *source);
void *xl_yaml_receive_tree(struct fy_document *tree, void *bank);
XL_YAML_API void *xl_yaml_reader_document(struct XlYamlReader *reader);
XL_YAML_API void *xl_yaml_reader_log(struct XlYamlReader *reader);
XL_YAML_API int xl_yaml_reader_set_log(struct XlYamlReader *reader, void *log);
XL_YAML_API int xl_yaml_reader_failed(struct XlYamlReader *reader);
struct fy_token;
struct fy_event;
int xl_yaml_diagnostic(struct fy_node *node, struct fy_token **scanned, struct fy_event *event, int part,
                       int severity, const char *message, size_t size, const char *filename, size_t length,
                       int line, int column, int color,
                       int (*output)(const char *, size_t, void *), void *user);
XL_YAML_API struct fy_event *xl_yaml_reader_event(struct XlYamlReader *reader);
XL_YAML_API const struct fy_event *xl_yaml_reader_peek(struct XlYamlReader *reader);
XL_YAML_API int xl_yaml_reader_skip_next(struct XlYamlReader *reader);
XL_YAML_API int xl_yaml_reader_parser_mode(struct XlYamlReader *reader);
XL_YAML_API int xl_yaml_reader_is_yaml(struct XlYamlReader *reader);
XL_YAML_API int xl_yaml_reader_is_json(struct XlYamlReader *reader);
XL_YAML_API int xl_yaml_mode_is_yaml(int mode);
XL_YAML_API int xl_yaml_reader_mark(struct XlYamlReader *reader);
XL_YAML_API int xl_yaml_reader_unmark(struct XlYamlReader *reader);
XL_YAML_API int xl_yaml_reader_rollback(struct XlYamlReader *reader);
XL_YAML_API int xl_yaml_reader_item_count(struct XlYamlReader *reader);
XL_YAML_API void *xl_yaml_take_subtree(struct XlYamlReader *reader);
XL_YAML_API int xl_yaml_skip_subtree(struct XlYamlReader *reader);
struct fy_document_builder;
void *xl_yaml_snapshot_builder(struct fy_document_builder *builder, void *bank);
struct fy_document *xl_yaml_parse_prefix(struct fy_parser *parser, int block, size_t *bytes);
void *xl_yaml_copy_preview(struct fy_document *tree, void *bank);
XL_YAML_API void *xl_yaml_reader_built_document(struct XlYamlReader *reader);
XL_YAML_API int xl_yaml_builder_can_preview(struct XlYamlReader *reader);
XL_YAML_API void *xl_yaml_builder_preview(struct XlYamlReader *reader);
XL_YAML_API int xl_yaml_builder_state(struct XlYamlReader *reader);
XL_YAML_API struct fy_event *xl_yaml_builder_step(struct XlYamlReader *reader);
XL_YAML_API void *xl_yaml_builder_load(struct XlYamlReader *reader);
XL_YAML_API int xl_yaml_builder_skip(struct XlYamlReader *reader);
struct fy_token;
struct fy_emitter;

/* An invalid document retains its diagnostic and still requires close. */
XL_YAML_API void *xl_yaml_open(const char *input, size_t length);
XL_YAML_API void xl_yaml_close_with(void *parent, void *child);
XL_YAML_API void xl_yaml_close(void *handle);
XL_YAML_API int xl_yaml_valid(void *handle);
XL_YAML_API const char *xl_yaml_error(void *handle);
XL_YAML_API int xl_yaml_error_line(void *handle);
XL_YAML_API int xl_yaml_error_column(void *handle);
XL_YAML_API struct fy_node *xl_yaml_node(void *handle, const char *path, size_t length);
XL_YAML_API int xl_yaml_kind(struct fy_node *node);
XL_YAML_API int xl_yaml_count(struct fy_node *node);
XL_YAML_API size_t xl_yaml_scalar_length(struct fy_node *node);
XL_YAML_API void *xl_yaml_copy_scalar(struct fy_node *node);
XL_YAML_API int xl_yaml_lookup_scalar(struct fy_node *mapping, const char *key, size_t key_length,
                                      void **data, size_t *length);
XL_YAML_API void *xl_yaml_emit(void *handle);
XL_YAML_API void xl_yaml_free(void *output);
XL_YAML_API int xl_yaml_replace_root(struct XlYamlDocument *document, const char *text, size_t length);
XL_YAML_API int xl_yaml_mapping_replace_key(void *handle, struct fy_node *mapping, int index,
                                            const char *source, size_t length);
XL_YAML_API int xl_yaml_mapping_rename(void *handle, struct fy_node *mapping,
                                      const char *from, size_t from_length, const char *to, size_t to_length);
XL_YAML_API int xl_yaml_mapping_set(void *handle, struct fy_node *mapping,
                                  const char *key, size_t key_length, const char *value, size_t value_length);
XL_YAML_API int xl_yaml_node_set_tag(void *handle, struct fy_node *node,
                                   const char *text, size_t length);
XL_YAML_API void *xl_yaml_node_tag(struct fy_node *node);
XL_YAML_API struct XlYamlReader *xl_yaml_reader_fd(int fd, unsigned flags);
XL_YAML_API int xl_yaml_reader_reset_fd(void *reader, int fd);
XL_YAML_API struct XlYamlReader *xl_yaml_reader_file(const char *path, unsigned flags);
XL_YAML_API int xl_yaml_reader_reset_file(void *reader, const char *path);
XL_YAML_API struct XlYamlReader *xl_yaml_reader_open(const char *source, size_t size, unsigned flags);
XL_YAML_API void xl_yaml_reader_close(struct XlYamlReader *reader);
XL_YAML_API int xl_yaml_reader_reset(void *reader, const char *source, size_t size);
XL_YAML_API int xl_yaml_reader_pinned(void *reader);
XL_YAML_API void *xl_yaml_cursor_open(struct XlYamlReader *reader);
XL_YAML_API void xl_yaml_cursor_close(struct XlYamlReader *reader);
XL_YAML_API void xl_yaml_cursor_rewind(struct XlYamlReader *reader);
XL_YAML_API struct fy_token *xl_yaml_reader_token(struct XlYamlReader *reader);
XL_YAML_API char *xl_yaml_token_copy(struct fy_token *token);
XL_YAML_API int xl_yaml_writer_annotated(struct fy_emitter *emitter, int style, const char *text,
                                        size_t length, const char *anchor, const char *tag,
                                        const char *above, size_t above_size, const char *right, size_t right_size);
XL_YAML_API struct fy_emitter *xl_yaml_writer_open(unsigned flags);
XL_YAML_API void *xl_yaml_writer_log(struct fy_emitter *emitter);
XL_YAML_API int xl_yaml_writer_set_log(struct fy_emitter *emitter, void *log);
XL_YAML_API void xl_yaml_writer_close(struct fy_emitter *emitter);

#endif
