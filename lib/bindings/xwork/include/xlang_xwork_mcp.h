#ifndef XLANG_XWORK_MCP_H
#define XLANG_XWORK_MCP_H

#include "xlang_xwork.h"
#include <__xl_runtime/xl6_foreign_view.h>

extern const XL6_ForeignViewDescriptorV1 xl6WorkMcpAuthorizationPolicy;

typedef struct XL6WorkAuthorizationRequest {
    const char* server;
    const char* endpoint;
    bool refresh;
    xcancel* cancel;
    uint64_t deadline;
    char* header;
    size_t capacity;
    bool invalid;
} XL6WorkAuthorizationRequest;

typedef struct XL6WorkAuthorization XL6WorkAuthorization;
typedef bool (*XL6WorkAuthorize)(XL6WorkAuthorizationRequest*, void*);
int xl6WorkSetAuthorization(xwork_runtime* runtime, XL6WorkAuthorize callback, void* user,
                             const XL6SessionCallbackOwner* owner, XL6WorkAuthorization** output);
void xl6WorkDropAuthorization(XL6WorkAuthorization* provider);
bool xl6WorkWriteAuthorization(XL6WorkAuthorizationRequest* request, xstrview header);
static inline bool xl6WorkAuthorizationCancelled(const XL6WorkAuthorizationRequest* request)
{
    return request->cancel && xrtCancelRequested(request->cancel);
}

extern const XL6_ForeignViewDescriptorV1 xl6WorkMcpServerConfigPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6WorkMcpServerInfoPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6WorkMcpServersPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6WorkMcpJsonPolicy;

typedef struct XL6WorkMcpIdentity {
    const char* id;
    const char* summary;
    const char* program;
    const char* directory;
    const char* endpoint;
    const char* protocol;
} XL6WorkMcpIdentity;

/* The first string owns the block. Build the entire replacement before
 * releasing any existing field, including when the caller reuses a value. */
static inline bool xl6WorkMcpStrings(const char* const* values, size_t count, size_t prefix, void** output)
{
    size_t bytes = prefix;
    for (size_t i = 0; i < count; ++i) {
        if (!values[i]) continue;
        size_t n = strlen(values[i]) + 1;
        if (n > SIZE_MAX - bytes) return false;
        bytes += n;
    }
    *output = bytes ? xrtMalloc(bytes) : NULL;
    return !bytes || *output;
}

static inline const char* xl6WorkMcpCopy(char** cursor, const char* text)
{
    if (!text) return NULL;
    char* start = *cursor;
    size_t n = strlen(text) + 1;
    memcpy(start, text, n);
    *cursor += n;
    return start;
}

static inline bool xl6WorkMcpConfigure(xwork_mcp_server_config* config, const XL6WorkMcpIdentity* spec)
{
    const char* fields[] = {spec->id, spec->summary, spec->program, spec->directory, spec->endpoint, spec->protocol};
    void* block;
    if (!spec->id || !xl6WorkMcpStrings(fields, 6, 0, &block)) return false;
    char* cursor = (char*)block;
    xwork_mcp_server_config defaults;
    xworkMcpServerConfigInit(&defaults);
    const char* old = config->sServerId;
    config->sServerId = xl6WorkMcpCopy(&cursor, spec->id);
    config->sSummary = xl6WorkMcpCopy(&cursor, spec->summary);
    config->sProgram = xl6WorkMcpCopy(&cursor, spec->program);
    config->sWorkingDirectory = xl6WorkMcpCopy(&cursor, spec->directory);
    config->sEndpoint = xl6WorkMcpCopy(&cursor, spec->endpoint);
    config->sProtocolVersion = spec->protocol ? xl6WorkMcpCopy(&cursor, spec->protocol) : defaults.sProtocolVersion;
    xrtFree((void*)old);
    return true;
}

static inline bool xl6WorkMcpList(const char* const** dest, size_t* length, const char* const* values, size_t count)
{
    if (count > SIZE_MAX / sizeof(char*)) return false;
    size_t prefix = count * sizeof(char*);
    void* block;
    if (!xl6WorkMcpStrings(values, count, prefix, &block)) return false;
    const char** items = (const char**)block;
    char* cursor = count ? (char*)(items + count) : NULL;
    for (size_t i = 0; i < count; ++i) items[i] = xl6WorkMcpCopy(&cursor, values[i]);
    xrtFree((void*)*dest);
    *dest = items;
    *length = count;
    return true;
}

static inline bool xl6WorkMcpArguments(xwork_mcp_server_config* config, const char* const* values, size_t count)
{
    return count <= 256 && xl6WorkMcpList(&config->psArguments, &config->iArgumentCount, values, count);
}

static inline bool xl6WorkMcpAllowed(xwork_mcp_server_config* config, const char* const* values, size_t count)
{
    return xl6WorkMcpList(&config->psAllowedTools, &config->iAllowedToolCount, values, count);
}

static inline bool xl6WorkMcpDenied(xwork_mcp_server_config* config, const char* const* values, size_t count)
{
    return xl6WorkMcpList(&config->psDeniedTools, &config->iDeniedToolCount, values, count);
}

static inline bool xl6WorkMcpAddEnvironment(xwork_mcp_server_config* config, const char* name, const char* value)
{
    const char* fields[] = {name, value};
    size_t index = config->iEnvironmentCount;
    void* block;
    if (!name || index >= SIZE_MAX / sizeof(xwork_mcp_environment) || !xl6WorkMcpStrings(fields, 2, 0, &block)) return false;
    size_t bytes = (index + 1) * sizeof(xwork_mcp_environment);
    void* raw = index ? xrtRealloc((void*)config->pEnvironment, bytes) : xrtMalloc(bytes);
    if (!raw) {
        xrtFree(block);
        return false;
    }
    xwork_mcp_environment* pairs = (xwork_mcp_environment*)raw;
    char* cursor = (char*)block;
    pairs[index].sName = xl6WorkMcpCopy(&cursor, name);
    pairs[index].sValue = xl6WorkMcpCopy(&cursor, value);
    config->pEnvironment = pairs;
    config->iEnvironmentCount = index + 1;
    return true;
}

static inline bool xl6WorkMcpAddHeader(xwork_mcp_server_config* config, const char* name, const char* value)
{
    const char* fields[] = {name, value};
    size_t index = config->iHttpHeaderCount;
    void* block;
    if (!name || index >= SIZE_MAX / sizeof(xwork_mcp_http_header) || !xl6WorkMcpStrings(fields, 2, 0, &block)) return false;
    size_t bytes = (index + 1) * sizeof(xwork_mcp_http_header);
    void* raw = index ? xrtRealloc((void*)config->pHttpHeaders, bytes) : xrtMalloc(bytes);
    if (!raw) {
        xrtFree(block);
        return false;
    }
    xwork_mcp_http_header* pairs = (xwork_mcp_http_header*)raw;
    char* cursor = (char*)block;
    pairs[index].sName = xl6WorkMcpCopy(&cursor, name);
    pairs[index].sValue = xl6WorkMcpCopy(&cursor, value);
    config->pHttpHeaders = pairs;
    config->iHttpHeaderCount = index + 1;
    return true;
}

static inline void xl6WorkDropMcpServerConfig(xwork_mcp_server_config* config)
{
    xrtFree((void*)config->sServerId);
    xrtFree((void*)config->psArguments);
    xrtFree((void*)config->psAllowedTools);
    xrtFree((void*)config->psDeniedTools);
    for (size_t i = 0; i < config->iEnvironmentCount; ++i) xrtFree((void*)config->pEnvironment[i].sName);
    for (size_t i = 0; i < config->iHttpHeaderCount; ++i) xrtFree((void*)config->pHttpHeaders[i].sName);
    xrtFree((void*)config->pEnvironment);
    xrtFree((void*)config->pHttpHeaders);
}

static inline void xl6WorkMcpReset(xwork_mcp_server_config* config)
{
    xl6WorkDropMcpServerConfig(config);
    xworkMcpServerConfigInit(config);
}

typedef struct XL6WorkMcpServers {
    xwork_mcp_server_config* entries;
    size_t count;
    size_t capacity;
} XL6WorkMcpServers;

static inline void xl6WorkMcpServersInit(XL6WorkMcpServers* list) { *list = (XL6WorkMcpServers){0}; }

static inline void xl6WorkDropMcpServers(XL6WorkMcpServers* list)
{
    for (size_t i = 0; i < list->count; ++i)
        xl6WorkDropMcpServerConfig(&list->entries[i]);
    xrtFree(list->entries);
}

/* Transfer only on success. The caller gets an initialized, empty config. */
static inline bool xl6WorkMcpTake(XL6WorkMcpServers* list, xwork_mcp_server_config* config)
{
    if (!config->sServerId) return false;
    if (list->count == list->capacity) {
        if (list->count > SIZE_MAX / sizeof(*list->entries) / 2) return false;
        size_t next = list->count ? list->count * 2 : 4;
        size_t bytes = next * sizeof(*list->entries);
        void* raw = list->entries ? xrtRealloc(list->entries, bytes) : xrtMalloc(bytes);
        if (!raw) return false;
        list->entries = (xwork_mcp_server_config*)raw;
        list->capacity = next;
    }
    list->entries[list->count++] = *config;
    xworkMcpServerConfigInit(config);
    return true;
}

typedef struct XL6WorkMcpReplaceResult {
    bool ok;
    size_t replaced;
} XL6WorkMcpReplaceResult;

static inline XL6WorkMcpReplaceResult xl6WorkMcpReplace(xwork_runtime* runtime, const char* source,
                                                        const XL6WorkMcpServers* list, xwork_error* issue)
{
    XL6WorkMcpReplaceResult out = {0};
    out.ok = xworkRuntimeReplaceMcpServersBySource(runtime, source, list->entries, list->count, &out.replaced, issue);
    return out;
}

typedef struct XL6WorkMcpServerInfo {
    xwork_mcp_server_info value;
    xwork_runtime* owner;
} XL6WorkMcpServerInfo;

static inline void xl6WorkMcpServerInfoInit(XL6WorkMcpServerInfo* info)
{
    xworkMcpServerInfoInit(&info->value);
    info->owner = NULL;
}

static inline void xl6WorkDropMcpServerInfo(XL6WorkMcpServerInfo* info)
{
    xworkRuntimeRelease(info->owner);
}

/* Removed clients remain in the runtime until it is destroyed. */
static inline bool xl6WorkMcpServerGetInfo(xwork_runtime* runtime, const char* id, XL6WorkMcpServerInfo* row)
{
    xwork_mcp_server_info next;
    xworkMcpServerInfoInit(&next);
    if (!xworkRuntimeMcpServerGetInfo(runtime, id, &next)) return false;
    if (row->owner != runtime) {
        xwork_runtime* nextOwner = xworkRuntimeRef(runtime);
        if (!nextOwner) return false;
        xl6WorkDropMcpServerInfo(row);
        row->owner = nextOwner;
    }
    row->value = next;
    return true;
}

#define XL6_WORK_MCP_GET(Name, Type, Field) \
    static inline Type xl6WorkMcp##Name(const XL6WorkMcpServerInfo* row) { return row->value.Field; }
XL6_WORK_MCP_GET(ServerId, const char*, sServerId)
XL6_WORK_MCP_GET(Summary, const char*, sSummary)
XL6_WORK_MCP_GET(Protocol, const char*, sProtocolVersion)
XL6_WORK_MCP_GET(Source, const char*, sToolSource)
XL6_WORK_MCP_GET(State, xwork_mcp_server_state, eState)
XL6_WORK_MCP_GET(Generation, uint64_t, uSchemaGeneration)
XL6_WORK_MCP_GET(Expires, uint64_t, uSchemaExpiresUs)
XL6_WORK_MCP_GET(ToolCount, size_t, iDiscoveredToolCount)
XL6_WORK_MCP_GET(Requests, uint64_t, uRequestsCompleted)
XL6_WORK_MCP_GET(Enabled, bool, bEnabled)
XL6_WORK_MCP_GET(Connected, bool, bConnected)
XL6_WORK_MCP_GET(Discovered, bool, bToolsDiscovered)
XL6_WORK_MCP_GET(ListChanges, bool, bServerSupportsToolListChanges)
XL6_WORK_MCP_GET(Transport, xwork_mcp_transport, eTransport)
XL6_WORK_MCP_GET(Endpoint, const char*, sEndpoint)
#undef XL6_WORK_MCP_GET

typedef struct XL6WorkMcpJson {
    char* text;
} XL6WorkMcpJson;

static inline void xl6WorkMcpJsonInit(XL6WorkMcpJson* result) { result->text = NULL; }
static inline void xl6WorkDropMcpJson(XL6WorkMcpJson* result) { xrtFree(result->text); }

static inline bool xl6WorkMcpDescribe(xwork_runtime* runtime, const char* server,
                                       XL6WorkMcpJson* result, xwork_error* issue)
{
    xl6WorkDropMcpJson(result);
    result->text = xworkRuntimeMcpDescribe(runtime, server, issue);
    return result->text != NULL;
}

static inline bool xl6WorkMcpRead(xwork_runtime* runtime, const char* server, const char* method,
                                   const char* params, XL6WorkMcpJson* result, xwork_error* issue, uint64_t deadline)
{
    xl6WorkDropMcpJson(result);
    result->text = NULL;
    return xworkRuntimeMcpRead(runtime, server, method, params, NULL, deadline, &result->text, issue);
}

static inline bool xl6WorkMcpRefresh(xwork_runtime* runtime, const char* server,
                                      xwork_error* issue, uint64_t deadline)
{
    return xworkRuntimeRefreshMcpServer(runtime, server, NULL, deadline, issue);
}

#endif
