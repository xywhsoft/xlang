#ifndef XLANG_RABBITMQ_WIRE_ABI_H
#define XLANG_RABBITMQ_WIRE_ABI_H

#include <stddef.h>
#include <stdint.h>
#include <__xl_runtime/xrt_decl.h>

const char *xl_rabbit_version(void);
uint32_t xl_rabbit_version_number(void);
const char *xl_rabbit_constant_name(int code);
int xl_rabbit_hard_error(int code);
const char *xl_rabbit_method_name(unsigned int id);
int xl_rabbit_method_content(unsigned int id);
int xl_rabbit_wire_encode(unsigned int id, int properties, void *fields, void **data, size_t *size);
int xl_rabbit_wire_decode(unsigned int id, int properties, const char *data, size_t size, int exact, void **out);

void *xl_rabbit_frame_new(void);
void xl_rabbit_frame_free(void *decoder);
int xl_rabbit_frame_tune(void *decoder, int channels, int frame_max);
int xl_rabbit_frame_input(void *decoder, const char *data, size_t size, size_t offset,
                          int *kind, int *channel, unsigned int *id, uint64_t *length);
int xl_rabbit_frame_fields(void *decoder, void **fields);
void xl_rabbit_frame_data(void *decoder, xbytesview *out);
int xl_rabbit_frame_finish(void *decoder);
void xl_rabbit_frame_release(void *decoder);
int xl_rabbit_frame_pack(int kind, int channel, unsigned int id, uint64_t length,
                         const char *payload, size_t size, void **data, size_t *total);

/* Dedicated protocol connection. Do not mix with the channel dispatcher. */
void *xl_rabbit_protocol_native(void *primary);
int xl_rabbit_protocol_fd(void *connection);
int xl_rabbit_protocol_send(void *connection, int kind, int channel, unsigned id,
                            uint64_t length, const char *payload, size_t size);
int xl_rabbit_protocol_rpc(void *connection, void *reader, int channel, unsigned method,
                           void *fields, const unsigned *expected, size_t count);
int xl_rabbit_protocol_wait(void *connection, void *reader, int channel, unsigned method,
                            int timeout_ms, int confirm);
void xl_rabbit_protocol_info(void *reader, int *kind, int *channel, unsigned *id, uint64_t *length);
void xl_rabbit_protocol_release(void *connection, void *reader);

int xl_rabbit_protocol_consume(void *connection, void *reader, int timeout_ms,
                               void **item, int *channel, uint64_t *tag, int *again);
void xl_rabbit_envelope_part(void *item, int part, xbytesview *out);
void xl_rabbit_envelope_free(void *item);

#endif
