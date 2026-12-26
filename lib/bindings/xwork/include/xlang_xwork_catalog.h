#ifndef XLANG_XWORK_CATALOG_H
#define XLANG_XWORK_CATALOG_H

#include "xlang_xwork_tools.h"
#include "xlang_xwork_batch.h"
#include "xlang_xwork_subagents.h"
#include "xlang_xwork_recovery.h"
#include "xlang_xwork_run.h"
#include "xlang_xwork_async.h"
#include "xlang_xwork_mcp_client.h"

extern const XL6_ForeignViewDescriptorV1 xl6WorkToolInfoPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6WorkToolConcurrencyPolicy;

typedef struct XL6WorkToolInfo {
    xwork_tool_info value;
    xwork_tool_catalog* owner;
} XL6WorkToolInfo;

static inline void xl6WorkToolInfoInit(XL6WorkToolInfo* row) { *row = (XL6WorkToolInfo){0}; }
static inline void xl6WorkDropToolInfo(XL6WorkToolInfo* row)
{
    if (row->owner) xworkToolCatalogRelease(row->owner);
}

#define XL6_WORK_TOOL_GET(Name, Type, Field) \
    static inline Type xl6WorkTool##Name(const XL6WorkToolInfo* row) { return row->value.Field; }
XL6_WORK_TOOL_GET(Name, const char*, sName)
XL6_WORK_TOOL_GET(Description, const char*, sDescription)
XL6_WORK_TOOL_GET(ParametersJson, const char*, sParametersJson)
XL6_WORK_TOOL_GET(Source, const char*, sSource)
XL6_WORK_TOOL_GET(Strict, bool, bStrict)
XL6_WORK_TOOL_GET(Effects, xwork_tool_effects, uEffects)
XL6_WORK_TOOL_GET(CatalogGeneration, uint64_t, uCatalogGeneration)
XL6_WORK_TOOL_GET(DescribesPermissions, bool, bDescribesPermissions)
XL6_WORK_TOOL_GET(UsesResultWriter, bool, bUsesResultWriter)
XL6_WORK_TOOL_GET(MaxResultBytes, size_t, iMaxResultBytes)
XL6_WORK_TOOL_GET(ParallelSafe, bool, bParallelSafe)
XL6_WORK_TOOL_GET(SerialGroup, const char*, sSerialGroup)
#undef XL6_WORK_TOOL_GET

static inline bool xl6WorkCatalogToolAt(xwork_tool_catalog* catalog, size_t index, XL6WorkToolInfo* row)
{
    if (row->owner == catalog) return xworkToolCatalogToolAt(catalog, index, &row->value);
    xwork_tool_catalog* held = xworkToolCatalogRef(catalog);
    if (!held) return false;
    if (!xworkToolCatalogToolAt(catalog, index, &row->value)) {
        xworkToolCatalogRelease(held);
        return false;
    }
    xl6WorkDropToolInfo(row);
    row->owner = held;
    return true;
}

/* ToolAt borrows strings from the current immutable registry. Acquire
 * that exact catalog before publishing the row. Agent mutations are
 * confined to the creator thread. No user callbacks occur in ToolAt. */
static inline bool xl6WorkAgentToolAt(XL6WorkAgent* agent, size_t index, XL6WorkToolInfo* row)
{
    xwork_tool_catalog* held = xworkAgentToolCatalogSnapshot(agent->native);
    if (!held) return false;
    if (!xworkAgentToolAt(agent->native, index, &row->value)) {
        xworkToolCatalogRelease(held);
        return false;
    }
    xl6WorkDropToolInfo(row);
    row->owner = held;
    return true;
}

static inline int xl6WorkAgentCatalog(XL6WorkAgent* agent, xwork_tool_catalog** output)
{
    *output = xworkAgentToolCatalogSnapshot(agent->native);
    return 0;
}

static inline uint64_t xl6WorkAgentGeneration(const XL6WorkAgent* agent)
{
    return xworkAgentToolRegistryGeneration(agent->native);
}

static inline void xl6WorkDropToolConcurrency(xwork_tool_concurrency_config* config) { (void)config; }

#define xl6WorkAgentConcurrencyDefault xl6WorkAgentConcurrency
#define xl6WorkRuntimeConcurrencyDefault xl6WorkRuntimeConcurrency

static inline bool xl6WorkAgentConcurrency(XL6WorkAgent* agent, xwork_tool_concurrency_config* config,
                                           xwork_error* issue, const char* tool, const char* group)
{
    config->sToolName = tool;
    config->sSerialGroup = group;
    bool ok = xworkAgentConfigureToolConcurrency(agent->native, config, issue);
    config->sToolName = config->sSerialGroup = NULL;
    return ok;
}

static inline bool xl6WorkRuntimeConcurrency(xwork_runtime* runtime, xwork_tool_concurrency_config* config,
                                             xwork_error* issue, const char* tool, const char* group)
{
    config->sToolName = tool;
    config->sSerialGroup = group;
    bool ok = xworkRuntimeConfigureToolConcurrency(runtime, config, issue);
    config->sToolName = config->sSerialGroup = NULL;
    return ok;
}

static inline XL6WorkRemoval xl6WorkUnregisterSource(XL6WorkAgent* agent, const char* source,
                                                     xwork_error* issue)
{
    XL6WorkRemoval result = {0};
    result.ok = xworkAgentUnregisterToolsBySource(agent->native, source, &result.removed, issue);
    return result;
}

typedef struct XL6WorkWatchdog {
    bool ok;
    bool shouldWake;
    uint64_t nextWakeMs;
    size_t runningTasks;
    size_t stalledTasks;
    size_t uncollectedNotices;
} XL6WorkWatchdog;

static inline XL6WorkWatchdog xl6WorkWatchdog(XL6WorkAgent* agent)
{
    xwork_watchdog_digest digest = {0};
    bool ok = xworkTaskWatchdog(agent->native, &digest);
    return (XL6WorkWatchdog){ok, digest.bShouldWake, digest.uNextWakeMs, digest.iRunningTasks,
                             digest.iStalledTasks, digest.iUncollectedNotices};
}

static inline bool xl6WorkAgentSetFileScope(XL6WorkAgent* agent, xwork_file_scope* pScope, xwork_error* pError)
{
    return xworkAgentSetFileScope(agent->native, pScope, pError);
}

static inline bool xl6WorkAgentAllowExternalPaths(XL6WorkAgent* agent, bool bAllow, xwork_error* pError)
{
    return xworkAgentAllowExternalPaths(agent->native, bAllow, pError);
}

static inline bool xl6WorkAgentMountDirectory(XL6WorkAgent* agent, const char* sAlias, const char* sDirectory, xwork_error* pError)
{
    return xworkAgentMountDirectory(agent->native, sAlias, sDirectory, pError);
}

static inline bool xl6WorkAgentAdoptRuntimeToolCatalog(XL6WorkAgent* agent, xwork_error* pError)
{
    return xworkAgentAdoptRuntimeToolCatalog(agent->native, pError);
}

static inline bool xl6WorkAgentUnregisterTool(XL6WorkAgent* agent, const char* sName, xwork_error* pError)
{
    return xworkAgentUnregisterTool(agent->native, sName, pError);
}

static inline bool xl6WorkAgentRegisterBuiltinTools(XL6WorkAgent* agent, xwork_error* pError)
{
    return xworkAgentRegisterBuiltinTools(agent->native, pError);
}

static inline bool xl6WorkAgentRegisterBuiltinReadOnlyTools(XL6WorkAgent* agent, xwork_error* pError)
{
    return xworkAgentRegisterBuiltinReadOnlyTools(agent->native, pError);
}

static inline bool xl6WorkAgentSetMcpServers(XL6WorkAgent* agent, const char* const* ids, size_t count, xwork_error* issue)
{
    return xworkAgentSetMcpServers(agent->native, ids, count, issue);
}

static inline bool xl6WorkAgentRegisterMcpDiscoveryTools(XL6WorkAgent* agent, xwork_error* issue)
{
    return xworkAgentRegisterMcpDiscoveryTools(agent->native, issue);
}

extern const XL6_ForeignViewDescriptorV1 xl6WorkMcpSelectionPolicy;

static inline void xl6WorkInitMcpSelection(xwork_mcp_selection* row)
{
    memset(row, 0, sizeof(*row));
}

static inline void xl6WorkDropMcpSelection(xwork_mcp_selection* row) { (void)row; }

static inline const char* xl6WorkSelectionServer(const xwork_mcp_selection* row) { return row->Server; }
static inline const char* xl6WorkSelectionRemote(const xwork_mcp_selection* row) { return row->Remote; }
static inline const char* xl6WorkSelectionWire(const xwork_mcp_selection* row) { return row->Wire; }
static inline const char* xl6WorkSelectionDefinition(const xwork_mcp_selection* row) { return row->Definition; }

/* A failed import clears the previous selection, just like a failed lookup. */
static inline bool xl6WorkSetMcpSelection(xwork_mcp_selection* row, const char* server, const char* remote,
                                          const char* wire, const char* definition)
{
    xl6WorkInitMcpSelection(row);
    if (!server || !remote || !wire || !definition) return false;
    size_t ns = strlen(server), nr = strlen(remote), nw = strlen(wire);
    if (!ns || ns >= sizeof(row->Server) || !nr || nr >= sizeof(row->Remote) ||
        !nw || nw >= sizeof(row->Wire) || strlen(definition) != sizeof(row->Definition) - 1 ||
        strspn(definition, "0123456789abcdef") != sizeof(row->Definition) - 1) return false;
    memcpy(row->Server, server, ns);
    memcpy(row->Remote, remote, nr);
    memcpy(row->Wire, wire, nw);
    memcpy(row->Definition, definition, sizeof(row->Definition));
    return true;
}

static inline bool xl6WorkAgentMcpSelection(XL6WorkAgent* agent, const char* wire, xwork_mcp_selection* row)
{
    return xworkAgentMcpSelection(agent->native, wire, row);
}

static inline bool xl6WorkAgentFindMcpSelection(XL6WorkAgent* agent, const char* server,
                                                const char* remote, xwork_mcp_selection* row)
{
    return xworkAgentFindMcpSelection(agent->native, server, remote, row);
}

#define xl6WorkRestoreMcpDefault xl6WorkRestoreMcp
bool xl6WorkRestoreMcp(XL6WorkAgent* agent, const xwork_mcp_selection* row, xwork_tool_effects allowed,
                       size_t limit, uint64_t deadline, xvalue* token, xwork_error* issue);

static inline bool xl6WorkAgentLoadMcpTool(XL6WorkAgent* agent, const char* server, const char* name, xwork_error* issue)
{
    return xworkAgentLoadMcpTool(agent->native, server, name, issue);
}

#endif
