#pragma once
#include <__xl_runtime/xrt_decl.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct xl_nn_pollset xl_nn_pollset;
typedef struct xl_nn_socket xl_nn_socket;

const char *xl_nn_error(int code);
int xl_nn_open(int protocol, int ms, int max_bytes, xl_nn_socket **out);
void xl_nn_close(xl_nn_socket *s);
int xl_nn_attach(xl_nn_socket *s, int bind, const char *address, size_t length, int *id);
int xl_nn_detach(xl_nn_socket *s, int id);
int xl_nn_option(xl_nn_socket *s, int option, int value);
int xl_nn_filter(xl_nn_socket *s, int remove, const char *data, size_t length);
int xl_nn_poll(xl_nn_socket *s, int write, int ms);
xl_nn_pollset *xl_nn_pollset_new(void);
void xl_nn_pollset_free(xl_nn_pollset *set);
int xl_nn_pollset_add(xl_nn_pollset *set, xl_nn_socket *s, int events);
int xl_nn_pollset_wait(xl_nn_pollset *set, int ms);
int xl_nn_pollset_events(xl_nn_pollset *set, int index);
int xl_nn_send(xl_nn_socket *s, const char *data, size_t length);
int xl_nn_receive(xl_nn_socket *s);
xbytesview xl_nn_message(xl_nn_socket *s);
void xl_nn_clear(xl_nn_socket *s);

#ifdef __cplusplus
}
#endif
