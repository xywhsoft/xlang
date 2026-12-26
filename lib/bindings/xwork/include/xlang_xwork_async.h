#ifndef XLANG_XWORK_ASYNC_H
#define XLANG_XWORK_ASYNC_H

#include "xlang_xwork_run.h"
#include "xlang_xllm_session_data.h"

extern const XL6_ForeignViewDescriptorV1 xl6WorkRunConfigPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6WorkRunInfoPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6WorkRunPolicy;

static inline void xl6WorkDropRunConfig(xwork_run_config* value) { (void)value; }
static inline void xl6WorkDropRunInfo(xwork_run_info* value) { (void)value; }

typedef struct XL6WorkRun {
    xwork_run* native;
    XL6_ForeignView* owner;
    XL6WorkAgent* agent;
    /* A loan is made and returned by the creating thread. The native
     * worker has no language callback or language-owned output slot. */
    xllm_session* writer;
} XL6WorkRun;

void xl6WorkDropRun(XL6WorkRun* run);
int xl6WorkCreateRun(XL6_ForeignView* owner, const xwork_run_config* config, xwork_error* issue,
                     const char* prompt, const xllm_message* message, const XL6WorkResumeOptions* options,
                     XL6WorkRun** output);

static inline int xl6WorkOpenRun(XL6_ForeignView* owner, const xwork_run_config* config,
                                 xwork_error* issue, const char* prompt, XL6WorkRun** output)
{
    return xl6WorkCreateRun(owner, config, issue, prompt, NULL, NULL, output);
}

static inline int xl6WorkOpenMessageRun(XL6_ForeignView* owner, const xwork_run_config* config,
                                        const xllm_message* message, xwork_error* issue,
                                        const char* prompt, XL6WorkRun** output)
{
    return xl6WorkCreateRun(owner, config, issue, prompt, message, NULL, output);
}

static inline int xl6WorkOpenResumeRun(XL6_ForeignView* owner, const xwork_run_config* config,
                                       const XL6WorkResumeOptions* options, xwork_error* issue,
                                       XL6WorkRun** output)
{
    return xl6WorkCreateRun(owner, config, issue, NULL, NULL, options, output);
}

bool xl6WorkStartRun(XL6WorkRun* run, xwork_error* issue);
bool xl6WorkGetRunInfo(XL6WorkRun* run, xwork_run_info* info);
xwork_result xl6WorkWaitRun(XL6WorkRun* run, uint64_t deadline, xwork_run_result* result, xwork_error* issue);

static inline bool xl6WorkCancelRun(XL6WorkRun* run)
{
    return xworkRunCancel(run->native);
}

extern const XL6_ForeignViewDescriptorV1 xl6WorkExecutorPolicy;

typedef struct XL6WorkExecutor {
    xwork_executor native;
    xwork_executor_result last;
    XL6_ForeignView* owner;
    XL6WorkAgent* agent;
} XL6WorkExecutor;

void xl6WorkDropExecutor(XL6WorkExecutor* executor);
int xl6WorkBindExecutor(XL6_ForeignView* owner, xwork_error* issue, XL6WorkExecutor** output);
bool xl6WorkExecutorCopyTools(XL6WorkExecutor* executor, xllm_request* request, xwork_error* issue);
bool xl6WorkExecutorExecute(XL6WorkExecutor* executor, const char* id, const char* name,
                            const char* arguments, uint64_t turn, xwork_error* issue,
                            uint64_t round, uint64_t deadline);

static inline const char* xl6WorkExecutorContent(const XL6WorkExecutor* executor)
{
    return executor->last.sContent;
}

static inline bool xl6WorkExecutorSuccess(const XL6WorkExecutor* executor)
{
    return executor->last.bSuccess;
}

static inline bool xl6WorkExecutorApplied(const XL6WorkExecutor* executor)
{
    return (executor->last.uFlags & XWORK_EXECUTOR_RESULT_EFFECT_APPLIED) != 0;
}

static inline const char* xl6WorkExecutorMime(const XL6WorkExecutor* executor)
{
    return executor->last.sImageMime;
}

static inline void xl6WorkExecutorImage(const XL6WorkExecutor* executor, xbytesview* bytes)
{
    const xwork_executor_result* last = &executor->last;
    *bytes = (xbytesview){last->iImageSize ? last->pImageBytes : (const uint8_t*)"", last->iImageSize};
}

#endif
