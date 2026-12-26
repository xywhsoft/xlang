#ifndef XLANG_XWORK_BATCH_H
#define XLANG_XWORK_BATCH_H

#include "xlang_xwork_agent.h"

extern const XL6_ForeignViewDescriptorV1 xl6WorkBatchPlanPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6WorkBatchItemPolicy;

/* A plan snapshots the registry, names and resources. Borrow the contiguous
 * calls only for planning. No tool is executed and no model request is made. */
static inline int xl6WorkPlanCalls(XL6WorkAgent* agent, const xllm_tool_call* calls, size_t count,
                                   xwork_error* issue, uint64_t turn, uint64_t deadline,
                                   xwork_tool_batch_plan** output)
{
    xwork_executor_ctx context = {0};
    context.uTurn = turn;
    context.uDeadline = deadline;
    *output = xworkAgentPlanToolBatch(agent->native, calls, count, &context, issue);
    /* Path canonicalization probes missing leaves before using an existing
     * parent. Only consume this handled miss after a successful plan. */
    if (*output && xrtGetError() && xrtErrorKind(xrtGetError()) == XERR_NOT_FOUND)
        xrtClearError();
    return 0;
}

static inline int xl6WorkPlanMessage(XL6WorkAgent* agent, const xllm_message* message,
                                     xwork_error* issue, uint64_t turn, uint64_t deadline,
                                     xwork_tool_batch_plan** output)
{
    return xl6WorkPlanCalls(agent, message->pToolCalls, message->iToolCallCount, issue, turn, deadline, output);
}

static inline int xl6WorkPlanResponse(XL6WorkAgent* agent, const xllm_response* response,
                                      xwork_error* issue, uint64_t turn, uint64_t deadline,
                                      xwork_tool_batch_plan** output)
{
    return xl6WorkPlanCalls(agent, response->pToolCalls, response->iToolCallCount, issue, turn, deadline, output);
}

static inline int xl6WorkRetainBatchPlan(xwork_tool_batch_plan* plan, xwork_tool_batch_plan** output)
{
    *output = xworkToolBatchPlanRef(plan);
    return 0;
}

typedef struct XL6WorkBatchItem {
    xwork_tool_batch_item_info value;
    xwork_tool_batch_plan* owner;
} XL6WorkBatchItem;

static inline void xl6WorkBatchItemInit(XL6WorkBatchItem* row)
{
    xworkToolBatchItemInfoInit(&row->value);
    row->owner = NULL;
}

static inline void xl6WorkDropBatchItem(XL6WorkBatchItem* row)
{
    xworkToolBatchPlanRelease(row->owner);
}

/* Every pointer in value belongs to the plan. Keep the previous row on
 * failure, and avoid taking another reference when advancing in one plan. */
static inline bool xl6WorkBatchItemAt(xwork_tool_batch_plan* plan, size_t index, XL6WorkBatchItem* row)
{
    if (row->owner == plan) return xworkToolBatchPlanItemAt(plan, index, &row->value);
    xwork_tool_batch_plan* held = xworkToolBatchPlanRef(plan);
    if (!held) return false;
    if (!xworkToolBatchPlanItemAt(held, index, &row->value)) {
        xworkToolBatchPlanRelease(held);
        return false;
    }
    xl6WorkDropBatchItem(row);
    row->owner = held;
    return true;
}

#define XL6_WORK_BATCH_GET(Name, Type, Field) \
    static inline Type xl6WorkBatch##Name(const XL6WorkBatchItem* row) { return row->value.Field; }
XL6_WORK_BATCH_GET(Sequence, size_t, iSequence)
XL6_WORK_BATCH_GET(Wave, uint32_t, uWave)
XL6_WORK_BATCH_GET(ToolName, const char*, sToolName)
XL6_WORK_BATCH_GET(Effects, xwork_tool_effects, uEffects)
XL6_WORK_BATCH_GET(ParallelSafe, bool, bParallelSafe)
XL6_WORK_BATCH_GET(SerialGroup, const char*, sSerialGroup)
XL6_WORK_BATCH_GET(InlineBytes, size_t, iInlineBytes)
XL6_WORK_BATCH_GET(ResourceCount, size_t, iResourceCount)
#undef XL6_WORK_BATCH_GET

#define XL6_WORK_BATCH_RESOURCE(Name, Type, Field) \
    static inline int xl6WorkBatchResource##Name(const XL6WorkBatchItem* row, size_t index, Type* output) \
    { \
        if (index >= row->value.iResourceCount) { xrtSetErrorKind(XERR_RANGE); return 0; } \
        *output = row->value.pResources[index].Field; \
        return 1; \
    }
XL6_WORK_BATCH_RESOURCE(Kind, uint32_t, eKind)
XL6_WORK_BATCH_RESOURCE(Access, uint32_t, uAccess)
XL6_WORK_BATCH_RESOURCE(Name, const char*, sResource)
#undef XL6_WORK_BATCH_RESOURCE

#endif
