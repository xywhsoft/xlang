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

#endif
