#include "xmqtt_server_transactions_internal.h"

typedef struct SessionCommit {
    xmqttserversessionticket* native;
    const xmqttservertransaction* change;
    xstrview clientId;
    xmqttserversessionoperation operation;
    uint16 identifier;
} SessionCommit;

struct XL6XmqttServerSessionRequest {
    SessionCommit commit;
    bool visiting;
};

struct XL6XmqttServerSessionTicket {
    SessionCommit commit;
    xatomic32 busy;
    /* The original callback is only accessed by factory rollback. */
    XL6XmqttServerSessionRequest* request;
};

static bool stateError(cstr message)
{
    xrtSetErrorInfo(XERR_STATE, "xlang.xmqtt.server.session", 1, message);
    return false;
}

static xbytesview textBytes(xstrview text) { return (xbytesview){(cbytes)text.Data, text.Size}; }

static bool submitSession(SessionCommit commit, const XL6XmqttServerSessionHook* hook)
{
    XL6XmqttServerSessionRequest request = {commit, false};
    hook->submit(&request, hook->data);
    return !request.commit.native;
}

bool xl6XmqttServerSubmitReset(xmqttserversessionresetticket* ticket, xstrview id, void* raw)
{
    return submitSession((SessionCommit){ticket, NULL, id, XMQTT_SERVER_SESSION_DISCARD, 0}, raw);
}

bool xl6XmqttServerSubmitSession(xmqttserversessionticket* ticket, xmqttserversessionoperation operation,
    xstrview id, uint16 identifier, void* raw)
{
    return submitSession((SessionCommit){ticket, NULL, id, operation, identifier}, raw);
}

bool xl6XmqttServerSubmitTransaction(xmqttserversessionticket* ticket, const xmqttservertransaction* change, void* raw)
{
    return submitSession((SessionCommit){ticket, change, change->ClientId, change->Operation, change->Identifier}, raw);
}

static bool isActive(const SessionCommit* commit)
{
    return commit->native || stateError("MQTT session completion duty was transferred or completed");
}

static bool canFinish(const XL6XmqttServerSessionRequest* request)
{
    return !request->visiting || stateError("cannot transfer or complete an MQTT session request during a visit");
}

static bool complete(SessionCommit* commit, xmqttserversessionresult result)
{
    /* The upstream CompleteSessionReset is an alias of CompleteSessionCommit. */
    if (!xmqttServerCompleteSessionCommit(commit->native, result)) return false;
    commit->native = NULL;
    return true;
}

int xl6XmqttServerSessionRequestTake(XL6XmqttServerSessionRequest* request, XL6XmqttServerSessionTicket** output)
{
    if (!canFinish(request) || !isActive(&request->commit)) return 0;
    XL6XmqttServerSessionTicket* ticket = xrtMalloc(sizeof(*ticket));
    if (!ticket) return 0;
    ticket->commit = request->commit;
    ticket->request = request;
    xrtAtomic32Init(&ticket->busy, 0);
    request->commit.native = NULL;
    *output = ticket;
    return 1;
}

void xl6XmqttServerSessionTicketRollback(XL6XmqttServerSessionTicket* ticket)
{
    ticket->request->commit.native = ticket->commit.native;
    xrtFree(ticket);
}

static void endTicket(XL6XmqttServerSessionTicket* ticket)
{
    xrtAtomic32Store(&ticket->busy, 0, XMEMORY_RELEASE);
}

static bool beginTicket(XL6XmqttServerSessionTicket* ticket)
{
    uint32 expected = 0;
    if (!xrtAtomic32CompareExchange(&ticket->busy, &expected, 1, XMEMORY_ACQ_REL, XMEMORY_ACQUIRE))
        return stateError("MQTT session ticket is already in use");
    if (isActive(&ticket->commit)) return true;
    endTicket(ticket);
    return false;
}

static bool dropTicket(void* raw)
{
    XL6XmqttServerSessionTicket* ticket = raw;
    if (ticket->commit.native && !complete(&ticket->commit, XMQTT_SERVER_SESSION_UNKNOWN)) return false;
    xrtFree(ticket);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6XmqttServerSessionTicketPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xmqtt.server.session_ticket", .watchAlignment = 1,
    .callAlignment = 1, .Destroy = dropTicket, .flags = XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF
};

static void sessionInfo(const SessionCommit* commit, XL6XmqttServerSessionInfo* output)
{
    *output = (XL6XmqttServerSessionInfo){commit->operation, commit->identifier, commit->change != NULL};
}

static bool transactionInfo(const SessionCommit* commit, XL6XmqttServerTransactionInfo* output)
{
    const xmqttservertransaction* change = commit->change;
    if (!change) return stateError("session request does not contain a transaction");
    *output = (XL6XmqttServerTransactionInfo){
        .Key = change->Key, .DeliveryKey = change->DeliveryKey, .Version = change->Version,
        .ExpiryInterval = change->ExpiryInterval, .Reason = change->Reason,
        .OutgoingExpiry = change->OutgoingExpiry, .OutgoingPhase = change->OutgoingPhase,
        .OfflineLifetimeMs = change->OfflineLifetimeMs, .ClosedAt = change->ClosedAt,
        .EndSession = change->EndSession, .HasRetained = change->Retained != NULL, .WillDelay = change->WillDelay,
    };
    if (change->Retained) {
        output->Retained = (XL6XmqttServerRetainedInfo){change->Retained->Version,
            change->Retained->RemainingMilliseconds, change->RetainedReceived, change->RemoveRetained};
    }
    return true;
}

int xl6XmqttServerSessionRequestInfo(XL6XmqttServerSessionRequest* request, XL6XmqttServerSessionInfo* output)
{
    if (!isActive(&request->commit)) return 0;
    sessionInfo(&request->commit, output);
    return 1;
}

int xl6XmqttServerSessionTicketInfo(XL6XmqttServerSessionTicket* ticket, XL6XmqttServerSessionInfo* output)
{
    if (!beginTicket(ticket)) return 0;
    sessionInfo(&ticket->commit, output);
    endTicket(ticket);
    return 1;
}

int xl6XmqttServerSessionRequestTransactionInfo(XL6XmqttServerSessionRequest* request, XL6XmqttServerTransactionInfo* output)
{
    return isActive(&request->commit) && transactionInfo(&request->commit, output);
}

int xl6XmqttServerSessionTicketTransactionInfo(XL6XmqttServerSessionTicket* ticket, XL6XmqttServerTransactionInfo* output)
{
    if (!beginTicket(ticket)) return 0;
    bool result = transactionInfo(&ticket->commit, output);
    endTicket(ticket);
    return result;
}

static xbytesview clientId(const SessionCommit* commit) { return textBytes(commit->clientId); }

static xbytesview will(const SessionCommit* commit)
{
    return commit->change ? commit->change->WillPublish : (xbytesview){0};
}

static xbytesview retainedTopic(const SessionCommit* commit)
{
    return commit->change && commit->change->Retained ? textBytes(commit->change->RetainedTopic) : (xbytesview){0};
}

static xbytesview retainedPublisher(const SessionCommit* commit)
{
    return commit->change && commit->change->Retained ? textBytes(commit->change->Retained->PublisherId) : (xbytesview){0};
}

static xbytesview retainedPublish(const SessionCommit* commit)
{
    return commit->change && commit->change->Retained ? commit->change->Retained->Publish : (xbytesview){0};
}

/* Requests borrow spans until the managed call returns. Thread-neutral tickets
 * copy inside the guard so a concurrent completion cannot retire those spans. */
#define COMMIT_BYTE_VIEW(Name, View) \
    xbytesview xl6XmqttServerSessionRequest##Name(XL6XmqttServerSessionRequest* request) \
    { return isActive(&request->commit) ? View(&request->commit) : (xbytesview){0}; } \
    xvalue* xl6XmqttServerSessionTicket##Name(XL6XmqttServerSessionTicket* ticket) \
    { \
        if (!beginTicket(ticket)) return NULL; \
        xbytesview span = View(&ticket->commit); \
        xvalue* value = span.Data ? xrtValueBytes(span) : xrtValueNull(); \
        endTicket(ticket); \
        return value; \
    }
COMMIT_BYTE_VIEW(ClientId, clientId)
COMMIT_BYTE_VIEW(Will, will)
COMMIT_BYTE_VIEW(RetainedTopic, retainedTopic)
COMMIT_BYTE_VIEW(RetainedPublisher, retainedPublisher)
COMMIT_BYTE_VIEW(RetainedPublish, retainedPublish)
#undef COMMIT_BYTE_VIEW

bool xl6XmqttServerSessionRequestComplete(XL6XmqttServerSessionRequest* request, xmqttserversessionresult result)
{
    return canFinish(request) && isActive(&request->commit) && complete(&request->commit, result);
}

bool xl6XmqttServerSessionTicketComplete(XL6XmqttServerSessionTicket* ticket, xmqttserversessionresult result)
{
    if (!beginTicket(ticket)) return false;
    bool completed = complete(&ticket->commit, result);
    endTicket(ticket);
    return completed;
}

#define COMMIT_VISIT(Name, Callback) \
    int xl6XmqttServerSessionRequest##Name(XL6XmqttServerSessionRequest* request, Callback visit, \
        void* data, bool* completed) \
    { \
        if (!canFinish(request) || !isActive(&request->commit)) return 0; \
        request->visiting = true; \
        *completed = xmqttServerVisitTransaction##Name(request->commit.native, visit, data); \
        request->visiting = false; \
        return *completed || !xrtGetError(); \
    } \
    int xl6XmqttServerSessionTicket##Name(XL6XmqttServerSessionTicket* ticket, Callback visit, \
        void* data, bool* completed) \
    { \
        if (!beginTicket(ticket)) return 0; \
        *completed = xmqttServerVisitTransaction##Name(ticket->commit.native, visit, data); \
        endTicket(ticket); \
        return *completed || !xrtGetError(); \
    }
COMMIT_VISIT(Subscriptions, xmqttserversessionvisitor)
COMMIT_VISIT(Recipients, xmqttservertransactionvisitor)
#undef COMMIT_VISIT

xbytesview xl6XmqttServerRecipientClientId(const xmqttservertransactionrecipient* record)
{
    return textBytes(record->ClientId);
}

xbytesview xl6XmqttServerRecipientPublish(const xmqttservertransactionrecipient* record)
{
    return record->Publish;
}
