#ifndef XLANG_ANALYSIS_FRONTEND_INPUT_USAGE_H
#define XLANG_ANALYSIS_FRONTEND_INPUT_USAGE_H
#include <stddef.h>
#include <stdint.h>
struct XL6_SourceOverlay;
struct XL6_SourceOverlayItem;
struct XL6_SourceReport;
struct XL6_SourceReportItem;
/* Same-thread observation of the original frontend's overlay lookups. Bind
 * only after construction; no source text, path policy, allocation or I/O.
 * A result may use the mask only while the entire overlay membership,
 * identities and paths are unchanged. Disk/probe/environment validation is
 * still mandatory. Failed lookups caused by resources make usage unknown. */
typedef struct xls_input_usage_scope {
    struct xls_input_usage_scope* previous;
    const struct XL6_SourceOverlay* overlay;
    uint64_t used;
    size_t count,manifestRead;
    int bound,failed,manifestTracked;
} xls_input_usage_scope;
void xlsFrontendInputUsageBegin(xls_input_usage_scope* scope);
void xlsFrontendInputUsageBind(const struct XL6_SourceOverlay* overlay,size_t count);
void xlsFrontendInputUsageRead(const struct XL6_SourceOverlay* overlay,size_t index);
/* Returns zero, preserving the original matcher's failure behavior. */
int xlsFrontendInputUsageFailure(const struct XL6_SourceOverlay* overlay);
/* Validation of an older/other result must not poison this query's proof. */
void xlsFrontendInputUsageReportFailure(const struct XL6_SourceReport* report);
/* An explicit .xl file probed by the package resolver must use the same
 * snapshot as source parsing. Only this check's own report may borrow it. */
int xlsFrontendManifestSourceLookup(const struct XL6_SourceReport* report,const char* path,
                                   const struct XL6_SourceOverlayItem** item);
/* The shared manifest loader does one synchronous snapshot read per parse.
 * Record acceptance against that exact row before finalizing input roles. */
void xlsFrontendManifestRead(const struct XL6_SourceReport* report,const struct XL6_SourceReportItem* item);
void xlsFrontendManifestAccepted(struct XL6_SourceReport* report);
void xlsFrontendFinishInputRoles(struct XL6_SourceReport* report);
int xlsFrontendInputUsageEnd(xls_input_usage_scope* scope,uint64_t* used);
#endif
