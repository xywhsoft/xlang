#ifndef XLANG_XSSH_CHANNEL_CORE_H
#define XLANG_XSSH_CHANNEL_CORE_H

#include "xlang_xssh_channel.h"

/* Only the channel numbers, sizes and reason are consumed by the core.
 * Other message fields (names, payload views) stay empty. */
static inline void xl6SshChannelCoreOpenInit(uint32 local, uint32 receive, uint32 receivePacket,
                                             uint32 threshold, bool* ok, xsshchannelcore* core)
{
    *core = (xsshchannelcore){0};
    *ok = xrtSshChannelCoreOpenInit(core, local, receive, receivePacket, threshold);
}

static inline void xl6SshChannelCoreAcceptInit(uint32 local, uint32 sender, uint32 window, uint32 packet,
                                               uint32 receive, uint32 receivePacket, uint32 threshold,
                                               bool* ok, xsshchannelcore* core)
{
    xsshchannelopen message = {.Sender = sender, .Window = window, .MaxPacket = packet};
    *core = (xsshchannelcore){0};
    *ok = xrtSshChannelCoreAcceptInit(core, local, &message, receive, receivePacket, threshold);
}

static inline int xl6SshChannelCoreClear(const xsshchannelcore* core, xsshchannelcore* result)
{
    *result = *core;
    xrtSshChannelCoreClear(result);
    return 1;
}

static inline uint32 xl6SshChannelCorePhase(const xsshchannelcore* core)
{
    return (uint32)xrtSshChannelCorePhase(core);
}

static inline void xl6SshChannelCoreIds(const xsshchannelcore* core, bool* ok, uint32* local, uint32* remote)
{
    *local = 0;
    *remote = 0;
    *ok = xrtSshChannelCoreIds(core, local, remote);
}

static inline xsshcode xl6SshChannelCoreConfirmationCommit(const xsshchannelcore* core,
                                                           uint32 recipient, uint32 sender, uint32 window, uint32 maxPacket, xsshchannelcore* result)
{
    xsshchannelconfirmation message = {.Recipient = recipient, .Sender = sender, .Window = window, .MaxPacket = maxPacket};
    *result = *core;
    return xrtSshChannelCoreConfirmationCommit(result, &message);
}

static inline xsshcode xl6SshChannelCoreFailureCommit(const xsshchannelcore* core,
                                                      uint32 recipient, uint32 reason, xsshchannelcore* result)
{
    xsshchannelopenfailure message = {.Recipient = recipient, .Reason = reason};
    *result = *core;
    return xrtSshChannelCoreFailureCommit(result, &message);
}

static inline xsshcode xl6SshChannelCoreAcceptCommit(const xsshchannelcore* core,
                                                     xsshchannelcore* result)
{
    *result = *core;
    return xrtSshChannelCoreAcceptCommit(result);
}

static inline xsshcode xl6SshChannelCoreRejectCommit(const xsshchannelcore* core,
                                                     uint32 reason, xsshchannelcore* result)
{
    *result = *core;
    return xrtSshChannelCoreRejectCommit(result, reason);
}

static inline xsshcode xl6SshChannelCoreDataSendCommit(const xsshchannelcore* core,
                                                       uint32 amount, xsshchannelcore* result)
{
    *result = *core;
    return xrtSshChannelCoreDataSendCommit(result, amount);
}

static inline xsshcode xl6SshChannelCoreDataReceiveCommit(const xsshchannelcore* core,
                                                          uint32 recipient, uint32 amount, xsshchannelcore* result)
{
    *result = *core;
    return xrtSshChannelCoreDataReceiveCommit(result, recipient, amount);
}

static inline xsshcode xl6SshChannelCoreDataConsume(const xsshchannelcore* core,
                                                    uint32 amount, xsshchannelcore* result)
{
    *result = *core;
    return xrtSshChannelCoreDataConsume(result, amount);
}

static inline xsshcode xl6SshChannelCoreAdjustSendCommit(const xsshchannelcore* core,
                                                         uint32 amount, xsshchannelcore* result)
{
    *result = *core;
    return xrtSshChannelCoreAdjustSendCommit(result, amount);
}

static inline xsshcode xl6SshChannelCoreAdjustReceiveCommit(const xsshchannelcore* core,
                                                            uint32 recipient, uint32 amount, xsshchannelcore* result)
{
    xsshchanneladjust message = {.Recipient = recipient, .Bytes = amount};
    *result = *core;
    return xrtSshChannelCoreAdjustReceiveCommit(result, &message);
}

static inline xsshcode xl6SshChannelCoreEofSendCommit(const xsshchannelcore* core,
                                                      xsshchannelcore* result)
{
    *result = *core;
    return xrtSshChannelCoreEofSendCommit(result);
}

static inline xsshcode xl6SshChannelCoreEofReceiveCommit(const xsshchannelcore* core,
                                                         uint32 recipient, xsshchannelcore* result)
{
    *result = *core;
    return xrtSshChannelCoreEofReceiveCommit(result, recipient);
}

static inline xsshcode xl6SshChannelCoreCloseSendCommit(const xsshchannelcore* core,
                                                        xsshchannelcore* result)
{
    *result = *core;
    return xrtSshChannelCoreCloseSendCommit(result);
}

static inline xsshcode xl6SshChannelCoreCloseReceiveCommit(const xsshchannelcore* core,
                                                           uint32 recipient, xsshchannelcore* result)
{
    *result = *core;
    return xrtSshChannelCoreCloseReceiveCommit(result, recipient);
}

#endif
