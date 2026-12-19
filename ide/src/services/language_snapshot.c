#include "services/language_input_owned.h"
#include "platform/receipt_time.h"
/* Immutable open-document overlays and verified per-file diagnostics.
   Runtime is owned by XGE in the GUI, compiler XRT in the standalone LS. */
#include "services/language_check_internal.h"
#include "services/semantic_completion.h"
#include "services/c_bridge_map.h"
#include "platform/path.h"
#include "platform/file_io.h"
#include "editor/coordinates.h"
#include "protocol/lsp_wire.h"
#include "analysis/input_view.h"
#include "services/reference_document.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <limits.h>
#ifndef _WIN32
#include <errno.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif
#ifdef XLS_COMPILER_XRT
#include "analysis/semantic.h"
#include "analysis/frontend_ir_exit.h"
#include "analysis/completion_unit.h"
#include "analysis/check.h"
#include "analysis/import_sites.h"
#include "analysis/import_header.h"
#include "analysis/check_ir.h"
#include "analysis/index_entities.h"
#include "protocol/signature_help.h"
#include "analysis/frontend_internal.h"
static int nativeCancelled(void* user);
#endif
#define FILE_LIMIT (8u*1024u*1024u)
#define GRAPH_LIMIT (64u*1024u*1024u)
#define GRAPH_FILES 512u
#define OUTPUT_LIMIT (4u*1024u*1024u)
/* A disk source without CR can share its post-BOM bytes with the text view. */
typedef struct source_item { char* path; const char *text,*original; const xvalue* report; int overlay; bool borrowed,bomPrefix; } source_item;
typedef struct source_graph { source_item* items; size_t count,bytes; const xvalue* resolution;
#ifdef XLS_COMPILER_XRT
 xls_semantic_check* checked;
 xls_semantic_completion* completed;
 xls_signature_help* signature;
#endif
} source_graph;
static xstrview sv(const char* s) { return (xstrview){s,strlen(s)}; }
static xvalue* get(const xvalue* o,const char* key) { return o && xrtValueType(o)==XVALUE_OBJECT ? xrtValueObjectGet(o,sv(key)) : NULL; }
static const char* string(const xvalue* v) { xstrview s={0}; return v && xrtValueGetString(v,&s) && !memchr(s.Data,0,s.Size) && s.Size<=INT_MAX && (!s.Size || xidePlatformUtf8(s.Data,s.Size)) ? s.Data : NULL; }
static int put(xvalue* o,const char* key,xvalue* value) { return value && xrtValueObjectSetNew(o,sv(key),value); }
static int fail(xide_model_error* e,const char* message) { e->code=XIDE_MODEL_INVALID; snprintf(e->message,sizeof(e->message),"%s",message); return 0; }
static int cancelled(xide_language_check* q) { return xideCheckCancelled(q) || (q->externalCancel && q->externalCancel(q->externalUser)); }
static int symbolsCancelled(void* user){return cancelled(user);}
#ifdef XLS_COMPILER_XRT
static int nativeCancelled(void* user) { return cancelled(user); }
static void nativeQueryWake(void* user) { xideCheckEventSet((xide_check_event)user); }
static xide_check_event nativeEvent(xide_language_check* q)
{
#ifdef _WIN32
 (void)q;
 return CreateEventW(NULL,FALSE,FALSE,NULL);
#else
 return q->stopEvent;
#endif
}
static int waitNative(xide_language_check* q,xide_check_event event)
{
#ifdef _WIN32
 HANDLE waits[2]={q->stopEvent,event};
 return WaitForMultipleObjects(2,waits,FALSE,INFINITE)!=WAIT_FAILED;
#else
 (void)q;
 return xrtEventWait(event)==XWAIT_OK;
#endif
}
static void releaseNativeEvent(xide_check_event event)
{
#ifdef _WIN32
 if(event)CloseHandle(event);
#else
 (void)event;
#endif
}
static void bindNativeQuery(xide_language_check* q,xls_query* query)
{
 xideCheckLock(&q->lock);q->activeNativeQuery=query;
 if(xideCheckCancelled(q))xlsQueryCancel(query);
 xideCheckUnlock(&q->lock);
}
static void destroyNativeQuery(xide_language_check* q,xls_query* query)
{
 xideCheckLock(&q->lock);if(q->activeNativeQuery==query)q->activeNativeQuery=NULL;xideCheckUnlock(&q->lock);
 xlsQueryDestroy(query);
}
static int retainedNative(const xide_language_check* q)
{ return q->semanticActor && (q->semanticTarget || q->configuredEntry); }
static int captureDeclarations(xide_language_check* q,xls_semantic_check* checked,const xide_semantic_source* sources,size_t count,xide_model_error* error)
{
 xide_navigation_snapshot* proof=xideSemanticNavigationCapture(checked,sources,count,error);
 if(proof){
  int ready;
  if(q->cachedCheck)ready=xideSemanticNavigationPrepareTransientPoints(proof,xlsWorkerProjectionStore(q->semanticActor),error);
  else ready=xideSemanticNavigationBindAndPreparePoints(proof,xlsWorkerProjectionStore(q->semanticActor),error);
  if(ready>=0)q->symbols=xideSemanticSymbolsFromNavigation(proof,symbolsCancelled,q,&q->symbolWork,error);
  xideSemanticNavigationDestroy(proof);
 }else if(!error->code)q->symbols=xideSemanticSymbolsCreateTyped(xlsSemanticCheckTypedIndex(checked),sources,count,symbolsCancelled,q,&q->symbolWork,error);
 q->symbolState=q->symbols ? 3 : -1;
 return q->symbols!=NULL;
}
static int sessionCacheStats(xvalue* stats,const xide_language_check* q)
{
 const xls_worker_cache_stats* s=&q->sessionCache;xvalue* value=xrtValueObject();
 int okay=value && put(value,"hits",xrtValueInt((int64)s->hits)) && put(value,"misses",xrtValueInt((int64)s->misses)) &&
  put(value,"evictions",xrtValueInt((int64)s->evictions)) && put(value,"pruned",xrtValueInt((int64)s->pruned)) &&
  put(value,"allocationFallbacks",xrtValueInt((int64)s->allocationFallbacks)) && put(value,"sessions",xrtValueInt((int64)s->sessions)) &&
  put(value,"inputStorageBytes",xrtValueInt((int64)s->inputStorageBytes)) && put(value,"sessionLimit",xrtValueInt((int64)s->sessionLimit)) &&
  put(value,"inputStorageLimit",xrtValueInt((int64)s->inputStorageLimit)) && put(value,"inputBudgetExceeded",xrtValueBool(s->inputBudgetExceeded!=0));
 if(okay){okay=put(stats,"sessionCache",value);value=NULL;}xrtValueRelease(value);return okay;
}
static int memoTypeStats(xvalue* stats,xls_ast_intern_work work)
{
 xvalue* value=xrtValueObject();int okay=value!=NULL;
#define MEMO_TYPE_FIELD(field) okay=okay && put(value,#field,xrtValueInt((int64)work.field))
 MEMO_TYPE_FIELD(references);MEMO_TYPE_FIELD(uniqueRoots);MEMO_TYPE_FIELD(hits);MEMO_TYPE_FIELD(treeBytes);
 MEMO_TYPE_FIELD(keyBytes);MEMO_TYPE_FIELD(peakKeyBytes);MEMO_TYPE_FIELD(fallbacks);
#undef MEMO_TYPE_FIELD
 if(okay){okay=put(stats,"memoTypes",value);value=NULL;}xrtValueRelease(value);return okay;
}
#if XLS_EXPERIMENTAL_IR_EXIT_REUSE
static int exitIrStats(xvalue* stats,const xls_semantic_check* check)
{xls_exit_result_work work=xlsExitCheckWork(check);
if(!work.queried&&!work.knownBytes)return 1;
xvalue* value=xrtValueObject();int okay=value!=NULL;
#define EXIT_FIELD(field) okay=okay&&put(value,#field,xrtValueInt((int64)work.field))
EXIT_FIELD(queried);EXIT_FIELD(reused);EXIT_FIELD(captured);EXIT_FIELD(declined);EXIT_FIELD(originals);EXIT_FIELD(keyBytes);EXIT_FIELD(knownBytes);EXIT_FIELD(limitBytes);
#undef EXIT_FIELD
if(okay){okay=put(stats,"irExit",value);value=NULL;}xrtValueRelease(value);return okay;}
#endif
static int irFragmentStats(xvalue* stats,xls_check_ir_work work)
{
 xvalue* value=xrtValueObject();int okay=value!=NULL;
#define IR_FRAGMENT_FIELD(field) okay=okay && put(value,#field,xrtValueInt((int64)work.field))
 IR_FRAGMENT_FIELD(checked);IR_FRAGMENT_FIELD(reused);IR_FRAGMENT_FIELD(captured);IR_FRAGMENT_FIELD(nodesReused);
 IR_FRAGMENT_FIELD(bytes);IR_FRAGMENT_FIELD(declined);IR_FRAGMENT_FIELD(textNodes);IR_FRAGMENT_FIELD(textBytes);IR_FRAGMENT_FIELD(ownerBytes);
#undef IR_FRAGMENT_FIELD
 if(okay){okay=put(stats,"irFragments",value);value=NULL;}xrtValueRelease(value);return okay;
}
static int persistentIrStats(xvalue* stats,xls_check_ir_persistent_work work)
{
 xvalue* value=xrtValueObject();int okay=value!=NULL;
#define PERSISTENT_IR_FIELD(field) okay=okay && put(value,#field,xrtValueInt((int64)work.field))
 PERSISTENT_IR_FIELD(built);PERSISTENT_IR_FIELD(reused);PERSISTENT_IR_FIELD(captured);PERSISTENT_IR_FIELD(verified);
#if XLS_EXPERIMENTAL_IR_NODE_VIEWS
 PERSISTENT_IR_FIELD(nodesCopied);PERSISTENT_IR_FIELD(nodesShared);PERSISTENT_IR_FIELD(tablesShared);PERSISTENT_IR_FIELD(certificatesReused);PERSISTENT_IR_FIELD(keyBytes);
#else
 PERSISTENT_IR_FIELD(nodesCopied);PERSISTENT_IR_FIELD(tablesShared);PERSISTENT_IR_FIELD(keyBytes);
#endif
 PERSISTENT_IR_FIELD(metadataBytes);PERSISTENT_IR_FIELD(declined);PERSISTENT_IR_FIELD(prepared);
#undef PERSISTENT_IR_FIELD
 if(okay){okay=put(stats,"lastBuildPersistentIr",value);value=NULL;}xrtValueRelease(value);return okay;
}
static int derivedIrStats(xvalue* stats,xls_check_ir_derived_work work)
{
 xvalue* value=xrtValueObject();int okay=value!=NULL;
#define DERIVED_IR_FIELD(field) okay=okay && put(value,#field,xrtValueInt((int64)work.field))
 DERIVED_IR_FIELD(contexts);DERIVED_IR_FIELD(checked);DERIVED_IR_FIELD(reused);DERIVED_IR_FIELD(captured);
 DERIVED_IR_FIELD(declined);DERIVED_IR_FIELD(nodesSkipped);DERIVED_IR_FIELD(rowsApplied);DERIVED_IR_FIELD(bytes);
#undef DERIVED_IR_FIELD
 if(okay){okay=put(stats,"irDerived",value);value=NULL;}xrtValueRelease(value);return okay;
}
static int semanticReadStats(xvalue* stats,const xls_semantic_check* check)
{
 xls_sem_read_work work=xlsSemanticCheckReads(check);xvalue* value=xrtValueObject();int okay=value!=NULL;
#define SEM_READ_FIELD(field) okay=okay && put(value,#field,xrtValueInt((int64)work.field))
 SEM_READ_FIELD(contexts);SEM_READ_FIELD(contextHits);SEM_READ_FIELD(recorded);SEM_READ_FIELD(negative);
 SEM_READ_FIELD(matched);SEM_READ_FIELD(rejected);SEM_READ_FIELD(reused);SEM_READ_FIELD(bytes);
 SEM_READ_FIELD(observations);SEM_READ_FIELD(typedComparisons);SEM_READ_FIELD(scratchReuses);SEM_READ_FIELD(scratchBytes);
 SEM_READ_FIELD(valueBytes);
#undef SEM_READ_FIELD
 if(okay){okay=put(stats,"semanticReads",value);value=NULL;}xrtValueRelease(value);return okay;
}
static int moduleSyntaxStats(xvalue* stats,const xls_semantic_check* check)
{
 xls_parse_work work=xlsSemanticCheckModuleParseWork(check);xvalue* value=xrtValueObject();
 int okay=value && put(value,"full",xrtValueInt((int64)work.full)) && put(value,"fragments",xrtValueInt((int64)work.fragments)) &&
  put(value,"reused",xrtValueInt((int64)work.reused)) && put(value,"bytes",xrtValueInt((int64)work.bytes));
 if(okay){okay=put(stats,"lastBuildModuleSyntax",value);value=NULL;}xrtValueRelease(value);return okay;
}
static int checkMaterializationStats(xvalue* stats,const xls_semantic_check* check)
{
 xls_ast_materialize_work work=xlsSemanticCheckMaterializationWork(check);xvalue* value=xrtValueObject();
 int okay=value!=NULL;
#define MATERIALIZATION_FIELD(name) okay=okay && put(value,#name,xrtValueInt((int64)work.name))
 MATERIALIZATION_FIELD(calls);MATERIALIZATION_FIELD(pooledCopies);MATERIALIZATION_FIELD(heapCopies);
 MATERIALIZATION_FIELD(poolFallbacks);MATERIALIZATION_FIELD(nodes);MATERIALIZATION_FIELD(pages);MATERIALIZATION_FIELD(chargedBytes);
#undef MATERIALIZATION_FIELD
 if(okay){okay=put(stats,"lastBuildMaterialization",value);value=NULL;}xrtValueRelease(value);return okay;
}
static int checkCanonicalStats(xvalue* stats,const xls_semantic_check* check)
{
 xls_index_canonical_work work=xlsSemanticCheckCanonicalWork(check);xvalue* value=xrtValueObject();int okay=value!=NULL;
#define CANONICAL_FIELD(name) okay=okay && put(value,#name,xrtValueInt((int64)work.name))
 CANONICAL_FIELD(captured);CANONICAL_FIELD(reused);CANONICAL_FIELD(valuesReused);CANONICAL_FIELD(calls);
 CANONICAL_FIELD(declined);CANONICAL_FIELD(fallbacks);CANONICAL_FIELD(retainedBytes);
#undef CANONICAL_FIELD
 if(okay){okay=put(stats,"lastBuildIndexCanonical",value);value=NULL;}xrtValueRelease(value);return okay;
}
static int entityInterfaceStats(xvalue* stats,const xls_semantic_check* check)
{
 xls_entity_version_info info=xlsEntityViewVersions(xlsSemanticIndexEntities(xlsSemanticCheckTypedIndex(check)));xvalue* value=xrtValueObject();
 int okay=value && put(value,"symbols",xrtValueInt((int64)info.symbols)) && put(value,"types",xrtValueInt((int64)info.types)) &&
  put(value,"bytes",xrtValueInt((int64)info.bytes)) && put(value,"declined",xrtValueInt((int64)info.declined));
 if(okay){okay=put(stats,"entityInterfaces",value);value=NULL;}xrtValueRelease(value);return okay;
}
static xls_semantic_check* retainedCheck(xide_language_check* q,xide_model_error* e)
{
 xls_analysis_document documents[64];
 for(size_t i=0;i<q->snapshotCount;++i) documents[i]=(xls_analysis_document){q->snapshotKeys[i],q->snapshots[i].path,
  q->snapshotTexts[i],q->snapshotIdentities[i],(uint64_t)((int64_t)q->snapshots[i].version-INT_MIN)};
 xide_check_event event=nativeEvent(q);
 xls_query* query=event ? (q->cachedCheck ? xlsWorkerCachedCheckInContext : xlsWorkerCheckInContext)(q->semanticActor,q->context,documents,q->snapshotCount,q->semanticTarget) : NULL;
 bindNativeQuery(q,query);
 xls_semantic_check* result=NULL;
 if(!query || !xlsQuerySetWake(query,nativeQueryWake,event)) { fail(e,"Cannot submit retained semantic analysis."); goto done; }
 for(;;) {
  if(cancelled(q)) break;
  enum xls_query_state state=xlsQueryCheckResult(query,&result,&q->semanticStats,&q->semanticThread,e->message,sizeof(e->message));
  if(state==XLS_QUERY_READY) {xlsQuerySessionCache(query,&q->sessionCache);break;}
  if(state!=XLS_QUERY_PENDING) { e->code=XIDE_MODEL_INVALID; break; }
  if(!waitNative(q,event)) { fail(e,"Cannot wait for retained semantic analysis."); break; }
 }
done:
 if(cancelled(q) || !result) { xlsQueryCancel(query); xlsSemanticCheckDestroy(result); result=NULL; }
 /* Removing a Future watch joins callbacks, not the running analysis. The
    actor owns its captured inputs and cooperates with cancellation itself. */
 destroyNativeQuery(q,query); releaseNativeEvent(event); return result;
}
static xls_semantic_completion* retainedCompletion(xide_language_check* q,xide_model_error* e)
{
 xls_analysis_document documents[64]; const char* target=NULL;
 for(size_t i=0;i<q->snapshotCount;++i) {
  documents[i]=(xls_analysis_document){q->snapshotKeys[i],q->snapshots[i].path,q->snapshotTexts[i],
   q->snapshotIdentities[i],(uint64_t)((int64_t)q->snapshots[i].version-INT_MIN)};
  if(xidePathLexicalEqual(q->queryPath,q->snapshots[i].path)) target=q->snapshotKeys[i];
 }
 xide_check_event event=nativeEvent(q);
 xls_query* query=event && target ? xlsWorkerCompletionInContext(q->semanticActor,q->context,documents,q->snapshotCount,
  q->semanticTarget,target,(size_t)q->queryOffset) : NULL;
 bindNativeQuery(q,query);
 xls_semantic_completion* result=NULL;
 if(!query || !xlsQuerySetWake(query,nativeQueryWake,event)) { fail(e,"Cannot submit retained cursor analysis."); goto done; }
 for(;;) {
  if(cancelled(q)) break;
  enum xls_query_state state=xlsQueryCompletionResult(query,&result,&q->completionStats,&q->semanticThread,e->message,sizeof(e->message));
  if(state==XLS_QUERY_READY) {xlsQuerySessionCache(query,&q->sessionCache);break;}
  if(state!=XLS_QUERY_PENDING) { e->code=XIDE_MODEL_INVALID; break; }
  if(!waitNative(q,event)) { fail(e,"Cannot wait for retained cursor analysis."); break; }
 }
done:
 if(cancelled(q) || !result) { xlsQueryCancel(query); xlsSemanticCompletionDestroy(result); result=NULL; }
 destroyNativeQuery(q,query); releaseNativeEvent(event); return result;
}
static xls_signature_help* retainedSignature(xide_language_check* q,xide_model_error* e)
{
 xls_analysis_document documents[64];const char* target=NULL;
 for(size_t i=0;i<q->snapshotCount;++i){documents[i]=(xls_analysis_document){q->snapshotKeys[i],q->snapshots[i].path,q->snapshotTexts[i],q->snapshotIdentities[i],(uint64_t)((int64_t)q->snapshots[i].version-INT_MIN)};if(xidePathLexicalEqual(q->queryPath,q->snapshots[i].path))target=q->snapshotKeys[i];}
 xide_check_event event=nativeEvent(q);
 xls_query* query=event && target ? xlsWorkerSignatureInContext(q->semanticActor,q->context,documents,q->snapshotCount,q->semanticTarget,target,(size_t)q->queryOffset) : NULL;
 bindNativeQuery(q,query);
 xls_signature_help* result=NULL;
 if(!query || !xlsQuerySetWake(query,nativeQueryWake,event)){fail(e,"Cannot submit retained signature analysis.");goto done;}
 for(;;){
  if(cancelled(q))break;
  enum xls_query_state state=xlsQuerySignatureResult(query,&result,&q->signatureStats,&q->semanticThread,e->message,sizeof(e->message));
  if(state==XLS_QUERY_READY){xlsQuerySessionCache(query,&q->sessionCache);break;}
  if(state!=XLS_QUERY_PENDING){e->code=XIDE_MODEL_INVALID;break;}
  if(!waitNative(q,event)){fail(e,"Cannot wait for retained signature analysis.");break;}
 }
done:
 if(cancelled(q) || !result){xlsQueryCancel(query);xlsSignatureRelease(result);result=NULL;}
 destroyNativeQuery(q,query);releaseNativeEvent(event);return result;
}
static int retainedPathsDistinct(xide_language_check* q)
{
 if(q->snapshotCount<2) return !cancelled(q);
 const char* paths[64];for(size_t i=0;i<q->snapshotCount;++i)paths[i]=q->snapshots[i].path;
 return xidePathsDistinct(paths,q->snapshotCount,nativeCancelled,q);
}
static int nativeAnalysis(xide_language_check* q,char** json,int* code,xls_semantic_check** checked,xls_semantic_completion** completed,xide_model_error* e)
{
 if(q->retainedSnapshots && !retainedPathsDistinct(q)) {
  if(cancelled(q)) return 0;
  return fail(e,"Retained source paths resolve to the same physical file.");
 }
 int retained=retainedNative(q);
 xls_semantic_input inputs[64];
 if(!retained) {
  for(size_t i=0;i<q->snapshotCount;++i)
   inputs[i]=(xls_semantic_input){q->snapshots[i].path,q->snapshots[i].text,strlen(q->snapshots[i].text)};
 }
 size_t size=0; char* report=NULL;
 if(q->queryPath) {
  xls_semantic_completion* result=retained ? retainedCompletion(q,e) : xlsSemanticCompletionCreateInContext(q->context,q->path,q->queryPath,(size_t)q->queryOffset,
   inputs,q->snapshotCount,nativeCancelled,q,e->message,sizeof(e->message));
  if(!result) { e->code=XIDE_MODEL_INVALID; return 0; }
  q->entryParseWork=xlsSemanticCompletionEntryWork(result);
  q->moduleParseWork=xlsSemanticCompletionModuleWork(result);
  *completed=result;
  report=xlsSemanticCompletionJsonCancellable(result,&size,nativeCancelled,q);
  *code=xlsSemanticCompletionInfo(result).available ? 0 : 1;
 } else {
  xls_semantic_check* result=retained ? retainedCheck(q,e) :
   xlsSemanticCheckCreateInContext(q->context,q->path,inputs,q->snapshotCount,1,nativeCancelled,q,e->message,sizeof(e->message));
  if(!result) { e->code=XIDE_MODEL_INVALID; return 0; }
  *checked=result;
  q->entryParseWork=xlsSemanticCheckEntryWork(result);
  q->moduleParseWork=xlsSemanticCheckModuleWork(result);
  report=xlsSemanticCheckReportJsonCancellable(result,&size,nativeCancelled,q);
  *code=xlsSemanticCheckInfo(result).accepted ? 0 : 1;
 }
 /* Keep the legacy adapter's malloc ownership at this one compatibility
    boundary; the analysis API itself has typed facts and explicit ownership. */
 if(report && size<=(q->queryPath ? 12u*1024u*1024u : XLS_CHECK_REPORT_BYTES) && !cancelled(q)) {
  *json=malloc(size+1); if(*json) memcpy(*json,report,size+1);
 }
 xlsSemanticStringFree(report);
 return *json!=NULL;
}
#endif
static int integer(const xvalue* v,int64* n,int64 min,int64 max) { return xrtValueGetInt(v,n) && *n>=min && *n<=max; }
static int digestEqual(const unsigned char digest[32],const xvalue* value)
{
 const char* expected=string(value); char hex[65];
 if(!expected || strlen(expected)!=64) return 0;
 for(int i=0;i<32;++i) snprintf(hex+2*i,3,"%02x",digest[i]);
 return !strcmp(expected,hex);
}
static int hash(const void* bytes,size_t size,const xvalue* value)
{unsigned char digest[32];return xrtSha256(bytes,size,digest) && digestEqual(digest,value);}
/* Overlay raw/text reports describe the same post-BOM bytes. Require both
   complete digests to agree before verifying that one digest against input;
   neither an unchecked second field nor a second full-source hash is needed. */
static int overlayHash(const void* bytes,size_t size,const xvalue* text,const xvalue* raw)
{
 const char *a=string(text),*b=string(raw);
 return a && b && strlen(a)==64 && strlen(b)==64 && !memcmp(a,b,64) && hash(bytes,size,text);
}
static int absolute(const char* path)
{
#ifdef _WIN32
 if(!path) return 0;
 int drive=(path[0]>='A' && path[0]<='Z') || (path[0]>='a' && path[0]<='z');
 return (drive && path[1]==':' && (path[2]=='/' || path[2]=='\\')) || (path[0]=='/' && path[1]=='/') || (path[0]=='\\' && path[1]=='\\');
#else
 return path && path[0]=='/';
#endif
}
static int formatted(const xvalue* value,const char* expected) { const char* text=string(value); return text && !strcmp(text,expected); }
static int infoEqual(const xfileinfo* a,const xfileinfo* b)
{
 uint32 required=XFILE_INFO_SIZE|XFILE_INFO_MODIFY_TIME|XFILE_INFO_IDENTITY;
 return a->Type==XFILE_TYPE_FILE && b->Type==XFILE_TYPE_FILE && (a->Available&required)==required && (b->Available&required)==required && a->Available==b->Available && a->Size==b->Size && a->Device==b->Device && a->Identity==b->Identity && a->Modified==b->Modified && a->Attributes==b->Attributes && (!(a->Available&XFILE_INFO_CHANGE_TIME) || a->Changed==b->Changed);
}
static int metadata(const xvalue* item,const xfileinfo* info)
{
 const xvalue* m=get(item,"metadata"); int64 available=0,attributes=0; char text[32];
 if(!integer(get(m,"available"),&available,0,UINT_MAX) || !integer(get(m,"attributes"),&attributes,0,UINT_MAX) || available!=info->Available || attributes!=info->Attributes) return 0;
 snprintf(text,sizeof(text),"%016llx",(unsigned long long)info->Device); if(!formatted(get(m,"device"),text)) return 0;
 snprintf(text,sizeof(text),"%016llx",(unsigned long long)info->Identity); if(!formatted(get(m,"identity"),text)) return 0;
 return xideReceiptMetadataTimesMatch(m,info);
}
int xideLanguageInputFileMatchesInfo(const xvalue* report,const xfileinfo* info)
{int64 size=0;return info&&formatted(get(report,"origin"),"disk")&&integer(get(report,"rawSize"),&size,0,FILE_LIMIT)&&info->Type==XFILE_TYPE_FILE&&info->Size==(uint64)size&&metadata(report,info);}
/* Compiler positions count Unicode scalars; CRLF/CR are one line break. */
static char* normalized(const char* text,size_t size)
{
 char* out=malloc(size+1); if(!out) return NULL; size_t at=0;
 for(size_t i=0;i<size;++i) { if(text[i]=='\r') { if(i+1<size && text[i+1]=='\n') ++i; out[at++]='\n'; } else out[at++]=text[i]; }
 out[at]=0; return out;
}
static char* readDiskSource(const char* path,const xvalue* item,int (*stop)(void*),void* user,
 size_t* length,size_t* prefix,xide_model_error* e)
{
 int64 rawSize=0,textSize=0; xfileinfo first,last,named; unsigned char probe; size_t done=0,probeSize=0,bom=0; char* raw=NULL;
 if(!integer(get(item,"rawSize"),&rawSize,0,FILE_LIMIT) || !integer(get(item,"textSize"),&textSize,0,FILE_LIMIT)) { fail(e,"源码报告长度无效。"); return NULL; }
 xfile file=xideIoOpen(path,XFILE_READ);
 int okay=file && xideIoReceiptFileStat(file,&first) && infoEqual(&first,&first) && first.Size==(uint64)rawSize && metadata(item,&first);
 if(okay) { raw=malloc((size_t)rawSize+1); okay=raw!=NULL; }
 if(okay) okay=(!stop || !stop(user)) && xrtReadFull(file,raw,(size_t)rawSize,&done) && done==(size_t)rawSize && xrtRead(file,&probe,1,&probeSize) && !probeSize && xideIoReceiptFileStat(file,&last) && infoEqual(&first,&last) && xideIoReceiptStat(path,&named) && infoEqual(&first,&named) && hash(raw,done,get(item,"rawSha256"));
 if(file && !xrtClose(file)) okay=0;
 if(okay) {
  raw[done]=0; if(done>=3 && !memcmp(raw,"\xef\xbb\xbf",3)) bom=3;
  okay=done-bom==(size_t)textSize && !memchr(raw+bom,0,done-bom) && (!(done-bom) || xidePlatformUtf8((const char*)raw+bom,done-bom)) && hash(raw+bom,done-bom,get(item,"textSha256"));
 }
 if(!okay || (stop && stop(user))) { free(raw); fail(e,"磁盘输入与编译器使用的源码摘要、身份或编码不一致。"); return NULL; }
 *length=done-bom;*prefix=bom;return raw;
}
char* xideLanguageReadDiskProof(const char* path,const xvalue* item,int (*stop)(void*),void* user,char** original,xide_model_error* e)
{
 if(original) *original=NULL;
 size_t length=0,bom=0;
 char* raw=readDiskSource(path,item,stop,user,&length,&bom,e); if(!raw)return NULL;
 char* text=normalized(raw+bom,length);
 if(text && original) { if(bom)memmove(raw,raw+bom,length+1); *original=raw; }
 else free(raw);
 if(!text)fail(e,"磁盘输入与编译器使用的源码摘要、身份或编码不一致。");
 return text;
}
int xideLanguageReadDiskSnapshot(const char* path,const xvalue* input,int (*stop)(void*),void* user,xide_text_file* snapshot,xide_model_error* e)
{
 xide_model_error fallback={0};if(!e)e=&fallback;if(!snapshot)return fail(e,"缺少磁盘快照输出。");
 char* original=NULL;char* text=xideLanguageReadDiskProof(path,input,stop,user,&original,e);int64 raw=0,size=0;
 if(!text || !original || !xrtValueGetInt(get(input,"rawSize"),&raw) || !xrtValueGetInt(get(input,"textSize"),&size) || (raw-size!=0 && raw-size!=3)){free(text);free(original);return fail(e,"磁盘快照长度无效。");}
 size_t crlf=0,lf=0,cr=0;for(size_t i=0;i<(size_t)size;++i){if(stop && !(i&4095u) && stop(user)){free(text);free(original);return fail(e,"磁盘快照已取消。");}if(original[i]=='\r'){if(i+1<(size_t)size && original[i+1]=='\n'){++i;++crlf;}else ++cr;}else if(original[i]=='\n')++lf;}
 int bom=raw-size==3;if(bom){memmove(original+3,original,(size_t)size+1);memcpy(original,"\xef\xbb\xbf",3);}
 if(stop && stop(user)){free(text);free(original);return fail(e,"磁盘快照已取消。");}xideTextFileClear(snapshot);*snapshot=(xide_text_file){.raw=(unsigned char*)original,.rawLength=(size_t)raw,.text=text,.bom=bom,.eol=crlf>lf && crlf>=cr?XIDE_TEXT_EOL_CRLF:cr>lf?XIDE_TEXT_EOL_CR:XIDE_TEXT_EOL_LF};return 1;
}
static int diskProofCancelled(void* user) {return cancelled(user);}
/* Read-only revalidation never needs a retained/normalized source body. Hash
 * raw and post-BOM bytes during one bounded read, keeping at most three pending
 * UTF8 bytes across chunks. XRT supplies all encoding and digest primitives.
 * This proves the same metadata, identity, hashes and strict text convention
 * as ReadDiskProof; it is not a name pin, byte lock or source-write authority. */
static int verifyDiskProof(xide_language_check* q,const char* path,const xvalue* item,
 const char* captured,xide_model_error* e)
{
 int64 rawSize=0,textSize=0;
 if(!integer(get(item,"rawSize"),&rawSize,0,FILE_LIMIT) || !integer(get(item,"textSize"),&textSize,0,FILE_LIMIT))return fail(e,"源码报告长度无效。");
 const char* failure="磁盘输入与编译器使用的源码摘要、身份或编码不一致。";
 unsigned char block[65540],rawDigest[32],textDigest[32],extra;xfileinfo first,last,named;
 xsha256 rawHash,textHash;xrtSha256Init(&rawHash);xrtSha256Init(&textHash);
 xfile file=cancelled(q)?NULL:xideIoOpen(path,XFILE_READ);size_t at=0,bom=0,pending=0,probe=0;
 int okay=file && xideIoReceiptFileStat(file,&first) && infoEqual(&first,&first) && first.Size==(uint64)rawSize && metadata(item,&first);
 while(okay && at<(size_t)rawSize){
  size_t want=(size_t)rawSize-at;if(want>65536)want=65536;size_t got=0;unsigned char* bytes=block+pending;
  okay=!cancelled(q) && xrtReadFull(file,bytes,want,&got) && got==want;if(!okay)break;
  size_t skip=0;
  if(!at) {
   if(got>=3 && !memcmp(bytes,"\xef\xbb\xbf",3))bom=skip=3;
   okay=(size_t)rawSize-bom==(size_t)textSize;
   if(!okay)break;
  }
  size_t payload=got-skip;
  if(captured && memcmp(bytes+skip,captured+(at+skip-bom),payload)) {
   failure="检查期间磁盘源码已变化。";
   okay=0;
   break;
  }
  okay=xrtSha256Update(&rawHash,bytes,got) && (!bom || xrtSha256Update(&textHash,bytes+skip,payload)) && !memchr(bytes+skip,0,payload);
  size_t length=pending+payload,error=0;unsigned char* text=block+skip;pending=0;
  if(okay && !xrtUtf8Valid((xstrview){(const char*)text,length},&error)){
   size_t read=0;uint32 scalar=0;
   if(error>=length || length-error>3 || xrtUtf8Decode((xstrview){(const char*)text+error,length-error},&scalar,&read)!=XUTF_MORE)okay=0;
   else {pending=length-error;memmove(block,text+error,pending);}
  }
  at+=got;
 }
 okay=okay && !pending && (size_t)rawSize-bom==(size_t)textSize && !cancelled(q) && xrtRead(file,&extra,1,&probe) && !probe &&
  xideIoReceiptFileStat(file,&last) && infoEqual(&first,&last) && xideIoReceiptStat(path,&named) && infoEqual(&first,&named) &&
  xrtSha256Final(&rawHash,rawDigest) && digestEqual(rawDigest,get(item,"rawSha256")) && (!bom || xrtSha256Final(&textHash,textDigest)) && digestEqual(bom?textDigest:rawDigest,get(item,"textSha256"));
 if(file && !xrtClose(file))okay=0;
 return okay && !cancelled(q) ? 1 : fail(e,failure);
}
static int diskProofValid(xide_language_check* q,const char* path,const xvalue* item,xide_model_error* e)
{
 int memo=q->proofMemo?xideLanguageProofMemoMatch(q->proofMemo,item,NULL,e):0;if(memo)return memo>0;
 return verifyDiskProof(q,path,item,NULL,e) && (!q->proofMemo || xideLanguageProofMemoRemember(q->proofMemo,item,NULL,e));
}
int xideLanguageCheckPackagePath(char** out,xide_model_error* e)
{
#ifdef _WIN32
 SetLastError(ERROR_SUCCESS); DWORD n=GetEnvironmentVariableW(L"XLANG_PACKAGE_PATH",NULL,0),code=GetLastError(); *out=NULL;
 if(!n) { if(code==ERROR_ENVVAR_NOT_FOUND) return 1; if(code==ERROR_SUCCESS) { *out=calloc(1,1); return *out!=NULL; } return fail(e,"无法读取包搜索环境。"); }
 if(n>32768) return fail(e,"包搜索环境超过限制。");
 wchar_t* w=malloc((size_t)n*sizeof(*w)); if(!w) return 0;
 DWORD got=GetEnvironmentVariableW(L"XLANG_PACKAGE_PATH",w,n); int bytes=got && got<n ? WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,w,-1,NULL,0,NULL,NULL) : 0;
 char* text=bytes ? malloc((size_t)bytes) : NULL;
 int okay=text && WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,w,-1,text,bytes,NULL,NULL); free(w);
 if(!okay) { free(text); return fail(e,"包搜索环境无法稳定转换为 UTF-8。"); } *out=text; return 1;
#else
 char* value=NULL;*out=NULL;
 if(!xrtEnvLookup("XLANG_PACKAGE_PATH",&value))return fail(e,"无法读取包搜索环境。");
 if(!value)return 1;
 size_t length=strlen(value);
 if(length>=32768u){xrtFree(value);return fail(e,"包搜索环境超过限制。");}
 *out=malloc(length+1);
 if(*out)memcpy(*out,value,length+1);
 xrtFree(value);
 return *out!=NULL;
#endif
}
static int packageCurrent(xide_language_check* q,xide_model_error* e,const char* message)
{
 if(q->context) {
  const char* expected=xlsContextSpec(q->context)->packagePath;
  int same=q->nativeSemantic && (expected && q->packagePath ? !strcmp(expected,q->packagePath) : expected==q->packagePath);
  return same ? 1 : fail(e,"原生上下文与捕获的包搜索输入不一致。");
 }
 char* now=NULL; if(!xideLanguageCheckPackagePath(&now,e)) return 0;
 int same=now && q->packagePath ? !strcmp(now,q->packagePath) : now==q->packagePath; free(now);
 return same ? 1 : fail(e,message);
}
static int capturePackage(xide_language_check* q,xide_model_error* e)
{
#ifdef XLS_COMPILER_XRT
 if(q->context) {
  const char* expected=xlsContextSpec(q->context)->packagePath;
  if(!q->nativeSemantic || (expected && !(q->packagePath=malloc(strlen(expected)+1))))
   return fail(e,"无法捕获原生上下文的包搜索输入。");
  if(expected) memcpy(q->packagePath,expected,strlen(expected)+1);
  return 1;
 }
#endif
 return xideLanguageCheckPackagePath(&q->packagePath,e);
}
static int resolutionKeyOrder(const void* a,const void* b)
{return xidePathNativeKeyCompare(*(xide_path_key*const*)a,*(xide_path_key*const*)b);}
static int resolution(xide_language_check* q,const xvalue* value,xide_model_error* e)
{
 int64 schema=0; bool observed=false; const xvalue* probes=get(value,"probes"),*env=get(value,"XLANG_PACKAGE_PATH");
 if(!integer(get(value,"schema"),&schema,1,1) || !formatted(get(value,"scope"),"xlang-import-resolution") || !probes || xrtValueType(probes)!=XVALUE_ARRAY || xrtValueCount(probes)>XLS_RESOLUTION_PROBES || !xrtValueGetBool(get(value,"packagePathObserved"),&observed) || !env) return fail(e,"编译器未返回可验证的导入候选报告。");
 const char* package=string(env); if(!package && xrtValueType(env)!=XVALUE_NULL) return fail(e,"包路径报告无效。");
 if(!observed && package) return fail(e,"未观察的包路径报告无效。");
 if(observed && (package && q->packagePath ? strcmp(package,q->packagePath)!=0 : package!=q->packagePath)) return fail(e,"编译器包路径与本次不可变环境不一致。");
 if(!packageCurrent(q,e,"检查期间包搜索环境已变化。")) return 0;
 size_t bytes=0,count=xrtValueCount(probes),prepared=0;int okay=0;const char* message="无法准备完整的导入候选身份。";
 if(!count)return 1;
 xide_path_key** keys=calloc(count,sizeof(*keys));if(!keys)return fail(e,message);
 for(size_t i=0;i<xrtValueCount(probes);++i) {
  if(cancelled(q)) goto resolutionDone;
  const xvalue* probe=xrtValueArrayGet(probes,i); const char* path=string(get(probe,"path")); bool exists=false; char* resolved=path ? xidePathResolveLexical(NULL,path) : NULL;
  int valid=resolved && absolute(path) && xidePathLexicalEqual(path,resolved) && strlen(path)<=32767 && xrtValueGetBool(get(probe,"exists"),&exists); free(resolved);
  if(!valid || strlen(path)+1>XLS_RESOLUTION_BYTES-bytes || (xrtFileExists((char*)path)!=0)!=exists){message="导入候选的文件状态已变化或报告无效。";goto resolutionDone;}
  bytes+=strlen(path)+1;
  keys[prepared]=xidePathLexicalKey(path);if(!keys[prepared])goto resolutionDone;++prepared;
 }
 qsort(keys,count,sizeof(*keys),resolutionKeyOrder);
 for(size_t i=1;i<count;++i){if(cancelled(q))goto resolutionDone;if(!xidePathNativeKeyCompare(keys[i-1],keys[i])){message="导入候选报告含重复路径。";goto resolutionDone;}}
 okay=1;
resolutionDone:
 for(size_t i=0;i<prepared;++i)free(keys[i]);
 free(keys);
 return okay?1:cancelled(q)?0:fail(e,message);
}
#include "services/language_snapshot_import.inc"
static void clearGraph(source_graph* g)
{
 for(size_t i=0;i<g->count;++i) {
  source_item* item=&g->items[i];
  free(item->path);
  if(item->text!=item->original)free((char*)item->text);
  if(!item->borrowed)free((char*)item->original);
 }
 free(g->items);
#ifdef XLS_COMPILER_XRT
 xlsSemanticCheckDestroy(g->checked);
 xlsSemanticCompletionDestroy(g->completed);xlsSignatureRelease(g->signature);
#endif
 memset(g,0,sizeof(*g));
}
static int prepareGraphPaths(xide_language_check* q,const xvalue* files,source_graph* g,size_t* entry,xide_model_error* e)
{
 xide_path_key* sources[GRAPH_FILES];
 xide_path_key* overlays[64];
 xide_path_key* entryKey=NULL;
 const char* error="无法准备完整的源码报告路径。";
 size_t preparedSources=0,preparedOverlays=0;
 int valid=0;
 *entry=g->count;
 if(q->snapshotCount>sizeof(overlays)/sizeof(*overlays) || cancelled(q)) goto done;
 entryKey=xidePathLexicalKey(q->path);
 if(!entryKey) goto done;
 for(size_t i=0;i<q->snapshotCount;++i) {
  if(cancelled(q)) goto done;
  overlays[i]=xidePathLexicalKey(q->snapshots[i].path);
  if(!overlays[i]) goto done;
  ++preparedOverlays;
 }
 for(size_t i=0;i<g->count;++i) {
  if(cancelled(q)) goto done;
  source_item* item=&g->items[i];
  item->report=xrtValueArrayGet(files,i);
  const char* path=string(get(item->report,"path"));
  if(!absolute(path) || !(item->path=xidePathResolveLexical(NULL,path)) || !xidePathLexicalEqual(item->path,path)) {
   error="源码报告必须使用绝对路径。";
   goto done;
  }
  sources[i]=xidePathLexicalKey(item->path);
  if(!sources[i]) goto done;
  ++preparedSources;
  if(!xidePathNativeKeyCompare(entryKey,sources[i])) *entry=i;
  item->overlay=-1;
  for(size_t j=0;j<q->snapshotCount;++j) {
   if(!xidePathNativeKeyCompare(overlays[j],sources[i])) {item->overlay=(int)j;break;}
  }
 }
 /* Sort only the keys so captured native inputs still pair with their
    source-report items by index. Never reopen a duplicate disk path. */
 qsort(sources,g->count,sizeof(*sources),resolutionKeyOrder);
 for(size_t i=1;i<g->count;++i) {
  if(cancelled(q)) goto done;
  if(!xidePathNativeKeyCompare(sources[i-1],sources[i])) {
   error="源码报告含重复路径。";
   goto done;
  }
 }
 valid=1;
done:
 free(entryKey);
 for(size_t i=0;i<preparedOverlays;++i) free(overlays[i]);
 for(size_t i=0;i<preparedSources;++i) free(sources[i]);
 return cancelled(q) ? 0 : valid ? 1 : fail(e,error);
}
#ifdef XLS_COMPILER_XRT
static int capturedInputs(const source_graph* g,xls_inputs* inputs)
{
 if((g->checked!=NULL)+(g->completed!=NULL)+(g->signature!=NULL)>1) {memset(inputs,0,sizeof(*inputs));return 0;}
 return g->checked ? xlsSemanticCheckInputs(g->checked,inputs) : g->signature ? xlsSignatureInputs(g->signature,inputs) : xlsSemanticCompletionInputs(g->completed,inputs);
}
static int capturedDigest(const xvalue* value,const unsigned char digest[32])
{
 const char* hex=string(value); static const char digits[]="0123456789abcdef";
 if(!hex || strlen(hex)!=64) return 0;
 for(size_t i=0;i<32;++i) if(hex[2*i]!=digits[digest[i]>>4] || hex[2*i+1]!=digits[digest[i]&15]) return 0;
 return 1;
}
static int capturedSource(source_graph* g,size_t index,const char* path,const char* origin,
 const xvalue* item,int64 size,int64 rawSize,int64 kind,xls_input_source* source)
{
 int captured=g->checked ? xlsSemanticCheckSource(g->checked,index,source) : g->signature ? xlsSignatureSource(g->signature,index,source) : xlsSemanticCompletionSource(g->completed,index,source);
 return captured && !strcmp(source->path,path) && !strcmp(source->origin,origin) &&
  source->size==(size_t)size && source->rawSize==(size_t)rawSize && source->kind==kind &&
  capturedDigest(get(item,"textSha256"),source->textSha256) && capturedDigest(get(item,"rawSha256"),source->rawSha256);
}
static int capturedResolution(const source_graph* g,const xvalue* value,const xls_inputs* inputs)
{
 const xvalue* probes=get(value,"probes"); bool observed=false;
 const xvalue* environment=get(value,"XLANG_PACKAGE_PATH"); const char* package=string(environment);
 if(xrtValueCount(probes)!=inputs->probes || !xrtValueGetBool(get(value,"packagePathObserved"),&observed) ||
    observed!=inputs->packagePathObserved || (package && inputs->packagePath ? strcmp(package,inputs->packagePath)!=0 : package!=inputs->packagePath)) return 0;
 for(size_t i=0;i<inputs->probes;++i) {
  xls_input_probe probe={0}; bool exists=false; const xvalue* item=xrtValueArrayGet(probes,i);
  const char* path=string(get(item,"path"));
  int captured=g->checked ? xlsSemanticCheckProbe(g->checked,i,&probe) : g->signature ? xlsSignatureProbe(g->signature,i,&probe) : xlsSemanticCompletionProbe(g->completed,i,&probe);
  if(!captured || !path || strcmp(path,probe.path) ||
     !xrtValueGetBool(get(item,"exists"),&exists) || exists!=probe.exists) return 0;
 }
 return 1;
}
static xls_text* overlayOwner(const xide_language_check* q,size_t index)
{
 xls_text* text=q->retainedSnapshots ? q->snapshotTexts[index] : NULL;
 return text && xlsTextData(text)==q->snapshots[index].text ? text : NULL;
}
#endif
static int loadGraph(xide_language_check* q,const xvalue* raw,source_graph* g,xide_model_error* e)
{
 const xvalue* report=get(raw,"sourceReport"),*files=get(report,"files"); int64 schema=0; bool complete=false;
 if(!integer(get(report,"schema"),&schema,1,2) || !formatted(get(report,"scope"),"loaded-sources-and-manifests") || !xrtValueGetBool(get(report,"complete"),&complete) || !complete || !formatted(get(report,"error"),"") || !formatted(get(report,"errorFile"),"") || !files || xrtValueType(files)!=XVALUE_ARRAY || !xrtValueCount(files) || xrtValueCount(files)>GRAPH_FILES) return fail(e,"源码快照报告缺失、不完整或无法验证。");
#ifdef XLS_COMPILER_XRT
 xls_inputs captured={0};
 const xvalue* diagnostics=get(raw,"diagnostics");
 int emptyNativeCheck=g->checked && diagnostics && xrtValueType(diagnostics)==XVALUE_ARRAY && !xrtValueCount(diagnostics);
 if(g->checked || g->completed || g->signature) {
  int valid=capturedInputs(g,&captured);
  if(!valid || captured.sources!=xrtValueCount(files)) return fail(e,"原生输入视图与同次来源报告不一致。");
 }
#endif
 g->items=calloc(xrtValueCount(files),sizeof(*g->items)); if(!g->items) return 0;
 g->count=xrtValueCount(files);
 size_t entryIndex;
 if(!prepareGraphPaths(q,files,g,&entryIndex,e)) return 0;
 int entry=0;
 for(size_t i=0;i<g->count;++i) {
  source_item* sourceItem=&g->items[i];
  const xvalue* item=sourceItem->report; const char* origin=string(get(item,"origin")); int64 size=0,rawSize=0,kind=0;
  if(cancelled(q) || !origin || !integer(get(item,"kind"),&kind,1,3) || !integer(get(item,"textSize"),&size,0,FILE_LIMIT) || !integer(get(item,"rawSize"),&rawSize,0,FILE_LIMIT) || (size_t)size>GRAPH_LIMIT-g->bytes) return fail(e,"源码报告字段或总容量无效。");
  if(!strcmp(origin,"disk") && xideReceiptMetadataSchema(get(item,"metadata"))!=schema) return fail(e,"Disk metadata does not match its source report schema.");
  int overlay=sourceItem->overlay,borrowed=0; const char *text=NULL,*original=NULL;
  const char* submitted=overlay>=0 ? q->snapshots[overlay].text : NULL;
  size_t submittedSize;
#ifdef XLS_COMPILER_XRT
  xls_text* owner=overlay>=0 ? overlayOwner(q,(size_t)overlay) : NULL;
  submittedSize=owner ? xlsTextSize(owner) : submitted ? strlen(submitted) : 0;
#else
  submittedSize=submitted ? strlen(submitted) : 0;
#endif
  size_t bom=submittedSize>=3 && !memcmp(submitted,"\xef\xbb\xbf",3) ? 3 : 0;
  sourceItem->bomPrefix=bom!=0;
  int needsNormalized=1;
#ifdef XLS_COMPILER_XRT
  if(g->checked || g->completed || g->signature) {
   xls_input_source source={0};
   const char* path=string(get(item,"path"));
   if(path && capturedSource(g,i,path,origin,item,size,rawSize,kind,&source)) {
    int matches=overlay>=0 ? !strcmp(origin,"overlay") && (kind&1) && source.rawSize==source.size &&
     source.size==submittedSize-bom && (source.text==submitted+bom || !memcmp(source.text,submitted+bom,source.size)) : !strcmp(origin,"disk");
    if(matches) {
     /* Native completion uses original offsets. An empty check can obtain
        the diagnostic proof directly from its retained overlay. */
     needsNormalized=overlay<0 || (!g->completed && !(emptyNativeCheck && owner));
     if(overlay>=0 && needsNormalized) text=normalized(submitted,submittedSize);
     original=source.text; borrowed=1;
    }
   }
  } else
#endif
  if(!strcmp(origin,"overlay")) {
   /* CLI reads the UTF-8 snapshot file after removing its BOM. The report
      hashes that actual compiler input; LSP positions retain the open BOM. */
   if(overlay>=0 && (kind&1) && size==(int64)(submittedSize-bom) && rawSize==size && overlayHash(submitted+bom,(size_t)size,get(item,"textSha256"),get(item,"rawSha256"))) { text=normalized(submitted,submittedSize); if(text) { char* owned=malloc((size_t)size+1); if(owned) memcpy(owned,submitted+bom,(size_t)size+1); original=owned; } }
  } else if(!strcmp(origin,"disk") && overlay<0) {
   size_t length=0,prefix=0;
   char* owned=readDiskSource(sourceItem->path,item,diskProofCancelled,q,&length,&prefix,e);
   if(owned && prefix)memmove(owned,owned+prefix,length+1);
   original=owned;
  }
  if(overlay<0 && original) text=memchr(original,'\r',(size_t)size) ? normalized(original,(size_t)size) : original;
  sourceItem->text=text; sourceItem->original=original; sourceItem->borrowed=borrowed;
  if((needsNormalized && !text) || !original) { if(!e->code) fail(e,"源码报告与提交的文档覆盖不一致。"); return 0; }
  g->bytes+=(size_t)size;
  if(i==entryIndex && (overlay>=0 || q->nativeBridge
#ifdef XLS_COMPILER_XRT
    || q->configuredEntry
#endif
   ) && kind==1) entry=1;
 }
 g->resolution=get(raw,"resolutionReport"); int valid=entry && resolution(q,g->resolution,e);
#ifdef XLS_COMPILER_XRT
 if(valid && (g->checked || g->completed || g->signature)) valid=capturedResolution(g,g->resolution,&captured);
#endif
 return valid ? 1 : fail(e,*e->message ? "入口或导入候选报告无法验证。" : "源码报告缺少覆盖后的入口。");
}
static int resolutionProbesCurrent(xide_language_check* q,const xvalue* report,
 const char** changedProbe,const char* message,xide_model_error* e)
{
 const xvalue* probes=get(report,"probes");
 size_t count=xrtValueCount(probes);
 for(size_t i=0;i<count;++i) {
  if(cancelled(q)) return 0;
  const xvalue* probe=xrtValueArrayGet(probes,i); bool exists=false;
  const char* path=string(get(probe,"path"));
  if(!path || !xrtValueGetBool(get(probe,"exists"),&exists) || (xrtFileExists((char*)path)!=0)!=exists) {
   if(changedProbe)*changedProbe=path;
   return fail(e,message);
  }
 }
 return 1;
}

static int validateGraph(xide_language_check* q,source_graph* g,xide_model_error* e)
{
 for(size_t i=0;i<g->count;++i) {
  source_item* item=&g->items[i]; if(item->overlay>=0) continue;
  /* The graph owns the post-BOM bytes used to derive its normalized text.
     Compare during a fresh read; a memoized proof cannot establish freshness. */
  if(!verifyDiskProof(q,item->path,item->report,item->original,e)) return 0;
 }
 /* loadGraph verified the immutable report's structure and path identities.
    Only the live environment and file presence can change before publication. */
 int valid=packageCurrent(q,e,"检查期间包搜索环境已变化。") &&
  resolutionProbesCurrent(q,g->resolution,NULL,"导入候选的文件状态已变化或报告无效。",e);
#ifdef XLS_COMPILER_XRT
 if(valid && (g->checked || g->completed || g->signature)) {xls_inputs inputs;valid=capturedInputs(g,&inputs);if(!valid) fail(e,"原生输入视图已永久失效。");}
#endif
 return valid;
}
/* Reports were fully validated on capture. Retain owned reports, not graph
   text or borrowed JSON. Each disk input is read/hash-checked again, including
   manifests and same-byte identity replacement; overlays remain caller-owned. */
static int guardFilesCurrent(xide_language_check* q,const xvalue* files,const xvalue* report,const char** changedProbe,xide_model_error* e)
{
 for(size_t i=0;i<xrtValueCount(files);++i) {
  if(cancelled(q)) return 0;
  const xvalue* item=xrtValueArrayGet(files,i);
  if(formatted(get(item,"origin"),"overlay")) continue;
  if(!diskProofValid(q,string(get(item,"path")),item,e)) {
   /* A selected manifest may be both an actual input and a resolution probe.
      Preserve the original read failure and report any observed probe change. */
   if(changedProbe) { xide_model_error ignored={0}; resolutionProbesCurrent(q,report,changedProbe,"发布后导入候选的普通文件状态已变化。",&ignored); }
   return 0;
  }
 }
 return resolutionProbesCurrent(q,report,changedProbe,"发布后导入候选的普通文件状态已变化。",e) && !cancelled(q);
}
int xideLanguageSnapshotGuardWithProbe(xide_language_check* q,const char** changedProbe,xide_model_error* e)
{
 if(!guardFilesCurrent(q,q->guardFiles,q->guardResolution,changedProbe,e))return 0;
#ifdef XLS_COMPILER_XRT
 if(q->headerFiles && !guardFilesCurrent(q,q->headerFiles,q->headerResolution,changedProbe,e))return 0;
#endif
 return packageCurrent(q,e,"发布后包搜索环境已变化。") && !cancelled(q) &&
  (q->nativeSemantic || xideToolchainValidate(q->compiler,&q->guardToolchain,e));
}
int xideLanguageSnapshotGuard(xide_language_check* q,xide_model_error* e)
{ return xideLanguageSnapshotGuardWithProbe(q,NULL,e); }
static xvalue* position(int line,int character)
{ xvalue* out=xrtValueObject(); if(!out || !put(out,"line",xrtValueInt(line)) || !put(out,"character",xrtValueInt(character))) { xrtValueRelease(out); return NULL; } return out; }
static xvalue* diagnostic(const char* text,const char* file,const xvalue* raw,int bomPrefix)
{
 const char* message=string(get(raw,"message")); int64 line=0,column=0;
 if(!message || !*message || strlen(message)>65535 || !integer(get(raw,"line"),&line,1,INT_MAX) || !integer(get(raw,"column"),&column,1,INT_MAX)) return NULL;
 if(line==1 && bomPrefix) ++column;
 int offset=xidePositionToOffset(text,(int)line,(int)column),actualLine=0,actualColumn=0; xidePositionFromOffset(text,offset,&actualLine,&actualColumn); if(actualLine!=line || actualColumn!=column) return NULL;
 int end=offset; if(text[end] && text[end]!='\n') { ++end; while(((unsigned char)text[end]&0xc0)==0x80) ++end; }
 int sl=0,sc=0,el=0,ec=0; if(!xideLspOffsetToPosition(text,offset,&sl,&sc) || !xideLspOffsetToPosition(text,end,&el,&ec)) return NULL;
 xvalue *range=xrtValueObject(),*out=xrtValueObject(); int okay=range && out && put(range,"start",position(sl,sc)) && put(range,"end",position(el,ec));
 if(okay) { okay=put(out,"range",range); range=NULL; }
 if(okay) okay=put(out,"file",xrtValueString(sv(file))) && put(out,"severity",xrtValueInt(1)) && put(out,"message",xrtValueString(sv(message))) && put(out,"source",xrtValueString(sv("xlang document snapshots")));
 xrtValueRelease(range); if(!okay) { xrtValueRelease(out); out=NULL; } return out;
}
static xvalue* groupFromHex(const char* path,size_t length,xstrview hex,int version,const xvalue* disk)
{
 xvalue* out=xrtValueObject(); int okay=out && put(out,"path",xrtValueString(sv(path))) && put(out,"diagnostics",xrtValueArray()) && put(out,"origin",xrtValueString(sv(disk ? "disk" : "overlay"))) && put(out,"normalizedSize",xrtValueInt((int64)length)) && put(out,"normalizedSha256",xrtValueString(hex)) && (disk ? put(out,"input",xrtValueDeepClone(disk)) : put(out,"version",xrtValueInt(version)));
 if(!okay) { xrtValueRelease(out); return NULL; } return out;
}
static xvalue* groupFromDigest(const char* path,size_t length,const unsigned char digest[32],int version,const xvalue* disk)
{
 static const char digits[]="0123456789abcdef";
 char hex[64];
 for(size_t i=0;i<32;++i){hex[2*i]=digits[digest[i]>>4];hex[2*i+1]=digits[digest[i]&15];}
 return groupFromHex(path,length,(xstrview){hex,sizeof(hex)},version,disk);
}
static xvalue* group(const char* path,const char* text,int version,const xvalue* disk)
{
 unsigned char digest[32];size_t length=strlen(text);
 return xrtSha256(text,length,digest) ? groupFromDigest(path,length,digest,version,disk) : NULL;
}
static xvalue* diskGroup(const source_item* source)
{
 if(source->text!=source->original) return group(source->path,source->text,0,source->report);
 /* loadGraph authenticated the post-BOM text and its digest. The shared
    view means line ending normalization did not change any of those bytes. */
 int64 size=0;
 xstrview hex={0};
 return integer(get(source->report,"textSize"),&size,0,FILE_LIMIT) &&
  xrtValueGetString(get(source->report,"textSha256"),&hex) && hex.Size==64 ?
  groupFromHex(source->path,(size_t)size,hex,0,source->report) : NULL;
}
static xvalue* overlayGroup(xide_language_check* q,size_t index,const char* path,const char* text)
{
 const xide_language_snapshot* snapshot=&q->snapshots[index];
#ifdef XLS_COMPILER_XRT
 xls_text* owner=overlayOwner(q,index);
 if(owner){
  xls_normalized_digest digest;
  return xlsTextNormalizedDigest(owner,&digest,nativeCancelled,q) ?
   groupFromDigest(path,digest.size,digest.sha256,snapshot->version,NULL) : NULL;
 }
#endif
 char* fallback=text ? NULL : normalized(snapshot->text,strlen(snapshot->text));
 const char* normalizedText=text ? text : fallback;
 xvalue* result=normalizedText ? group(path,normalizedText,snapshot->version,NULL) : NULL;
 free(fallback);return result;
}
#ifdef XLS_COMPILER_XRT
xvalue* xideLanguageReferenceDocument(const xide_semantic_source* source,int version,const xvalue* disk)
{
 if(!source || !source->path || !source->text || (source->utf16Prefix!=0 && source->utf16Prefix!=1))return NULL;
 size_t size=strlen(source->text);if(size>8u*1024u*1024u)return NULL;
 char* text=normalized(source->text,size);if(!text)return NULL;
 if(!disk && source->utf16Prefix){size_t length=strlen(text);char* prefixed=malloc(length+4);if(!prefixed){free(text);return NULL;}memcpy(prefixed,"\xef\xbb\xbf",3);memcpy(prefixed+3,text,length+1);free(text);text=prefixed;}
 xvalue* out=group(source->path,text,version,disk);free(text);if(out && !xrtValueObjectRemove(out,sv("diagnostics"))){xrtValueRelease(out);out=NULL;}return out;
}
#endif
static int buildDiagnostics(xide_language_check* q,const xvalue* raw,source_graph* g,xvalue* result,xide_model_error* e)
{
 const xvalue* list=get(raw,"diagnostics"); if(!list || xrtValueType(list)!=XVALUE_ARRAY || xrtValueCount(list)>4096) return fail(e,"诊断数组无效或超过限制。");
 xvalue *groups=xrtValueArray(),*flat=xrtValueArray(); int okay=groups && flat;
 if(!q->workspaceDiagnosticMode){
  const char* overlays[64]={0};
  for(size_t i=0;i<g->count;++i){
   const source_item* source=g->items+i;
   if(source->overlay>=0)overlays[source->overlay]=source->text;
  }
  for(size_t i=0;okay && i<q->snapshotCount;++i){
   xvalue* item=overlayGroup(q,i,q->snapshots[i].path,overlays[i]);
   okay=item && xrtValueArrayAppend(groups,item);xrtValueRelease(item);
  }
 }
 for(size_t i=0;okay && i<g->count;++i) if(q->workspaceDiagnosticMode || g->items[i].overlay<0) {
  const source_item* source=g->items+i;int overlay=source->overlay;
  xvalue* item=overlay>=0 ? overlayGroup(q,(size_t)overlay,source->path,source->text) : diskGroup(source);
  okay=item && xrtValueArrayAppend(groups,item);xrtValueRelease(item);
 }
 for(size_t i=0;okay && i<xrtValueCount(list);++i) {
  const xvalue* d=xrtValueArrayGet(list,i); const char* file=string(get(d,"file")); char* resolved=file ? xidePathResolveLexical(q->directory,file) : NULL; source_item* source=NULL; xvalue* target=NULL;
  for(size_t j=0;resolved && j<g->count;++j) if(xidePathLexicalEqual(resolved,g->items[j].path)) { source=&g->items[j]; break; }
  for(size_t j=0;source && j<xrtValueCount(groups);++j) { xvalue* item=xrtValueArrayGet(groups,j); if(xidePathLexicalEqual(source->path,string(get(item,"path")))) { target=get(item,"diagnostics"); break; } }
  xvalue* item=source && target ? diagnostic(source->text,source->path,d,source->bomPrefix) : NULL; free(resolved);
  okay=!cancelled(q) && item && xrtValueArrayAppend(target,item) && xrtValueArrayAppend(flat,item); xrtValueRelease(item);
 }
 if(okay) okay=xrtValueObjectSet(result,sv("documents"),groups) && xrtValueObjectSet(result,sv("diagnostics"),flat);
 xrtValueRelease(groups); xrtValueRelease(flat); return okay ? 1 : fail(e,"分文件诊断位置、来源或正文无法验证。");
}
#ifdef XLS_COMPILER_XRT
/* Guard worker only. Do not parse, resolve paths or hash files on the
 * protocol thread. Multiple links and point requests share one result. */
void xideLanguageBuildRequestedImports(xide_language_check* q)
{
 xideCheckLock(&q->lock);
 int requested=q->headerState==XIDE_HEADER_QUEUED && q->guardState==XIDE_GUARD_RUNNING && !cancelled(q);
 if(requested)q->headerState=XIDE_HEADER_RUNNING;
 xideCheckUnlock(&q->lock);
 if(!requested)return;

 xls_semantic_input inputs[64];
 for(size_t i=0;i<q->snapshotCount;++i)
  inputs[i]=(xls_semantic_input){q->snapshots[i].path,q->snapshots[i].text,xlsTextSize(q->snapshotTexts[i])};
 xide_model_error error={0};
 source_graph graph={0};
 graph.checked=xlsImportHeaderCheck(q->context,q->path,inputs,q->snapshotCount,nativeCancelled,q,error.message,sizeof(error.message));
 const xls_module_graph* imports=graph.checked ? xlsSemanticCheckModules(graph.checked) : NULL;
 xvalue *files=NULL,*resolutionReport=NULL,*documents=NULL;
 int failed=0;
 if(graph.checked && !cancelled(q)){
  size_t size=0;
  char* json=xlsSemanticCheckReportJsonCancellable(graph.checked,&size,nativeCancelled,q);
  xvalue *raw=json ? xrtJsonParse((xstrview){json,size}) : NULL,*result=xrtValueObject();
  xlsSemanticStringFree(json);
  if(raw && result && loadGraph(q,raw,&graph,&error) && (!imports || buildDiagnostics(q,raw,&graph,result,&error)) &&
     validateGraph(q,&graph,&error) && xlsSemanticCheckValidateCancellable(graph.checked,nativeCancelled,q)){
   files=xrtValueDeepClone(get(get(raw,"sourceReport"),"files"));
   resolutionReport=xrtValueDeepClone(get(raw,"resolutionReport"));
   if(imports)documents=xrtValueDeepClone(get(result,"documents"));
  }
  failed=!files || !resolutionReport || (imports && !documents);
  xrtValueRelease(raw);xrtValueRelease(result);
 }
 xideCheckLock(&q->lock);
 if(!cancelled(q) && q->guardState==XIDE_GUARD_RUNNING){
  if(!failed && files){
   q->headerFiles=files;q->headerResolution=resolutionReport;q->headerDocuments=documents;
   files=resolutionReport=documents=NULL;
   if(imports)q->errorImports=xlsModuleGraphRetain((xls_module_graph*)imports);
  }
  q->headerState=failed ? XIDE_HEADER_FAILED : XIDE_HEADER_DONE;
 }
 xideCheckUnlock(&q->lock);
 xrtValueRelease(files);xrtValueRelease(resolutionReport);xrtValueRelease(documents);
 clearGraph(&graph);
 if(q->wake)q->wake(q->wakeUser);
}
#endif
#ifdef _WIN32
typedef HANDLE snapshot_lease;
#define INVALID_SNAPSHOT_LEASE INVALID_HANDLE_VALUE
#define SNAPSHOT_NAME "%s-%zu.utf8"
static wchar_t* wide(const char* text)
{ int n=text ? MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text,-1,NULL,0) : 0; wchar_t* out=n ? malloc((size_t)n*sizeof(*out)) : NULL; if(out && !MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text,-1,out,n)) { free(out); out=NULL; } return out; }
/* Non-inheritable handles keep snapshots immutable, and the kernel removes
   only files it owns even if the service terminates during a check. */
static HANDLE writeSnapshot(xide_language_check* q,const char* path,const char* text,xide_model_error* e)
{
 wchar_t* w=wide(path); HANDLE h=w ? CreateFileW(w,GENERIC_WRITE|DELETE,FILE_SHARE_READ|FILE_SHARE_DELETE,NULL,CREATE_NEW,FILE_ATTRIBUTE_TEMPORARY|FILE_FLAG_DELETE_ON_CLOSE,NULL) : INVALID_HANDLE_VALUE; free(w);
 if(h==INVALID_HANDLE_VALUE) { fail(e,"无法创建检查专用快照。"); return INVALID_HANDLE_VALUE; }
 size_t size=strlen(text),at=0;
 while(at<size && !cancelled(q)) { DWORD wrote=0,n=(DWORD)(size-at>65536u ? 65536u : size-at); if(!WriteFile(h,text+at,n,&wrote,NULL) || !wrote) break; at+=wrote; }
 if(at!=size || cancelled(q) || !FlushFileBuffers(h)) { CloseHandle(h); fail(e,"快照写入失败或已取消。"); return INVALID_HANDLE_VALUE; }
 return h;
}
static char* temporary(xide_model_error* e)
{
 wchar_t temp[32768]; DWORD n=GetTempPathW(32768,temp); if(!n || n>=32768) { fail(e,"无法取得快照临时目录。"); return NULL; }
 int size=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,temp,-1,NULL,0,NULL,NULL); char* base=size ? malloc((size_t)size) : NULL;
 if(base) WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,temp,-1,base,size,NULL,NULL);
 char *id=xideCreateId("xide-check"),*path=base && id ? xidePathResolveLexical(base,id) : NULL; free(base); free(id);
 if(!path) fail(e,"无法创建检查专用的 GUID 文件命名空间。");
 return path;
}
static void releaseSnapshot(snapshot_lease lease,const char* path)
{ (void)path; if(lease!=INVALID_SNAPSHOT_LEASE)CloseHandle(lease); }
static void releaseTemporary(char* directory) { free(directory); }
#else
typedef int snapshot_lease;
#define INVALID_SNAPSHOT_LEASE (-1)
#define SNAPSHOT_NAME "%s/%zu.utf8"
static char* temporary(xide_model_error* e)
{
 char* base=xrtPathTemp();
 char* directory=base ? xidePathResolveLexical(base,"xide-check.XXXXXX") : NULL;
 xrtFree(base);
 if(directory && mkdtemp(directory))return directory;
 free(directory);
 fail(e,"无法创建检查专用的临时目录。");
 return NULL;
}
static void releaseSnapshot(snapshot_lease lease,const char* path)
{
 if(lease==INVALID_SNAPSHOT_LEASE)return;
 close(lease);
 unlink(path);
}
static void releaseTemporary(char* directory)
{
 if(!directory)return;
 rmdir(directory);
 free(directory);
}
static snapshot_lease writeSnapshot(xide_language_check* q,const char* path,const char* text,xide_model_error* e)
{
 int fd=open(path,O_WRONLY|O_CREAT|O_EXCL|O_CLOEXEC,0600);
 if(fd<0){fail(e,"无法创建检查专用快照。");return INVALID_SNAPSHOT_LEASE;}
 size_t size=strlen(text),at=0;
 while(at<size && !cancelled(q)) {
  size_t wanted=size-at>65536u ? 65536u : size-at;
  ssize_t wrote=write(fd,text+at,wanted);
  if(wrote<0 && errno==EINTR)continue;
  if(wrote<=0)break;
  at+=(size_t)wrote;
 }
 if(at==size && !cancelled(q) && fchmod(fd,0400)==0)return fd;
 releaseSnapshot(fd,path);
 fail(e,"快照写入失败或已取消。");
 return INVALID_SNAPSHOT_LEASE;
}
#endif
#ifdef XLS_COMPILER_XRT
static xvalue* nativeRawBodyValue(xls_raw_native_work raw)
{
 xvalue* value=xrtValueObject();
 int okay=value && put(value,"registered",xrtValueInt((int64)raw.registered)) &&
  put(value,"deferred",xrtValueInt((int64)raw.deferred)) && put(value,"restored",xrtValueInt((int64)raw.restored)) &&
  put(value,"retries",xrtValueInt((int64)raw.retries)) && put(value,"fullMaterialized",xrtValueInt((int64)raw.fullMaterialized)) &&
  put(value,"astFailures",xrtValueInt((int64)raw.astFailures)) && put(value,"discardedFunctions",xrtValueInt((int64)raw.discardedFunctions)) &&
  put(value,"discardedCopyNodes",xrtValueInt((int64)raw.discardedCopyNodes)) &&
  put(value,"capturedUnitBytes",xrtValueInt((int64)raw.capturedUnitBytes)) && put(value,"memoBytes",xrtValueInt((int64)raw.memoBytes));
 if(!okay){xrtValueRelease(value);return NULL;}
 return value;
}
static int nativeSignatureRun(xide_language_check* q,xvalue** output,xide_model_error* e)
{
 xls_signature_help* signature=NULL;source_graph graph={0};char* json=NULL;xvalue *raw=NULL,*result=NULL;int okay=0;
 if(!retainedPathsDistinct(q)) {
  if(cancelled(q)) return 0;
  return fail(e,"Signature source paths resolve to the same file.");
 }
 signature=retainedSignature(q,e);if(!signature)goto done;
 if(!xlsSignatureValidateCancellable(signature,nativeCancelled,q)){
  if(!cancelled(q))fail(e,"Signature inputs changed during analysis.");
  goto done;
 }
 if(!xlsSignatureInfo(signature).available){
  /* Empty results carry no semantic facts. Keep only the already captured
     package guard; no fictional source/dependency proof is created. */
  result=xrtValueNull();q->guardFiles=xrtValueArray();q->guardResolution=xrtValueObject();okay=result && q->guardFiles && q->guardResolution && !cancelled(q);goto done;
 }
 size_t size=0;json=xlsSignatureInputJsonCancellable(signature,&size,nativeCancelled,q);if(!json)goto done;
 raw=xrtJsonParse((xstrview){json,size});graph.signature=xlsSignatureRetain(signature);
 if(!raw || !loadGraph(q,raw,&graph,e))goto done;
 result=xlsSignatureHelpValue(signature,q->signatureFlags);if(!result)goto done;
 xvalue* stats=xrtValueObject();xls_signature_work sem=xlsSignatureWork(signature);xls_signature_parse_work parse=xlsSignatureParseWork(signature);xls_signature_storage_work storage=xlsSignatureStorageWork(signature);
 int retained=stats && put(stats,"builds",xrtValueInt((int64)q->signatureStats.builds)) && put(stats,"cacheHits",xrtValueInt((int64)q->signatureStats.hits)) &&
  put(stats,"caretHits",xrtValueInt((int64)q->signatureStats.caretHits)) && put(stats,"indexBuilds",xrtValueInt((int64)q->signatureStats.indexBuilds)) && put(stats,"indexHits",xrtValueInt((int64)q->signatureStats.indexHits)) &&
  put(stats,"inputScopeHits",xrtValueInt((int64)q->signatureStats.inputScopeHits)) &&
  put(stats,"workerThreadId",xrtValueInt((int64)q->semanticThread)) && put(stats,"captureThreadId",xrtValueInt((int64)q->captureThread)) &&
  put(stats,"adapterThreadId",xrtValueInt((int64)xrtThreadCurrentId())) &&
  put(stats,"checked",xrtValueInt((int64)sem.checked)) && put(stats,"reused",xrtValueInt((int64)sem.reused)) &&
  put(stats,"signatureProofHits",xrtValueInt((int64)sem.proofHits)) && put(stats,"signatureProofNodes",xrtValueInt((int64)sem.proofNodes)) &&
  put(stats,"signatureFullParses",xrtValueInt((int64)parse.full)) && put(stats,"signatureFragmentParses",xrtValueInt((int64)parse.fragments)) &&
  put(stats,"signatureReusedDeclarations",xrtValueInt((int64)parse.reused)) && put(stats,"signatureParsedBytes",xrtValueInt((int64)parse.bytes)) &&
  put(stats,"signatureParseExactHits",xrtValueInt((int64)parse.exactHits)) && put(stats,"signatureSyntaxCacheBytes",xrtValueInt((int64)parse.cacheBytes)) &&
  put(stats,"signatureSyntaxFallbacks",xrtValueInt((int64)parse.fallbacks)) &&
  put(stats,"signatureTypeNodes",xrtValueInt((int64)storage.nodes)) && put(stats,"signatureTypePages",xrtValueInt((int64)storage.pages)) &&
  put(stats,"signatureTypeBytes",xrtValueInt((int64)storage.chargedBytes)) && put(stats,"signatureTypeHeapFallbacks",xrtValueInt((int64)storage.heapFallbacks)) && sessionCacheStats(stats,q);
 retained=retained && put(stats,"lastBuildRawBodies",nativeRawBodyValue(xlsSignatureRawBodyWork(signature)));
 if(retained){retained=put(result,"analysis",stats);stats=NULL;}xrtValueRelease(stats);
 if(!retained || !put(result,"version",xrtValueInt(q->queryVersion)) ||
    !xlsSignatureValidateCancellable(signature,nativeCancelled,q) || !validateGraph(q,&graph,e) || cancelled(q))goto done;
 q->guardFiles=xrtValueDeepClone(get(get(raw,"sourceReport"),"files"));q->guardResolution=xrtValueDeepClone(get(raw,"resolutionReport"));
 okay=q->guardFiles && q->guardResolution;
done:
 if(okay){*output=result;result=NULL;}
 xlsSemanticStringFree(json);xrtValueRelease(raw);xrtValueRelease(result);clearGraph(&graph);xlsSignatureRelease(signature);return okay;
}
#endif
typedef struct snapshot_files {
 char* temporary;
 char* paths[64];
 snapshot_lease leases[64];
 size_t count;
} snapshot_files;

/* Keep the compiler argument array off the native analysis stack. */
#if defined(_MSC_VER)
__declspec(noinline)
#elif defined(__GNUC__) || defined(__clang__)
__attribute__((noinline))
#endif
static int runSnapshotCompiler(xide_language_check* q,xide_toolchain_stamp* stamp,snapshot_files* files,
 int* indexed,char** json,int* code,xide_model_error* e)
{
 xide_toolchain_profile profile={0};
 char* help=NULL;
 int success=0;
 char cursor[32];
 const char* args[2560]={"check",q->path,"--json","--source-report"};
 size_t count=4;
 if(!xideToolchainCapture(q->compiler,stamp,e)) goto done;
 const char* helpArgs[]={"--help"}; if(!xideLanguageCheckRunCompiler(q,helpArgs,1,65535,&help,code,e) || *code!=0 || !xideToolchainObserve(q->cache,q->compiler,q->directory,stamp,help,strlen(help),&profile,e)) goto done;
 uint32_t required=XIDE_TOOL_CHECK_JSON|XIDE_TOOL_CHECK_OVERLAY|XIDE_TOOL_CHECK_SOURCE_REPORT;
 if(!q->nativeBridge && (!(profile.commands&XIDE_TOOL_CHECK) || (profile.options&required)!=required)) { fail(e,"编译器未声明 check 的 JSON、源码覆盖和来源报告；全文快照检查不可用。"); goto done; }
 if(q->nativeBridge) {
  uint32_t bridgeRequired=XIDE_TOOL_CBRIDGE_JSON|XIDE_TOOL_CHECK_OVERLAY|(q->nativeBridge==1 ? XIDE_TOOL_CBRIDGE_ENVIRONMENT : 0);
  if(!(profile.commands&XIDE_TOOL_CBRIDGE) || (profile.options&bridgeRequired)!=bridgeRequired || q->bridgeArgCount>2305) { fail(e,"Selected compiler does not declare native C bridge/environment support."); e->code=XIDE_MODEL_LEGACY; goto done; }
  args[0]="c-bridge";
  if(q->nativeBridge==2) count=3;
  else {
   args[3]="--c-environment";
   for(size_t i=0;i<q->bridgeArgCount;++i) args[count++]=q->bridgeArgs[i];
  }
 } else if(q->queryPath) {
  if(!(profile.options&XIDE_TOOL_CHECK_COMPLETION)) { fail(e,"编译器未声明 --completion-at；语义补全不可用。"); goto done; }
  snprintf(cursor,sizeof(cursor),"%d",q->queryOffset);
  args[count++]="--completion-at"; args[count++]=q->queryPath; args[count++]=cursor;
 } else *indexed=(profile.options&XIDE_TOOL_CHECK_SEMANTIC_INDEX)!=0;
 if(*indexed) args[3]="--semantic-index";
 char apiLevel[12];
 if(q->context && !q->nativeBridge) {
  const xls_context_spec* ctx=xlsContextSpec(q->context);
  if(ctx->packageRevision) {
   args[count++]="--pm-project";args[count++]=ctx->project;
  }
  if(ctx->clangTarget) {
   args[count++]="--target";
   args[count++]=ctx->clangTarget==1?"win_x64":ctx->clangTarget==2?"linux_x64":"android_arm64";
   args[count++]="--cc";args[count++]="clang";
   if(ctx->apiLevel) {
    snprintf(apiLevel,sizeof(apiLevel),"%d",ctx->apiLevel);
    args[count++]="--api-level";args[count++]=apiLevel;
    if(ctx->activity)args[count++]="--activity";
   }
  }
 }
 files->temporary=temporary(e); if(!files->temporary) goto done;
 for(size_t i=0;i<q->snapshotCount;++i) {
  size_t capacity=strlen(files->temporary)+32;
  char* path=malloc(capacity);
  files->paths[i]=path;
  files->leases[i]=INVALID_SNAPSHOT_LEASE;
  files->count=i+1;
  if(path) snprintf(path,capacity,SNAPSHOT_NAME,files->temporary,i);
  const char* text=q->snapshots[i].text;
  if(cancelled(q) || !path || (files->leases[i]=writeSnapshot(q,path,text,e))==INVALID_SNAPSHOT_LEASE) { if(!e->code) fail(e,"无法写入检查专用的临时快照。"); goto done; }
  args[count++]="--source-overlay"; args[count++]=q->snapshots[i].path; args[count++]=path;
 }
 success=xideLanguageCheckRunCompiler(q,args,count,q->nativeBridge ? 80u*1024u*1024u : *indexed || q->queryPath ? 12u*1024u*1024u : OUTPUT_LIMIT,json,code,e);
done:
 free(help);
 xideToolchainProfileClear(&profile);
 return success;
}

int xideLanguageSnapshotRun(xide_language_check* q,xvalue** output,xide_model_error* e)
{
 xide_toolchain_stamp stamp={0}; source_graph graph={0}; snapshot_files files;
 files.temporary=NULL; files.count=0;
 char* json=NULL; xvalue *raw=NULL,*result=NULL;
 int indexed=0,code=0,success=0; bool okay=false; double began=xrtTimer();
#ifdef XLS_COMPILER_XRT
 xls_semantic_check* nativeCheck=NULL;
 xls_semantic_completion* nativeCompletion=NULL;
#endif
 if(cancelled(q) || !capturePackage(q,e)) goto done;
 q->packagePathCaptured=1;
#ifdef XLS_COMPILER_XRT
 if(q->nativeSemantic) {
  if(q->signatureMode)return nativeSignatureRun(q,output,e);
  if(q->nativeBridge || !nativeAnalysis(q,&json,&code,&nativeCheck,&nativeCompletion,e)) goto done;
  indexed=q->queryPath==NULL;
 } else
#endif
 if(!runSnapshotCompiler(q,&stamp,&files,&indexed,&json,&code,e)) goto done;
#ifdef XLS_COMPILER_XRT
 graph.checked=xlsSemanticCheckRetain(nativeCheck);
 graph.completed=xlsSemanticCompletionRetain(nativeCompletion);
#endif
 if(q->nativeBridge) {
  xjsonreadconfig config; xrtJsonReadConfigInit(&config); config.MaxInputBytes=80u*1024u*1024u; config.MaxStringBytes=24u*1024u*1024u; config.MaxValues=2097152; config.MaxContainerItems=32768; config.MaxDepth=32; raw=xrtJsonRead(sv(json),&config);
 }
#ifdef XLS_COMPILER_XRT
 else if(q->nativeSemantic && !q->queryPath) {
  xjsonreadconfig config; xrtJsonReadConfigInit(&config); config.MaxInputBytes=XLS_CHECK_REPORT_BYTES;
  config.MaxStringBytes=1024u*1024u; config.MaxValues=4u*1024u*1024u; config.MaxContainerItems=65536; config.MaxDepth=64;
  raw=xrtJsonRead(sv(json),&config);
 }
#endif
 else raw=xrtJsonParse(sv(json));
 const char* phase=string(get(raw,"phase"));
 if(!raw || xrtValueType(raw)!=XVALUE_OBJECT || !xrtValueGetBool(get(raw,"ok"),&okay) || okay!=(code==0) || !phase || !*phase || strlen(phase)>64) { fail(e,"快照检查响应或退出状态无效。"); goto done; }
 if(q->nativeBridge && !okay) {
  const char* message=string(get(xrtValueArrayGet(get(raw,"diagnostics"),0),"message"));
  fail(e,message && *message ? message : "Native C declarations/environment could not be generated."); goto done;
 }
 if(!loadGraph(q,raw,&graph,e)) goto done;
 if(q->nativeBridge) {
  const xvalue* bridge=get(raw,"cBridge"); bool complete=false;
  if(!bridge || !xrtValueGetBool(get(bridge,"complete"),&complete) || !complete) { fail(e,"Compiler did not return a complete native declaration bridge."); goto done; }
  result=xrtValueObject(); if(!result || !xrtValueObjectSet(result,sv("cBridge"),bridge) || !xrtValueObjectSet(result,sv("sourceFiles"),get(get(raw,"sourceReport"),"files"))) goto done;
  xide_semantic_source sources[512];int versions[512];
  for(size_t i=0;i<graph.count;++i) {
   int64 kind=0;int overlay=graph.items[i].overlay;xrtValueGetInt(get(graph.items[i].report,"kind"),&kind);
   versions[i]=overlay>=0 ? q->snapshots[overlay].version : 0;
   sources[i]=(xide_semantic_source){graph.items[i].path,graph.items[i].original,(int)kind,graph.items[i].bomPrefix};
  }
  xide_model_error mapError={0};xvalue* bindings=xideCBridgeMapBindings(get(bridge,"declarationMap"),string(get(bridge,"declarations")),sources,get(get(raw,"sourceReport"),"files"),versions,graph.count,&mapError);
  /* Optional navigation failure keeps verified ordinary ABI analysis usable. */
  int mapped=bindings!=NULL;
  if(!bindings) bindings=xrtValueNull();
  if(!put(result,"sourceBindings",bindings) || !put(result,"sourceBindingsValid",xrtValueBool(mapped))) goto done;
 } else if(q->queryPath) {
  const xvalue* diagnostics=get(raw,"diagnostics");
  if(strcmp(phase,"completion") || !diagnostics || xrtValueType(diagnostics)!=XVALUE_ARRAY || xrtValueCount(diagnostics)) { fail(e,"补全查询不得被普通检查或诊断替代。"); goto done; }
  xide_semantic_source sources[512];
  const xls_text* indexed[512]={0};
  for(size_t i=0;i<graph.count;++i) {
   const source_item* item=&graph.items[i]; int overlay=item->overlay; int64 kind=0;
   const char* submitted=overlay>=0 ? q->snapshots[overlay].text : "";
   xrtValueGetInt(get(item->report,"kind"),&kind);
   sources[i]=(xide_semantic_source){item->path,item->original,(int)kind,!strncmp(submitted,"\xef\xbb\xbf",3)};
#ifdef XLS_COMPILER_XRT
   if(item->borrowed && overlay>=0 && xlsTextData(q->snapshotTexts[overlay])==submitted)
    indexed[i]=q->snapshotTexts[overlay];
#endif
  }
  result=xideSemanticCompletion(get(raw,"completion"),sources,indexed,graph.count,q->queryPath,q->queryOffset,q->queryVersion,okay,q->completionWireFlags,e); if(!result) goto done;
#ifdef XLS_COMPILER_XRT
  if(nativeCompletion && xlsSemanticCompletionIncomplete(nativeCompletion) &&
     !put(result,"isIncomplete",xrtValueBool(true)))goto done;
#endif
 } else {
#ifdef XLS_COMPILER_XRT
  /* A successful reference capture has no diagnostic consumer. Avoid
     normalizing/hashing every open body for an empty diagnostic array.
     Nonempty or malformed diagnostics still use the original validator. */
  const xvalue* diagnostics=get(raw,"diagnostics");
  int diagnosticsBuilt=(q->referenceMode || q->declarationMode) && nativeCheck && okay && diagnostics && xrtValueType(diagnostics)==XVALUE_ARRAY && !xrtValueCount(diagnostics);
  result=xrtValueObject(); if(!result || (!diagnosticsBuilt && !buildDiagnostics(q,raw,&graph,result,e)) || (!okay && !xrtValueCount(get(result,"diagnostics")))) { if(!e->code) fail(e,"检查失败但没有可验证的分文件诊断。"); goto done; }
#else
  result=xrtValueObject(); if(!result || !buildDiagnostics(q,raw,&graph,result,e) || (!okay && !xrtValueCount(get(result,"diagnostics")))) { if(!e->code) fail(e,"检查失败但没有可验证的分文件诊断。"); goto done; }
#endif
 }
#ifdef XLS_COMPILER_XRT
 if(q->workspaceDiagnosticMode)goto nativeValidation;
#endif
 if(indexed) {
  const xvalue* index=get(raw,"semanticIndex");
#ifdef XLS_COMPILER_XRT
  if(nativeCheck) {
   xls_check_info info=xlsSemanticCheckInfo(nativeCheck);
   if(info.accepted!=okay || info.hasIndex!=okay) { fail(e,"原生语义索引与同次检查结果不一致。"); goto done; }
  } else
#endif
  {
   bool complete=false; const xvalue* nodes=get(index,"nodes");
   if(!index || !xrtValueGetBool(get(index,"complete"),&complete) || complete!=okay || !nodes || xrtValueType(nodes)!=XVALUE_ARRAY || (!okay && xrtValueCount(nodes))) { fail(e,"语义索引状态与同次检查结果不一致。"); goto done; }
  }
  if(okay) {
   xide_semantic_source sources[512];
   for(size_t i=0;i<graph.count;++i) { int64 kind=0; xrtValueGetInt(get(graph.items[i].report,"kind"),&kind); sources[i]=(xide_semantic_source){graph.items[i].path,graph.items[i].original,(int)kind,graph.items[i].bomPrefix}; }
#ifdef XLS_COMPILER_XRT
   if(q->typeGraphMode){
    /* Validate closed-document coordinates while the original source exists.
       Detached type records only retain source hashes and declaration text. */
    xide_type_point point={q->referencePath,q->referenceLine,q->referenceCharacter};
    for(size_t i=0;point.path && i<graph.count;++i){
     if(!(sources[i].kind&1) || !xidePathLexicalEqual(sources[i].path,point.path))continue;
     int column=point.character-(point.line ? 0 : sources[i].utf16Prefix),offset;
     q->typePositionValid=column>=0 && xideLspPositionToOffset(sources[i].text,point.line,column,&offset);
     break;
    }
    q->typeItem=SIZE_MAX;
    q->typeGraph=xideSemanticTypeGraphCreate(xlsWorkerProjectionStore(q->semanticActor),nativeCheck,sources,graph.count,
      q->typePositionValid ? &point : NULL,q->typePositionValid ? &q->typeItem : NULL,
      XIDE_REFERENCE_BYTES,symbolsCancelled,q,e);
    if(!q->typeGraph)goto done;
   }else if(q->declarationMode){
    if(!nativeCheck || !captureDeclarations(q,nativeCheck,sources,graph.count,e))goto done;
   }else{
   if(nativeCheck && !q->referenceMode && xideCheckNavigationEvent(q) && xlsWorkerProjectionStore(q->semanticActor)) {
    xide_model_error captureError={0};
    q->deferredNavigation=xideSemanticNavigationCapture(nativeCheck,sources,graph.count,&captureError);
    if(captureError.code){*e=captureError;goto done;}
    if(q->deferredNavigation){
     /* Retire obsolete resident work now,not after a shortened response.
      * The exact checked source owner remains alive for a later demand. */
     xide_model_error pointError={0};
     if(xideSemanticNavigationBindAndPreparePoints(q->deferredNavigation,xlsWorkerProjectionStore(q->semanticActor),&pointError)<0){*e=pointError;goto done;}
     if(!q->queryPath && !q->nativeBridge)q->symbolNavigation=xideSemanticNavigationRetain(q->deferredNavigation);
    }else q->definitions=xideSemanticDefinitionsAcquireTyped(xlsWorkerProjectionStore(q->semanticActor),nativeCheck,sources,graph.count,&q->navigationProjection,&q->navigationWork,e);
   } else if(nativeCheck) q->definitions=xideSemanticDefinitionsAcquireTyped(xlsWorkerProjectionStore(q->semanticActor),nativeCheck,sources,graph.count,&q->navigationProjection,&q->navigationWork,e);
   else
#endif
   q->definitions=xideSemanticDefinitionsCreate(index,sources,graph.count,e);
   if(q->definitions && !q->queryPath && !q->nativeBridge
#ifdef XLS_COMPILER_XRT
      && !q->referenceMode
#endif
   ){
    xide_model_error symbolError={0};
#ifdef XLS_COMPILER_XRT
    if(nativeCheck)q->symbols=xideSemanticSymbolsCreateTyped(xlsSemanticCheckTypedIndex(nativeCheck),sources,graph.count,symbolsCancelled,q,&q->symbolWork,&symbolError);
    else
#endif
    q->symbols=xideSemanticSymbolsCreate(index,sources,graph.count,symbolsCancelled,q,&q->symbolWork,&symbolError);
#ifdef XLS_COMPILER_XRT
    q->symbolState=q->symbols ? 3 : -1;snprintf(q->symbolError,sizeof(q->symbolError),"%s",symbolError.message);
#endif
   }
   if(!q->definitions
#ifdef XLS_COMPILER_XRT
      && !q->deferredNavigation
#endif
   ) goto done;
#ifdef XLS_COMPILER_XRT
   if(q->referenceMode){
    if(q->callGraphMode){
     q->callGraph=xideSemanticCallGraphCreate(xlsWorkerProjectionStore(q->semanticActor),nativeCheck,sources,graph.count,
                                              XIDE_REFERENCE_BYTES,symbolsCancelled,q,e);
     if(!q->callGraph)goto done;
     q->referenceShard=xideSemanticCallGraphRetainShard(q->callGraph);
    }else if(q->familyMode){
     enum xide_reference_family_error why;
     q->referenceGraph=xideSemanticReferenceGraphCreate(xlsWorkerProjectionStore(q->semanticActor),nativeCheck,sources,graph.count,XIDE_REFERENCE_BYTES,symbolsCancelled,q,&why);
     if(!q->referenceGraph){char message[96];snprintf(message,sizeof(message),"Unable to capture bounded native declaration graph (%d).",(int)why);fail(e,message);goto done;}
     q->referenceShard=xideSemanticReferenceGraphRetainShard(q->referenceGraph);
    }else q->referenceShard=xideSemanticReferenceShardCreate(xlsWorkerProjectionStore(q->semanticActor),nativeCheck,sources,graph.count,XIDE_REFERENCE_BYTES,e);
    if(!q->referenceShard)goto done;
    if(q->renameMode){
     enum xide_rename_target_error why;
     q->renameTarget=xideRenameTargetCreate(xlsWorkerProjectionStore(q->semanticActor),nativeCheck,sources,graph.count,q->referencePath,q->referenceLine,q->referenceCharacter,XIDE_REFERENCE_BYTES,symbolsCancelled,q,&why);
     if(!q->renameTarget){char message[96];snprintf(message,sizeof(message),"Unable to capture native rename cursor (%d).",(int)why);fail(e,message);goto done;}
     q->referenceKey=xideRenameTargetRetainKey(q->renameTarget);
     if(!q->referenceKey){fail(e,"Unable to retain native rename declaration.");goto done;}
    }else if(q->referencePath){xide_model_error keyError={0};q->referenceKey=xideSemanticReferenceKeyCreate(xlsWorkerProjectionStore(q->semanticActor),nativeCheck,sources,graph.count,q->referencePath,q->referenceLine,q->referenceCharacter,XIDE_REFERENCE_BYTES,&keyError);if(keyError.code){*e=keyError;goto done;}}
   }
   } /* Ordinary navigation/reference consumers. */
#endif
  }
 }
 int navigationAvailable=q->definitions!=NULL;
#ifdef XLS_COMPILER_XRT
 navigationAvailable=navigationAvailable || q->deferredNavigation!=NULL;
#endif
 if(!q->queryPath && !q->nativeBridge && !put(result,"semanticDefinitions",xrtValueBool(navigationAvailable))) goto done;
#ifdef XLS_COMPILER_XRT
 if(q->referenceMode || q->declarationMode)goto nativeValidation;
 if(retainedNative(q) && q->queryPath) {
  xvalue* stats=xrtValueObject();
  int okayStats=stats && put(stats,"builds",xrtValueInt((int64)q->completionStats.builds)) &&
   put(stats,"cacheHits",xrtValueInt((int64)q->completionStats.hits)) && put(stats,"invalidations",xrtValueInt((int64)q->completionStats.invalidations)) &&
   put(stats,"inputScopeHits",xrtValueInt((int64)q->completionStats.inputScopeHits)) &&
   put(stats,"documents",xrtValueInt((int64)q->completionStats.documents)) && put(stats,"textBytes",xrtValueInt((int64)q->completionStats.textBytes)) &&
   put(stats,"workerThreadId",xrtValueInt((int64)q->semanticThread)) && put(stats,"captureThreadId",xrtValueInt((int64)q->captureThread)) &&
   put(stats,"adapterThreadId",xrtValueInt((int64)xrtThreadCurrentId())) &&
   put(stats,"cursorFullParses",xrtValueInt((int64)q->completionStats.cursorFullParses)) &&
   put(stats,"cursorFragmentParses",xrtValueInt((int64)q->completionStats.cursorFragmentParses)) &&
   put(stats,"cursorReusedDeclarations",xrtValueInt((int64)q->completionStats.cursorReusedDeclarations)) &&
   put(stats,"cursorParsedBytes",xrtValueInt((int64)q->completionStats.cursorParsedBytes)) &&
   put(stats,"cursorSyntaxHits",xrtValueInt((int64)q->completionStats.cursorSyntaxHits)) &&
   put(stats,"cursorFreshBuilds",xrtValueInt((int64)q->completionStats.cursorFreshBuilds)) &&
   put(stats,"wordViews",xrtValueInt((int64)q->completionStats.wordViews)) &&
   put(stats,"wordProofNodes",xrtValueInt((int64)q->completionStats.wordProofNodes)) && sessionCacheStats(stats,q);
  xvalue* entryWork=xrtValueObject();
  okayStats=okayStats && entryWork && put(entryWork,"parsed",xrtValueInt((int64)q->entryParseWork.parsed)) &&
   put(entryWork,"reused",xrtValueInt((int64)q->entryParseWork.reused)) && put(entryWork,"declined",xrtValueInt((int64)q->entryParseWork.declined)) &&
   put(entryWork,"bytes",xrtValueInt((int64)q->entryParseWork.bytes));
  if(okayStats) {okayStats=put(stats,"lastBuildEntryParse",entryWork);entryWork=NULL;}
  xrtValueRelease(entryWork);
  xvalue* moduleWork=xrtValueObject();
  okayStats=okayStats && moduleWork && put(moduleWork,"parsed",xrtValueInt((int64)q->moduleParseWork.parsed)) &&
   put(moduleWork,"reused",xrtValueInt((int64)q->moduleParseWork.reused)) && put(moduleWork,"declined",xrtValueInt((int64)q->moduleParseWork.declined)) &&
   put(moduleWork,"bytes",xrtValueInt((int64)q->moduleParseWork.bytes));
  if(okayStats) {okayStats=put(stats,"lastBuildModuleParse",moduleWork);moduleWork=NULL;}
  xrtValueRelease(moduleWork);
  xls_sem_work work=xlsSemanticCompletionSemWork(nativeCompletion);
  xvalue* semWork=xrtValueObject();
  okayStats=okayStats && semWork && put(semWork,"checked",xrtValueInt((int64)work.checked)) &&
   put(semWork,"reused",xrtValueInt((int64)work.reused)) && put(semWork,"contextHits",xrtValueInt((int64)work.contextHits)) &&
   put(semWork,"bytes",xrtValueInt((int64)work.bytes)) && put(semWork,"proofHits",xrtValueInt((int64)work.proofHits)) &&
   put(semWork,"proofNodes",xrtValueInt((int64)work.proofNodes));
  if(okayStats) {okayStats=put(stats,"lastBuildSemantics",semWork);semWork=NULL;}
  xrtValueRelease(semWork);
  okayStats=okayStats && put(stats,"lastBuildRawBodies",nativeRawBodyValue(xlsSemanticCompletionRawBodyWork(nativeCompletion)));
  xls_completion_unit_work word=xlsSemanticCompletionUnitWork(nativeCompletion);
  xvalue* wordWork=xrtValueObject();
  okayStats=okayStats && wordWork && put(wordWork,"projected",xrtValueInt((int64)word.projected)) &&
   put(wordWork,"proofNodes",xrtValueInt((int64)word.proofNodes)) && put(wordWork,"candidates",xrtValueInt((int64)word.candidates)) &&
   put(wordWork,"knownBytes",xrtValueInt((int64)word.knownBytes)) && put(wordWork,"astMaterialized",xrtValueInt((int64)word.astMaterialized)) &&
   put(wordWork,"astFailures",xrtValueInt((int64)word.astFailures)) &&
   put(wordWork,"scopeComplete",xrtValueInt((int64)word.scopeComplete)) &&
   put(wordWork,"scopeCandidates",xrtValueInt((int64)word.scopeCandidates));
  if(okayStats){okayStats=put(stats,"lastBuildWordView",wordWork);wordWork=NULL;}
  xrtValueRelease(wordWork);
  xls_sem_call_work calls=xlsSemanticCompletionCallWork(nativeCompletion);
  xvalue* callWork=xrtValueObject();
  okayStats=okayStats && callWork && put(callWork,"indexes",xrtValueInt((int64)calls.indexes)) &&
   put(callWork,"rootVisits",xrtValueInt((int64)calls.rootVisits)) && put(callWork,"indexedQueries",xrtValueInt((int64)calls.indexedQueries)) &&
   put(callWork,"linearQueries",xrtValueInt((int64)calls.linearQueries)) && put(callWork,"candidateVisits",xrtValueInt((int64)calls.candidateVisits)) &&
   put(callWork,"bytes",xrtValueInt((int64)calls.bytes));
  if(okayStats) {okayStats=put(stats,"lastBuildCallCandidates",callWork);callWork=NULL;}
  xrtValueRelease(callWork);
   xls_sem_tail_work annotations=xlsSemanticCompletionTailWork(nativeCompletion);
   xvalue* annotationWork=xrtValueObject();
   okayStats=okayStats && annotationWork && put(annotationWork,"deferred",xrtValueInt((int64)annotations.deferred)) &&
    put(annotationWork,"materialized",xrtValueInt((int64)annotations.materialized)) &&
    put(annotationWork,"retainedBytes",xrtValueInt((int64)annotations.retainedBytes));
   if(okayStats) {okayStats=put(stats,"lastBuildAnnotations",annotationWork);annotationWork=NULL;}
   xrtValueRelease(annotationWork);
   xls_sem_storage_work storage=xlsSemanticCompletionStorageWork(nativeCompletion);
   xvalue* storageWork=xrtValueObject();
   okayStats=okayStats && storageWork && put(storageWork,"nodes",xrtValueInt((int64)storage.nodes)) &&
    put(storageWork,"pages",xrtValueInt((int64)storage.pages)) && put(storageWork,"chargedBytes",xrtValueInt((int64)storage.chargedBytes)) &&
    put(storageWork,"heapFallbacks",xrtValueInt((int64)storage.heapFallbacks));
   if(okayStats){okayStats=put(stats,"lastBuildStorage",storageWork);storageWork=NULL;}
   xrtValueRelease(storageWork);
   xls_ast_materialize_work copied=xlsSemanticCompletionMaterializationWork(nativeCompletion);
   xvalue* materialization=xrtValueObject();
   okayStats=okayStats && materialization && put(materialization,"calls",xrtValueInt((int64)copied.calls)) &&
    put(materialization,"pooledCopies",xrtValueInt((int64)copied.pooledCopies)) && put(materialization,"heapCopies",xrtValueInt((int64)copied.heapCopies)) &&
    put(materialization,"poolFallbacks",xrtValueInt((int64)copied.poolFallbacks)) && put(materialization,"nodes",xrtValueInt((int64)copied.nodes)) &&
    put(materialization,"pages",xrtValueInt((int64)copied.pages)) && put(materialization,"chargedBytes",xrtValueInt((int64)copied.chargedBytes));
   if(okayStats){okayStats=put(stats,"lastBuildMaterialization",materialization);materialization=NULL;}
   xrtValueRelease(materialization);
  if(!okayStats) { xrtValueRelease(stats); goto done; }
  if(!put(result,"analysis",stats)) goto done;
 }
 if(retainedNative(q) && !q->queryPath) {
  xvalue* stats=xrtValueObject();
  int okayStats=stats && put(stats,"builds",xrtValueInt((int64)q->semanticStats.builds)) && put(stats,"cacheHits",xrtValueInt((int64)q->semanticStats.hits)) &&
   put(stats,"invalidations",xrtValueInt((int64)q->semanticStats.invalidations)) && put(stats,"documents",xrtValueInt((int64)q->semanticStats.documents)) &&
   put(stats,"inputScopeHits",xrtValueInt((int64)q->semanticStats.inputScopeHits)) &&
   put(stats,"textBytes",xrtValueInt((int64)q->semanticStats.textBytes)) && put(stats,"workerThreadId",xrtValueInt((int64)q->semanticThread)) &&
   put(stats,"captureThreadId",xrtValueInt((int64)q->captureThread)) && put(stats,"adapterThreadId",xrtValueInt((int64)xrtThreadCurrentId())) &&
   put(stats,"entryFullParses",xrtValueInt((int64)q->semanticStats.entryFullParses)) && put(stats,"entryFragmentParses",xrtValueInt((int64)q->semanticStats.entryFragmentParses)) &&
   put(stats,"entryReusedDeclarations",xrtValueInt((int64)q->semanticStats.entryReusedDeclarations)) && put(stats,"entryParsedBytes",xrtValueInt((int64)q->semanticStats.entryParsedBytes)) &&
   put(stats,"entrySyntaxHits",xrtValueInt((int64)q->semanticStats.entrySyntaxHits)) &&
   put(stats,"semanticFunctionsChecked",xrtValueInt((int64)q->semanticStats.semanticFunctionsChecked)) &&
   put(stats,"semanticFunctionsReused",xrtValueInt((int64)q->semanticStats.semanticFunctionsReused)) &&
   put(stats,"semanticContextHits",xrtValueInt((int64)q->semanticStats.semanticContextHits)) &&
   put(stats,"semanticMemoBytes",xrtValueInt((int64)q->semanticStats.semanticMemoBytes)) && sessionCacheStats(stats,q) && memoTypeStats(stats,xlsSemanticCheckMemoTypes(nativeCheck)) &&
#if XLS_EXPERIMENTAL_IR_EXIT_REUSE
   exitIrStats(stats,nativeCheck) &&
#endif
   irFragmentStats(stats,xlsSemanticCheckIrWork(nativeCheck)) && persistentIrStats(stats,xlsSemanticCheckIrPersistentWork(nativeCheck)) && derivedIrStats(stats,xlsSemanticCheckIrDerivedWork(nativeCheck)) && entityInterfaceStats(stats,nativeCheck) && semanticReadStats(stats,nativeCheck) && moduleSyntaxStats(stats,nativeCheck) && checkMaterializationStats(stats,nativeCheck) && checkCanonicalStats(stats,nativeCheck);
  xvalue* entryWork=xrtValueObject();
  okayStats=okayStats && entryWork && put(entryWork,"parsed",xrtValueInt((int64)q->entryParseWork.parsed)) &&
   put(entryWork,"reused",xrtValueInt((int64)q->entryParseWork.reused)) && put(entryWork,"declined",xrtValueInt((int64)q->entryParseWork.declined)) &&
   put(entryWork,"bytes",xrtValueInt((int64)q->entryParseWork.bytes));
  if(okayStats) {okayStats=put(stats,"lastBuildEntryParse",entryWork);entryWork=NULL;}
  xrtValueRelease(entryWork);
  xvalue* moduleWork=xrtValueObject();
  okayStats=okayStats && moduleWork && put(moduleWork,"parsed",xrtValueInt((int64)q->moduleParseWork.parsed)) &&
   put(moduleWork,"reused",xrtValueInt((int64)q->moduleParseWork.reused)) && put(moduleWork,"declined",xrtValueInt((int64)q->moduleParseWork.declined)) &&
   put(moduleWork,"bytes",xrtValueInt((int64)q->moduleParseWork.bytes));
  if(okayStats) {okayStats=put(stats,"lastBuildModuleParse",moduleWork);moduleWork=NULL;}
  xrtValueRelease(moduleWork);
  if(!okayStats) { xrtValueRelease(stats); goto done; }
  if(!put(result,"analysis",stats)) goto done;
 }
 if(nativeCheck && retainedNative(q)) {
  xvalue* stats=get(result,"analysis"),*navigation=xrtValueObject(),*points=xrtValueObject();xls_projection_stats cached;xlsProjectionStoreStats(xlsWorkerProjectionStore(q->semanticActor),&cached);
  xide_navigation_work pointWork=xideSemanticNavigationPointWork(q->deferredNavigation);
  xide_point_reuse_work reuseWork=xideSemanticNavigationPointReuseWork(q->deferredNavigation);
  int pointValid=points && put(points,"ready",xrtValueBool(xideSemanticNavigationPointsReady(q->deferredNavigation))) && put(points,"builds",xrtValueInt(pointWork.built)) && put(points,"cacheHits",xrtValueInt(pointWork.hit)) && put(points,"bytes",xrtValueInt((int64)pointWork.bytes)) &&
   put(points,"functionsReused",xrtValueInt((int64)reuseWork.functions)) && put(points,"factsReused",xrtValueInt((int64)reuseWork.facts)) &&
   put(points,"cursorRowsReused",xrtValueInt((int64)reuseWork.cursors)) && put(points,"proofBytesCompared",xrtValueInt((int64)reuseWork.proofBytes));
  if(!pointValid){xrtValueRelease(points);xrtValueRelease(navigation);goto done;}
  int valid=stats && navigation && put(navigation,"builds",xrtValueInt(q->navigationWork.built)) && put(navigation,"cacheHits",xrtValueInt(q->navigationWork.hit)) && put(navigation,"bytes",xrtValueInt((int64)q->navigationWork.bytes)) && put(navigation,"residentBytes",xrtValueInt((int64)cached.bytes)) && put(navigation,"limit",xrtValueInt((int64)cached.limit)) &&
   put(navigation,"deferred",xrtValueBool(q->deferredNavigation!=NULL)) && put(navigation,"deferredBytes",xrtValueInt((int64)xideSemanticNavigationBytes(q->deferredNavigation))) && put(navigation,"storeHits",xrtValueInt((int64)cached.hits)) && put(navigation,"storeMisses",xrtValueInt((int64)cached.misses)) && put(navigation,"published",xrtValueInt((int64)cached.published)) && put(navigation,"retired",xrtValueInt((int64)cached.retired));
  if(!valid){xrtValueRelease(points);xrtValueRelease(navigation);goto done;}
  if(!put(navigation,"points",points)){xrtValueRelease(navigation);goto done;}
  if(!put(stats,"navigation",navigation))goto done;
 }
nativeValidation:
 if(nativeCheck && !xlsSemanticCheckValidateCancellable(nativeCheck,nativeCancelled,q)) {
  if(!cancelled(q))fail(e,"原生分析的输入在发布前已改变。");
  goto done;
 }
 if(q->configuredEntry && (!put(result,"retainedEntry",xrtValueBool(retainedNative(q))) ||
    !put(result,"entryOpen",xrtValueBool(q->semanticTarget!=NULL)))) goto done;
#endif
 if(!validateGraph(q,&graph,e) || (!q->nativeSemantic && !xideToolchainValidate(q->compiler,&stamp,e)) || cancelled(q)) goto done;
 q->guardFiles=xrtValueDeepClone(get(get(raw,"sourceReport"),"files"));
 q->guardResolution=xrtValueDeepClone(get(raw,"resolutionReport")); q->guardToolchain=stamp;
 if(!q->guardFiles || !q->guardResolution) { fail(e,"无法保留发布后的输入报告。"); goto done; }
 success=put(result,"ok",xrtValueBool(okay)) && put(result,"phase",xrtValueString(sv(phase))) && put(result,"version",xrtValueInt(q->queryPath ? q->queryVersion : q->version)) && put(result,"scope",xrtValueString(sv(q->nativeBridge ? "native-c-bridge" : q->queryPath ? "cursor-query" : "entry-with-open-overlays"))) && put(result,"guardScope",xrtValueString(sv("background-poll"))) && put(result,"durationMs",xrtValueInt(xideCheckElapsedMs(began)));
 if(success) {
#ifdef XLS_COMPILER_XRT
  if(nativeCheck && !q->queryPath && !q->nativeBridge && !q->referenceMode && !q->declarationMode && !q->workspaceDiagnosticMode){
   if(okay)q->tokenCheck=xlsSemanticCheckRetain(nativeCheck);
   else if(q->retainedSnapshots){
    const xls_module_graph* imports=xlsSemanticCheckModules(nativeCheck);
    if(xlsModuleGraphImportCount(imports))q->errorImports=xlsModuleGraphRetain((xls_module_graph*)imports);
    else if(q->semanticTarget && !strcmp(phase,"parse"))q->headerState=XIDE_HEADER_IDLE;
   }
  }
#endif
  *output=result; result=NULL;
 }
done:
#ifdef XLS_COMPILER_XRT
 xlsSemanticCheckDestroy(nativeCheck);
 xlsSemanticCompletionDestroy(nativeCompletion);
#endif
 for(size_t i=0;i<files.count;++i) { releaseSnapshot(files.leases[i],files.paths[i]); free(files.paths[i]); }
 releaseTemporary(files.temporary);
 clearGraph(&graph); xrtValueRelease(raw); xrtValueRelease(result); free(json); return success;
}
