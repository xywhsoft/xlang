#pragma once
#include <__xl_runtime/xrt_decl.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct xl_pa_context xl_pa_context;
typedef struct xl_pa_stream xl_pa_stream;
xl_pa_context *xl_pa_init(void);
void xl_pa_shutdown(xl_pa_context *ctx);
int xl_pa_count(xl_pa_context *ctx);
int xl_pa_default(xl_pa_context *ctx, int input);
const char *xl_pa_name(xl_pa_context *ctx, int id);
int xl_pa_info(xl_pa_context *ctx, int id, int field);
const char *xl_pa_error(int status);
int xl_pa_supports(xl_pa_context *ctx, int id, int input, int rate, int channels);
xl_pa_stream *xl_pa_open(xl_pa_context *ctx, int id, int input, int rate, int channels, int block);
int xl_pa_close(xl_pa_stream *stream);
int xl_pa_start(xl_pa_stream *stream);
int xl_pa_stop(xl_pa_stream *stream, int abort);
int xl_pa_active(xl_pa_stream *stream);
int xl_pa_available(xl_pa_stream *stream);
double xl_pa_time(xl_pa_stream *stream);
double xl_pa_latency(xl_pa_stream *stream);
int xl_pa_write(xl_pa_stream *stream, const char *data, size_t size);
int xl_pa_read(xl_pa_stream *stream, int frames);
xbytesview xl_pa_samples(xl_pa_stream *stream);

#ifdef __cplusplus
}
#endif
