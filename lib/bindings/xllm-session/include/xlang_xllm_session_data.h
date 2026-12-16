#ifndef XLANG_XLLM_SESSION_DATA_H
#define XLANG_XLLM_SESSION_DATA_H

#include "xlang_xllm_session.h"
#include <__xl_runtime/xl6_foreign_view.h>
#include <string.h>

extern const XL6_ForeignViewDescriptorV1 xl6SessionPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6SessionConfigPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6SessionBudgetPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6SessionStatsPolicy;

/* Fresh in-place records contain no owned strings. */
static inline void xl6SessionConfigRollback(xllm_session_config* value) { (void)value; }
static inline void xl6SessionBudgetRollback(xllm_session_budget* value) { (void)value; }
static inline void xl6SessionStatsRollback(xllm_session_stats* value) { (void)value; }
static inline void xl6SessionStatsInit(xllm_session_stats* value) { memset(value, 0, sizeof(*value)); }

bool xl6SessionStyleCopy(xllm_session_config*, xstrview);
bool xl6SessionPathCopy(xllm_session_config*, xstrview);
void xl6SessionClearStyle(xllm_session_config*);
void xl6SessionClearPath(xllm_session_config*);
bool xl6SessionConfigFromProfile(xllm_session_config*, const xllm_model_profile*, xllm_error*);
int xl6SessionCopyConfig(const xllm_session*, xllm_session_config*, bool*);

static inline int xl6SessionOpen(xllm_error* error, const xllm_session_config* config, xllm_session** output)
{
    *output = xllmSessionCreate(config, error);
    return 0;
}

static inline int xl6SessionOpenForProfile(const xllm_model_profile* profile, xllm_error* error,
                                           const xllm_session_config* overrides, xllm_session** output)
{
    *output = xllmSessionCreateForProfile(overrides, profile, error);
    return 0;
}

static inline bool xl6SessionApplyProfile(xllm_session* session, const xllm_model_profile* profile,
                                          xllm_error* error, const xllm_session_config* overrides)
{
    return xllmSessionApplyProfile(session, overrides, profile, error);
}

#define xl6SessionConfigFromBuiltin xl6SessionConfigFromProfile
#define xl6SessionOpenForBuiltin xl6SessionOpenForProfile
#define xl6SessionApplyBuiltin xl6SessionApplyProfile

static inline int xl6SessionFork(const xllm_session* session, xllm_error* issue, xllm_session** output)
{
    *output = xllmSessionFork(session, issue);
    return 0;
}

static inline int xl6SessionForkAt(const xllm_session* session, uint64_t through, xllm_error* issue, xllm_session** output)
{
    *output = xllmSessionForkAt(session, through, issue);
    return 0;
}

static inline int xl6SessionTail(const xllm_session* session, xllm_session_tail* output)
{
    return xllmSessionGetTail(session, output);
}

/* Project each borrowed field in one admitted call. No entry or child
 * pointer survives a subsequent mutation. Reuse the model's child readers. */
#include "xlang_xllm_data.h"

static inline bool xl6SessionEntry(const xllm_session* session, size_t index,
                                   xllm_session_entry_view* entry, bool required)
{
    entry->iSize = sizeof(*entry);
    if (xllmSessionEntryAt(session, index, entry)) return true;
    if (required) xrtSetErrorKind(index < xllmSessionEntryCount(session) ? XERR_STATE : XERR_RANGE);
    return false;
}

static inline bool xl6SessionHasEntry(const xllm_session* session, size_t index)
{
    xllm_session_entry_view entry;
    return xl6SessionEntry(session, index, &entry, false);
}

#define XL6_SESSION_ENTRY(name, member, type)                                           \
    static inline int name(const xllm_session* session, size_t index, type* output)     \
    {                                                                                  \
        xllm_session_entry_view entry;                                                 \
        if (!xl6SessionEntry(session, index, &entry, true)) return 0;                  \
        *output = entry.member;                                                        \
        return 1;                                                                      \
    }

XL6_SESSION_ENTRY(xl6SessionSequenceAt, uSequence, uint64_t)
XL6_SESSION_ENTRY(xl6SessionTurnAt, uTurn, uint64_t)
XL6_SESSION_ENTRY(xl6SessionFlagsAt, uFlags, unsigned int)
XL6_SESSION_ENTRY(xl6SessionEntryRoleAt, pMessage->eRole, unsigned int)
XL6_SESSION_ENTRY(xl6SessionEntryContentAt, pMessage->sContent, const char*)
XL6_SESSION_ENTRY(xl6SessionEntryReasoningAt, pMessage->sReasoningContent, const char*)
XL6_SESSION_ENTRY(xl6SessionEntryToolCallIdAt, pMessage->sToolCallId, const char*)
XL6_SESSION_ENTRY(xl6SessionEntryNativeJsonAt, pMessage->sNative, const char*)
XL6_SESSION_ENTRY(xl6SessionEntryPartCountAt, pMessage->iPartCount, size_t)
XL6_SESSION_ENTRY(xl6SessionEntryToolCallCountAt, pMessage->iToolCallCount, size_t)
XL6_SESSION_ENTRY(xl6SessionEntryPartCapacityAt, pMessage->iPartCap, size_t)
XL6_SESSION_ENTRY(xl6SessionEntryToolCallCapacityAt, pMessage->iToolCallCap, size_t)

#undef XL6_SESSION_ENTRY

#define XL6_SESSION_CHILD(name, read, type)                                      \
    static inline int name(const xllm_session* session, size_t index, size_t child,   \
                           type* output)                                             \
    {                                                                                \
        xllm_session_entry_view entry;                                               \
        return xl6SessionEntry(session, index, &entry, true) &&                       \
               read(entry.pMessage, child, output);                                   \
    }

XL6_SESSION_CHILD(xl6SessionEntryPartKindAt, xl6XllmPartKindAt, unsigned int)
XL6_SESSION_CHILD(xl6SessionEntryPartDataAt, xl6XllmPartDataAt, xbytesview)
XL6_SESSION_CHILD(xl6SessionEntryPartTextAt, xl6XllmPartTextAt, const char*)
XL6_SESSION_CHILD(xl6SessionEntryPartNativeTypeAt, xl6XllmPartNativeTypeAt, const char*)
XL6_SESSION_CHILD(xl6SessionEntryPartMediaTypeAt, xl6XllmPartMediaTypeAt, const char*)
XL6_SESSION_CHILD(xl6SessionEntryPartSourceUrlAt, xl6XllmPartSourceUrlAt, const char*)
XL6_SESSION_CHILD(xl6SessionEntryPartDetailAt, xl6XllmPartDetailAt, const char*)
XL6_SESSION_CHILD(xl6SessionEntryToolIdAt, xl6XllmToolIdAt, const char*)
XL6_SESSION_CHILD(xl6SessionEntryToolNameAt, xl6XllmToolNameAt, const char*)
XL6_SESSION_CHILD(xl6SessionEntryToolArgumentsAt, xl6XllmToolArgumentsAt, const char*)

#undef XL6_SESSION_CHILD

static inline size_t xl6SessionReadFileCount(const xllm_session* session)
{
    xllm_file_ledger ledger;
    return xllmSessionGetFileLedger(session, &ledger) ? ledger.iReadFileCount : 0;
}

static inline size_t xl6SessionModifiedFileCount(const xllm_session* session)
{
    xllm_file_ledger ledger;
    return xllmSessionGetFileLedger(session, &ledger) ? ledger.iModifiedFileCount : 0;
}

static inline int xl6SessionReadFileAt(const xllm_session* session, size_t index, const char** output)
{
    xllm_file_ledger ledger;
    if (!xllmSessionGetFileLedger(session, &ledger) || !xl6XllmIndex(index, ledger.iReadFileCount)) return 0;
    *output = ledger.psReadFiles[index];
    return 1;
}

static inline int xl6SessionModifiedFileAt(const xllm_session* session, size_t index, const char** output)
{
    xllm_file_ledger ledger;
    if (!xllmSessionGetFileLedger(session, &ledger) || !xl6XllmIndex(index, ledger.iModifiedFileCount)) return 0;
    *output = ledger.psModifiedFiles[index];
    return 1;
}

static inline bool xl6SessionHasPending(const xllm_session* session, size_t index)
{
    xllm_pending_tool_call call;
    return xllmSessionPendingToolCallAt(session, index, &call);
}

#define XL6_SESSION_PENDING(name, member, type)                                         \
    static inline int name(const xllm_session* session, size_t index, type* output)     \
    {                                                                                  \
        xllm_pending_tool_call call;                                                   \
        if (!xllmSessionPendingToolCallAt(session, index, &call)) {                     \
            xrtSetErrorKind(XERR_RANGE);                                               \
            return 0;                                                                  \
        }                                                                              \
        *output = call.member;                                                         \
        return 1;                                                                      \
    }

XL6_SESSION_PENDING(xl6SessionPendingTurnAt, uTurn, uint64_t)
XL6_SESSION_PENDING(xl6SessionPendingIdAt, sId, const char*)
XL6_SESSION_PENDING(xl6SessionPendingNameAt, sName, const char*)
XL6_SESSION_PENDING(xl6SessionPendingArgumentsAt, sArgumentsJson, const char*)

#undef XL6_SESSION_PENDING

#define XL6_SESSION_SUMMARY(name, member, type)                                      \
    static inline type name(const xllm_session* session)                             \
    {                                                                                \
        xllm_session_summary summary;                                                 \
        return xllmSessionGetSummary(session, &summary) ? summary.member : 0;          \
    }

XL6_SESSION_SUMMARY(xl6SessionSummaryText, sText, const char*)
XL6_SESSION_SUMMARY(xl6SessionSummaryThrough, uThroughSequence, uint64_t)
XL6_SESSION_SUMMARY(xl6SessionSummaryGeneration, uGeneration, unsigned int)
XL6_SESSION_SUMMARY(xl6SessionSummaryPrompt, uPromptTokensAtBirth, uint64_t)
XL6_SESSION_SUMMARY(xl6SessionSummaryOutput, uOutputTokensAtBirth, uint64_t)

#undef XL6_SESSION_SUMMARY

#endif
