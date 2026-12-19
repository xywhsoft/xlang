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
    XL6XllmClient* driver;
    XL6XllmClient marker;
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
    xllm_executor native;
    XL6_ForeignView* owner;
    XL6WorkAgent* agent;
} XL6WorkExecutor;

void xl6WorkDropExecutor(XL6WorkExecutor* executor);
int xl6WorkBindExecutor(XL6_ForeignView* owner, xwork_error* issue, XL6WorkExecutor** output);
int xl6WorkExecuteSession(XL6WorkExecutor* executor, const char* prompt, xwork_error* issue, xllm_error* model,
                          const xllm_run_policy* policy, xllm_run_summary** output);

#endif
