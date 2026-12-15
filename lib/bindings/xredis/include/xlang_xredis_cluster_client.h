#ifndef XLANG_XREDIS_CLUSTER_CLIENT_H
#define XLANG_XREDIS_CLUSTER_CLIENT_H

typedef struct XL6RedisClusterClient XL6RedisClusterClient;
typedef struct XL6RedisClusterClientConfig {
    size_t Size, MaxRequests, MaxCommandBytes, MaxStorageBytes, MaxSteps;
    int64 RefreshMin, RefreshRetryMax;
    xredisclusterrefreshconfig Refresh;
    XL6RedisClusterRouteConfig Route;
} XL6RedisClusterClientConfig;

typedef struct XL6RedisClusterClientResult {
    size_t Size;
    xredisclusterclientstatus Status;
    uint64 Generation;
    double QueueSeconds, TotalSeconds;
    bool RouteObserved, RefreshObserved;
    xredisclusterrefreshstatus RefreshStatus;
    XL6RedisClusterRouteResult Route;
    bool HasNative;
} XL6RedisClusterClientResult;

extern const XL6_ForeignViewDescriptorV1 xl6RedisClusterClientPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6RedisClusterClientRequestPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6RedisClusterSignalPolicy;

int xl6RedisClusterClientConfigInit(XL6RedisClusterClientConfig* output);
int xl6RedisClusterClientCreate(xvalue* engine, uint64 affinity, XL6RedisClusterNodes* nodes,
    const xredisclusteraddress* seeds, size_t count, const XL6RedisClusterClientConfig* config,
    XL6RedisClusterClient** output);
int xl6RedisClusterClientRetain(XL6RedisClusterClient* client, XL6RedisClusterClient** output);
void xl6RedisClusterClientRelease(XL6RedisClusterClient* client);
int xl6RedisClusterClientCall(XL6RedisClusterClient* client, uint16 slot,
    const xbytesview* args, size_t count, int64 timeout, XL6RedisRequest* request);
int xl6RedisClusterClientCallSync(XL6RedisClusterClient* client, uint16 slot,
    const xbytesview* args, size_t count, int64 timeout, XL6RedisRequest* request);
int xl6RedisClusterClientReady(XL6RedisClusterClient* client, xfuture** output);
int xl6RedisClusterClientClosed(XL6RedisClusterClient* client, xfuture** output);
int xl6RedisClusterClientSnapshot(XL6RedisClusterClient* client, XL6RedisClusterMapSlot* slot);
bool xl6RedisClusterClientInvalidate(XL6RedisClusterClient* client);
int xl6RedisClusterClientInfo(XL6RedisClusterClient* client, xredisclusterclientinfo* output);
bool xl6RedisClusterClientClose(XL6RedisClusterClient* client);
int xl6RedisClusterSignalPoll(xfuture* future, xredisclusterclientready* output);

int xl6RedisClusterClientRequestAllocate(XL6RedisRequest** output);
int xl6RedisClusterClientWaitResult(XL6RedisRequest* request, int* output);
int xl6RedisClusterClientPoll(XL6RedisRequest* request, XL6RedisClusterClientResult* output);
int xl6RedisClusterClientHosts(XL6RedisRequest* request, xbytesview* host, xbytesview* attemptHost);
int xl6RedisClusterClientNative(XL6RedisRequest* request, XL6RedisRequest** output);
int xl6RedisClusterClientReply(XL6RedisRequest* request, xredisreply** output);
int xl6RedisClusterClientControlReply(XL6RedisRequest* request, xredisreply** output);
bool xl6RedisClusterClientRaiseCause(XL6RedisRequest* request);
bool xl6RedisClusterClientRaiseControlCause(XL6RedisRequest* request);

#endif
