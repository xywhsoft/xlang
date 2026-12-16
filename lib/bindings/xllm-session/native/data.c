#include "xlang_xllm_session_data.h"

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
