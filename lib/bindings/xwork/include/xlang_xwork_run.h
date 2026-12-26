#ifndef XLANG_XWORK_RUN_H
#define XLANG_XWORK_RUN_H

#include "xlang_xwork_agent.h"

extern const XL6_ForeignViewDescriptorV1 xl6WorkRunResultPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6WorkRecoveryDecisionPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6WorkResumeOptionsPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6WorkReadOnlySubagentConfigPolicy;

static inline void xl6WorkRunResultInit(xwork_run_result* result)
{
    *result = (xwork_run_result){0};
}

static inline xllm_usage xl6WorkRunUsage(const xwork_run_result* result)
{
    return result->tLastUsage;
}

static inline void xl6WorkRunStats(const xwork_run_result* result, xllm_session_stats* output)
{
    *output = result->tFinalSessionStats;
}

static inline void xl6WorkDropRecoveryDecision(xwork_recovery_decision* decision) { (void)decision; }
static inline void xl6WorkDropReadOnlySubagentConfig(xwork_readonly_subagent_config* config) { (void)config; }

/* A decision's id is borrowed for a single call, or copied when appended.
 * No pointers into the language heap survive a call to add(). */
typedef struct XL6WorkResumeOptions {
    xwork_resume_options value;
    size_t capacity;
    size_t readers;
} XL6WorkResumeOptions;

static inline void xl6WorkResumeOptionsInit(XL6WorkResumeOptions* options)
{
    xworkResumeOptionsInit(&options->value);
    options->capacity = options->readers = 0;
}

static inline void xl6WorkDropResumeOptions(XL6WorkResumeOptions* options)
{
    for (size_t i = 0; i < options->value.iDecisionCount; ++i)
        xrtFree((void*)options->value.pDecisions[i].sToolCallId);
    xrtFree((void*)options->value.pDecisions);
}

static inline size_t xl6WorkResumeCount(const XL6WorkResumeOptions* options)
{
    return options->value.iDecisionCount;
}

static inline bool xl6WorkAddDecision(XL6WorkResumeOptions* options, const xwork_recovery_decision* decision,
                                      const char* id)
{
    if (options->readers || !id || !*id) return false;
    size_t index = options->value.iDecisionCount;
    xwork_recovery_decision* rows = (xwork_recovery_decision*)options->value.pDecisions;
    if (index == options->capacity) {
        if (index > SIZE_MAX / sizeof(*rows) / 2) return false;
        size_t next = index ? index * 2 : 4;
        rows = rows ? (xwork_recovery_decision*)xrtRealloc(rows, next * sizeof(*rows))
                    : (xwork_recovery_decision*)xrtMalloc(next * sizeof(*rows));
        if (!rows) return false;
        options->value.pDecisions = rows;
        options->capacity = next;
    }
    char* copy = xrtStrDup(id);
    if (!copy) return false;
    rows[index] = *decision;
    rows[index].sToolCallId = copy;
    options->value.iDecisionCount = index + 1;
    return true;
}

/* Do not publish partially written output to a reentrant model callback.
 * A failed claim leaves the scratch value empty, clearing stale text too. */
static inline xwork_result xl6WorkFinishRun(xwork_run_result* target, const xwork_run_result* next,
                                             xwork_result status)
{
    xworkRunResultUnit(target);
    *target = *next;
    return status;
}

static inline xwork_result xl6WorkRun(XL6WorkAgent* agent, const char* prompt, xwork_run_result* target,
                                       xwork_error* error)
{
    xwork_run_result next = {0};
    xwork_result status = xworkAgentRun(agent->native, prompt, &next, error);
    return xl6WorkFinishRun(target, &next, status);
}

static inline xwork_result xl6WorkResume(XL6WorkAgent* agent, xwork_run_result* target, xwork_error* error)
{
    xwork_run_result next = {0};
    xwork_result status = xworkAgentResume(agent->native, &next, error);
    return xl6WorkFinishRun(target, &next, status);
}

static inline xwork_result xl6WorkResumeWithOptions(XL6WorkAgent* agent, XL6WorkResumeOptions* options,
                                                    xwork_run_result* target, xwork_error* error)
{
    xwork_run_result next = {0};
    ++options->readers;
    xwork_result status = xworkAgentResumeWithOptions(agent->native, &options->value, &next, error);
    --options->readers;
    return xl6WorkFinishRun(target, &next, status);
}

/* A sequence of zero denotes failure. Even on failure callers must
 * inspect the tail again because part of the batch may be durable. */
static inline uint64_t xl6WorkFinishInterrupted(XL6WorkAgent* agent, uint64_t expected, xwork_error* issue)
{
    uint64_t finished = 0;
    return xworkAgentFinishInterrupted(agent->native, expected, &finished, issue) ? finished : 0;
}

static inline xwork_result xl6WorkResumeOne(XL6WorkAgent* agent, const xwork_recovery_decision* decision,
                                            const char* id, xwork_run_result* target, xwork_error* error)
{
    xwork_resume_options options;
    xworkResumeOptionsInit(&options);
    xwork_recovery_decision item = *decision;
    item.sToolCallId = id;
    options.iDecisionCount = 1;
    options.pDecisions = &item;
    xwork_run_result next = {0};
    xwork_result status = xworkAgentResumeWithOptions(agent->native, &options, &next, error);
    return xl6WorkFinishRun(target, &next, status);
}

static inline xwork_result xl6WorkRunReadOnlySubagent(XL6WorkAgent* agent, const xwork_readonly_subagent_config* config,
                                                       const char* task, xwork_run_result* target, xwork_error* error,
                                                       const char* prompt)
{
    xwork_readonly_subagent_config child = *config;
    child.sSystemPrompt = prompt;
    xwork_run_result next = {0};
    xwork_result status = xworkAgentRunReadOnlySubagent(agent->native, &child, task, &next, error);
    return xl6WorkFinishRun(target, &next, status);
}

static inline xwork_result xl6WorkCompact(XL6WorkAgent* agent, xwork_error* error)
{
    return xworkAgentCompact(agent->native, error);
}

static inline bool xl6WorkWaitRecovery(XL6WorkAgent* agent, const char* stage, xwork_error* error, uint32_t attempt)
{
    return xworkAgentWaitRecovery(agent->native, stage, error, attempt);
}

extern const XL6_ForeignViewDescriptorV1 xl6WorkTaskNoticesPolicy;

/* Native previews are borrowed until task mutation. Capture them before
 * returning to the owner thread. Reuse both buffers in polling loops. */
typedef struct XL6WorkTaskNotices {
    xwork_task_notice* rows;
    size_t capacity;
    size_t count;
    char* text;
    size_t bytes;
    bool textComplete;
} XL6WorkTaskNotices;

static inline void xl6WorkNoticesInit(XL6WorkTaskNotices* out)
{
    *out = (XL6WorkTaskNotices){0};
    out->textComplete = true;
}

static inline void xl6WorkDropNotices(XL6WorkTaskNotices* out)
{
    xrtFree(out->rows);
    xrtFree(out->text);
}

static inline char* xl6WorkCopyNoticeString(char* dest, const char** value)
{
    if (!*value) return dest;
    size_t length = strlen(*value) + 1;
    memcpy(dest, *value, length);
    *value = dest;
    return dest + length;
}

static inline bool xl6WorkTakeTaskNotices(XL6WorkAgent* agent, XL6WorkTaskNotices* out, size_t capacity)
{
    if (capacity > SIZE_MAX / sizeof(*out->rows)) return false;
    if (capacity > out->capacity) {
        size_t size = capacity * sizeof(*out->rows);
        void* rows = out->rows ? xrtRealloc(out->rows, size) : xrtMalloc(size);
        if (!rows) return false;
        out->rows = (xwork_task_notice*)rows;
        out->capacity = capacity;
    }
    out->count = xworkAgentTakeTaskNotices(agent->native, out->rows, capacity);
    out->textComplete = true;
    size_t bytes = 0;
    for (size_t i = 0; i < out->count; ++i) {
        const xwork_task_notice* row = &out->rows[i];
        size_t notify = row->sNotify ? strlen(row->sNotify) + 1 : 0;
        size_t preview = row->sPreview ? strlen(row->sPreview) + 1 : 0;
        if (SIZE_MAX - bytes < notify || SIZE_MAX - bytes - notify < preview) goto incomplete;
        bytes += notify + preview;
    }
    if (bytes > out->bytes) {
        void* text = out->text ? xrtRealloc(out->text, bytes) : xrtMalloc(bytes);
        if (!text) goto incomplete;
        out->text = (char*)text;
        out->bytes = bytes;
    }
    char* dest = out->text;
    for (size_t i = 0; i < out->count; ++i) {
        dest = xl6WorkCopyNoticeString(dest, &out->rows[i].sNotify);
        dest = xl6WorkCopyNoticeString(dest, &out->rows[i].sPreview);
    }
    return true;
incomplete:
    /* Taking consumes the notices. Preserve IDs and statuses even if
     * payload allocation fails, and never expose borrowed strings. */
    for (size_t i = 0; i < out->count; ++i) {
        out->rows[i].sNotify = NULL;
        out->rows[i].sPreview = NULL;
    }
    out->textComplete = false;
    return true;
}

#define XL6_WORK_NOTICE(Name, Type, Field, Missing) \
    static inline Type xl6WorkNotice##Name(const XL6WorkTaskNotices* out, size_t index) \
    { return index < out->count ? out->rows[index].Field : Missing; }
XL6_WORK_NOTICE(TaskId, uint64_t, uTaskId, 0)
XL6_WORK_NOTICE(Kind, xwork_task_kind, eKind, 0)
XL6_WORK_NOTICE(ExitCode, int32_t, iExitCode, 0)
XL6_WORK_NOTICE(ExitedCleanly, bool, bExitedCleanly, false)
XL6_WORK_NOTICE(Notify, const char*, sNotify, NULL)
XL6_WORK_NOTICE(Preview, const char*, sPreview, NULL)
#undef XL6_WORK_NOTICE

#endif
