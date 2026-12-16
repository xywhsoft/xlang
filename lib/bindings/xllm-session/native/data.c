#include "xlang_xllm_session_data.h"
#include <__xl_runtime/xl6_native_handle.h>

static bool destroySession(void* raw)
{
    xllmSessionDestroy(raw);
    return true;
}

static bool destroyRecord(void* raw)
{
    xrtFree(raw);
    return true;
}

void xl6SessionClearStyle(xllm_session_config* config)
{
    if (config->sSummaryStyle) xrtFree((void*)config->sSummaryStyle);
    config->sSummaryStyle = NULL;
}

void xl6SessionClearPath(xllm_session_config* config)
{
    if (config->sSnapshotPath) xrtFree((void*)config->sSnapshotPath);
    config->sSnapshotPath = NULL;
}

static bool destroyConfig(void* raw)
{
    xl6SessionClearStyle(raw);
    xl6SessionClearPath(raw);
    xrtFree(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6SessionPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xllm-session.session", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroySession, .DestroyUnadopted = destroySession
};

const XL6_ForeignViewDescriptorV1 xl6SessionConfigPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xllm-session.config", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyConfig, .DestroyUnadopted = destroyConfig
};

const XL6_ForeignViewDescriptorV1 xl6SessionBudgetPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xllm-session.budget", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyRecord, .DestroyUnadopted = destroyRecord
};

const XL6_ForeignViewDescriptorV1 xl6SessionStatsPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xllm-session.stats", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyRecord, .DestroyUnadopted = destroyRecord
};

/* Only config records owned by this package store such pointers. */
static char* copyText(const char* text, size_t length)
{
    if (length == SIZE_MAX) {
        xrtSetErrorKind(XERR_RANGE);
        return NULL;
    }
    char* copy = xrtMalloc(length + 1);
    if (!copy) {
        xrtSetErrorKind(XERR_MEMORY);
        return NULL;
    }
    if (length) memcpy(copy, text, length);
    copy[length] = 0;
    return copy;
}

static bool replaceText(const char** slot, xstrview text)
{
    if (text.Size && (!text.Data || memchr(text.Data, 0, text.Size))) {
        xrtSetErrorKind(XERR_ARGUMENT);
        return false;
    }
    char* copy = copyText(text.Data, text.Size);
    if (!copy) return false;
    if (*slot) xrtFree((void*)*slot);
    *slot = copy;
    return true;
}

bool xl6SessionStyleCopy(xllm_session_config* config, xstrview text)
{
    return replaceText(&config->sSummaryStyle, text);
}

bool xl6SessionPathCopy(xllm_session_config* config, xstrview text)
{
    return replaceText(&config->sSnapshotPath, text);
}

/* Upstream validates first, then calls ConfigInit, clearing both text fields. */
bool xl6SessionConfigFromProfile(xllm_session_config* config, const xllm_model_profile* profile, xllm_error* error)
{
    const char* style = config->sSummaryStyle;
    const char* path = config->sSnapshotPath;
    if (!xllmSessionConfigInitFromProfile(config, profile, error)) return false;
    if (style) xrtFree((void*)style);
    if (path) xrtFree((void*)path);
    return true;
}

/* GetConfig borrows the two strings. Commit independently owned copies together. */
static inline int copyConfigStrings(xllm_session_config* config, xllm_session_config* output)
{
    if (config->sSummaryStyle) {
        config->sSummaryStyle = copyText(config->sSummaryStyle, strlen(config->sSummaryStyle));
        if (!config->sSummaryStyle) return 0;
    }
    if (config->sSnapshotPath) {
        config->sSnapshotPath = copyText(config->sSnapshotPath, strlen(config->sSnapshotPath));
        if (!config->sSnapshotPath) {
            xl6SessionClearStyle(config);
            return 0;
        }
    }
    xl6SessionClearStyle(output);
    xl6SessionClearPath(output);
    *output = *config;
    return 1;
}

int xl6SessionCopyConfig(const xllm_session* session, xllm_session_config* output, bool* found)
{
    xllm_session_config config;
    *found = xllmSessionGetConfig(session, &config);
    if (!*found) return 1;
    return copyConfigStrings(&config, output);
}

int xl6SnapshotCopyConfig(const xllm_session_snapshot* snapshot, xllm_session_config* output, bool* found)
{
    xllm_session_config config;
    *found = xllmSessionSnapshotGetConfig(snapshot, &config);
    if (!*found) return 1;
    return copyConfigStrings(&config, output);
}

static bool releaseSnapshot(void* raw)
{
    xllmSessionSnapshotRelease(raw);
    return true;
}

/* Each owner holds one upstream reference. Published snapshots have no
 * references to the writer, callbacks, runtime handles or mutable targets. */
const XL6_ForeignViewDescriptorV1 xl6SnapshotPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xllm-session.snapshot", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = releaseSnapshot, .DestroyUnadopted = releaseSnapshot,
    .flags = XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF
};

const XL6_ForeignViewDescriptorV1 xl6SessionRestoreOptionsPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xllm-session.restore-options", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyRecord, .DestroyUnadopted = destroyRecord
};

/* Bind both borrowed fields only for this synchronous restore. Keep the
 * original defaults and avoid a local copy if neither field was supplied. */
int xl6SessionRestore(const void* snapshot, size_t snapshotSize, const void* journal, size_t journalSize,
                      xllm_error* issue, xvalue* token, const xllm_session_restore_options* options,
                      const xllm_session_config* initial, xllm_session** output)
{
    if (!initial && !token) {
        *output = xllmSessionRestore(snapshot, snapshotSize, journal, journalSize, options, issue);
        xl6SessionStorageResult(*output != NULL, issue);
        return 0;
    }
    xllm_session_restore_options local;
    if (options) local = *options;
    else xllmSessionRestoreOptionsInit(&local);
    local.pConfigIfNew = initial;
    XL6_NativeHandleAccessV1 access = {0};
    *output = NULL;
    if (token) {
        xvalue* handle = xrtValueObjectGet(token, XRT_STR_LITERAL("handle"));
        if (!xl6NativeHandleAccessBeginV1(handle, xl6CancellationTokenHandlePolicyV1Get(),
                XL6_NATIVE_HANDLE_ACCESS_CALL_V1, &access)) return -1;
        local.pCancel = access.raw;
    }
    xllm_session* result = xllmSessionRestore(snapshot, snapshotSize, journal, journalSize, &local, issue);
    xl6SessionStorageResult(result != NULL, issue);
    if (token && !xl6NativeHandleAccessEndV1(&access)) {
        if (result) xllmSessionDestroy(result);
        return -1;
    }
    *output = result;
    return 0;
}

/* The full diagnostic is several KiB. Materialize it on the failure path
 * only, and preserve any unrelated runtime error. */
void xl6SessionMatchJournalError(const xllm_session* session, const xerror* error)
{
    xllm_error issue;
    if (xllmSessionGetLastPersistenceError(session, &issue) &&
        issue.tCause.eDomain == XLLM_ERROR_DOMAIN_RESOURCE &&
        issue.tCause.iRuntimeKind == (int32_t)xrtErrorKind(error) &&
        issue.tCause.iRuntimeCode == xrtErrorCode(error) &&
        issue.tCause.iSystemCode == xrtErrorSystemCode(error)) xrtClearError();
}

static bool destroyCompaction(void* raw)
{
    xl6SessionDestroyCompaction(raw);
    return true;
}

static bool destroyNormalizedSummary(void* raw)
{
    xl6SessionFreeSummary(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6CompactionPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xllm-session.compaction", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyCompaction, .DestroyUnadopted = destroyCompaction
};

const XL6_ForeignViewDescriptorV1 xl6NormalizedSummaryPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xllm-session.normalized-summary", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyNormalizedSummary, .DestroyUnadopted = destroyNormalizedSummary
};

const XL6_ForeignViewDescriptorV1 xl6CompactionQualityPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xllm-session.compaction-quality", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyRecord, .DestroyUnadopted = destroyRecord
};
