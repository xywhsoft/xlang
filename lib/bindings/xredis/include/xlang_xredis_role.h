#ifndef XLANG_XREDIS_ROLE_H
#define XLANG_XREDIS_ROLE_H

typedef struct XL6RedisRole XL6RedisRole;
extern const XL6_ForeignViewDescriptorV1 xl6RedisRolePolicy;

typedef struct XL6RedisRoleCursor {
    size_t Next, Remaining;
    uint32 Kind;
} XL6RedisRoleCursor;

typedef struct XL6RedisRoleInfo {
    xredisrolekind Kind;
    int64 Offset;
    uint16 MasterPort;
    xredisrolelink Link;
    XL6RedisRoleCursor Replicas, Monitored;
} XL6RedisRoleInfo;

typedef struct XL6RedisRoleReplica {
    uint16 Port;
    int64 Offset;
} XL6RedisRoleReplica;

int xl6RedisRoleLimitsInit(xredisrolelimits* output);
int xl6RedisRoleAllocate(XL6RedisRole** output);
void xl6RedisRoleClear(XL6RedisRole* role);
void xl6RedisRoleDestroy(XL6RedisRole* role);
int xl6RedisRoleRead(XL6RedisRole* role, xredisreply* reply, const xredisrolelimits* limits, int* status);
int xl6RedisRoleInfo(XL6RedisRole* role, XL6RedisRoleInfo* output, xbytesview* masterHost, xbytesview* linkText);
int xl6RedisRoleReplicaNext(XL6RedisRole* role, bool* found, XL6RedisRoleReplica* output, xbytesview* host);
int xl6RedisRoleMasterNext(XL6RedisRole* role, bool* found, xbytesview* name);

#endif
