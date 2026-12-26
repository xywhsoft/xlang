#ifndef XLANG_RABBITMQ_FIELDS_ABI_H
#define XLANG_RABBITMQ_FIELDS_ABI_H

#include <stddef.h>
#include <stdint.h>
#include <__xl_runtime/xrt_decl.h>

/* Constructors and element lookups return an owned field reference. */
void *xl_rabbit_field_boolean(int value);
void *xl_rabbit_field_i8(int8_t value);
void *xl_rabbit_field_u8(uint8_t value);
void *xl_rabbit_field_i16(int16_t value);
void *xl_rabbit_field_u16(uint16_t value);
void *xl_rabbit_field_i32(int32_t value);
void *xl_rabbit_field_u32(uint32_t value);
void *xl_rabbit_field_i64(int64_t value);
void *xl_rabbit_field_u64(uint64_t value);
void *xl_rabbit_field_f32(float value);
void *xl_rabbit_field_f64(double value);
void *xl_rabbit_field_timestamp(uint64_t value);
void *xl_rabbit_field_decimal(uint8_t scale, uint32_t value);
void *xl_rabbit_field_void(void);
void *xl_rabbit_field_text(const char *data, size_t size);
void *xl_rabbit_field_bytes(const char *data, size_t size);
void *xl_rabbit_field_container(int table, int count, size_t key_bytes);
/* An aggregate accepts entries until its declared count is reached. Complete
   aggregates retain their children and can be used as values or arguments. */
int xl_rabbit_field_append(void *container, const char *key, size_t key_size, void *value);
void xl_rabbit_field_release(void *field);
int xl_rabbit_field_kind(void *field);
int xl_rabbit_field_count(void *field);
void *xl_rabbit_field_element(void *field, int index);
void xl_rabbit_field_key(void *field, int index, xstrview *out);
int64_t xl_rabbit_field_signed(void *field);
uint64_t xl_rabbit_field_unsigned(void *field);
float xl_rabbit_field_read_f32(void *field);
double xl_rabbit_field_read_f64(void *field);
void xl_rabbit_field_read_decimal(void *field, uint8_t *scale, uint32_t *value);
void xl_rabbit_field_read_text(void *field, xstrview *out);
void xl_rabbit_field_read_bytes(void *field, xbytesview *out);
size_t xl_rabbit_table_encoded_size(void *field);
int xl_rabbit_table_encode_into(void *field, char *data, size_t size, size_t start);
int xl_rabbit_field_encode(void *field, void **data, size_t *length);
int xl_rabbit_field_decode(const char *data, size_t size, size_t start, void **field, size_t *next);
void *xl_rabbit_tables_new(const char *data, size_t size);
void xl_rabbit_tables_free(void *handle);
int xl_rabbit_tables_read(void *handle, size_t start, void **out, size_t *next);
const char *xl_rabbit_field_error(int status);

#endif
