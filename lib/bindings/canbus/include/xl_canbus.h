#pragma once

#include <stdint.h>
#include <__xl_runtime/xrt_decl.h>

#ifdef __cplusplus
extern "C" {
#endif

int xlcan_available(void);
int xlcan_open(const char *name, int fd_mode, void **out);
void xlcan_close(void *handle);
int xlcan_filter(void *handle, int id, int extended, int mask);
int xlcan_send(void *handle, int timeout, int id, int extended, int fd, int flags,
               const char *data, size_t length);
int xlcan_receive(void *handle, int timeout, int *id, int *extended, int *fd, int *flags, int64_t *timestamp);
xbytesview xlcan_payload(void *handle);

#ifdef __cplusplus
}
#endif
