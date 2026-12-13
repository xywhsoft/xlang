#ifndef XIDE_LANGUAGE_CHECK_INTERNAL_H
#define XIDE_LANGUAGE_CHECK_INTERNAL_H
#include "services/language_check.h"
#include "services/semantic_definition.h"
#include "services/semantic_symbols.h"
#include "platform/utf8.h"
#include <stdint.h>
#ifdef _WIN32
typedef HANDLE xide_check_event;
#define xideCheckLock EnterCriticalSection
#define xideCheckUnlock LeaveCriticalSection
#define xideCheckLockDestroy DeleteCriticalSection
#define xideCheckClock GetTickCount64
#define xideCheckEventSet SetEvent
#define xideCheckNavigationEvent(q) ((q)->navigationEvent)
#else
typedef xevent* xide_check_event;
#define xideCheckLock xrtMutexLock
#define xideCheckUnlock xrtMutexUnlock
#define xideCheckLockDestroy xrtMutexUnit
#define xideCheckEventSet xrtEventSet
#define xideCheckNavigationEvent(q) ((q)->stopEvent)
static inline uint64_t xideCheckClock(void) { return (uint64_t)(xrtTimer()*1000); }
#endif
/* Keep the protocol's integer milliseconds and measure the elapsed interval
 * before truncating. Compiler timeout accounting uses the existing tick clock. */
static inline int64 xideCheckElapsedMs(double began)
{
 double elapsedMs=(xrtTimer()-began)*1000.0;
 return elapsedMs>=0.0 && elapsedMs<(double)INT64_MAX ? (int64)elapsedMs : 0;
}
struct xide_language_check {
#ifdef _WIN32
 CRITICAL_SECTION lock; HANDLE worker; volatile LONG cancel;
#else
 xmutex lock; xthread* worker; xatomic32 cancel;
 xevent* retirementEvent; int workerRetired;
#endif
 xide_toolchains* cache; char *compiler,*directory,*path,*text;
 int version; enum xide_check_state state; char error[512]; xvalue* result;
 xide_language_snapshot* snapshots; size_t snapshotCount;
 char* queryPath; int queryOffset,queryVersion;
 int nativeSemantic,workspaceDiagnosticMode,completionEditRange; void (*wake)(void*); void* wakeUser;
 int nativeBridge; const char* const* bridgeArgs; size_t bridgeArgCount;
 int (*externalCancel)(void*); void* externalUser;
 char* packagePath; int packagePathCaptured;
 xide_check_event stopEvent; enum xide_guard_state guardState; char guardError[512];
 xvalue *guardFiles,*guardResolution; xide_toolchain_stamp guardToolchain;
 xls_context* context;
 struct xide_language_proof_memo* proofMemo;
 xide_semantic_definitions* definitions;
 xide_semantic_symbols* symbols;xide_symbol_work symbolWork;
#ifdef XLS_COMPILER_XRT
 xls_semantic_check* tokenCheck;
 /* A failed semantic check may still own a completed import expansion.
  * Keep only its graph and leave all typed queries disabled. */
 struct xls_module_graph* errorImports;
 /* Only a rejected entry parse can queue a header job. Its input proof
  * supplements the ordinary guard without replacing the diagnostic report. */
 enum { XIDE_HEADER_NONE, XIDE_HEADER_IDLE, XIDE_HEADER_QUEUED,
        XIDE_HEADER_RUNNING, XIDE_HEADER_DONE, XIDE_HEADER_FAILED } headerState;
 xvalue *headerFiles,*headerResolution,*headerDocuments;
 char* referencePath;int referenceLine,referenceCharacter,referenceMode,declarationMode,familyMode;
 struct xide_reference_shard* referenceShard;struct xide_reference_key* referenceKey;
 struct xide_reference_graph* referenceGraph;
 int callGraphMode;xide_call_graph* callGraph;
 int typeGraphMode,typePositionValid;xide_type_graph* typeGraph;size_t typeItem;
 int renameMode;struct xide_rename_target* renameTarget;
 xls_projection* navigationProjection;xide_navigation_work navigationWork;
 xide_navigation_snapshot* deferredNavigation;
 xide_navigation_snapshot* symbolNavigation;int symbolState;char symbolError[512];
#ifdef _WIN32
 HANDLE navigationEvent;
#endif
 int navigationState;char navigationError[512];
 int signatureMode; unsigned signatureFlags; xls_signature_stats signatureStats;
 xls_worker_cache_stats sessionCache;
 /* Borrowed while the helper owns a native query; protected by lock. */
 xls_query* activeNativeQuery;
 int configuredEntry,cachedCheck;
 xls_text* snapshotTexts[64]; char* snapshotKeys[64]; uint64_t snapshotIdentities[64];
 int retainedSnapshots; char* semanticTarget; xls_worker* semanticActor;
 xls_check_stats semanticStats; xls_completion_stats completionStats; uint64_t semanticThread,captureThread;
 xls_entry_parse_work entryParseWork,moduleParseWork;
 xfuture* adapterTask;
 xfuturewatch adapterWatch;
 int adapterWatchLinked;
#endif
};
static inline int xideCheckCancelled(xide_language_check* q)
{
#ifdef _WIN32
 return InterlockedCompareExchange(&q->cancel,0,0)!=0;
#else
 return xrtAtomic32Load(&q->cancel,XMEMORY_ACQUIRE)!=0;
#endif
}
int xideLanguageCheckRunCompiler(xide_language_check* check,const char* const* args,size_t count,size_t limit,char** output,int* exitCode,xide_model_error* error);
int xideLanguageSnapshotGuard(xide_language_check* check,xide_model_error* error);
#ifdef XLS_COMPILER_XRT
void xideLanguageBuildRequestedImports(xide_language_check* check);
#endif
int xideLanguageSnapshotGuardWithProbe(xide_language_check* check,const char** changedProbe,xide_model_error* error);
int xideLanguageSnapshotImport(xide_language_check*,const xide_language_proof_overlay*,size_t,xide_model_error*);
/* One explicit worker operation; never shared through TLS or persisted across
 * validation calls. Exact complete file report plus immutable overlay lease. */
int xideLanguageProofMemoMatch(struct xide_language_proof_memo*,const xvalue*,const xls_text*,xide_model_error*);
int xideLanguageProofMemoRemember(struct xide_language_proof_memo*,const xvalue*,const xls_text*,xide_model_error*);
int xideLanguageSnapshotRun(xide_language_check* check,xvalue** result,xide_model_error* error);
#endif
