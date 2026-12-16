#ifndef XLANG_IDE_LANGUAGE_CHECK_H
#define XLANG_IDE_LANGUAGE_CHECK_H
#include "services/toolchain.h"
#include "analysis/context.h"
#include "platform/text_file.h"
#include "analysis/text.h"
typedef struct xide_language_check xide_language_check;
typedef struct xide_language_snapshot { const char *path,*text; int version; } xide_language_snapshot;
typedef struct xide_language_analysis_options {
 int nativeBackend; void (*wake)(void*); void* user;
 int completionWireFlags;
} xide_language_analysis_options;
typedef xide_language_analysis_options xide_language_completion_options;
/* Worker-only shared disk proof reader. Validates handle/name identity,
 * timestamps, raw/post-BOM hashes and UTF-8; returns malloc-owned LF text.
 * Optional original receives malloc-owned post-BOM bytes with original EOLs.
 * Does not establish semantic/dependency freshness. */
char* xideLanguageReadDiskProof(const char* path,const xvalue* input,
 int (*cancelled)(void*),void* user,char** original,xide_model_error* error);
/* Same single verified read,transferring its malloc raw/LF buffers into a
 * decoded editor baseline. Preserves BOM/dominant EOL;worker only. */
int xideLanguageReadDiskSnapshot(const char* path,const xvalue* input,
 int (*cancelled)(void*),void* user,xide_text_file* snapshot,xide_model_error* error);
/* Immutable 64-file, 8 MiB/file, 32 MiB batch; entry must be present. Never
   writes original files. Result documents carry per-file UTF-16 diagnostics
   and versions for open files. Disk inputs are verified before publication and while the result is retained. */
xide_language_check* xideLanguageCheckStartSnapshots(xide_toolchains* cache,const char* compiler,const char* directory,const char* entry,const xide_language_snapshot* documents,size_t count,xide_model_error* error);
xide_language_check* xideLanguageCheckStartSnapshotsEx(xide_toolchains* cache,const char* compiler,const char* directory,const char* entry,const xide_language_snapshot* documents,size_t count,const xide_language_analysis_options* options,xide_model_error* error);

/* Independent cursor query over the same immutable, guarded input contract.
   UTF-16 position must identify a scalar boundary in the query overlay.
   Result is a CompletionList with whole-token textEdit, never diagnostics. */
xide_language_check* xideLanguageCheckStartCompletionSnapshots(xide_toolchains* cache,const char* compiler,const char* directory,const char* entry,const xide_language_snapshot* documents,size_t count,const char* queryPath,int line,int character,xide_model_error* error);
/* Native backend requires the standalone compiler-XRT build. The callback
   only wakes an owner, may run on the worker, and must not reenter/destroy the
   check. Its user data outlives Destroy. CLI remains an explicit oracle. */
xide_language_check* xideLanguageCheckStartCompletionSnapshotsEx(xide_toolchains* cache,const char* compiler,const char* directory,const char* entry,const xide_language_snapshot* documents,size_t count,const char* queryPath,int line,int character,const xide_language_completion_options* options,xide_model_error* error);
#ifdef XLS_COMPILER_XRT
#include "analysis/worker.h"
#include "services/semantic_token_job.h"
/* Nonblocking capture for an independent background token request. current=1
 * means a matching guarded envelope, including a source rejection with no
 * index (NULL job and no error). No source scan/validation runs on this caller.
 * The job independently retains the check; Destroy of this host is safe.
 * Keep callback data alive until the separately owned job is destroyed. */
xide_semantic_token_job* xideLanguageCheckStartTokens(xide_language_check*,const char* path,int version,
 const xide_token_legend*,const xide_token_request*,xide_token_data* previous,int* current,xide_model_error*);
int xideLanguageCheckMatchesTokenOwner(xide_language_check*,const xide_semantic_token_job*);
/* Nonblocking demand on the existing guarded-check worker. 1=ready,
 * 0=queued/running, -1=construction failed, -2=no matching current envelope.
 * While pending, getters return no value;poll after the normal wake callback.
 * No navigation work or disk validation runs on this caller. */
int xideLanguageCheckPrepareNavigation(xide_language_check* check,const char* path,
    int version,char* message,size_t capacity);
/* Definition/hover can use an already prepared immutable native point view.
 * If optional preparation declined,this queues the original background view. */
int xideLanguageCheckPreparePointNavigation(xide_language_check* check,const char* path,
    int version,char* message,size_t capacity);
/* Independent declaration demand; reuses exact point validation when ready. */
int xideLanguageCheckPrepareSymbols(xide_language_check* check,const char* path,
    int version,char* message,size_t capacity);
/* Standalone native host only. Captures immutable text references, labels and
   wire versions without copying/revalidating entire bodies or doing physical
   alias I/O on the caller. target is the entry's document key. A static check
   needs actor; cursor mode uses a dedicated foreground actor when supplied,
   retaining exact projections across queries. NULL keeps one-shot cursor
   compatibility. queryPath/position identify its query overlay.
   actor and callback data must outlive Destroy. Disk/alias checks run off-owner. */
xide_language_check* xideLanguageCheckStartRetained(xide_toolchains* cache,const char* compiler,
 const char* directory,xls_worker* actor,const xls_analysis_document* documents,size_t count,
 const char* target,const char* queryPath,int line,int character,
 const xide_language_analysis_options* options,xide_model_error* error);
/* Same retained host boundary with an independently retained native context.
   The open target must match context.entry, and directory must match the
   context's build directory. Unsupported frontend options reject before
   starting a worker. Detached input proofs retain the context as well;
   explicit package inputs never fall back to the process environment.
   NULL preserves the existing host API, including global environment guards. */
xide_language_check* xideLanguageCheckStartRetainedInContext(xls_context* context,
 xide_toolchains* cache,const char* compiler,const char* directory,xls_worker* actor,
 const xls_analysis_document* documents,size_t count,const char* target,
 const char* queryPath,int line,int character,const xide_language_analysis_options* options,
 xide_model_error* error);
/* Configured project root with an open triggering document. context.entry may
   be another overlay or an unopened disk entry; disk reads/proofs stay on the
   worker. The reply version belongs to trigger. Both open and disk entries
   use the retained actor,without inventing a disk overlay. */
xide_language_check* xideLanguageCheckStartConfigured(xls_context* context,
 xide_toolchains* cache,const char* compiler,xls_worker* actor,
 const xls_analysis_document* documents,size_t count,const char* trigger,
 const char* queryPath,int line,int character,const xide_language_analysis_options* options,
 xide_model_error* error);
/* The server supplies a pool that can run both the current check and its
 * previous input guard. The pool and wake callback data outlive the check. */
xide_language_check* xideLanguageCheckStartPooledSnapshot(xls_context* context,int configured,
 xide_toolchains* cache,const char* compiler,const char* directory,xls_worker* actor,
 const xls_analysis_document* documents,size_t count,const char* trigger,
 const xide_language_analysis_options* options,xtaskpool* adapters,xide_model_error* error);
/* Immutable context match, without disk work; caller keeps check alive. */
int xideLanguageCheckMatchesContext(const xide_language_check* check,const xls_context* context);
#include "services/semantic_reference_shard.h"
#include "services/semantic_call_graph.h"
#include "services/semantic_type_graph.h"
#include "services/semantic_rename.h"
/* Dedicated project-query capture,never completion or ordinary diagnostics.
 * A NULL keyPath captures only a shard. trigger remains an open document even
 * when context.entry is an unopened member. Uses the original checked source
 * and publication guards. NULL key with a successful capture is no symbol. */
xide_language_check* xideLanguageCheckStartReferenceCapture(xls_context* context,
 xide_toolchains* cache,const char* compiler,xls_worker* actor,
 const xls_analysis_document* documents,size_t count,const char* trigger,
 const char* keyPath,int line,int character,const xide_language_analysis_options* options,xide_model_error* error);
int xideLanguageCheckCaptureReferences(xide_language_check* check,xide_reference_shard** shard,xide_reference_key** key);
/* Explicit family-query mode. Same complete native check, detached input guard
 * and reference bank; additionally capture all declaration components once.
 * Configured keyless reference/family captures may use zero overlays and a
 * NULL trigger, preserving the real closed entry and original disk guards.
 * The graph and returned shard share one immutable source bank. Ordinary
 * reference/diagnostic/completion capture remains graph-free. No workspace
 * coverage, family fixed point, freshness or edit permission is implied. */
xide_language_check* xideLanguageCheckStartFamilyCapture(xls_context* context,
 xide_toolchains* cache,const char* compiler,xls_worker* actor,
 const xls_analysis_document* documents,size_t count,const char* trigger,
 const char* keyPath,int line,int character,const xide_language_analysis_options*,xide_model_error*);
/* READY/accepted/still guarded only. Independent reference survives check and
 * worker destruction; gate the corresponding detached guard before use. */
int xideLanguageCheckCaptureReferenceGraph(xide_language_check*,xide_reference_graph**);
/* Explicit callable projection on the guarded native check. Keyless captures
 * accept closed entries and return a graph with a shared reference bank. */
xide_language_check* xideLanguageCheckStartCallCapture(xls_context*,xide_toolchains*,
 const char* compiler,xls_worker*,const xls_analysis_document*,size_t,const char* trigger,
 const char* keyPath,int line,int character,const xide_language_analysis_options*,xide_model_error*);
int xideLanguageCheckCaptureCallGraph(xide_language_check*,xide_call_graph**);
/* Type projection uses the original checked source vector and input guard.
 * With a cursor, validity distinguishes an invalid position from no type. */
xide_language_check* xideLanguageCheckStartTypeCapture(xls_context*,xide_toolchains*,
 const char* compiler,xls_worker*,const xls_analysis_document*,size_t,const char* trigger,
 const char* path,int line,int character,const xide_language_analysis_options*,xide_model_error*);
int xideLanguageCheckCaptureTypeGraph(xide_language_check*,xide_type_graph**,size_t* item,int* positionValid);
/* Explicit rename selection on the SAME checked provider/source bank as the
 * family graph. No spelling lookup, second check or diagnostic/typing work.
 * Missing/unsupported cursor is a failed capture, never a partial candidate.
 * Target is detached; caller must also capture/validate the original guard. */
xide_language_check* xideLanguageCheckStartRenameCapture(xls_context*,xide_toolchains*,
 const char* compiler,xls_worker*,const xls_analysis_document*,size_t,const char* trigger,
 const char* path,int line,int character,const xide_language_analysis_options*,xide_model_error*);
int xideLanguageCheckCaptureRenameTarget(xide_language_check*,xide_rename_target**);
/* Native guarded source rejection only;not infrastructure/quota/cancel. */
int xideLanguageCheckReferenceSourceRejected(xide_language_check* check);
/* Read-only work snapshots for the actual successful reference capture.
 * Check counters are cumulative worker totals,not per-request full-function
 * work;navigation counts describe this capture. No JSON,hashing or I/O. */
int xideLanguageCheckReferenceWork(xide_language_check* check,xls_check_stats* work,
 xls_worker_cache_stats* sessions,xide_navigation_work* navigation);
/* Actual process-local semantic worker ID for a verified reference capture.
 * Zero when unavailable;not a source identity or a freshness proof. */
uint64_t xideLanguageCheckReferenceThread(xide_language_check* check);
#include "services/semantic_symbols.h"
typedef struct xide_declaration_capture_work {
 xls_check_stats analysis;xls_worker_cache_stats sessions;
 xide_symbol_work projection;uint64_t workerThread;
} xide_declaration_capture_work;
/* Background index input, independent of an open editor/trigger. context.entry
 * can be a disk file; zero overlays is valid. Actual overlays retain the same
 * content/identity/configuration and input publication guards. No fake entry
 * overlay, full navigation/reference table or diagnostic document copies.
 * This captures one checked entry and its real imports, not project coverage.
 * Actor/cache/callback lifetimes follow StartConfigured. */
xide_language_check* xideLanguageCheckStartDeclarationCapture(xls_context* context,
 xide_toolchains* cache,const char* compiler,xls_worker* actor,
 const xls_analysis_document* documents,size_t count,
 const xide_language_analysis_options* options,xide_model_error* error);
/* Same complete source/guard validation, but analysis is observation-only.
 * Missing/stale checked snapshots fail; caller may use an independent actor.
 * Projection lookup is readonly; an absent table is prepared privately. */
xide_language_check* xideLanguageCheckStartCachedDeclarationCapture(xls_context* context,
 xide_toolchains* cache,const char* compiler,xls_worker* actor,
 const xls_analysis_document* documents,size_t count,
 const xide_language_analysis_options* options,xide_model_error* error);
/* Native, configured diagnostic capture for a workspace entry. The entry
   may be closed. The result only contains groups for sources actually read
   by this check, including verified empty groups. No navigation projection. */
xide_language_check* xideLanguageCheckStartWorkspaceDiagnostics(xls_context* context,
 xide_toolchains* cache,const char* compiler,xls_worker* actor,
 const xls_analysis_document* documents,size_t count,
 const xide_language_analysis_options* options,xide_model_error* error);
/* READY, accepted and still guarded only. Retained immutable declarations
 * survive producer/actor destruction. Payload lifetime is not freshness;
 * index consumers also capture/revalidate the existing detached input guard
 * and gate overlay/catalog epochs before publication. Failure clears output. */
int xideLanguageCheckCaptureDeclarations(xide_language_check* check,
 xide_semantic_symbols** symbols,xide_declaration_capture_work* work);
/* Only original guarded source diagnostics; infra/quota/cancel never count. */
int xideLanguageCheckDeclarationSourceRejected(xide_language_check* check);
/* Worker-only compact document proof from a verified captured source. Reuses
 * diagnostic newline/hash/origin conventions;disk report is borrowed during
 * construction. Overlay BOM is restored for editor UTF-16/text identity. */
xvalue* xideLanguageReferenceDocument(const xide_semantic_source* source,int version,const xvalue* disk);
/* Independent native signature query. Mode/options are fixed before starting
   the adapter thread. Configured roots may be unopened; trigger stays open. */
xide_language_check* xideLanguageCheckStartSignature(xls_context* context,int configured,
 xide_toolchains* cache,const char* compiler,const char* directory,xls_worker* actor,
 const xls_analysis_document* documents,size_t count,const char* trigger,
 const char* queryPath,int line,int character,unsigned flags,
 const xide_language_analysis_options* options,xide_model_error* error);
#endif

/* Worker-only C ABI query: disk entry is allowed, open .xl overlays remain
   copied and guarded. Options are real compiler include/C-source inputs. */
typedef struct xide_language_bridge_options {
 const char* const* includes; size_t includeCount;
 const char* const* cSources; size_t cSourceCount; int shared;
 int (*cancelled)(void*); void* user;
} xide_language_bridge_options;
xide_language_check* xideLanguageBridgeRun(xide_toolchains* cache,const char* compiler,const char* directory,const char* entry,const xide_language_snapshot* documents,size_t count,const xide_language_bridge_options* options,xide_model_error* error);
/* Use the existing SDK include tree. Omit the full compiler header bundle. */
xide_language_check* xideLanguageBridgeDeclarations(xide_toolchains* cache,const char* compiler,const char* directory,const char* entry,const xide_language_snapshot* documents,size_t count,const xide_language_bridge_options* options,xide_model_error* error);
/* Transfer once: real cBridge, verified sourceFiles and optional compact
   sourceBindings/sourceBindingsValid. Caller releases the owned resource DOM. */
xvalue* xideLanguageBridgeTake(xide_language_check* check);
/* Worker-only; permanent invalidation, no compiler rerun. */
int xideLanguageBridgeGuard(xide_language_check* check,xide_model_error* error);

enum xide_check_state { XIDE_CHECK_RUNNING,XIDE_CHECK_READY,XIDE_CHECK_FAILED,XIDE_CHECK_CANCELLED };
xide_language_check* xideLanguageCheckStart(xide_toolchains* cache,const char* compiler,const char* directory,const char* path,const char* savedText,int version,xide_model_error* error);
enum xide_check_state xideLanguageCheckState(xide_language_check* check,char* message,size_t capacity);
/* Caller owns the returned XRT value. Both modes contain UTF-16 ranges and
   entry version; snapshot mode also groups diagnostics and versions per file.
   Neither mode is a project-wide multi-entry analysis. */
xvalue* xideLanguageCheckResult(xide_language_check* check);
/* Transfer a verified cursor result once. The source guard stays with check. */
xvalue* xideLanguageCheckTakeCursorResult(xide_language_check* check);
/* Same guarded batch; Location or JSON null, NULL if unavailable/invalidated. */
xvalue* xideLanguageCheckDefinition(xide_language_check* check,const char* path,int version,int line,int character);
/* Same atomic guarded lookup, with Location.xlang={schema:1,document:...}.
   Only the actual target file's verified metadata is copied; no diagnostic
   arrays, source bodies, whole report clone or filesystem access. Owned result
   outlives check/cache. Missing actual target proof fails rather than emitting
   an unverified Location. JSON null remains a valid no-definition result. */
xvalue* xideLanguageCheckDefinitionWithProof(xide_language_check* check,const char* path,int version,int line,int character);
#ifdef XLS_COMPILER_XRT
xvalue* xideLanguageCheckTypeDefinition(xide_language_check* check,const char* path,int version,int line,int character,int proof);
#endif
xvalue* xideLanguageCheckHover(xide_language_check* check,const char* path,int version,int line,int character);
xvalue* xideLanguageCheckDocumentSymbols(xide_language_check* check,const char* path,int version);
xvalue* xideLanguageCheckDocumentSymbolsForClient(xide_language_check* check,const char* path,int version,const char* uri);
xvalue* xideLanguageCheckDocumentHighlights(xide_language_check* check,const char* path,int version,int line,int character);
/* Snapshot results remain guarded by the worker until cancellation/destruction.
   Polling interval is 1 s plus sweep duration; invalidation is permanent.
   No compiler process is rerun by the guard. Saved checks have no guard. */
enum xide_guard_state { XIDE_GUARD_NONE,XIDE_GUARD_RUNNING,XIDE_GUARD_INVALID };
enum xide_guard_state xideLanguageCheckGuardState(xide_language_check* check,char* message,size_t capacity);
/* Detached immutable input proof for diagnostics retained across later checks.
   Captures only verified reports/configuration, without AST, IR, navigation,
   document text, a check worker or a compiler-cache dependency. Capture does
   no filesystem I/O; caller owns a reference. Validation is worker-only and
   reuses the exact snapshot guard rules. A cancelled validation does not
   poison the proof; an observed input failure permanently invalidates it. */
typedef struct xide_language_input_guard xide_language_input_guard;
typedef struct xide_language_proof_overlay {const char* path;const xls_text* text;} xide_language_proof_overlay;
/* Worker-only strict import of one schema1 native input proof. expected is a
 * separately established exact provider context, never decoded from this same
 * untrusted proof. Verify all files/resolver candidates and match every overlay
 * to the immutable request-time text (max64/32MiB), rejecting disk shadowing.
 * No editor access, analysis approval, request/catalog coverage or write rights.
 * Input DOM and overlay array stay stable during the call, then may be released.
 * Own full report clones/context; future Validate checks disk/resolver inputs,
 * while the host separately fences request overlays/configuration/lifecycle.
 *7MiB encoded proof,512files,8MiB/file,64MiB total; DOM/codec overhead additional. */
xide_language_input_guard* xideLanguageInputGuardImport(const xvalue*,const xls_context*,
 const xide_language_proof_overlay*,size_t,int (*cancelled)(void*),void*,xide_model_error*);
/* Worker-only all-or-none import of a complete <=7MiB proof array. expected
 * supplies independent provider contexts; out has count empty slots. Max65536
 * guards. Within THIS call only, identical complete file reports and overlay
 * leases reuse one source validation. Resolver/context rules still run for
 * every guard. Temporary memo: <=65536 entries/64MiB path-key charge, retained
 * shared DOM/text plus map/allocator internals extra. No persistent cache or
 * mutation of caller DOM. Failure releases/zeros every constructed output. */
int xideLanguageInputGuardsImport(const xvalue* array,const xls_context* const* expected,
 size_t count,const xide_language_proof_overlay*,size_t overlays,
 xide_language_input_guard** out,int (*cancelled)(void*),void*,xide_model_error*);
/* Fresh per-call memo, same complete original guards. Never reuse prior call
 * source hashes. Cancellation does not poison otherwise current proofs. */
int xideLanguageInputGuardsValidate(xide_language_input_guard* const*,size_t,
 int (*cancelled)(void*),void*,xide_model_error*);
xide_language_input_guard* xideLanguageCheckCaptureInputGuard(xide_language_check* check,xide_model_error* error);
xide_language_input_guard* xideLanguageInputGuardRetain(xide_language_input_guard* guard);
void xideLanguageInputGuardRelease(xide_language_input_guard* guard);
int xideLanguageInputGuardValidate(xide_language_input_guard* guard,int (*cancelled)(void*),void* user,xide_model_error* error);
/* Borrowed immutable actual-input file reports, not all captured overlays.
   Valid until the caller releases its reference; safe across validations. */
const xvalue* xideLanguageInputGuardFiles(const xide_language_input_guard* guard);
/* Borrowed complete immutable resolution candidates,including absent paths.
   Same lifetime as Files;no sorting,canonicalization,allocation or I/O. Native
   reverse indexing applies the existing lexical policy and owns its keys. */
const xvalue* xideLanguageInputGuardProbes(const xide_language_input_guard* guard);
#ifdef XLS_COMPILER_XRT
/* Worker-only native proof export. Own a deep-independent schema1 DOM with
 * the complete explicit context, actual file reports and resolution report,
 * including unknown future report fields. No source bodies, filesystem work,
 * freshness or host/request authority. Current explicit native guards only.
 * Default/max7MiB serialized output; DOM/codec/allocator overhead is extra.
 * Cancellation or allocation/size failure returns no partial proof. */
xvalue* xideLanguageInputGuardExport(const xide_language_input_guard*,size_t,
 int (*cancelled)(void*),void*,xide_model_error*);
#endif
/* Immutable semantic scope equality, without I/O or allocation. Distinct
   explicit contexts must not contribute to one file's merged diagnostics.
   Both default/legacy guards are equal in scope. NULL guards are invalid.
   Equality checks complete context bytes, not pointer/hash identity alone. */
int xideLanguageInputGuardSameContext(const xide_language_input_guard* left,const xide_language_input_guard* right);
/* Borrowed explicit context, also retained for native proofs imported by the
 * GUI. NULL for legacy proofs. No I/O or allocation. */
const xls_context* xideLanguageInputGuardContext(const xide_language_input_guard* guard);
/* Worker-only exact invalidation scope: actual inputs and every observed
   import candidate, including absent paths and manifests. Sorted/deduplicated
   with existing platform lexical path rules; no filesystem access. Caller
   owns the array, which outlives guard. Cancellation does not invalidate guard. */
xvalue* xideLanguageInputGuardPaths(const xide_language_input_guard* guard,int (*cancelled)(void*),void* user);
/* Same exact scope for the union of at most64 contributing entry guards. */
xvalue* xideLanguageInputGuardsPaths(const xide_language_input_guard* const* guards,size_t count,int (*cancelled)(void*),void* user);
int xideLanguageInputGuardCurrent(const xide_language_input_guard* guard);
void xideLanguageInputGuardInvalidate(xide_language_input_guard* guard);
/* Lexical inputs/candidate lookup only, without disk access. */
int xideLanguageInputGuardTouches(const xide_language_input_guard* guard,const char* path);
/* Worker-only serialized metadata plus retained immutable context bytes for
   bounded diagnostic retention; shared contexts are conservatively charged
   per guard. SIZE_MAX on failure. This is not a heap/RSS measurement. */
size_t xideLanguageInputGuardReportBytes(const xide_language_input_guard* guard);
/* Nonblocking retirement: once WorkerFinished returns true,the worker no
   longer accesses the check or its backing data. Cache must outlive the worker. */
int xideLanguageCheckWorkerFinished(xide_language_check* check);
#ifdef _WIN32
/* Windows service adapter only: borrowed thread-completion wait handle. It
   stays valid until Destroy; host can wait alongside protocol input instead
   of delaying the next cursor request by its periodic polling interval. */
void* xideLanguageCheckWorkerSignal(xide_language_check* check);
#else
/* Borrow the host event until the worker retires or Destroy returns. If the
   worker already retired,signal immediately. Results can be ready earlier. */
void xideLanguageCheckWakeOnRetirement(xide_language_check* check,xevent* event);
#endif
/* Caller frees the copied process-local package environment; NULL is unset. */
int xideLanguageCheckPackagePath(char** out,xide_model_error* error);
void xideLanguageCheckCancel(xide_language_check* check);
void xideLanguageCheckDestroy(xide_language_check* check);
#endif
