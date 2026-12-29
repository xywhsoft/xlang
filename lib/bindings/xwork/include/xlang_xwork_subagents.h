#ifndef XLANG_XWORK_SUBAGENTS_H
#define XLANG_XWORK_SUBAGENTS_H

#include "xlang_xwork_agent.h"

extern const XL6_ForeignViewDescriptorV1 xl6WorkSubagentConfigPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6WorkSubagentListPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6WorkSubagentInfoPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6WorkSubagentTypePolicy;
extern const XL6_ForeignViewDescriptorV1 xl6WorkSubagentCatalogPolicy;

typedef struct XL6WorkSubagentText {
    const char* name;
    const char* description;
    const char* prompt;
    const char* model;
    const char* effort;
} XL6WorkSubagentText;

/* The API limits each list to 4096 UTF-8 names of at most 256 bytes.
 * Own one block per list. Replacing the list is failure-atomic. */
static inline char* xl6WorkRosterCopy(char* dest, const char* value, const char** output)
{
    if (!value) {
        *output = NULL;
        return dest;
    }
    size_t size = strlen(value) + 1;
    *output = dest;
    memcpy(dest, value, size);
    return dest + size;
}

static inline bool xl6WorkSetNames(const char* const** dest, size_t* length,
                                    const char* const* names, size_t count)
{
    if (count > 4096) return false;
    size_t bytes = count * sizeof(char*);
    for (size_t i = 0; i < count; ++i) {
        if (!names[i] || !*names[i] || strlen(names[i]) > 256) return false;
        bytes += strlen(names[i]) + 1;
    }
    const char** owned = NULL;
    if (count) {
        owned = (const char**)xrtMalloc(bytes);
        if (!owned) return false;
        char* text = (char*)(owned + count);
        for (size_t i = 0; i < count; ++i)
            text = xl6WorkRosterCopy(text, names[i], &owned[i]);
    }
    xrtFree((void*)*dest);
    *dest = owned;
    *length = count;
    return true;
}

static inline bool xl6WorkSetTools(xwork_subagent_definition_config* cfg, const char* const* names, size_t count)
{
    return xl6WorkSetNames(&cfg->psTools, &cfg->iToolCount, names, count);
}

static inline bool xl6WorkSetSkills(xwork_subagent_definition_config* cfg, const char* const* names, size_t count)
{
    return xl6WorkSetNames(&cfg->psSkills, &cfg->iSkillCount, names, count);
}

static inline void xl6WorkDropSubagentConfig(xwork_subagent_definition_config* cfg)
{
    xrtFree((void*)cfg->psTools);
    xrtFree((void*)cfg->psSkills);
}

static inline void xl6WorkSubagentBind(xwork_subagent_definition_config* row, const XL6WorkSubagentText* text)
{
    row->sName = text->name;
    row->sDescription = text->description;
    row->sSystemPrompt = text->prompt;
    row->sModel = text->model;
    row->sReasoningEffort = text->effort;
}

/* The provider copies all borrowed fields synchronously. For a single
 * definition, keep the text on the caller's side until publication. */
static inline bool xl6WorkReplaceOne(XL6WorkAgent* agent, const xwork_subagent_definition_config* cfg,
                                      xwork_error* issue, const XL6WorkSubagentText* text)
{
    xwork_subagent_definition_config row = *cfg;
    xl6WorkSubagentBind(&row, text);
    return xworkAgentReplaceSubagentDefinitions(agent->native, &row, 1, issue);
}

/* Default settings have no owned lists. Use the upstream initializer so
 * future defaults stay in sync with an explicitly opened configuration. */
static inline bool xl6WorkReplaceDefault(XL6WorkAgent* agent, xwork_error* issue, const XL6WorkSubagentText* text)
{
    xwork_subagent_definition_config row;
    xworkSubagentDefinitionConfigInit(&row);
    xl6WorkSubagentBind(&row, text);
    return xworkAgentReplaceSubagentDefinitions(agent->native, &row, 1, issue);
}

/* Keep the legacy contract separate so a richer roster's limits and
 * skill list can never disappear silently during registration. */
static inline void xl6WorkSubagentTypeInit(xwork_subagent_type* type)
{
    *type = (xwork_subagent_type){0};
    type->bReadOnly = true;
}

static inline bool xl6WorkSubagentTypeTools(xwork_subagent_type* type, const char* const* names, size_t count)
{
    return xl6WorkSetNames(&type->psTools, &type->iToolCount, names, count);
}

static inline void xl6WorkDropSubagentType(xwork_subagent_type* type) { xrtFree((void*)type->psTools); }

static inline bool xl6WorkRegisterSubagent(XL6WorkAgent* agent, const xwork_subagent_type* type,
                                            xwork_error* issue, const XL6WorkSubagentText* text)
{
    xwork_subagent_type legacy = *type;
    legacy.sName = text->name;
    legacy.sDescription = text->description;
    legacy.sSystemPrompt = text->prompt;
    legacy.sModel = text->model;
    return xworkAgentRegisterSubagentType(agent->native, &legacy, issue);
}

static inline bool xl6WorkUnregisterSubagent(XL6WorkAgent* agent, const char* name, xwork_error* issue)
{
    return xworkAgentUnregisterSubagentType(agent->native, name, issue);
}

static inline size_t xl6WorkSubagentTypeCount(const XL6WorkAgent* agent)
{
    return xworkAgentSubagentTypeCount(agent->native);
}

/* A multi-row builder makes one packed copy of the borrowed data for
 * each row. Both the original config and its input arrays can then go away. */
typedef struct XL6WorkSubagentList {
    xwork_subagent_definition_config* rows;
    size_t count, capacity;
} XL6WorkSubagentList;

static inline void xl6WorkInitSubagentList(XL6WorkSubagentList* list)
{
    *list = (XL6WorkSubagentList){0};
}

static inline void xl6WorkDropSubagentList(XL6WorkSubagentList* list)
{
    for (size_t i = 0; i < list->count; ++i) xrtFree((void*)list->rows[i].sName);
    xrtFree(list->rows);
    xl6WorkInitSubagentList(list);
}

static inline size_t xl6WorkSubagentListCount(const XL6WorkSubagentList* list) { return list->count; }

static inline bool xl6WorkAddSubagent(XL6WorkSubagentList* list,
                                      const xwork_subagent_definition_config* cfg, const XL6WorkSubagentText* text)
{
    if (list->count >= 256 || !text->name || !text->description || !text->prompt ||
        strlen(text->name) > 128 || strlen(text->description) > 1024 ||
        strlen(text->prompt) > 256 * 1024 || (text->model && strlen(text->model) > 256) ||
        (text->effort && strlen(text->effort) > 64)) return false;
    if (list->count == list->capacity) {
        size_t cap = list->count ? list->count * 2 : 4;
        size_t bytes = cap * sizeof(*list->rows);
        void* buffer = list->rows ? xrtRealloc(list->rows, bytes) : xrtMalloc(bytes);
        if (!buffer) return false;
        list->rows = (xwork_subagent_definition_config*)buffer;
        list->capacity = cap;
    }
    size_t head = strlen(text->name) + 1;
    size_t offset = (head + sizeof(char*) - 1) & ~(sizeof(char*) - 1);
    size_t bytes = offset + (cfg->iToolCount + cfg->iSkillCount) * sizeof(char*);
    bytes += strlen(text->description) + strlen(text->prompt) + 2;
    if (text->model) bytes += strlen(text->model) + 1;
    if (text->effort) bytes += strlen(text->effort) + 1;
    for (size_t i = 0; i < cfg->iToolCount; ++i) bytes += strlen(cfg->psTools[i]) + 1;
    for (size_t i = 0; i < cfg->iSkillCount; ++i) bytes += strlen(cfg->psSkills[i]) + 1;
    char* block = (char*)xrtMalloc(bytes);
    if (!block) return false;
    xwork_subagent_definition_config* row = &list->rows[list->count];
    *row = *cfg;
    memcpy(block, text->name, head);
    row->sName = block;
    const char** tools = (const char**)(block + offset);
    const char** skills = tools + cfg->iToolCount;
    row->psTools = cfg->iToolCount ? tools : NULL;
    row->psSkills = cfg->iSkillCount ? skills : NULL;
    char* cursor = (char*)(skills + cfg->iSkillCount);
    cursor = xl6WorkRosterCopy(cursor, text->description, &row->sDescription);
    cursor = xl6WorkRosterCopy(cursor, text->prompt, &row->sSystemPrompt);
    cursor = xl6WorkRosterCopy(cursor, text->model, &row->sModel);
    cursor = xl6WorkRosterCopy(cursor, text->effort, &row->sReasoningEffort);
    for (size_t i = 0; i < cfg->iToolCount; ++i)
        cursor = xl6WorkRosterCopy(cursor, cfg->psTools[i], &tools[i]);
    for (size_t i = 0; i < cfg->iSkillCount; ++i)
        cursor = xl6WorkRosterCopy(cursor, cfg->psSkills[i], &skills[i]);
    ++list->count;
    return true;
}

static inline bool xl6WorkReplaceList(XL6WorkAgent* agent, const XL6WorkSubagentList* list, xwork_error* issue)
{
    return xworkAgentReplaceSubagentDefinitions(agent->native, list->rows, list->count, issue);
}

static inline int xl6WorkSubagentSnapshot(XL6WorkAgent* agent, xwork_subagent_catalog** output)
{
    *output = xworkAgentSubagentCatalogSnapshot(agent->native);
    return 0;
}

static inline int xl6WorkRetainSubagents(xwork_subagent_catalog* catalog, xwork_subagent_catalog** output)
{
    *output = xworkSubagentCatalogRef(catalog);
    return 0;
}

/* A policy contains only scalar values. No borrowed text or list survives
 * the immutable catalog read. A missing row returns ok=false. */
typedef struct XL6WorkSubagentPolicy {
    bool ok;
    uint64_t catalogGeneration;
    size_t toolCount;
    size_t skillCount;
    uint64_t contextWindowTokens;
    uint64_t maxInputTokens;
    uint32_t maxTurns;
    uint32_t timeoutMs;
    uint32_t maxOutputTokens;
    size_t maxFinalBytes;
    uint64_t allowedEffects;
    uint32_t maxDepth;
    bool readOnly;
    bool allowBackground;
    bool allowDelegation;
} XL6WorkSubagentPolicy;

static inline XL6WorkSubagentPolicy xl6WorkSubagentPolicyAt(const xwork_subagent_catalog* catalog, size_t index)
{
    xwork_subagent_definition_info row;
    xworkSubagentDefinitionInfoInit(&row);
    if (!catalog || !xworkSubagentCatalogDefinitionAt(catalog, index, &row)) {
        return (XL6WorkSubagentPolicy){0};
    }
    return (XL6WorkSubagentPolicy){
        .ok = true,
        .catalogGeneration = row.uCatalogGeneration,
        .toolCount = row.iToolCount,
        .skillCount = row.iSkillCount,
        .contextWindowTokens = row.uContextWindowTokens,
        .maxInputTokens = row.uMaxInputTokens,
        .maxTurns = row.uMaxTurns,
        .timeoutMs = row.uTimeoutMs,
        .maxOutputTokens = row.uMaxOutputTokens,
        .maxFinalBytes = row.iMaxFinalBytes,
        .allowedEffects = row.uAllowedEffects,
        .maxDepth = row.uMaxDepth,
        .readOnly = row.bReadOnly,
        .allowBackground = row.bAllowBackground,
        .allowDelegation = row.bAllowDelegation,
    };
}

static inline XL6WorkSubagentPolicy xl6WorkAgentSubagentPolicyAt(XL6WorkAgent* agent, size_t index)
{
    xwork_subagent_catalog* catalog = xworkAgentSubagentCatalogSnapshot(agent->native);
    XL6WorkSubagentPolicy result = xl6WorkSubagentPolicyAt(catalog, index);
    xworkSubagentCatalogRelease(catalog);
    return result;
}

typedef struct XL6WorkSubagentInfo {
    xwork_subagent_definition_info value;
    xwork_subagent_catalog* owner;
} XL6WorkSubagentInfo;

static inline void xl6WorkInitSubagentInfo(XL6WorkSubagentInfo* row)
{
    xworkSubagentDefinitionInfoInit(&row->value);
    row->owner = NULL;
}

static inline void xl6WorkDropSubagentInfo(XL6WorkSubagentInfo* row)
{
    xworkSubagentCatalogRelease(row->owner);
}

/* Consume one catalog reference. A failed lookup keeps the previous record alive. */
static inline bool xl6WorkReadSubagentOwned(xwork_subagent_catalog* held, size_t index, XL6WorkSubagentInfo* row)
{
    if (!held) return false;
    xwork_subagent_definition_info next;
    xworkSubagentDefinitionInfoInit(&next);
    if (!xworkSubagentCatalogDefinitionAt(held, index, &next)) {
        xworkSubagentCatalogRelease(held);
        return false;
    }
    xl6WorkDropSubagentInfo(row);
    row->value = next;
    row->owner = held;
    return true;
}

static inline bool xl6WorkSubagentAt(xwork_subagent_catalog* catalog, size_t index, XL6WorkSubagentInfo* row)
{
    if (catalog == row->owner) return xworkSubagentCatalogDefinitionAt(catalog, index, &row->value);
    return xl6WorkReadSubagentOwned(xworkSubagentCatalogRef(catalog), index, row);
}

static inline bool xl6WorkAgentSubagentAt(XL6WorkAgent* agent, size_t index, XL6WorkSubagentInfo* row)
{
    return xl6WorkReadSubagentOwned(xworkAgentSubagentCatalogSnapshot(agent->native), index, row);
}

static inline int xl6WorkSubagentToolAt(const XL6WorkSubagentInfo* row, size_t index, const char** result)
{
    if (index >= row->value.iToolCount) { xrtSetErrorKind(XERR_RANGE); return 0; }
    *result = row->value.psTools[index];
    return 1;
}

static inline int xl6WorkSubagentSkillAt(const XL6WorkSubagentInfo* row, size_t index, const char** result)
{
    if (index >= row->value.iSkillCount) { xrtSetErrorKind(XERR_RANGE); return 0; }
    *result = row->value.psSkills[index];
    return 1;
}

#define XL6_WORK_SUBAGENT_GET(Name, Type, Field) \
    static inline Type xl6WorkSubagent##Name(const XL6WorkSubagentInfo* row) { return row->value.Field; }
XL6_WORK_SUBAGENT_GET(CatalogGeneration, uint64_t, uCatalogGeneration)
XL6_WORK_SUBAGENT_GET(Name, const char*, sName)
XL6_WORK_SUBAGENT_GET(Description, const char*, sDescription)
XL6_WORK_SUBAGENT_GET(SystemPrompt, const char*, sSystemPrompt)
XL6_WORK_SUBAGENT_GET(Model, const char*, sModel)
XL6_WORK_SUBAGENT_GET(ReasoningEffort, const char*, sReasoningEffort)
XL6_WORK_SUBAGENT_GET(ToolCount, size_t, iToolCount)
XL6_WORK_SUBAGENT_GET(SkillCount, size_t, iSkillCount)
XL6_WORK_SUBAGENT_GET(ContextWindowTokens, uint64_t, uContextWindowTokens)
XL6_WORK_SUBAGENT_GET(MaxInputTokens, uint64_t, uMaxInputTokens)
XL6_WORK_SUBAGENT_GET(MaxTurns, uint32_t, uMaxTurns)
XL6_WORK_SUBAGENT_GET(TimeoutMs, uint32_t, uTimeoutMs)
XL6_WORK_SUBAGENT_GET(MaxOutputTokens, uint32_t, uMaxOutputTokens)
XL6_WORK_SUBAGENT_GET(MaxFinalBytes, size_t, iMaxFinalBytes)
XL6_WORK_SUBAGENT_GET(AllowedEffects, uint64_t, uAllowedEffects)
XL6_WORK_SUBAGENT_GET(MaxDepth, uint32_t, uMaxDepth)
XL6_WORK_SUBAGENT_GET(ReadOnly, bool, bReadOnly)
XL6_WORK_SUBAGENT_GET(AllowBackground, bool, bAllowBackground)
XL6_WORK_SUBAGENT_GET(AllowDelegation, bool, bAllowDelegation)
#undef XL6_WORK_SUBAGENT_GET

#endif
