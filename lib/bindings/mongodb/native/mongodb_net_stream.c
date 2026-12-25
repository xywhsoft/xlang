#include "mongodb_internal.h"
#include "../include/mongodb_binding_abi.h"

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
