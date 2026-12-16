#ifndef XLANG_XWORK_AGENT_H
#define XLANG_XWORK_AGENT_H

#include "xlang_xwork_data.h"
#include "xlang_xllm_data.h"

extern const XL6_ForeignViewDescriptorV1 xl6WorkAgentDefinitionConfigPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6WorkAgentDefinitionPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6WorkAgentOptionsPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6WorkAgentPolicy;

static inline void xl6WorkDropDefinitionConfig(xwork_agent_definition_config* config) { (void)config; }
static inline void xl6WorkDropAgentOptions(xwork_agent_options* options) { (void)options; }

typedef struct XL6WorkDefinitionText {
    const char* id;
    const char* prompt;
    const char* model;
    const char* effort;
} XL6WorkDefinitionText;

/* The initializer supplies static defaults for id and prompt. Preserve
 * those defaults across success, validation errors and allocation failure. */
static inline int xl6WorkDefinition(xwork_agent_definition_config* config, xwork_error* issue,
                                     const XL6WorkDefinitionText* text, xwork_agent_definition** output)
{
    const char* id = config->sId;
    const char* prompt = config->sSystemPrompt;
    if (text->id) config->sId = text->id;
    if (text->prompt) config->sSystemPrompt = text->prompt;
    config->sModel = text->model;
    config->sReasoningEffort = text->effort;
    *output = xworkAgentDefinitionCreate(config, issue);
    config->sId = id;
    config->sSystemPrompt = prompt;
    config->sModel = config->sReasoningEffort = NULL;
    return 0;
}

static inline int xl6WorkRetainDefinition(xwork_agent_definition* def, xwork_agent_definition** output)
{
    *output = xworkAgentDefinitionRef(def);
    return 0;
}

/* Runtime, definition and artifact store are retained inside XWORK.
 * The session and optional client are borrowed for the agent lifetime.
 * Keep them paired with the only owning view of this agent. */
typedef struct XL6WorkAgent {
    xwork_agent* native;
    XL6_ForeignView* session;
    XL6XllmClient* client;
    size_t active;
} XL6WorkAgent;

typedef struct XL6WorkAgentScope {
    XL6_ForeignViewCallV1 writer;
    XL6WorkAgent* agent;
} XL6WorkAgentScope;

typedef struct XL6WorkAgentPaths {
    const char* workspace;
    const char* sessionPath;
    const char* artifacts;
} XL6WorkAgentPaths;

int xl6WorkAgentCreateBound(xwork_runtime*, xwork_agent_definition*, const xwork_agent_options*,
                            XL6_ForeignView*, xwork_error*, const XL6WorkAgentPaths*, XL6XllmClient*,
                            xwork_artifact_store*, xvalue*, XL6WorkAgent**);
#define xl6WorkAgentOpen xl6WorkAgentCreateBound
static inline int xl6WorkAgentOpenWithToken(xwork_runtime* runtime, xwork_agent_definition* def,
                                             const xwork_agent_options* options, XL6_ForeignView* session,
                                             xwork_error* issue, xvalue* token, const XL6WorkAgentPaths* paths,
                                             XL6XllmClient* client, xwork_artifact_store* store, XL6WorkAgent** output)
{
    return xl6WorkAgentCreateBound(runtime, def, options, session, issue, paths, client, store, token, output);
}
void xl6WorkDropAgent(XL6WorkAgent* agent);

static inline const char* xl6WorkAgentWorkspace(const XL6WorkAgent* agent)
{
    return xworkAgentWorkspaceRoot(agent->native);
}

static inline bool xl6WorkAgentCancel(XL6WorkAgent* agent) { return xworkAgentCancel(agent->native); }
static inline size_t xl6WorkAgentToolCount(const XL6WorkAgent* agent) { return xworkAgentToolCount(agent->native); }

extern const XL6_ForeignViewDescriptorV1 xl6WorkAgentConfigPolicy;
static inline void xl6WorkDropAgentConfig(xwork_agent_config* config) { (void)config; }

typedef struct XL6WorkAgentText {
    const char* workspace;
    const char* prompt;
    const char* sessionPath;
    const char* artifacts;
    const char* model;
    const char* effort;
} XL6WorkAgentText;

int xl6WorkAgentCreate(const xwork_agent_config*, XL6_ForeignView*, xwork_error*,
                       const XL6WorkAgentText*, XL6XllmClient*, xwork_artifact_store*, xvalue*, XL6WorkAgent**);

static inline int xl6WorkAgentCreateWithToken(const xwork_agent_config* config, XL6_ForeignView* session,
                                              xwork_error* issue, xvalue* token, const XL6WorkAgentText* text,
                                              XL6XllmClient* client, xwork_artifact_store* store, XL6WorkAgent** output)
{
    return xl6WorkAgentCreate(config, session, issue, text, client, store, token, output);
}

static inline bool xl6WorkAgentRunBegin(XL6WorkAgent* agent, xwork_error* issue)
{
    return xworkAgentRunBegin(agent->native, issue);
}

static inline void xl6WorkAgentRunEnd(XL6WorkAgent* agent) { xworkAgentRunEnd(agent->native); }

#endif
