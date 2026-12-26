#ifndef XLANG_XWORK_RECOVERY_H
#define XLANG_XWORK_RECOVERY_H

#include "xlang_xwork_run.h"

extern const XL6_ForeignViewDescriptorV1 xl6WorkRecoverySnapshotPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6WorkRecoveryInfoPolicy;

static inline int xl6WorkRecoverySnapshot(XL6WorkAgent* agent, xwork_error* issue,
                                          xwork_recovery_snapshot** output)
{
    *output = xworkAgentRecoverySnapshot(agent->native, issue);
    return 0;
}

static inline int xl6WorkRetainRecovery(xwork_recovery_snapshot* snapshot, xwork_recovery_snapshot** output)
{
    *output = xworkRecoverySnapshotRef(snapshot);
    return 0;
}

/* All three strings refer to the immutable snapshot. A successful lookup
 * changes the retained owner together with the row, never independently. */
typedef struct XL6WorkRecoveryInfo {
    xwork_recovery_call_info value;
    xwork_recovery_snapshot* owner;
} XL6WorkRecoveryInfo;

static inline void xl6WorkRecoveryInfoInit(XL6WorkRecoveryInfo* row)
{
    xworkRecoveryCallInfoInit(&row->value);
    row->owner = NULL;
}

static inline void xl6WorkDropRecoveryInfo(XL6WorkRecoveryInfo* row)
{
    xworkRecoverySnapshotRelease(row->owner);
}

static inline bool xl6WorkRecoveryAt(xwork_recovery_snapshot* snapshot, size_t index, XL6WorkRecoveryInfo* row)
{
    if (snapshot == row->owner) return xworkRecoverySnapshotAt(snapshot, index, &row->value);
    xwork_recovery_snapshot* held = xworkRecoverySnapshotRef(snapshot);
    if (!held) return false;
    if (!xworkRecoverySnapshotAt(held, index, &row->value)) {
        xworkRecoverySnapshotRelease(held);
        return false;
    }
    xl6WorkDropRecoveryInfo(row);
    row->owner = held;
    return true;
}

#define XL6_WORK_RECOVERY_GET(Name, Type, Field) \
    static inline Type xl6WorkRecovery##Name(const XL6WorkRecoveryInfo* row) { return row->value.Field; }
XL6_WORK_RECOVERY_GET(Turn, uint64_t, uTurn)
XL6_WORK_RECOVERY_GET(CatalogGeneration, uint64_t, uCatalogGeneration)
XL6_WORK_RECOVERY_GET(ToolCallId, const char*, sToolCallId)
XL6_WORK_RECOVERY_GET(ToolName, const char*, sToolName)
XL6_WORK_RECOVERY_GET(ArgumentsJson, const char*, sArgumentsJson)
XL6_WORK_RECOVERY_GET(Effects, xwork_tool_effects, uEffects)
XL6_WORK_RECOVERY_GET(ToolAvailable, bool, bToolAvailable)
XL6_WORK_RECOVERY_GET(AutomaticRetrySafe, bool, bAutomaticRetrySafe)
XL6_WORK_RECOVERY_GET(AssistantSequence, uint64_t, uAssistantSequence)
XL6_WORK_RECOVERY_GET(IssuedWindow, uint64_t, uIssuedWindow)
XL6_WORK_RECOVERY_GET(ResultSaved, bool, bResultSaved)
#undef XL6_WORK_RECOVERY_GET

static inline const char* xl6WorkExecutionId(const XL6WorkRecoveryInfo* row)
{
    return row->owner ? row->value.sExecutionId : NULL;
}

/* Keep the fixed-size execution identity by value. The tool call ID
 * passed to resume or add must still match the inspected snapshot. */
static inline bool xl6WorkIdentify(const XL6WorkRecoveryInfo* row, xwork_recovery_decision* decision)
{
    if (!row->owner || !row->value.sExecutionId[0]) {
        memset(decision->sExecutionId, 0, sizeof(decision->sExecutionId));
        return false;
    }
    memcpy(decision->sExecutionId, row->value.sExecutionId, sizeof(decision->sExecutionId));
    return true;
}

static inline bool xl6WorkValidate(const xwork_recovery_snapshot* snapshot,
                                   const XL6WorkResumeOptions* options, xwork_error* issue)
{
    return xworkRecoverySnapshotValidate(snapshot, &options->value, issue);
}

#endif
