#ifndef XLANG_XWORK_TOOLS_H
#define XLANG_XWORK_TOOLS_H

#include "xlang_xwork_agent.h"

extern const XL6_ForeignViewDescriptorV1 xl6WorkHandlerPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6WorkDefinitionsPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6WorkRequestTokenPolicy;

typedef struct XL6WorkRemoval {
    bool ok;
    size_t removed;
} XL6WorkRemoval;

/* Stack borrows. The context and writer are always paired by the adapter,
 * even if a tool makes a nested call. Never expose pAgent or the token. */
typedef struct XL6WorkInvocation {
    const xwork_tool_context* context;
    const char* arguments;
} XL6WorkInvocation;

#define XL6_WORK_INVOKE_GET(Name, Type, Field) \
    static inline Type xl6WorkInvoke##Name(const XL6WorkInvocation* call) { return call->context->Field; }
XL6_WORK_INVOKE_GET(WorkspaceRoot, const char*, sWorkspaceRoot)
XL6_WORK_INVOKE_GET(ToolName, const char*, sToolName)
XL6_WORK_INVOKE_GET(ToolCallId, const char*, sToolCallId)
XL6_WORK_INVOKE_GET(Effects, uint64_t, uEffects)
XL6_WORK_INVOKE_GET(AgentTurn, uint64_t, uAgentTurn)
XL6_WORK_INVOKE_GET(AgentId, uint64_t, uAgentId)
XL6_WORK_INVOKE_GET(RunId, uint64_t, uRunId)
XL6_WORK_INVOKE_GET(CatalogGeneration, uint64_t, uCatalogGeneration)
XL6_WORK_INVOKE_GET(Deadline, uint64_t, uDeadline)
#undef XL6_WORK_INVOKE_GET

typedef struct XL6WorkResultWriter {
    xwork_tool_result_writer* writer;
    const xwork_tool_context* context;
} XL6WorkResultWriter;

static inline bool xl6WorkResultSuccess(XL6WorkResultWriter* out, bool success)
{
    return xworkToolResultWriterSetSuccess(out->writer, success);
}

static inline bool xl6WorkResultWrite(XL6WorkResultWriter* out, xstrview text)
{
    return xworkToolResultWriterWrite(out->writer, text.Data, text.Size);
}

static inline bool xl6WorkResultText(XL6WorkResultWriter* out, const char* text)
{
    return xworkToolResultWriterWriteText(out->writer, text);
}

static inline bool xl6WorkResultPreview(XL6WorkResultWriter* out, const char* text)
{
    return xworkToolResultWriterSetPreview(out->writer, text);
}

static inline bool xl6WorkResultSkill(XL6WorkResultWriter* out, const char* name, const char* arguments)
{
    return xworkToolResultWriterMarkSkill(out->writer, name, arguments);
}

static inline bool xl6WorkResultImage(XL6WorkResultWriter* out, const uint8_t* data, size_t size, const char* mime)
{
    return xworkToolResultWriterSetImage(out->writer, data, size, mime);
}

static inline void xl6WorkDropRequestToken(xwork_tool_request_token* token) { (void)token; }
static inline const char* xl6WorkTokenId(const xwork_tool_request_token* token) { return token->sId; }
static inline bool xl6WorkPrepareRequest(XL6WorkResultWriter* out, const char* scope,
                                         xwork_tool_request_token* token, xwork_error* issue)
{
    return xworkToolResultWriterPrepareRequest(out->writer, out->context, scope, token, issue);
}

static inline uint64_t xl6WorkSaveArtifact(XL6WorkResultWriter* out, xstrview text, const char* mime,
                                           xwork_error* issue)
{
    xwork_artifact_info info;
    xworkArtifactInfoInit(&info);
    return xworkToolResultWriterSaveArtifact(out->writer, out->context, text.Data, text.Size,
                                             mime, &info, issue) ? info.uArtifactId : 0;
}

typedef struct XL6WorkCallbacks {
    int (*execute)(const XL6WorkInvocation*, XL6WorkResultWriter*, void*);
    int (*describe)(const XL6WorkInvocation*, xwork_permission_resource_writer*, void*);
    void* user;
} XL6WorkCallbacks;

typedef struct XL6WorkHandler {
    xatomic32 references;
    uint64_t thread;
    XL6WorkCallbacks callbacks;
    XL6SessionCallbackOwner owner;
    uint64_t effects;
    size_t maxResultBytes;
    bool strict;
} XL6WorkHandler;

typedef struct XL6WorkDefinitions {
    xwork_tool_definition* items;
    size_t count;
    size_t capacity;
} XL6WorkDefinitions;

typedef struct XL6WorkToolText {
    const char* name;
    const char* description;
    const char* parameters;
    const char* source;
    const char* serialGroup;
} XL6WorkToolText;

int xl6WorkNewHandler(const XL6WorkCallbacks* callbacks, const XL6SessionCallbackOwner* owner, XL6WorkHandler** output);
void xl6WorkDropHandler(XL6WorkHandler* handler);
static inline void xl6WorkInitDefinitions(XL6WorkDefinitions* list) { *list = (XL6WorkDefinitions){0}; }
void xl6WorkDropDefinitions(XL6WorkDefinitions* list);
bool xl6WorkAddDefinition(XL6WorkDefinitions* list, XL6WorkHandler* handler, const XL6WorkToolText* text);
bool xl6WorkRegisterRuntime(xwork_runtime* runtime, XL6WorkHandler* handler, xwork_error* issue, const XL6WorkToolText* text);
bool xl6WorkRegisterAgent(XL6WorkAgent* agent, XL6WorkHandler* handler, xwork_error* issue, const XL6WorkToolText* text);
XL6WorkRemoval xl6WorkReplaceRuntime(xwork_runtime* runtime, const char* source, XL6WorkDefinitions* list, xwork_error* issue);
XL6WorkRemoval xl6WorkReplaceAgent(XL6WorkAgent* agent, const char* source, XL6WorkDefinitions* list, xwork_error* issue);

#endif
