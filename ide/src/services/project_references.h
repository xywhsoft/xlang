#ifndef XIDE_PROJECT_REFERENCES_H
#define XIDE_PROJECT_REFERENCES_H
#include "services/language_check.h"
#ifdef XLS_COMPILER_XRT
#include "analysis/module_store.h"
#include "services/rename_scope.h"
#include "services/rename_plan.h"
typedef struct xide_project_references xide_project_references;
typedef struct xide_reference_query xide_reference_query;
typedef struct xide_project_reference_stats {size_t roots,captured,reused,locations,records,chargedBytes;
 size_t keyActorBuilds,keyActorHits,keyActorSessions,keyNavigationBuilds,keyNavigationHits;
 /* Available bounded lanes,submitted member jobs,peak unconsumed jobs and
  * distinct successful semantic worker IDs;not simultaneous CPU execution. */
 size_t memberWorkers,memberTasks,memberPeak,memberThreads;uint64_t thread;
 /* Actual metadata requests/cached route facts;actor totals are cumulative.
  * coveredRoots are skipped imported entries,sourceRejections are attempted
  * program roles rejected by original guarded source diagnostics. Pinned
  * coverageCacheRoots still contribute complete checked shards this query. */
 size_t ownerProbes,ownerRouteHits,ownerActorBuilds,ownerActorHits;
 size_t coveredRoots,sourceRejections,coverageCacheRoots;
 /* Whole-workspace rename collection only; unrelated scopes also complete. */
 size_t workspaceScopes,workspaceCompleted,workspaceDuplicates,workspaceGuardBytes;
 /* Candidate-only complete native checks versus unchanged guarded owners.
  * Counters are query work, not ordinary worker-history/cache mutations. */
 size_t renameRechecks,renameUnchanged,renameSources,renameReferences;
 size_t scopeValidations,encodedFrameBytes,noSymbol;
} xide_project_reference_stats;
enum xide_reference_query_state {XIDE_REFERENCES_FAILED=-1,XIDE_REFERENCES_PENDING=0,XIDE_REFERENCES_READY=1,XIDE_REFERENCES_CANCELLED=2};
/* One independent XRT actor with separate retained key/member workers;borrowed toolchain cache outlives
 * Destroy. Context membership defines ALL xlang source members,including unopened and
 * unimported files. Actual successful source vectors cover imported members;
 * those files need not be checked again as executable programs. The explicit
 * configured primary entry always keeps its program check. Nonentry binding
 * ownership uses original dependency expansion or guarded cached full facts,
 * then still performs the selected owner's full semantic/index/IR check. Derived compiler contexts preserve every semantic build
 * option;the scheduler retains membership once,not in every compiler child.
 * Up to65538 byte-budgeted LRU shards,64 shared immutable scopes,
 *128MiB known shard charge,8 queued requests. Key worker keeps at most2
 * sessions/64MiB known inputs shared with dependency owner queries;at most4 member workers split8 sessions/64MiB
 * known retained input storage in total. Optional extra-worker failure uses
 * fewer lanes. At most4 member checks are submitted before ordered capture.
 * Query-local pins can retain the previous bounded shard cache while newer
 * entries are admitted. Active AST/IR/transient work,per-kind input history
 * and caller-held result memory are extra.
 * Each worker also owns a bounded navigation projection. Charged source
 * payloads/context/encoded reports are not a process RSS/transient budget.
 * Destroy cancels/joins work;retained READY result values survive the store. */
xide_project_references* xideProjectReferencesCreate(xide_toolchains* cache,const char* compiler,xls_module_store* modules);
void xideProjectReferencesDestroy(xide_project_references* store);
/* Owner excludes submissions. Nonblocking coordinator and all child actor
 * quiescence, including cleanup; absent optional service is quiet. */
int xideProjectReferencesIdle(xide_project_references* store);
/* Captures immutable text references and bounded labels only;no caller disk
 * reads or compiler work. Source/config freshness is rechecked on the actor.
 * Caller still gates the result on current input/catalog/publication epochs.
 * No partial successful result on uncovered source errors,quota failure or
 * cancellation. Only original guarded source rejection may wait for a later
 * checked importer;infrastructure/quota/admission failures remain failures.
 * Reference result JSON is bounded to7MiB before the shared8MiB RPC framer;
 * the remainder covers the bounded request ID and protocol envelope. */
xide_reference_query* xideProjectReferencesSubmit(xide_project_references* store,xls_context* context,
 const xls_analysis_document* documents,size_t count,const char* trigger,
 const char* path,int line,int character,int includeDeclaration);
/* Optional negotiated Location.xlang {schema:1,document:...},using the same
 * document proof as guarded definitions. Zero preserves standard locations. */
xide_reference_query* xideProjectReferencesSubmitWithProof(xide_project_references* store,xls_context* context,
 const xls_analysis_document* documents,size_t count,const char* trigger,
 const char* path,int line,int character,int includeDeclaration,int inputProof);
/* Read-only full-workspace references for the original native semantic key.
 * Preserve overload/binding identity;do not apply rename-family/edit policy.
 * Derive all catalog roles plus unowned open files;NULL catalog supports
 * standalone context. Capture immutable inputs without disk/body work. A
 * closed cursor uses trigger=NULL and may coexist with other open overlays.
 * Resolve the cursor once, reuse checked shards across ALL scopes, merge by
 * complete source proofs and honor includeDeclaration. Unknown cursor returns
 * guarded empty locations. Whole JSON-RPC framing and final source/routing/
 * catalog validation run on the existing coordinator. Existing native scope,
 * shard/proof/overlay/queue budgets apply. Caller fences request/input/config
 * publication epochs. Transfers one malloc frame,not edit authority. */
xide_reference_query* xideProjectReferencesSubmitFramed(xide_project_references* store,
 xide_analysis_catalog* catalog,xls_context* selected,const xls_analysis_document* documents,
 size_t count,const char* trigger,const char* path,int line,int character,
 int includeDeclaration,int inputProof,const xvalue* requestId);
char* xideProjectReferencesTakeFrame(xide_reference_query*,size_t*);
int xideProjectReferencesErrorCode(xide_reference_query*);
/* Both operations use the checked cursor's configured context. Preparation
 * yields zero or one CallHierarchyItem and an independently owned exact key.
 * Follow-up requests consume that key in the current catalog and overlays.
 * The result uses the normal query lifecycle and standard LSP call records. */
xide_reference_query* xideProjectCallsPrepare(xide_project_references*,xide_analysis_catalog*,
 xls_context* selected,const xls_analysis_document*,size_t,const char* trigger,const char* path,int line,int character);
xide_reference_key* xideProjectCallsRetainKey(xide_reference_query*);
xide_reference_query* xideProjectCallsQuery(xide_project_references*,xide_analysis_catalog*,
 xls_context* selected,const xls_analysis_document*,size_t,const char* trigger,const char* origin,
 xide_reference_key*,int incoming);
/* Production wire path. JSON encoding and final proof validation stay on the
 * reference worker. Take the same owned frame as an ordinary reference query. */
xide_reference_query* xideProjectCallsPrepareFramed(xide_project_references*,xide_analysis_catalog*,
 xls_context* selected,const xls_analysis_document*,size_t,const char* trigger,const char* path,
 int line,int character,const xvalue* requestId);
xide_reference_query* xideProjectCallsExpandFramed(xide_project_references*,xide_analysis_catalog*,
 xls_context* selected,const xls_analysis_document*,size_t,const char* trigger,const char* origin,
 const char* path,const xide_call_identity*,int incoming,const xvalue* requestId);
xide_reference_query* xideProjectTypesPrepareFramed(xide_project_references*,xide_analysis_catalog*,
 xls_context* selected,const xls_analysis_document*,size_t,const char* trigger,const char* path,
 int line,int character,const xvalue* requestId);
xide_reference_query* xideProjectTypesExpandFramed(xide_project_references*,xide_analysis_catalog*,
 xls_context* selected,const xls_analysis_document*,size_t,const char* trigger,const char* origin,
 const char* path,const xide_type_identity*,int subtypes,const xvalue* requestId);
/* Collect the supplied immutable declaration key in one exact configured
 * scope, including scopes that do not own/import the original query document.
 * Reuse the same complete member scheduler, checked shards and final guards.
 * Every returned occurrence and the declaration must be explicitly configured
 * in the whole rename membership; otherwise fail without partial locations.
 * Always include declarations and guarded source proofs. The host must query
 * EVERY ScopeAt, retain/gate configuration/input epochs and prove all
 * families/conflicts/post-edit bindings before editing. Returned ranges are
 * exact identifiers within the already-bound original native occurrences. This
 * operation alone is neither a rename plan nor an edit authorization. */
xide_reference_query* xideProjectReferencesSubmitRenameScope(xide_project_references*,
 xls_context*,xide_rename_scope*,xide_rename_target*,const xls_analysis_document*,
 size_t count,const char* trigger);
/* Traverse every configured scope on the existing reference actor and workers.
 * Merge sorted native rows, verify one compatible complete proof per file,
 * and revalidate ALL contributing guards after the last scope, including those
 * with zero occurrences. Any failure rejects the complete result. Known merged
 * row/path/key/serialized-proof charge32MiB, retained serialized guard/context
 * charge128MiB, final wire7MiB. Active child work, DOM internals, allocator cost,
 * scope/target/inputs and existing caches are additional. Caller still gates
 * input/configuration/publication epochs. Returned identifier ranges are not
 * family/conflict/writability/transaction proof or edit authorization. */
xide_reference_query* xideProjectReferencesSubmitRenameWorkspace(xide_project_references*,
 xide_rename_scope*,xide_rename_target*,const xls_analysis_document*,size_t count,
 const char* trigger);
/* Check/cache provider declaration graphs in every configured scope and batch
 * compose the original native components by exact source declaration identity.
 * READY has no Location array; use RetainFamily for detached member keys.
 * All returned members must be explicit .xl members of this scope snapshot.
 * Complete source guards are revalidated after all scopes, including scopes
 * with no target relations. This is observed native family closure only:
 * generic-origin coverage, writability/foreign policy, occurrence collection,
 * conflicts/post-edit bindings and versioned edits are still separate gates. */
xide_reference_query* xideProjectReferencesSubmitFamilyWorkspace(xide_project_references*,
 xide_rename_scope*,xide_rename_target*,const xls_analysis_document*,size_t,const char* trigger);
xide_reference_family* xideProjectReferencesRetainFamily(xide_reference_query*);
/* Same all-scope native family closure, additionally collect all family IDENT
 * occurrences/declarations from its guarded provider shards. Sort/deduplicate
 * the combined rows once, require compatible complete per-file proofs and
 * explicit membership, and verify every member declaration is present.
 * READY supplies both guarded Location rows and an independently retained
 * family. All guards are checked after row/wire construction. No per-member
 * source rechecking/analysis. Still not conflicts, full generic coverage,
 * OS writability, binding preservation or permission to apply an edit. */
xide_reference_query* xideProjectReferencesSubmitFamilyReferences(xide_project_references*,
 xide_rename_scope*,xide_rename_target*,const xls_analysis_document*,size_t,const char* trigger);
/* Same guarded family/reference collection plus a detached byte-exact draft.
 * Recheck each affected native provider with its exact context and complete
 * hypothetical source bank; compare ALL captured source-bound references.
 * Unchanged providers reuse original facts only under complete source/config/
 * resolution guards and the independent no-missed-plan-file comparison.
 * Revalidate every guard after checking, including zero-target scopes.
 * Full generic/unbound/foreign coverage, physical write policy and client
 * epoch/transaction gates remain necessary before editing/advertising rename. */
/* A captured native target/scope also permits zero open documents and a NULL
 * trigger; no synthetic overlay/editor version is created for a closed file. */
xide_reference_query* xideProjectReferencesSubmitRenamePlan(xide_project_references*,
 xide_rename_scope*,xide_rename_target*,const xls_analysis_document*,size_t,const char* trigger,xstrview newName);
/* Open-document cursor entry into that same complete plan pipeline. Selected
 * context must be an exact ScopeAt and explicitly own path. Resolve the real
 * checked importer, capture the native target and provider graph once, then
 * run every scope/family/reference/hypothetical-check gate on the coordinator.
 * No caller I/O/compiler work, nested submission to its own queue or name
 * search. All original limits/cancellation/epoch obligations still apply. */
xide_reference_query* xideProjectReferencesSubmitRenameAt(xide_project_references*,
 xide_rename_scope*,xls_context* selected,const xls_analysis_document*,size_t,
 const char* trigger,const char* path,int line,int character,xstrview newName);
/* Preparation checks only the exact selected provider/local declaration
 * component and explicit source membership, with no new name, workspace walk
 * or hypothetical source check. It is not permission to apply an edit. Retain
 * all positive/negative owner routing captures and original provider guards;
 * caller must validate again after framing and gate input/config epochs.
 * Existing bounded native source/component storage and a128MiB known retained
 * preparation charge apply; opaque capture/cache/allocator internals are extra.
 * Unsupported/absent cursors fail rather than guessing a lexical word. */
xide_reference_query* xideProjectReferencesSubmitPrepareRenameAt(xide_project_references*,
 xide_rename_scope*,xls_context* selected,const xls_analysis_document*,size_t,
 const char* trigger,const char* path,int line,int character);
xide_rename_target* xideProjectReferencesRetainPreparedRenameTarget(xide_reference_query*);
int xideProjectReferencesPrepareRenameValidate(xide_reference_query*,
 int (*cancelled)(void*),void*,xide_model_error*);
xide_rename_plan* xideProjectReferencesRetainRenamePlan(xide_reference_query*);
/* Worker-only full candidate envelope: schema1,workspaceEdit,inputGuards,
 * scopeCount. Export EVERY contributing guard, including zero-target scopes,
 * then revalidate all originals after final encoding. Exact unknown report
 * fields and explicit contexts survive. Default/max7MiB aggregate wire limit;
 * DOM/codec/allocator and the retained query/plan are additional memory.
 * Caller keeps query alive and excludes Take/Destroy during the call. The
 * owned result survives all original owners. No transport/request binding,
 * client overlay/configuration freshness, consent or write permission. */
xvalue* xideProjectReferencesRenameResult(xide_reference_query*,size_t,
 int (*cancelled)(void*),void*,xide_model_error*);
/* Worker-only final publication sweep after a surrounding response is framed.
 * Same complete original guard set, without a second DOM export/encoding. */
int xideProjectReferencesRenameValidate(xide_reference_query*,
 int (*cancelled)(void*),void*,xide_model_error*);
enum xide_reference_query_state xideProjectReferencesResult(xide_reference_query* query,
 const xvalue** locations,xide_project_reference_stats* stats,char* error,size_t capacity);
xvalue* xideProjectReferencesTake(xide_reference_query* query);
int xideProjectReferencesSetWake(xide_reference_query* query,void (*wake)(void*),void* user);
void xideProjectReferencesCancel(xide_reference_query* query);
void xideProjectReferencesQueryDestroy(xide_reference_query* query);
#endif
#endif
