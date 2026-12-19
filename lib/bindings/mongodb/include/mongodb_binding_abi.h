#ifndef XL_MONGODB_BINDING_ABI_H
#define XL_MONGODB_BINDING_ABI_H

#include <__xl_runtime/xrt_decl.h>
#include <stdint.h>
#include <stdbool.h>

/* A self-contained declaration subset for JIT and standalone builds. The
 * bridge compiles these declarations together with the pinned C headers. */
typedef struct _bson_t bson_t;
typedef struct bson_iter_t bson_iter_t;
bson_t *bson_new(void);
void bson_destroy(bson_t *);
void bson_reinit(bson_t *);
uint32_t bson_count_keys(const bson_t *);
bool bson_has_field(const bson_t *, const char *);
bool bson_equal(const bson_t *, const bson_t *);
bool bson_concat(bson_t *, const bson_t *);
bool bson_append_int32(bson_t *, const char *, int, int32_t);
bool bson_append_int64(bson_t *, const char *, int, int64_t);
bool bson_append_double(bson_t *, const char *, int, double);
bool bson_append_bool(bson_t *, const char *, int, bool);
bool bson_append_date_time(bson_t *, const char *, int, int64_t);
bool bson_append_timestamp(bson_t *, const char *, int, uint32_t, uint32_t);
bool bson_append_null(bson_t *, const char *, int);
bool bson_append_minkey(bson_t *, const char *, int);
bool bson_append_maxkey(bson_t *, const char *, int);
bool bson_append_document(bson_t *, const char *, int, const bson_t *);
bool bson_append_regex(bson_t *, const char *, int, const char *, const char *);
bool bson_append_code(bson_t *, const char *, int, const char *);
bool bson_append_code_with_scope(bson_t *, const char *, int, const char *, const bson_t *);
bool bson_append_undefined(bson_t *, const char *, int);
bool bson_iter_next(bson_iter_t *);
const char *bson_iter_key(const bson_iter_t *);
int32_t bson_iter_int32(const bson_iter_t *);
int64_t bson_iter_int64(const bson_iter_t *);
int64_t bson_iter_date_time(const bson_iter_t *);
double bson_iter_double(const bson_iter_t *);
bool bson_iter_bool(const bson_iter_t *);
void bson_iter_timestamp(const bson_iter_t *, uint32_t *, uint32_t *);

bson_t *xl_bson_parse(const char *, size_t);
bson_t *xl_bson_decode(xbytesview);
xbytesview xl_bson_wire(const bson_t *);
void *xl_bson_json(const bson_t *, bool);
bool xl_bson_append_utf8(bson_t *, const char *, const char *, size_t);
bool xl_bson_append_binary(bson_t *, const char *, unsigned int, xbytesview);
bool xl_bson_append_oid(bson_t *, const char *, const char *);
bool xl_bson_append_decimal(bson_t *, const char *, const char *);
bool xl_bson_append_array(bson_t *, const char *, const bson_t *);
bool xl_bson_append_dbpointer(bson_t *, const char *, const char *, const char *);
bool xl_bson_append_symbol(bson_t *, const char *, const char *, size_t);
bson_iter_t *xl_bson_fields(const bson_t *);
void xl_bson_fields_destroy(bson_iter_t *);
unsigned int xl_bson_type(const bson_iter_t *);
xstrview xl_bson_text(const bson_iter_t *);
xstrview xl_bson_code(const bson_iter_t *);
xstrview xl_bson_symbol(const bson_iter_t *);
xstrview xl_bson_collection(const bson_iter_t *);
const char *xl_bson_reference(bson_iter_t *);
void *xl_bson_vector_new(void);
void xl_bson_vector_close(void *handle);
int64_t xl_bson_vector_data_length(int kind, int64_t count);
bool xl_bson_vector_init(void *handle, int kind, int64_t count);
bool xl_bson_vector_binary(void *handle, xbytesview data);
bool xl_bson_vector_field(void *handle, const bson_iter_t *field);
unsigned int xl_bson_vector_array(void *handle, int kind, const bson_t *array);
xstrview xl_bson_vector_error(void *handle);
int xl_bson_vector_kind(void *handle);
int64_t xl_bson_vector_length(void *handle);
xbytesview xl_bson_vector_bytes(void *handle);
xbytesview xl_bson_vector_i8_bytes(void *handle);
bool xl_bson_vector_write_i8_bytes(void *handle, int64_t index, xbytesview bytes);
int xl_bson_vector_i8(void *handle, int64_t index);
bool xl_bson_vector_set_i8(void *handle, int64_t index, int value);
double xl_bson_vector_float(void *handle, int64_t index);
bool xl_bson_vector_set_float(void *handle, int64_t index, double value);
bool xl_bson_vector_bit(void *handle, int64_t index);
bool xl_bson_vector_set_bit(void *handle, int64_t index, bool value);
int xl_bson_vector_padding(void *handle);
int xl_bson_vector_packed_byte(void *handle, int64_t offset);
bool xl_bson_vector_pack(void *handle, int64_t offset, xbytesview bytes);
bool xl_bson_append_vector_array(bson_t *doc, const char *key, void *handle);
bool xl_bson_expand_vector(bson_t *doc, const char *key, const bson_iter_t *field);
void *xl_bson_vectors_new(void);
void xl_bson_vectors_close(void *builder);
bool xl_bson_vectors_add(void *builder, void *handle, bool nested);
bool xl_bson_vectors_add_field(void *builder, const bson_iter_t *field);
bool xl_bson_vectors_finish(void *builder, bson_t *doc, const char *key);

xbytesview xl_bson_binary(const bson_iter_t *);
unsigned int xl_bson_subtype(const bson_iter_t *);
const char *xl_bson_decimal(bson_iter_t *);
const char *xl_bson_oid(bson_iter_t *);
const char *xl_bson_regex(const bson_iter_t *);
const char *xl_bson_regex_options(const bson_iter_t *);
xbytesview xl_bson_nested(const bson_iter_t *);
bool xl_bson_append_field(bson_t *, const char *, bson_iter_t *);
typedef int (*XlBsonRead)(void *, void *, int);
void *xl_bson_reader_open(xbytesview, int, int);
void xl_bson_reader_close(void *);
int xl_bson_input_copy(void *, int, xbytesview);
int xl_bson_reader_next(void *, void *, XlBsonRead, void *);
int64_t xl_bson_reader_tell(void *);
bool xl_bson_reader_reset(void *);
void *xl_json_reader_open(const char *, size_t, bool, int);
void *xl_json_reader_file(const char *);
void xl_json_reader_close(void *);
bool xl_json_reader_reset(void *);
int xl_json_reader_next(void *, void *, XlBsonRead, void *);
const char *xl_json_reader_message(void *);
void xl_json_reader_codes(void *, unsigned int *, unsigned int *);
void *xl_bson_writer_open(int, xbytesview);
void xl_bson_writer_close(void *);
bool xl_bson_writer_append(void *, void *);
int xl_bson_writer_length(void *);
xbytesview xl_bson_writer_view(void *);
bool xl_bson_writer_reset(void *);
typedef int (*XlGridWrite)(void *, const uint8_t *, int);
void *xl_grid_upload_from(void *, void *, const char *, const char *, XlBsonRead, void *);
void xl_grid_download_to(void *, void *, XlGridWrite, void *);
int64_t xl_grid_write(void *, xbytesview);
xbytesview xl_grid_buffer(void *);
#endif
