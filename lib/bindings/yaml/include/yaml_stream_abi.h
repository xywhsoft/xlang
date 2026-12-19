#pragma once

#include <stddef.h>

int xl_yaml_cursor_block(void *cursor, int operation, size_t count, void **data, size_t *length);
void xl_yaml_reader_diagnostic(void *reader, void *previous, void **cursor, void **diagnostic);
void xl_yaml_token_snapshot(void *token, void **data, size_t *size);
const char *xl_yaml_token_comment(void *token, int placement);
const char *xl_yaml_token_comments(void *token);
const char *xl_yaml_token_handle(void *token);
const char *xl_yaml_token_prefix(void *token);
const char *xl_yaml_token_suffix(void *token);
const char *xl_yaml_token_short(void *token);
void xl_yaml_state_next_tag(void *state, void *previous, void **cursor, void **tag);
void xl_yaml_next_version(void *previous, void **cursor, void **version);

int xl_yaml_writer_document(void *writer, int implicit, int major, int minor,
                            const char *const *handles, const char *const *prefixes, int count);
