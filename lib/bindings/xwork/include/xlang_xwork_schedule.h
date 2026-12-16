#ifndef XLANG_XWORK_SCHEDULE_H
#define XLANG_XWORK_SCHEDULE_H

#include "xlang_xwork_data.h"

extern const XL6_ForeignViewDescriptorV1 xl6WorkScheduleConfigPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6WorkScheduleInfoPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6WorkScheduleClaimPolicy;

typedef struct XL6WorkScheduleText {
    const char* scheduleId;
    const char* label;
    const char* notify;
    const char* ownerSession;
    const char* agentProfile;
    const char* input;
} XL6WorkScheduleText;

typedef struct XL6WorkOccurrence {
    int64_t nextAtUs;
    bool hasOccurrence;
    bool ok;
} XL6WorkOccurrence;

typedef struct XL6WorkClaimStatus {
    int64_t nextWakeAtUs;
    bool claimed;
    bool ok;
} XL6WorkClaimStatus;

static inline void xl6WorkDropScheduleConfig(xwork_schedule_config* config) { (void)config; }

/* Call-scoped text only. The provider owns every copy that escapes. */
static inline void xl6WorkBindSchedule(xwork_schedule_config* config, const XL6WorkScheduleText* text)
{
    config->sScheduleId = text ? text->scheduleId : NULL;
    config->sLabel = text ? text->label : NULL;
    config->sNotify = text ? text->notify : NULL;
    config->sOwnerSession = text ? text->ownerSession : NULL;
    config->sAgentProfile = text ? text->agentProfile : NULL;
    config->sInput = text ? text->input : NULL;
}

static inline XL6WorkOccurrence xl6WorkNextOccurrence(xwork_schedule_config* config, int64_t after,
                                                       xwork_error* issue, const XL6WorkScheduleText* text)
{
    XL6WorkOccurrence result = {0};
    xl6WorkBindSchedule(config, text);
    result.ok = xworkScheduleNextOccurrence(config, after, &result.nextAtUs, &result.hasOccurrence, issue);
    xl6WorkBindSchedule(config, NULL);
    return result;
}

static inline bool xl6WorkRegisterSchedule(xwork_runtime* runtime, xwork_schedule_config* config,
                                           xwork_error* issue, const XL6WorkScheduleText* text)
{
    xl6WorkBindSchedule(config, text);
    bool ok = xworkRuntimeRegisterSchedule(runtime, config, issue);
    xl6WorkBindSchedule(config, NULL);
    return ok;
}

static inline bool xl6WorkReplaceSchedule(xwork_runtime* runtime, xwork_schedule_config* config,
                                           xwork_error* issue, const XL6WorkScheduleText* text)
{
    xl6WorkBindSchedule(config, text);
    bool ok = xworkRuntimeReplaceSchedule(runtime, config, issue);
    xl6WorkBindSchedule(config, NULL);
    return ok;
}

/* Stored schedule strings survive replacement but belong to the runtime.
 * Acquire before overwriting a record. Preserve its previous owner when an
 * invalid input leaves the old claim or definition untouched. */
static inline xwork_runtime* xl6WorkHoldSchedule(xwork_runtime* owner, xwork_runtime* runtime)
{
    return owner == runtime ? runtime : xworkRuntimeRef(runtime);
}

static inline void xl6WorkPublishSchedule(xwork_runtime** owner, xwork_runtime* held, bool changed, bool empty)
{
    xwork_runtime* previous = *owner;
    if (empty) *owner = NULL;
    else if (changed) *owner = held;
    if (previous && previous != *owner) xworkRuntimeRelease(previous);
    if (held != previous && held != *owner) xworkRuntimeRelease(held);
}

typedef struct XL6WorkScheduleInfo {
    xwork_schedule_info value;
    xwork_runtime* owner;
} XL6WorkScheduleInfo;

static inline void xl6WorkScheduleInfoInit(XL6WorkScheduleInfo* out)
{
    xworkScheduleInfoInit(&out->value);
    out->owner = NULL;
}

static inline void xl6WorkDropScheduleInfo(XL6WorkScheduleInfo* out) { (void)out; }

#define XL6_WORK_SCHEDULE_GET(Name, Type, Field) \
    static inline Type xl6WorkScheduleInfo##Name(const XL6WorkScheduleInfo* out) { return out->value.Field; }
XL6_WORK_SCHEDULE_GET(Size, uint32_t, uSize)
XL6_WORK_SCHEDULE_GET(AbiVersion, uint32_t, uAbiVersion)
XL6_WORK_SCHEDULE_GET(Generation, uint64_t, uGeneration)
XL6_WORK_SCHEDULE_GET(NextOccurrenceAtUs, int64_t, iNextOccurrenceAtUs)
XL6_WORK_SCHEDULE_GET(LastClaimedAtUs, int64_t, iLastClaimedAtUs)
XL6_WORK_SCHEDULE_GET(ClaimCount, uint64_t, uClaimCount)
XL6_WORK_SCHEDULE_GET(MisfireCount, uint64_t, uMisfireCount)
XL6_WORK_SCHEDULE_GET(ActiveRuns, size_t, iActiveRuns)
XL6_WORK_SCHEDULE_GET(ConfigSize, uint32_t, tConfig.uSize)
XL6_WORK_SCHEDULE_GET(ConfigAbiVersion, uint32_t, tConfig.uAbiVersion)
XL6_WORK_SCHEDULE_GET(ScheduleId, const char*, tConfig.sScheduleId)
XL6_WORK_SCHEDULE_GET(Label, const char*, tConfig.sLabel)
XL6_WORK_SCHEDULE_GET(Notify, const char*, tConfig.sNotify)
XL6_WORK_SCHEDULE_GET(OwnerSession, const char*, tConfig.sOwnerSession)
XL6_WORK_SCHEDULE_GET(AgentProfile, const char*, tConfig.sAgentProfile)
XL6_WORK_SCHEDULE_GET(Input, const char*, tConfig.sInput)
XL6_WORK_SCHEDULE_GET(OwnerAgentId, uint64_t, tConfig.uOwnerAgentId)
XL6_WORK_SCHEDULE_GET(OwnerRunId, uint64_t, tConfig.uOwnerRunId)
XL6_WORK_SCHEDULE_GET(ParentTaskId, uint64_t, tConfig.uParentTaskId)
XL6_WORK_SCHEDULE_GET(Frequency, xwork_schedule_frequency, tConfig.eFrequency)
XL6_WORK_SCHEDULE_GET(Interval, uint32_t, tConfig.uInterval)
XL6_WORK_SCHEDULE_GET(StartAtUs, int64_t, tConfig.iStartAtUs)
XL6_WORK_SCHEDULE_GET(WeekdayMask, uint8_t, tConfig.uWeekdayMask)
XL6_WORK_SCHEDULE_GET(Timezone, xwork_schedule_timezone, tConfig.eTimezone)
XL6_WORK_SCHEDULE_GET(UtcOffsetSeconds, int32_t, tConfig.iUtcOffsetSeconds)
XL6_WORK_SCHEDULE_GET(FoldPolicy, xwork_schedule_fold_policy, tConfig.eFoldPolicy)
XL6_WORK_SCHEDULE_GET(MisfirePolicy, xwork_schedule_misfire_policy, tConfig.eMisfirePolicy)
XL6_WORK_SCHEDULE_GET(MisfireGraceSeconds, uint32_t, tConfig.uMisfireGraceSeconds)
XL6_WORK_SCHEDULE_GET(MaxCatchUp, uint32_t, tConfig.uMaxCatchUp)
XL6_WORK_SCHEDULE_GET(OverlapPolicy, xwork_schedule_overlap_policy, tConfig.eOverlapPolicy)
XL6_WORK_SCHEDULE_GET(MaxConcurrentRuns, uint32_t, tConfig.uMaxConcurrentRuns)
XL6_WORK_SCHEDULE_GET(Enabled, bool, tConfig.bEnabled)
#undef XL6_WORK_SCHEDULE_GET

typedef struct XL6WorkScheduleClaim {
    xwork_schedule_claim value;
    xwork_runtime* owner;
} XL6WorkScheduleClaim;

static inline void xl6WorkScheduleClaimInit(XL6WorkScheduleClaim* out)
{
    xworkScheduleClaimInit(&out->value);
    out->owner = NULL;
}

static inline void xl6WorkDropScheduleClaim(XL6WorkScheduleClaim* out) { (void)out; }

#define XL6_WORK_SCHEDULE_GET(Name, Type, Field) \
    static inline Type xl6WorkScheduleClaim##Name(const XL6WorkScheduleClaim* out) { return out->value.Field; }
XL6_WORK_SCHEDULE_GET(Size, uint32_t, uSize)
XL6_WORK_SCHEDULE_GET(AbiVersion, uint32_t, uAbiVersion)
XL6_WORK_SCHEDULE_GET(TaskId, uint64_t, uTaskId)
XL6_WORK_SCHEDULE_GET(ScheduleGeneration, uint64_t, uScheduleGeneration)
XL6_WORK_SCHEDULE_GET(OccurrenceAtUs, int64_t, iOccurrenceAtUs)
XL6_WORK_SCHEDULE_GET(ScheduleId, const char*, sScheduleId)
XL6_WORK_SCHEDULE_GET(Label, const char*, sLabel)
XL6_WORK_SCHEDULE_GET(AgentProfile, const char*, sAgentProfile)
XL6_WORK_SCHEDULE_GET(Input, const char*, sInput)
#undef XL6_WORK_SCHEDULE_GET

static inline bool xl6WorkScheduleGetInfo(xwork_runtime* runtime, const char* id, XL6WorkScheduleInfo* out)
{
    xwork_runtime* held = xl6WorkHoldSchedule(out->owner, runtime);
    if (!held) return false;
    bool ok = xworkRuntimeScheduleGetInfo(runtime, id, &out->value);
    xl6WorkPublishSchedule(&out->owner, held, ok, false);
    return ok;
}

static inline bool xl6WorkScheduleAt(xwork_runtime* runtime, size_t index, XL6WorkScheduleInfo* out)
{
    xwork_runtime* held = xl6WorkHoldSchedule(out->owner, runtime);
    if (!held) return false;
    bool ok = xworkRuntimeScheduleAt(runtime, index, &out->value);
    xl6WorkPublishSchedule(&out->owner, held, ok, false);
    return ok;
}

static inline bool xl6WorkRestoreSchedule(xwork_runtime* runtime, const XL6WorkScheduleInfo* info, xwork_error* issue)
{
    return xworkRuntimeRestoreSchedule(runtime, &info->value, issue);
}

static inline bool xl6WorkTriggerSchedule(xwork_runtime* runtime, const char* id, int64_t now,
                                          XL6WorkScheduleClaim* out, xwork_error* issue)
{
    xwork_runtime* held = xl6WorkHoldSchedule(out->owner, runtime);
    if (!held) return false;
    bool ok = xworkRuntimeTriggerSchedule(runtime, id, now, &out->value, issue);
    xl6WorkPublishSchedule(&out->owner, held, ok, !out->value.sScheduleId);
    return ok;
}

static inline XL6WorkClaimStatus xl6WorkClaimDueSchedule(xwork_runtime* runtime, int64_t now,
                                                          XL6WorkScheduleClaim* out, xwork_error* issue)
{
    XL6WorkClaimStatus result = {0};
    xwork_runtime* held = xl6WorkHoldSchedule(out->owner, runtime);
    if (!held) return result;
    result.ok = xworkRuntimeClaimDueSchedule(runtime, now, &out->value, &result.claimed, &result.nextWakeAtUs, issue);
    xl6WorkPublishSchedule(&out->owner, held, result.claimed, !out->value.sScheduleId);
    return result;
}

#endif
