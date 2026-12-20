#include "xlang_xssh_connection.h"

typedef char XL6SshConnectionCoreFirst[(offsetof(xsshchannel, Core) == 0) ? 1 : -1];

/* A standalone handle and its state share a single allocation. SessionCore
 * provides its embedded state to the same channel and message adapters. */
typedef struct XL6SshConnectionRoot {
    XL6SshConnectionSession handle;
    xsshconnectionsession state;
} XL6SshConnectionRoot;

int xl6SshConnectionInit(uint32 role, const xsshchannelsconfig* config, size_t replies, XL6SshConnectionSession** output)
{
    *output = NULL;
    if (replies > (SIZE_MAX - sizeof(XL6SshConnectionRoot)) / sizeof(uint64)) {
        xrtSetErrorKind(XERR_RANGE);
        return -1;
    }
    XL6SshConnectionRoot* root = xrtCalloc(1, sizeof(*root) + replies * sizeof(uint64));
    if (!root) return -1;
    XL6SshConnectionSession* self = &root->handle;
    self->state = &root->state;
    uint64* tokens = replies ? (uint64*)(root + 1) : NULL;
    if (!xrtSshReplyQueueInit(&self->replies, tokens, replies) ||
        !xrtSshConnectionSessionInit(self->state, (xsshrole)role, xrtSshChannelsResolve,
                                     &self->channels, &self->replies)) {
        xrtFree(self);
        xrtSetErrorKind(XERR_ARGUMENT);
        return -1;
    }
    if (!xrtSshChannelsInit(&self->channels, NULL, config)) {
        xrtSshConnectionSessionClear(self->state);
        xrtFree(self);
        return -1;
    }
    self->ready = true;
    *output = self;
    return 0;
}

int xl6SshConnectionInitDefault(uint32 role, size_t replies, XL6SshConnectionSession** output)
{
    return xl6SshConnectionInit(role, NULL, replies, output);
}

void xl6SshConnectionClear(XL6SshConnectionSession* self)
{
    if (!self->ready) return;
    self->ready = false;
    xrtSshConnectionSessionClear(self->state);
    xrtSshChannelsClear(&self->channels);
    self->replies = (xsshreplyqueue){0};
}

void xl6SshConnectionDrop(XL6SshConnectionSession* self)
{
    if (!self) return;
    xl6SshConnectionClear(self);
    xrtFree(self);
}

static bool destroyConnectionSession(void* raw)
{
    xl6SshConnectionDrop(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6SshConnectionPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xssh.connection.session", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyConnectionSession, .DestroyUnadopted = destroyConnectionSession
};

int xl6SshConnectionBegin(XL6SshConnectionSession* self, XL6SshTransportCore* core)
{
    return xrtSshConnectionSessionBegin(self->state, &core->value);
}

bool xl6SshConnectionActive(XL6SshConnectionSession* self)
{
    return xrtSshConnectionSessionActive(self->state);
}

void xl6SshConnectionFail(XL6SshConnectionSession* self)
{
    xrtSshConnectionSessionFail(self->state);
}

size_t xl6SshConnectionReplyCount(XL6SshConnectionSession* self)
{
    return self->ready ? xrtSshReplyQueueCount(&self->replies) : 0;
}

size_t xl6SshConnectionCount(XL6SshConnectionSession* self)
{
    return self->ready ? xrtSshChannelsCount(&self->channels) : 0;
}

uint32 xl6SshConnectionReadPending(XL6SshConnectionSession* self)
{
    return self->state->ReadPending;
}

uint32 xl6SshConnectionWritePending(XL6SshConnectionSession* self)
{
    return self->state->WritePending;
}

static bool canChangeChannels(XL6SshConnectionSession* self)
{
    return xrtSshConnectionSessionActive(self->state) &&
           self->state->ReadPending == XSSH_CONNECTION_PACKET_NONE &&
           self->state->WritePending == XSSH_CONNECTION_PACKET_NONE;
}

int xl6SshConnectionOpen(XL6SshConnectionSession* self, uint32* local)
{
    *local = 0;
    if (!canChangeChannels(self)) return XSSH_ERROR_STATE;
    xsshchannel* channel = NULL;
    int status = xrtSshChannelsOpen(&self->channels, &channel);
    if (status == XSSH_OK) *local = channel->Core.Local;
    return status;
}

int xl6SshConnectionAccept(XL6SshConnectionSession* self, const XL6SshConnectionPacket* packet, uint32* local)
{
    *local = 0;
    if (!canChangeChannels(self)) return XSSH_ERROR_STATE;
    if (packet->Kind != XSSH_CONNECTION_PACKET_CHANNEL_OPEN || !packet->MaxPacket) return XSSH_ERROR_ARGUMENT;
    /* The open payload may already be gone. Only these three values are
     * needed by xrtSshChannelCoreAcceptInit after the read is committed. */
    xsshchannelopen open = {0};
    open.Sender = packet->Sender;
    open.Window = packet->Window;
    open.MaxPacket = packet->MaxPacket;
    xsshchannel* channel = NULL;
    int status = xrtSshChannelsAccept(&self->channels, &open, &channel);
    if (status == XSSH_OK) *local = channel->Core.Local;
    return status;
}

void xl6SshConnectionLookup(XL6SshConnectionSession* self, uint32 local, bool* found, XL6SshChannelInfo* result)
{
    const xsshchannel* channel = self->ready ? xrtSshChannelsConstGet(&self->channels, local) : NULL;
    *found = xl6SshChannelInfo(channel, result) == 0;
}

int xl6SshConnectionReserve(XL6SshConnectionSession* self, uint32 local, size_t capacity)
{
    if (!canChangeChannels(self)) return XSSH_ERROR_STATE;
    xsshchannel* channel = xrtSshChannelsGet(&self->channels, local);
    if (!channel) return XSSH_ERROR_ARGUMENT;
    if (capacity > channel->ReplyLimit) return XSSH_ERROR_SPACE;
    return xrtSshChannelReplyReserve(channel, capacity);
}

int xl6SshConnectionConsume(XL6SshConnectionSession* self, uint32 local, uint32 amount)
{
    if (!canChangeChannels(self)) return XSSH_ERROR_STATE;
    xsshchannel* channel = xrtSshChannelsGet(&self->channels, local);
    if (!channel) return XSSH_ERROR_ARGUMENT;
    return xrtSshChannelCoreDataConsume(&channel->Core, amount);
}

int xl6SshConnectionRemove(XL6SshConnectionSession* self, uint32 local)
{
    if (!canChangeChannels(self)) return XSSH_ERROR_STATE;
    const xsshchannel* channel = xrtSshChannelsConstGet(&self->channels, local);
    if (!channel) return XSSH_ERROR_ARGUMENT;
    xsshchannelcorephase phase = xrtSshChannelCorePhase(&channel->Core);
    if ((phase != XSSH_CHANNEL_CORE_FAILED && phase != XSSH_CHANNEL_CORE_CLOSED) ||
        xrtSshReplyQueueCount(&channel->Replies)) return XSSH_ERROR_STATE;
    return xrtSshChannelsRemove(&self->channels, local) ? XSSH_OK : XSSH_ERROR_STATE;
}

int xl6SshConnectionDiscard(XL6SshConnectionSession* self, uint32 local)
{
    if (!canChangeChannels(self)) return XSSH_ERROR_STATE;
    const xsshchannel* channel = xrtSshChannelsConstGet(&self->channels, local);
    if (!channel) return XSSH_ERROR_ARGUMENT;
    if (channel->UserData || xrtSshChannelCorePhase(&channel->Core) != XSSH_CHANNEL_CORE_OPENING ||
        xrtSshReplyQueueCount(&channel->Replies)) return XSSH_ERROR_STATE;
    return xrtSshChannelsDiscard(&self->channels, local) ? XSSH_OK : XSSH_ERROR_STATE;
}

int xl6SshConnectionTargets(XL6SshConnectionSession* self, xbytesview payload, int64 local,
    xsshchannelcore** target, xsshreplyqueue** replies)
{
    if (local < -1 || local > (int64)UINT32_MAX) return XSSH_ERROR_ARGUMENT;
    *target = NULL;
    *replies = NULL;
    if (local >= 0) {
        xsshchannel* channel = xrtSshChannelsGet(&self->channels, (uint32)local);
        if (!channel) return XSSH_ERROR_ARGUMENT;
        if (payload.Size && payload.Data[0] == XSSH_MSG_CHANNEL_OPEN && channel->UserData)
            return XSSH_ERROR_STATE;
        *target = &channel->Core;
        /* The upstream API requires NULL unless this request needs a reply. */
        if (payload.Size && payload.Data[0] == XSSH_MSG_CHANNEL_REQUEST) {
            xsshchannelrequest request;
            int code = xrtSshChannelRequestRead(payload, &request);
            if (code != XSSH_OK) return code;
            if (request.WantReply) *replies = &channel->Replies;
        }
    }
    return XSSH_OK;
}

int xl6SshConnectionWritePrepare(XL6SshConnectionSession* self, XL6SshTransportCore* core,
    const void* input, size_t length, const XL6SshRange* range, int64 local, uint64 token)
{
    xbytesview payload;
    if (!xl6SshMessagePayload(input, length, range, &payload)) return XSSH_ERROR_ARGUMENT;
    if (local < -1 || local > (int64)UINT32_MAX) return XSSH_ERROR_ARGUMENT;
    if (!canChangeChannels(self)) return XSSH_ERROR_STATE;
    xsshchannelcore* target;
    xsshreplyqueue* replies;
    int status = xl6SshConnectionTargets(self, payload, local, &target, &replies);
    if (status != XSSH_OK) return status;
    return xrtSshConnectionSessionWritePrepare(self->state, &core->value, payload, target, replies, token);
}

int xl6SshConnectionReadPrepare(XL6SshConnectionSession* self, XL6SshTransportCore* core,
    const void* input, size_t length, const XL6SshRange* range, XL6SshConnectionPacket* result)
{
    *result = (XL6SshConnectionPacket){0};
    xbytesview payload;
    if (!xl6SshMessagePayload(input, length, range, &payload)) return XSSH_ERROR_ARGUMENT;
    xsshconnectionpacket packet;
    int status = xrtSshConnectionSessionReadPrepare(self->state, &core->value, payload, &packet);
    if (status != XSSH_OK) return status;
    return xl6SshConnectionProject(self, input, &packet, result);
}

int xl6SshConnectionProject(XL6SshConnectionSession* self, const void* input,
    const xsshconnectionpacket* packet, XL6SshConnectionPacket* result)
{
    if ((packet->Kind == XSSH_CONNECTION_PACKET_CHANNEL_CONFIRMATION ||
         packet->Kind == XSSH_CONNECTION_PACKET_CHANNEL_OPEN_FAILURE) &&
        (!self->state->Channel || ((xsshchannel*)self->state->Channel)->UserData != self)) {
        xrtSshConnectionSessionFail(self->state);
        return XSSH_ERROR_PROTOCOL;
    }
    result->Kind = packet->Kind;
    result->HasReplyToken = packet->HasReplyToken;
    if (packet->HasReplyToken) result->ReplyToken = packet->ReplyToken;
    const xsshconnectionmessage* message = &packet->Message;
    switch (packet->Kind) {
    case XSSH_CONNECTION_PACKET_GLOBAL_REQUEST:
        result->Name = xl6SshMessageRange(input, message->GlobalRequest.Name.Data, message->GlobalRequest.Name.Size);
        result->WantReply = message->GlobalRequest.WantReply;
        result->Fields = xl6SshMessageRange(input, message->GlobalRequest.Fields.Data, message->GlobalRequest.Fields.Size);
        break;
    case XSSH_CONNECTION_PACKET_GLOBAL_SUCCESS:
        result->Fields = xl6SshMessageRange(input, message->GlobalSuccess.Data, message->GlobalSuccess.Size);
        break;
    case XSSH_CONNECTION_PACKET_GLOBAL_FAILURE:
        break;
    case XSSH_CONNECTION_PACKET_CHANNEL_OPEN:
        result->Name = xl6SshMessageRange(input, message->ChannelOpen.Type.Data, message->ChannelOpen.Type.Size);
        result->Sender = message->ChannelOpen.Sender;
        result->Window = message->ChannelOpen.Window;
        result->MaxPacket = message->ChannelOpen.MaxPacket;
        result->Fields = xl6SshMessageRange(input, message->ChannelOpen.Fields.Data, message->ChannelOpen.Fields.Size);
        break;
    case XSSH_CONNECTION_PACKET_CHANNEL_CONFIRMATION:
        result->Recipient = message->ChannelConfirmation.Recipient;
        result->Sender = message->ChannelConfirmation.Sender;
        result->Window = message->ChannelConfirmation.Window;
        result->MaxPacket = message->ChannelConfirmation.MaxPacket;
        result->Fields = xl6SshMessageRange(input, message->ChannelConfirmation.Fields.Data, message->ChannelConfirmation.Fields.Size);
        break;
    case XSSH_CONNECTION_PACKET_CHANNEL_OPEN_FAILURE:
        result->Recipient = message->ChannelOpenFailure.Recipient;
        result->Reason = message->ChannelOpenFailure.Reason;
        result->Description = xl6SshMessageRange(input, message->ChannelOpenFailure.Description.Data, message->ChannelOpenFailure.Description.Size);
        result->Language = xl6SshMessageRange(input, message->ChannelOpenFailure.Language.Data, message->ChannelOpenFailure.Language.Size);
        break;
    case XSSH_CONNECTION_PACKET_CHANNEL_ADJUST:
        result->Recipient = message->ChannelAdjust.Recipient;
        result->Bytes = message->ChannelAdjust.Bytes;
        break;
    case XSSH_CONNECTION_PACKET_CHANNEL_DATA:
        result->Recipient = message->ChannelData.Recipient;
        result->Data = xl6SshMessageRange(input, message->ChannelData.Data.Data, message->ChannelData.Data.Size);
        break;
    case XSSH_CONNECTION_PACKET_CHANNEL_EXTENDED_DATA:
        result->Recipient = message->ChannelExtendedData.Recipient;
        result->DataType = message->ChannelExtendedData.Type;
        result->Data = xl6SshMessageRange(input, message->ChannelExtendedData.Data.Data, message->ChannelExtendedData.Data.Size);
        break;
    case XSSH_CONNECTION_PACKET_CHANNEL_REQUEST:
        result->Recipient = message->ChannelRequest.Recipient;
        result->Name = xl6SshMessageRange(input, message->ChannelRequest.Type.Data, message->ChannelRequest.Type.Size);
        result->WantReply = message->ChannelRequest.WantReply;
        result->Fields = xl6SshMessageRange(input, message->ChannelRequest.Fields.Data, message->ChannelRequest.Fields.Size);
        break;
    case XSSH_CONNECTION_PACKET_CHANNEL_EOF:
    case XSSH_CONNECTION_PACKET_CHANNEL_CLOSE:
    case XSSH_CONNECTION_PACKET_CHANNEL_SUCCESS:
    case XSSH_CONNECTION_PACKET_CHANNEL_FAILURE:
        result->Recipient = message->Recipient;
        break;
    default:
        xrtSshConnectionSessionFail(self->state);
        *result = (XL6SshConnectionPacket){0};
        return XSSH_ERROR_PROTOCOL;
    }
    return XSSH_OK;
}

int xl6SshConnectionWriteCommit(XL6SshConnectionSession* self, XL6SshTransportCore* core)
{
    /* XRT leaves a sent channel in OPENING until the peer answers. The
     * private table reserves UserData to distinguish an unsent allocation.
     * The core is the initial member of xsshchannel, pinned while pending. */
    xsshchannel* opening = self->state->WritePending == XSSH_CONNECTION_PACKET_CHANNEL_OPEN
        ? (xsshchannel*)self->state->Channel : NULL;
    int code = xrtSshConnectionSessionWriteCommit(self->state, &core->value);
    if (code == XSSH_OK && opening) opening->UserData = self;
    return code;
}

int xl6SshConnectionReadCommit(XL6SshConnectionSession* self, XL6SshTransportCore* core)
{
    return xrtSshConnectionSessionReadCommit(self->state, &core->value);
}

int xl6SshConnectionWriteAbort(XL6SshConnectionSession* self)
{
    return xrtSshConnectionSessionWriteAbort(self->state);
}

int xl6SshConnectionReadAbort(XL6SshConnectionSession* self)
{
    return xrtSshConnectionSessionReadAbort(self->state);
}
