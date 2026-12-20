#ifndef XLANG_RABBITMQ_CONNECTION_ABI_H
#define XLANG_RABBITMQ_CONNECTION_ABI_H

#include <stddef.h>

typedef struct xl_rabbit_connection_options {
    int socket_timeout_ms;
    int handshake_timeout_ms;
    int rpc_timeout_ms;
    int channel_max;
    int frame_max;
    int heartbeat;
} xl_rabbit_connection_options;

typedef struct xl_rabbit_tls_options {
    int enabled;
    int verify_peer;
    int verify_hostname;
    int default_verify_paths;
    int minimum_version;
    int maximum_version;
    const char *ca_file;
    const char *certificate_file;
    const char *key_file;
    const char *key_password;
} xl_rabbit_tls_options;

void *xl_rabbit_tcp_open(const char *host, int port, int timeout_ms);
/* On success take_ownership consumes the descriptor, otherwise the caller
 * retains it. With take_ownership=0 the connection always uses a duplicate. */
void *xl_rabbit_tcp_from_descriptor(int descriptor, int take_ownership);
int xl_rabbit_tcp_header(void *handle);
int xl_rabbit_tcp_login(void *handle, const char *vhost, const char *user, const char *password,
                        int handshake_ms, int rpc_ms, int channel_max, int frame_max, int heartbeat);
int xl_rabbit_channel_flow(void *handle, int active);
int xl_rabbit_tls_supported(void);
void *xl_rabbit_open_configured(const char *host, int port, const char *user, const char *password,
                               const char *vhost, const xl_rabbit_connection_options *options, int mechanism,
                               const char *identity, void *client_properties, const xl_rabbit_tls_options *tls,
                               const char *key, size_t key_length);
void *xl_rabbit_open_configured_v2(const char *host, int port, const char *user, const char *password,
                                  const char *vhost, const xl_rabbit_connection_options *options, int mechanism,
                                  const char *identity, void *client_properties, const xl_rabbit_tls_options *tls,
                                  const char *key, size_t key_length, const char *engine_key);
int xl_rabbit_tls_auto_init(int enable);
int xl_rabbit_tls_initialize(void);
int xl_rabbit_tls_uninitialize(void);
int xl_rabbit_tls_engine(const char *name);
void xl_rabbit_connection_limits(void *connection, int *channel_max, int *frame_max, int *heartbeat);
int xl_rabbit_connection_properties(void *connection, int server, void **properties);
void xl_rabbit_connection_timeouts(void *connection, int *handshake_ms, int *rpc_ms);
int xl_rabbit_set_rpc_timeout(void *connection, int milliseconds);
int xl_rabbit_update_secret(void *connection, const char *data, size_t length, const char *reason);
int xl_rabbit_connection_socket(void *connection);
int xl_rabbit_shutdown(void *connection, unsigned short reply_code);

#endif
