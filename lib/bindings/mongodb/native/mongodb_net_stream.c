#include "mongodb_internal.h"
#include "../include/mongodb_binding_abi.h"

/* A stream belongs either to the caller or to this handshake. A failed
 * handshake drops the whole chain, leaving only a copy of the driver error. */
typedef struct {
    mongoc_stream_t *stream;
    char hostname[254];
    bson_error_t error;
    int pending;
    bool ready;
} MongoTlsHandshake;

static bool mongo_tls_name(xbytesview name)
{
    if (!name.Data || !name.Size || name.Size > 253) return false;
    size_t label = 0;
    for (size_t i = 0; i < name.Size; ++i) {
        unsigned char c = name.Data[i];
        if (c == '.') {
            if (!label || name.Data[i - 1] == '-') return false;
            label = 0;
            continue;
        }
        if ((c < '0' || c > '9') && (c < 'a' || c > 'z') &&
            (c < 'A' || c > 'Z') && !(c == '-' && label)) return false;
        if (++label > 63) return false;
    }
    return label && name.Data[name.Size - 1] != '-';
}

API void *xl_mongo_tls_open(void)
{
    return calloc(1, sizeof(MongoTlsHandshake));
}

API int xl_mongo_tls_start(void *handle, void *base, xbytesview name)
{
    MongoTlsHandshake *h = handle;
    if (!h || !base || h->hostname[0]) return 0;
    if (!mongo_tls_name(name)) return -1;
    /* Wrapping buffered streams would hide prefetched bytes from polling.
     * One adapter layer also keeps socket options and errno unambiguous. */
    if (mongoc_stream_get_base_stream(base) != base) return -2;
    mongoc_ssl_opt_t options = *mongoc_ssl_opt_get_default();
    memcpy(h->hostname, name.Data, name.Size);
    h->hostname[name.Size] = 0;
    h->stream = mongoc_stream_tls_new_with_hostname(base, h->hostname, &options, 1);
    return h->stream != NULL;
}

API int xl_mongo_tls_advance(void *handle, int ms, bool block)
{
    MongoTlsHandshake *h = handle;
    /* The pinned blocking implementation multiplies milliseconds by 1000
     * before widening to int64. Bound both entry points consistently. */
    if (!h || !h->stream || ms < 0 || ms > 2147483) return -1;
    if (h->ready) return 0;
    int events = 0;
    memset(&h->error, 0, sizeof(h->error));
    /* In 2.5.10 get_tls_stream assumes the chain contains a TLS layer.
     * Only call it on the successful result of the TLS constructor. */
    if (mongoc_stream_get_tls_stream(h->stream) == h->stream) {
        h->ready = block
            ? mongoc_stream_tls_handshake_block(h->stream, h->hostname, ms, &h->error)
            : mongoc_stream_tls_handshake(h->stream, h->hostname, ms, &events, &h->error);
    }
    h->pending = (events & POLLIN ? 1 : 0) | (events & POLLOUT ? 2 : 0);
    if (h->ready) return 0;
    if (h->pending) return h->pending;
    mongoc_stream_destroy(h->stream);
    h->stream = NULL;
    return -1;
}

API int xl_mongo_tls_wait(void *handle, int ms)
{
    MongoTlsHandshake *h = handle;
    if (!h || !h->stream || h->ready || !h->pending || ms < 0) return -1;
    void *poll = xl_mongo_net_poll(1);
    if (!poll) return -1;
    int result = -1;
    if (xl_mongo_poll_add(poll, h->stream, h->pending) && xl_mongo_poll_wait(poll, ms) >= 0)
        result = xl_mongo_poll_events(poll, 0);
    xl_mongo_poll_close(poll);
    return result;
}

API const char *xl_mongo_tls_message(void *handle)
{
    MongoTlsHandshake *h = handle;
    /* Platform diagnostics may use the system code page. */
    if (h && h->error.message[0] &&
        bson_utf8_validate(h->error.message, strlen(h->error.message), false)) return h->error.message;
    return "TLS handshake failed or is no longer active";
}

API void *xl_mongo_tls_take(void *handle)
{
    MongoTlsHandshake *h = handle;
    if (!h || !h->ready) return NULL;
    mongoc_stream_t *result = h->stream;
    h->stream = NULL;
    return result;
}

API void xl_mongo_tls_close(void *handle)
{
    MongoTlsHandshake *h = handle;
    if (!h) return;
    if (h->stream) mongoc_stream_destroy(h->stream);
    free(h);
}

/* The TLS destructor sends the closing alert before releasing its socket. */
API void xl_mongo_tls_release(void *stream)
{
    if (stream) mongoc_stream_destroy(stream);
}

/* The socket stream takes ownership of socket, and the optional buffered
 * stream owns the socket stream. Only the outermost stream can be destroyed. */
API bool xl_mongo_net_close(void *handle)
{
    mongoc_stream_t *stream = handle;
    if (!stream) return true;
    int rc = mongoc_stream_close(stream);
    mongoc_stream_destroy(stream);
    return rc == 0;
}

API bool xl_mongo_net_flush(void *handle)
{
    return handle && mongoc_stream_flush(handle) == 0;
}

API bool xl_mongo_net_closed(void *handle)
{
    return !handle || mongoc_stream_check_closed(handle);
}

API bool xl_mongo_net_timeout(void *handle)
{
    return handle && mongoc_stream_timed_out(handle);
}

API bool xl_mongo_net_retry(void *handle)
{
    return handle && mongoc_stream_should_retry(handle);
}

API int xl_mongo_net_error(void *handle)
{
    if (!handle) return -1;
    mongoc_stream_t *base = mongoc_stream_get_base_stream(handle);
    mongoc_socket_t *borrowed = mongoc_stream_socket_get_socket((mongoc_stream_socket_t *)base);
    return borrowed ? mongoc_socket_errno(borrowed) : -1;
}

API bool xl_mongo_net_option(void *handle, int level, int name, xbytesview value)
{
    /* Buffered streams in 2.5.10 have no setsockopt method. Target the
     * owned socket stream or the driver will report success without effect. */
    return handle && value.Data && value.Size && value.Size <= (1u << 26) &&
           mongoc_stream_setsockopt(mongoc_stream_get_base_stream(handle), level, name,
                                    (void *)value.Data, (mongoc_socklen_t)value.Size) == 0;
}

API bool xl_mongo_net_nodelay(void *handle, bool enabled)
{
    int flag = enabled;
    return xl_mongo_net_option(handle, IPPROTO_TCP, TCP_NODELAY,
                               (xbytesview){(const uint8_t *)&flag, sizeof(flag)});
}

API int xl_mongo_net_io(void *handle, void *parts, int minimum, int ms)
{
    MongoParts *batch = parts;
    if (!handle || !batch || batch->submitted || batch->added != batch->count || ms < -1 ||
        minimum < 0 || (size_t)minimum > batch->total || (batch->writing && minimum)) return -1;
    if (!batch->used) {
        batch->submitted = true;
        return 0;
    }
    /* The driver may advance iov_base and reduce iov_len while satisfying
     * min_bytes. Only give it a copy of the descriptors. The original bases
     * are needed for result slices and must remain valid for free(). */
    mongoc_iovec_t *iov = calloc((size_t)batch->used, sizeof(*iov));
    if (!iov) return -2;
    memcpy(iov, batch->vectors, (size_t)batch->used * sizeof(*iov));
    batch->submitted = true;
    ssize_t n = batch->writing
        ? mongoc_stream_writev(handle, iov, (size_t)batch->used, ms)
        : mongoc_stream_readv(handle, iov, (size_t)batch->used, (size_t)minimum, ms);
    free(iov);
    if (n < 0 || (size_t)n > batch->total) {
        if (!batch->writing) mongo_parts_limit(batch, 0);
        return -1;
    }
    if (!batch->writing) mongo_parts_limit(batch, (size_t)n);
    return (int)n;
}
