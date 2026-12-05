#ifndef XLANG_ANALYSIS_FRONTEND_SEM_H
#define XLANG_ANALYSIS_FRONTEND_SEM_H
#include "analysis/text.h"
#include "src/ast/xl6_ast.h"
#include "src/diag/xl6_diag.h"
#include "src/compile/xl6_source_report.h"
#include "analysis/ast_storage.h"
#include "analysis/ast_intern.h"
#include "analysis/frontend_symbols.h"
struct XL6_CompletionQuery;
struct xls_frontend_overlay_views;
typedef struct xls_sem_memo xls_sem_memo;
/* Finalized same-result association is mandatory. With no prior memo this
 * admits capture only. With a prior memo,prove exact shared input unit and
 * final output/type environment;opaque owner addresses alone prove nothing. */
int xlsFrontendSemMemoIndexEquivalent(const xls_sem_memo*,const XL6_AstNode*,
    const xls_sem_memo*,const XL6_AstNode*,size_t,size_t*);
/* The collector must still compare each canonical type input. */
int xlsFrontendSemMemoIndexShifted(const xls_sem_memo*,const XL6_AstNode*,
    const xls_sem_memo*,const XL6_AstNode*,size_t);
/* A composed check can keep a function at its owner's immutable coordinates.
 * Index consumers place the lexical facts at this check's byte offset. */
int xlsFrontendSemMemoHasOffsetViews(const xls_sem_memo*);
int64_t xlsFrontendSemMemoByteOffset(const xls_sem_memo*,const XL6_AstNode*,size_t slot);
int xlsFrontendSemMemoLineOffset(const xls_sem_memo*,const XL6_AstNode*,size_t slot);
int xlsFrontendSemMemoHasLineOffsets(const xls_sem_memo*);
XL6_AstNode* xlsFrontendSemMemoAbsoluteAst(const xls_sem_memo*,const XL6_AstNode*);
/* Exact non-coordinate AST identity for private raw IR fragments. Native
 * process-local sparse scalar batches;ordinary semantic key bytes unchanged.
 * Completion-source provenance is unsupported and declines caching. */
typedef enum xls_ir_key_mode {
    XLS_IR_KEY_EXACT,XLS_IR_KEY_MODULE,XLS_IR_KEY_FUNCTION,XLS_IR_KEY_ENVIRONMENT
} xls_ir_key_mode;
/* Lexical function regions and proven local declarations are relative;
 * fact-type trees and global/unproven symbols stay exact.
 * Environment mode ignores lexical regions unused by original type lookup.
 * Invalid/nonlocal function regions decline this optional cache key. */
int xlsFrontendIrAstKey(xstrbuf* key,const XL6_AstNode* node,xls_ir_key_mode mode);
int xlsFrontendIrAstKeySymbols(xstrbuf* key,const XL6_AstNode* node,const xls_lexical_symbols* symbols);
struct xls_entity_view;
/* Normalize only proven named symbol identities. Every unsupported scalar,
 * type,ABI and fact subtree remains exact;local/global/native domains differ.
 * Caller must separately prove equal entity store/domain before key reuse. */
int xlsFrontendIrAstKeyEntities(xstrbuf* key,const XL6_AstNode* node,
    const xls_lexical_symbols* symbols,const struct xls_entity_view* entities);
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
struct xls_typed_module;
struct xls_typed_input_identity;
struct xls_sem_work;
/* Records the actual canonical-key entity projections,including misses.
 * Observer must not mutate the input/view or reenter the encoder. */
typedef void (*xls_ir_key_entity_observer)(void*,XL6_SymbolId,uint64_t);
int xlsFrontendIrAstKeyEntitiesObserved(xstrbuf*,const XL6_AstNode*,
    const xls_lexical_symbols*,const struct xls_entity_view*,
    xls_ir_key_entity_observer,void*);
/* Reports each nonzero dependency at least once, including failed lookups.
 * The key still contains the result of every projection. */
int xlsFrontendIrAstKeyEntityDependencies(xstrbuf*,const XL6_AstNode*,
    const xls_lexical_symbols*,const struct xls_entity_view*,
    xls_ir_key_entity_observer,void*);
/* Opt-in exact final typed-output receipts AFTER every original native phase.
 * The local quota only shrinks the existing aggregate semantic memo quota.
 * Failure/OOM/budget decline never changes source diagnostics or checking. */
int xlsFrontendSemCheckMemoFinal(XL6_AstNode*,XL6_DiagList*,const char*,int,
    const char*,const XL6_SourceReport*,const XL6_SourceReport*,
    const xls_sem_memo*,xls_sem_memo**,struct xls_sem_work*,size_t);
/* Only the current validated check may bind its finalized tree to an immutable
 * typed owner. Bind exclusively before publishing the memo;subsequent
 * access is readonly. Binding is one-time;tokens retain no AST/memo/check. Neither
 * root addresses nor these identities replace input freshness validation. */
int xlsFrontendSemMemoBindIrInput(xls_sem_memo*,const struct xls_typed_module*);
struct xls_typed_input_identity* xlsFrontendSemMemoIrIdentity(
    const xls_sem_memo*,const struct xls_typed_module*,size_t);
typedef struct xls_sem_final_work {
    uint64_t contexts,contextHits,contextBytes,typeReused,planReused,declined;
    uint64_t predictionNodes,validatedNodes,replayedNodes;
} xls_sem_final_work;
typedef struct xls_sem_final_control {struct xls_sem_final_control* previous;size_t bytes;} xls_sem_final_control;
/* Exact whole final-type environment plus the existing native final-output
 * receipt. Ordinary original C-owned validation and complete IR verification
 * still run. Zero allowance preserves both original annotation walks. */
void xlsFrontendSemFinalBegin(xls_sem_final_control*,size_t bytes);
void xlsFrontendSemFinalEnd(xls_sem_final_control*);
xls_sem_final_work xlsFrontendSemMemoFinalWork(const xls_sem_memo*);
struct xls_semantic_check;
xls_sem_final_work xlsSemanticCheckFinalWork(const struct xls_semantic_check*);
typedef struct xls_sem_native_control {struct xls_sem_native_control* previous;size_t bytes;} xls_sem_native_control;
typedef struct xls_sem_native_work {uint64_t retained,owners,reused,retries,readonlyDeclined;size_t bytes;uint64_t relocated;} xls_sem_native_work;
void xlsFrontendSemNativeBegin(xls_sem_native_control*,size_t bytes);
void xlsFrontendSemNativeEnd(xls_sem_native_control*);
size_t xlsFrontendSemNativeBudget(void);
/* Construction-only owner binding;no check/report/old module retention. */
void xlsFrontendSemMemoBindFunctions(xls_sem_memo*,struct xls_typed_module*);
struct xls_typed_module* xlsFrontendSemMemoTakeModule(xls_sem_memo*,XL6_AstNode*);
void xlsFrontendSemMemoDetachNative(xls_sem_memo*,XL6_AstNode*);
xls_sem_native_work xlsFrontendSemMemoNativeWork(const xls_sem_memo*);
xls_sem_native_work xlsSemanticCheckNativeWork(const struct xls_semantic_check*);
typedef struct xls_sem_geometry_control {struct xls_sem_geometry_control* previous;size_t bytes;} xls_sem_geometry_control;
typedef struct xls_sem_geometry_work {uint64_t captured,reused,mapped,declined;size_t bytes;} xls_sem_geometry_work;
/* Optional immutable coordinates collected by the existing module-key walk.
 * Coordinate correspondence additionally requires the COMPLETE current
 * semantic environment key. No old AST/source/report is retained. Limits only
 * shrink the8MiB snapshot allowance;zero uses the original coordinate rules.
 * Counters describe the returned memo,not discarded attempts or total work. */
void xlsFrontendSemGeometryBegin(xls_sem_geometry_control*,size_t bytes);
void xlsFrontendSemGeometryEnd(xls_sem_geometry_control*);
xls_sem_geometry_work xlsFrontendSemMemoGeometryWork(const xls_sem_memo*);
xls_sem_geometry_work xlsSemanticCheckGeometryWork(const struct xls_semantic_check*);
#endif
typedef struct xls_sem_storage_work { uint64_t nodes,pages,chargedBytes,heapFallbacks; } xls_sem_storage_work;
typedef struct xls_sem_storage_control {
    struct xls_sem_storage_control* previous;size_t budget;xls_sem_storage_work work;
} xls_sem_storage_control;
void xlsFrontendSemStorageBegin(xls_sem_storage_control* control,size_t bytes);
void xlsFrontendSemStorageEnd(xls_sem_storage_control* control,xls_sem_storage_work* work);
size_t xlsFrontendSemStorageBudget(void);
typedef struct xls_sem_tail xls_sem_tail;
/* Actual raw compiler-copy omission,distinct from deferred semantic facts.
 * Failed attempts count discarded copies separately. Known retained raw
 * metadata has its own32MiB local quota;construction/environment/allocators
 * and process RSS are separate. Full AST demand reruns the original query. */
struct xls_semantic_completion;
typedef struct xls_raw_native_work {
    uint64_t registered,deferred,restored,retries,fullMaterialized,astFailures;
    uint64_t discardedFunctions,discardedCopyNodes;
    size_t capturedUnitBytes,memoBytes;
} xls_raw_native_work;
xls_raw_native_work xlsSemanticCompletionRawBodyWork(const struct xls_semantic_completion*);
struct xls_signature_help;
xls_raw_native_work xlsSignatureRawBodyWork(const struct xls_signature_help*);
size_t xlsFrontendSemRawMemoBytes(const struct xls_sem_memo*);

typedef struct xls_sem_tail_work {
    uint64_t deferred,materialized,retainedBytes;
    uint64_t bodyFunctions,bodyMaterialized,bodyBytes,bodyFailures,bodyRetries;
} xls_sem_tail_work;
/* Completion/signature replies consume validated immutable function facts,
 * not their expanded body ASTs or final IR annotations. A private result may
 * retain independent unit/coordinate views and its exact type registry, then
 * materialize all bodies and the original passes before exposing its AST.
 * The two local quotas are registry<=8MiB and body views/jobs<=64MiB; neither
 * bounds the full model, temporary allocation, AST storage, or process RSS.
 * Ordinary/fresh checking remains eager. */
/* Returns zero on a temporary body materialization allocation failure. No
 * incomplete AST is exposed; query facts remain valid and a caller may retry. */
int xlsFrontendSemTailMaterialize(xls_sem_tail* tail);
void xlsFrontendSemTailDestroy(xls_sem_tail* tail);
xls_sem_tail_work xlsFrontendSemTailWork(const xls_sem_tail* tail);
typedef struct xls_sem_tail_control { struct xls_sem_tail_control* previous;size_t bytes; } xls_sem_tail_control;
void xlsFrontendSemTailBegin(xls_sem_tail_control* control,size_t bytes);
void xlsFrontendSemTailEnd(xls_sem_tail_control* control);

typedef struct xls_sem_body_control {struct xls_sem_body_control* previous;size_t bytes;} xls_sem_body_control;
/* Optional immutable function-view retention, at most 64 MiB of known data.
 * This includes each referenced unit/position capacity in full, plus jobs;
 * allocator/transient/whole-process storage is outside this local quota.
 * Zero retains the original eager fact restoration. Nested limits only shrink. */
void xlsFrontendSemBodyBegin(xls_sem_body_control* control,size_t bytes);
void xlsFrontendSemBodyEnd(xls_sem_body_control* control);
typedef struct xls_sem_tree_work {
    uint64_t calls,fallbacks,sharedRoots,certifiedNodes,clonedNodes,cloneBytes;
} xls_sem_tree_work;
typedef struct xls_sem_tree_control {
    struct xls_sem_tree_control* previous;int enabled;xls_sem_tree_work work;
} xls_sem_tree_control;
/* Verification/observation scope for same-result static fact-root projection.
 * Zero selects the existing independent-copy path;nested scopes only disable.
 * Work describes completed shared-path restorations only,not ordinary/cursor
 * copying,failed partial attempts,total analysis,RSS or a cache byte quota.
 * fallback counts shared-copy failures retried through ordinary copying.
 * Root index<=256keys per synchronous function restoration,with ordinary
 * copying when optional indexing fails. No cross-result tree ownership. */
void xlsFrontendSemTreesBegin(xls_sem_tree_control* control,int enabled);
void xlsFrontendSemTreesEnd(xls_sem_tree_control* control,xls_sem_tree_work* work);
typedef struct xls_sem_work { uint64_t checked,reused,contextHits,bytes,proofHits,proofNodes; } xls_sem_work;
/* Optional immutable restoration certificates, at most 4 KiB per function.
 * Actual capacities are charged to the existing semantic-unit quota. A
 * compact ordered list retains every located type; current source/cursor,
 * coordinate and symbol guards still run. Zero uses the complete recursive proof. Nested limits
 * only shrink. This is not a source-freshness cache or process memory limit. */
typedef struct xls_sem_proof_control {struct xls_sem_proof_control* previous;size_t bytes;} xls_sem_proof_control;
void xlsFrontendSemProofBegin(xls_sem_proof_control* control,size_t bytes);
void xlsFrontendSemProofEnd(xls_sem_proof_control* control);
typedef struct xls_sem_read_work {
    uint64_t contexts,contextHits,recorded,negative,matched,rejected,reused,bytes;
    uint64_t observations,typedComparisons,scratchReuses,scratchBytes,valueBytes;
} xls_sem_read_work;
/* Real compiler declaration-lookup observations,not a complete semantic query
 * database. All original non-function/allocation/type/source/restore proofs
 * still apply. Header snapshots include live semantic facts;negative queries
 * record an empty candidate set. Unknown observations disable relaxed reuse. */
xls_sem_read_work xlsFrontendSemMemoReads(const xls_sem_memo* memo);
typedef struct xls_sem_read_control {struct xls_sem_read_control* previous;size_t bytes;} xls_sem_read_control;
void xlsFrontendSemReadsBegin(xls_sem_read_control* control,size_t bytes);
void xlsFrontendSemReadsEnd(xls_sem_read_control* control);
/* Optional transient buffer retention,not proof admission. Zero retains no
 * scratch bytes and runs every serialized comparison through fresh buffers.
 * Nested scopes can only reduce the 8 MiB retention allowance. */
typedef struct xls_sem_scratch_control {struct xls_sem_scratch_control* previous;size_t bytes;} xls_sem_scratch_control;
void xlsFrontendSemScratchBegin(xls_sem_scratch_control* control,size_t bytes);
void xlsFrontendSemScratchEnd(xls_sem_scratch_control* control);
typedef struct xls_sem_value_control {struct xls_sem_value_control* previous;int enabled;} xls_sem_value_control;
/* Private verification fallback: serialized comparisons remain authoritative
 * and always validate each distinct snapshot after the function finishes. */
void xlsFrontendSemValuesBegin(xls_sem_value_control* control,int enabled);
void xlsFrontendSemValuesEnd(xls_sem_value_control* control);
/* Optional owned function-header values for repeated observations inside one
 * original function check. First/final serialized proofs remain mandatory.
 * Zero budget selects the serialized path; nested controls only reduce it.
 * bytes counts known clone/vector storage, not allocator overhead or RSS. */
typedef struct xls_sem_header_work {
    uint64_t captures,comparisons,matches,declines,nodes,bytes;
} xls_sem_header_work;
typedef struct xls_sem_header_control {
    struct xls_sem_header_control* previous;size_t budget;xls_sem_header_work work;
} xls_sem_header_control;
void xlsFrontendSemHeadersBegin(xls_sem_header_control* control,size_t bytes);
void xlsFrontendSemHeadersEnd(xls_sem_header_control* control,xls_sem_header_work* work);
/* Private opt-in around the unchanged compiler checker. Memo facts are
 * immutable, independently owned, and never a substitute for whole-module
 * declaration checks, final type/region annotation or typed IR verification.
 * Reports borrow original captured source bytes for this call only. Changed
 * source pairs use bounded temporary text indexes; memos retain neither a
 * report, its text, nor an earlier result. Default fresh checks do not opt in. */
/* Proven native local-allocation intervals can rebind current symbol facts;
 * immutable units retain their original origin. Type identities,predeclared
 * context,foreign dynamic facts and non-function boundaries stay guarded. */
int xlsFrontendSemCheckMemo(XL6_AstNode* root,XL6_DiagList* diags,const char* module,
    int captureIndex,const char* path,const XL6_SourceReport* sources,
    const XL6_SourceReport* previousSources,const xls_sem_memo* previous,
    xls_sem_memo** result,xls_sem_work* work);
void xlsFrontendSemMemoDestroy(xls_sem_memo* memo);
xls_sem_memo* xlsFrontendSemMemoRetain(xls_sem_memo* memo);
/* Retain only independent semantic facts and source proofs from a completed
 * ordinary check. The returned memo is exclusively a cursor baseline. */
xls_sem_memo* xlsFrontendSemMemoForCursor(const xls_sem_memo* memo,size_t limit,
    int (*cancelled)(void*),void* user);
const char* xlsFrontendSemIndexedCursorEntry(const xls_sem_memo* memo);
/* Negative admission hint for finalized-module preparation only. Reuses the
 * existing per-function semantic input keys;small straight-line functions
 * additionally retain bounded original-input keys. Missing/failed/changed
 * inputs decline. Never a freshness,final-annotation or IR equality proof. */
int xlsFrontendSemMemoInputCandidate(const xls_sem_memo* memo);
/* Conservative known retained payload,including memo labels/read context;
 * referenced units are charged in full. Excludes allocator/map internals. */
size_t xlsFrontendSemMemoOwnedBytes(const xls_sem_memo* memo);
/* Static memo forest representation,not current-query work or RSS.
 * Shared units are charged once per entry,including on restored views.
 * Foreground cursor/signature memos use the original independent facts and
 * report zero forest provenance. No extra traversal on their hot path. */
xls_ast_intern_work xlsFrontendSemMemoTypes(const xls_sem_memo* memo);
/* Cursor mode retains only query-neutral functions. Query-source siblings
 * additionally prove exact source/marker identity and range/text exclusion;
 * their immutable units own the original marker stamp. Explicit private clone
 * admission binds those facts to current metadata. Projection state must stay
 * unchanged across the original check before facts can be published. */
int xlsFrontendSemCheckCursorMemo(XL6_AstNode* root,XL6_DiagList* diags,const char* module,
    struct XL6_CompletionQuery* query,const char* entry,const XL6_SourceReport* sources,
    const XL6_SourceReport* previousSources,const xls_sem_memo* previous,
    xls_sem_memo** result,xls_sem_work* work);
int xlsFrontendSemCheckCursorDeferred(XL6_AstNode* root,XL6_DiagList* diags,const char* module,
    struct XL6_CompletionQuery* query,int captureIndex,const char* entry,const XL6_SourceReport* sources,
    const XL6_SourceReport* previousSources,const xls_sem_memo* previous,
    xls_sem_memo** result,xls_sem_work* work,xls_sem_tail** tail,
    const struct xls_frontend_overlay_views* previousInputs,const struct xls_frontend_overlay_views* inputs);
typedef struct xls_sem_overload_work {
    uint64_t rootVisits,indexes,pairVisits,bytes;
} xls_sem_overload_work;
typedef struct xls_sem_candidate_scope {
    struct xls_sem_candidate_scope* previous;
    size_t budget;
    xls_sem_overload_work work;
} xls_sem_candidate_scope;
/* Private same-thread verification scope. End restores the previous override;
 * candidate data remains owned by each individual compiler enumeration.
 * The same test allowance independently bounds its read-only alias vector. */
void xlsFrontendSemCandidatesBegin(xls_sem_candidate_scope* scope,size_t bytes);
void xlsFrontendSemCandidatesEnd(xls_sem_candidate_scope* scope,xls_sem_overload_work* work);
/* Call resolution keeps original predicates/diagnostics and declaration order.
 * A zero-byte same-thread control runs the original root scan for comparison.
 * Controls are separate from conflict/completion-enumeration accounting. */
typedef struct xls_sem_call_work {
    uint64_t indexes,rootVisits,indexedQueries,linearQueries,candidateVisits,bytes;
} xls_sem_call_work;
typedef struct xls_sem_call_control {
    struct xls_sem_call_control* previous;
    size_t budget;
    xls_sem_call_work work;
} xls_sem_call_control;
void xlsFrontendSemCallsBegin(xls_sem_call_control* scope,size_t bytes);
void xlsFrontendSemCallsEnd(xls_sem_call_control* scope,xls_sem_call_work* work);
size_t xlsFrontendSemCallsBudget(void);
/* Private verification entry point: zero budget runs the unchanged pair scan.
 * The optional override/work record is scoped to this thread and call. */
int xlsFrontendSemCheckOverloads(XL6_AstNode* root,XL6_DiagList* diags,
    const char* module,int captureIndex,size_t bytes,xls_sem_overload_work* work);
#endif
