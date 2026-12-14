/* XRT publishes two borrowed cursors into the immutable input. Keep a
 * single reply reference for both. A failed read preserves the previous role. */
struct XL6RedisRole {
    xredisreply* Source;
    xredisroleinfo Value;
};

int xl6RedisRoleLimitsInit(xredisrolelimits* output)
{
    return xredisRoleLimitsInit(output);
}

int xl6RedisRoleAllocate(XL6RedisRole** output)
{
    *output = xrtCalloc(1, sizeof(**output));
    return *output ? 0 : -1;
}

void xl6RedisRoleClear(XL6RedisRole* role)
{
    if (role->Source) xredisReplyRelease(role->Source);
    *role = (XL6RedisRole){0};
}

void xl6RedisRoleDestroy(XL6RedisRole* role)
{
    if (!role) return;
    xl6RedisRoleClear(role);
    xrtFree(role);
}

int xl6RedisRoleRead(XL6RedisRole* role, xredisreply* reply, const xredisrolelimits* limits, int* status)
{
    xredisroleinfo value;
    *status = xredisRoleRead(reply, limits, &value);
    if (*status == XREDIS_ROLE_ERROR) return 0;
    if (*status == XREDIS_ROLE_VALUE) {
        if (!xredisReplyRetain(reply)) return 0;
        xl6RedisRoleClear(role);
        role->Source = reply;
        role->Value = value;
    }
    return 1;
}

static XL6RedisRoleCursor roleCursor(const xredisrolecursor* cursor)
{
    return (XL6RedisRoleCursor){cursor->Next, cursor->Remaining, cursor->Kind};
}

int xl6RedisRoleInfo(XL6RedisRole* role, XL6RedisRoleInfo* output, xbytesview* masterHost, xbytesview* linkText)
{
    if (!role->Source) {
        xrtSetErrorInfo(XERR_STATE, "xrt.redis", XREDIS_CLIENT_STATE, "read a ROLE value first");
        return 0;
    }
    const xredisroleinfo* value = &role->Value;
    *output = (XL6RedisRoleInfo){value->Kind, value->Offset, value->MasterPort, value->Link,
        roleCursor(&value->Replicas), roleCursor(&value->Monitored)};
    *masterHost = value->MasterHost;
    *linkText = value->LinkText;
    return 1;
}

/* XRT distinguishes exhaustion from a bad cursor by leaving the error alone. */
static int roleAdvance(bool found, xerror* saved)
{
    if (!found && xrtGetError()) {
        xrtErrorFree(saved);
        return 0;
    }
    if (saved) xrtSetErrorTake(saved);
    return 1;
}

int xl6RedisRoleReplicaNext(XL6RedisRole* role, bool* found, XL6RedisRoleReplica* output, xbytesview* host)
{
    xredisrolereplica replica;
    xerror* saved = xrtTakeError();
    *found = xredisRoleReplicaNext(&role->Value.Replicas, &replica);
    if (!roleAdvance(*found, saved)) return 0;
    *output = *found ? (XL6RedisRoleReplica){replica.Port, replica.Offset} : (XL6RedisRoleReplica){0};
    *host = *found ? replica.Host : (xbytesview){0};
    return 1;
}

int xl6RedisRoleMasterNext(XL6RedisRole* role, bool* found, xbytesview* name)
{
    *name = (xbytesview){0};
    xerror* saved = xrtTakeError();
    *found = xredisRoleMasterNext(&role->Value.Monitored, name);
    return roleAdvance(*found, saved);
}

static bool releaseRole(void* raw) { xl6RedisRoleDestroy(raw); return true; }
REDIS_POLICY(Role, "xredis.role", releaseRole, 0);
