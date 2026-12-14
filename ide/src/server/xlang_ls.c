/* stdio server. Native analysis and compatibility processes run off-owner. */
#include "protocol/lsp_wire.h"
#include "protocol/input_state.h"
#include "protocol/workspace_folders.h"
#include "server/stdio_transport.h"
#include "services/language_check_envelope.h"
#include "services/semantic_completion.h"
#include "services/diagnostic_store.h"
#include "services/analysis_catalog.h"
#include "platform/path.h"
#include "analysis/worker.h"
#ifdef XLS_COMPILER_XRT
#include "analysis/runtime_heap.h"
#include "analysis/worker_modules.h"
#include "analysis/frontend_context.h"
#include "analysis/entity_store.h"
#include "services/language_cursor_adapter.h"
#include "services/project_references.h"
#include "services/rename_candidate.h"
#include "services/workspace_symbols.h"
#include "services/workspace_discovery.h"
#include "services/semantic_implementation.h"
#include "services/language_imports.h"
#include "protocol/workspace_symbol_wire.h"
#endif
#include "protocol/signature_help.h"
#include "platform/utf8.h"
#ifdef _WIN32
#include <shellapi.h>
#else
#include <signal.h>
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#define DOC_LIMIT 64
#define TEXT_LIMIT (8u*1024u*1024u)
#define TOTAL_LIMIT (32u*1024u*1024u)
#define QUEUE_LIMIT (64u*1024u*1024u)
#define INVALIDATION_LIMIT 128u
#ifdef _WIN32
#define SERVER_MUTEX CRITICAL_SECTION
#define SERVER_EVENT HANDLE
#define serverLock EnterCriticalSection
#define serverUnlock LeaveCriticalSection
#define serverSignal SetEvent
#define serverNow GetTickCount64
#else
#define SERVER_MUTEX xmutex
#define SERVER_EVENT xevent*
#define serverLock xrtMutexLock
#define serverUnlock xrtMutexUnlock
#define serverSignal xrtEventSet
static uint64_t serverNow(void) { return (uint64_t)(xrtTimer()*1000); }
#endif
typedef struct message { struct message* next; xvalue* value; size_t size; int input,observation; } message;
typedef struct document { char *uri,*path; xide_path_key* pathKey; const char* text; xls_text* content; int version; unsigned long long generation,identity; unsigned char uriHash[32];xls_context* context;int binding; } document;
enum syntax_request { SYNTAX_FOLD, SYNTAX_SELECTION, SYNTAX_FORMAT, SYNTAX_RANGE_FORMAT, SYNTAX_QUICK_FIX };
typedef struct native_request { xvalue* id; xls_query* query; int document,version; unsigned long long identity,generation; enum syntax_request kind; } native_request;
typedef struct semantic_request {
 xvalue *id,*bindingId; int document,version,line,character,kind,started,bound,waitingNavigation,navigationFailed;
 unsigned long long identity,generation,order;int failureCode;
#ifdef XLS_COMPILER_XRT
 xide_semantic_token_job* tokenJob;xide_token_data* tokenPrevious;xide_token_request token;
#endif
} semantic_request;
typedef struct diagnostic_pull_request {
 xvalue* id;
 int document,version,retried;
 unsigned long long identity,generation;
 char previous[32];
} diagnostic_pull_request;
typedef struct editor_retirement {
 xfuture* future;
 uint64_t submittedThrough,completedThrough;
} editor_retirement;
typedef struct server {
 SERVER_MUTEX lock; SERVER_EVENT event; xls_stdio_reader* reader; message *head,*tail; size_t queueBytes,queueCount,queueInputs,queueObservations; int eof,readFailed;
 /* Deferred notifications share the reader queue's aggregate quotas. Lease
    state is owner-only; the reader touches queue accounting under lock. */
 message *deferredHead,*deferredTail;size_t deferredCount;
 int64 analysisLeaseToken,analysisLeaseLast; xvalue* analysisLeaseId;int analysisLeaseHeld,analysisLeaseInvalidated;
 int initialized,shutdown,exitRequested,exitCode,writeFailed,checkOnSave,cliCompletion,cliDiagnostics,definitionInputProof,referenceInputProof,implementationInputProof,completionWireFlags; char *compiler,*directory; xide_toolchains* cache;
 document docs[DOC_LIMIT]; size_t textBytes; unsigned long long generation; xide_language_check* check; xvalue* checkId;
 int checkDocument,checkVersion,cancelCode,pending,checkForDiagnosticMember; unsigned long long checkGeneration; const char* cancelReason;
 int snapshotMode; unsigned long long checkBatchGeneration; xvalue* publishedGroups;
 xide_language_check* guard; xvalue* guardId; char* guardUri; int guardVersion,guardCancelled;
 xide_language_check* completion; xvalue *completionId,*completionPendingId; char* completionUri;
 int completionDocument,completionVersion,completionResponded,completionPublished,completionCancelled;
 unsigned long long completionGeneration,completionPendingGeneration;
 int completionPendingDocument,completionPendingEntry,completionPendingVersion,completionPendingLine,completionPendingCharacter;
 int completionContextDocument;
 xide_language_check* signature; xvalue *signatureId,*signaturePendingId; char* signatureUri;
 int signatureDocument,signatureVersion,signatureResponded,signaturePublished,signatureCancelled;
 unsigned long long signatureGeneration,signaturePendingGeneration;
 int signaturePendingDocument,signaturePendingEntry,signaturePendingVersion,signaturePendingLine,signaturePendingCharacter;
 int signatureContextDocument;
 unsigned signatureFlags;bool hierarchicalSymbols;
 xls_worker *analysis,*semanticAnalysis,*cursorAnalysis,*signatureAnalysis; native_request native[DOC_LIMIT]; size_t foldingLimit;
 editor_retirement editorRetirements[4];uint64_t retireEditorThrough,editorRetirementRetryAt;
 xls_session_stats analysisStats; uint64_t analysisThread;int quickFixSupported;
 semantic_request semantic[DOC_LIMIT]; unsigned long long semanticOrder; int checkForSemantic;
 xide_diagnostic_store* diagnostics; xide_diagnostic_query* diagnosticQuery; xide_diagnostic_publication* diagnosticPublication;
 unsigned long long diagnosticPublicationGeneration;
 int automaticDiagnostics,diagnosticVersions,diagnosticInputProof,diagnosticDependencyProof,diagnosticOverlayProof,diagnosticDelay,checkForDiagnostics,diagnosticKind,diagnosticRoot;
 diagnostic_pull_request diagnosticPull[DOC_LIMIT];
 int pullDiagnostics,pullRefreshSupported;
 unsigned long long pullClock,pullRefreshClock,pullRevision[DOC_LIMIT],pullAnswered[DOC_LIMIT],pullNotified[DOC_LIMIT];
 size_t pullGroupIndex[DOC_LIMIT];
 uint64_t pullRefreshDeadline,pullWorkspaceRefreshAt;
 int pullWorkspaceObserved;
 char pullRefreshId[64];
 xvalue* diagnosticOverlayState;unsigned long long diagnosticOverlayGeneration,inputSerial;
 int diagnosticNeedsSnapshot,diagnosticReset,diagnosticBindingsChanged,diagnosticFailed[DOC_LIMIT];
 unsigned long long diagnosticJobGeneration,diagnosticJobIdentity,diagnosticOrder[DOC_LIMIT],diagnosticNextOrder;
 uint64_t diagnosticDue[DOC_LIMIT],diagnosticSweepAt,diagnosticRetryAt,diagnosticLogAt;
 char* diagnosticPaths[INVALIDATION_LIMIT]; size_t diagnosticPathCount,diagnosticPathBytes;
 xvalue *diagnosticResult,*diagnosticAnalysis; xide_language_input_guard* diagnosticProof;
 int diagnosticResultRoot; unsigned long long diagnosticResultIdentity,diagnosticResultGeneration;
 uint64_t diagnosticChecks,diagnosticOperations,diagnosticWorkerThread; size_t diagnosticRecords; char diagnosticError[512];
#ifdef XLS_COMPILER_XRT
 xide_token_legend tokenLegend;xide_semantic_token_job* tokenJobs[4];
 struct {xide_token_data* data;unsigned long long order;} tokenHistory[DOC_LIMIT][2];
 size_t tokenHistoryBytes;unsigned long long tokenSerial,tokenHistoryClock;
 xls_dependency_stats diagnosticGraph;uint64_t diagnosticGraphFallbacks;int diagnosticGraphIndexed;
 xls_module_store* modules;
 xtaskpool *snapshotAdapters,*completionAdapter,*signatureAdapter;
 xide_project_references* references;
 xide_rename_candidates* renames;
 int renameDocumentChanges,renameWorkspaceScope,renameWorkspaceDirty;
 xide_workspace_folders* folders;uint64_t folderRevision;
 struct {xide_workspace_discovery* service;xide_discovery_query* query;xide_discovery_snapshot* installed;
  xide_discovery_work work;uint64_t revision,jobRevision,jobFolders,due,started,completed,failed,cancelled;
  int enabled,explicitConfiguration,ready,pending,failedState,watchSupported,watchPending,watchRegistered;
  char* package;char error[512];unsigned char fingerprint[32];
  struct {xvalue* message;size_t bytes;unsigned long long serial;uint64_t folders;} waiting[16];size_t waitingBytes;
 } discovery;
 struct {xide_rename_candidate_query* query;xvalue* id;int document,version;unsigned long long identity,serial;int64 epoch;} renameRequests[4];
 struct {xide_reference_query* query;xvalue* id;int document,version;unsigned long long identity,serial;int64 epoch;} referenceRequests[8];
 xide_project_reference_stats referenceStats;
 xide_workspace_symbols* workspaceSymbols;
 struct {xide_workspace_symbol_query* query;xvalue* id;unsigned long long serial;int64 epoch;int diagnostics;} workspaceSymbolRequests[8];
 xide_workspace_symbol_work workspaceDiagnosticWork;
 xide_workspace_symbol_work workspaceSymbolWork;uint32_t workspaceSymbolKinds;
 struct {xide_workspace_symbol_query* query;xide_workspace_symbol_work work;
  unsigned long long serial,seenSerial;int64 epoch,seenEpoch;uint64_t due,scheduled,started,completed,cancelled,failed;
  int enabled,ready,seen,pending;char error[512];} workspaceRefresh;
#endif
 xide_analysis_catalog* catalog;xvalue* catalogValue;int64 configurationEpoch;
 size_t activeMessageBytes;
 xls_quick_fix_stats quickFixStats;
} server;
#ifdef XLS_COMPILER_XRT
static void clearTokenHistory(server*,int);
static void automaticWorkspaceExplicit(server*);
static void automaticWorkspaceChanged(server*,int,const char*);
static void automaticWorkspaceCancel(server*,int);
static void automaticWorkspaceCancelRequests(server*,const xvalue*,int,const char*);
static int automaticWorkspaceBlocked(const server*);
static void dispatch(server*,const xvalue*);
#endif
static void cancelSemantic(server*,int,int,const char*);
static void semanticCheckFinished(server*,int,unsigned long long,int,int,const char*,int);
static void drainSemantic(server*);
static void diagnosticInput(server*,int,const char*,int);
static int diagnosticCapture(server*,int,xide_language_check*,const xvalue*);
static void diagnosticCheckFailed(server*,int,int,const char*);
static void diagnosticStop(server*);
static int configureAnalysis(server*,const xvalue*,xide_model_error*);
static xvalue* configurationStamp(const server*,int);
static xvalue* diagnosticEnvelope(server*,const xvalue*,int,const char*);
static xstrview sv(const char* s) { return (xstrview){s,strlen(s)}; }
static xvalue* get(const xvalue* o,const char* key) { return o && xrtValueType(o)==XVALUE_OBJECT ? xrtValueObjectGet(o,sv(key)) : NULL; }
static const char* string(const xvalue* v) { xstrview s={0}; return v && xrtValueGetString(v,&s) && !memchr(s.Data,0,s.Size) && s.Size<=INT_MAX && (!s.Size || xidePlatformUtf8(s.Data,s.Size)) ? s.Data : NULL; }
static int put(xvalue* o,const char* key,xvalue* v) { return v && xrtValueObjectSetNew(o,sv(key),v); }
static xls_context* bindAnalysis(const xide_analysis_catalog* catalog,const char* path,int* state)
{
 *state=XIDE_ANALYSIS_UNOWNED;if(!catalog) return NULL;
 const xls_context* context=NULL;*state=xideAnalysisCatalogFind(catalog,path,&context);
 if(*state==XIDE_ANALYSIS_PROJECT) return xlsContextRetain((xls_context*)context);
 if(*state==XIDE_ANALYSIS_UNOWNED) {xls_context* file=xideAnalysisCatalogFile(catalog,path);if(!file) *state=XIDE_ANALYSIS_ERROR;return file;}
 return NULL;
}
static char* copy(const char* s) { size_t n=strlen(s)+1; char* p=malloc(n); if(p) memcpy(p,s,n); return p; }
static int validPosition(const document* d,int line,int character)
{ size_t offset=0; return line>=0 && character>=0 && xlsTextOffset(d->content,(xls_position){(size_t)line,(size_t)character},&offset); }
static int validId(const xvalue* id) { return id && (xrtValueType(id)==XVALUE_INT || string(id)!=NULL); }
static int sameId(const xvalue* a,const xvalue* b) { int64 x=0,y=0; const char *s=string(a),*t=string(b); return s && t ? !strcmp(s,t) : xrtValueGetInt(a,&x) && xrtValueGetInt(b,&y) && x==y; }
static int integer(const xvalue* v,int* n) { int64 x=0; if(!v || !xrtValueGetInt(v,&x) || x<INT_MIN || x>INT_MAX) return 0; *n=(int)x; return 1; }
static int sendFrame(server* s,const char* bytes,size_t length)
{
 if(!xlsStdioWrite(bytes,length))s->writeFailed=1;
 return !s->writeFailed;
}
static int sendMessage(server* s,xvalue* value)
{
 size_t length=0;xide_model_error e={0};char* bytes=xideLspFrame(value,&length,&e);xrtValueRelease(value);int okay=sendFrame(s,bytes,length);free(bytes);return okay;
}
static void response(server* s,const xvalue* id,xvalue* result,int code,const char* text)
{
 xvalue* out=xrtValueObject(); put(out,"jsonrpc",xrtValueString(sv("2.0"))); put(out,"id",id ? xrtValueDeepClone(id) : xrtValueNull());
 if(code) { xvalue* e=xrtValueObject(); put(e,"code",xrtValueInt(code)); put(e,"message",xrtValueString(sv(text))); put(out,"error",e); xrtValueRelease(result); }
 else put(out,"result",result ? result : xrtValueNull());
 sendMessage(s,out);
}
static void publishUri(server* s,const char* uri,const xvalue* version,xvalue* diagnostics)
{
 if(s->pullDiagnostics){xrtValueRelease(diagnostics);return;}
 xvalue *out=xrtValueObject(),*p=xrtValueObject(); put(out,"jsonrpc",xrtValueString(sv("2.0"))); put(out,"method",xrtValueString(sv("textDocument/publishDiagnostics")));
 put(p,"uri",xrtValueString(sv(uri))); if(version && (!s->automaticDiagnostics || s->diagnosticVersions)) put(p,"version",xrtValueDeepClone(version)); put(p,"diagnostics",diagnostics ? diagnostics : xrtValueArray());
 if(s->automaticDiagnostics && s->diagnosticInputProof && !put(p,"xlang",diagnosticEnvelope(s,NULL,1,NULL))) s->writeFailed=1;
 put(out,"params",p); if(!s->writeFailed) sendMessage(s,out); else xrtValueRelease(out);
}
static void publish(server* s,document* d,xvalue* diagnostics)
{ xvalue* version=xrtValueInt(d->version); publishUri(s,d->uri,version,diagnostics); xrtValueRelease(version); }
static int find(server* s,const char* uri) { if(uri) for(int i=0;i<DOC_LIMIT;++i) if(s->docs[i].uri && !strcmp(s->docs[i].uri,uri)) return i; return -1; }
static void clearPublishedAndDocument(server* s,document* changed)
{
 if(s->guard) { s->guardCancelled=1; xideLanguageCheckCancel(s->guard); }
 if(!s->publishedGroups) {
  if(changed)publish(s,changed,NULL);
  return;
 }
 size_t count=xrtValueCount(s->publishedGroups);
 for(size_t i=0;i<count;++i) {
  const xvalue* group=xrtValueArrayGet(s->publishedGroups,i);
  const char* uri=string(get(group,"uri"));
  int index=find(s,uri);
  if(index<0) publishUri(s,uri,NULL,NULL);
  else {
   document* published=&s->docs[index];
   publish(s,published,NULL);
   if(changed==published)changed=NULL;
  }
 }
 xrtValueRelease(s->publishedGroups); s->publishedGroups=NULL;
 if(changed)publish(s,changed,NULL);
}
static void clearPublished(server* s) { clearPublishedAndDocument(s,NULL); }
static int publishSnapshot(server* s,const xvalue* result)
{
 const xvalue* documents=get(result,"documents"); xvalue* groups=xrtValueArray(); if(!documents || !groups) { xrtValueRelease(groups); return 0; }
 for(size_t i=0;i<xrtValueCount(documents);++i) {
  const xvalue* d=xrtValueArrayGet(documents,i); const char* path=string(get(d,"path")); xide_model_error e={0}; char* uri=NULL;
  for(int j=0;j<DOC_LIMIT;++j) if(s->docs[j].uri && xidePathLexicalEqual(path,s->docs[j].path)) { uri=copy(s->docs[j].uri); break; }
  if(!uri) uri=xideLspPathToUri(path,&e);
  xvalue* g=xrtValueObject();
  int okay=uri && g && put(g,"uri",xrtValueString(sv(uri))) && (!get(d,"version") || put(g,"version",xrtValueDeepClone(get(d,"version")))) && xrtValueArrayAppend(groups,g); free(uri); xrtValueRelease(g);
  if(!okay) { xrtValueRelease(groups); return 0; }
 }
 clearPublished(s); s->publishedGroups=groups;
 for(size_t i=0;i<xrtValueCount(groups);++i) { const xvalue* g=xrtValueArrayGet(groups,i); publishUri(s,string(get(g,"uri")),get(g,"version"),xrtValueDeepClone(get(xrtValueArrayGet(documents,i),"diagnostics"))); }
 return !s->writeFailed;
}
static void cancel(server* s,int code,const char* reason)
{ if(s->check) { s->cancelCode=code; s->cancelReason=reason; xideLanguageCheckCancel(s->check); } }
static void clearDocument(server* s,int i)
{
 s->pullRevision[i]=s->pullAnswered[i]=s->pullNotified[i]=0;
#ifdef XLS_COMPILER_XRT
 clearTokenHistory(s,i);
#endif
 document* d=&s->docs[i]; s->textBytes-=xlsTextSize(d->content); free(d->uri); free(d->path); free(d->pathKey); xlsTextRelease(d->content);xlsContextRelease(d->context); memset(d,0,sizeof(*d)); }
static void retireClosedEditors(server* s)
{
 for(size_t i=0;i<DOC_LIMIT;++i)if(s->docs[i].uri)return;
 s->retireEditorThrough=s->generation;
}
static void pollEditorRetirement(server* s)
{
 if(!s->retireEditorThrough || s->shutdown)return;
 xls_worker* workers[]={s->analysis,s->semanticAnalysis,s->cursorAnalysis,s->signatureAnalysis};
 uint64_t now=serverNow();
 int pending=0,failed=0;
 for(size_t i=0;i<sizeof(workers)/sizeof(*workers);++i){
  editor_retirement* retirement=&s->editorRetirements[i];
  if(retirement->future){
   xfuturestate state=xrtFutureState(retirement->future);
   if(state==XFUTURE_PENDING){pending=1;continue;}
   if(state==XFUTURE_RESOLVED)retirement->completedThrough=retirement->submittedThrough;
   xrtFutureDestroy(retirement->future);retirement->future=NULL;
   if(state!=XFUTURE_RESOLVED){pending=failed=1;continue;}
  }
  if(retirement->completedThrough>=s->retireEditorThrough)continue;
  pending=1;
  if(s->analysisLeaseToken || now<s->editorRetirementRetryAt)continue;
  retirement->future=xlsWorkerRetireEditorsThrough(workers[i],s->retireEditorThrough);
  if(retirement->future)retirement->submittedThrough=s->retireEditorThrough;
  else failed=1;
 }
 if(failed)s->editorRetirementRetryAt=now+10;
 if(!pending)s->retireEditorThrough=0;
}
static void releaseNative(native_request* request)
{ xlsQueryDestroy(request->query); xrtValueRelease(request->id); memset(request,0,sizeof(*request)); }
static void cancelNative(server* s,int documentIndex,int code,const char* reason)
{
 for(size_t i=0;i<DOC_LIMIT;++i) if(s->native[i].query && (documentIndex<0 || s->native[i].document==documentIndex)) {
  xlsQueryCancel(s->native[i].query); response(s,s->native[i].id,NULL,code,reason); releaseNative(&s->native[i]);
 }
}
static void nativeWake(void* user) { server* s=user; serverSignal(s->event); }
static int syntaxPosition(const xvalue* value, const xls_text* text, size_t* offset)
{
 int line, character;
 return integer(get(value,"line"), &line) && integer(get(value,"character"), &character) &&
        line >= 0 && character >= 0 && xlsTextOffset(text, (xls_position){(size_t)line,(size_t)character}, offset);
}
static xvalue* positionValue(xls_position position);
#include "server/code_actions.inc"

static int readFormatOptions(const xvalue* params, enum syntax_request kind, const xls_text* text,
                             xls_format_options* result)
{
 const xvalue* options = get(params,"options");
 int width;
 bool spaces;
 if (!integer(get(options,"tabSize"), &width) || width < 1 || width > 32 ||
     !xrtValueGetBool(get(options,"insertSpaces"), &spaces)) return 0;
 *result = (xls_format_options){.tabSize = (size_t)width, .insertSpaces = spaces};
 const char* keys[] = {"trimTrailingWhitespace", "insertFinalNewline", "trimFinalNewlines"};
 int* fields[] = {&result->trimTrailingWhitespace, &result->insertFinalNewline, &result->trimFinalNewlines};
 for (size_t i = 0; i < sizeof(keys) / sizeof(*keys); ++i) {
  const xvalue* field = get(options,keys[i]);
  if (!field) continue;
  bool enabled;
  if (!xrtValueGetBool(field,&enabled)) return 0;
  *fields[i] = enabled;
 }
 if (kind == SYNTAX_FORMAT) return 1;
 const xvalue* range = get(params,"range");
 result->hasRange = 1;
 return syntaxPosition(get(range,"start"), text, &result->start) &&
        syntaxPosition(get(range,"end"), text, &result->end) && result->start <= result->end;
}
static void requestSyntax(server* s,const xvalue* id,const xvalue* params,enum syntax_request kind)
{
 int index=find(s,string(get(get(params,"textDocument"),"uri"))),version=index>=0 ? s->docs[index].version : 0;
 const xvalue* supplied=get(params,"version"); const char* namedId=string(id);
 if(index<0 || (supplied && !integer(supplied,&version)) || (namedId && strlen(namedId)>65535)) { response(s,id,NULL,-32602,"Syntax requests require an open xlang document and valid parameters."); return; }
 if(version!=s->docs[index].version) { response(s,id,NULL,kind>=SYNTAX_FORMAT ? -32801 : -32602,"The supplied document version is no longer current."); return; }
 size_t offsets[XLS_SELECTION_POSITIONS],positions=0;
 xls_format_options format={0};
 if((kind==SYNTAX_FORMAT || kind==SYNTAX_RANGE_FORMAT) &&
    !readFormatOptions(params,kind,s->docs[index].content,&format)) {
  response(s,id,NULL,-32602,"Invalid formatting options or UTF-16 range.");return;
 }
 if(kind==SYNTAX_QUICK_FIX){
  int wanted=quickFixRequested(get(params,"context"));
  const xvalue* range=get(params,"range");
  if(wanted<0 || !syntaxPosition(get(range,"start"),s->docs[index].content,offsets) ||
     !syntaxPosition(get(range,"end"),s->docs[index].content,offsets+1) || offsets[0]>offsets[1]){
   response(s,id,NULL,-32602,"Invalid code action context or UTF-16 range.");return;
  }
  if(!wanted){xvalue* empty=xrtValueArray();response(s,id,empty,empty?0:-32603,"Unable to encode an empty code action list.");return;}
 }
 if(kind==SYNTAX_SELECTION){
  const xvalue* values=get(params,"positions");positions=xrtValueCount(values);
  if(!values || xrtValueType(values)!=XVALUE_ARRAY || positions>XLS_SELECTION_POSITIONS){response(s,id,NULL,-32602,"Selection requires at most 256 positions.");return;}
  for(size_t i=0;i<positions;++i){const xvalue* row=xrtValueArrayGet(values,i);
   if(!syntaxPosition(row,s->docs[index].content,&offsets[i])){response(s,id,NULL,-32602,"Invalid UTF-16 selection position.");return;}
  }
 }
 size_t slot=DOC_LIMIT;
 for(size_t i=0;i<DOC_LIMIT;++i) {
  if(s->native[i].query && sameId(s->native[i].id,id)) { xlsQueryCancel(s->native[i].query); releaseNative(&s->native[i]); response(s,id,NULL,-32600,"Request ID is already active."); return; }
  if(!s->native[i].query && slot==DOC_LIMIT) slot=i;
 }
 if(slot==DOC_LIMIT) { response(s,id,NULL,-32001,"The native analysis queue is full."); return; }
 xvalue* captured=xrtValueDeepClone(id); if(!captured) { response(s,id,NULL,-32603,"Unable to retain analysis request."); return; }
 xls_analysis_document inputs[DOC_LIMIT]; size_t count=0;
 for(size_t i=0;i<DOC_LIMIT;++i) if(s->docs[i].uri) { document* d=&s->docs[i]; inputs[count++]=(xls_analysis_document){d->uri,d->path,d->content,d->identity,(uint64_t)((int64_t)d->version-INT_MIN)}; }
 document* d=&s->docs[index];
 xls_query* query;
 if (kind == SYNTAX_QUICK_FIX) query = xlsWorkerQuickFix(s->analysis,inputs,count,d->uri,offsets[0],offsets[1]);
 else if (kind >= SYNTAX_FORMAT) query = xlsWorkerFormatting(s->analysis,inputs,count,d->uri,&format);
 else if (kind == SYNTAX_SELECTION) query = xlsWorkerSelection(s->analysis,inputs,count,d->uri,offsets,positions);
 else query = xlsWorkerFolding(s->analysis,inputs,count,d->uri,s->foldingLimit);
 if(!query || !xlsQuerySetWake(query,nativeWake,s)) { xlsQueryCancel(query); xlsQueryDestroy(query); xrtValueRelease(captured); response(s,id,NULL,-32001,"Unable to submit native analysis; its queue may be full."); return; }
 s->native[slot]=(native_request){captured,query,index,version,d->identity,d->generation,kind};
}
static xvalue* positionValue(xls_position position)
{
 xvalue* value = xrtValueObject();
 if (value && put(value,"line",xrtValueInt((int64)position.line)) &&
     put(value,"character",xrtValueInt((int64)position.character))) return value;
 xrtValueRelease(value);
 return NULL;
}
static xvalue* formattingResult(const xls_formatting* formatting)
{
 if (!formatting) return NULL;
 xvalue* result = xrtValueArray();
 if (!result) return NULL;
 size_t count;
 const xls_text_edit* edits = xlsFormattingEdits(formatting,&count);
 for (size_t i = 0; i < count; ++i) {
  const xls_text_edit* edit = &edits[i];
  xvalue* item = xrtValueObject();
  xvalue* range = xrtValueObject();
  int okay = item && range && put(range,"start",positionValue(edit->start)) &&
             put(range,"end",positionValue(edit->end)) &&
             put(item,"newText",xrtValueString((xstrview){edit->text,edit->length}));
  if (okay) { okay = put(item,"range",range); range = NULL; }
  if (okay) okay = xrtValueArrayAppend(result,item);
  xrtValueRelease(range);
  xrtValueRelease(item);
  if (!okay) { xrtValueRelease(result); return NULL; }
 }
 return result;
}
static xvalue* selectionResult(const xls_selection* selection)
{
 if(!selection)return NULL;
 xvalue* result=xrtValueArray();if(!result)return NULL;
 for(size_t i=0;i<xlsSelectionCount(selection);++i){
  xvalue* parent=NULL;size_t depth=xlsSelectionDepth(selection,i);if(!depth)goto failed;
  for(size_t j=depth;j>0;--j){
   xls_selection_range r;if(!xlsSelectionGet(selection,i,j-1,&r)){xrtValueRelease(parent);goto failed;}
   xvalue *node=xrtValueObject(),*range=xrtValueObject(),*start=xrtValueObject(),*end=xrtValueObject();
   int okay=node && range && start && end && put(start,"line",xrtValueInt((int64)r.startPosition.line)) &&
    put(start,"character",xrtValueInt((int64)r.startPosition.character)) && put(end,"line",xrtValueInt((int64)r.endPosition.line)) &&
    put(end,"character",xrtValueInt((int64)r.endPosition.character));
   if(okay){okay=put(range,"start",start);start=NULL;}if(okay){okay=put(range,"end",end);end=NULL;}
   if(okay){okay=put(node,"range",range);range=NULL;}if(okay && parent){okay=put(node,"parent",parent);parent=NULL;}
   xrtValueRelease(start);xrtValueRelease(end);xrtValueRelease(range);
   if(!okay){xrtValueRelease(node);xrtValueRelease(parent);goto failed;}parent=node;
  }
  int okay=xrtValueArrayAppend(result,parent);xrtValueRelease(parent);if(!okay)goto failed;
 }
 return result;
failed:xrtValueRelease(result);return NULL;
}
static void pollNative(server* s)
{
 for(size_t i=0;i<DOC_LIMIT;++i) {
  native_request* request=&s->native[i]; if(!request->query) continue;
  xls_analysis_snapshot snapshot={0}; xls_session_stats stats={0}; uint64_t thread=0;
  enum xls_query_state state=xlsQueryResult(request->query,&snapshot,&stats,&thread);
  if(state==XLS_QUERY_PENDING) continue;
  document* document=&s->docs[request->document];
  if(state==XLS_QUERY_READY) { s->analysisStats=stats; s->analysisThread=thread; }
  if(!document->uri || document->identity!=request->identity || document->version!=request->version || document->generation!=request->generation) response(s,request->id,NULL,-32801,"Native analysis input is no longer current.");
  else if(state!=XLS_QUERY_READY) response(s,request->id,NULL,state==XLS_QUERY_CANCELLED ? -32800 : -32603,"Native analysis did not complete.");
  else if(request->kind==SYNTAX_QUICK_FIX){
   xvalue* result=codeActionResult(xlsQueryQuickFix(request->query,&s->quickFixStats),document);
   response(s,request->id,result,result?0:-32603,result?NULL:"Unable to encode a code action.");
  }
  else if(request->kind>=SYNTAX_FORMAT){
   xvalue* result=formattingResult(xlsQueryFormatting(request->query));
   response(s,request->id,result,result ? 0 : -32603,result ? NULL : "Unable to encode formatting edits.");
  }
  else if(request->kind==SYNTAX_SELECTION){
   xvalue* result=selectionResult(xlsQuerySelection(request->query));response(s,request->id,result,result ? 0 : -32603,result ? NULL : "Unable to encode selection ranges.");
  }
  else {
   const xls_folding* folding=xlsQueryFolding(request->query); xvalue* result=xrtValueArray(); int okay=folding && result;
   const xls_fold_range* ranges=xlsFoldingRanges(folding);
   for(size_t j=0;okay && j<xlsFoldingCount(folding);++j) {
    xvalue* range=xrtValueObject(); okay=range && put(range,"startLine",xrtValueInt((int64)ranges[j].startLine)) && put(range,"endLine",xrtValueInt((int64)ranges[j].endLine)) && xrtValueArrayAppend(result,range); xrtValueRelease(range);
   }
   response(s,request->id,result,okay ? 0 : -32603,okay ? NULL : "Unable to encode folding ranges.");
  }
  xlsSyntaxRelease(snapshot.syntax); releaseNative(request);
 }
}
static void analysisStats(server* s,const xvalue* id)
{
 xls_worker_load load={0}; xlsWorkerLoad(s->analysis,&load); xvalue* result=xrtValueObject();
 put(result,"runtime",xrtValueString(sv("compiler-xrt"))); put(result,"parses",xrtValueInt((int64)s->analysisStats.parses)); put(result,"cacheHits",xrtValueInt((int64)s->analysisStats.cacheHits));
 put(result,"documents",xrtValueInt((int64)s->analysisStats.documents)); put(result,"textBytes",xrtValueInt((int64)s->analysisStats.textBytes));
 put(result,"fullParses",xrtValueInt((int64)s->analysisStats.fullParses)); put(result,"fragmentParses",xrtValueInt((int64)s->analysisStats.fragmentParses));
 put(result,"reusedDeclarations",xrtValueInt((int64)s->analysisStats.reusedDeclarations)); put(result,"parsedBytes",xrtValueInt((int64)s->analysisStats.parsedBytes));
 put(result,"quickFixScans",xrtValueInt((int64)s->quickFixStats.scans));
 put(result,"quickFixProofs",xrtValueInt((int64)s->quickFixStats.proofs));
 put(result,"quickFixHits",xrtValueInt((int64)s->quickFixStats.hits));
 put(result,"workerThreadId",xrtValueInt((int64)s->analysisThread)); put(result,"ownerThreadId",xrtValueInt((int64)xrtThreadCurrentId()));
 put(result,"queued",xrtValueInt((int64)load.queued)); put(result,"running",xrtValueInt((int64)load.running)); put(result,"submitted",xrtValueInt((int64)load.submitted)); put(result,"completed",xrtValueInt((int64)load.completed)); put(result,"rejected",xrtValueInt((int64)load.rejected));
#ifdef XLS_COMPILER_XRT
 xls_module_stats stats;xlsModuleStoreStats(s->modules,&stats);xvalue* modules=xrtValueObject();put(modules,"enabled",xrtValueBool(s->modules!=NULL));
#define MODULE_STAT(field) put(modules,#field,xrtValueInt((int64)stats.field))
 MODULE_STAT(lookups);MODULE_STAT(hits);MODULE_STAT(misses);MODULE_STAT(published);MODULE_STAT(deduplicated);MODULE_STAT(evictions);MODULE_STAT(declined);MODULE_STAT(modules);MODULE_STAT(versions);MODULE_STAT(bytes);MODULE_STAT(registryBytes);MODULE_STAT(limit);
#undef MODULE_STAT
 put(result,"moduleStore",modules);
 xls_entity_stats entities;xvalue* registry=xrtValueObject();put(registry,"enabled",xrtValueBool(xlsModuleStoreEntityStats(s->modules,&entities)));
#define ENTITY_STAT(field) put(registry,#field,xrtValueInt((int64)entities.field))
 ENTITY_STAT(domains);ENTITY_STAT(entities);ENTITY_STAT(bytes);ENTITY_STAT(limit);ENTITY_STAT(hits);ENTITY_STAT(admitted);ENTITY_STAT(declined);
#undef ENTITY_STAT
 put(result,"entityStore",registry);
#endif
 response(s,id,result,0,NULL);
}
static void startCheckInContext(server* s,int index,const xvalue* id,int snapshots,int documentPull)
{
 if(s->analysisLeaseToken)return;
 document* d=&s->docs[index]; xide_model_error e={0};
 if(s->check) {
  /* An explicit snapshot check can take the request ID slot of the same
     native background check. A member-only pull uses a different entry. */
  if(id && snapshots && !s->cliDiagnostics && s->snapshotMode && !s->checkId && !s->cancelCode &&
     (s->checkForSemantic || s->checkForDiagnostics) && !s->checkForDiagnosticMember &&
     s->checkDocument==index && s->checkVersion==d->version && s->checkGeneration==d->generation &&
     s->checkBatchGeneration==s->generation) {
   s->checkId=xrtValueDeepClone(id);
   if(!s->checkId)response(s,id,NULL,-32603,"Unable to retain source check request.");
  } else if(id) response(s,id,NULL,-32001,"A source check is still stopping; retry after its response.");
  else s->pending=index;
  return;
 }
 if(s->catalog && d->binding<0) {
  const char* reason=d->binding==XIDE_ANALYSIS_AMBIGUOUS ? "The source belongs to multiple projects; select its analysis project." : "Cannot resolve configured analysis inputs.";
  if(id) response(s,id,NULL,-32602,reason);else diagnosticCheckFailed(s,index,-32602,reason);return;
 }
 if(s->catalog && !s->cliDiagnostics) snapshots=1;
 s->checkForDiagnosticMember=0;
 if(snapshots) {
  xide_language_analysis_options options={.nativeBackend=!s->cliDiagnostics,.wake=nativeWake,.user=s};
  if(!s->cliDiagnostics) {
   xls_analysis_document inputs[DOC_LIMIT]; size_t count=0;
   for(int i=0;i<DOC_LIMIT;++i) if(s->docs[i].uri) { document* in=&s->docs[i]; inputs[count++]=(xls_analysis_document){in->uri,in->path,in->content,in->identity,(uint64_t)((int64_t)in->version-INT_MIN)}; }
#ifdef XLS_COMPILER_XRT
   if(documentPull && d->binding==XIDE_ANALYSIS_PROJECT && d->context &&
      !xidePathLexicalEqual(d->path,xlsContextSpec(d->context)->entry)){
    xls_context_spec spec=*xlsContextSpec(d->context);
    spec.entry=d->path;spec.lists[XLS_CONTEXT_MEMBERS]=(xls_context_strings){0};
    xls_context* context=xlsContextCreate(&spec,16u*1024u*1024u,NULL);
    if(context)s->check=xideLanguageCheckStartWorkspaceDiagnostics(context,s->cache,s->compiler,s->semanticAnalysis,inputs,count,&options,&e);
    s->checkForDiagnosticMember=s->check!=NULL;
    xlsContextRelease(context);
   }else{
    s->check=xideLanguageCheckStartPooledSnapshot(s->catalog ? d->context : NULL,s->catalog!=NULL,
     s->cache,s->compiler,s->directory,s->semanticAnalysis,inputs,count,d->uri,&options,s->snapshotAdapters,&e);
   }
#else
   (void)documentPull;
   s->check=s->catalog ? xideLanguageCheckStartConfigured(d->context,s->cache,s->compiler,s->semanticAnalysis,inputs,count,d->uri,NULL,0,0,&options,&e) :
    xideLanguageCheckStartRetained(s->cache,s->compiler,s->directory,s->semanticAnalysis,inputs,count,d->uri,NULL,0,0,&options,&e);
#endif
  } else {
   xide_language_snapshot inputs[DOC_LIMIT]; size_t count=0;
   for(int i=0;i<DOC_LIMIT;++i) if(s->docs[i].uri) inputs[count++]=(xide_language_snapshot){s->docs[i].path,s->docs[i].text,s->docs[i].version};
   s->check=xideLanguageCheckStartSnapshotsEx(s->cache,s->compiler,s->directory,d->path,inputs,count,&options,&e);
  }
 } else s->check=xideLanguageCheckStart(s->cache,s->compiler,s->directory,d->path,d->text,d->version,&e);
 if(!s->check) { if(id) response(s,id,NULL,-32602,*e.message ? e.message : "Unable to start source check."); else fprintf(stderr,"xlang-ls: %s\n",e.message); return; }
#ifndef _WIN32
 xideLanguageCheckWakeOnRetirement(s->check,s->event);
#endif
 s->snapshotMode=snapshots; s->checkBatchGeneration=s->generation; s->checkForSemantic=s->checkForDiagnostics=0; clearPublished(s);
 s->checkDocument=index; s->checkVersion=d->version; s->checkGeneration=d->generation; s->checkId=id ? xrtValueDeepClone(id) : NULL; s->cancelCode=0; s->cancelReason=NULL;
 if(snapshots && s->automaticDiagnostics) ++s->diagnosticChecks;
}
static void startCheck(server* s,int index,const xvalue* id,int snapshots)
{startCheckInContext(s,index,id,snapshots,0);}
/* A cancelled guard is retired only once its worker has exited. At most one
   retained guard and one new check coexist; owner dispatch never waits on I/O. */
static void pollGuard(server* s)
{
 if(!s->guard) return;
 char reason[512]={0};
 if(!s->guardCancelled && xideLanguageCheckGuardState(s->guard,reason,sizeof(reason))==XIDE_GUARD_INVALID) {
  xvalue *out=xrtValueObject(),*p=xrtValueObject(); put(out,"jsonrpc",xrtValueString(sv("2.0"))); put(out,"method",xrtValueString(sv("xlang/diagnosticsInvalidated")));
  put(p,"checkId",xrtValueDeepClone(s->guardId)); put(p,"uri",xrtValueString(sv(s->guardUri))); put(p,"version",xrtValueInt(s->guardVersion)); put(p,"reason",xrtValueString(sv(reason))); put(out,"params",p); sendMessage(s,out); clearPublished(s);
 }
 if(s->guardCancelled && xideLanguageCheckWorkerFinished(s->guard)) {
  xideLanguageCheckDestroy(s->guard); s->guard=NULL; xrtValueRelease(s->guardId); s->guardId=NULL; free(s->guardUri); s->guardUri=NULL; s->guardCancelled=0;
 }
}
static void pollCheck(server* s)
{
 if(!s->check) return;
 char error[512]={0}; enum xide_check_state state=xideLanguageCheckState(s->check,error,sizeof(error)); if(state==XIDE_CHECK_RUNNING || s->guard) return;
 if(state!=XIDE_CHECK_READY && !xideLanguageCheckWorkerFinished(s->check)) return;
 if(state==XIDE_CHECK_READY && xideLanguageCheckGuardState(s->check,error,sizeof(error))==XIDE_GUARD_INVALID && !xideLanguageCheckWorkerFinished(s->check)) return;
 document* d=&s->docs[s->checkDocument]; int current=d->uri && d->generation==s->checkGeneration && d->version==s->checkVersion && (!s->snapshotMode || s->checkBatchGeneration==s->generation);
 if((s->cancelCode || !current) && !xideLanguageCheckWorkerFinished(s->check)) return;
 xvalue* result=current && !s->cancelCode && state==XIDE_CHECK_READY ? xideLanguageCheckEnvelope(s->check) : NULL;
 int automatic=s->checkForSemantic || s->checkForDiagnostics,background=s->checkForDiagnostics,semanticCode=0,indexed=0;
 int semanticDocument=s->checkDocument; unsigned long long semanticGeneration=s->checkBatchGeneration;
 const char* semanticReason=NULL;
 if(s->cancelCode || !current || state==XIDE_CHECK_CANCELLED) {
  semanticCode=s->cancelCode ? s->cancelCode : -32801; semanticReason=s->cancelReason ? s->cancelReason : "Document content changed.";
  if(s->checkId) response(s,s->checkId,NULL,semanticCode,semanticReason);
 }
 else if(state==XIDE_CHECK_READY && result) {
  if(s->catalog && !put(result,"analysisContext",configurationStamp(s,s->checkDocument))) {xrtValueRelease(result);result=NULL;semanticCode=-32603;semanticReason="Unable to stamp analysis configuration.";if(s->checkId) response(s,s->checkId,NULL,semanticCode,semanticReason);goto checkFinished;}
  xvalue* list=get(result,"diagnostics"); int published=0;
  if(s->checkId) put(result,"count",xrtValueInt((int64)xrtValueCount(list)));
  bool definitions=false; xrtValueGetBool(get(result,"semanticDefinitions"),&definitions); indexed=definitions;
  if(s->snapshotMode) {
   s->guardId=s->checkId ? xrtValueDeepClone(s->checkId) : xrtValueNull(); s->guardUri=copy(d->uri); s->guardVersion=d->version;
   published=s->guardId && s->guardUri && put(result,"checkId",xrtValueDeepClone(s->guardId));
   /* Finish all envelope writes before it can be shared with diagnostics. */
   if(published) published=s->automaticDiagnostics ? diagnosticCapture(s,s->checkDocument,s->check,result) : publishSnapshot(s,result);
   if(published) { s->guard=s->check; s->check=NULL; s->guardCancelled=0; }
   else { xrtValueRelease(s->guardId); s->guardId=NULL; free(s->guardUri); s->guardUri=NULL; }
  } else { if(!s->automaticDiagnostics) publish(s,d,xrtValueDeepClone(list)); published=1; }
  if(!published) { semanticCode=-32603; semanticReason="Unable to publish verified snapshot groups."; if(s->checkId) response(s,s->checkId,NULL,semanticCode,semanticReason); xrtValueRelease(result); result=NULL; }
  if(s->checkId && result) { response(s,s->checkId,result,0,NULL); result=NULL; }
 } else { semanticCode=-32603; semanticReason=*error ? error : "Unable to obtain verified diagnostics."; if(s->checkId) response(s,s->checkId,NULL,semanticCode,semanticReason); else fprintf(stderr,"xlang-ls: %s\n",error); }
checkFinished:
 if(background && current && semanticCode) diagnosticCheckFailed(s,semanticDocument,semanticCode,semanticReason);
 xrtValueRelease(result);
 if(s->check && !xideLanguageCheckWorkerFinished(s->check)) { xideLanguageCheckCancel(s->check); s->guard=s->check; s->check=NULL; s->guardCancelled=1; }
 xideLanguageCheckDestroy(s->check); s->check=NULL; xrtValueRelease(s->checkId); s->checkId=NULL;
 s->checkForSemantic=s->checkForDiagnostics=0;
 if(automatic) semanticCheckFinished(s,semanticDocument,semanticGeneration,current,semanticCode,semanticReason,indexed);
 else drainSemantic(s);
 if(s->pending>=0 && !s->shutdown && s->docs[s->pending].uri) { int i=s->pending; s->pending=-1; startCheck(s,i,NULL,0); } else s->pending=-1;
}
/* One cursor worker and one latest waiting request. Retire asynchronously. */
static void completionInvalidated(server* s,const char* reason)
{
 xvalue *out=xrtValueObject(),*p=xrtValueObject();
 put(out,"jsonrpc",xrtValueString(sv("2.0"))); put(out,"method",xrtValueString(sv("xlang/completionInvalidated")));
 put(p,"queryId",xrtValueDeepClone(s->completionId)); put(p,"uri",xrtValueString(sv(s->completionUri))); put(p,"version",xrtValueInt(s->completionVersion)); put(p,"reason",xrtValueString(sv(reason))); put(out,"params",p); sendMessage(s,out);
}
static void cancelCompletion(server* s,int code,const char* reason,int pending)
{
 if(s->completion && !s->completionCancelled) {
  if(!s->completionResponded) { response(s,s->completionId,NULL,code,reason); s->completionResponded=1; }
  else if(s->completionPublished) completionInvalidated(s,reason);
  s->completionCancelled=1; xideLanguageCheckCancel(s->completion);
 }
 if(pending && s->completionPendingId) { response(s,s->completionPendingId,NULL,code,reason); xrtValueRelease(s->completionPendingId); s->completionPendingId=NULL; }
}
/* Only start a successor after the cancelled guard has exited. A shared
 * worker with diagnostics or signature help could be held by a live guard.
 * Allocate each cursor worker only on the first request of that kind. */
static xtaskpool* cursorAdapter(xtaskpool** slot)
{
 if(!*slot) {
  xtaskpoolconfig config={.Threads=1,.QueueLimit=1};
  *slot=xrtTaskPoolCreate(&config);
 }
 return *slot;
}
static void startCompletion(server* s)
{
 if(s->completion || !s->completionPendingId || s->shutdown || s->analysisLeaseToken) return;
 int i=s->completionPendingDocument,entry=s->completionPendingEntry; document* d=&s->docs[i]; xide_model_error e={0};
 if(!d->uri || !s->docs[entry].uri || s->completionPendingGeneration!=s->generation || d->version!=s->completionPendingVersion) { response(s,s->completionPendingId,NULL,-32801,"Open-document cursor inputs changed before starting."); goto discard; }
 char* uri=copy(d->uri);
 if(!uri) { response(s,s->completionPendingId,NULL,-32603,"Unable to retain cursor input identity."); goto discard; }
 xide_language_completion_options options={.nativeBackend=!s->cliCompletion,.wake=nativeWake,.user=s,.completionWireFlags=s->completionWireFlags};
 if(s->catalog && s->docs[entry].binding<0) {free(uri);response(s,s->completionPendingId,NULL,-32602,"Completion needs an unambiguous configured project.");goto discard;}
 if(!s->cliCompletion) {
  xls_analysis_document inputs[DOC_LIMIT]; size_t count=0;
  for(int j=0;j<DOC_LIMIT;++j) if(s->docs[j].uri) { document* in=&s->docs[j]; inputs[count++]=(xls_analysis_document){in->uri,in->path,in->content,in->identity,(uint64_t)((int64_t)in->version-INT_MIN)}; }
  s->completion=xideLanguageCheckStartPooledCompletion(s->catalog ? s->docs[entry].context : NULL,s->catalog!=NULL,
   s->cache,s->compiler,s->directory,s->cursorAnalysis,inputs,count,s->catalog ? d->uri : s->docs[entry].uri,
   d->path,s->completionPendingLine,s->completionPendingCharacter,&options,cursorAdapter(&s->completionAdapter),&e);
 } else {
  xide_language_snapshot inputs[DOC_LIMIT]; size_t count=0;
  for(int j=0;j<DOC_LIMIT;++j) if(s->docs[j].uri) inputs[count++]=(xide_language_snapshot){s->docs[j].path,s->docs[j].text,s->docs[j].version};
  s->completion=xideLanguageCheckStartCompletionSnapshotsEx(s->cache,s->compiler,s->directory,s->docs[entry].path,inputs,count,d->path,s->completionPendingLine,s->completionPendingCharacter,&options,&e);
 }
 if(!s->completion) { free(uri); response(s,s->completionPendingId,NULL,-32603,*e.message ? e.message : "Unable to start cursor query."); goto discard; }
#ifndef _WIN32
 xideLanguageCheckWakeOnRetirement(s->completion,s->event);
#endif
 s->completionUri=uri; s->completionId=s->completionPendingId; s->completionPendingId=NULL;
 s->completionDocument=i;s->completionContextDocument=entry; s->completionVersion=d->version; s->completionGeneration=s->generation;
 s->completionResponded=s->completionPublished=s->completionCancelled=0; return;
discard: xrtValueRelease(s->completionPendingId); s->completionPendingId=NULL;
}
static void requestCompletion(server* s,const xvalue* id,const xvalue* params)
{
 int i=find(s,string(get(get(params,"textDocument"),"uri"))),entry=i,line=0,character=0,version=i>=0 ? s->docs[i].version : 0;
 const xvalue *requested=get(params,"version"),*entryDocument=get(params,"entryDocument"),*context=get(params,"context");
 const char* requestName=string(id); if(requestName && strlen(requestName)>65535) { response(s,id,NULL,-32602,"Completion request ID exceeds 64 KiB."); return; }
 if(entryDocument) entry=find(s,string(get(entryDocument,"uri")));
 if(i<0 || entry<0 || (requested && !integer(requested,&version)) || version!=s->docs[i].version || !integer(get(get(params,"position"),"line"),&line) || !integer(get(get(params,"position"),"character"),&character) || !validPosition(&s->docs[i],line,character)) { response(s,id,NULL,-32602,"Completion requires an open xlang document, a current version and a valid UTF-16 scalar position."); return; }
 if(i>=0 && xlsTextSize(s->docs[i].content)>=3 && !memcmp(s->docs[i].text,"\xef\xbb\xbf",3) && line==0 && character==0) { response(s,id,NULL,-32602,"Position precedes the source BOM."); return; }
 if(context) { int trigger=0; const xvalue* raw=get(context,"triggerCharacter"); const char* characterText=string(raw); if(!integer(get(context,"triggerKind"),&trigger) || trigger<1 || trigger>3 || (raw && (!characterText || !*characterText || strlen(characterText)>8)) || (trigger==2 && !characterText)) { response(s,id,NULL,-32602,"Completion context is invalid."); return; } }
 xvalue* captured=xrtValueDeepClone(id); if(!captured) { response(s,id,NULL,-32603,"Unable to retain completion request."); return; }
 cancelCompletion(s,-32800,"Cursor query superseded by a newer request.",1);
 s->completionPendingId=captured; s->completionPendingDocument=i; s->completionPendingEntry=entry; s->completionPendingVersion=version; s->completionPendingLine=line; s->completionPendingCharacter=character; s->completionPendingGeneration=s->generation;
 startCompletion(s);
}
static void pollCompletion(server* s)
{
 if(s->completion) {
  char error[512]={0}; enum xide_check_state state=xideLanguageCheckState(s->completion,error,sizeof(error));
  if(!s->completionCancelled && (s->completionGeneration!=s->generation || !s->docs[s->completionDocument].uri || s->docs[s->completionDocument].version!=s->completionVersion)) cancelCompletion(s,-32801,"Cursor input set is no longer current.",0);
  char guardError[512]={0};
  if(!s->completionCancelled && xideLanguageCheckGuardState(s->completion,guardError,sizeof(guardError))==XIDE_GUARD_INVALID) cancelCompletion(s,-32801,*guardError ? guardError : "Cursor source guard invalidated.",0);
  if(!s->completionCancelled && !s->completionResponded && state!=XIDE_CHECK_RUNNING) {
   xvalue* result=xideLanguageCheckTakeCursorResult(s->completion);
   if(state==XIDE_CHECK_READY && result && (!s->catalog || put(result,"analysisContext",configurationStamp(s,s->completionContextDocument))) && put(result,"queryId",xrtValueDeepClone(s->completionId))) { response(s,s->completionId,result,0,NULL); result=NULL; s->completionPublished=1; }
   else { response(s,s->completionId,NULL,state==XIDE_CHECK_CANCELLED ? -32800 : -32603,*error ? error : "Unable to obtain verified cursor facts."); s->completionCancelled=1; xideLanguageCheckCancel(s->completion); }
   xrtValueRelease(result); s->completionResponded=1;
  }
  if(s->completionCancelled && xideLanguageCheckWorkerFinished(s->completion)) {
   xideLanguageCheckDestroy(s->completion); s->completion=NULL; xrtValueRelease(s->completionId); s->completionId=NULL; free(s->completionUri); s->completionUri=NULL; s->completionCancelled=s->completionResponded=s->completionPublished=0;
  }
 }
 startCompletion(s);
}
static void signatureInvalidated(server* s,const char* reason)
{
 xvalue *out=xrtValueObject(),*p=xrtValueObject();
 put(out,"jsonrpc",xrtValueString(sv("2.0"))); put(out,"method",xrtValueString(sv("xlang/signatureInvalidated")));
 put(p,"queryId",xrtValueDeepClone(s->signatureId)); put(p,"uri",xrtValueString(sv(s->signatureUri))); put(p,"version",xrtValueInt(s->signatureVersion)); put(p,"reason",xrtValueString(sv(reason))); put(out,"params",p); sendMessage(s,out);
}
static void cancelSignature(server* s,int code,const char* reason,int pending)
{
 if(s->signature && !s->signatureCancelled) {
  if(!s->signatureResponded) { response(s,s->signatureId,NULL,code,reason); s->signatureResponded=1; }
  else if(s->signaturePublished) signatureInvalidated(s,reason);
  s->signatureCancelled=1; xideLanguageCheckCancel(s->signature);
 }
 if(pending && s->signaturePendingId) { response(s,s->signaturePendingId,NULL,code,reason); xrtValueRelease(s->signaturePendingId); s->signaturePendingId=NULL; }
}
static void startSignature(server* s)
{
 if(s->signature || !s->signaturePendingId || s->shutdown || s->analysisLeaseToken) return;
 int i=s->signaturePendingDocument,entry=s->signaturePendingEntry; document* d=&s->docs[i]; xide_model_error e={0};
 if(!d->uri || !s->docs[entry].uri || s->signaturePendingGeneration!=s->generation || d->version!=s->signaturePendingVersion) { response(s,s->signaturePendingId,NULL,-32801,"Open-document cursor inputs changed before starting."); goto discard; }
 char* uri=copy(d->uri);
 if(!uri) { response(s,s->signaturePendingId,NULL,-32603,"Unable to retain cursor input identity."); goto discard; }
 xide_language_analysis_options options={.nativeBackend=1,.wake=nativeWake,.user=s};
 if(s->catalog && s->docs[entry].binding<0){free(uri);response(s,s->signaturePendingId,NULL,-32602,"Signature query needs an unambiguous configured project.");goto discard;}
 xls_analysis_document inputs[DOC_LIMIT];size_t count=0;
 for(int j=0;j<DOC_LIMIT;++j)if(s->docs[j].uri){document* in=&s->docs[j];inputs[count++]=(xls_analysis_document){in->uri,in->path,in->content,in->identity,(uint64_t)((int64_t)in->version-INT_MIN)};}
 s->signature=xideLanguageCheckStartPooledSignature(s->catalog ? s->docs[entry].context : NULL,s->catalog!=NULL,s->cache,s->compiler,
  s->catalog ? xlsContextSpec(s->docs[entry].context)->directory : s->directory,s->signatureAnalysis,inputs,count,
  s->catalog ? d->uri : s->docs[entry].uri,d->path,s->signaturePendingLine,s->signaturePendingCharacter,s->signatureFlags,
  &options,cursorAdapter(&s->signatureAdapter),&e);
 if(!s->signature) { free(uri); response(s,s->signaturePendingId,NULL,-32603,*e.message ? e.message : "Unable to start cursor query."); goto discard; }
#ifndef _WIN32
 xideLanguageCheckWakeOnRetirement(s->signature,s->event);
#endif
 s->signatureUri=uri; s->signatureId=s->signaturePendingId; s->signaturePendingId=NULL;
 s->signatureDocument=i;s->signatureContextDocument=entry; s->signatureVersion=d->version; s->signatureGeneration=s->generation;
 s->signatureResponded=s->signaturePublished=s->signatureCancelled=0; return;
discard: xrtValueRelease(s->signaturePendingId); s->signaturePendingId=NULL;
}
static void requestSignature(server* s,const xvalue* id,const xvalue* params)
{
 int i=find(s,string(get(get(params,"textDocument"),"uri"))),entry=i,line=0,character=0,version=i>=0 ? s->docs[i].version : 0;
 const xvalue *requested=get(params,"version"),*entryDocument=get(params,"entryDocument"),*context=get(params,"context");
 const char* requestName=string(id); if(requestName && strlen(requestName)>65535) { response(s,id,NULL,-32602,"Signature request ID exceeds 64 KiB."); return; }
 if(entryDocument) entry=find(s,string(get(entryDocument,"uri")));
 if(i<0 || entry<0 || (requested && !integer(requested,&version)) || version!=s->docs[i].version || !integer(get(get(params,"position"),"line"),&line) || !integer(get(get(params,"position"),"character"),&character) || !validPosition(&s->docs[i],line,character)) { response(s,id,NULL,-32602,"Signature requires an open xlang document, a current version and a valid UTF-16 scalar position."); return; }
 if(i>=0 && xlsTextSize(s->docs[i].content)>=3 && !memcmp(s->docs[i].text,"\xef\xbb\xbf",3) && line==0 && character==0) { response(s,id,NULL,-32602,"Position precedes the source BOM."); return; }
 if(!xlsSignatureHelpContextValid(context)){response(s,id,NULL,-32602,"Signature help context is invalid.");return;}
 xvalue* captured=xrtValueDeepClone(id); if(!captured) { response(s,id,NULL,-32603,"Unable to retain signature request."); return; }
 cancelSignature(s,-32800,"Cursor query superseded by a newer request.",1);
 s->signaturePendingId=captured; s->signaturePendingDocument=i; s->signaturePendingEntry=entry; s->signaturePendingVersion=version; s->signaturePendingLine=line; s->signaturePendingCharacter=character; s->signaturePendingGeneration=s->generation;
 startSignature(s);
}
static void pollSignature(server* s)
{
 if(s->signature) {
  char error[512]={0}; enum xide_check_state state=xideLanguageCheckState(s->signature,error,sizeof(error));
  if(!s->signatureCancelled && (s->signatureGeneration!=s->generation || !s->docs[s->signatureDocument].uri || s->docs[s->signatureDocument].version!=s->signatureVersion)) cancelSignature(s,-32801,"Cursor input set is no longer current.",0);
  char guardError[512]={0};
  if(!s->signatureCancelled && xideLanguageCheckGuardState(s->signature,guardError,sizeof(guardError))==XIDE_GUARD_INVALID) cancelSignature(s,-32801,*guardError ? guardError : "Cursor source guard invalidated.",0);
  if(!s->signatureCancelled && !s->signatureResponded && state!=XIDE_CHECK_RUNNING) {
   xvalue* result=xideLanguageCheckTakeCursorResult(s->signature);
   if(state==XIDE_CHECK_READY && result && (xrtValueType(result)==XVALUE_NULL || ((!s->catalog || put(result,"analysisContext",configurationStamp(s,s->signatureContextDocument))) && put(result,"queryId",xrtValueDeepClone(s->signatureId))))) {
    int empty=xrtValueType(result)==XVALUE_NULL;response(s,s->signatureId,result,0,NULL);result=NULL;s->signaturePublished=!empty;
    if(empty){s->signatureCancelled=1;xideLanguageCheckCancel(s->signature);}
   }
   else { response(s,s->signatureId,NULL,state==XIDE_CHECK_CANCELLED ? -32800 : -32603,*error ? error : "Unable to obtain verified cursor facts."); s->signatureCancelled=1; xideLanguageCheckCancel(s->signature); }
   xrtValueRelease(result); s->signatureResponded=1;
  }
  if(s->signatureCancelled && xideLanguageCheckWorkerFinished(s->signature)) {
   xideLanguageCheckDestroy(s->signature); s->signature=NULL; xrtValueRelease(s->signatureId); s->signatureId=NULL; free(s->signatureUri); s->signatureUri=NULL; s->signatureCancelled=s->signatureResponded=s->signaturePublished=0;
  }
 }
 startSignature(s);
}
/* These handlers serialize owner state without starting analysis jobs. */
static int stateObservation(const char* method)
{
 if(!method || strncmp(method,"xlang/",6))return 0;
 const char* name=method+6;
 return !strcmp(name,"inputState") || !strcmp(name,"analysisStats") || !strcmp(name,"diagnosticStats") ||
  !strcmp(name,"workspaceSymbolStats") || !strcmp(name,"referenceStats") || !strcmp(name,"workspaceDiscoveryState");
}
static int receive(xvalue* value,size_t length,void* user)
{
 server* s=user; message* m=calloc(1,sizeof(*m));
 if(!m)return 0;
 m->value=value; m->size=length;
 const char* method=string(get(value,"method"));
 m->input=method && (!strcmp(method,"textDocument/didOpen") || !strcmp(method,"textDocument/didChange") || !strcmp(method,"textDocument/didClose") || !strcmp(method,"textDocument/didSave") || !strcmp(method,"workspace/didChangeWatchedFiles") || !strcmp(method,"workspace/didChangeWorkspaceFolders") || !strcmp(method,"workspace/didChangeConfiguration") || !strcmp(method,"xlang/configureAnalysis"));
 m->observation=stateObservation(method) && validId(get(value,"id"));
 serverLock(&s->lock); int okay=s->queueCount<256 && length<=QUEUE_LIMIT-s->queueBytes;
 if(okay) { if(s->tail) s->tail->next=m; else s->head=m; s->tail=m; s->queueBytes+=length; ++s->queueCount; s->queueInputs+=(size_t)m->input; s->queueObservations+=(size_t)m->observation; serverSignal(s->event); }
 serverUnlock(&s->lock);
 /* A rejected frame still belongs to the stream. Charge the original UTF-8
    body bytes on admission, including for notifications deferred by a lease. */
 if(!okay)free(m);
 return okay;
}
static void readerFinished(void* user,const char* error)
{
 server* s=user;
 if(error)fprintf(stderr,"xlang-ls: %s\n",error);
 serverLock(&s->lock); s->eof=1; s->readFailed=error!=NULL; serverSignal(s->event); serverUnlock(&s->lock);
}
static xide_path_key* newDocumentPathKey(const server* s,const char* path)
{
 xide_path_key* key=xidePathLexicalKey(path);
 if(!key)return NULL;
 const char* peers[DOC_LIMIT];size_t count=0;
 for(int i=0;i<DOC_LIMIT;++i)if(s->docs[i].uri) {
  if(!xidePathNativeKeyCompare(key,s->docs[i].pathKey)){free(key);return NULL;}
  peers[count++]=s->docs[i].path;
 }
#ifdef XLS_COMPILER_XRT
 int distinct=xidePathDistinctFrom(path,peers,count);
#else
 int distinct=1;
 for(size_t i=0;distinct && i<count;++i)distinct=!xidePathEqual(path,peers[i]);
#endif
 if(!distinct){free(key);return NULL;}
 return key;
}
static void documents(server* s,const char* method,const xvalue* params)
{
 if(s->inputSerial==ULLONG_MAX || s->generation==ULLONG_MAX) {s->writeFailed=1;return;}
 const xvalue* item=get(params,"textDocument"); const char* uri=string(get(item,"uri")); int i=find(s,uri);
 if(!strcmp(method,"textDocument/didOpen")) {
  xstrview text={0};const char* language=string(get(item,"languageId"));int version=0;
  if(!uri || i>=0 || !language || strcmp(language,"xlang") || !xrtValueGetString(get(item,"text"),&text) ||
     text.Size>TEXT_LIMIT || text.Size>TOTAL_LIMIT-s->textBytes || !integer(get(item,"version"),&version))goto invalid;
  for(i=0;i<DOC_LIMIT && s->docs[i].uri;++i) {} if(i==DOC_LIMIT) goto invalid;
  xide_model_error e={0}; char* path=xideLspUriToPath(uri,&e); if(!path || !xidePathHasExtension(path,".xl")) { free(path); goto invalid; }
  xide_path_key* key=newDocumentPathKey(s,path);if(!key){free(path);goto invalid;}
  xls_text* content=xlsTextCreate(text.Data,text.Size,TEXT_LIMIT,NULL); char* name=copy(uri);
  unsigned char uriHash[32];
  if(!content || !name || !xlsInputStateUri(uri,uriHash)) { free(path); free(key); xlsTextRelease(content); free(name); goto invalid; }
  unsigned long long generation=++s->generation;
  s->docs[i]=(document){.uri=name,.path=path,.pathKey=key,.text=xlsTextData(content),.content=content,.version=version,.generation=generation,.identity=generation};s->docs[i].context=bindAnalysis(s->catalog,path,&s->docs[i].binding); memcpy(s->docs[i].uriHash,uriHash,32); s->textBytes+=xlsTextSize(content);++s->inputSerial; cancelCompletion(s,-32801,"Open-document cursor input set changed.",1);cancelSignature(s,-32801,"Open-document cursor input set changed.",1); if(s->check && s->snapshotMode) cancel(s,-32801,"Open-document snapshot set changed."); clearPublished(s); diagnosticInput(s,i,path,1); return;
 }
 if(i<0) goto invalid;
 document* d=&s->docs[i];
 if(!strcmp(method,"textDocument/didClose")) {
  ++s->inputSerial;cancelNative(s,i,-32800,"Document closed.");cancelSemantic(s,i,-32800,"Document closed.");
  cancelCompletion(s,-32800,"Document closed.",1);cancelSignature(s,-32800,"Document closed.",1);
  if(s->check && (s->snapshotMode || s->checkDocument==i))cancel(s,-32800,"Document closed.");
  if(s->pending==i)s->pending=-1;
  clearPublishedAndDocument(s,d);++s->generation;diagnosticInput(s,-1,d->path,1);clearDocument(s,i);
  s->diagnosticDue[i]=0;s->diagnosticFailed[i]=0;retireClosedEditors(s);return;
 }
 if(!strcmp(method,"textDocument/didChange")) {
  const xvalue* changes=get(params,"contentChanges"); int version=0;
  if(!integer(get(item,"version"),&version) || version<=d->version || !changes || xrtValueType(changes)!=XVALUE_ARRAY || xrtValueCount(changes)>1024) goto invalid;
  xarray edits; if(!xrtArrayInit(&edits,sizeof(xls_text_edit))) goto invalid;
  int okay=1;
  for(size_t j=0;j<xrtValueCount(changes) && okay;++j) {
   const xvalue* change=xrtValueArrayGet(changes,j);xstrview text={0};
   if(!xrtValueGetString(get(change,"text"),&text)){okay=0;break;}
   const xvalue *range=get(change,"range"),*length=get(change,"rangeLength");
   xls_text_edit edit={.text=text.Data,.length=text.Size,.hasRange=range!=NULL,.hasRangeLength=length!=NULL};
   if(range) {
    const xvalue *start=get(range,"start"),*end=get(range,"end"); int sl=0,sc=0,el=0,ec=0;
    okay=integer(get(start,"line"),&sl) && integer(get(start,"character"),&sc) && integer(get(end,"line"),&el) && integer(get(end,"character"),&ec) && sl>=0 && sc>=0 && el>=0 && ec>=0;
    if(okay) { edit.start=(xls_position){(size_t)sl,(size_t)sc}; edit.end=(xls_position){(size_t)el,(size_t)ec}; }
   }
   if(length) { int units=0; okay=okay && integer(length,&units) && units>=0; if(okay) edit.rangeLength=(size_t)units; }
   if(okay) okay=xrtArrayPush(&edits,&edit);
  }
  xls_text* content=okay ? xlsTextApply(d->content,(const xls_text_edit*)edits.Data,edits.Count,TEXT_LIMIT,NULL) : NULL;
  xrtArrayUnit(&edits);
  if(!content) goto invalid;
  if(xlsTextSize(content)>TOTAL_LIMIT-(s->textBytes-xlsTextSize(d->content))) { xlsTextRelease(content); goto invalid; }
  if(s->check && (s->snapshotMode || s->checkDocument==i)) cancel(s,-32801,"Document content changed.");
  cancelCompletion(s,-32801,"Open-document cursor content changed.",1);cancelSignature(s,-32801,"Open-document cursor content changed.",1);
  cancelNative(s,i,-32801,"Native analysis document changed.");
  cancelSemantic(s,i,-32801,"Semantic analysis document changed.");
  s->textBytes=s->textBytes-xlsTextSize(d->content)+xlsTextSize(content); xlsTextRelease(d->content); d->content=content; d->text=xlsTextData(content); d->version=version; d->generation=++s->generation;++s->inputSerial; clearPublishedAndDocument(s,d); diagnosticInput(s,i,d->path,0); return;
 }
 if(!strcmp(method,"textDocument/didSave")) {
  const xvalue* supplied=get(params,"text");xstrview text={0};
  if(supplied && (!xrtValueGetString(supplied,&text) || text.Size!=xlsTextSize(d->content) ||
                 (text.Size && memcmp(text.Data,d->text,text.Size))))goto invalid;
  ++s->inputSerial;if(s->automaticDiagnostics) {
   ++s->generation; if(s->check && s->snapshotMode) cancel(s,-32801,"Saved inputs changed.");
   cancelCompletion(s,-32801,"Saved input visibility changed.",1);cancelSignature(s,-32801,"Saved input visibility changed.",1); clearPublished(s); diagnosticInput(s,i,d->path,0);
  } else if(s->checkOnSave) startCheck(s,i,NULL,0);
  return;
 }
invalid: fprintf(stderr,"xlang-ls: rejected %s notification.\n",method);
}
enum { SEMANTIC_TYPE_DEFINITION=7, SEMANTIC_IMPLEMENTATION, SEMANTIC_INLAY_TYPES, SEMANTIC_DOCUMENT_LINKS };
static int semanticTokenQuery(int kind) { return kind>=4 && kind<=6; }
static int semanticRangeJob(int kind) { return semanticTokenQuery(kind) || kind==SEMANTIC_INLAY_TYPES; }
#ifdef XLS_COMPILER_XRT
#include "server/semantic_tokens.inc"
#endif
static void releaseSemantic(semantic_request* request)
{
 xrtValueRelease(request->id);xrtValueRelease(request->bindingId);
#ifdef XLS_COMPILER_XRT
 xideSemanticTokenJobCancel(request->tokenJob);xideTokenDataRelease(request->tokenPrevious);
#endif
 memset(request,0,sizeof(*request));
}
static int semanticCurrent(server* s,const semantic_request* request)
{
 document* d=&s->docs[request->document];
 return d->uri && d->identity==request->identity && d->version==request->version && s->generation==request->generation &&
  (!request->bound || !request->id || (s->guard && !s->guardCancelled && request->bindingId && sameId(request->bindingId,s->guardId)));
}
static xvalue* semanticResult(server* s,semantic_request* request,int importsOnly)
{
 request->waitingNavigation=request->navigationFailed=request->failureCode=0;
 if(!s->guard || s->guardCancelled) return NULL;
 document* d=&s->docs[request->document];
 if(s->catalog && (d->binding<0 || ((!request->bound || d->binding==XIDE_ANALYSIS_PROJECT) && !xideLanguageCheckMatchesContext(s->guard,d->context)))) return NULL;
#ifndef XLS_COMPILER_XRT
 if(importsOnly)return NULL;
#else
 if(request->kind==SEMANTIC_DOCUMENT_LINKS || request->kind==0){
  xls_position cursor={(size_t)request->line,(size_t)request->character};
  xvalue* imports=xideLanguageCheckImports(s->guard,d->path,request->version,
   request->kind==0 ? &cursor : NULL,s->definitionInputProof,&request->navigationFailed,&request->waitingNavigation);
  if(imports || request->navigationFailed || request->waitingNavigation || request->kind==SEMANTIC_DOCUMENT_LINKS)return imports;
 }
 if(importsOnly)return NULL;
 if(semanticRangeJob(request->kind))return tokenResult(s,request);
 int prepared=request->kind==2 ? xideLanguageCheckPrepareSymbols(s->guard,d->path,request->version,NULL,0) :
  request->kind!=3 ? xideLanguageCheckPreparePointNavigation(s->guard,d->path,request->version,NULL,0) : xideLanguageCheckPrepareNavigation(s->guard,d->path,request->version,NULL,0);
 if(prepared!=1){request->waitingNavigation=prepared==0;request->navigationFailed=prepared==-1;return NULL;}
 if(request->kind==SEMANTIC_TYPE_DEFINITION)
  return xideLanguageCheckTypeDefinition(s->guard,d->path,request->version,request->line,request->character,s->definitionInputProof);
 if(request->kind==SEMANTIC_IMPLEMENTATION){
  xvalue* out=xideLanguageCheckImplementations(s->guard,d->path,request->version,request->line,request->character,s->implementationInputProof);
  if(!out && xideLanguageCheckGuardState(s->guard,NULL,0)==XIDE_GUARD_RUNNING)request->navigationFailed=1;
  return out;
 }
#endif
 if(request->kind==2){
  xvalue* out=xideLanguageCheckDocumentSymbolsForClient(s->guard,d->path,request->version,s->hierarchicalSymbols ? NULL : d->uri);
  /* A current checked owner with no complete symbol result has hit a
     resource/serialization failure. Do not retry it as another analysis. */
  if(!out && xideLanguageCheckGuardState(s->guard,NULL,0)==XIDE_GUARD_RUNNING)request->navigationFailed=1;
  return out;
 }
 return request->kind==3 ? xideLanguageCheckDocumentHighlights(s->guard,d->path,request->version,request->line,request->character) :
  request->kind==1 ? xideLanguageCheckHover(s->guard,d->path,request->version,request->line,request->character) :
  s->definitionInputProof ? xideLanguageCheckDefinitionWithProof(s->guard,d->path,request->version,request->line,request->character) :
  xideLanguageCheckDefinition(s->guard,d->path,request->version,request->line,request->character);
}
static void cancelUnusedSemanticCheck(server* s)
{
 if(!s->check || !s->checkForSemantic || s->checkForDiagnostics || s->checkId || s->cancelCode) return;
 for(size_t i=0;i<DOC_LIMIT;++i) if(s->semantic[i].id && s->semantic[i].started) return;
 cancel(s,-32800,"No pending semantic request needs this analysis.");
}
static void cancelSemantic(server* s,int index,int code,const char* reason)
{
 for(size_t i=0;i<DOC_LIMIT;++i) if(s->semantic[i].id && (index<0 || s->semantic[i].document==index)) {
  response(s,s->semantic[i].id,NULL,code,reason); releaseSemantic(&s->semantic[i]);
 }
 cancelUnusedSemanticCheck(s);
}
static void drainSemantic(server* s)
{
#ifdef XLS_COMPILER_XRT
 collectTokenJobs(s);
#endif
 if(s->analysisLeaseToken)return;
 for(size_t i=0;i<DOC_LIMIT;++i) {
  semantic_request* request=&s->semantic[i]; if(!request->id) continue;
  if(!semanticCurrent(s,request)) { response(s,request->id,NULL,-32801,"Semantic request inputs changed."); releaseSemantic(request); continue; }
  xvalue* result=semanticResult(s,request,0);
  if(result) { response(s,request->id,result,0,NULL); releaseSemantic(request); }
  else if(request->navigationFailed){response(s,request->id,NULL,request->failureCode?request->failureCode:-32603,"Unable to construct current semantic result.");releaseSemantic(request);}
 }
}
static void semanticCheckFinished(server* s,int index,unsigned long long generation,int current,int code,const char* reason,int indexed)
{
 for(size_t i=0;i<DOC_LIMIT;++i) {
  semantic_request* request=&s->semantic[i];
  if(!request->id || !request->started || request->document!=index || request->generation!=generation) continue;
  if(code || !current || !semanticCurrent(s,request)) response(s,request->id,NULL,code ? code : -32801,reason ? reason : "Semantic request inputs changed.");
  else if(!s->guard || s->guardCancelled || xideLanguageCheckGuardState(s->guard,NULL,0)==XIDE_GUARD_INVALID)
   response(s,request->id,NULL,-32801,"Analyzed semantic inputs are no longer current.");
  else {
   /* Resolution precedes type checking. A failed check can answer imports
      from its own verified graph, never from a previous typed snapshot. */
   xvalue* result=NULL;
   if(indexed || request->kind==0 || request->kind==SEMANTIC_DOCUMENT_LINKS)
    result=semanticResult(s,request,!indexed);
   if(!indexed && !result && !request->navigationFailed && !request->waitingNavigation)
    result=(request->kind==2 || request->kind==SEMANTIC_DOCUMENT_LINKS) ? xrtValueArray() : xrtValueNull();
   if(request->waitingNavigation){request->started=0;continue;}
   if(request->navigationFailed){response(s,request->id,NULL,request->failureCode?request->failureCode:-32603,"Unable to construct current semantic result.");releaseSemantic(request);continue;}
   response(s,request->id,result,result ? 0 : indexed ? -32801 : -32603,result ? NULL : "Semantic result is unavailable.");
  }
  releaseSemantic(request);
 }
 drainSemantic(s);
}
static void pollSemantic(server* s)
{
 drainSemantic(s); cancelUnusedSemanticCheck(s);
 if(s->check || s->shutdown || s->analysisLeaseToken) return;
 semantic_request* next=NULL;
 for(size_t i=0;i<DOC_LIMIT;++i) if(s->semantic[i].id && !s->semantic[i].waitingNavigation && (!next || s->semantic[i].order<next->order)) next=&s->semantic[i];
 if(!next) return;
 int index=next->document; startCheck(s,index,NULL,1);
 if(!s->check) { cancelSemantic(s,index,-32603,"Unable to start current semantic analysis."); return; }
 s->checkForSemantic=1;
 s->checkForDiagnostics=s->automaticDiagnostics;
 for(size_t i=0;i<DOC_LIMIT;++i) if(s->semantic[i].id && s->semantic[i].document==index && semanticCurrent(s,&s->semantic[i])) s->semantic[i].started=1;
}
static void semanticQuery(server* s,const xvalue* id,const xvalue* params,int query)
{
 int i=find(s,string(get(get(params,"textDocument"),"uri"))),version=i>=0 ? s->docs[i].version : 0,line=0,character=0; const xvalue* batch=get(params,"checkId"),*suppliedVersion=get(params,"version");
 const char* namedId=string(id);
 if(namedId && strlen(namedId)>65535) { response(s,id,NULL,-32602,"Semantic request ID exceeds 64 KiB."); return; }
 int point=query!=2 && query!=SEMANTIC_DOCUMENT_LINKS && !semanticRangeJob(query);
 if(i<0 || (suppliedVersion && !integer(suppliedVersion,&version)) || version!=s->docs[i].version || (point && (!integer(get(get(params,"position"),"line"),&line) || line<0 || !integer(get(get(params,"position"),"character"),&character) || character<0)) || (batch && !validId(batch))) { response(s,id,NULL,-32602,"Open document and valid UTF-16 position are required; supplied version/checkId must be current."); return; }
 if(point && !validPosition(&s->docs[i],line,character)) { response(s,id,NULL,-32602,"Position is not a UTF-16 scalar boundary."); return; }
 if(s->catalog && s->docs[i].binding<0) {response(s,id,NULL,-32602,"Semantic queries need an unambiguous configured analysis project.");return;}
 if(batch && (!s->guard || s->guardCancelled || !sameId(batch,s->guardId))) { response(s,id,NULL,-32801,"Checked compilation is no longer current."); return; }
#ifdef XLS_COMPILER_XRT
 xide_token_request token={0};
 if(semanticRangeJob(query)){
  if(semanticTokenQuery(query) && (!s->tokenLegend.enabled || (query==4 && !s->tokenLegend.full) || (query==5 && !s->tokenLegend.range) || (query==6 && !s->tokenLegend.delta))){response(s,id,NULL,-32601,"Semantic token request was not negotiated.");return;}
  if(!tokenOptions(s,i,query,params,&token)){response(s,id,NULL,-32602,query==SEMANTIC_INLAY_TYPES?"Inlay hint range is invalid.":"Semantic token range/resultId is invalid.");return;}
 }
#endif
 size_t slot=DOC_LIMIT;
 for(size_t j=0;j<DOC_LIMIT;++j) {
  if(s->semantic[j].id && sameId(s->semantic[j].id,id)) { releaseSemantic(&s->semantic[j]); response(s,id,NULL,-32600,"Request ID is already active."); cancelUnusedSemanticCheck(s); return; }
  if(!s->semantic[j].id && slot==DOC_LIMIT) slot=j;
 }
#ifdef XLS_COMPILER_XRT
 if(query==SEMANTIC_INLAY_TYPES && token.range.startLine==token.range.endLine && token.range.startCharacter==token.range.endCharacter){
  xvalue* empty=xrtValueArray();
  response(s,id,empty,empty?0:-32603,empty?NULL:"Unable to construct an empty inlay hint result.");
  return;
 }
#endif
 semantic_request captured={.document=i,.version=version,.line=line,.character=character,.kind=query,
  .identity=s->docs[i].identity,.generation=s->generation,.order=++s->semanticOrder,.bound=batch!=NULL};
#ifdef XLS_COMPILER_XRT
 if(semanticRangeJob(query)){captured.token=token;if(query==6)captured.tokenPrevious=previousTokenData(s,i,string(get(params,"previousResultId")));}
#endif
 xvalue* result=semanticResult(s,&captured,0);
 if(result) { response(s,id,result,0,NULL);releaseSemantic(&captured); return; }
 if(captured.navigationFailed){response(s,id,NULL,captured.failureCode?captured.failureCode:-32603,"Unable to construct current semantic result.");releaseSemantic(&captured);return;}
 if((batch || s->cliDiagnostics) && !captured.waitingNavigation) { response(s,id,NULL,-32801,"No current semantic index; run a successful source check first.");releaseSemantic(&captured); return; }
 if(slot==DOC_LIMIT) { response(s,id,NULL,-32001,"The semantic request queue is full.");releaseSemantic(&captured); return; }
 captured.id=xrtValueDeepClone(id);
 if(!captured.id) { response(s,id,NULL,-32603,"Unable to retain semantic request.");releaseSemantic(&captured); return; }
 if(batch){captured.bindingId=xrtValueDeepClone(batch);if(!captured.bindingId){releaseSemantic(&captured);response(s,id,NULL,-32603,"Unable to retain checked navigation binding.");return;}}
 captured.started=s->check && !s->checkForDiagnosticMember && (s->checkForSemantic || s->checkForDiagnostics) && !s->cancelCode && s->checkDocument==i && s->checkBatchGeneration==s->generation;
 s->semantic[slot]=captured;
}
#include "server/diagnostic_pull.inc"
#include "server/automatic_diagnostics.inc"
/* Adopt prepared immutable metadata. No manifest/source/directory IO here. */
static int installAnalysis(server* s,xide_analysis_catalog* catalog,const xvalue* value,int64 epoch,xide_model_error* error)
{
 if(s->generation==ULLONG_MAX || s->inputSerial==ULLONG_MAX){snprintf(error->message,sizeof(error->message),"Analysis input revision exhausted.");return 0;}
 xls_context* contexts[DOC_LIMIT]={0};int bindings[DOC_LIMIT]={0};int okay=1;
 for(size_t i=0;i<DOC_LIMIT && okay;++i) if(s->docs[i].uri) {contexts[i]=bindAnalysis(catalog,s->docs[i].path,bindings+i);okay=bindings[i]!=XIDE_ANALYSIS_ERROR;}
 if(!okay) {for(size_t i=0;i<DOC_LIMIT;++i) xlsContextRelease(contexts[i]);snprintf(error->message,sizeof(error->message),"Cannot prepare open-document analysis bindings.");return 0;}
 if(s->initialized) {
  ++s->generation;++s->inputSerial;s->pending=-1;
  diagnosticWorkspaceChanged(s);
  cancel(s,-32801,"Analysis configuration changed.");cancelSemantic(s,-1,-32801,"Analysis configuration changed.");cancelCompletion(s,-32801,"Analysis configuration changed.",1);cancelSignature(s,-32801,"Analysis configuration changed.",1);clearPublished(s);
  if(s->automaticDiagnostics) diagnosticResetState(s,NULL);
 }
 for(size_t i=0;i<DOC_LIMIT;++i) {xlsContextRelease(s->docs[i].context);s->docs[i].context=contexts[i];s->docs[i].binding=bindings[i];}
 xide_analysis_catalog* retained=xideAnalysisCatalogRetain(catalog);xvalue* retainedValue=xrtValueRetain(value);
 xideAnalysisCatalogDestroy(s->catalog);s->catalog=retained;xrtValueRelease(s->catalogValue);s->catalogValue=retainedValue;s->configurationEpoch=epoch;
#ifdef XLS_COMPILER_XRT
 s->renameWorkspaceDirty=0;
#endif
 return 1;
}
static int configureAnalysis(server* s,const xvalue* value,xide_model_error* error)
{
 int64 epoch=0;
 if(xrtValueType(value)!=XVALUE_OBJECT || xrtValueCount(value)!=2 || !xrtValueGetInt(get(value,"epoch"),&epoch) ||
    epoch<=0 || (s->initialized && epoch<=s->configurationEpoch) || epoch==INT64_MAX || s->cliCompletion || s->cliDiagnostics){
  snprintf(error->message,sizeof(error->message),"Analysis configuration needs a newer positive epoch and native backends.");return 0;
 }
 xide_analysis_catalog* catalog=xideAnalysisCatalogCreate(get(value,"catalog"),error->message,sizeof(error->message));if(!catalog)return 0;
 int okay=installAnalysis(s,catalog,get(value,"catalog"),epoch,error);xideAnalysisCatalogDestroy(catalog);
#ifdef XLS_COMPILER_XRT
 if(okay)automaticWorkspaceExplicit(s);
#endif
 return okay;
}
static xvalue* configurationStamp(const server* s,int index)
{
 const xls_context* context=s->docs[index].context;if(!context) return NULL;
 const xls_context_spec* spec=xlsContextSpec(context);xvalue* value=xrtValueObject();
 int okay=value && put(value,"schema",xrtValueInt(1)) && put(value,"epoch",xrtValueInt(s->configurationEpoch)) &&
  put(value,"project",xrtValueString(sv(spec->project))) && put(value,"configuration",xrtValueString(sv(spec->configuration))) &&
  put(value,"entry",xrtValueString(sv(spec->entry))) && put(value,"directory",xrtValueString(sv(spec->directory)));
 if(!okay) {xrtValueRelease(value);value=NULL;}return value;
}
static void inputState(server* s,const xvalue* id,const xvalue* params)
{
 if(params && (xrtValueType(params)!=XVALUE_OBJECT || xrtValueCount(params))) { response(s,id,NULL,-32602,"Input state takes no parameters."); return; }
 xls_input_state_item items[DOC_LIMIT]; size_t count=0;
 for(size_t i=0;i<DOC_LIMIT;++i) if(s->docs[i].uri) { memcpy(items[count].uri,s->docs[i].uriHash,32); items[count++].version=s->docs[i].version; }
 char digest[65],generation[32];
 if(!xlsInputStateDigest(items,count,digest)) { response(s,id,NULL,-32603,"Unable to summarize online document bindings."); return; }
 snprintf(generation,sizeof(generation),"%llu",s->generation);
 xvalue* result=xrtValueObject();
 int okay=result && put(result,"schema",xrtValueInt(1)) && put(result,"generation",xrtValueString(sv(generation))) && put(result,"documents",xrtValueInt((int64)count)) && put(result,"sha256",xrtValueString(sv(digest)));
 if(okay && s->diagnosticOverlayProof) {char serial[32];snprintf(serial,sizeof(serial),"%llu",s->inputSerial);okay=put(result,"serial",xrtValueString(sv(serial)));}
 if(okay) response(s,id,result,0,NULL); else { xrtValueRelease(result); response(s,id,NULL,-32603,"Unable to encode online document bindings."); }
}

#ifdef XLS_COMPILER_XRT
static void cancelReferences(server* s,const xvalue* id,int code,const char* reason)
{
 xvalue* retained=xrtValueRetain(id);id=retained;
 for(size_t i=0;i<8;++i)if(s->referenceRequests[i].query && (!id || sameId(id,s->referenceRequests[i].id))){xideProjectReferencesCancel(s->referenceRequests[i].query);if(code)response(s,s->referenceRequests[i].id,NULL,code,reason);xideProjectReferencesQueryDestroy(s->referenceRequests[i].query);xrtValueRelease(s->referenceRequests[i].id);memset(s->referenceRequests+i,0,sizeof(s->referenceRequests[i]));}
 xrtValueRelease(retained);
}
#include "server/reference_requests.inc"
#include "server/call_hierarchy.inc"
static void referenceStats(server* s,const xvalue* id)
{
 xide_project_reference_stats* stats=&s->referenceStats;xvalue* out=xrtValueObject();int okay=out!=NULL;
#define REF_STAT(field) okay=okay && put(out,#field,xrtValueInt((int64)stats->field))
 REF_STAT(scopeValidations);REF_STAT(encodedFrameBytes);REF_STAT(noSymbol);REF_STAT(workspaceScopes);REF_STAT(workspaceCompleted);
 REF_STAT(roots);REF_STAT(captured);REF_STAT(reused);REF_STAT(locations);REF_STAT(records);REF_STAT(chargedBytes);REF_STAT(thread);
 REF_STAT(keyActorBuilds);REF_STAT(keyActorHits);REF_STAT(keyActorSessions);REF_STAT(keyNavigationBuilds);REF_STAT(keyNavigationHits);
 REF_STAT(memberWorkers);REF_STAT(memberTasks);REF_STAT(memberPeak);REF_STAT(memberThreads);REF_STAT(ownerProbes);REF_STAT(ownerRouteHits);REF_STAT(ownerActorBuilds);REF_STAT(ownerActorHits);REF_STAT(coveredRoots);REF_STAT(sourceRejections);REF_STAT(coverageCacheRoots);
#undef REF_STAT
 if(okay)response(s,id,out,0,NULL);else{ xrtValueRelease(out);response(s,id,NULL,-32603,"Cannot encode reference work counters.");}
}
#include "server/workspace_symbols.inc"
#include "server/rename_candidate.inc"
#include "server/automatic_workspace.inc"
#endif
#include "server/analysis_lease.inc"
static int completionWireFlags(const xvalue* capabilities)
{
 const xvalue* completion=get(get(capabilities,"textDocument"),"completion");
 const xvalue* defaults=get(get(completion,"completionList"),"itemDefaults");
 const xvalue* kinds=get(get(completion,"completionItemKind"),"valueSet");
 int flags=0;
 if(defaults && xrtValueType(defaults)==XVALUE_ARRAY)for(size_t i=0;i<xrtValueCount(defaults);++i){
  const char* name=string(xrtValueArrayGet(defaults,i));
  if(name && !strcmp(name,"editRange")){flags|=XIDE_COMPLETION_SHARED_EDIT_RANGE;break;}
 }
 if(kinds && xrtValueType(kinds)==XVALUE_ARRAY)for(size_t i=0;i<xrtValueCount(kinds);++i){
  int kind=0;
  if(!integer(xrtValueArrayGet(kinds,i),&kind))continue;
  if(kind==10)flags|=XIDE_COMPLETION_PROPERTY_KIND;
  if(kind==20)flags|=XIDE_COMPLETION_ENUM_MEMBER_KIND;
 }
 return flags;
}
static void dispatch(server* s,const xvalue* message)
{
 const xvalue* id=get(message,"id"); const char *rpc=string(get(message,"jsonrpc")),*method=string(get(message,"method")); const xvalue* params=get(message,"params");
 if(rpc && !strcmp(rpc,"2.0") && !method && validId(id) && ((get(message,"result")!=NULL)!=(get(message,"error")!=NULL))){
  if(diagnosticPullResponse(s,message,id))return;
#ifdef XLS_COMPILER_XRT
  automaticWorkspaceResponse(s,message,id);return;
#endif
 }
 if(!rpc || strcmp(rpc,"2.0") || !method || (id && !validId(id))) { response(s,NULL,NULL,-32600,"Invalid JSON-RPC request."); return; }
 if(!strcmp(method,"exit")) { if(!id) { s->exitRequested=1; s->exitCode=s->shutdown ? 0 : 1; } else response(s,id,NULL,-32600,"exit must be a notification."); return; }
 if(s->initialized && !s->shutdown && analysisLeaseDispatch(s,method,id,params))return;
 if(!strcmp(method,"initialize")) {
  if(!id || s->initialized || s->shutdown || !params || xrtValueType(params)!=XVALUE_OBJECT) { if(id) response(s,id,NULL,-32600,"Invalid or duplicate initialize request."); return; }
  const xvalue* encodings=get(get(get(params,"capabilities"),"general"),"positionEncodings");
  if(encodings && xrtValueType(encodings)!=XVALUE_ARRAY) { response(s,id,NULL,-32602,"positionEncodings must be an array of strings.");return; }
  for(size_t i=0;encodings && i<xrtValueCount(encodings);++i){
   if(!string(xrtValueArrayGet(encodings,i))) { response(s,id,NULL,-32602,"positionEncodings must be an array of strings.");return; }
  }
  /* LSP 3.17 guarantees UTF-16 support even when the client omits it from this list. */
  const xvalue* options=get(params,"initializationOptions"); bool check=true; const xvalue* enabled=get(options,"checkOnSave"); if(enabled && !xrtValueGetBool(enabled,&check)) { response(s,id,NULL,-32602,"checkOnSave must be boolean."); return; }
  const xvalue* backendOption=get(options,"completionBackend"); const char* backend=string(backendOption);
  if(backendOption && (!backend || (strcmp(backend,"native") && strcmp(backend,"cli")))) { response(s,id,NULL,-32602,"completionBackend must be native or cli."); return; }
  if(!xlsSignatureHelpCapabilities(get(params,"capabilities"),&s->signatureFlags)){response(s,id,NULL,-32602,"Invalid signature help capabilities.");return;}
  bool hierarchical=false;
  const xvalue* symbolHierarchy=get(get(get(get(params,"capabilities"),"textDocument"),"documentSymbol"),"hierarchicalDocumentSymbolSupport");
  if(symbolHierarchy && (xrtValueType(symbolHierarchy)!=XVALUE_BOOL || !xrtValueGetBool(symbolHierarchy,&hierarchical))){response(s,id,NULL,-32602,"hierarchicalDocumentSymbolSupport must be boolean.");return;}
  s->cliCompletion=backend && !strcmp(backend,"cli");
  s->completionWireFlags=completionWireFlags(get(params,"capabilities"));
  const xvalue* diagnosticsOption=get(options,"diagnosticsBackend"); const char* diagnostics=string(diagnosticsOption);
  if(diagnosticsOption && (!diagnostics || (strcmp(diagnostics,"native") && strcmp(diagnostics,"cli")))) { response(s,id,NULL,-32602,"diagnosticsBackend must be native or cli."); return; }
  s->cliDiagnostics=diagnostics && !strcmp(diagnostics,"cli");
#ifdef XLS_COMPILER_XRT
  bool prepareSupport=false;const xvalue* prepareCapability=get(get(get(get(params,"capabilities"),"textDocument"),"rename"),"prepareSupport");
  if(prepareCapability && (xrtValueType(prepareCapability)!=XVALUE_BOOL || !xrtValueGetBool(prepareCapability,&prepareSupport))){response(s,id,NULL,-32602,"rename.prepareSupport must be boolean.");return;}
  bool documentChanges=false;const xvalue* editCapability=get(get(get(params,"capabilities"),"workspace"),"workspaceEdit");const xvalue* documentChangesValue=get(editCapability,"documentChanges");
  if(documentChangesValue && (xrtValueType(documentChangesValue)!=XVALUE_BOOL || !xrtValueGetBool(documentChangesValue,&documentChanges))){response(s,id,NULL,-32602,"workspaceEdit.documentChanges must be boolean.");return;}
  xide_model_error rootsError={0};xide_workspace_folders* roots=xideWorkspaceFoldersRead(params,&rootsError);
  if(!roots){response(s,id,NULL,-32602,rootsError.message);return;}
  xideWorkspaceFoldersRelease(s->folders);s->folders=roots;s->folderRevision=1;
  s->renameDocumentChanges=documentChanges;s->renameWorkspaceScope=xideWorkspaceFoldersCount(roots)!=0;
  xide_token_legend tokenLegend={0};
  if(!xideTokenLegendParse(get(params,"capabilities"),&tokenLegend)){response(s,id,NULL,-32602,"Invalid semantic token capabilities.");return;}
  if(s->cliDiagnostics)tokenLegend.enabled=0;
  s->tokenLegend=tokenLegend;
#endif
  bool nativeWorkspace=false;
#ifdef XLS_COMPILER_XRT
  nativeWorkspace=!s->cliCompletion && !s->cliDiagnostics;
#endif
  bool background=nativeWorkspace;const xvalue* backgroundOption=get(options,"backgroundWorkspaceSymbols");
  if((backgroundOption && !xrtValueGetBool(backgroundOption,&background)) || (background && !nativeWorkspace)){response(s,id,NULL,-32602,"backgroundWorkspaceSymbols must be boolean and requires native analysis.");return;}
#ifdef XLS_COMPILER_XRT
  s->workspaceRefresh.enabled=background;
  bool discovery=nativeWorkspace,watch=false;const xvalue* discoveryOption=get(options,"automaticWorkspaceDiscovery");
  const xvalue* watchOption=get(get(get(get(params,"capabilities"),"workspace"),"didChangeWatchedFiles"),"dynamicRegistration");
  if((discoveryOption && !xrtValueGetBool(discoveryOption,&discovery)) || (discovery && !nativeWorkspace) || (watchOption && !xrtValueGetBool(watchOption,&watch))){response(s,id,NULL,-32602,"Automatic workspace discovery requires native backends and boolean options/capabilities.");return;}
  s->discovery.enabled=discovery;s->discovery.watchSupported=watch;
#endif
  bool automatic=!s->cliDiagnostics,versions=false,inputProof=false,dependencyProof=false,definitionProof=false; const xvalue* autoOption=get(options,"automaticDiagnostics");
  int delay=75; const xvalue* delayOption=get(options,"diagnosticDelay");
  if((autoOption && !xrtValueGetBool(autoOption,&automatic)) || (automatic && s->cliDiagnostics) || (delayOption && (!integer(delayOption,&delay) || delay<0 || delay>2000))) { response(s,id,NULL,-32602,"automaticDiagnostics requires the native backend; diagnosticDelay must be 0..2000 milliseconds."); return; }
  const xvalue* versionSupport=get(get(get(get(params,"capabilities"),"textDocument"),"publishDiagnostics"),"versionSupport");
  if(versionSupport && !xrtValueGetBool(versionSupport,&versions)) { response(s,id,NULL,-32602,"Diagnostic versionSupport must be boolean."); return; }
  const xvalue* proofSupport=get(get(get(params,"capabilities"),"experimental"),"diagnosticInputProof");
  if(proofSupport && !xrtValueGetBool(proofSupport,&inputProof)) { response(s,id,NULL,-32602,"Diagnostic input proof capability must be boolean."); return; }
  const xvalue* dependencySupport=get(get(get(params,"capabilities"),"experimental"),"diagnosticDependencyProof");
  if(dependencySupport && !xrtValueGetBool(dependencySupport,&dependencyProof)) { response(s,id,NULL,-32602,"Diagnostic dependency proof capability must be boolean."); return; }
  if(dependencyProof && !inputProof) { response(s,id,NULL,-32602,"Diagnostic dependency proofs require diagnosticInputProof."); return; }
  bool overlayProof=false,conditional=false;
  const xvalue* overlaySupport=get(get(get(params,"capabilities"),"experimental"),"diagnosticOverlayProof");
  const xvalue* conditionalOption=get(options,"automaticDiagnosticsIfSupported");
  if((overlaySupport && !xrtValueGetBool(overlaySupport,&overlayProof)) || (conditionalOption && !xrtValueGetBool(conditionalOption,&conditional)) ||
     (overlayProof && (!dependencyProof || !versions)) || (conditional && (!overlayProof || s->cliDiagnostics))) {
   response(s,id,NULL,-32602,"Diagnostic overlay proofs require dependency proofs and version support; conditional automatic diagnostics require native overlay proofs.");return;
  }
  automatic=automatic || conditional;
  const xvalue* pull=get(get(get(params,"capabilities"),"textDocument"),"diagnostic");
  const xvalue* refresh=get(get(get(get(params,"capabilities"),"workspace"),"diagnostics"),"refreshSupport");
  bool diagnosticRefresh=false;
  if((pull && xrtValueType(pull)!=XVALUE_OBJECT) || (refresh && !xrtValueGetBool(refresh,&diagnosticRefresh))){
   response(s,id,NULL,-32602,"Invalid diagnostic pull or refresh capability.");return;
  }
  s->pullDiagnostics=automatic && pull && !inputProof;
  s->pullRefreshSupported=s->pullDiagnostics && diagnosticRefresh;
  const xvalue* definitionProofSupport=get(get(get(params,"capabilities"),"experimental"),"definitionInputProof");
  const xvalue* referenceProofSupport=get(get(get(params,"capabilities"),"experimental"),"referenceInputProof");bool referenceProof=false;
  const xvalue* implementationProofSupport=get(get(get(params,"capabilities"),"experimental"),"implementationInputProof");bool implementationProof=false;
  if(implementationProofSupport && !xrtValueGetBool(implementationProofSupport,&implementationProof)){response(s,id,NULL,-32602,"implementationInputProof must be boolean.");return;}
  if(referenceProofSupport && !xrtValueGetBool(referenceProofSupport,&referenceProof)){response(s,id,NULL,-32602,"referenceInputProof must be boolean.");return;}
  if(definitionProofSupport && !xrtValueGetBool(definitionProofSupport,&definitionProof)) { response(s,id,NULL,-32602,"Definition input proof capability must be boolean."); return; }
  const xvalue* rangeLimit=get(get(get(get(params,"capabilities"),"textDocument"),"foldingRange"),"rangeLimit"); int64 limit=65536;
  if(rangeLimit && (!xrtValueGetInt(rangeLimit,&limit) || limit<0 || limit>UINT32_MAX)) { response(s,id,NULL,-32602,"Folding rangeLimit must be a nonnegative 32-bit integer."); return; }
  s->foldingLimit=(size_t)(limit>65536 ? 65536 : limit);
  const xvalue* configuration=get(options,"analysisConfiguration");xide_model_error configurationError={0};
#ifdef XLS_COMPILER_XRT
  s->discovery.explicitConfiguration=0;
#endif
  if(!configuration && s->catalog && !installAnalysis(s,NULL,NULL,0,&configurationError)){response(s,id,NULL,-32603,configurationError.message);return;}
  if(configuration && !configureAnalysis(s,configuration,&configurationError)) {response(s,id,NULL,-32602,configurationError.message);return;}
#ifdef XLS_COMPILER_XRT
  if(automaticWorkspaceMode(s)){
   char* package=NULL;if(!xideLanguageCheckPackagePath(&package,&configurationError)){response(s,id,NULL,-32603,configurationError.message);return;}
   free(s->discovery.package);s->discovery.package=package;
   s->renameWorkspaceDirty=xideWorkspaceFoldersCount(s->folders)!=0;
  }
#endif
  if(automatic && !s->diagnostics && !(s->diagnostics=xideDiagnosticStoreCreateWithDependencies(NULL,dependencyProof))) { response(s,id,NULL,-32603,"Unable to create the automatic diagnostic actor."); return; }
  s->automaticDiagnostics=automatic; s->diagnosticVersions=versions; s->diagnosticInputProof=inputProof; s->diagnosticDependencyProof=dependencyProof;s->diagnosticOverlayProof=overlayProof; s->definitionInputProof=definitionProof;s->referenceInputProof=referenceProof;s->implementationInputProof=implementationProof; s->diagnosticDelay=delay; s->diagnosticSweepAt=serverNow()+1000;
  xvalue *result=xrtValueObject(),*cap=xrtValueObject(),*sync=xrtValueObject(),*save=xrtValueObject(),*info=xrtValueObject(),*scope=xrtValueObject();
  put(cap,"positionEncoding",xrtValueString(sv("utf-16"))); put(sync,"openClose",xrtValueBool(true)); put(sync,"change",xrtValueInt(2)); put(save,"includeText",xrtValueBool(true)); put(sync,"save",save); put(cap,"textDocumentSync",sync);
  put(cap,"foldingRangeProvider",xrtValueBool(true));put(cap,"selectionRangeProvider",xrtValueBool(true)); put(scope,"residentSyntax",xrtValueBool(true)); put(scope,"analysisRuntime",xrtValueString(sv("compiler-xrt")));
  put(cap,"documentFormattingProvider",xrtValueBool(true));put(cap,"documentRangeFormattingProvider",xrtValueBool(true));
  s->quickFixSupported=acceptsCodeActionEdits(get(params,"capabilities"));
  if(s->quickFixSupported && !codeActionCapability(cap)){
   xrtValueRelease(result);xrtValueRelease(cap);xrtValueRelease(info);xrtValueRelease(scope);
   response(s,id,NULL,-32603,"Unable to construct the code action provider capability.");return;
  }
  if(s->pullDiagnostics && !diagnosticPullCapability(cap,nativeWorkspace)){
   xrtValueRelease(result);xrtValueRelease(cap);xrtValueRelease(info);xrtValueRelease(scope);
   response(s,id,NULL,-32603,"Unable to construct the diagnostic provider capability.");return;
  }
  put(scope,"nativeCursorCompletion",xrtValueBool(!s->cliCompletion)); put(scope,"completionBackend",xrtValueString(sv(s->cliCompletion ? "cli" : "native")));
  put(scope,"analysisConfiguration",xrtValueInt(!s->cliCompletion && !s->cliDiagnostics ? 1 : 0));put(scope,"analysisCatalog",xrtValueInt(!s->cliCompletion && !s->cliDiagnostics ? 2 : 0));put(scope,"analysisProfile",xrtValueString(sv(XIDE_ANALYSIS_PROFILE)));
#ifdef XLS_COMPILER_XRT
  if(s->tokenLegend.enabled){
   xvalue* provider=xideTokenLegendProvider(&s->tokenLegend);
   if(!provider || !put(cap,"semanticTokensProvider",provider)){xrtValueRelease(result);xrtValueRelease(cap);xrtValueRelease(info);xrtValueRelease(scope);response(s,id,NULL,-32603,"Unable to construct semantic token capability.");return;}
  }
  if(!s->cliDiagnostics)put(cap,"inlayHintProvider",xrtValueObject());
  if(!s->cliDiagnostics)put(cap,"documentLinkProvider",xrtValueObject());
  put(scope,"nativePackageSelection",xrtValueBool(!s->cliCompletion && !s->cliDiagnostics && xlsFrontendNativeSelectionAvailable()));
#endif
  put(scope,"retainedDiskEntry",xrtValueInt(!s->cliCompletion && !s->cliDiagnostics ? 1 : 0));
  put(scope,"retainedEntryParse",xrtValueInt(!s->cliCompletion ? 1 : 0));
  put(scope,"retainedModuleParse",xrtValueInt(!s->cliCompletion ? 1 : 0));
  put(scope,"retainedCursorCompletion",xrtValueBool(!s->cliCompletion));
  put(scope,"retainedCursorSyntax",xrtValueBool(!s->cliCompletion));
  put(scope,"automaticSemanticQueries",xrtValueBool(!s->cliDiagnostics));
  put(scope,"automaticDiagnostics",xrtValueBool(automatic)); put(scope,"diagnosticDelay",xrtValueInt(delay));
  put(scope,"diagnosticInputProof",xrtValueBool(true));
  put(scope,"diagnosticDependencyProof",xrtValueBool(true));
  put(scope,"diagnosticOverlayProof",xrtValueBool(true));
  put(scope,"inputState",xrtValueBool(true));
#ifdef XLS_COMPILER_XRT
  put(scope,"analysisLease",xrtValueInt(1));
  put(scope,"automaticWorkspaceDiscovery",xrtValueBool(nativeWorkspace));
  xvalue* workspace=xrtValueObject();xvalue* folders=xrtValueObject();
  put(folders,"supported",xrtValueBool(true));put(folders,"changeNotifications",xrtValueBool(true));put(workspace,"workspaceFolders",folders);put(cap,"workspace",workspace);
#else
  put(scope,"analysisLease",xrtValueInt(0));
#endif
  put(scope,"definitionInputProof",xrtValueBool(true));
  if(!s->cliDiagnostics){
   put(cap,"declarationProvider",xrtValueBool(true));
   put(cap,"typeDefinitionProvider",xrtValueBool(true));
   put(cap,"implementationProvider",xrtValueBool(true));
   put(scope,"implementationInputProof",xrtValueBool(true));
  }
  put(scope,"referenceInputProof",xrtValueBool(!s->cliCompletion && !s->cliDiagnostics));
  put(scope,"nativeSnapshotDiagnostics",xrtValueBool(!s->cliDiagnostics)); put(scope,"diagnosticsBackend",xrtValueString(sv(s->cliDiagnostics ? "cli" : "native")));
  put(scope,"retainedSemanticChecks",xrtValueBool(!s->cliDiagnostics)); put(scope,"retainedNativeInputs",xrtValueBool(!s->cliDiagnostics || !s->cliCompletion));
  put(scope,"incrementalEntrySyntax",xrtValueBool(!s->cliDiagnostics));
  put(scope,"incrementalFunctionSemantics",xrtValueBool(!s->cliDiagnostics));
  put(scope,"savedDiagnosticsBackend",xrtValueString(sv("cli")));
  put(scope,"savedEntryDiagnostics",xrtValueBool(true)); put(scope,"unsavedDependencies",xrtValueBool(true)); put(scope,"snapshotDiagnostics",xrtValueBool(true)); put(scope,"snapshotDocumentFingerprint",xrtValueBool(true)); put(scope,"snapshotInputGuard",xrtValueString(sv("background-poll"))); put(scope,"cSemantics",xrtValueBool(false)); put(scope,"snapshotDefinition",xrtValueBool(true)); put(cap,"definitionProvider",xrtValueBool(true)); put(cap,"hoverProvider",xrtValueBool(true)); put(cap,"documentSymbolProvider",xrtValueBool(true)); xvalue *completion=xrtValueObject(),*triggers=xrtValueArray(),*dot=xrtValueString(sv(".")); xrtValueArrayAppend(triggers,dot); xrtValueRelease(dot); put(completion,"resolveProvider",xrtValueBool(false)); put(completion,"triggerCharacters",triggers); put(cap,"completionProvider",completion); put(scope,"cursorCompletion",xrtValueBool(true)); put(scope,"completionInputGuard",xrtValueString(sv("background-poll"))); put(scope,"snapshotHover",xrtValueBool(true)); put(scope,"snapshotDocumentSymbols",xrtValueBool(true)); put(cap,"experimental",scope); put(result,"capabilities",cap);
  xvalue* signature=xrtValueObject();xvalue* signatureTriggers=xrtValueArray();xvalue* retriggers=xrtValueArray();
  xvalue *open=xrtValueString(sv("(")),*comma=xrtValueString(sv(",")),*close=xrtValueString(sv(")"));
  xvalue *bracket=xrtValueString(sv("[")),*endBracket=xrtValueString(sv("]"));
  xrtValueArrayAppend(signatureTriggers,open);xrtValueArrayAppend(signatureTriggers,comma);xrtValueArrayAppend(signatureTriggers,bracket);
  xrtValueArrayAppend(retriggers,close);xrtValueArrayAppend(retriggers,endBracket);
  xrtValueRelease(open);xrtValueRelease(comma);xrtValueRelease(close);xrtValueRelease(bracket);xrtValueRelease(endBracket);
  put(signature,"triggerCharacters",signatureTriggers);put(signature,"retriggerCharacters",retriggers);put(cap,"signatureHelpProvider",signature);put(scope,"signatureInputGuard",xrtValueString(sv("background-poll")));
  put(cap,"documentHighlightProvider",xrtValueBool(true));
#ifdef XLS_COMPILER_XRT
  if(!s->cliCompletion && !s->cliDiagnostics){xvalue* rename=prepareSupport ? xrtValueObject() : xrtValueBool(true);if(prepareSupport)put(rename,"prepareProvider",xrtValueBool(true));put(cap,"renameProvider",rename);put(cap,"referencesProvider",xrtValueBool(true));put(cap,"callHierarchyProvider",xrtValueBool(true));put(cap,"typeHierarchyProvider",xrtValueBool(true));put(cap,"workspaceSymbolProvider",xrtValueBool(true));put(scope,"workspaceSymbolInputProof",xrtValueBool(true));put(scope,"workspaceSymbolBackgroundIndex",xrtValueBool(true));workspaceSymbolCapabilities(s,params);}
  put(scope,"referenceCompilationOwners",xrtValueBool(!s->cliCompletion && !s->cliDiagnostics));
  put(scope,"renameCandidate",xrtValueInt(!s->cliCompletion && !s->cliDiagnostics?1:0));
#endif
  put(info,"name",xrtValueString(sv("xlang-ls"))); put(info,"version",xrtValueString(sv("0.177"))); put(result,"serverInfo",info); s->hierarchicalSymbols=hierarchical;s->initialized=1; s->checkOnSave=check; response(s,id,result,0,NULL); return;
 }
 if(!s->initialized) { if(id) response(s,id,NULL,-32002,"Server not initialized."); return; }
 if(s->shutdown) { if(id) response(s,id,NULL,-32600,"Server has shut down."); return; }
#ifdef XLS_COMPILER_XRT
 if(automaticWorkspaceAwait(s,message,method,id))return;
 if(!s->analysisLeaseToken)workspaceRefreshActivity(s,method,id);
#endif
 if(!strcmp(method,"shutdown")) { if(id) { s->shutdown=1; s->pending=-1;
#ifdef XLS_COMPILER_XRT
 cancelReferences(s,NULL,-32800,"Server shutting down.");
 cancelRenames(s,NULL,-32800,"Server shutting down.");
 cancelWorkspaceSymbols(s,NULL,-32800,"Server shutting down.");
 workspaceRefreshCancel(s,0);
 automaticWorkspaceCancel(s,0);automaticWorkspaceCancelRequests(s,NULL,-32800,"Server shutting down.");
#endif
 diagnosticStop(s); cancelNative(s,-1,-32800,"Server shutting down."); clearPublished(s); cancel(s,-32800,"Server shutting down."); cancelSemantic(s,-1,-32800,"Server shutting down."); cancelCompletion(s,-32800,"Server shutting down.",1);cancelSignature(s,-32800,"Server shutting down.",1); response(s,id,NULL,0,NULL); } return; }
 if(!strcmp(method,"initialized")) { if(id) response(s,id,NULL,-32600,"initialized must be a notification.");
#ifdef XLS_COMPILER_XRT
 else {int first=!s->discovery.ready;s->workspaceRefresh.ready=1;s->discovery.ready=1;automaticWorkspaceRegister(s);if(first && automaticWorkspaceMode(s) && xideWorkspaceFoldersCount(s->folders))automaticWorkspaceChanged(s,1,"Initial workspace discovery.");}
#endif
 return; }
 if(!strcmp(method,"$/cancelRequest")) {
  if(id) response(s,id,NULL,-32600,"Cancellation must be a notification.");
  else {
   const xvalue* cancelledId=get(params,"id");
   if(cancelledId)cancelDiagnosticPull(s,cancelledId,-32800,"Diagnostic request cancelled.");
#ifdef XLS_COMPILER_XRT
   if(cancelledId)cancelReferences(s,cancelledId,-32800,"Request cancelled.");
   if(cancelledId)cancelRenames(s,cancelledId,-32800,"Request cancelled.");
   if(cancelledId)cancelWorkspaceSymbols(s,cancelledId,-32800,"Request cancelled.");
   if(cancelledId)automaticWorkspaceCancelRequests(s,cancelledId,-32800,"Request cancelled.");
#endif
   for(size_t i=0;i<DOC_LIMIT;++i) if(s->native[i].query && sameId(s->native[i].id,cancelledId)) { xlsQueryCancel(s->native[i].query); response(s,s->native[i].id,NULL,-32800,"Request cancelled."); releaseNative(&s->native[i]); }
   for(size_t i=0;i<DOC_LIMIT;++i) if(s->semantic[i].id && sameId(s->semantic[i].id,cancelledId)) { response(s,s->semantic[i].id,NULL,-32800,"Request cancelled."); releaseSemantic(&s->semantic[i]); }
   if(s->checkId && sameId(s->checkId,cancelledId)) {
    if(!s->cancelCode && (s->checkForSemantic || s->checkForDiagnostics)) {
     response(s,s->checkId,NULL,-32800,"Request cancelled.");
     xrtValueRelease(s->checkId); s->checkId=NULL;
    } else cancel(s,-32800,"Request cancelled.");
   }
   cancelUnusedSemanticCheck(s);
   if(s->completionId && sameId(s->completionId,cancelledId)) cancelCompletion(s,-32800,"Request cancelled.",0);
   if(s->completionPendingId && sameId(s->completionPendingId,cancelledId)) { response(s,s->completionPendingId,NULL,-32800,"Request cancelled."); xrtValueRelease(s->completionPendingId); s->completionPendingId=NULL; }
   if(s->signatureId && sameId(s->signatureId,cancelledId)) cancelSignature(s,-32800,"Request cancelled.",0);
   if(s->signaturePendingId && sameId(s->signaturePendingId,cancelledId)) { response(s,s->signaturePendingId,NULL,-32800,"Request cancelled."); xrtValueRelease(s->signaturePendingId); s->signaturePendingId=NULL; }
  }
  return;
 }
 if(!strcmp(method,"textDocument/foldingRange")) { if(id) requestSyntax(s,id,params,SYNTAX_FOLD); return; }
 if(!strcmp(method,"textDocument/selectionRange")) { if(id)requestSyntax(s,id,params,SYNTAX_SELECTION);return; }
 if(!strcmp(method,"textDocument/formatting")) { if(id)requestSyntax(s,id,params,SYNTAX_FORMAT);return; }
 if(!strcmp(method,"textDocument/rangeFormatting")) { if(id)requestSyntax(s,id,params,SYNTAX_RANGE_FORMAT);return; }
 if(!strcmp(method,"textDocument/codeAction")) {
  if(id){
   if(s->quickFixSupported)requestSyntax(s,id,params,SYNTAX_QUICK_FIX);
   else response(s,id,NULL,-32601,"Versioned code action edits were not negotiated.");
  }
  return;
 }
 if(!strcmp(method,"xlang/analysisStats")) { if(id) analysisStats(s,id); return; }
 if(!strcmp(method,"xlang/diagnosticStats")) { if(id) diagnosticStats(s,id); return; }
 if(!strcmp(method,"textDocument/diagnostic")) {if(id)requestDiagnosticPull(s,id,params);return;}
#ifdef XLS_COMPILER_XRT
 if(!strcmp(method,"workspace/diagnostic")) {if(id)requestWorkspaceSymbols(s,id,params,2);return;}
 if(!strcmp(method,"xlang/workspaceDiagnosticStats")) {if(id)workspaceDiagnosticStats(s,id);return;}
#endif
 if(!strcmp(method,"xlang/inputState")) { if(id) inputState(s,id,params); return; }
 if(!strcmp(method,"workspace/didChangeWatchedFiles")) { if(id) response(s,id,NULL,-32600,"Watched file changes must be a notification."); else {
 watchedFiles(s,params);
#ifdef XLS_COMPILER_XRT
 automaticWorkspaceWatched(s,params);
#endif
 } return; }
 if(!strcmp(method,"textDocument/signatureHelp")){if(id)requestSignature(s,id,params);return;}
 if(!strcmp(method,"textDocument/completion")) { if(id) requestCompletion(s,id,params); return; }
 if(!strcmp(method,"xlang/configureAnalysis") || !strcmp(method,"workspace/didChangeConfiguration")) {
  int standard=!strcmp(method,"workspace/didChangeConfiguration");xide_model_error error={0};
  if((standard && id) || (!standard && !id)) {if(id) response(s,id,NULL,-32600,"Invalid configuration request/notification form.");return;}
  const xvalue* configuration=standard ? get(get(get(params,"settings"),"xlang"),"analysisConfiguration") : params;
  if(standard && !configuration) return;
  if(!configureAnalysis(s,configuration,&error)) {if(id) response(s,id,NULL,-32602,error.message);else diagnosticLog(s,error.message);return;}
  if(id) {xvalue* value=xrtValueObject();put(value,"schema",xrtValueInt(1));put(value,"epoch",xrtValueInt(s->configurationEpoch));put(value,"projects",xrtValueInt((int64)xideAnalysisCatalogCount(s->catalog)));response(s,id,value,0,NULL);}return;
 }
 #ifdef XLS_COMPILER_XRT
 if(!strcmp(method,"textDocument/references")){if(id)requestReferences(s,id,params);return;}
 if(!strcmp(method,"textDocument/prepareCallHierarchy")){if(id)requestHierarchy(s,id,params,PREPARE_CALLS,XIDE_HIERARCHY_CALL);return;}
 if(!strcmp(method,"callHierarchy/incomingCalls")){if(id)requestHierarchy(s,id,params,INCOMING_CALLS,XIDE_HIERARCHY_CALL);return;}
 if(!strcmp(method,"callHierarchy/outgoingCalls")){if(id)requestHierarchy(s,id,params,OUTGOING_CALLS,XIDE_HIERARCHY_CALL);return;}
 if(!strcmp(method,"textDocument/prepareTypeHierarchy")){if(id)requestHierarchy(s,id,params,PREPARE_CALLS,XIDE_HIERARCHY_TYPE);return;}
 if(!strcmp(method,"typeHierarchy/subtypes")){if(id)requestHierarchy(s,id,params,INCOMING_CALLS,XIDE_HIERARCHY_TYPE);return;}
 if(!strcmp(method,"typeHierarchy/supertypes")){if(id)requestHierarchy(s,id,params,OUTGOING_CALLS,XIDE_HIERARCHY_TYPE);return;}
 if(!strcmp(method,XIDE_NATIVE_RENAME_METHOD)){if(id)requestRename(s,id,params,0);return;}
 if(!strcmp(method,"textDocument/prepareRename")){if(id)requestRename(s,id,params,2);return;}
 if(!strcmp(method,"textDocument/rename")){if(id)requestRename(s,id,params,1);return;}
 if(!strcmp(method,"workspace/didChangeWorkspaceFolders")){
  if(id){response(s,id,NULL,-32600,"Workspace folder changes are notifications.");return;}
  xide_model_error error={0};int changed=0;xide_workspace_folders* roots=xideWorkspaceFoldersChange(s->folders,params,&changed,&error);
  if(!roots){diagnosticLog(s,error.message);return;}
  if(changed && (s->folderRevision==UINT64_MAX || s->generation==ULLONG_MAX || s->inputSerial==ULLONG_MAX)){xideWorkspaceFoldersRelease(roots);s->writeFailed=1;return;}
  xideWorkspaceFoldersRelease(s->folders);s->folders=roots;
  if(!changed)return;
  ++s->folderRevision;++s->generation;++s->inputSerial;s->pending=-1;
  s->renameWorkspaceScope=xideWorkspaceFoldersCount(roots)!=0;
  s->renameWorkspaceDirty=s->renameWorkspaceScope || s->catalog!=NULL;
  cancel(s,-32801,"Workspace folders changed.");cancelSemantic(s,-1,-32801,"Workspace folders changed.");
  cancelCompletion(s,-32801,"Workspace folders changed.",1);cancelSignature(s,-32801,"Workspace folders changed.",1);
  cancelReferences(s,NULL,-32801,"Workspace folders changed.");cancelRenames(s,NULL,-32801,"Workspace folders changed.");
  cancelWorkspaceSymbols(s,NULL,-32801,"Workspace folders changed.");workspaceRefreshCancel(s,0);clearPublished(s);
  if(s->automaticDiagnostics)diagnosticResetState(s,NULL);
  automaticWorkspaceChanged(s,1,"Workspace folders changed.");
  return;
 }
 if(!strcmp(method,"workspace/symbol")){if(id)requestWorkspaceSymbols(s,id,params,0);return;}
 if(!strcmp(method,"xlang/workspaceSymbolNavigation")){if(id)requestWorkspaceSymbols(s,id,params,1);return;}
 if(!strcmp(method,"xlang/workspaceSymbolStats")){if(id)workspaceSymbolStats(s,id);return;}
 if(!strcmp(method,"xlang/referenceStats")){if(id)referenceStats(s,id);return;}
 if(!strcmp(method,"xlang/workspaceDiscoveryState")){if(id)automaticWorkspaceState(s,id);return;}
#endif
 /* xlang's definition index binds a use to the declaring identifier. */
 if(!strcmp(method,"textDocument/definition") || (!s->cliDiagnostics && !strcmp(method,"textDocument/declaration"))) {
  if(id) semanticQuery(s,id,params,0);
  return;
 }
#ifdef XLS_COMPILER_XRT
 if(!strcmp(method,"textDocument/typeDefinition") && !s->cliDiagnostics) {if(id)semanticQuery(s,id,params,SEMANTIC_TYPE_DEFINITION);return;}
 if(!strcmp(method,"textDocument/documentLink") && !s->cliDiagnostics) {if(id)semanticQuery(s,id,params,SEMANTIC_DOCUMENT_LINKS);return;}
 if(!strcmp(method,"textDocument/implementation") && !s->cliDiagnostics) {if(id)semanticQuery(s,id,params,SEMANTIC_IMPLEMENTATION);return;}
#endif
 if(!strcmp(method,"textDocument/hover")) { if(id) semanticQuery(s,id,params,1); return; }
 if(!strcmp(method,"textDocument/documentSymbol")) { if(id) semanticQuery(s,id,params,2); return; }
 if(!strcmp(method,"textDocument/documentHighlight")) { if(id) semanticQuery(s,id,params,3); return; }
#ifdef XLS_COMPILER_XRT
 if(!strcmp(method,"textDocument/semanticTokens/full")) {if(id)semanticQuery(s,id,params,4);return;}
 if(!strcmp(method,"textDocument/semanticTokens/range")) {if(id)semanticQuery(s,id,params,5);return;}
 if(!strcmp(method,"textDocument/semanticTokens/full/delta")) {if(id)semanticQuery(s,id,params,6);return;}
 if(!strcmp(method,"textDocument/inlayHint") && !s->cliDiagnostics){if(id)semanticQuery(s,id,params,SEMANTIC_INLAY_TYPES);return;}
#endif
 if(!strcmp(method,"xlang/checkSaved") || !strcmp(method,"xlang/check")) {
  int i=find(s,string(get(get(params,"textDocument"),"uri"))),version=0;
  if(!id) return;
  if(i<0 || !integer(get(params,"version"),&version) || version!=s->docs[i].version) { response(s,id,NULL,-32602,"Named open xlang document and its current version are required."); return; }
  startCheck(s,i,id,!strcmp(method,"xlang/check")); return;
 }
 if(!strcmp(method,"textDocument/didOpen") || !strcmp(method,"textDocument/didChange") || !strcmp(method,"textDocument/didSave") || !strcmp(method,"textDocument/didClose")) { if(id) response(s,id,NULL,-32600,"Document lifecycle messages must be notifications."); else documents(s,method,params); return; }
 if(id) response(s,id,NULL,-32601,"Method not implemented.");
}

static uint64_t earlierDeadline(uint64_t a,uint64_t b) { return a<b ? a : b; }

/* The transport and published input guards signal the owner when they change.
 * Retain the bounded poll while pending jobs may need retirement or handoff. */
static uint32_t ownerWaitMs(server* s)
{
 const uint32_t activeWait=10;
 if(s->check || s->guardCancelled || s->completionPendingId || s->signaturePendingId ||
    (s->completion && (s->completionCancelled || !s->completionResponded)) ||
    (s->signature && (s->signatureCancelled || !s->signatureResponded)) ||
    s->diagnosticQuery || s->analysisLeaseId || (s->retireEditorThrough && !s->shutdown)) return activeWait;

 uint64_t now=serverNow(), next=UINT64_MAX;
 int diagnostics=s->automaticDiagnostics && !s->shutdown && !s->analysisLeaseToken;
 for(size_t i=0;i<DOC_LIMIT;++i){
  if(s->native[i].query || s->semantic[i].id || s->diagnosticPull[i].id)return activeWait;
  if(diagnostics && s->docs[i].uri && s->diagnosticDue[i] && (!s->pullDiagnostics || s->pullAnswered[i]))
   next=earlierDeadline(next,s->diagnosticDue[i]);
 }
 if(diagnostics){
  uint64_t storeDue=s->diagnosticReset || s->diagnosticPathCount || s->diagnosticResult ||
                    s->diagnosticNeedsSnapshot ? now : s->diagnosticSweepAt;
  next=earlierDeadline(next,storeDue);
  if(next<s->diagnosticRetryAt)next=s->diagnosticRetryAt;
 }
 if(s->pullDiagnostics && s->pullRefreshSupported && !s->shutdown && !s->analysisLeaseToken){
  if(s->pullRefreshId[0])next=earlierDeadline(next,s->pullRefreshDeadline);
#ifdef XLS_COMPILER_XRT
  else if(s->pullWorkspaceRefreshAt && !s->renameWorkspaceDirty)
   next=earlierDeadline(next,s->pullWorkspaceRefreshAt);
#endif
 }
#ifdef XLS_COMPILER_XRT
 /* Discovery proofs can also be invalidated by a worker without an owner event. */
 if(automaticWorkspaceMode(s) && s->discovery.ready && !s->shutdown && !s->analysisLeaseToken &&
    (s->discovery.installed || s->discovery.pending || s->discovery.query))return activeWait;
 for(size_t i=0;i<sizeof(s->tokenJobs)/sizeof(*s->tokenJobs);++i)if(s->tokenJobs[i])return activeWait;
 for(size_t i=0;i<sizeof(s->renameRequests)/sizeof(*s->renameRequests);++i)if(s->renameRequests[i].query)return activeWait;
 for(size_t i=0;i<sizeof(s->referenceRequests)/sizeof(*s->referenceRequests);++i)if(s->referenceRequests[i].query)return activeWait;
 for(size_t i=0;i<sizeof(s->workspaceSymbolRequests)/sizeof(*s->workspaceSymbolRequests);++i)
  if(s->workspaceSymbolRequests[i].query)return activeWait;
 if(s->workspaceRefresh.query)return activeWait;
 if(s->workspaceRefresh.pending){
  if(workspaceRefreshBusy(s))return activeWait;
  next=earlierDeadline(next,s->workspaceRefresh.due);
 }
#endif
 if(next==UINT64_MAX)return UINT32_MAX;
 if(next<=now)return activeWait;
 return (uint32_t)earlierDeadline(next-now,UINT32_MAX-1u);
}

#ifdef _WIN32
static char* utf8(const wchar_t* value) { int n=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,value,-1,NULL,0,NULL,NULL); char* p=n ? malloc((size_t)n) : NULL; if(p) WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,value,-1,p,n,NULL,NULL); return p; }
int main(void)
#else
int main(int argc,char** argv)
#endif
{
#ifdef XLS_COMPILER_XRT
 xlsRuntimeEnableIdleHeapPages();
#endif
 server s={0}; s.pending=-1; s.exitCode=1;
#ifdef _WIN32
 int argc=0; wchar_t** argv=CommandLineToArgvW(GetCommandLineW(),&argc);
 if(argc!=3 || !argv || wcscmp(argv[1],L"--compiler")) { fputs("Usage: xlangs.exe --compiler absolute-xl.exe\n",stderr); if(argv) LocalFree(argv); return 2; }
 char* compiler=utf8(argv[2]); LocalFree(argv); s.compiler=compiler ? xidePathResolveLexical(NULL,compiler) : NULL; free(compiler);
 wchar_t cwd[32768]; if(GetCurrentDirectoryW(32768,cwd)) s.directory=utf8(cwd);
#else
 if(argc!=3 || strcmp(argv[1],"--compiler")) { fputs("Usage: xlang-ls --compiler absolute-xl\n",stderr); return 2; }
 /* The stdio owner reports failed writes itself. A closed client pipe must
    allow normal worker cleanup instead of terminating the process in write. */
 struct sigaction brokenPipe={0};
 brokenPipe.sa_handler=SIG_IGN;sigemptyset(&brokenPipe.sa_mask);
 if(sigaction(SIGPIPE,&brokenPipe,NULL)!=0 || !xrtMutexInit(&s.lock))return 2;
 s.compiler=xidePathResolveLexical(NULL,argv[2]);
 char* cwd=xrtPathCwd();s.directory=cwd ? copy(cwd) : NULL;xrtFree(cwd);
#endif
 s.cache=xideToolchainsCreate(); s.analysis=xlsWorkerCreate(NULL,DOC_LIMIT);
#ifdef XLS_COMPILER_XRT
 s.modules=xlsModuleStoreCreate(NULL);s.semanticAnalysis=xlsWorkerCreateWithModules(NULL,8,NULL,s.modules);s.cursorAnalysis=xlsWorkerCreateWithModules(NULL,8,NULL,s.modules);s.signatureAnalysis=xlsWorkerCreateWithModules(NULL,8,NULL,s.modules);
 /* The previous guard can still be retiring while the new adapter runs. */
 xtaskpoolconfig adapters={.Threads=2,.QueueLimit=2};
 s.snapshotAdapters=xrtTaskPoolCreate(&adapters);
#else
 s.semanticAnalysis=xlsWorkerCreate(NULL,8);s.cursorAnalysis=xlsWorkerCreate(NULL,8);s.signatureAnalysis=xlsWorkerCreate(NULL,8);
#endif
#ifdef _WIN32
 InitializeCriticalSection(&s.lock); s.event=CreateEventW(NULL,FALSE,FALSE,NULL);
#else
 s.event=xrtEventCreate(false,false);
#endif
 if(s.compiler && s.directory && s.cache && s.analysis && s.semanticAnalysis && s.cursorAnalysis && s.signatureAnalysis && s.event)
  s.reader=xlsStdioReaderStart(receive,readerFinished,&s);
 if(s.reader) while(!s.exitRequested && !s.writeFailed) {
  int deferred=0;message* m=analysisLeaseNext(&s,&deferred);
  serverLock(&s.lock);int eof=s.eof,failed=s.readFailed;serverUnlock(&s.lock);
  if(deferred)analysisLeaseInvalidate(&s);
  if(m) { s.activeMessageBytes=m->size;dispatch(&s,m->value);s.activeMessageBytes=0;xrtValueRelease(m->value); free(m); } else if(eof && !deferred) { s.exitCode=failed ? 2 : 1; break; }
  pollEditorRetirement(&s);
#ifdef XLS_COMPILER_XRT
  pollAutomaticWorkspace(&s);
#endif
  pollGuard(&s); pollCheck(&s); pollCompletion(&s); pollSignature(&s); pollNative(&s); pollSemantic(&s); diagnosticPoll(&s); diagnosticPullPoll(&s);
#ifdef XLS_COMPILER_XRT
  pollReferences(&s);
  pollRenames(&s);
  pollWorkspaceSymbols(&s);
  pollWorkspaceRefresh(&s);
#endif
  analysisLeasePoll(&s);
  if(!m && !deferred && !s.exitRequested && !s.writeFailed) {
   uint32_t wait=ownerWaitMs(&s);
#ifdef _WIN32
   HANDLE waits[5]={s.event}; DWORD count=1;
   if(s.signatureCancelled){HANDLE h=xideLanguageCheckWorkerSignal(s.signature);if(h)waits[count++]=h;}
   if(s.completionCancelled) { HANDLE h=xideLanguageCheckWorkerSignal(s.completion); if(h) waits[count++]=h; }
   if(s.guardCancelled) { HANDLE h=xideLanguageCheckWorkerSignal(s.guard); if(h) waits[count++]=h; }
   if(s.check) { HANDLE h=xideLanguageCheckWorkerSignal(s.check); if(h) waits[count++]=h; }
   /* A retired guard can exit after pollCompletion. Wake on the real thread
      signal, so a new query never waits for the 10 ms fallback timer. */
   if(WaitForMultipleObjects(count,waits,FALSE,wait==UINT32_MAX ? INFINITE : wait)==WAIT_FAILED){s.exitCode=2;break;}
#else
   xwaitresult result=wait==UINT32_MAX ? xrtEventWait(s.event) : xrtEventWaitFor(s.event,XIDE_XRT_TIMEOUT_MS(wait));
   if(result==XWAIT_ERROR){s.exitCode=2;break;}
#endif
  }
 }
 xlsStdioReaderStop(s.reader);
 for(size_t i=0;i<DOC_LIMIT;++i) if(s.native[i].query) { xlsQueryCancel(s.native[i].query); releaseNative(&s.native[i]); }
 for(size_t i=0;i<DOC_LIMIT;++i) if(s.semantic[i].id) releaseSemantic(&s.semantic[i]);
 #ifdef XLS_COMPILER_XRT
 for(size_t i=0;i<4;++i){xideSemanticTokenJobDestroy(s.tokenJobs[i]);s.tokenJobs[i]=NULL;}
 cancelRenames(&s,NULL,0,"Server stopped.");xideRenameCandidatesDestroy(s.renames);
 cancelReferences(&s,NULL,0,"Server stopped.");xideProjectReferencesDestroy(s.references);
 workspaceRefreshCancel(&s,0);cancelWorkspaceSymbols(&s,NULL,0,"Server stopped.");xideWorkspaceSymbolsDestroy(s.workspaceSymbols);
 automaticWorkspaceCancel(&s,0);automaticWorkspaceCancelRequests(&s,NULL,0,"Server stopped.");xideWorkspaceDiscoveryDestroy(s.discovery.service);xideDiscoverySnapshotRelease(s.discovery.installed);free(s.discovery.package);
#endif
 diagnosticStop(&s); xideDiagnosticStoreDestroy(s.diagnostics); xrtValueRelease(s.diagnosticAnalysis);xrtValueRelease(s.diagnosticOverlayState);
 for(size_t i=0;i<sizeof(s.editorRetirements)/sizeof(*s.editorRetirements);++i)xrtFutureDestroy(s.editorRetirements[i].future);
 xlsWorkerDestroy(s.analysis);
 xideLanguageCheckDestroy(s.signature);xrtValueRelease(s.signatureId);xrtValueRelease(s.signaturePendingId);free(s.signatureUri);xlsWorkerDestroy(s.signatureAnalysis);
 xideLanguageCheckDestroy(s.completion); xrtValueRelease(s.completionId); xrtValueRelease(s.completionPendingId); free(s.completionUri);
 xideLanguageCheckDestroy(s.check); xideLanguageCheckDestroy(s.guard);
#ifdef XLS_COMPILER_XRT
 if(s.completionAdapter)xrtTaskPoolDestroy(s.completionAdapter);
 if(s.signatureAdapter)xrtTaskPoolDestroy(s.signatureAdapter);
 if(s.snapshotAdapters)xrtTaskPoolDestroy(s.snapshotAdapters);
#endif
 xlsWorkerDestroy(s.semanticAnalysis); xlsWorkerDestroy(s.cursorAnalysis); xrtValueRelease(s.guardId); free(s.guardUri); xrtValueRelease(s.checkId); xrtValueRelease(s.publishedGroups); xideToolchainsDestroy(s.cache);
#ifdef XLS_COMPILER_XRT
 xlsModuleStoreRelease(s.modules);xideWorkspaceFoldersRelease(s.folders);
#endif
 while(s.head) { message* m=s.head; s.head=m->next; xrtValueRelease(m->value); free(m); }
 while(s.deferredHead) {message* m=s.deferredHead;s.deferredHead=m->next;xrtValueRelease(m->value);free(m);}
 xrtValueRelease(s.analysisLeaseId);
 for(int i=0;i<DOC_LIMIT;++i) clearDocument(&s,i);
 xideAnalysisCatalogDestroy(s.catalog);
 xrtValueRelease(s.catalogValue);
#ifdef _WIN32
 if(s.event) { CloseHandle(s.event); } DeleteCriticalSection(&s.lock);
#else
 if(s.event)xrtEventDestroy(s.event);
 xrtMutexUnit(&s.lock);
#endif
 free(s.compiler); free(s.directory); return s.writeFailed ? 2 : s.exitCode;
}
