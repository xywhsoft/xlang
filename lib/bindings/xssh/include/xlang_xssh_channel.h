#ifndef XLANG_XSSH_CHANNEL_H
#define XLANG_XSSH_CHANNEL_H
#include "xlang_xssh.h"

/* Transition functions take a snapshot. On failure the caller still has
 * the original value, and the returned state contains no partial update. */
static inline void xl6SshChannelWindowInit(uint32 send, uint32 sendPacket, uint32 receive,
                                           uint32 receivePacket, uint32 threshold,
                                           bool* ok, xsshchannelwindow* window)
{
    *window = (xsshchannelwindow){0};
    *ok = xrtSshChannelWindowInit(window, send, sendPacket, receive, receivePacket, threshold);
}

static inline int xl6SshChannelStateInit(xsshchannelstate* state)
{
    return xrtSshChannelStateInit(state);
}

static inline xsshcode xl6SshChannelSendCommit(const xsshchannelwindow* value, uint32 amount, xsshchannelwindow* result)
{
    *result = *value;
    return xrtSshChannelSendCommit(result, amount);
}

static inline xsshcode xl6SshChannelSendAdjust(const xsshchannelwindow* value, uint32 amount, xsshchannelwindow* result)
{
    *result = *value;
    return xrtSshChannelSendAdjust(result, amount);
}

static inline xsshcode xl6SshChannelReceiveCommit(const xsshchannelwindow* value, uint32 amount, xsshchannelwindow* result)
{
    *result = *value;
    return xrtSshChannelReceiveCommit(result, amount);
}

static inline xsshcode xl6SshChannelReceiveConsume(const xsshchannelwindow* value, uint32 amount, xsshchannelwindow* result)
{
    *result = *value;
    return xrtSshChannelReceiveConsume(result, amount);
}

static inline xsshcode xl6SshChannelReceiveAdjustCommit(const xsshchannelwindow* value, uint32 amount, xsshchannelwindow* result)
{
    *result = *value;
    return xrtSshChannelReceiveAdjustCommit(result, amount);
}

static inline xsshcode xl6SshChannelReceiveGrantCommit(const xsshchannelwindow* value, uint32 amount, xsshchannelwindow* result)
{
    *result = *value;
    return xrtSshChannelReceiveGrantCommit(result, amount);
}

static inline xsshcode xl6SshChannelLocalEofCommit(const xsshchannelstate* value, xsshchannelstate* result)
{
    *result = *value;
    return xrtSshChannelLocalEofCommit(result);
}

static inline xsshcode xl6SshChannelRemoteEofCommit(const xsshchannelstate* value, xsshchannelstate* result)
{
    *result = *value;
    return xrtSshChannelRemoteEofCommit(result);
}

static inline xsshcode xl6SshChannelLocalCloseCommit(const xsshchannelstate* value, xsshchannelstate* result)
{
    *result = *value;
    return xrtSshChannelLocalCloseCommit(result);
}

static inline xsshcode xl6SshChannelRemoteCloseCommit(const xsshchannelstate* value, xsshchannelstate* result)
{
    *result = *value;
    return xrtSshChannelRemoteCloseCommit(result);
}

#endif
