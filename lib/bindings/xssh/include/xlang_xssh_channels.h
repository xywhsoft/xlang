#ifndef XLANG_XSSH_CHANNELS_H
#define XLANG_XSSH_CHANNELS_H

#include "xlang_xssh_channel_io.h"
#include "xlang_xssh_reply_queue.h"

typedef struct XL6SshChannels XL6SshChannels;
typedef bool* XL6SshChannelsScope;
typedef bool (*XL6SshVisitChannel)(xsshchannel*, void*);
typedef bool (*XL6SshVisitIterator)(xsshchannelsiter*, void*);
typedef void (*XL6SshNotifyRemoved)(uint32, void*);
typedef struct XL6SshRemovedOwner {
    xrtownershipref reference;
    bool (*Hold)(const void*);
    bool (*Drop)(const void*);
} XL6SshRemovedOwner;

typedef struct XL6SshChannelInfo {
    xsshchannelcore Core;
    size_t ReplyCount;
    size_t ReplyCapacity;
    size_t ReplyLimit;
    bool Incoming;
} XL6SshChannelInfo;

extern const XL6_ForeignViewDescriptorV1 xl6SshChannelsPolicy;
int xl6SshChannelsDefaults(xsshchannelsconfig* config);
int xl6SshChannelsCreate(const xsshchannelsconfig* config, XL6SshChannels** output);
int xl6SshChannelsWithPool(const xsshchannelsconfig* config, XL6SshPool* pool, XL6SshChannels** output);
void xl6SshChannelsDrop(XL6SshChannels* channels);
bool xl6SshChannelsClear(XL6SshChannels* channels);
bool xl6SshChannelsOnRemoved(XL6SshChannels* channels, XL6SshNotifyRemoved callback,
                             void* context, const XL6SshRemovedOwner* owner);
bool xl6SshChannelsStopObserving(XL6SshChannels* channels);
size_t xl6SshChannelsCount(const XL6SshChannels* channels);
int xl6SshChannelsOpen(XL6SshChannels* channels, uint32* local);
int xl6SshChannelsAccept(XL6SshChannels* channels, const void* input, size_t length, const XL6SshRange* range, uint32* local);
bool xl6SshChannelsGet(XL6SshChannels* channels, uint32 local, XL6SshVisitChannel visit, void* context);
void xl6SshChannelsConstGet(const XL6SshChannels* channels, uint32 local, bool* found, XL6SshChannelInfo* result);
void xl6SshChannelsResolve(XL6SshChannels* channels, uint32 local, bool* found, xsshchannelcore* core, size_t* replies);
bool xl6SshChannelsRemove(XL6SshChannels* channels, uint32 local);
bool xl6SshChannelsDiscard(XL6SshChannels* channels, uint32 local);
bool xl6SshChannelsIterBegin(XL6SshChannels* channels, XL6SshVisitIterator visit, void* context);
void xl6SshChannelsIterNext(xsshchannelsiter* iterator, bool* found, uint32* local, XL6SshChannelInfo* result);
bool xl6SshChannelsIterEnd(xsshchannelsiter* iterator);
int xl6SshChannelInfo(const xsshchannel* channel, XL6SshChannelInfo* result);
int xl6SshChannelConfirm(xsshchannel* channel, uint32 sender, uint32 window, uint32 maxPacket);
int xl6SshChannelFail(xsshchannel* channel, uint32 reason);
int xl6SshChannelAccept(xsshchannel* channel);
int xl6SshChannelReject(xsshchannel* channel, uint32 reason);
int xl6SshChannelCloseSend(xsshchannel* channel);
int xl6SshChannelCloseReceive(xsshchannel* channel);
int xl6SshChannelPush(xsshchannel* channel, uint64 token);
int xl6SshChannelPop(xsshchannel* channel, uint64* token);

static inline int xl6SshChannelsAcceptAll(XL6SshChannels* channels, const void* input, size_t length, uint32* local)
{
    return xl6SshChannelsAccept(channels, input, length, NULL, local);
}

#endif
