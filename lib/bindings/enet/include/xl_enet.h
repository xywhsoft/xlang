#pragma once
#include <__xl_runtime/xrt_decl.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct xl_enet_host xl_enet_host;

const char *xl_enet_error(int code);
int xl_enet_open(const char *ip, int port, int peers, int channels, int packet_limit,
                 int queue_limit, int compress, int checksum, xl_enet_host **out);
void xl_enet_close(xl_enet_host *host);
int xl_enet_port(xl_enet_host *host);
int xl_enet_connect(xl_enet_host *host, const char *name, int port, int channels, size_t data);
size_t xl_enet_id(xl_enet_host *host);
const char *xl_enet_address(xl_enet_host *host);
int xl_enet_remote_port(xl_enet_host *host);
size_t xl_enet_stat(xl_enet_host *host, int field);
void xl_enet_flush(xl_enet_host *host);
int xl_enet_service(xl_enet_host *host, int timeout);
size_t xl_enet_data(xl_enet_host *host);
int xl_enet_channel(xl_enet_host *host);
int xl_enet_flags(xl_enet_host *host);
xbytesview xl_enet_payload(xl_enet_host *host);
void xl_enet_clear(xl_enet_host *host);
int xl_enet_state(xl_enet_host *host, size_t id);
int xl_enet_channels(xl_enet_host *host, size_t id);
int xl_enet_rtt(xl_enet_host *host, size_t id);
int xl_enet_timeout(xl_enet_host *host, size_t id, int limit, int minimum, int maximum);
int xl_enet_ping(xl_enet_host *host, size_t id);
int xl_enet_disconnect(xl_enet_host *host, size_t id, size_t data, int mode);
int xl_enet_send(xl_enet_host *host, size_t id, int channel, int flags, const char *data, size_t length);

#ifdef __cplusplus
}
#endif
