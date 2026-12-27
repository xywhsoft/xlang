#pragma once

#include <stdint.h>
#include <stddef.h>

void *xl_yaml_build_configured(unsigned flags, int major, int minor,
                               const char *const *handles, const char *const *prefixes, int count);
void *xl_yaml_build_open(unsigned flags);
void xl_yaml_build_close(void *handle);
int xl_yaml_build_accept_key(void *handle);
int xl_yaml_build_begin(void *handle, int mapping, int style, const char *anchor, const char *tag);
int xl_yaml_build_end(void *handle, int mapping);
int xl_yaml_build_scalar(void *handle, int style, const char *data, size_t length, const char *anchor, const char *tag);
int xl_yaml_build_alias(void *handle, const char *name);
void *xl_yaml_build_take(void *handle);

unsigned xl_yaml_size_width(int bits, unsigned long long value);
int xl_yaml_size_encode(int bits, unsigned long long value, void *target, size_t capacity);
int xl_yaml_size_decode(int bits, const uint8_t *data, size_t size, size_t offset, unsigned long long *out);
int xl_yaml_size_skip(int bits, const uint8_t *data, size_t size, size_t offset);

int xl_yaml_reader_log_message(void *reader, int part, int severity, const char *message, size_t length);
int xl_yaml_reader_bounded(void *reader, unsigned flags, size_t limit, void **output);
int xl_yaml_cursor_block(void *cursor, int operation, size_t count, void **data, size_t *length);
void xl_yaml_reader_diagnostic(void *reader, void *previous, void **cursor, void **diagnostic);
int xl_yaml_event_document_implicit(void *event);
const char *xl_yaml_event_comments(void *event);
int xl_yaml_token_part(void *token, int part, void **data, size_t *length);
int xl_yaml_node_style_from_scalar(int style);
int xl_yaml_scalar_node_style(void *token);
void *xl_yaml_state_tags(void *state);
void *xl_yaml_tag_at(void *tags, size_t index);
void xl_yaml_token_snapshot(void *token, void **data, size_t *size);
const char *xl_yaml_token_comment(void *token, int placement);
const char *xl_yaml_token_comments(void *token);
const char *xl_yaml_token_handle(void *token);
const char *xl_yaml_token_prefix(void *token);
const char *xl_yaml_token_suffix(void *token);
const char *xl_yaml_token_short(void *token);
void xl_yaml_state_next_tag(void *state, void *previous, void **cursor, void **tag);
void xl_yaml_next_version(void *previous, void **cursor, void **version);

void *xl_yaml_format_open(const char *pattern, size_t length, size_t limit);
int xl_yaml_format_next(void *buffer, size_t arguments);
int xl_yaml_format_arg(void *buffer, int kind, const char *text, size_t length,
                       long long number, unsigned long long natural, double real);
int xl_yaml_format_take(void *buffer, void **result);
void xl_yaml_format_close(void *buffer);

int xl_yaml_writer_real(void *writer, double value, int decimals, const char *anchor, const char *tag);
int xl_yaml_writer_integer(void *writer, long long value, const char *anchor, const char *tag);
int xl_yaml_writer_unsigned(void *writer, unsigned long long value, const char *anchor, const char *tag);
int xl_yaml_writer_document(void *writer, int implicit, int major, int minor,
                            const char *const *handles, const char *const *prefixes, int count);
