#ifndef XLANG_XREDIS_H
#define XLANG_XREDIS_H

#include <xrt.h>
#define XREDIS_MODULE_XREDIS_DIAL
#define XREDIS_MODULE_XREDIS_WATCH
#define XREDIS_MODULE_XREDIS_TLS_AUTH
#define XREDIS_MODULE_XREDIS_POOL_WATCH
#define XREDIS_MODULE_XREDIS_POOL_TRANSACTION
#define XREDIS_MODULE_XREDIS_POOL_SHARED_ASKING
#define XREDIS_MODULE_XREDIS_POOL_SHARED_CONNECT
#define XREDIS_MODULE_XREDIS_SUBSCRIBER_NOTIFY
#define XREDIS_MODULE_XREDIS_SUBSCRIPTION_SESSION
#define XREDIS_MODULE_XREDIS_TRACKING
#define XREDIS_MODULE_XREDIS_ROLE_CLIENT
#define XREDIS_MODULE_XREDIS_SENTINEL_EVENTS
#define XREDIS_MODULE_XREDIS_CLUSTER_TOPOLOGY
#define XREDIS_MODULE_XREDIS_CLUSTER_ROUTE
#define XREDIS_MODULE_XREDIS_CLUSTER_NODES
#define XREDIS_MODULE_XREDIS_CLUSTER_REFRESH
#define XREDIS_MODULE_XREDIS_CLUSTER_CLIENT_SYNC
#include "../vendor/xredis.h"

/* @c_output reads an int status. Widen only the bool, preserving the XRT
 * diagnostic and the caller's original buffer. No outputs are valid on failure. */
static inline int xl6RedisCommandSize(const xbytesview* arguments, size_t count, size_t* required)
{
    return xredisCommandSize(arguments, count, required);
}

static inline int xl6RedisCommandWrite(void* output, size_t capacity, const xbytesview* arguments,
                                     size_t count, size_t* written)
{
    return xredisCommandWrite(output, capacity, arguments, count, written);
}

#endif
