#ifndef XLANG_XWORK_AGENT_H
#define XLANG_XWORK_AGENT_H

#include "xlang_xwork_data.h"
#include "xlang_xllm_data.h"

extern const XL6_ForeignViewDescriptorV1 xl6WorkAgentDefinitionConfigPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6WorkAgentDefinitionPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6WorkAgentOptionsPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6WorkAgentPolicy;

static inline void xl6WorkSetDefinitionLimits(xwork_agent_definition_config* config, const xwork_process_limits* limits)
{
    config->ProcessLimits = *limits;
}

static inline void xl6WorkSetAgentLimits(xwork_agent_config* config, const xwork_process_limits* limits)
{
    config->ProcessLimits = *limits;
}

static inline void xl6WorkSetDefinitionResults(xwork_agent_definition_config* config, const xwork_result_limits* limits)
{
    config->ResultLimits = *limits;
}

static inline void xl6WorkSetAgentResults(xwork_agent_config* config, const xwork_result_limits* limits)
{
    config->ResultLimits = *limits;
}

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

/* A managed task may release a lease on a different thread, after agent
 * destruction. Its lease owns a C reference, never a language closure. */
typedef struct XL6WorkProcessOwner {
    xatomic32 references;
    xatomic32 active;
    xatomic64 acquired;
    xatomic64 released;
    uint32_t limit;
} XL6WorkProcessOwner;

extern const XL6_ForeignViewDescriptorV1 xl6WorkProcessOwnerPolicy;
int xl6WorkNewProcessOwner(uint32_t limit, XL6WorkProcessOwner** output);
void xl6WorkDropProcessOwner(XL6WorkProcessOwner* owner);
static inline uint32_t xl6WorkProcessActive(const XL6WorkProcessOwner* owner)
{
    return xrtAtomic32Load(&owner->active, XMEMORY_SEQ_CST);
}
static inline uint64_t xl6WorkProcessAcquired(const XL6WorkProcessOwner* owner)
{
    return xrtAtomic64Load(&owner->acquired, XMEMORY_SEQ_CST);
}
static inline uint64_t xl6WorkProcessReleased(const XL6WorkProcessOwner* owner)
{
    return xrtAtomic64Load(&owner->released, XMEMORY_SEQ_CST);
}

/* Runtime, definition and artifact store are retained inside XWORK.
 * The session and optional client are borrowed for the agent lifetime.
 * Keep them paired with the only owning view of this agent. */
typedef struct XL6WorkAgent {
    xwork_agent* native;
    struct XL6WorkMcpLink* mcpClients;
    struct XL6WorkObserver* observer;
    struct XL6WorkProcessOwner* processOwner;
    XL6_ForeignView* session;
    XL6XllmClient* client;
    size_t active;
    size_t dependents;
} XL6WorkAgent;

bool xl6WorkSetProcessOwner(XL6WorkAgent* agent, XL6WorkProcessOwner* owner, xwork_error* issue);

typedef struct XL6WorkAgentScope {
    uint8_t writerScope;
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

typedef bool (*XL6WorkObserve)(const XL6WorkEvent*, void*);
int xl6WorkObserveAgent(const xwork_agent_config* config, XL6_ForeignView* session, xwork_error* issue,
                        XL6WorkObserve callback, void* user, const XL6SessionCallbackOwner* owner,
                        const XL6WorkAgentText* text, XL6XllmClient* client, xwork_artifact_store* store,
                        xvalue* token, XL6WorkAgent** output);
int xl6WorkObserveBoundAgent(xwork_runtime* runtime, xwork_agent_definition* def,
                             const xwork_agent_options* options, XL6_ForeignView* session, xwork_error* issue,
                             XL6WorkObserve callback, void* user, const XL6SessionCallbackOwner* owner,
                             const XL6WorkAgentPaths* paths, XL6XllmClient* client, xwork_artifact_store* store,
                             xvalue* token, XL6WorkAgent** output);

static inline int xl6WorkObserveAgentWithToken(const xwork_agent_config* config, XL6_ForeignView* session,
    xwork_error* issue, xvalue* token, XL6WorkObserve callback, void* user, const XL6SessionCallbackOwner* owner,
    const XL6WorkAgentText* text, XL6XllmClient* client, xwork_artifact_store* store, XL6WorkAgent** output)
{
    return xl6WorkObserveAgent(config, session, issue, callback, user, owner, text, client, store, token, output);
}

static inline int xl6WorkObserveBoundAgentWithToken(xwork_runtime* runtime, xwork_agent_definition* def,
    const xwork_agent_options* options, XL6_ForeignView* session, xwork_error* issue, xvalue* token,
    XL6WorkObserve callback, void* user, const XL6SessionCallbackOwner* owner, const XL6WorkAgentPaths* paths,
    XL6XllmClient* client, xwork_artifact_store* store, XL6WorkAgent** output)
{
    return xl6WorkObserveBoundAgent(runtime, def, options, session, issue, callback, user, owner, paths,
                                     client, store, token, output);
}

typedef struct XL6WorkApproval {
    const char* tool;
    uint64_t effects;
    const char* arguments;
} XL6WorkApproval;

typedef struct XL6WorkAgentCallbacks {
    XL6WorkObserve observe;
    int (*permission)(const xwork_permission_request*, void*);
    bool (*approval)(const XL6WorkApproval*, void*);
    int (*hook)(const xwork_hook_event*, void*);
    bool (*model)(const xwork_model_attempt*, xwork_model_route*, void*);
    int (*extension)(xwork_agent_extension_context*, void*);
    void* user;
} XL6WorkAgentCallbacks;

typedef struct XL6WorkObserver XL6WorkObserver;
extern const XL6_ForeignViewDescriptorV1 xl6WorkCallbacksPolicy;
int xl6WorkNewCallbacks(const XL6WorkAgentCallbacks*, const XL6SessionCallbackOwner*, XL6WorkObserver**);
void xl6WorkDropCallbacks(XL6WorkObserver*);

static inline bool xl6WorkPermissionCancelled(const xwork_permission_request* request)
{
    return request->pCancel && xrtCancelRequested(request->pCancel);
}

static inline const char* xl6WorkResourceName(const xwork_permission_request* request, size_t index)
{
    return index < request->iResourceCount ? request->pResources[index].sResource : NULL;
}

static inline uint32_t xl6WorkResourceKind(const xwork_permission_request* request, size_t index)
{
    return index < request->iResourceCount ? request->pResources[index].eKind : XWORK_RESOURCE_NONE;
}

static inline uint32_t xl6WorkResourceAccess(const xwork_permission_request* request, size_t index)
{
    return index < request->iResourceCount ? request->pResources[index].uAccess : 0;
}

int xl6WorkAgentWithCallbacks(const xwork_agent_config*, XL6_ForeignView*, xwork_error*, XL6WorkObserver*,
                              const XL6WorkAgentText*, XL6XllmClient*, xwork_artifact_store*, xvalue*, XL6WorkAgent**);
int xl6WorkBoundWithCallbacks(xwork_runtime*, xwork_agent_definition*, const xwork_agent_options*,
                              XL6_ForeignView*, xwork_error*, XL6WorkObserver*, const XL6WorkAgentPaths*,
                              XL6XllmClient*, xwork_artifact_store*, xvalue*, XL6WorkAgent**);

static inline int xl6WorkAgentWithCallbacksToken(const xwork_agent_config* config, XL6_ForeignView* session,
    xwork_error* issue, xvalue* token, XL6WorkObserver* callbacks, const XL6WorkAgentText* text,
    XL6XllmClient* client, xwork_artifact_store* store, XL6WorkAgent** output)
{
    return xl6WorkAgentWithCallbacks(config, session, issue, callbacks, text, client, store, token, output);
}

static inline int xl6WorkBoundWithCallbacksToken(xwork_runtime* runtime, xwork_agent_definition* def,
    const xwork_agent_options* options, XL6_ForeignView* session, xwork_error* issue, xvalue* token,
    XL6WorkObserver* callbacks, const XL6WorkAgentPaths* paths, XL6XllmClient* client,
    xwork_artifact_store* store, XL6WorkAgent** output)
{
    return xl6WorkBoundWithCallbacks(runtime, def, options, session, issue, callbacks, paths, client, store,
                                     token, output);
}

static inline uint32_t xl6WorkFinishedCode(xwork_agent_extension_context* context)
{
    return context->pRunError ? context->pRunError->eCode : XWORK_ERROR_NONE;
}

static inline const char* xl6WorkFinishedMessage(xwork_agent_extension_context* context)
{
    return context->pRunError ? context->pRunError->sMessage : NULL;
}

bool xl6WorkEnableReconnect(xwork_model_route* route, xstrview key, xstrview identity);
bool xl6WorkEnableDraftRecovery(xwork_model_route* route, unsigned int streamRetryLimit, bool correctArguments);
bool xl6WorkEnableStepRecovery(xwork_model_route* route, unsigned int streamRetryLimit, bool correctArguments);
bool xl6WorkAllowHeaderEofRecovery(xwork_model_route* route);

static inline bool xl6WorkAttemptCancelled(const xwork_model_attempt* attempt)
{
    return attempt->pCancel && xrtCancelRequested(attempt->pCancel);
}

static inline bool xl6WorkExtensionCancelled(xwork_agent_extension_context* context)
{
    return context->pCancel && xrtCancelRequested(context->pCancel);
}

static inline bool xl6WorkRetryAfter(xwork_agent_extension_context* context, uint32_t delayMs)
{
    if (context->ePhase != XWORK_AGENT_EXTENSION_RECOVERY || !context->bRecoverySafe ||
        context->bRecoveryProbe || context->bRecoveryHandled) return false;
    context->uRecoveryDelayMs = delayMs;
    context->bRecoveryHandled = true;
    return true;
}

static inline uint32_t xl6WorkRecoveryCode(xwork_agent_extension_context* context)
{
    return context->pRecoveryError ? context->pRecoveryError->eCode : XWORK_ERROR_NONE;
}

static inline const char* xl6WorkRecoveryMessage(xwork_agent_extension_context* context)
{
    return context->pRecoveryError ? context->pRecoveryError->sMessage : NULL;
}

#endif
