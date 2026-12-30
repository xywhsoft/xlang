#ifndef XLLM_API_H
#define XLLM_API_H

#include <xllm/features.h>
#include <xrt.h>

#if defined(XLLM_FEATURE_XLLM)

#if !defined(XRT_FEATURE_FUTURE_BRIDGE)
#error "xllm requires future_bridge (XRT_FEATURE_FUTURE_BRIDGE)"
#endif
#if !defined(XRT_FEATURE_TLS_STREAM_DIAL_PROXY)
#error "xllm requires tls_stream_dial_proxy (XRT_FEATURE_TLS_STREAM_DIAL_PROXY)"
#endif
#if !defined(XRT_FEATURE_JSON_WRITE)
#error "xllm requires json_write (XRT_FEATURE_JSON_WRITE)"
#endif

/* The selected product requires its complete declared dependency set. */
#if !defined(XRT_FEATURE_JSON_READ)
#error "xllm requires json_read (XRT_FEATURE_JSON_READ)"
#endif
#if !defined(XRT_FEATURE_FILE_WHOLE)
#error "xllm requires file_whole (XRT_FEATURE_FILE_WHOLE)"
#endif
#if !defined(XRT_FEATURE_DIR)
#error "xllm requires dir (XRT_FEATURE_DIR)"
#endif
#if !defined(XRT_FEATURE_CODEC_BASE64)
#error "xllm requires codec_base64 (XRT_FEATURE_CODEC_BASE64)"
#endif
#if !defined(XRT_FEATURE_NET_TCP_DIAL_SYNC)
#error "xllm requires net_tcp_dial_sync (XRT_FEATURE_NET_TCP_DIAL_SYNC)"
#endif
#if !defined(XRT_FEATURE_NET_TCP_DIAL_FUTURE)
#error "xllm requires net_tcp_dial_future (XRT_FEATURE_NET_TCP_DIAL_FUTURE)"
#endif
#if !defined(XRT_FEATURE_NET_PROXY_DIAL)
#error "xllm requires net_proxy_dial (XRT_FEATURE_NET_PROXY_DIAL)"
#endif
#if !defined(XRT_FEATURE_NET_TCP_FUTURE)
#error "xllm requires net_tcp_future (XRT_FEATURE_NET_TCP_FUTURE)"
#endif
#if !defined(XRT_FEATURE_TLS_STREAM_DIAL_FUTURE)
#error "xllm requires tls_stream_dial_future (XRT_FEATURE_TLS_STREAM_DIAL_FUTURE)"
#endif
#if !defined(XRT_FEATURE_TLS_STREAM_FUTURE)
#error "xllm requires tls_stream_future (XRT_FEATURE_TLS_STREAM_FUTURE)"
#endif
#if !defined(XRT_FEATURE_TLS_STREAM_LISTENER)
#error "xllm requires tls_stream_listener (XRT_FEATURE_TLS_STREAM_LISTENER)"
#endif
#if !defined(XRT_FEATURE_TLS_STREAM_LISTENER_SYNC)
#error "xllm requires tls_stream_listener_sync (XRT_FEATURE_TLS_STREAM_LISTENER_SYNC)"
#endif
#if !defined(XRT_FEATURE_TLS_CLIENT_VERIFY)
#error "xllm requires tls_client_verify (XRT_FEATURE_TLS_CLIENT_VERIFY)"
#endif
#if !defined(XRT_FEATURE_TLS_RECORD_AES)
#error "xllm requires tls_record_aes (XRT_FEATURE_TLS_RECORD_AES)"
#endif
#if !defined(XRT_FEATURE_TLS_SCHEDULE_SHA256)
#error "xllm requires tls_schedule_sha256 (XRT_FEATURE_TLS_SCHEDULE_SHA256)"
#endif
#if !defined(XRT_FEATURE_TLS_SCHEDULE_SHA384)
#error "xllm requires tls_schedule_sha384 (XRT_FEATURE_TLS_SCHEDULE_SHA384)"
#endif
#if !defined(XRT_FEATURE_TLS_KEY_EXCHANGE_X25519)
#error "xllm requires tls_key_exchange_x25519 (XRT_FEATURE_TLS_KEY_EXCHANGE_X25519)"
#endif
#if !defined(XRT_FEATURE_TLS_KEY_EXCHANGE_P256)
#error "xllm requires tls_key_exchange_p256 (XRT_FEATURE_TLS_KEY_EXCHANGE_P256)"
#endif
#if !defined(XRT_FEATURE_TLS_IDENTITY_RSA)
#error "xllm requires tls_identity_rsa (XRT_FEATURE_TLS_IDENTITY_RSA)"
#endif
#if !defined(XRT_FEATURE_TLS_VERIFY)
#error "xllm requires tls_verify (XRT_FEATURE_TLS_VERIFY)"
#endif
#if !defined(XRT_FEATURE_X509_STORE_SYSTEM)
#error "xllm requires x509_store_system (XRT_FEATURE_X509_STORE_SYSTEM)"
#endif
#if !defined(XRT_FEATURE_HTTP1_BODY)
#error "xllm requires http1_body (XRT_FEATURE_HTTP1_BODY)"
#endif
#if !defined(XRT_FEATURE_THREAD)
#error "xllm requires thread (XRT_FEATURE_THREAD)"
#endif
#if !defined(XRT_FEATURE_MUTEX)
#error "xllm requires mutex (XRT_FEATURE_MUTEX)"
#endif
#if !defined(XRT_FEATURE_CANCEL)
#error "xllm requires cancel (XRT_FEATURE_CANCEL)"
#endif
#if !defined(XRT_FEATURE_TIME)
#error "xllm requires time (XRT_FEATURE_TIME)"
#endif


/*
 * xllm v3: the shared foundation for agent workloads.
 *
 * One model call, one API, three provider wire dialects (Chat Completions,
 * OpenAI Responses, Anthropic Messages). The library owns request
 * serialization, HTTP transport, SSE decoding, tool-call assembly and
 * diagnostics. It deliberately does not execute tools, manage conversation
 * history, compact context, or run an agent loop.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define XLLM_VERSION_MAJOR 4
#define XLLM_VERSION_MINOR 0
#define XLLM_VERSION_PATCH 0

/* Compatibility APIs remain source compatible in 3.1. Define
 * XLLM_ENABLE_DEPRECATED_WARNINGS before including this header when migrating
 * new code and the compiler will identify calls that belong in xllm-session
 * or in create/request-time configuration. */
#if defined(XLLM_ENABLE_DEPRECATED_WARNINGS)
#  if defined(_MSC_VER)
#    define XLLM_DEPRECATED(sMessage) __declspec(deprecated(sMessage))
#  elif defined(__GNUC__) || defined(__clang__)
#    define XLLM_DEPRECATED(sMessage) __attribute__((deprecated(sMessage)))
#  else
#    define XLLM_DEPRECATED(sMessage)
#  endif
#else
#  define XLLM_DEPRECATED(sMessage)
#endif

typedef struct xllm_client xllm_client;
typedef struct xllm_call xllm_call;
typedef struct xllm_hooks xllm_hooks;
typedef struct xcancel xcancel;
typedef struct xllm_request xllm_request;
/* Borrowed XRT runtime handles; only meaningful when building against XRT. */
typedef struct xnetengine xnetengine;
typedef struct xfuture xfuture;
typedef struct xx509store xx509store;

typedef enum xllm_result {
    XLLM_RESULT_OK = 0,
    XLLM_RESULT_ERROR = -1,
    XLLM_RESULT_TIMEOUT = -2,
    XLLM_RESULT_CANCELLED = -3
} xllm_result;

typedef enum xllm_error_code {
    XLLM_ERROR_NONE = 0,
    XLLM_ERROR_INVALID_ARGUMENT,
    XLLM_ERROR_OUT_OF_MEMORY,
    XLLM_ERROR_NETWORK,
    XLLM_ERROR_TIMEOUT,
    XLLM_ERROR_CANCELLED,
    XLLM_ERROR_AUTH,
    XLLM_ERROR_RATE_LIMIT,
    XLLM_ERROR_MODEL_NOT_FOUND,
    XLLM_ERROR_UPSTREAM,
    XLLM_ERROR_PROTOCOL,
    XLLM_ERROR_PARSE,
    /* Session-layer additions (appended: existing values stay stable). */
    XLLM_ERROR_LIMIT,   /* a single message exceeds the configured byte cap */
    XLLM_ERROR_HOOK,    /* a host-supplied session hook failed or re-entered */
    XLLM_ERROR_INCOMPLETE_RESPONSE, /* valid stream ended before model termination */
    XLLM_ERROR_OUTPUT_LIMIT, /* output cap interrupted a tool-call generation */
    /* Finished generation with invalid tool argument JSON. The entire batch
     * was rejected before any per-tool hook or dispatch. Never replay as HTTP. */
    XLLM_ERROR_TOOL_ARGUMENTS
} xllm_error_code;

typedef enum xllm_error_domain {
    XLLM_ERROR_DOMAIN_NONE = 0,
    XLLM_ERROR_DOMAIN_API,
    XLLM_ERROR_DOMAIN_MEMORY,
    XLLM_ERROR_DOMAIN_TRANSPORT,
    XLLM_ERROR_DOMAIN_PROVIDER,
    XLLM_ERROR_DOMAIN_PARSER,
    XLLM_ERROR_DOMAIN_HOOK,
    XLLM_ERROR_DOMAIN_RESOURCE
} xllm_error_domain;

typedef enum xllm_error_stage {
    XLLM_ERROR_STAGE_NONE = 0,
    XLLM_ERROR_STAGE_VALIDATE,
    XLLM_ERROR_STAGE_BUILD_REQUEST,
    XLLM_ERROR_STAGE_RESOLVE,
    XLLM_ERROR_STAGE_CONNECT,
    XLLM_ERROR_STAGE_PROXY,
    XLLM_ERROR_STAGE_TLS,
    XLLM_ERROR_STAGE_WRITE,
    XLLM_ERROR_STAGE_READ,
    XLLM_ERROR_STAGE_HTTP,
    XLLM_ERROR_STAGE_PARSE,
    XLLM_ERROR_STAGE_PROVIDER,
    XLLM_ERROR_STAGE_HOOK,
    XLLM_ERROR_STAGE_LIMIT,
    XLLM_ERROR_STAGE_WAIT
} xllm_error_stage;

#define XLLM_ERROR_CAUSE_VERSION 1u
/* Observed structured SSE server fault after text. Never grants replay. */
#define XLLM_SSE_SERVER_DRAFT "sse_server_draft"
/* Structured Responses server fault while assembling tool calls, before dispatch. */
#define XLLM_SSE_TOOL_DRAFT "sse_tool_draft"

/* Owned inline cause snapshot. It never stores request headers, bodies,
 * credentials, or xrt error data. Runtime kind/code are the numeric values
 * reported by the underlying xrt error when one exists; zero means absent. */
typedef struct xllm_error_cause {
    uint32_t Size;
    uint32_t Version;
    xllm_error_domain eDomain;
    xllm_error_stage eStage;
    int32_t iRuntimeKind;
    int32_t iRuntimeCode;
    int32_t iSystemCode;
    char sOperation[48];
    char sMessage[192];
} xllm_error_cause;

typedef enum xllm_progress_kind {
    XLLM_PROGRESS_NONE = 0,
    XLLM_PROGRESS_TEXT,
    XLLM_PROGRESS_REASONING,
    XLLM_PROGRESS_TOOL
} xllm_progress_kind;

typedef struct xllm_diagnostics {
    uint32_t uAttemptCount;
    uint32_t uMaxAttempts;
    uint32_t uRetryAfterMs;
    bool bRetryable;
    bool bRetryExhausted;
    bool bResponseStarted;
    bool bModelDataDelivered;
    bool bReusedConnection;
    bool bContextAttached;
    bool bToolCallDropped;  /* a lifecycle hook removed a tool call */
    bool bOpenDraft; /* failed SSE exchange, no terminal event or refusal */
    int32_t iTransportStatus;
    int32_t iSystemError;
    uint64_t uStartedMs;
    uint64_t uConnectedMs;
    uint64_t uRequestSentMs;
    uint64_t uFirstByteMs;
    uint64_t uFirstTokenMs;
    uint64_t uHeadersMs;
    uint64_t uCompletedMs;
    uint64_t uConnectDurationMs;
    uint64_t uTimeToFirstByteMs;
    uint64_t uTransferDurationMs;
    uint64_t uTotalDurationMs;
    uint64_t uRequestBytes;
    uint64_t uResponseBodyBytes;
    uint64_t uContextDeadlineMs;
    uint64_t uEffectiveTimeoutMs;
    char sTransportError[32];
    char sTransportPhase[32];
    char sContextStatus[32];
    char sDialect[24];
    /* An exact, case-insensitive Idempotency-Key extra header was present.
     * This records caller intent; the selected provider must honor the key. */
    bool bIdempotencyKeyPresent;
    uint8_t uLastProgressKind; /* xllm_progress_kind, nonblank live SSE only */
    uint16_t uResponseStatus; /* observed headers, independent of the failure code */
    uint32_t uLastProgressMs; /* since transport start, saturates at UINT32_MAX */
} xllm_diagnostics;

typedef struct xllm_error {
    xllm_error_code eCode;
    int32_t iTransportStatus;
    int32_t iHttpStatus;
    char sMessage[512];
    char sProviderMessage[2048];
    char sProviderCode[64];
    char sProviderType[64];
    char sRequestId[160];
    xllm_diagnostics tDiagnostics;
    xllm_error_cause tCause;
} xllm_error;

typedef enum xllm_role {
    XLLM_ROLE_SYSTEM = 0,
    XLLM_ROLE_USER,
    XLLM_ROLE_ASSISTANT,
    XLLM_ROLE_TOOL
} xllm_role;

typedef enum xllm_provider {
    XLLM_PROVIDER_OPENAI_COMPAT = 0,
    XLLM_PROVIDER_GLM,
    XLLM_PROVIDER_OPENAI_RESPONSES,
    XLLM_PROVIDER_ANTHROPIC
} xllm_provider;

typedef enum xllm_proxy_kind {
    XLLM_PROXY_NONE = 0,
    XLLM_PROXY_SOCKS5,
    XLLM_PROXY_HTTP_CONNECT
} xllm_proxy_kind;

/* ------------------------------------------------------------------ */
/* Multimodal content parts                                            */
/* ------------------------------------------------------------------ */

typedef enum xllm_part_kind {
    XLLM_PART_TEXT = 0,   /* UTF-8 text */
    XLLM_PART_REASONING,  /* replayed assistant reasoning text */
    XLLM_PART_IMAGE,      /* image bytes or URL reference */
    XLLM_PART_AUDIO,      /* audio bytes */
    XLLM_PART_FILE,       /* generic file/document bytes */
    XLLM_PART_NATIVE      /* provider-native JSON part, replayed verbatim */
} xllm_part_kind;

typedef struct xllm_part {
    xllm_part_kind eKind;
    char* sText;          /* TEXT/REASONING: content; NATIVE: raw JSON object */
    char* sNativeType;    /* NATIVE: provider block type for exact replay */
    char* sMediaType;     /* "image/png", "audio/wav", ... */
    char* sSourceUrl;     /* remote URL reference when the dialect supports it */
    char* sDetail;        /* image detail hint: auto/low/high */
    uint8_t* pData;       /* owned bytes for IMAGE/AUDIO/FILE */
    size_t iDataSize;
} xllm_part;

XRT_API void xllmPartInit(xllm_part* pPart, xllm_part_kind eKind);
/* Release a part constructed with the xllmPartSet* helpers (deep frees). */
XRT_API void xllmPartUnit(xllm_part* pPart);
/* Allocating setters are failure-atomic: false leaves the prior part value
 * valid and unchanged. */
XRT_API bool xllmPartSetText(xllm_part* pPart, const char* sText);
XRT_API bool xllmPartSetImageData(xllm_part* pPart, const void* pData, size_t iSize, const char* sMediaType);
XRT_API bool xllmPartSetImageUrl(xllm_part* pPart, const char* sUrl, const char* sMediaType);
XRT_API bool xllmPartSetAudioData(xllm_part* pPart, const void* pData, size_t iSize, const char* sMediaType);
XRT_API bool xllmPartSetFileData(xllm_part* pPart, const void* pData, size_t iSize, const char* sMediaType);
XRT_API bool xllmPartSetNative(xllm_part* pPart, const char* sNativeType, const char* sJson);

/* ------------------------------------------------------------------ */
/* Messages: text fast path + optional parts                           */
/* ------------------------------------------------------------------ */

/* A message carries either a plain text content (sContent, the fast path
 * session and memory build on) or a parts array. When iPartCount > 0 the
 * parts are authoritative and sContent must be NULL; every setter keeps
 * that invariant. */
typedef struct xllm_tool_call {
    char* sId;
    char* sName;
    char* sArgumentsJson;
} xllm_tool_call;

/* Ordered provider metadata stored in the existing message-native JSON slot.
 * Text and call arguments remain in the normal, editable message fields. */
#define XLLM_CHECKPOINT_PREFIX "{\"xllm_checkpoint_v1\":\""
#define XLLM_RESPONSES_REPLAY_PREFIX "{\"xllm_responses_v1\":\""

#define XLLM_ANTHROPIC_REPLAY_PREFIX "{\"xllm_anthropic_v1\":\""
#define XLLM_COMPLETIONS_REPLAY_PREFIX "{\"xllm_completions_v1\":\""

typedef struct xllm_message {
    xllm_role eRole;
    /* Text content must be valid UTF-8; the setters reject anything else
     * before it can ride into provider JSON. */
    char* sContent;            /* text fast path (NULL once parts are used) */
    char* sReasoningContent;   /* assistant reasoning replay text */
    char* sToolCallId;         /* tool role: result correlation */
    xllm_tool_call* pToolCalls;
    size_t iToolCallCount;
    size_t iToolCallCap;
    xllm_part* pParts;
    size_t iPartCount;
    size_t iPartCap;
    char* sNative;             /* whole-message provider-native replay blob */
} xllm_message;

/* ------------------------------------------------------------------ */
/* Tools                                                               */
/* ------------------------------------------------------------------ */

typedef struct xllm_tool {
    char* sName;
    char* sDescription;
    char* sParametersJson;
    bool bStrict;
} xllm_tool;

typedef enum xllm_tool_choice {
    XLLM_TOOL_CHOICE_AUTO = 0,
    XLLM_TOOL_CHOICE_NONE,
    XLLM_TOOL_CHOICE_REQUIRED,
    XLLM_TOOL_CHOICE_NAMED
} xllm_tool_choice;

/* ------------------------------------------------------------------ */
/* Usage, finish, response                                             */
/* ------------------------------------------------------------------ */

/* A missing field is unknown, even when its storage is zero. Normalized
 * input includes cache reads and writes. Output includes reasoning. Total
 * may be computed locally when both inclusive counts are known. */
typedef enum xllm_usage_field {
    XLLM_USAGE_INPUT       = 1u << 0,
    XLLM_USAGE_OUTPUT      = 1u << 1,
    XLLM_USAGE_TOTAL       = 1u << 2,
    XLLM_USAGE_CACHE_READ  = 1u << 3,
    XLLM_USAGE_CACHE_WRITE = 1u << 4,
    XLLM_USAGE_REASONING   = 1u << 5
} xllm_usage_field;

typedef struct xllm_usage {
    uint64_t uInputTokens; /* inclusive input: cache reads/writes are subsets */
    uint64_t uOutputTokens;
    uint64_t uTotalTokens;
    uint64_t uCachedInputTokens;
    uint64_t uCacheWriteTokens;
    uint64_t uReasoningTokens;
    uint32_t uReported; /* bit set for each provider-reported counter */
} xllm_usage;

typedef enum xllm_finish {
    XLLM_FINISH_STOP = 0,
    XLLM_FINISH_LENGTH,
    XLLM_FINISH_TOOL_CALLS,
    XLLM_FINISH_CONTENT_FILTER,
    XLLM_FINISH_REFUSAL,
    XLLM_FINISH_OTHER,
    XLLM_FINISH_CONTEXT_LIMIT /* provider stopped while generating, distinct from output length */
} xllm_finish;

typedef enum xllm_block_kind {
    XLLM_BLOCK_TEXT = 0,
    XLLM_BLOCK_REASONING,
    XLLM_BLOCK_TOOL_CALL,
    XLLM_BLOCK_REDACTED_THINKING  /* opaque JSON in sNative, never a text delta */
} xllm_block_kind;

/* Responses arrive as ordered blocks so callers can render interleaved
 * text, reasoning, and tool calls in arrival order. */
typedef struct xllm_block {
    xllm_block_kind eKind;
    char* sText;          /* TEXT / REASONING */
    size_t iToolIndex;    /* TOOL_CALL: index into xllm_response.pToolCalls */
    char* sNative;        /* provider-native replay blob for this block */
} xllm_block;

typedef struct xllm_stats {
    xllm_usage tUsage;
    uint64_t uConnectMs;
    uint64_t uFirstByteMs;
    uint64_t uFirstTokenMs;
    uint64_t uTotalMs;
    double fOutputTokensPerSec;
    uint64_t uRequestBytes;
    uint64_t uResponseBytes;
    uint32_t uAttempts;
    bool bReusedConnection;
} xllm_stats;

typedef struct xllm_response {
    char* sId;
    char* sModel;
    char* sContent;            /* convenience: all TEXT blocks joined */
    char* sReasoningContent;   /* convenience: all REASONING blocks joined */
    char* sRefusal;            /* provider safety refusal, when reported */
    char* sFinishReason;       /* raw provider finish value */
    xllm_finish eFinish;       /* normalized finish */
    char* sRequestId;
    xllm_block* pBlocks;
    size_t iBlockCount;
    xllm_tool_call* pToolCalls;
    size_t iToolCallCount;
    size_t iToolCallCap;
    xllm_usage tUsage;
    uint32_t uHttpStatus;
    xllm_diagnostics tDiagnostics;
    xllm_stats tStats;
    char* sCheckpoint; /* owned, scoped opaque Responses checkpoint; never assistant text */
    char* sResponsesReplay; /* owned, dialect-specific continuation for xllmMessageFromResponse */
} xllm_response;

/* ------------------------------------------------------------------ */
/* Streaming events                                                    */
/* ------------------------------------------------------------------ */

typedef enum xllm_event_kind {
    XLLM_EVENT_RESPONSE_START = 0,
    XLLM_EVENT_TEXT_DELTA,
    XLLM_EVENT_REASONING_DELTA,
    XLLM_EVENT_TOOL_CALL_DELTA,
    XLLM_EVENT_BLOCK_META,   /* block opened or closed (arrival order) */
    XLLM_EVENT_USAGE,
    XLLM_EVENT_RESPONSE_DONE
} xllm_event_kind;

typedef struct xllm_event {
    xllm_event_kind eKind;
    union {
        struct {
            size_t iBlock;          /* block the delta belongs to */
            const char* sData;
            size_t iLen;
        } tText;
        struct {
            size_t iIndex;          /* tool-call index */
            size_t iBlock;
            const char* sIdDelta;
            const char* sNameDelta;
            const char* sArgumentsDelta;
        } tToolCall;
        struct {
            size_t iBlock;
            xllm_block_kind eKind;
            bool bEnd;
        } tBlockMeta;
        xllm_usage tUsage;
        struct {
            uint32_t uHttpStatus;
            const char* sRequestId;
        } tResponse;
    } as;
} xllm_event;

typedef bool (*xllm_event_fn)(void* pUserData, const xllm_event* pEvent);

/* Stream callbacks fire on the client engine's background workers, never on
 * the thread that started or waits on the call. Callbacks must be thread
 * safe with respect to any state they touch, must not block (they occupy an
 * engine worker), and returning false cancels the call. */
typedef struct xllm_stream_callbacks {
    void* pUserData;
    xllm_event_fn OnEvent;
} xllm_stream_callbacks;

/* ------------------------------------------------------------------ */
/* Model profiles                                                      */
/* ------------------------------------------------------------------ */

typedef uint64_t xllm_capability_flags;

#define XLLM_CAP_TEXT_IN              (1ull << 0)
#define XLLM_CAP_TOOL_RESULT_IN       (1ull << 1)
#define XLLM_CAP_TEXT_OUT             (1ull << 2)
#define XLLM_CAP_JSON_OUT             (1ull << 3)
#define XLLM_CAP_TOOL_CALL_OUT        (1ull << 4)
#define XLLM_CAP_REASONING_OUT        (1ull << 5)
#define XLLM_CAP_STREAM               (1ull << 6)
#define XLLM_CAP_REASONING_CONTROL    (1ull << 7)
#define XLLM_CAP_PARALLEL_TOOL_CALL   (1ull << 8)
/* Chat Completions wire conventions of reasoning-first models: the endpoint
 * takes max_completion_tokens instead of max_tokens, and top-level instructions
 * ride the developer role instead of system. Mirrors of the legacy protocol
 * keep the legacy spellings, so these bits are opt-in through a profile. */
#define XLLM_CAP_MAX_COMPLETION_TOKENS (1ull << 9)
#define XLLM_CAP_DEVELOPER_ROLE        (1ull << 10)
/* The dialect accepts binary media input parts. Despite the historical
 * name this bit gates image, audio, and file parts alike. */
#define XLLM_CAP_IMAGE_IN              (1ull << 11)
/* Opt in only when the Chat endpoint accepts reasoning_content on input. */
#define XLLM_CAP_REASONING_REPLAY      (1ull << 12)
/* Skip legacy assistant signatures whose source cannot be authenticated. */
#define XLLM_CAP_SCOPED_HISTORY        (1ull << 13)
/* GLM gateways advertising named effort levels in addition to the binary
 * thinking switch. Plain GLM endpoints do not implicitly opt in. */
#define XLLM_CAP_GLM_REASONING_EFFORT  (1ull << 14)
#define XLLM_CAP_NATIVE_COMPACTION   (1ull << 15)

typedef enum xllm_window_mode {
    XLLM_WINDOW_UNSPECIFIED = 0,
    XLLM_WINDOW_SHARED_CONTEXT,
    XLLM_WINDOW_SPLIT_INPUT_OUTPUT
} xllm_window_mode;

/* A model profile is a non-secret, inspectable capability contract. Connection
 * URLs and credentials remain client configuration. Built-in profiles are
 * immutable snapshots; hosts may provide an explicit custom profile instead. */
typedef struct xllm_model_profile {
    const char* sId;
    const char* sModel;
    xllm_provider eProvider;
    xllm_capability_flags uCapabilities;
    xllm_window_mode eWindowMode;
    uint64_t uContextWindowTokens;
    uint64_t uMaxInputTokens;
    uint32_t uMaxOutputTokens;
    uint32_t uRecommendedOutputReserveTokens;
    uint32_t uRecommendedSummaryTokens;
} xllm_model_profile;

XRT_API void xllmModelProfileInit(xllm_model_profile* pProfile);
XRT_API const xllm_model_profile* xllmModelProfileBuiltin(const char* sIdOrModel);
XRT_API bool xllmModelProfileValidate(const xllm_model_profile* pProfile, xllm_error* pError);
XRT_API bool xllmModelProfileSupports(const xllm_model_profile* pProfile, xllm_capability_flags uRequired);
XRT_API bool xllmModelProfileValidateRequest(const xllm_model_profile* pProfile,
    const xllm_request* pRequest, xllm_error* pError);

XRT_API void xllmErrorInit(xllm_error* pError);
/* A provider input limit or a locally rejected serialized request. Does not
 * classify an output cap, cancellation or partial response as input pressure. */
XRT_API bool xllmErrorIsContextLimit(const xllm_error* pError);
XRT_API const char* xllmErrorCodeName(xllm_error_code eCode);
XRT_API const char* xllmErrorDomainName(xllm_error_domain eDomain);
XRT_API const char* xllmErrorStageName(xllm_error_stage eStage);
XRT_API const char* xllmFinishReasonName(xllm_finish eFinish);
/* Classifies whether the failed attempt is safe for automatic replay. A
 * post-write network failure requires bIdempotencyKeyPresent. */
XRT_API bool xllmErrorRetryable(const xllm_error* pError);

/* ------------------------------------------------------------------ */
/* Message and request construction                                    */
/* ------------------------------------------------------------------ */

XRT_API void xllmMessageInit(xllm_message* pMessage, xllm_role eRole);
XRT_API void xllmMessageUnit(xllm_message* pMessage);
/* Setters preserve the prior logical value on allocation failure; Add*
 * functions preserve the element count and ownership of existing entries. */
XRT_API bool xllmMessageSetContent(xllm_message* pMessage, const char* sContent);
XRT_API bool xllmMessageSetReasoning(xllm_message* pMessage, const char* sReasoningContent);
XRT_API bool xllmMessageSetToolCallId(xllm_message* pMessage, const char* sToolCallId);
XRT_API bool xllmMessageAddToolCall(xllm_message* pMessage, const char* sId, const char* sName, const char* sArgumentsJson);
XRT_API bool xllmMessageAddPart(xllm_message* pMessage, const xllm_part* pPart);
/* Recognizes the SDK's structured continuation metadata. Tool outputs are
 * independent of this state and may still be reduced by history policies. */
XRT_API bool xllmCheckpointValid(const char* checkpoint);
XRT_API bool xllmMessageHasReplay(const xllm_message* pMessage);
XRT_API bool xllmMessageSetNative(xllm_message* pMessage, const char* sNativeJson);

/* Convenience: build a history assistant message from a completed response
 * (text, reasoning, tool calls). Signed thinking is stored as an ordered
 * REASONING part followed by its opaque thinking_signature NATIVE part, with
 * TEXT parts in original block order. Unsigned responses keep sContent. The
 * output is independently owned; on allocation failure it is empty. Supply an
 * uninitialized/empty output, as with xllmMessageInit. Tool calls retain order
 * in their separate array. Other provider-native block types are not mapped. */
XRT_API bool xllmMessageFromResponse(const xllm_response* pResponse, xllm_message* pMessage);

typedef enum xllm_json_mode {
    XLLM_JSON_NONE = 0,
    XLLM_JSON_OBJECT
} xllm_json_mode;

/* Borrowed extra transport header. An Idempotency-Key header explicitly
 * permits automatic network retry after request bytes have been written;
 * callers must use it only with providers that honor that contract. */
typedef struct xllm_header {
    const char* sName;
    const char* sValue;
} xllm_header;

typedef struct xllm_request {
    xllm_message* pMessages;
    size_t iMessageCount;
    size_t iMessageCap;
    xllm_tool* pTools;
    size_t iToolCount;
    size_t iToolCap;
    /* Borrowed-view bookkeeping (allocation discipline 改造 A/B): entries
     * flagged true are shallow struct copies whose strings point into the
     * lender's storage — xllmRequestUnit skips their deep teardown. NULL
     * means "everything owned" (the default AddMessage/AddTool path). */
    bool* pbMessageBorrowed;           /* parallel to pMessages; may be NULL */
    bool* pbToolBorrowed;              /* parallel to pTools; may be NULL */
    char* sModel;
    /* Empty inherits the client, "default" leaves the control to the
     * provider, "none" explicitly disables reasoning where supported. */
    char* sReasoningEffort;
    /* Resolve an unavailable parallel preference or neutral "none" without
     * rejecting the request. Explicit positive efforts still require support. */
    bool bAllowOptionalControls;
    /* Fail if a tool marked bStrict cannot be expressed without changing its
     * schema. Otherwise encode that tool in best-effort mode. */
    bool bRequireStrictTools;
    uint32_t uAttemptLimit; /* zero inherits the client, one disables internal retries */
    size_t iMaxRequestBodyBytes; /* serialized body cap, zero means unlimited */
    char* sNamedTool;
    uint32_t uReasoningBudgetTokens;   /* thinking budget for dialects that take one */
    uint32_t uMaxOutputTokens;
    /* Retain the physical budget for admission and required fields (Messages).
     * Skip optional output fields rather than inheriting the client default. */
    bool bOmitOutputLimit;
    bool bCompactionTrigger; /* Responses V2, negotiated per provider */
    double fTemperature;
    bool bHasTemperature;
    double fTopP;
    bool bHasTopP;
    char* sStop;                       /* stop sequence */
    bool bParallelToolCalls;
    xllm_tool_choice eToolChoice;
    xllm_json_mode eJsonMode;
    bool bStream;                      /* default true */
    const xllm_header* pExtraHeaders;  /* borrowed */
    size_t iExtraHeaderCount;
    char* sExtraBodyJson;              /* owned raw JSON object, shallow-merged */
    /* Borrowed cancellation token; it must outlive this request's model call. */
    xcancel* pCancel;
    /* Absolute xllmClockUs() deadline in microseconds; UINT64_MAX disables it. */
    uint64_t uDeadline;
    /* Relative milliseconds, resolved once when the call starts. */
    int64_t iTimeout;
    /* Borrowed per-call lifecycle hooks; replaces the client-level set. */
    const xllm_hooks* pHooks;
    /* Wire-prefix cache stamp (set by borrowed-view renders only): the
     * client's serialization cache reuses bytes for [0..iStableMessages)
     * while (pStablePrefixOwner, uStablePrefixStamp) match. Cleared on
     * request clones because hook mutations invalidate the prefix. */
    void* pStablePrefixOwner;
    uint64_t uStablePrefixStamp;
    size_t iStableMessages;
    /* Optional host-supplied non-secret identity digest for per-request
     * authentication. Empty scopes standard authentication headers or the
     * configured API key. Custom credentials need an explicit identity.
     * Never serialized. */
    char sReplayIdentity[65];
} xllm_request;

XRT_API void xllmRequestInit(xllm_request* pRequest);
XRT_API void xllmRequestUnit(xllm_request* pRequest);
/* Shallow-append a message whose strings the lender owns (ledger entries,
 * cached tool tables). The request must not outlive the lender; the lender
 * must not mutate the message while the request holds it. */
XRT_API bool xllmRequestAddMessageView(xllm_request* pRequest, const xllm_message* pMessage);
/* Attach a whole borrowed tool table. The replacement is prepared before old
 * owned tools are released, so false preserves the current table. Same
 * lifetime contract as AddMessageView. */
XRT_API bool xllmRequestSetToolsView(xllm_request* pRequest, const xllm_tool* pTools, size_t iCount);
XRT_API bool xllmRequestSetModel(xllm_request* pRequest, const char* sModel);
XRT_API bool xllmRequestSetReasoningEffort(xllm_request* pRequest, const char* sEffort);
XRT_API bool xllmRequestSetStop(xllm_request* pRequest, const char* sStop);
XRT_API bool xllmRequestSetExtraBody(xllm_request* pRequest, const char* sJsonObject);
XRT_API void xllmRequestSetCancel(xllm_request* pRequest, xcancel* pCancel);
XRT_API void xllmRequestSetTimeout(xllm_request* pRequest, int64_t iTimeout);
XRT_API void xllmRequestSetDeadline(xllm_request* pRequest, uint64_t uDeadline);
XRT_API bool xllmRequestSetToolChoice(xllm_request* pRequest, xllm_tool_choice eChoice, const char* sNamedTool);
XRT_API bool xllmRequestAddMessage(xllm_request* pRequest, const xllm_message* pMessage);
XRT_API bool xllmRequestAddTextMessage(xllm_request* pRequest, xllm_role eRole, const char* sContent);
XRT_API bool xllmRequestAddToolResult(xllm_request* pRequest, const char* sToolCallId, const char* sContent);
XRT_API bool xllmRequestAddTool(xllm_request* pRequest, const char* sName, const char* sDescription, const char* sParametersJson, bool bStrict);

XRT_API void xllmResponseDestroy(xllm_response* pResponse);

/* Deterministic lexical token estimates used by budget governance. */
XRT_API uint64_t xllmEstimateTextTokens(const char* sText);
XRT_API uint64_t xllmEstimateMessageTokens(const xllm_message* pMessage);
/* Local generated output only. Excludes input framing and opaque replay bytes.
 * Reported reasoning replaces a text estimate. Does not alter usage flags. */
XRT_API uint64_t xllmEstimateOutputTokens(const xllm_response* pResponse);
XRT_API uint64_t xllmEstimateToolTokens(const xllm_request* pRequest);

/* Input conditions are stable across ordinary tail appends. Their opaque
 * digest binds the provider, model, authority, options, system and ordered
 * tool definitions. It contains no credential or provider-native payload.
 * The separate content digest includes messages, native replay and media. */
typedef struct xllm_request_conditions {
    uint64_t uFingerprint;
    uint64_t uToolTokens;
} xllm_request_conditions;
XRT_API bool xllmClientRequestConditions(xllm_client* pClient, const xllm_request* pRequest,
    xllm_request_conditions* pConditions, xllm_error* pError);
XRT_API uint64_t xllmRequestFingerprint(const xllm_request* pRequest);

/* ------------------------------------------------------------------ */
/* Lifecycle hooks: mutable data seams around one model call          */
/* ------------------------------------------------------------------ */

/* Wire-level body handed to the byte seams. The buffer is NUL-terminated;
 * hooks may edit in place (OUT bounded by iBodyCapacity) or replace the
 * pointer wholesale (the library frees the old buffer; the replacement
 * must be xllmFree-compatible and NUL-terminated with iBodySize equal to
 * strlen). Embedded NUL bytes are rejected. */
typedef struct xllm_wire {
    uint32_t uAttempt;        /* retry ordinal, from 1 */
    uint32_t uHttpStatus;     /* response seam only */
    char* sBody;
    size_t iBodySize;
    size_t iBodyCapacity;     /* request seam only */
    uint32_t uReserved[4];
} xllm_wire;

/* Every seam is optional (NULL). Returning false aborts the call with
 * XLLM_ERROR_HOOK. All pointers are mutable in place; borrowed storage a
 * hook attaches (e.g. extra headers) must outlive the call. */
struct xllm_hooks {
    bool (*pOnRequest)(xllm_client* pClient, xllm_request* pRequest, void* pUserData);
    bool (*pOnRequestBody)(xllm_client* pClient, xllm_wire* pWire, void* pUserData);
    bool (*pOnRetry)(xllm_client* pClient, const xllm_diagnostics* pDiagnostics,
        uint32_t uNextAttempt, void* pUserData);
    bool (*pOnResponseBody)(xllm_client* pClient, xllm_wire* pWire, void* pUserData);
    bool (*pOnToolCall)(xllm_client* pClient, xllm_tool_call* pCall,
        uint32_t uIndex, void* pUserData);
    bool (*pOnResponse)(xllm_client* pClient, xllm_response* pResponse, void* pUserData);
    void* pUserData;
    uint32_t uReserved[4];
};

/* Compatibility setter for client-level default hooks. New code should set
 * xllm_request.pHooks for each operation so concurrent calls have explicit,
 * immutable behavior. The complete table is copied; NULL removes it.
 * The update affects future operations and is safe while other calls run.
 * Each call snapshots either request hooks or this default before invoking
 * callbacks, and never invokes a callback while holding the client lock. */
XLLM_DEPRECATED("set xllm_request.pHooks before starting the call")
XRT_API void xllmClientSetHooks(xllm_client* pClient, const xllm_hooks* pHooks);

/* ------------------------------------------------------------------ */
/* Compatibility history: use xllm-session for new agent code.         */
/* ------------------------------------------------------------------ */

typedef struct xllm_history xllm_history;

XLLM_DEPRECATED("use xllm-session")
XRT_API xllm_history* xllmHistoryCreate(void);
XLLM_DEPRECATED("use xllm-session")
XRT_API void xllmHistoryDestroy(xllm_history* pHistory);
XLLM_DEPRECATED("use xllm-session")
XRT_API size_t xllmHistoryCount(const xllm_history* pHistory);
/* Borrowed view of one stored message; valid until the next mutation. */
XLLM_DEPRECATED("use xllm-session")
XRT_API const xllm_message* xllmHistoryAt(const xllm_history* pHistory, size_t iIndex);

XLLM_DEPRECATED("use xllm-session")
XRT_API bool xllmHistoryAdd(xllm_history* pHistory, const xllm_message* pMessage);
XLLM_DEPRECATED("use xllm-session")
XRT_API bool xllmHistoryAddText(xllm_history* pHistory, xllm_role eRole, const char* sContent);
/* Text + reasoning + tool calls from a completed response. */
XLLM_DEPRECATED("use xllm-session")
XRT_API bool xllmHistoryAddFromResponse(xllm_history* pHistory, const xllm_response* pResponse);
XLLM_DEPRECATED("use xllm-session")
XRT_API bool xllmHistoryAddToolResult(xllm_history* pHistory, const char* sCallId,
    const char* sContent);
XLLM_DEPRECATED("use xllm-session")
XRT_API bool xllmHistoryRemove(xllm_history* pHistory, size_t iIndex, size_t iCount);
/* Appends every stored message into a request (deep copy again). Failure
 * removes every message appended by this call and preserves the old prefix. */
XLLM_DEPRECATED("use xllm-session")
XRT_API bool xllmHistoryAppendInto(const xllm_history* pHistory, xllm_request* pRequest);

/* ------------------------------------------------------------------ */
/* Client lifecycle                                                    */
/* ------------------------------------------------------------------ */

/* Optional synchronous transport for an embedded endpoint or offline peer.
 * The exchange receives the final body, never the ledger or HTTP credentials.
 * It owns no input and must honor cancellation/deadline. The returned body
 * transfers to xllm (xllmFree-compatible, NUL terminated, exact byte length).
 * HTTP failures are valid replies. Return false for transport failure only.
 * A configured exchange never falls through to the network. */
typedef struct xllm_exchange_request {
    const char* sBody;
    size_t iBodySize;
    xcancel* pCancel;
    uint64_t uDeadline;
    uint32_t uAttempt;
} xllm_exchange_request;

typedef struct xllm_exchange_response {
    char* sBody;
    size_t iBodySize;
    uint32_t uHttpStatus;
    char sRequestId[160];
} xllm_exchange_response;

typedef bool (*xllm_exchange_fn)(void* pData, const xllm_exchange_request* pRequest,
    xllm_exchange_response* pResponse, xllm_error* pError);

typedef struct xllm_client_config {
    const char* sBaseUrl;
    const char* sApiKey;
    const char* sModel;
    const char* sReasoningEffort;
    const char* sUserAgent;
    uint32_t uMaxOutputTokens;
    /* Initial response timeout. During a live SSE exchange only decoded text,
     * reasoning or tool progress renews it. The request deadline is absolute.
     * Buffered exchanges use a total timeout. Zero disables this client limit. */
    uint32_t uTimeoutMs;
    /* Maximum age of a pooled idle connection; zero disables age expiry.
     * Closed/failed streams are discarded regardless of this value. */
    uint32_t uIdleTimeoutMs;
    uint32_t uMaxAttempts;
    uint32_t uRetryBaseDelayMs;
    uint32_t uRetryMaxDelayMs;
    uint32_t uMaxIdleConnections;   /* 0 = default 4; capped at 8 */
    /* Borrowed shared XRT engine; multiple clients may share one. NULL = the
     * client creates and owns a private engine. Must outlive the client. */
    xnetengine* pNetEngine;
    bool bVerifyPeer;
    /* Private-CA trust: PEM text (may carry a chain) or a borrowed store.
     * Either one implies verification; pX509Store wins over sCaPem. */
    const char* sCaPem;
    xx509store* pX509Store;
    xllm_provider eProvider;
    /* Optional borrowed profile. When present, model/provider/limits are
     * validated and the client retains an owned snapshot. */
    const xllm_model_profile* pModelProfile;
    /* Optional HTTPS outbound proxy. All strings are borrowed for the create
     * call and copied into immutable client/XRT state. A proxy kind requires
     * a non-empty host and non-zero port; incomplete settings are rejected.
     * Bypass entries are separated by ',' or ';', compared as ASCII without
     * case, and may use one leading and/or trailing '*' wildcard. */
    xllm_proxy_kind eProxyKind;
    const char* sProxyHost;
    uint16_t uProxyPort;
    const char* sProxyUser;
    const char* sProxyPass;
    const char* sProxyBypass;
    /* Bounded parser/transport buffers. Zero selects the documented default;
     * values above the built-in hard ceiling are rejected at create time. */
    uint32_t uMaxHttpHeadBytes;       /* default/hard max: 64 KiB */
    uint32_t uMaxResponseBodyBytes;   /* default/hard max: 64 MiB */
    uint32_t uMaxSseLineBytes;        /* default/hard max: 1 MiB */
    uint32_t uMaxSseEventBytes;       /* default/hard max: 16 MiB */
    xllm_exchange_fn OnExchange;
    void* pExchangeData; /* borrowed for the client lifetime */
} xllm_client_config;

XRT_API void xllmClientConfigInit(xllm_client_config* pConfig);
XRT_API xllm_client* xllmClientCreate(const xllm_client_config* pConfig, xllm_error* pError);
/* Requires every call created by this client to be destroyed first and must
 * not race another client API. Drains idle connections before engine teardown. */
XRT_API void xllmClientDestroy(xllm_client* pClient);
XRT_API bool xllmClientGetModelProfile(const xllm_client* pClient, xllm_model_profile* pProfile);
/* Compatibility setter: prefer config.pModelProfile so construction is
 * failure-atomic and the client is immutable after publication. Installs a
 * capability profile before the client is first used (custom
 * endpoints such as self-hosted models; config.pModelProfile covers the
 * create-time path). The provider must match the client's fixed wire dialect.
 * A successful GetModelProfile, Start, Complete, or BuildRequestJson seals the
 * profile. Returned profile strings then remain valid until client destroy. */
XLLM_DEPRECATED("set xllm_client_config.pModelProfile before xllmClientCreate")
XRT_API bool xllmClientSetModelProfile(xllm_client* pClient, const xllm_model_profile* pProfile, xllm_error* pError);

XRT_API xllm_call* xllmClientStart(
    xllm_client* pClient,
    const xllm_request* pRequest,
    const xllm_stream_callbacks* pCallbacks,
    xllm_error* pError
);
/* The client must outlive the call and client destruction is not concurrent
 * with Start/Wait/Destroy. The request and its borrowed views only need to
 * remain valid until Start returns. Hook tables are copied during Start. */
/* The call's completion future; transport runs on the engine workers.
 * The returned future is borrowed: valid until xllmCallWait/Destroy. */
XRT_API xfuture* xllmCallFuture(xllm_call* pCall);
XRT_API xllm_result xllmCallWait(xllm_call* pCall, xllm_response** ppResponse, xllm_error* pError);
XRT_API bool xllmCallCancel(xllm_call* pCall);
XRT_API void xllmCallDestroy(xllm_call* pCall);

XRT_API xllm_result xllmClientComplete(
    xllm_client* pClient,
    const xllm_request* pRequest,
    const xllm_stream_callbacks* pCallbacks,
    xllm_response** ppResponse,
    xllm_error* pError
);

/* Builds the provider JSON body without credentials. Free with xllmFree(). */
/* Full classic serialization for inspection/testing; it never reads or
 * updates the client's wire-prefix cache (stamped view requests through
 * this API also bypass it) and works on any dialect. */
XRT_API char* xllmClientBuildRequestJson(xllm_client* pClient, const xllm_request* pRequest, xllm_error* pError);
XRT_API void xllmFree(void* pMemory);

#ifdef __cplusplus
}
#endif

#endif /* selected xllm */

#endif
