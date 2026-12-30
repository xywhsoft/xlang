#ifndef XLANG_XLLM_DATA_H
#define XLANG_XLLM_DATA_H

#include "xlang_xllm.h"
#include <__xl_runtime/xl6_foreign_view.h>
#include <string.h>

/* Only mutable messages own these fields. Shared messages have their own storage. */
static inline void xl6XllmResetMessage(xllm_message* message, xllm_role role)
{
    xllmMessageUnit(message);
    xllmMessageInit(message, role);
}

static inline const char* xl6XllmReplayIdentity(const xllm_request* request)
{
    return request->sReplayIdentity;
}

/* The identity is a non-secret scope label. Validate before replacing the previous value. */
static inline bool xl6XllmSetReplayIdentity(xllm_request* request, xstrview identity)
{
    if (identity.Size >= sizeof(request->sReplayIdentity) ||
        (identity.Size && memchr(identity.Data, 0, identity.Size))) {
        xrtSetErrorInfo(XERR_VALUE, "xllm", 0, "replay identity must fit in 64 bytes without NUL");
        return false;
    }
    if (identity.Size) memcpy(request->sReplayIdentity, identity.Data, identity.Size);
    memset(request->sReplayIdentity + identity.Size, 0, sizeof(request->sReplayIdentity) - identity.Size);
    return true;
}

extern const XL6_ForeignViewDescriptorV1 xl6XllmPartPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6XllmMessagePolicy;
static inline void xl6XllmPartData(const xllm_part* part, xbytesview* value)
{
    *value = (xbytesview){part->iDataSize ? part->pData : (const uint8_t*)"", part->iDataSize};
}

/* A mutation can replace the part or tool array. Check and copy the requested
 * field in the same admitted call, without publishing any element pointer. */
static inline int xl6XllmIndex(size_t index, size_t count)
{
    if (index < count) return 1;
    xrtSetErrorKind(XERR_RANGE);
    return 0;
}

static inline int xl6XllmPartKindAt(const xllm_message* message, size_t index, unsigned int* kind)
{
    if (!xl6XllmIndex(index, message->iPartCount)) return 0;
    *kind = message->pParts[index].eKind;
    return 1;
}

static inline int xl6XllmPartDataAt(const xllm_message* message, size_t index, xbytesview* value)
{
    if (!xl6XllmIndex(index, message->iPartCount)) return 0;
    xl6XllmPartData(&message->pParts[index], value);
    return 1;
}

#define XL6_XLLM_TEXT_AT(name, count, items, member)                                    \
    static inline int name(const xllm_message* message, size_t index, const char** text) \
    {                                                                                   \
        if (!xl6XllmIndex(index, message->count)) return 0;                              \
        *text = message->items[index].member;                                            \
        return 1;                                                                       \
    }

XL6_XLLM_TEXT_AT(xl6XllmPartTextAt, iPartCount, pParts, sText)
XL6_XLLM_TEXT_AT(xl6XllmPartNativeTypeAt, iPartCount, pParts, sNativeType)
XL6_XLLM_TEXT_AT(xl6XllmPartMediaTypeAt, iPartCount, pParts, sMediaType)
XL6_XLLM_TEXT_AT(xl6XllmPartSourceUrlAt, iPartCount, pParts, sSourceUrl)
XL6_XLLM_TEXT_AT(xl6XllmPartDetailAt, iPartCount, pParts, sDetail)
XL6_XLLM_TEXT_AT(xl6XllmToolIdAt, iToolCallCount, pToolCalls, sId)
XL6_XLLM_TEXT_AT(xl6XllmToolNameAt, iToolCallCount, pToolCalls, sName)
XL6_XLLM_TEXT_AT(xl6XllmToolArgumentsAt, iToolCallCount, pToolCalls, sArgumentsJson)

#undef XL6_XLLM_TEXT_AT

extern const XL6_ForeignViewDescriptorV1 xl6XllmRequestPolicy;

/* Borrowed XLLM records have shallow payload references. Transfer only
 * complete owned values to these immutable, creator-thread lenders. */
typedef struct XL6XllmSharedMessage {
    xllm_message value;
    size_t references;
} XL6XllmSharedMessage;

typedef struct XL6XllmSharedTools {
    xllm_tool* items;
    size_t count;
    size_t references;
} XL6XllmSharedTools;

extern const XL6_ForeignViewDescriptorV1 xl6XllmSharedMessagePolicy;
extern const XL6_ForeignViewDescriptorV1 xl6XllmSharedToolsPolicy;
void xl6XllmReleaseSharedMessage(XL6XllmSharedMessage* value);
void xl6XllmReleaseSharedTools(XL6XllmSharedTools* value);
int xl6XllmMoveMessage(xllm_message* source, XL6XllmSharedMessage** output);
int xl6XllmMoveTools(xllm_request* source, XL6XllmSharedTools** output);
/* An optional, creator-thread borrow from a session. Only the session
 * package needs to know where its render counters live. The control pin
 * survives explicit close, but does not keep the session payload open. */
typedef struct XL6XllmRequestLoan {
    XL6_ForeignView* writer;
    const uint64_t* generation;
    const uint64_t* turn;
    const size_t* entries;
    uint64_t expectedGeneration;
    uint64_t expectedTurn;
    size_t expectedEntries;
    struct XL6XllmRequestLoan* next;
} XL6XllmRequestLoan;

typedef struct XL6XllmRequestScope {
    bool* active;
} XL6XllmRequestScope;

void xl6XllmRequestRefreshLoan(xllm_request* request, const uint64_t* generation);
bool xl6XllmRequestAttachLoan(xllm_request* request, XL6_ForeignView* writer, const uint64_t* generation,
                              const uint64_t* turn, const size_t* entries, XL6XllmRequestLoan** added);
bool xl6XllmRequestDropLoan(xllm_request* request, XL6XllmRequestLoan* added);
bool xl6XllmRequestHasLoans(const xllm_request* request);
void xl6XllmRequestDropLoans(xllm_request* request);

void xl6XllmRequestDropLenders(xllm_request* request);
int xl6XllmRequestOpen(xllm_request** output);
void xl6XllmRequestRollback(xllm_request* request);
bool xl6XllmRequestAddMessageView(xllm_request* request, XL6XllmSharedMessage* source);
bool xl6XllmRequestSetToolsView(xllm_request* request, XL6XllmSharedTools* source);
static inline bool xl6XllmRequestClearTools(xllm_request* request)
{
    return xl6XllmRequestSetToolsView(request, NULL);
}

/* A successful append may relocate either array. Return a scalar or copy
 * just the requested string during this call. */
#define XL6_XLLM_REQUEST_AT(name, count, items, member, type)                         \
    static inline int name(const xllm_request* request, size_t index, type* value)  \
    {                                                                               \
        if (!xl6XllmIndex(index, request->count)) return 0;                         \
        *value = request->items[index].member;                                      \
        return 1;                                                                   \
    }

XL6_XLLM_REQUEST_AT(xl6XllmRequestMessageRoleAt, iMessageCount, pMessages, eRole, unsigned int)
XL6_XLLM_REQUEST_AT(xl6XllmRequestMessageContentAt, iMessageCount, pMessages, sContent, const char*)
XL6_XLLM_REQUEST_AT(xl6XllmRequestMessageReasoningAt, iMessageCount, pMessages, sReasoningContent, const char*)
XL6_XLLM_REQUEST_AT(xl6XllmRequestMessageToolCallIdAt, iMessageCount, pMessages, sToolCallId, const char*)
XL6_XLLM_REQUEST_AT(xl6XllmRequestMessageNativeAt, iMessageCount, pMessages, sNative, const char*)
XL6_XLLM_REQUEST_AT(xl6XllmRequestMessagePartCountAt, iMessageCount, pMessages, iPartCount, size_t)
XL6_XLLM_REQUEST_AT(xl6XllmRequestMessageToolCallCountAt, iMessageCount, pMessages, iToolCallCount, size_t)
XL6_XLLM_REQUEST_AT(xl6XllmRequestToolNameAt, iToolCount, pTools, sName, const char*)
XL6_XLLM_REQUEST_AT(xl6XllmRequestToolDescriptionAt, iToolCount, pTools, sDescription, const char*)
XL6_XLLM_REQUEST_AT(xl6XllmRequestToolParametersAt, iToolCount, pTools, sParametersJson, const char*)
XL6_XLLM_REQUEST_AT(xl6XllmRequestToolStrictAt, iToolCount, pTools, bStrict, bool)

#undef XL6_XLLM_REQUEST_AT

extern const XL6_ForeignViewDescriptorV1 xl6XllmErrorPolicy;
/* @c_inplace and a method have different factory contracts. */
#define xl6XllmErrorReset xllmErrorInit
static inline void xl6XllmErrorRollback(xllm_error* error) { (void)error; }

/* The optional NULL slot has a distinct lifetime contract from a live error. */
#define xl6XllmModelProfileValidateQuiet xllmModelProfileValidate
#define xl6XllmModelProfileValidateRequestQuiet xllmModelProfileValidateRequest

/* Fixed char arrays and nested structs are not pointer fields. Expose only
 * individual values while the error is pinned. Text is copied by cstring. */
#define XL6_XLLM_ERROR_GET(name, type, member)                      \
    static inline type name(const xllm_error* error)                \
    {                                                               \
        return error->member;                                       \
    }

XL6_XLLM_ERROR_GET(xl6XllmErrorMessage, const char*, sMessage)
XL6_XLLM_ERROR_GET(xl6XllmErrorProviderMessage, const char*, sProviderMessage)
XL6_XLLM_ERROR_GET(xl6XllmErrorProviderCode, const char*, sProviderCode)
XL6_XLLM_ERROR_GET(xl6XllmErrorProviderType, const char*, sProviderType)
XL6_XLLM_ERROR_GET(xl6XllmErrorRequestId, const char*, sRequestId)
XL6_XLLM_ERROR_GET(xl6XllmErrorCauseSize, unsigned int, tCause.Size)
XL6_XLLM_ERROR_GET(xl6XllmErrorCauseVersion, unsigned int, tCause.Version)
XL6_XLLM_ERROR_GET(xl6XllmErrorCauseDomain, unsigned int, tCause.eDomain)
XL6_XLLM_ERROR_GET(xl6XllmErrorCauseStage, unsigned int, tCause.eStage)
XL6_XLLM_ERROR_GET(xl6XllmErrorCauseRuntimeKind, int, tCause.iRuntimeKind)
XL6_XLLM_ERROR_GET(xl6XllmErrorCauseRuntimeCode, int, tCause.iRuntimeCode)
XL6_XLLM_ERROR_GET(xl6XllmErrorCauseSystemCode, int, tCause.iSystemCode)
XL6_XLLM_ERROR_GET(xl6XllmErrorCauseOperation, const char*, tCause.sOperation)
XL6_XLLM_ERROR_GET(xl6XllmErrorCauseMessage, const char*, tCause.sMessage)
XL6_XLLM_ERROR_GET(xl6XllmErrorDiagnosticAttemptCount, unsigned int, tDiagnostics.uAttemptCount)
XL6_XLLM_ERROR_GET(xl6XllmErrorDiagnosticMaxAttempts, unsigned int, tDiagnostics.uMaxAttempts)
XL6_XLLM_ERROR_GET(xl6XllmErrorDiagnosticRetryAfterMs, unsigned int, tDiagnostics.uRetryAfterMs)
XL6_XLLM_ERROR_GET(xl6XllmErrorDiagnosticRetryable, bool, tDiagnostics.bRetryable)
XL6_XLLM_ERROR_GET(xl6XllmErrorDiagnosticRetryExhausted, bool, tDiagnostics.bRetryExhausted)
XL6_XLLM_ERROR_GET(xl6XllmErrorDiagnosticResponseStarted, bool, tDiagnostics.bResponseStarted)
XL6_XLLM_ERROR_GET(xl6XllmErrorDiagnosticModelDataDelivered, bool, tDiagnostics.bModelDataDelivered)
XL6_XLLM_ERROR_GET(xl6XllmErrorDiagnosticReusedConnection, bool, tDiagnostics.bReusedConnection)
XL6_XLLM_ERROR_GET(xl6XllmErrorDiagnosticContextAttached, bool, tDiagnostics.bContextAttached)
XL6_XLLM_ERROR_GET(xl6XllmErrorDiagnosticToolCallDropped, bool, tDiagnostics.bToolCallDropped)
XL6_XLLM_ERROR_GET(xl6XllmErrorDiagnosticOpenDraft, bool, tDiagnostics.bOpenDraft)
XL6_XLLM_ERROR_GET(xl6XllmErrorDiagnosticTransportStatus, int, tDiagnostics.iTransportStatus)
XL6_XLLM_ERROR_GET(xl6XllmErrorDiagnosticSystemError, int, tDiagnostics.iSystemError)
XL6_XLLM_ERROR_GET(xl6XllmErrorDiagnosticStartedMs, uint64_t, tDiagnostics.uStartedMs)
XL6_XLLM_ERROR_GET(xl6XllmErrorDiagnosticConnectedMs, uint64_t, tDiagnostics.uConnectedMs)
XL6_XLLM_ERROR_GET(xl6XllmErrorDiagnosticRequestSentMs, uint64_t, tDiagnostics.uRequestSentMs)
XL6_XLLM_ERROR_GET(xl6XllmErrorDiagnosticFirstByteMs, uint64_t, tDiagnostics.uFirstByteMs)
XL6_XLLM_ERROR_GET(xl6XllmErrorDiagnosticFirstTokenMs, uint64_t, tDiagnostics.uFirstTokenMs)
XL6_XLLM_ERROR_GET(xl6XllmErrorDiagnosticHeadersMs, uint64_t, tDiagnostics.uHeadersMs)
XL6_XLLM_ERROR_GET(xl6XllmErrorDiagnosticCompletedMs, uint64_t, tDiagnostics.uCompletedMs)
XL6_XLLM_ERROR_GET(xl6XllmErrorDiagnosticConnectDurationMs, uint64_t, tDiagnostics.uConnectDurationMs)
XL6_XLLM_ERROR_GET(xl6XllmErrorDiagnosticTimeToFirstByteMs, uint64_t, tDiagnostics.uTimeToFirstByteMs)
XL6_XLLM_ERROR_GET(xl6XllmErrorDiagnosticTransferDurationMs, uint64_t, tDiagnostics.uTransferDurationMs)
XL6_XLLM_ERROR_GET(xl6XllmErrorDiagnosticTotalDurationMs, uint64_t, tDiagnostics.uTotalDurationMs)
XL6_XLLM_ERROR_GET(xl6XllmErrorDiagnosticRequestBytes, uint64_t, tDiagnostics.uRequestBytes)
XL6_XLLM_ERROR_GET(xl6XllmErrorDiagnosticResponseBodyBytes, uint64_t, tDiagnostics.uResponseBodyBytes)
XL6_XLLM_ERROR_GET(xl6XllmErrorDiagnosticContextDeadlineMs, uint64_t, tDiagnostics.uContextDeadlineMs)
XL6_XLLM_ERROR_GET(xl6XllmErrorDiagnosticEffectiveTimeoutMs, uint64_t, tDiagnostics.uEffectiveTimeoutMs)
XL6_XLLM_ERROR_GET(xl6XllmErrorDiagnosticTransportError, const char*, tDiagnostics.sTransportError)
XL6_XLLM_ERROR_GET(xl6XllmErrorDiagnosticTransportPhase, const char*, tDiagnostics.sTransportPhase)
XL6_XLLM_ERROR_GET(xl6XllmErrorDiagnosticContextStatus, const char*, tDiagnostics.sContextStatus)
XL6_XLLM_ERROR_GET(xl6XllmErrorDiagnosticDialect, const char*, tDiagnostics.sDialect)
XL6_XLLM_ERROR_GET(xl6XllmErrorDiagnosticIdempotencyKeyPresent, bool, tDiagnostics.bIdempotencyKeyPresent)
XL6_XLLM_ERROR_GET(xl6XllmErrorDiagnosticLastProgressKind, uint8_t, tDiagnostics.uLastProgressKind)
XL6_XLLM_ERROR_GET(xl6XllmErrorDiagnosticResponseStatus, uint16_t, tDiagnostics.uResponseStatus)
XL6_XLLM_ERROR_GET(xl6XllmErrorDiagnosticLastProgressMs, uint32_t, tDiagnostics.uLastProgressMs)

#undef XL6_XLLM_ERROR_GET

extern const XL6_ForeignViewDescriptorV1 xl6XllmProfilePolicy;
static inline void xl6XllmProfileRollback(xllm_model_profile* profile) { (void)profile; }
bool xl6XllmProfileCopyIdentity(xllm_model_profile* profile, xstrview id, xstrview model);
void xl6XllmProfileReset(xllm_model_profile* profile);

extern const XL6_ForeignViewDescriptorV1 xl6XllmClientPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6XllmClientConfigPolicy;
static inline void xl6XllmClientConfigRollback(xllm_client_config* config) { (void)config; }

typedef struct XL6XllmClientText {
    const char* sBaseUrl;
    const char* sModel;
    const char* sApiKey;
    const char* sReasoningEffort;
    const char* sUserAgent;
    const char* sCaPem;
    const char* sProxyHost;
    const char* sProxyUser;
    const char* sProxyPass;
    const char* sProxyBypass;
} XL6XllmClientText;

typedef struct XL6XllmCallbackOwner {
    xrtownershipref reference;
    bool (*Hold)(const void*);
    bool (*Drop)(const void*);
} XL6XllmCallbackOwner;

typedef struct XL6XllmHooks XL6XllmHooks;
typedef struct XL6XllmOperation XL6XllmOperation;

/* Creator-thread aliases each trace one held reference to the current
 * default. A started call separately owns its immutable snapshot. */
typedef struct XL6XllmClient {
    xllm_client* native;
    size_t references;
    XL6XllmCallbackOwner exchange;
    xllm_exchange_fn exchangeHandler;
    void* exchangeData;
    uint64_t exchangeThread;
    XL6XllmHooks* hooks;
    XL6XllmOperation* active;
    /* Managed only by the creator thread. While a native worker uses this
     * client no language hook may be installed on it. */
    size_t workerReaders;
    /* One running-engine pin per retained client reference, including
     * in-flight calls and session owners. NULL for the private engine. */
    xnetengine* borrowed;
    /* Immutable store snapshot, one ownership edge per client reference. */
    xvalue* trust;
} XL6XllmClient;

typedef struct XL6XllmCall {
    xllm_call* native;
    XL6XllmClient* client;
    bool waited;
    bool streaming;
    XL6XllmHooks* snapshot;
} XL6XllmCall;

typedef struct XL6XllmStreamCall {
    XL6XllmCall base;
    XL6XllmCallbackOwner events;
} XL6XllmStreamCall;

struct XL6XllmOperation {
    XL6XllmClient* client;
    const void* writer;
    XL6XllmOperation* previous;
    XL6XllmHooks* displaced;
};

bool xl6XllmRequestSetHooks(xllm_request*, const xllm_hooks*, const XL6XllmCallbackOwner*);
bool xl6XllmClientSetHooks(XL6XllmClient*, const xllm_hooks*, const XL6XllmCallbackOwner*);
void xl6XllmReleaseHooks(const xllm_hooks* table);
bool xl6XllmRetainClient(XL6XllmClient* client);
bool xl6XllmTraceClient(const void* raw, XL6_ModuleOwnershipVisit visit, void* context);
void xl6XllmDrainHooks(XL6XllmHooks* slot);

static inline void xl6XllmEnter(XL6XllmOperation* scope, XL6XllmClient* client, const void* writer)
{
    scope->client = client;
    if (client) {
        scope->writer = writer;
        scope->previous = client->active;
        scope->displaced = NULL;
        client->active = scope;
    }
}

static inline void xl6XllmLeave(XL6XllmOperation* scope)
{
    if (scope->client) {
        scope->client->active = scope->previous;
        if (scope->displaced) xl6XllmDrainHooks(scope->displaced);
    }
}

static inline bool xl6XllmInFlight(const XL6XllmClient* client, const void* writer)
{
    for (const XL6XllmOperation* op = client ? client->active : NULL; op; op = op->previous)
        if (op->writer == writer) return true;
    return false;
}

static inline const char* xl6XllmHookTransportError(const xllm_diagnostics* value) { return value->sTransportError; }
static inline const char* xl6XllmHookTransportPhase(const xllm_diagnostics* value) { return value->sTransportPhase; }
static inline const char* xl6XllmHookContextStatus(const xllm_diagnostics* value) { return value->sContextStatus; }
static inline const char* xl6XllmHookDialect(const xllm_diagnostics* value) { return value->sDialect; }

extern const XL6_ForeignViewDescriptorV1 xl6XllmCallPolicy;
void xl6XllmReleaseClient(XL6XllmClient* client);
void xl6XllmReleaseCall(XL6XllmCall* call);
int xl6XllmStart(XL6XllmClient* client, const xllm_request* request, const xllm_stream_callbacks* callbacks,
                 XL6XllmCall** output, xllm_error* error);
bool xl6XllmRequestSetCancel(xllm_request* request, xvalue* token);

static inline bool xl6XllmRequestClearCancel(xllm_request* request)
{
    return xl6XllmRequestSetCancel(request, NULL);
}

static inline bool xl6XllmCancel(XL6XllmCall* call)
{
    return xllmCallCancel(call->native);
}

extern const XL6_ForeignViewDescriptorV1 xl6XllmFuturePolicy;
int xl6XllmFutureWaitCancel(xfuture* future, int64 timeout, xvalue* token, int* status);

/* The provider lends its completion signal until the first Wait. Obtain
 * an XRT reference before leaving the call, never a pointer to the result.
 * Only xllmCallWait parses the response and produces model diagnostics. */
static inline xfuture* xl6XllmBorrowFuture(const XL6XllmCall* call)
{
    xfuture* future = call->waited ? NULL : xllmCallFuture(call->native);
    if (!future) xrtSetErrorKind(XERR_STATE);
    return future;
}

static inline int xl6XllmFutureDone(const XL6XllmCall* call, bool* done)
{
    xfuture* future = xl6XllmBorrowFuture(call);
    if (!future) return 0;
    *done = xrtFutureDone(future);
    return 1;
}

static inline int xl6XllmKeepFuture(const XL6XllmCall* call, xfuture** output)
{
    xfuture* future = xl6XllmBorrowFuture(call);
    *output = future ? xrtFutureRef(future) : NULL;
    return *output ? 0 : -1;
}

/* Keep a distinct rollback symbol when other packages import the same
 * core destructor with their own nominal Future types. */
static inline void xl6XllmReleaseFuture(xfuture* future)
{
    xrtFutureDestroy(future);
}

static inline int xl6XllmFutureState(const xfuture* future)
{
    return (int)xrtFutureState(future);
}

static inline int xl6XllmFutureWait(xfuture* future, int64 timeout)
{
    return (int)xrtFutureWaitFor(future, timeout);
}

static inline bool xl6XllmFutureRaiseCause(const xfuture* future)
{
    const xerror* cause = xrtFutureError(future);
    if (!cause) return true;
    xrtSetError(cause);
    return false;
}

static inline int xl6XllmClientRequestConditions(XL6XllmClient* client, const xllm_request* request,
                                                  xllm_request_conditions* output, xllm_error* issue)
{
    return xllmClientRequestConditions(client->native, request, output, issue);
}

static inline bool xl6XllmClientSetProfile(XL6XllmClient* client, const xllm_model_profile* profile, xllm_error* error)
{
    return xllmClientSetModelProfile(client->native, profile, error);
}

/* The checked input text and optional profile live only through Create.
 * The provider copies the text it needs. NULL is an ordinary failed Create
 * with a populated issue, separate from a failed language owner admission. */
static inline xllm_client_config xl6XllmClientSettings(const xllm_client_config* settings,
    const XL6XllmClientText* text, const xllm_model_profile* profile)
{
    xllm_client_config config = *settings;
    config.pModelProfile = profile;
    config.sBaseUrl = text->sBaseUrl;
    config.sModel = text->sModel;
    config.sApiKey = text->sApiKey;
    config.sReasoningEffort = text->sReasoningEffort;
    config.sUserAgent = text->sUserAgent;
    config.sCaPem = text->sCaPem;
    config.sProxyHost = text->sProxyHost;
    config.sProxyUser = text->sProxyUser;
    config.sProxyPass = text->sProxyPass;
    config.sProxyBypass = text->sProxyBypass;
    return config;
}

static inline int xl6XllmClientOpen(const xllm_client_config* settings, xllm_error* issue,
    const XL6XllmClientText* text, const xllm_model_profile* profile, XL6XllmClient** output)
{
    xllm_client_config config = xl6XllmClientSettings(settings, text, profile);
    *output = NULL;
    xllm_client* native = xllmClientCreate(&config, issue);
    if (!native) return 0;
    XL6XllmClient* client = xrtMalloc(sizeof(*client));
    if (!client) {
        xllmClientDestroy(native);
        xrtSetErrorKind(XERR_MEMORY);
        return -1;
    }
    *client = (XL6XllmClient){.native = native, .references = 1};
    *output = client;
    return 0;
}

#define xl6XllmClientSetBuiltin xl6XllmClientSetProfile
#define xl6XllmClientOpenBuiltin xl6XllmClientOpen

static inline bool xl6XllmExchangeCancelled(const xllm_exchange_request* request)
{
    return request->pCancel && xrtCancelRequested(request->pCancel);
}

int xl6XllmClientOpenExchange(const xllm_client_config* settings, xllm_error* issue,
    const char* baseUrl, const char* model, xllm_exchange_fn handler, void* data,
    const XL6XllmCallbackOwner* owner, XL6XllmClient** output);

int xl6XllmClientOpenOn(const xllm_client_config* settings, xvalue* engine, xllm_error* issue,
    const XL6XllmClientText* text, const xllm_model_profile* profile, XL6XllmClient** output);
#define xl6XllmClientOpenBuiltinOn xl6XllmClientOpenOn

int xl6XllmClientOpenTrusted(const xllm_client_config* settings, xllm_error* issue, xvalue* trust,
    const XL6XllmClientText* text, const xllm_model_profile* profile, XL6XllmClient** output);
#define xl6XllmClientOpenTrustedBuiltin xl6XllmClientOpenTrusted
int xl6XllmClientOpenTrustedOn(const xllm_client_config* settings, xvalue* engine, xllm_error* issue,
    xvalue* trust, const XL6XllmClientText* text, const xllm_model_profile* profile, XL6XllmClient** output);
#define xl6XllmClientOpenTrustedBuiltinOn xl6XllmClientOpenTrustedOn

/* A completion or drain on the worker that must make progress can deadlock. */
static inline bool xl6XllmCanBlock(const XL6XllmClient* client)
{
    if (!client->borrowed || !xrtNetEngineCurrent(client->borrowed)) return true;
    xrtSetErrorKind(XERR_STATE);
    return false;
}

int xl6XllmClientCopyProfile(const XL6XllmClient* client, xllm_model_profile* output, bool* found);

/* point in cstring.take requires an exact void* ABI. */
static inline void* xl6XllmClientJson(XL6XllmClient* client, const xllm_request* request, xllm_error* issue)
{
    return xllmClientBuildRequestJson(client->native, request, issue);
}

typedef struct XL6XllmCompletion {
    xllm_result result;
    xllm_response* response;
    xerror* transportError;
} XL6XllmCompletion;
typedef struct XL6XllmCompletionCall {
    XL6XllmCompletion* result;
} XL6XllmCompletionCall;
typedef struct XL6XllmResponseWatch {
    xllm_response* response;
} XL6XllmResponseWatch;

extern const XL6_ForeignViewDescriptorV1 xl6XllmCompletionPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6XllmResponsePolicy;

/* An interrupted wait can also leave a lower-level XRT error on this
 * thread. Retain that diagnostic on the result instead of losing the
 * provider status and diagnostic to an exception. Other errors propagate. */
static inline xerror* xl6XllmTakeInterruption(xllm_result status)
{
    if (status != XLLM_RESULT_CANCELLED && status != XLLM_RESULT_TIMEOUT) return NULL;
    const xerror* error = xrtGetError();
    return error && (xrtErrorKind(error) == XERR_CANCELLED || xrtErrorKind(error) == XERR_TIMEOUT)
        ? xrtTakeError() : NULL;
}

static inline void xl6XllmCaptureInterruption(XL6XllmCompletion* result)
{
    result->transportError = xl6XllmTakeInterruption(result->result);
}

static inline const char* xl6XllmTransportMessage(const XL6XllmCompletion* item)
{
    return item->transportError ? xrtErrorMessage(item->transportError) : NULL;
}

static inline const char* xl6XllmTransportDomain(const XL6XllmCompletion* item)
{
    return item->transportError ? xrtErrorDomain(item->transportError) : NULL;
}

static inline int xl6XllmTransportCode(const XL6XllmCompletion* item)
{
    return item->transportError ? xrtErrorCode(item->transportError) : 0;
}

static inline int xl6XllmTransportKind(const XL6XllmCompletion* item)
{
    return item->transportError ? (int)xrtErrorKind(item->transportError) : 0;
}

static inline int xl6XllmComplete(XL6XllmClient* client, const xllm_request* request,
    const xllm_stream_callbacks* callbacks, XL6XllmCompletion** output, xllm_error* error)
{
    if (!xl6XllmCanBlock(client)) {
        *output = NULL;
        return -1;
    }
    XL6XllmCompletion* result = xrtMalloc(sizeof(*result));
    *output = result;
    if (!result) {
        xrtSetErrorKind(XERR_MEMORY);
        return -1;
    }
    result->response = NULL;
    XL6XllmOperation operation;
    xl6XllmEnter(&operation, client, NULL);
    result->result = xllmClientComplete(client->native, request, callbacks, &result->response, error);
    xl6XllmCaptureInterruption(result);
    xl6XllmLeave(&operation);
    return 0;
}

/* xllm_event.as is a tagged union. Check the tag before reading an
 * arm, including when the wrong field has the same machine width. */
static inline int xl6XllmWrongEvent(void)
{
    xrtSetErrorKind(XERR_STATE);
    return 0;
}

static inline int xl6XllmEventBlock(const xllm_event* event, size_t* output)
{
    switch (event->eKind) {
    case XLLM_EVENT_TEXT_DELTA:
    case XLLM_EVENT_REASONING_DELTA: *output = event->as.tText.iBlock; break;
    case XLLM_EVENT_TOOL_CALL_DELTA: *output = event->as.tToolCall.iBlock; break;
    case XLLM_EVENT_BLOCK_META: *output = event->as.tBlockMeta.iBlock; break;
    default: return xl6XllmWrongEvent();
    }
    return 1;
}

static inline bool xl6XllmTextEvent(const xllm_event* event)
{
    return event->eKind == XLLM_EVENT_TEXT_DELTA || event->eKind == XLLM_EVENT_REASONING_DELTA;
}

static inline int xl6XllmEventText(const xllm_event* event, xstrview* output)
{
    if (!xl6XllmTextEvent(event)) return xl6XllmWrongEvent();
    *output = (xstrview){event->as.tText.sData, event->as.tText.iLen};
    return 1;
}

static inline int xl6XllmEventLength(const xllm_event* event, size_t* output)
{
    if (!xl6XllmTextEvent(event)) return xl6XllmWrongEvent();
    *output = event->as.tText.iLen;
    return 1;
}

#define XL6_XLLM_EVENT_FIELD(name, kind, type, field)                                      \
    static inline int xl6XllmEvent##name(const xllm_event* event, type* output)            \
    {                                                                                       \
        if (event->eKind != XLLM_EVENT_##kind) return xl6XllmWrongEvent();                    \
        *output = event->as.field;                                                           \
        return 1;                                                                            \
    }

XL6_XLLM_EVENT_FIELD(Tool, TOOL_CALL_DELTA, size_t, tToolCall.iIndex)
XL6_XLLM_EVENT_FIELD(ToolId, TOOL_CALL_DELTA, const char*, tToolCall.sIdDelta)
XL6_XLLM_EVENT_FIELD(ToolName, TOOL_CALL_DELTA, const char*, tToolCall.sNameDelta)
XL6_XLLM_EVENT_FIELD(ToolArguments, TOOL_CALL_DELTA, const char*, tToolCall.sArgumentsDelta)
XL6_XLLM_EVENT_FIELD(BlockKind, BLOCK_META, unsigned int, tBlockMeta.eKind)
XL6_XLLM_EVENT_FIELD(BlockEnd, BLOCK_META, bool, tBlockMeta.bEnd)
XL6_XLLM_EVENT_FIELD(Usage, USAGE, xllm_usage, tUsage)
#undef XL6_XLLM_EVENT_FIELD

static inline bool xl6XllmResponseEvent(const xllm_event* event)
{
    return event->eKind == XLLM_EVENT_RESPONSE_START || event->eKind == XLLM_EVENT_RESPONSE_DONE;
}

static inline int xl6XllmEventStatus(const xllm_event* event, unsigned int* output)
{
    if (!xl6XllmResponseEvent(event)) return xl6XllmWrongEvent();
    *output = event->as.tResponse.uHttpStatus;
    return 1;
}

static inline int xl6XllmEventRequestId(const xllm_event* event, const char** output)
{
    if (!xl6XllmResponseEvent(event)) return xl6XllmWrongEvent();
    *output = event->as.tResponse.sRequestId;
    return 1;
}

/* Complete destroys all native attempts before returning. The generated
 * callback owner lives through this call, including transport callbacks. */
static inline int xl6XllmCompleteEvents(XL6XllmClient* client, const xllm_request* request, xllm_error* issue,
    xllm_event_fn event, void* data, const XL6XllmCallbackOwner* owner, XL6XllmCompletion** output)
{
    (void)owner;
    const xllm_stream_callbacks callbacks = {data, event};
    return xl6XllmComplete(client, request, &callbacks, output, issue);
}

int xl6XllmStartEvents(XL6XllmClient* client, const xllm_request* request, xllm_error* issue,
    xllm_event_fn event, void* data, const XL6XllmCallbackOwner* owner, XL6XllmCall** output);

static inline int xl6XllmWait(XL6XllmCall* call, XL6XllmCompletion** output, xllm_error* error)
{
    if (!xl6XllmCanBlock(call->client)) {
        *output = NULL;
        return -1;
    }
    XL6XllmCompletion* result = xrtMalloc(sizeof(*result));
    *output = result;
    if (!result) {
        xrtSetErrorKind(XERR_MEMORY);
        return -1;
    }
    result->response = NULL;
    call->waited = true;
    result->result = xllmCallWait(call->native, &result->response, error);
    xl6XllmCaptureInterruption(result);
    return 0;
}

static inline void xl6XllmReleaseCompletion(XL6XllmCompletion* result)
{
    if (result->transportError) xrtErrorFree(result->transportError);
    xllmResponseDestroy(result->response);
    xrtFree(result);
}

/* Fixed buffers need cstring conversion. Scalar getters do not copy the
 * entire diagnostics record. The enclosing completion bounds all reads. */
#define XL6_XLLM_RESPONSE_GET(name, type, member)                    \
    static inline type name(const xllm_response* response)           \
    {                                                               \
        return response->member;                                    \
    }

XL6_XLLM_RESPONSE_GET(xl6XllmResponseDiagnosticAttemptCount, unsigned int, tDiagnostics.uAttemptCount)
XL6_XLLM_RESPONSE_GET(xl6XllmResponseDiagnosticMaxAttempts, unsigned int, tDiagnostics.uMaxAttempts)
XL6_XLLM_RESPONSE_GET(xl6XllmResponseDiagnosticRetryAfterMs, unsigned int, tDiagnostics.uRetryAfterMs)
XL6_XLLM_RESPONSE_GET(xl6XllmResponseDiagnosticRetryable, bool, tDiagnostics.bRetryable)
XL6_XLLM_RESPONSE_GET(xl6XllmResponseDiagnosticRetryExhausted, bool, tDiagnostics.bRetryExhausted)
XL6_XLLM_RESPONSE_GET(xl6XllmResponseDiagnosticResponseStarted, bool, tDiagnostics.bResponseStarted)
XL6_XLLM_RESPONSE_GET(xl6XllmResponseDiagnosticModelDataDelivered, bool, tDiagnostics.bModelDataDelivered)
XL6_XLLM_RESPONSE_GET(xl6XllmResponseDiagnosticReusedConnection, bool, tDiagnostics.bReusedConnection)
XL6_XLLM_RESPONSE_GET(xl6XllmResponseDiagnosticContextAttached, bool, tDiagnostics.bContextAttached)
XL6_XLLM_RESPONSE_GET(xl6XllmResponseDiagnosticToolCallDropped, bool, tDiagnostics.bToolCallDropped)
XL6_XLLM_RESPONSE_GET(xl6XllmResponseDiagnosticOpenDraft, bool, tDiagnostics.bOpenDraft)
XL6_XLLM_RESPONSE_GET(xl6XllmResponseDiagnosticTransportStatus, int, tDiagnostics.iTransportStatus)
XL6_XLLM_RESPONSE_GET(xl6XllmResponseDiagnosticSystemError, int, tDiagnostics.iSystemError)
XL6_XLLM_RESPONSE_GET(xl6XllmResponseDiagnosticStartedMs, uint64_t, tDiagnostics.uStartedMs)
XL6_XLLM_RESPONSE_GET(xl6XllmResponseDiagnosticConnectedMs, uint64_t, tDiagnostics.uConnectedMs)
XL6_XLLM_RESPONSE_GET(xl6XllmResponseDiagnosticRequestSentMs, uint64_t, tDiagnostics.uRequestSentMs)
XL6_XLLM_RESPONSE_GET(xl6XllmResponseDiagnosticFirstByteMs, uint64_t, tDiagnostics.uFirstByteMs)
XL6_XLLM_RESPONSE_GET(xl6XllmResponseDiagnosticFirstTokenMs, uint64_t, tDiagnostics.uFirstTokenMs)
XL6_XLLM_RESPONSE_GET(xl6XllmResponseDiagnosticHeadersMs, uint64_t, tDiagnostics.uHeadersMs)
XL6_XLLM_RESPONSE_GET(xl6XllmResponseDiagnosticCompletedMs, uint64_t, tDiagnostics.uCompletedMs)
XL6_XLLM_RESPONSE_GET(xl6XllmResponseDiagnosticConnectDurationMs, uint64_t, tDiagnostics.uConnectDurationMs)
XL6_XLLM_RESPONSE_GET(xl6XllmResponseDiagnosticTimeToFirstByteMs, uint64_t, tDiagnostics.uTimeToFirstByteMs)
XL6_XLLM_RESPONSE_GET(xl6XllmResponseDiagnosticTransferDurationMs, uint64_t, tDiagnostics.uTransferDurationMs)
XL6_XLLM_RESPONSE_GET(xl6XllmResponseDiagnosticTotalDurationMs, uint64_t, tDiagnostics.uTotalDurationMs)
XL6_XLLM_RESPONSE_GET(xl6XllmResponseDiagnosticRequestBytes, uint64_t, tDiagnostics.uRequestBytes)
XL6_XLLM_RESPONSE_GET(xl6XllmResponseDiagnosticResponseBodyBytes, uint64_t, tDiagnostics.uResponseBodyBytes)
XL6_XLLM_RESPONSE_GET(xl6XllmResponseDiagnosticContextDeadlineMs, uint64_t, tDiagnostics.uContextDeadlineMs)
XL6_XLLM_RESPONSE_GET(xl6XllmResponseDiagnosticEffectiveTimeoutMs, uint64_t, tDiagnostics.uEffectiveTimeoutMs)
XL6_XLLM_RESPONSE_GET(xl6XllmResponseDiagnosticTransportError, const char*, tDiagnostics.sTransportError)
XL6_XLLM_RESPONSE_GET(xl6XllmResponseDiagnosticTransportPhase, const char*, tDiagnostics.sTransportPhase)
XL6_XLLM_RESPONSE_GET(xl6XllmResponseDiagnosticContextStatus, const char*, tDiagnostics.sContextStatus)
XL6_XLLM_RESPONSE_GET(xl6XllmResponseDiagnosticDialect, const char*, tDiagnostics.sDialect)
XL6_XLLM_RESPONSE_GET(xl6XllmResponseDiagnosticIdempotencyKeyPresent, bool, tDiagnostics.bIdempotencyKeyPresent)
XL6_XLLM_RESPONSE_GET(xl6XllmResponseDiagnosticLastProgressKind, uint8_t, tDiagnostics.uLastProgressKind)
XL6_XLLM_RESPONSE_GET(xl6XllmResponseDiagnosticResponseStatus, uint16_t, tDiagnostics.uResponseStatus)
XL6_XLLM_RESPONSE_GET(xl6XllmResponseDiagnosticLastProgressMs, uint32_t, tDiagnostics.uLastProgressMs)

#undef XL6_XLLM_RESPONSE_GET

#define XL6_XLLM_RESPONSE_AT(name, count, items, member, type)                     \
    static inline int name(const xllm_response* response, size_t index, type* out) \
    {                                                                             \
        if (!xl6XllmIndex(index, response->count)) return 0;                      \
        *out = response->items[index].member;                                     \
        return 1;                                                                 \
    }

XL6_XLLM_RESPONSE_AT(xl6XllmResponseBlockKindAt, iBlockCount, pBlocks, eKind, unsigned int)
XL6_XLLM_RESPONSE_AT(xl6XllmResponseBlockTextAt, iBlockCount, pBlocks, sText, const char*)
XL6_XLLM_RESPONSE_AT(xl6XllmResponseBlockToolIndexAt, iBlockCount, pBlocks, iToolIndex, size_t)
XL6_XLLM_RESPONSE_AT(xl6XllmResponseBlockNativeAt, iBlockCount, pBlocks, sNative, const char*)
XL6_XLLM_RESPONSE_AT(xl6XllmResponseToolIdAt, iToolCallCount, pToolCalls, sId, const char*)
XL6_XLLM_RESPONSE_AT(xl6XllmResponseToolNameAt, iToolCallCount, pToolCalls, sName, const char*)
XL6_XLLM_RESPONSE_AT(xl6XllmResponseToolArgumentsAt, iToolCallCount, pToolCalls, sArgumentsJson, const char*)

#undef XL6_XLLM_RESPONSE_AT

/* xllmMessageFromResponse calls Init and requires an empty output. An empty
 * logical message can still have buffers, so check every owning pointer. */
static inline bool xl6XllmResponseCopyTo(const xllm_response* response, xllm_message* output)
{
    if (output->sContent || output->sReasoningContent || output->sToolCallId ||
        output->pToolCalls || output->pParts || output->sNative) return false;
    return xllmMessageFromResponse(response, output);
}

extern const XL6_ForeignViewDescriptorV1 xl6XllmHistoryPolicy;

/* Compatibility API. Preserve a null result on provider allocation failure. */
static inline int xl6XllmHistoryOpen(xllm_history** output)
{
    *output = xllmHistoryCreate();
    return 0;
}

static inline bool xl6XllmHistoryHas(const xllm_history* history, size_t index)
{
    return xllmHistoryAt(history, index) != NULL;
}

/* The next mutation can move every element. Only a scalar or a checked
 * copy of the selected field may escape this call. */
static inline const xllm_message* xl6XllmHistoryItem(const xllm_history* history, size_t index)
{
    const xllm_message* item = xllmHistoryAt(history, index);
    if (!item) xrtSetErrorKind(XERR_RANGE);
    return item;
}

#define XL6_XLLM_HISTORY_FIELD(name, member, type)                                    \
    static inline int name(const xllm_history* history, size_t index, type* output)    \
    {                                                                                \
        const xllm_message* item = xl6XllmHistoryItem(history, index);                \
        if (!item) return 0;                                                         \
        *output = item->member;                                                      \
        return 1;                                                                    \
    }

XL6_XLLM_HISTORY_FIELD(xl6XllmHistoryRoleAt, eRole, unsigned int)
XL6_XLLM_HISTORY_FIELD(xl6XllmHistoryContentAt, sContent, const char*)
XL6_XLLM_HISTORY_FIELD(xl6XllmHistoryReasoningAt, sReasoningContent, const char*)
XL6_XLLM_HISTORY_FIELD(xl6XllmHistoryToolCallIdAt, sToolCallId, const char*)
XL6_XLLM_HISTORY_FIELD(xl6XllmHistoryNativeJsonAt, sNative, const char*)
XL6_XLLM_HISTORY_FIELD(xl6XllmHistoryPartCountAt, iPartCount, size_t)
XL6_XLLM_HISTORY_FIELD(xl6XllmHistoryToolCallCountAt, iToolCallCount, size_t)
XL6_XLLM_HISTORY_FIELD(xl6XllmHistoryPartCapacityAt, iPartCap, size_t)
XL6_XLLM_HISTORY_FIELD(xl6XllmHistoryToolCallCapacityAt, iToolCallCap, size_t)

#undef XL6_XLLM_HISTORY_FIELD

#define XL6_XLLM_HISTORY_CHILD(name, read, type)                                      \
    static inline int name(const xllm_history* history, size_t index, size_t child,   \
                           type* output)                                             \
    {                                                                                \
        const xllm_message* item = xl6XllmHistoryItem(history, index);                \
        return item && read(item, child, output);                                     \
    }

XL6_XLLM_HISTORY_CHILD(xl6XllmHistoryPartKindAt, xl6XllmPartKindAt, unsigned int)
XL6_XLLM_HISTORY_CHILD(xl6XllmHistoryPartDataAt, xl6XllmPartDataAt, xbytesview)
XL6_XLLM_HISTORY_CHILD(xl6XllmHistoryPartTextAt, xl6XllmPartTextAt, const char*)
XL6_XLLM_HISTORY_CHILD(xl6XllmHistoryPartNativeTypeAt, xl6XllmPartNativeTypeAt, const char*)
XL6_XLLM_HISTORY_CHILD(xl6XllmHistoryPartMediaTypeAt, xl6XllmPartMediaTypeAt, const char*)
XL6_XLLM_HISTORY_CHILD(xl6XllmHistoryPartSourceUrlAt, xl6XllmPartSourceUrlAt, const char*)
XL6_XLLM_HISTORY_CHILD(xl6XllmHistoryPartDetailAt, xl6XllmPartDetailAt, const char*)
XL6_XLLM_HISTORY_CHILD(xl6XllmHistoryToolIdAt, xl6XllmToolIdAt, const char*)
XL6_XLLM_HISTORY_CHILD(xl6XllmHistoryToolNameAt, xl6XllmToolNameAt, const char*)
XL6_XLLM_HISTORY_CHILD(xl6XllmHistoryToolArgumentsAt, xl6XllmToolArgumentsAt, const char*)

#undef XL6_XLLM_HISTORY_CHILD

#endif
