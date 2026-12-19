#ifndef XLANG_XWORK_MCP_CLIENT_H
#define XLANG_XWORK_MCP_CLIENT_H

#include "xlang_xwork_agent.h"

extern const XL6_ForeignViewDescriptorV1 xl6WorkMcpClientPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6WorkMcpStdioConfigPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6WorkMcpInfoPolicy;

typedef struct XL6WorkMcpProgram {
    const char* server;
    const char* program;
    const char* directory;
    const char* protocol;
} XL6WorkMcpProgram;

typedef struct XL6WorkMcpClient {
    xwork_mcp_client* native;
    size_t refs;
} XL6WorkMcpClient;

typedef struct XL6WorkMcpLink {
    XL6WorkMcpClient* client;
    struct XL6WorkMcpLink* next;
} XL6WorkMcpLink;

static inline bool xl6WorkMcpStdioArguments(xwork_mcp_stdio_config* config, const char* const* values,
                                            size_t count)
{
    return count <= UINT32_MAX && xl6WorkMcpList(&config->psArguments, &config->iArgumentCount, values, count);
}

static inline void xl6WorkDropMcpStdioConfig(xwork_mcp_stdio_config* config)
{
    xrtFree((void*)config->psArguments);
}

static inline void xl6WorkDropMcpClient(XL6WorkMcpClient* client)
{
    if (client && !--client->refs) {
        xworkMcpClientDestroy(client->native);
        xrtFree(client);
    }
}

static inline int xl6WorkOpenMcpClient(const xwork_mcp_stdio_config* config, xwork_error* issue,
                                       const XL6WorkMcpProgram* program, XL6WorkMcpClient** output)
{
    *output = NULL;
    xwork_mcp_stdio_config local = *config;
    local.sServerName = program->server;
    local.sProgram = program->program;
    local.sWorkingDirectory = program->directory;
    if (program->protocol) local.sProtocolVersion = program->protocol;
    xwork_mcp_client* native = xworkMcpClientCreate(&local, issue);
    if (!native) return 0;
    XL6WorkMcpClient* client = (XL6WorkMcpClient*)xrtMalloc(sizeof(*client));
    if (!client) {
        xworkMcpClientDestroy(native);
        return -1;
    }
    client->native = native;
    client->refs = 1;
    *output = client;
    return 0;
}

static inline bool xl6WorkMcpConnect(XL6WorkMcpClient* client, xwork_error* issue)
{
    return xworkMcpClientConnect(client->native, issue);
}

/* Refresh publishes borrowed proxy pointers into the agent's catalog.
 * Allocate the lifetime link before publication. Even retired generations
 * can still be in use, so release links only after destroying the agent. */
static inline bool xl6WorkMcpRefreshTools(XL6WorkMcpClient* client, XL6WorkAgent* agent, xwork_error* issue)
{
    for (XL6WorkMcpLink* link = agent->mcpClients; link; link = link->next) {
        if (link->client == client)
            return xworkMcpClientRefreshTools(client->native, agent->native, issue);
    }
    if (client->refs == SIZE_MAX) return false;
    XL6WorkMcpLink* link = (XL6WorkMcpLink*)xrtMalloc(sizeof(*link));
    if (!link) return false;
    if (!xworkMcpClientRefreshTools(client->native, agent->native, issue)) {
        xrtFree(link);
        return false;
    }
    ++client->refs;
    link->client = client;
    link->next = agent->mcpClients;
    agent->mcpClients = link;
    return true;
}

static inline xwork_result xl6WorkMcpCall(XL6WorkMcpClient* client, const char* tool, const char* args,
                                           uint64_t deadline, xwork_tool_output* result, xwork_error* issue)
{
    xworkToolOutputUnit(result);
    xworkToolOutputInit(result);
    return xworkMcpClientCallTool(client->native, tool, args, NULL, deadline, result, issue);
}

static inline void xl6WorkMcpInfoInit(xwork_mcp_info* info) { *info = (xwork_mcp_info){0}; }

static inline void xl6WorkDropMcpInfo(xwork_mcp_info* info)
{
    xrtFree((void*)info->sServerName);
}

static inline bool xl6WorkMcpGetInfo(const XL6WorkMcpClient* client, xwork_mcp_info* info)
{
    xwork_mcp_info next;
    if (!xworkMcpClientGetInfo(client->native, &next)) return false;
    const char* fields[] = {next.sServerName, next.sProtocolVersion, next.sToolSource};
    void* block;
    if (!next.sServerName || !xl6WorkMcpStrings(fields, 3, 0, &block)) return false;
    char* cursor = (char*)block;
    next.sServerName = xl6WorkMcpCopy(&cursor, next.sServerName);
    next.sProtocolVersion = xl6WorkMcpCopy(&cursor, next.sProtocolVersion);
    next.sToolSource = xl6WorkMcpCopy(&cursor, next.sToolSource);
    xl6WorkDropMcpInfo(info);
    *info = next;
    return true;
}

#endif
