#ifndef XLANG_XWORK_RECOVERY_H
#define XLANG_XWORK_RECOVERY_H

#include "xlang_xwork_agent.h"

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
#undef XL6_WORK_RECOVERY_GET

#endif
