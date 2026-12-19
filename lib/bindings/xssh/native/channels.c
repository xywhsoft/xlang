#include "xlang_xssh_channels.h"

typedef struct XL6SshObserver {
    XL6SshNotifyRemoved callback;
    void* context;
    XL6SshRemovedOwner owner;
} XL6SshObserver;

struct XL6SshChannels {
    xsshchannels native;
    XL6SshPool* pool;
    XL6SshObserver observer;
    bool active;
};

static void notifyRemoved(xsshchannels* native, uint32 local, void* context)
{
    (void)native;
    XL6SshChannels* channels = context;
    XL6SshObserver observer = channels->observer;
    observer.callback(local, observer.context);
}

static bool releaseObserver(const XL6SshRemovedOwner* owner)
{
    if (!owner->Drop) return true;
    xerror* earlier = xrtTakeError();
    bool ok = owner->Drop(owner->reference.Data);
    if (earlier) {
        xrtErrorFree(xrtTakeError());
        xrtSetErrorTake(earlier);
    }
    return ok;
}

bool xl6SshChannelsOnRemoved(XL6SshChannels* channels, XL6SshNotifyRemoved callback,
                             void* context, const XL6SshRemovedOwner* owner)
{
    XL6SshObserver next = {0};
    if (callback) {
        if (!owner || !owner->reference.Data || !owner->reference.Ops || !owner->Hold || !owner->Drop) {
            xrtSetErrorKind(XERR_ARGUMENT);
            return false;
        }
        if (!owner->Hold(owner->reference.Data)) return false;
        next = (XL6SshObserver){callback, context, *owner};
    }
    xrtownershipscope mutation = {0};
    if (!xrtOwnershipMutationBegin(&mutation)) {
        releaseObserver(&next.owner);
        return false;
    }
    bool installed = xrtSshChannelsOnRemoved(&channels->native, callback ? notifyRemoved : NULL, callback ? channels : NULL);
    XL6SshObserver retired = installed ? channels->observer : next;
    if (installed) channels->observer = next;
    bool ended = xrtOwnershipScopeEnd(&mutation);
    return releaseObserver(&retired.owner) && ended && installed;
}

bool xl6SshChannelsStopObserving(XL6SshChannels* channels)
{
    return !channels->observer.callback || xl6SshChannelsOnRemoved(channels, NULL, NULL, NULL);
}

bool xl6SshChannelsClear(XL6SshChannels* channels)
{
    if (!xl6SshChannelsStopObserving(channels)) return false;
    if (channels->native.Initialized) xrtSshChannelsClear(&channels->native);
    xl6SshPoolDrop(channels->pool);
    channels->pool = NULL;
    return true;
}

static bool destroyChannels(void* raw)
{
    if (!raw) return true;
    if (!xl6SshChannelsClear(raw)) return false;
    xrtFree(raw);
    return true;
}

void xl6SshChannelsDrop(XL6SshChannels* channels)
{
    (void)destroyChannels(channels);
}

static bool traceChannels(const void* raw, XL6_ModuleOwnershipVisit visit, void* context)
{
    const XL6SshChannels* channels = raw;
    return !channels->observer.callback || visit(channels->observer.owner.reference, context);
}

static bool beginChannels(void* raw, void* scope)
{
    XL6SshChannels* channels = raw;
    if (channels->active || !channels->native.Initialized) {
        xrtSetErrorKind(XERR_STATE);
        return false;
    }
    channels->active = true;
    *(bool**)scope = &channels->active;
    return true;
}

static bool endChannels(void* scope)
{
    **(bool**)scope = false;
    return true;
}

static bool busyChannels(const void* raw)
{
    return ((const XL6SshChannels*)raw)->active;
}

const XL6_ForeignViewDescriptorV1 xl6SshChannelsPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xssh.channels", .watchAlignment = 1,
    .callBytes = sizeof(bool*), .callAlignment = _Alignof(bool*),
    .CallBegin = beginChannels, .CallEnd = endChannels, .Busy = busyChannels,
    .TraceRaw = traceChannels, .Destroy = destroyChannels, .DestroyUnadopted = destroyChannels,
    .flags = XL6_FOREIGN_VIEW_DEFER_ACTIVE_DESTROY | XL6_FOREIGN_VIEW_DESTROY_OWNS_NATIVE_SCOPE
};

int xl6SshChannelsDefaults(xsshchannelsconfig* config)
{
    xrtSshChannelsConfigInit(config);
    return 0;
}

int xl6SshChannelsCreate(const xsshchannelsconfig* config, XL6SshChannels** output)
{
    return xl6SshChannelsWithPool(config, NULL, output);
}

int xl6SshChannelsWithPool(const xsshchannelsconfig* config, XL6SshPool* pool, XL6SshChannels** output)
{
    *output = NULL;
    XL6SshChannels* channels = xrtCalloc(1, sizeof(*channels));
    if (!channels) return -1;
    xnetbufpool* native = pool ? xl6SshPoolAcquire(pool) : NULL;
    if (pool && !native) {
        xrtFree(channels);
        return -1;
    }
    if (!xrtSshChannelsInit(&channels->native, native, config)) {
        xl6SshPoolDrop(pool);
        xrtFree(channels);
        return -1;
    }
    channels->pool = pool;
    *output = channels;
    return 0;
}

size_t xl6SshChannelsCount(const XL6SshChannels* channels)
{
    return xrtSshChannelsCount(&channels->native);
}

int xl6SshChannelsOpen(XL6SshChannels* channels, uint32* local)
{
    xsshchannel* channel = NULL;
    int code = xrtSshChannelsOpen(&channels->native, &channel);
    *local = code == XSSH_OK ? channel->Core.Local : 0;
    return code;
}

int xl6SshChannelsAccept(XL6SshChannels* channels, const void* input, size_t length, const XL6SshRange* range, uint32* local)
{
    *local = 0;
    xbytesview payload;
    if (!xl6SshMessagePayload(input, length, range, &payload)) return XSSH_ERROR_ARGUMENT;
    xsshchannelopen request;
    int code = xrtSshChannelOpenRead(payload, &request);
    if (code != XSSH_OK) return code;
    xsshchannel* channel = NULL;
    code = xrtSshChannelsAccept(&channels->native, &request, &channel);
    if (code == XSSH_OK) *local = channel->Core.Local;
    return code;
}

bool xl6SshChannelsGet(XL6SshChannels* channels, uint32 local, XL6SshVisitChannel visit, void* context)
{
    xsshchannel* channel = xrtSshChannelsGet(&channels->native, local);
    return channel && visit && visit(channel, context);
}

int xl6SshChannelInfo(const xsshchannel* channel, XL6SshChannelInfo* result)
{
    *result = (XL6SshChannelInfo){0};
    if (!channel) return -1;
    result->Core = channel->Core;
    result->ReplyCount = xrtSshReplyQueueCount(&channel->Replies);
    result->ReplyCapacity = channel->ReplyCapacity;
    result->ReplyLimit = channel->ReplyLimit;
    result->Incoming = channel->Incoming;
    return 0;
}

void xl6SshChannelsConstGet(const XL6SshChannels* channels, uint32 local, bool* found, XL6SshChannelInfo* result)
{
    const xsshchannel* channel = xrtSshChannelsConstGet(&channels->native, local);
    *found = xl6SshChannelInfo(channel, result) == 0;
}

void xl6SshChannelsResolve(XL6SshChannels* channels, uint32 local, bool* found, xsshchannelcore* core, size_t* replies)
{
    xsshchannelcore* state = NULL;
    xsshreplyqueue* queue = NULL;
    *found = xrtSshChannelsResolve(&channels->native, local, &state, &queue);
    *core = *found ? *state : (xsshchannelcore){0};
    *replies = *found ? xrtSshReplyQueueCount(queue) : 0;
}

bool xl6SshChannelsRemove(XL6SshChannels* channels, uint32 local)
{
    return xrtSshChannelsRemove(&channels->native, local);
}

bool xl6SshChannelsDiscard(XL6SshChannels* channels, uint32 local)
{
    return xrtSshChannelsDiscard(&channels->native, local);
}

bool xl6SshChannelsIterBegin(XL6SshChannels* channels, XL6SshVisitIterator visit, void* context)
{
    xsshchannelsiter iterator = {0};
    if (!visit || !xrtSshChannelsIterBegin(&channels->native, &iterator)) return false;
    bool ok = visit(&iterator, context);
    if (iterator.Active) xrtSshChannelsIterEnd(&iterator);
    return ok;
}

void xl6SshChannelsIterNext(xsshchannelsiter* iterator, bool* found, uint32* local, XL6SshChannelInfo* result)
{
    *local = 0;
    xsshchannel* channel = iterator->Active ? xrtSshChannelsIterNext(iterator, local) : NULL;
    *found = xl6SshChannelInfo(channel, result) == 0;
}

bool xl6SshChannelsIterEnd(xsshchannelsiter* iterator)
{
    if (!iterator->Active) return false;
    xrtSshChannelsIterEnd(iterator);
    return true;
}

int xl6SshChannelConfirm(xsshchannel* channel, uint32 sender, uint32 window, uint32 maxPacket)
{
    xsshchannelconfirmation message = {
        .Recipient = channel->Core.Local, .Sender = sender, .Window = window, .MaxPacket = maxPacket
    };
    return xrtSshChannelCoreConfirmationCommit(&channel->Core, &message);
}

int xl6SshChannelFail(xsshchannel* channel, uint32 reason)
{
    xsshchannelopenfailure message = {.Recipient = channel->Core.Local, .Reason = reason};
    return xrtSshChannelCoreFailureCommit(&channel->Core, &message);
}

int xl6SshChannelAccept(xsshchannel* channel)
{
    return xrtSshChannelCoreAcceptCommit(&channel->Core);
}

int xl6SshChannelReject(xsshchannel* channel, uint32 reason)
{
    return xrtSshChannelCoreRejectCommit(&channel->Core, reason);
}

int xl6SshChannelCloseSend(xsshchannel* channel)
{
    return xrtSshChannelCoreCloseSendCommit(&channel->Core);
}

int xl6SshChannelCloseReceive(xsshchannel* channel)
{
    return xrtSshChannelCoreCloseReceiveCommit(&channel->Core, channel->Core.Local);
}

int xl6SshChannelPush(xsshchannel* channel, uint64 token)
{
    return xrtSshReplyQueuePush(&channel->Replies, token);
}

int xl6SshChannelPop(xsshchannel* channel, uint64* token)
{
    return xl6SshReplyQueuePop(&channel->Replies, token);
}
