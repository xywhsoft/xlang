#ifndef XIDE_LANGUAGE_CHECK_INTERNAL_H
#define XIDE_LANGUAGE_CHECK_INTERNAL_H
#include "services/language_check.h"
#include "services/semantic_definition.h"
#include "services/semantic_symbols.h"
#include <windows.h>
struct xide_language_check {
 CRITICAL_SECTION lock; HANDLE worker; volatile LONG cancel;
 xide_toolchains* cache; char *compiler,*directory,*path,*text;
 int version; enum xide_check_state state; char error[512]; xvalue* result;
 xide_language_snapshot* snapshots; size_t snapshotCount;
 char* queryPath; int queryOffset,queryVersion;
 int nativeSemantic,workspaceDiagnosticMode; void (*wake)(void*); void* wakeUser;
 int nativeBridge; const char* const* bridgeArgs; size_t bridgeArgCount;
 int (*externalCancel)(void*); void* externalUser;
 char* packagePath; int packagePathCaptured;
 HANDLE stopEvent; enum xide_guard_state guardState; char guardError[512];
 xvalue *guardFiles,*guardResolution; xide_toolchain_stamp guardToolchain;
 xls_context* context;
 struct xide_language_proof_memo* proofMemo;
 xide_semantic_definitions* definitions;
 xide_semantic_symbols* symbols;xide_symbol_work symbolWork;
#ifdef XLS_COMPILER_XRT
 xls_semantic_check* tokenCheck;
 char* referencePath;int referenceLine,referenceCharacter,referenceMode,declarationMode,familyMode;
 struct xide_reference_shard* referenceShard;struct xide_reference_key* referenceKey;
 struct xide_reference_graph* referenceGraph;
 int callGraphMode;xide_call_graph* callGraph;
 int renameMode;struct xide_rename_target* renameTarget;
 xls_projection* navigationProjection;xide_navigation_work navigationWork;
 xide_navigation_snapshot* deferredNavigation;
 xide_navigation_snapshot* symbolNavigation;int symbolState;char symbolError[512];
 HANDLE navigationEvent;int navigationState;char navigationError[512];
 int signatureMode; unsigned signatureFlags; xls_signature_stats signatureStats;
 xls_worker_cache_stats sessionCache;
 /* Borrowed while the helper owns a native query; protected by lock. */
 xls_query* activeNativeQuery;
 int configuredEntry,cachedCheck;
 xls_text* snapshotTexts[64]; char* snapshotKeys[64]; uint64_t snapshotIdentities[64];
 int retainedSnapshots; char* semanticTarget; xls_worker* semanticActor;
 xls_check_stats semanticStats; xls_completion_stats completionStats; uint64_t semanticThread,captureThread;
 xls_entry_parse_work entryParseWork,moduleParseWork;
#endif
};
int xideLanguageCheckRunCompiler(xide_language_check* check,const char* const* args,size_t count,size_t limit,char** output,int* exitCode,xide_model_error* error);
int xideLanguageSnapshotGuard(xide_language_check* check,xide_model_error* error);
int xideLanguageSnapshotImport(xide_language_check*,const xide_language_proof_overlay*,size_t,xide_model_error*);
/* One explicit worker operation; never shared through TLS or persisted across
 * validation calls. Exact complete file report plus immutable overlay lease. */
int xideLanguageProofMemoMatch(struct xide_language_proof_memo*,const xvalue*,const xls_text*,xide_model_error*);
int xideLanguageProofMemoRemember(struct xide_language_proof_memo*,const xvalue*,const xls_text*,xide_model_error*);
int xideLanguageSnapshotRun(xide_language_check* check,xvalue** result,xide_model_error* error);
#endif
