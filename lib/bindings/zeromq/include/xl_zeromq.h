#pragma once
#include <__xl_runtime/xrt_decl.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct xl_zmq_context xl_zmq_context;
typedef struct xl_zmq_pollset xl_zmq_pollset;
typedef struct xl_zmq_socket xl_zmq_socket;
typedef struct XlZmqPart {
    const char *data;
    size_t size;
} XlZmqPart;

const char *xl_zmq_error(int code);
int xl_zmq_new(int threads, xl_zmq_context **out);
void xl_zmq_release(xl_zmq_context *ctx);
int xl_zmq_shutdown(xl_zmq_context *ctx);
int xl_zmq_open(xl_zmq_context *ctx, int kind, int timeout, int max_bytes, int max_parts, xl_zmq_socket **out);
void xl_zmq_close(xl_zmq_socket *s);
int xl_zmq_endpoint(xl_zmq_socket *s, int action, const char *endpoint, size_t length);
const char *xl_zmq_last(xl_zmq_socket *s);
int xl_zmq_filter(xl_zmq_socket *s, int option, const char *data, size_t length);
int xl_zmq_linger(xl_zmq_socket *s, int ms);
int xl_zmq_poll(xl_zmq_socket *s, int write, int ms);
xl_zmq_pollset *xl_zmq_pollset_new(void);
void xl_zmq_pollset_free(xl_zmq_pollset *set);
int xl_zmq_pollset_add(xl_zmq_pollset *set, xl_zmq_socket *s, int events);
int xl_zmq_pollset_wait(xl_zmq_pollset *set, int ms);
int xl_zmq_pollset_events(xl_zmq_pollset *set, int index);
int xl_zmq_send(xl_zmq_socket *s, const XlZmqPart *parts, int count);
int xl_zmq_receive(xl_zmq_socket *s, int *count);
xbytesview xl_zmq_part(xl_zmq_socket *s, int index);
void xl_zmq_clear(xl_zmq_socket *s);

#ifdef __cplusplus
}
#endif
