#include "services/language_check_envelope.h"
#include "platform/process.h"
#include "platform/path.h"
#include "editor/coordinates.h"
#include "protocol/lsp_wire.h"
#include "analysis/input_view.h"
#include "protocol/analysis_context_wire.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <limits.h>
#include <wchar.h>
#define TEXT_LIMIT (8u*1024u*1024u)
#define CHECK_OUTPUT_LIMIT (1024u*1024u)
#include "services/language_check_internal.h"
#include "services/language_input_owned.h"
#ifdef XLS_COMPILER_XRT
#include "analysis/frontend_context.h"
#include "services/language_cursor_adapter.h"
#include "services/semantic_implementation.h"
#endif
static xstrview sv(const char* s) { return (xstrview){s,strlen(s)}; }
static xvalue* get(const xvalue* o,const char* k) { return o ? xrtValueObjectGet(o,sv(k)) : NULL; }
static const char* string(const xvalue* v) { xstrview s={0}; return v && xrtValueGetString(v,&s) && !memchr(s.Data,0,s.Size) && s.Size<=INT_MAX && (!s.Size || xidePlatformUtf8(s.Data,s.Size)) ? s.Data : NULL; }
static int put(xvalue* o,const char* k,xvalue* v) { return v && xrtValueObjectSetNew(o,sv(k),v); }
static int fail(xide_model_error* e,const char* s) { if(e) { e->code=XIDE_MODEL_INVALID; snprintf(e->message,sizeof(e->message),"%s",s); } return 0; }
static char* copy(const char* s) { size_t n=strlen(s)+1; char* p=malloc(n); if(p) memcpy(p,s,n); return p; }
static int cancelled(xide_language_check* q) { return xideCheckCancelled(q) || (q->externalCancel && q->externalCancel(q->externalUser)); }
#ifndef _WIN32
static void compilerWake(void* user) { xideCheckEventSet(user); }
#endif
int xideLanguageCheckRunCompiler(xide_language_check* q,const char* const* args,size_t count,size_t limit,char** output,int* exitCode,xide_model_error* e)
{
 xprocessenv env={.Name="XLANG_PACKAGE_PATH",.Value=q->packagePath};
 xide_process_spec spec={.program=q->compiler,.directory=q->directory,.arguments=args,.argumentCount=count,.separateStderr=1,.stdoutCapacity=limit>1024u*1024u ? limit : 1024u*1024u,.environment=q->packagePathCaptured ? &env : NULL,.environmentCount=q->packagePathCaptured ? 1 : 0}; xide_process* p=q->nativeBridge ? xideProcessStartExtended(&spec,e->message,sizeof(e->message)) : xideProcessStart(&spec,e->message,sizeof(e->message)); if(!p) return 0;
#ifndef _WIN32
 xideProcessSetWake(p,compilerWake,q->stopEvent);
#endif
 char* bytes=malloc(limit+1); size_t used=0; char tail[512]={0}; int okay=bytes!=NULL; if(!okay) fail(e,"无法分配编译器检查缓冲区。"); uint64_t began=xideCheckClock(); xide_process_info info={0};
 for(;;) {
  if(cancelled(q) || !okay || xideCheckClock()-began>30000u) { xideProcessCancel(p); if(!cancelled(q) && okay) { fail(e,"源码检查超过三十秒限制。"); okay=0; } }
  char block[16384]; size_t n=xideProcessRead(p,block,sizeof(block)); if(n && okay) { if(n>limit-used) { fail(e,"编译器检查输出超过限制。"); okay=0; } else { memcpy(bytes+used,block,n); used+=n; } }
  char stderrBytes[512]; size_t errorSize=xideProcessReadError(p,stderrBytes,sizeof(stderrBytes)-1); if(errorSize) { memcpy(tail,stderrBytes,errorSize); tail[errorSize]=0; }
  xideProcessGetInfo(p,&info); if(info.state==XIDE_PROCESS_FINISHED && !n && !errorSize) break;
  if(!n && !errorSize) {
#ifdef _WIN32
   Sleep(5);
#else
   uint64_t elapsed=xideCheckClock()-began;
   int64 delay=!okay || cancelled(q) ? 1000 : elapsed>=30000u ? 1 : (int64)(30000u-elapsed);
   if(q->externalCancel && delay>5) delay=5;
   xrtEventWaitFor(q->stopEvent,XIDE_XRT_TIMEOUT_MS(delay));
#endif
  }
 }
 if(cancelled(q)) okay=0;
 if(okay && (!info.started || info.ioError || info.droppedBytes || info.exit.Kind!=XPROCESS_EXIT_CODE)) { fail(e,*info.error ? info.error : "编译器输出不完整或异常退出。"); okay=0; }
#ifdef _WIN32
 if(*tail && !MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,tail,-1,NULL,0)) strcpy(tail,"stderr contains binary or split UTF-8");
#else
 if(*tail && !xidePlatformUtf8(tail,strlen(tail))) strcpy(tail,"stderr contains binary or split UTF-8");
#endif
 if(okay && info.exit.Code!=0 && info.exit.Code!=1) { snprintf(e->message,sizeof(e->message),"编译器退出码 %d：%.380s",info.exit.Code,tail); e->code=XIDE_MODEL_INVALID; okay=0; }
 if(okay) { bytes[used]=0; if(memchr(bytes,0,used) || (used && !xidePlatformUtf8(bytes,used))) { fail(e,"编译器输出不是有效 UTF-8。"); okay=0; } }
 if(okay) { *output=bytes; *exitCode=info.exit.Code; bytes=NULL; } free(bytes); xideProcessDestroy(p); return okay;
}
static int source(xide_language_check* q,xide_file_snapshot* baseline,int compare,xide_model_error* e)
{
 if(!q || !q->path || !q->text)return fail(e,"保存后的源码快照不完整。");
 xide_file_snapshot now={0}; xide_text_file file={0}; int okay=xideFileSnapshotInspect(q->path,&now,e);
 if(okay && now.length>TEXT_LIMIT) okay=fail(e,"保存后检查的源码超过 8 MiB 限制。");
 if(okay) okay=xideTextFileRead(q->path,&file,e);
 if(okay && strcmp(file.text,q->text)) okay=fail(e,"磁盘源码与提交的保存版本不一致；请先保存或重新打开。");
 if(okay && compare && !xideFileSnapshotEqual(&now,baseline)) okay=fail(e,"检查期间源码文件内容或身份已经变化。");
 if(okay && !compare) *baseline=now;
 xideTextFileClear(&file); return okay;
}
static xvalue* position(int line,int character)
{ xvalue* o=xrtValueObject(); if(!o || !put(o,"line",xrtValueInt(line)) || !put(o,"character",xrtValueInt(character))) { xrtValueRelease(o); return NULL; } return o; }
static xvalue* diagnostics(xide_language_check* q,const xvalue* raw,xide_model_error* e)
{
 const xvalue* list=get(raw,"diagnostics"); if(!list || xrtValueType(list)!=XVALUE_ARRAY || xrtValueCount(list)>4096) { fail(e,"编译器诊断数组无效或超过限制。"); return NULL; }
 xvalue* out=xrtValueArray(); if(!out) return NULL;
 for(size_t i=0;i<xrtValueCount(list);++i) {
  if(cancelled(q)) { xrtValueRelease(out); fail(e,"源码检查已取消。"); return NULL; }
  const xvalue* d=xrtValueArrayGet(list,i); const char *file=string(get(d,"file")),*message=string(get(d,"message")); int64 line=0,column=0;
  if(!file || !message || !*message || strlen(message)>65535 || !xrtValueGetInt(get(d,"line"),&line) || !xrtValueGetInt(get(d,"column"),&column) || line<1 || column<1 || line>INT_MAX || column>INT_MAX) goto invalid;
  char* absolute=xidePathResolveLexical(q->directory,file); int same=absolute && xidePathEqual(absolute,q->path); free(absolute); if(!same) goto invalid;
  int offset=xidePositionToOffset(q->text,(int)line,(int)column),actualLine=0,actualColumn=0; xidePositionFromOffset(q->text,offset,&actualLine,&actualColumn); if(actualLine!=line || actualColumn!=column) goto invalid;
  int end=offset; if(q->text[end] && q->text[end]!='\n') { ++end; while(((unsigned char)q->text[end]&0xc0)==0x80) ++end; }
  int sl=0,sc=0,el=0,ec=0; if(!xideLspOffsetToPosition(q->text,offset,&sl,&sc) || !xideLspOffsetToPosition(q->text,end,&el,&ec)) goto invalid;
  xvalue *range=xrtValueObject(),*item=xrtValueObject(); int okay=range && item && put(range,"start",position(sl,sc)) && put(range,"end",position(el,ec));
  if(okay) { okay=put(item,"range",range); range=NULL; }
  if(okay) okay=put(item,"severity",xrtValueInt(1)) && put(item,"message",xrtValueString(sv(message))) && put(item,"source",xrtValueString(sv("xlang saved entry"))) && xrtValueArrayAppend(out,item);
  xrtValueRelease(range); xrtValueRelease(item); if(!okay) goto invalid;
 }
 return out;
invalid: xrtValueRelease(out); fail(e,"编译器诊断位置、来源或字段无法验证。"); return NULL;
}
#ifdef XLS_COMPILER_XRT
static int wakeNavigation(xide_language_check* q)
{
 xide_check_event event=xideCheckNavigationEvent(q);
 return event && xideCheckEventSet(event);
}
static int symbolsCancelled(void* user){return cancelled(user);}
static int tokenSourceCaptured(const xide_language_check* q,const char* path)
{
 if(!q->guardFiles || xrtValueType(q->guardFiles)!=XVALUE_ARRAY)return 0;
 for(size_t i=0;i<xrtValueCount(q->guardFiles);++i){
  const xvalue* row=xrtValueArrayGet(q->guardFiles,i);int64 kind=0;const char* captured=string(get(row,"path"));
  if(captured && xrtValueGetInt(get(row,"kind"),&kind) && (kind&1) && xidePathLexicalEqual(path,captured))return 1;
 }
 return 0;
}
xide_semantic_token_job* xideLanguageCheckStartTokens(xide_language_check* q,const char* path,int version,
 const xide_token_legend* legend,const xide_token_request* request,xide_token_data* previous,int* current,xide_model_error* error)
{
 if(current)*current=0;
 if(error)memset(error,0,sizeof(*error));
 if(!q || !path)return NULL;
 xls_semantic_check* checked=NULL;int prefix=0,matched=0;void (*wake)(void*)=NULL;void* user=NULL;
 xideCheckLock(&q->lock);
 if(q->state==XIDE_CHECK_READY && q->nativeSemantic && !q->queryPath && !q->nativeBridge && !q->referenceMode && !q->declarationMode && !cancelled(q) && q->guardState==XIDE_GUARD_RUNNING){
  for(size_t i=0;i<q->snapshotCount;++i)if(version==q->snapshots[i].version && xidePathLexicalEqual(path,q->snapshots[i].path) && tokenSourceCaptured(q,path)){
   const unsigned char* text=(const unsigned char*)q->snapshots[i].text;
   prefix=text[0]==0xef && text[1]==0xbb && text[2]==0xbf;
   checked=xlsSemanticCheckRetain(q->tokenCheck);matched=1;wake=q->wake;user=q->wakeUser;break;
  }
 }
 xideCheckUnlock(&q->lock);
 if(current)*current=matched;
 if(!checked)return NULL;
 char message[256]={0};xide_semantic_token_job* job=xideSemanticTokenJobStart(checked,path,prefix,legend,request,previous,wake,user,message,sizeof(message));
 xlsSemanticCheckDestroy(checked);
 if(!job)fail(error,*message?message:"Unable to capture semantic token query.");
 return job;
}
int xideLanguageCheckMatchesTokenOwner(xide_language_check* q,const xide_semantic_token_job* job)
{
 if(!q || !job)return 0;
 xideCheckLock(&q->lock);
 int okay=q->state==XIDE_CHECK_READY && q->guardState==XIDE_GUARD_RUNNING && !cancelled(q) && q->tokenCheck && q->tokenCheck==xideSemanticTokenJobOwner(job);
 xideCheckUnlock(&q->lock);return okay;
}
static void buildRequestedSymbols(xide_language_check* q)
{
 xideCheckLock(&q->lock);
 xide_navigation_snapshot* snapshot=q->symbolState==1 && !cancelled(q) && q->guardState==XIDE_GUARD_RUNNING ? q->symbolNavigation : NULL;
 if(snapshot)q->symbolState=2;
 xideCheckUnlock(&q->lock);if(!snapshot)return;
 xide_symbol_work work={0};xide_model_error error={0},changed={0};
 xide_semantic_symbols* symbols=xideSemanticSymbolsFromNavigation(snapshot,symbolsCancelled,q,&work,&error);
 int current=!cancelled(q) && xideLanguageSnapshotGuard(q,&changed),installed=0;
 xideCheckLock(&q->lock);
 if(symbols && current && !cancelled(q) && q->guardState==XIDE_GUARD_RUNNING){
  q->symbols=symbols;q->symbolWork=work;q->symbolNavigation=NULL;q->symbolState=3;installed=1;
 }else{
  q->symbolState=-1;snprintf(q->symbolError,sizeof(q->symbolError),"%s",*error.message ? error.message : "Deferred declarations could not be constructed.");
  if(!current && !cancelled(q)){q->guardState=XIDE_GUARD_INVALID;snprintf(q->guardError,sizeof(q->guardError),"%s",*changed.message ? changed.message : "Declaration inputs are no longer current.");}
 }
 xideCheckUnlock(&q->lock);
 if(installed)xideSemanticNavigationDestroy(snapshot);else xideSemanticSymbolsDestroy(symbols);
 if(q->wake)q->wake(q->wakeUser);
}
static void buildRequestedNavigation(xide_language_check* q)
{
 xideCheckLock(&q->lock);
 xide_navigation_snapshot* snapshot=q->navigationState==1 && !cancelled(q) && q->guardState==XIDE_GUARD_RUNNING ? q->deferredNavigation : NULL;
 if(snapshot)q->navigationState=2;
 xideCheckUnlock(&q->lock);if(!snapshot)return;
 xls_projection* lease=NULL;xide_navigation_work work={0};xide_model_error error={0},changed={0};
 xide_semantic_definitions* table=xideSemanticNavigationResolve(snapshot,xlsWorkerProjectionStore(q->semanticActor),&lease,&work,&error);
 int current=!cancelled(q) && xideLanguageSnapshotGuard(q,&changed),installed=0;
 xideCheckLock(&q->lock);
 if(table && current && !cancelled(q) && q->guardState==XIDE_GUARD_RUNNING){
  q->definitions=table;q->navigationProjection=lease;q->navigationWork=work;q->deferredNavigation=NULL;q->navigationState=3;installed=1;
 }else{
  q->navigationState=-1;snprintf(q->navigationError,sizeof(q->navigationError),"%s",*error.message ? error.message : "Deferred navigation could not be constructed.");
  if(!current && !cancelled(q)){q->guardState=XIDE_GUARD_INVALID;snprintf(q->guardError,sizeof(q->guardError),"%s",*changed.message ? changed.message : "Navigation inputs are no longer current.");}
 }
 xideCheckUnlock(&q->lock);
 if(installed)xideSemanticNavigationDestroy(snapshot);else xideSemanticDefinitionsReleaseTyped(table,lease);
 if(q->wake)q->wake(q->wakeUser);
}
static int prepareNavigation(xide_language_check* q,const char* path,int version,int pointQuery,char* message,size_t capacity)
{
 if(!q || !path)return -2;
 xideCheckLock(&q->lock);int match=0,result=-2;
 for(size_t i=0;i<q->snapshotCount;++i)if(version==q->snapshots[i].version && xidePathLexicalEqual(path,q->snapshots[i].path)){match=1;break;}
 if(match && q->state==XIDE_CHECK_READY && !cancelled(q) && q->guardState==XIDE_GUARD_RUNNING){
  if(q->definitions || (pointQuery && xideSemanticNavigationPointsReady(q->deferredNavigation)))result=1;
  else if(q->deferredNavigation){
   if(!q->navigationState){q->navigationState=1;if(!wakeNavigation(q)){q->navigationState=-1;snprintf(q->navigationError,sizeof(q->navigationError),"Unable to wake navigation worker.");}}
   result=q->navigationState<0 ? -1 : 0;
  }
 }
 if(result==-1 && message && capacity)snprintf(message,capacity,"%s",q->navigationError);
 xideCheckUnlock(&q->lock);return result;
}
int xideLanguageCheckPrepareNavigation(xide_language_check* q,const char* path,int version,char* message,size_t capacity)
{return prepareNavigation(q,path,version,0,message,capacity);}
int xideLanguageCheckPreparePointNavigation(xide_language_check* q,const char* path,int version,char* message,size_t capacity)
{return prepareNavigation(q,path,version,1,message,capacity);}
int xideLanguageCheckPrepareSymbols(xide_language_check* q,const char* path,int version,char* message,size_t capacity)
{
 if(!q || !path)return -2;
 xideCheckLock(&q->lock);int match=0,result=-2;
 for(size_t i=0;i<q->snapshotCount;++i)if(version==q->snapshots[i].version && xidePathLexicalEqual(path,q->snapshots[i].path)){match=1;break;}
 if(match && q->state==XIDE_CHECK_READY && !cancelled(q) && q->guardState==XIDE_GUARD_RUNNING){
  if(q->symbols)result=1;
  else if(q->symbolNavigation){
   if(!q->symbolState){q->symbolState=1;if(!wakeNavigation(q)){q->symbolState=-1;snprintf(q->symbolError,sizeof(q->symbolError),"Unable to wake declaration worker.");}}
   result=q->symbolState<0 ? -1 : 0;
  }else result=-1;
 }
 if(result==-1 && message && capacity)snprintf(message,capacity,"%s",q->symbolError);
 xideCheckUnlock(&q->lock);return result;
}
#endif
#ifdef _WIN32
static DWORD WINAPI worker(void* user)
#else
static int32 worker(void* user)
#endif
{
 xide_language_check* q=user; xide_model_error e={0}; xide_toolchain_stamp stamp={0}; xide_toolchain_profile profile={0}; xide_file_snapshot file={0}; char *help=NULL,*json=NULL; xvalue *raw=NULL,*result=NULL,*list=NULL; int code=0,success=0; double began=xrtTimer();
 int snapshotRequest=q->snapshotCount!=0;
#ifdef XLS_COMPILER_XRT
 snapshotRequest=snapshotRequest || q->declarationMode || q->workspaceDiagnosticMode || (q->referenceMode && q->retainedSnapshots && q->configuredEntry);
#endif
 if(snapshotRequest) { success=xideLanguageSnapshotRun(q,&result,&e); goto done; }
 if(cancelled(q) || !source(q,&file,0,&e) || !xideToolchainCapture(q->compiler,&stamp,&e)) goto done;
 const char* helpArgs[]={"--help"}; if(!xideLanguageCheckRunCompiler(q,helpArgs,1,65535,&help,&code,&e) || code!=0 || !xideToolchainObserve(q->cache,q->compiler,q->directory,&stamp,help,strlen(help),&profile,&e)) goto done;
 if(!(profile.commands&XIDE_TOOL_CHECK) || !(profile.options&XIDE_TOOL_CHECK_JSON)) { fail(&e,"当前编译器未声明 check --json；保存后诊断不可用。"); goto done; }
 const char* args[]={"check",q->path,"--json"}; if(cancelled(q) || !xideLanguageCheckRunCompiler(q,args,3,CHECK_OUTPUT_LIMIT,&json,&code,&e)) goto done;
 raw=xrtJsonParse(sv(json)); bool okay=false; const char* phase=string(get(raw,"phase"));
 if(!raw || xrtValueType(raw)!=XVALUE_OBJECT || !xrtValueGetBool(get(raw,"ok"),&okay) || okay!=(code==0) || !phase || !*phase || strlen(phase)>64) { fail(&e,"编译器检查响应无效或退出状态不一致。"); goto done; }
 list=diagnostics(q,raw,&e); if(!list || (!okay && !xrtValueCount(list))) { if(!e.code) fail(&e,"检查失败但没有可验证的诊断。"); goto done; }
 if(!source(q,&file,1,&e) || !xideToolchainValidate(q->compiler,&stamp,&e) || cancelled(q)) goto done;
 result=xrtValueObject(); success=result && put(result,"ok",xrtValueBool(okay)) && put(result,"phase",xrtValueString(sv(phase))) && put(result,"version",xrtValueInt(q->version)) && put(result,"durationMs",xrtValueInt(xideCheckElapsedMs(began))) && xrtValueObjectSet(result,sv("diagnostics"),list);
done:
 free(help); free(json); xrtValueRelease(raw); xrtValueRelease(list); xideToolchainProfileClear(&profile);
 xideCheckLock(&q->lock); q->state=cancelled(q) ? XIDE_CHECK_CANCELLED : success ? XIDE_CHECK_READY : XIDE_CHECK_FAILED;
 if(q->state==XIDE_CHECK_READY) { q->result=result; result=NULL; if(snapshotRequest) q->guardState=XIDE_GUARD_RUNNING; } else snprintf(q->error,sizeof(q->error),"%s",cancelled(q) ? "源码检查已取消。" : *e.message ? e.message : "未取得可验证的源码分析结果。");
 xideCheckUnlock(&q->lock); xrtValueRelease(result);
 if(q->wake) q->wake(q->wakeUser);
 if(success && snapshotRequest) while(1) {
#ifdef _WIN32
#ifdef XLS_COMPILER_XRT
  HANDLE events[2]={q->stopEvent,q->navigationEvent};DWORD signal=q->navigationEvent ? WaitForMultipleObjects(2,events,FALSE,1000) : WaitForSingleObject(q->stopEvent,1000);
  if(signal==WAIT_OBJECT_0+1){buildRequestedSymbols(q);buildRequestedNavigation(q);xideLanguageBuildRequestedImports(q);continue;}
#else
  DWORD signal=WaitForSingleObject(q->stopEvent,1000);
#endif
  if(signal!=WAIT_TIMEOUT)break;
#else
  if(cancelled(q))break;
  xwaitresult signal=xrtEventWaitFor(q->stopEvent,XIDE_XRT_TIMEOUT_MS(1000));
  if(cancelled(q))break;
  if(signal==XWAIT_OK) {
#ifdef XLS_COMPILER_XRT
   buildRequestedSymbols(q);buildRequestedNavigation(q);xideLanguageBuildRequestedImports(q);
#endif
   continue;
  }
  if(signal!=XWAIT_TIMEOUT)break;
#endif
  xide_model_error changed={0}; if(xideLanguageSnapshotGuard(q,&changed)) continue;
  if(!cancelled(q)) { xideCheckLock(&q->lock); q->guardState=XIDE_GUARD_INVALID; snprintf(q->guardError,sizeof(q->guardError),"%s",*changed.message ? changed.message : "发布后检查输入无法复核。"); xideCheckUnlock(&q->lock); if(q->wake) q->wake(q->wakeUser); }
  break;
 }
#ifndef _WIN32
 /* After releasing this lock the thread wrapper owns the only remaining work.
    Wake before releasing it so the owner cannot retire the borrowed event early. */
 xideCheckLock(&q->lock);
 q->workerRetired=1;
 if(q->retirementEvent)xrtEventSet(q->retirementEvent);
 xideCheckUnlock(&q->lock);
#endif
 return 0;
}
static xide_language_check* newCheck(void)
{
 xide_language_check* q=calloc(1,sizeof(*q));
 if(!q)return NULL;
#ifdef _WIN32
 InitializeCriticalSection(&q->lock);
#else
 if(!xrtMutexInit(&q->lock)){free(q);return NULL;}
 xrtAtomic32Init(&q->cancel,0);
 q->stopEvent=xrtEventCreate(false,false);
 if(!q->stopEvent){xideCheckLockDestroy(&q->lock);free(q);return NULL;}
#endif
 return q;
}
#ifdef _WIN32
static int prepareCheckEvents(xide_language_check* q,int snapshot,int navigation)
{
#ifdef XLS_COMPILER_XRT
 if(navigation && !q->navigationEvent)q->navigationEvent=CreateEventW(NULL,FALSE,FALSE,NULL);
#else
 (void)navigation;
#endif
 if(snapshot && !q->stopEvent)q->stopEvent=CreateEventW(NULL,TRUE,FALSE,NULL);
 return !snapshot || q->stopEvent;
}
#endif
static void startCheckWorker(xide_language_check* q,int snapshot,int navigation)
{
#ifdef _WIN32
 if(prepareCheckEvents(q,snapshot,navigation))q->worker=CreateThread(NULL,0,worker,q,0,NULL);
#else
 (void)snapshot;
 (void)navigation;
 q->worker=xrtThreadCreate(worker,q,0);
#endif
}
#ifdef XLS_COMPILER_XRT
static xtaskoutcome runCheckAdapter(xcancel* cancel,ptr data,xtaskvalue* value)
{
 (void)cancel;
 (void)value;
 worker(data);
 return XTASK_SUCCESS;
}
static void wakeRetiredAdapter(void* data)
{
 xide_language_check* q=data;
 q->wake(q->wakeUser);
}
static void startSnapshotAdapter(xide_language_check* q,xtaskpool* adapters)
{
 if(adapters && q->wake) {
#ifdef _WIN32
  if(prepareCheckEvents(q,1,1))
#endif
   q->adapterTask=xrtTaskSubmit(adapters,runCheckAdapter,q,NULL);
 }
 if(!q->adapterTask){startCheckWorker(q,1,1);return;}

 /* The check stays alive until the task is terminal and the watch is removed.
    A terminal wake lets the owner retire the old guard without polling. */
 if(xrtFutureWatchInit(&q->adapterWatch,wakeRetiredAdapter,NULL,q)){
  xfuturewatchresult state=xrtFutureWatchAdd(q->adapterTask,&q->adapterWatch);
  q->adapterWatchLinked=state==XFUTURE_WATCH_PENDING;
  if(state==XFUTURE_WATCH_READY)q->wake(q->wakeUser);
 }
}
#endif
xide_language_check* xideLanguageCheckStart(xide_toolchains* cache,const char* compiler,const char* directory,const char* path,const char* text,int version,xide_model_error* e)
{
 if(!cache || !compiler || !directory || !path || !text || strlen(text)>TEXT_LIMIT || !xidePathHasExtension(path,".xl")) { fail(e,"保存后检查需要命名的 .xl 文件、编译器和有界正文。"); return NULL; }
 xide_language_check* q=newCheck(); if(!q) return NULL; q->cache=cache; q->compiler=xidePathResolveLexical(NULL,compiler); q->directory=xidePathResolveLexical(NULL,directory); q->path=xidePathResolveLexical(q->directory,path); q->text=copy(text); q->version=version;
 if(q->compiler && q->directory && q->path && q->text) startCheckWorker(q,0,0);
 if(!q->worker) { xideLanguageCheckDestroy(q); fail(e,"无法创建后台源码检查。"); return NULL; } return q;
}
enum xide_check_state xideLanguageCheckState(xide_language_check* q,char* message,size_t capacity)
{ if(!q) return XIDE_CHECK_FAILED; xideCheckLock(&q->lock); enum xide_check_state state=q->state; if(message && capacity) snprintf(message,capacity,"%s",q->error); xideCheckUnlock(&q->lock); return state; }
static xvalue* cloneCheckResult(xide_language_check* q,int shareChildren)
{
 if(!q)return NULL;
 xideCheckLock(&q->lock);
 xvalue* result=NULL;
 if(q->state==XIDE_CHECK_READY && !cancelled(q) && q->guardState!=XIDE_GUARD_INVALID && q->result)
  result=shareChildren ? xrtValueClone(q->result) : xrtValueDeepClone(q->result);
 xideCheckUnlock(&q->lock);
 return result;
}
xvalue* xideLanguageCheckResult(xide_language_check* q)
{return cloneCheckResult(q,0);}
xvalue* xideLanguageCheckEnvelope(xide_language_check* q)
{return cloneCheckResult(q,1);}
xvalue* xideLanguageCheckTakeCursorResult(xide_language_check* q)
{
 if(!q || !q->queryPath)return NULL;
 xideCheckLock(&q->lock);
 xvalue* out=NULL;
 if(q->state==XIDE_CHECK_READY && !cancelled(q) && q->guardState==XIDE_GUARD_RUNNING) {
  out=q->result;
  q->result=NULL;
 }
 xideCheckUnlock(&q->lock);
 return out;
}
enum xide_guard_state xideLanguageCheckGuardState(xide_language_check* q,char* message,size_t capacity)
{ if(!q) return XIDE_GUARD_NONE; xideCheckLock(&q->lock); enum xide_guard_state state=q->guardState; if(message && capacity) snprintf(message,capacity,"%s",q->guardError); xideCheckUnlock(&q->lock); return state; }
struct xide_language_input_guard {
 xatomic32 references,invalid; char *compiler,*directory,*packagePath;
 int nativeBackend; xvalue *files,*resolution; xide_toolchain_stamp toolchain;
 xls_context* context;
};
xide_language_input_guard* xideLanguageInputGuardRetain(xide_language_input_guard* guard)
{ if(guard) xrtAtomic32FetchAdd(&guard->references,1,XMEMORY_RELAXED); return guard; }
void xideLanguageInputGuardRelease(xide_language_input_guard* guard)
{
 if(!guard || xrtAtomic32FetchSub(&guard->references,1,XMEMORY_ACQ_REL)!=1) return;
 xrtFree(guard->compiler); xrtFree(guard->directory); xrtFree(guard->packagePath);
 xlsContextRelease(guard->context);
 xrtValueRelease(guard->files); xrtValueRelease(guard->resolution); xrtFree(guard);
}
xide_language_input_guard* xideLanguageCheckCaptureInputGuard(xide_language_check* q,xide_model_error* error)
{
 if(!q) { fail(error,"No checked input proof is available."); return NULL; }
 xide_language_input_guard* guard=xrtCalloc(1,sizeof(*guard));
 if(!guard) { fail(error,"Unable to retain checked input proof."); return NULL; }
 xrtAtomic32Init(&guard->references,1); xrtAtomic32Init(&guard->invalid,0);
 xideCheckLock(&q->lock);
 int okay=q->state==XIDE_CHECK_READY && q->guardState==XIDE_GUARD_RUNNING && !cancelled(q) && q->guardFiles && q->guardResolution;
 if(okay) {
  guard->compiler=xrtStrDup(q->compiler); guard->directory=xrtStrDup(q->directory);
  if(q->packagePath) guard->packagePath=xrtStrDup(q->packagePath);
  guard->files=xrtValueDeepClone(q->guardFiles); guard->resolution=xrtValueDeepClone(q->guardResolution);
  guard->nativeBackend=q->nativeSemantic; guard->toolchain=q->guardToolchain;
  guard->context=xlsContextRetain(q->context);
  okay=guard->compiler && guard->directory && (!q->packagePath || guard->packagePath) && guard->files && guard->resolution;
 }
 xideCheckUnlock(&q->lock);
 if(!okay) { xideLanguageInputGuardRelease(guard); fail(error,"Unable to retain a current checked input proof."); return NULL; }
 return guard;
}
const xvalue* xideLanguageInputGuardFiles(const xide_language_input_guard* guard)
{ return guard ? guard->files : NULL; }
typedef struct guard_export_charge {size_t bytes,limit;int (*stopped)(void*);void* user;} guard_export_charge;
static bool guardExportCharge(xbytesview bytes,void* user)
{guard_export_charge* q=user;if((q->stopped && q->stopped(q->user)) || bytes.Size>q->limit-q->bytes)return false;q->bytes+=bytes.Size;return true;}
const xvalue* xideLanguageInputGuardProbes(const xide_language_input_guard* guard)
{ return guard ? get(guard->resolution,"probes") : NULL; }
#ifdef XLS_COMPILER_XRT
xvalue* xideLanguageInputGuardExport(const xide_language_input_guard* guard,size_t budget,int (*stopped)(void*),void* user,xide_model_error* error)
{
 const size_t limit=XIDE_LSP_BODY_BYTES-1024u*1024u;if(!budget)budget=limit;
 if(budget>limit || !guard || !guard->nativeBackend || !guard->context || !xideLanguageInputGuardCurrent(guard) || (stopped && stopped(user))){fail(error,"No current explicit native input proof is available.");return NULL;}
 xvalue *out=xrtValueObject(),*context=xideAnalysisContextWrite(guard->context);guard_export_charge size={0,budget,stopped,user};
 xjsonwriteconfig config;xrtJsonWriteConfigInit(&config);config.MaxOutputBytes=budget;
 /* Preflight borrowed reports before cloning. The final envelope is charged
  * too; independent DOM ownership never exposes the producer's mutable values. */
 int okay=out && context && xrtJsonWrite(context,&config,guardExportCharge,&size) && xrtJsonWrite(guard->files,&config,guardExportCharge,&size) && xrtJsonWrite(guard->resolution,&config,guardExportCharge,&size);
 if(okay)okay=put(out,"schema",xrtValueInt(1));
 if(okay){okay=put(out,"context",context);context=NULL;}
 okay=okay && put(out,"files",xrtValueDeepClone(guard->files)) && put(out,"resolution",xrtValueDeepClone(guard->resolution));
 size.bytes=0;okay=okay && xrtJsonWrite(out,&config,guardExportCharge,&size) && xideLanguageInputGuardCurrent(guard) && !(stopped && stopped(user));
 xrtValueRelease(context);if(!okay){xrtValueRelease(out);out=NULL;fail(error,"Native input proof export was cancelled or exceeded encoding/allocation limits.");}return out;
}
#endif
int xideLanguageInputGuardSameContext(const xide_language_input_guard* left,const xide_language_input_guard* right)
{
 if(!left || !right) return 0;
#ifdef XLS_COMPILER_XRT
 return xlsFrontendContextsEqual(left->context,right->context);
#else
 return left->context==right->context || (left->context && right->context && xlsContextEqual(left->context,right->context));
#endif
}
const xls_context* xideLanguageInputGuardContext(const xide_language_input_guard* guard)
{
 return guard ? guard->context : NULL;
}
#include "services/language_proof_memo.inc"
#include "services/language_input_import.inc"
typedef struct guard_path { const xvalue* value; xide_path_key* native; } guard_path;
static int compareGuardPath(const void* a,const void* b)
{
 const guard_path *x=a,*y=b; int order=xidePathNativeKeyCompare(x->native,y->native);
 return order ? order : strcmp(string(x->value),string(y->value));
}
xvalue* xideLanguageInputGuardsPaths(const xide_language_input_guard* const* guards,size_t count,int (*stopped)(void*),void* user)
{
 if(count>64 || (count && !guards) || (stopped && stopped(user))) return NULL;
 size_t total=0,used=0;
 for(size_t g=0;g<count;++g) {
  if(!guards[g]) return NULL;
  size_t files=xrtValueCount(guards[g]->files),probes=xrtValueCount(get(guards[g]->resolution,"probes"));
  if(files>512 || probes>XLS_RESOLUTION_PROBES || files+probes>163840u-total) return NULL;
  total+=files+probes;
 }
 guard_path* paths=xrtCalloc(total+1,sizeof(*paths)); xvalue* out=NULL;
 if(!paths) return NULL;
 for(size_t g=0;g<count;++g) {
 const xvalue* lists[]={guards[g]->files,get(guards[g]->resolution,"probes")};
 size_t counts[]={xrtValueCount(lists[0]),xrtValueCount(lists[1])};
 for(size_t i=0;i<2;++i) for(size_t j=0;j<counts[i];++j) {
  if(used%16==0 && stopped && stopped(user)) goto done;
  const xvalue* value=get(xrtValueArrayGet(lists[i],j),"path");const char* path=string(value);
  xide_path_key* native=path ? xidePathNativeKey(path) : NULL;
  if(!native) goto done;
  paths[used++]=(guard_path){value,native};
 }
 }
 if(used) qsort(paths,used,sizeof(*paths),compareGuardPath);
 out=xrtValueArray();if(!out) goto done;
 for(size_t i=0;i<used;++i) {
  if((i%16==0 && stopped && stopped(user)) ||
     ((!i || xidePathNativeKeyCompare(paths[i-1].native,paths[i].native)) && !xrtValueArrayAppend(out,(xvalue*)paths[i].value))) {
   xrtValueRelease(out);out=NULL;goto done;
  }
 }
 if(stopped && stopped(user)) {xrtValueRelease(out);out=NULL;}
done:
 for(size_t i=0;i<used;++i) free(paths[i].native);
 xrtFree(paths);return out;
}
xvalue* xideLanguageInputGuardPaths(const xide_language_input_guard* guard,int (*stopped)(void*),void* user)
{ return guard ? xideLanguageInputGuardsPaths(&guard,1,stopped,user) : NULL; }
int xideLanguageInputGuardCurrent(const xide_language_input_guard* guard)
{ return guard && !xrtAtomic32Load(&guard->invalid,XMEMORY_ACQUIRE); }
void xideLanguageInputGuardInvalidate(xide_language_input_guard* guard)
{ if(guard) xrtAtomic32Store(&guard->invalid,1,XMEMORY_RELEASE); }
int xideLanguageInputGuardTouches(const xide_language_input_guard* guard,const char* path)
{
 if(!guard || !path) return 0;
 const xvalue* lists[]={guard->files,get(guard->resolution,"probes")};
 for(size_t i=0;i<2;++i) for(size_t j=0;j<xrtValueCount(lists[i]);++j) {
  const char* input=string(get(xrtValueArrayGet(lists[i],j),"path"));
  if(input && (!strcmp(input,path) || xidePathLexicalEqual(input,path))) return 1;
 }
 return 0;
}
static bool countGuardBytes(xbytesview data,void* user)
{ size_t* bytes=user; if(data.Size>SIZE_MAX-*bytes) return false; *bytes+=data.Size; return true; }
size_t xideLanguageInputGuardReportBytes(const xide_language_input_guard* guard)
{
 if(!guard) return SIZE_MAX;
 xjsonwriteconfig config; xrtJsonWriteConfigInit(&config); config.MaxOutputBytes=SIZE_MAX;
 size_t bytes=0;
 if(!xrtJsonWrite(guard->files,&config,countGuardBytes,&bytes) || !xrtJsonWrite(guard->resolution,&config,countGuardBytes,&bytes)) return SIZE_MAX;
 size_t contextBytes=guard->context ? xlsContextBytes(guard->context) : 0;
 if(contextBytes>SIZE_MAX-bytes) return SIZE_MAX;
 bytes+=contextBytes;
 return bytes;
}
static int validateGuard(xide_language_input_guard* guard,struct xide_language_proof_memo* memo,int (*stopped)(void*),void* user,const char** changedProbe,xide_model_error* error)
{
 xide_model_error ignored={0};if(!error)error=&ignored;
 if(changedProbe)*changedProbe=NULL;
 if(!guard || xrtAtomic32Load(&guard->invalid,XMEMORY_ACQUIRE)) return fail(error,"Checked diagnostic inputs are no longer current.");
 if(stopped && stopped(user)) return fail(error,"Input validation was cancelled.");
 /* Each validation owns its cancellation view. Reports remain read-only;
    consumers never mutate a producer check or share its worker lifetime. */
 xide_language_check view={0}; view.compiler=guard->compiler; view.directory=guard->directory;
#ifndef _WIN32
 xrtAtomic32Init(&view.cancel,0);
#endif
 view.packagePath=guard->packagePath; view.nativeSemantic=guard->nativeBackend;
 view.context=guard->context;
 view.guardFiles=guard->files; view.guardResolution=guard->resolution; view.guardToolchain=guard->toolchain;
 view.externalCancel=stopped; view.externalUser=user;view.proofMemo=memo;
 int okay=xideLanguageSnapshotGuardWithProbe(&view,changedProbe,error);
 if(stopped && stopped(user)) {
  if(changedProbe)*changedProbe=NULL;
  return fail(error,"Input validation was cancelled.");
 }
 if(!okay) xrtAtomic32Store(&guard->invalid,1,XMEMORY_RELEASE);
 return okay && !xrtAtomic32Load(&guard->invalid,XMEMORY_ACQUIRE);
}
int xideLanguageInputGuardValidate(xide_language_input_guard* guard,int (*stopped)(void*),void* user,xide_model_error* error)
{return validateGuard(guard,NULL,stopped,user,NULL,error);}
int xideLanguageInputGuardValidateWithProbe(xide_language_input_guard* guard,int (*stopped)(void*),void* user,const char** changedProbe,xide_model_error* error)
{return validateGuard(guard,NULL,stopped,user,changedProbe,error);}
int xideLanguageInputGuardsValidate(xide_language_input_guard* const* guards,size_t count,int (*stopped)(void*),void* user,xide_model_error* error)
{
 if(!guards || !count || count>65536 || (stopped && stopped(user)))return fail(error,"Invalid aggregate guard validation.");
 struct xide_language_proof_memo memo={0};int okay=proofMemoInit(&memo);
 for(size_t i=0;okay && i<count;++i)okay=validateGuard(guards[i],&memo,stopped,user,NULL,error);
 proofMemoUnit(&memo);return okay && !(stopped && stopped(user));
}
int xideLanguageInputGuardsValidateOwned(xide_language_input_guard* const* guards,size_t count,const xvalue* const* reports,size_t known,int (*stopped)(void*),void* user,xide_model_error* error)
{
 if(!guards||!count||count>65536||known>65536||(known&&!reports)||(stopped&&stopped(user)))return fail(error,"Invalid owned source validation.");
 struct xide_language_proof_memo memo={0};int okay=proofMemoInit(&memo);guard_export_charge size={0,XIDE_LSP_BODY_BYTES-1024u*1024u,stopped,user};xjsonwriteconfig json;xrtJsonWriteConfigInit(&json);json.MaxOutputBytes=size.limit;
 for(size_t i=0;okay&&i<known;++i)okay=xrtJsonWrite(reports[i],&json,guardExportCharge,&size)&&proofMemoSeed(&memo,reports[i],error);
 for(size_t i=0;okay&&i<count;++i)okay=validateGuard(guards[i],&memo,stopped,user,NULL,error);
 proofMemoUnit(&memo);return okay&&!(stopped&&stopped(user));
}
int xideLanguageCheckWorkerFinished(xide_language_check* q)
{
#ifdef XLS_COMPILER_XRT
 if(q && q->adapterTask)return xrtFutureWaitFor(q->adapterTask,0)==XWAIT_OK;
#endif
#ifdef _WIN32
 return !q || !q->worker || WaitForSingleObject(q->worker,0)==WAIT_OBJECT_0;
#else
 if(!q || !q->worker)return 1;
 xideCheckLock(&q->lock);
 int retired=q->workerRetired;
 xideCheckUnlock(&q->lock);
 return retired;
#endif
}
#ifdef _WIN32
void* xideLanguageCheckWorkerSignal(xide_language_check* q) { return q ? q->worker : NULL; }
#else
void xideLanguageCheckWakeOnRetirement(xide_language_check* q,xevent* event)
{
 if(!q || !event)return;
#ifdef XLS_COMPILER_XRT
 if(q->adapterTask)return;
#endif
 xideCheckLock(&q->lock);
 if(!q->worker || q->workerRetired)xrtEventSet(event);
 else q->retirementEvent=event;
 xideCheckUnlock(&q->lock);
}
#endif
static const xvalue* reportedPath(const xvalue* items,const char* path)
{
 /* Most compiler paths have identical spelling: avoid preparing platform keys
    for every unrelated input. Alias fallback preserves existing path rules. */
 for(size_t i=0;i<xrtValueCount(items);++i) { const xvalue* item=xrtValueArrayGet(items,i); const char* name=string(get(item,"path")); if(name && !strcmp(name,path)) return item; }
 for(size_t i=0;i<xrtValueCount(items);++i) { const xvalue* item=xrtValueArrayGet(items,i); const char* name=string(get(item,"path")); if(name && xidePathLexicalEqual(name,path)) return item; }
 return NULL;
}
static xvalue* definitionProof(xide_language_check* q,const char* uri)
{
 char* path=uri ? xideLspUriToPath(uri,NULL) : NULL;
 const xvalue *files=q->guardFiles,*documents=get(q->result,"documents");
#ifdef XLS_COMPILER_XRT
 if(q->headerDocuments){files=q->headerFiles;documents=q->headerDocuments;}
#endif
 const xvalue* actual=path ? reportedPath(files,path) : NULL;
 const xvalue* group=actual ? reportedPath(documents,path) : NULL; free(path);
 if(!group) return NULL;
 const char* fields[]={"path","origin","version","normalizedSize","normalizedSha256","input"};
 xvalue *out=xrtValueObject(),*document=xrtValueObject(); int okay=out && document && put(out,"schema",xrtValueInt(1));
 for(size_t i=0;okay && i<sizeof(fields)/sizeof(*fields);++i) { const xvalue* value=get(group,fields[i]); if(value) okay=put(document,fields[i],xrtValueDeepClone(value)); }
 if(okay) { okay=put(out,"document",document); document=NULL; }
 xrtValueRelease(document); if(!okay) { xrtValueRelease(out); out=NULL; } return out;
}
#ifdef XLS_COMPILER_XRT
#include "services/language_imports.inc"
#endif
static int implementationProofs(xide_language_check* q,xvalue* locations)
{
 size_t count=xrtValueCount(locations);
 xmap cache={0};
 int indexed=count>1 && xrtMapInit(&cache,sizeof(xvalue*)),okay=1;
 for(size_t i=0;okay && i<count;++i){
  xvalue* location=xrtValueArrayGet(locations,i);
  const char* uri=string(get(location,"uri"));
  if(!uri){okay=0;break;}
  xbytesview key={(const unsigned char*)uri,strlen(uri)};
  xvalue** found=indexed ? xrtMapGet(&cache,key) : NULL;
  if(found){okay=xrtValueObjectSet(location,sv("xlang"),*found);continue;}

  xvalue* proof=definitionProof(q,uri);
  okay=proof && xrtValueObjectSet(location,sv("xlang"),proof);
  /* The result array owns these immutable proof objects until this map is
   * destroyed. Failed cache admission only repeats the guarded lookup. */
  if(okay && indexed)xrtMapSet(&cache,key,&proof);
  xrtValueRelease(proof);
 }
 if(indexed)xrtMapUnit(&cache);
 return okay;
}
/* Called only under q->lock after the current envelope/guard checks. The
 * original constructor still owns all converted ranges and binding rules. */
static xide_semantic_definitions* navigation(xide_language_check* q)
{
#ifdef XLS_COMPILER_XRT
 if(!q->definitions && q->deferredNavigation && !q->navigationState){
  xide_model_error error={0};
  q->definitions=xideSemanticNavigationResolve(q->deferredNavigation,xlsWorkerProjectionStore(q->semanticActor),&q->navigationProjection,&q->navigationWork,&error);
  if(q->definitions){xideSemanticNavigationDestroy(q->deferredNavigation);q->deferredNavigation=NULL;}
 }
#endif
 return q->definitions;
}
enum definition_query {SOURCE_DEFINITION,TYPE_DEFINITION,IMPLEMENTATIONS};
static xvalue* definition(xide_language_check* q,const char* path,int version,int line,int character,int proof,enum definition_query query)
{
 if(!q || !path) return NULL;
 xideCheckLock(&q->lock); int match=0;
 for(size_t i=0;i<q->snapshotCount;++i) if(xidePathLexicalEqual(path,q->snapshots[i].path) && version==q->snapshots[i].version) match=1;
 xvalue* out=NULL;
 if(match && q->state==XIDE_CHECK_READY && !cancelled(q) && q->guardState==XIDE_GUARD_RUNNING){
#ifdef XLS_COMPILER_XRT
  if(query==IMPLEMENTATIONS){
   if(!q->definitions && xideSemanticNavigationPointsReady(q->deferredNavigation))
    out=xideSemanticNavigationPointImplementations(q->deferredNavigation,path,line,character);
   else if(q->tokenCheck && navigation(q))
    out=xideSemanticImplementations(q->definitions,q->tokenCheck,path,line,character);
  }else if(query==TYPE_DEFINITION){
   if(!q->definitions && xideSemanticNavigationPointsReady(q->deferredNavigation))
    out=xideSemanticNavigationPointTypeDefinition(q->deferredNavigation,path,line,character);
   else if(q->tokenCheck && navigation(q))
    out=xideSemanticTypeDefinition(q->definitions,xlsSemanticCheckTypedIndex(q->tokenCheck),path,line,character);
  }
  else if(!q->definitions && xideSemanticNavigationPointsReady(q->deferredNavigation))out=xideSemanticNavigationPointDefinition(q->deferredNavigation,path,line,character);
  else
#endif
  if(navigation(q))out=xideSemanticDefinition(q->definitions,path,line,character);
 }
 if(proof && out && xrtValueType(out)!=XVALUE_NULL){
  int okay=query==IMPLEMENTATIONS ? implementationProofs(q,out) :
   put(out,"xlang",definitionProof(q,string(get(out,"uri"))));
  if(!okay){xrtValueRelease(out);out=NULL;}
 }
 xideCheckUnlock(&q->lock); return out;
}
xvalue* xideLanguageCheckDefinition(xide_language_check* q,const char* path,int version,int line,int character)
{ return definition(q,path,version,line,character,0,SOURCE_DEFINITION); }
xvalue* xideLanguageCheckDefinitionWithProof(xide_language_check* q,const char* path,int version,int line,int character)
{ return definition(q,path,version,line,character,1,SOURCE_DEFINITION); }
#ifdef XLS_COMPILER_XRT
xvalue* xideLanguageCheckTypeDefinition(xide_language_check* q,const char* path,int version,int line,int character,int proof)
{ return definition(q,path,version,line,character,proof,TYPE_DEFINITION); }
xvalue* xideLanguageCheckImplementations(xide_language_check* q,const char* path,int version,int line,int character,int proof)
{ return definition(q,path,version,line,character,proof,IMPLEMENTATIONS); }
#endif
xvalue* xideLanguageCheckHover(xide_language_check* q,const char* path,int version,int line,int character)
{
 if(!q || !path) return NULL;
 xideCheckLock(&q->lock); int match=0;
 for(size_t i=0;i<q->snapshotCount;++i) if(xidePathLexicalEqual(path,q->snapshots[i].path) && version==q->snapshots[i].version) match=1;
 xvalue* out=NULL;
 if(match && q->state==XIDE_CHECK_READY && !cancelled(q) && q->guardState==XIDE_GUARD_RUNNING){
#ifdef XLS_COMPILER_XRT
  if(!q->definitions && xideSemanticNavigationPointsReady(q->deferredNavigation))out=xideSemanticNavigationPointHover(q->deferredNavigation,path,line,character);
  else
#endif
  if(navigation(q))out=xideSemanticHover(q->definitions,path,line,character);
 }
 xideCheckUnlock(&q->lock); return out;
}
xvalue* xideLanguageCheckDocumentSymbolsForClient(xide_language_check* q,const char* path,int version,const char* uri)
{
 if(!q || !path) return NULL;
 xideCheckLock(&q->lock); int match=0;
 for(size_t i=0;i<q->snapshotCount;++i) if(xidePathLexicalEqual(path,q->snapshots[i].path) && version==q->snapshots[i].version) match=1;
 xvalue* out=match && q->state==XIDE_CHECK_READY && !cancelled(q) && q->guardState==XIDE_GUARD_RUNNING && q->symbols ? xideSemanticSymbolsDocument(q->symbols,path,uri) : NULL;
 xideCheckUnlock(&q->lock); return out;
}
xvalue* xideLanguageCheckDocumentSymbols(xide_language_check* q,const char* path,int version)
{return xideLanguageCheckDocumentSymbolsForClient(q,path,version,NULL);}
xvalue* xideLanguageCheckDocumentHighlights(xide_language_check* q,const char* path,int version,int line,int character)
{
 if(!q || !path) return NULL;
 xideCheckLock(&q->lock); int match=0;
 for(size_t i=0;i<q->snapshotCount;++i) if(xidePathLexicalEqual(path,q->snapshots[i].path) && version==q->snapshots[i].version) match=1;
 xvalue* out=match && q->state==XIDE_CHECK_READY && !cancelled(q) && q->guardState==XIDE_GUARD_RUNNING && navigation(q) ? xideSemanticDocumentHighlights(q->definitions,path,line,character) : NULL;
 xideCheckUnlock(&q->lock); return out;
}
void xideLanguageCheckCancel(xide_language_check* q) { if(q) {
#ifdef _WIN32
 InterlockedExchange(&q->cancel,1);
#else
 xrtAtomic32Store(&q->cancel,1,XMEMORY_RELEASE);
#endif
#ifdef XLS_COMPILER_XRT
 /* Do not wait for the helper thread to be scheduled before cancelling work
    queued on a shared actor. Unbinding uses the same lock before destruction. */
 xideCheckLock(&q->lock);xlsQueryCancel(q->activeNativeQuery);xideCheckUnlock(&q->lock);
#endif
 if(q->stopEvent) xideCheckEventSet(q->stopEvent);
} }
void xideLanguageCheckDestroy(xide_language_check* q)
{
 if(!q) return;
 xideLanguageCheckCancel(q);
#ifdef XLS_COMPILER_XRT
 if(q->adapterTask){
  xrtFutureWait(q->adapterTask);
  if(q->adapterWatchLinked)xrtFutureWatchRemove(q->adapterTask,&q->adapterWatch);
  xrtFutureDestroy(q->adapterTask);
 }
#endif
#ifdef _WIN32
 if(q->worker) { WaitForSingleObject(q->worker,INFINITE); CloseHandle(q->worker); }
#else
 if(q->worker) {
  if(!xideLanguageCheckWorkerFinished(q))xrtThreadWait(q->worker);
  xrtThreadDestroy(q->worker);
 }
#endif
 for(size_t i=0;i<q->snapshotCount;++i) {
  free((char*)q->snapshots[i].path);
#ifdef XLS_COMPILER_XRT
  free(q->snapshotKeys[i]);
  if(q->snapshotTexts[i]) xlsTextRelease(q->snapshotTexts[i]); else
#endif
  free((char*)q->snapshots[i].text);
 }
#ifdef XLS_COMPILER_XRT
 free(q->semanticTarget);free(q->referencePath);
 xideSemanticReferenceShardRelease(q->referenceShard);xideSemanticReferenceKeyRelease(q->referenceKey);
 xideSemanticReferenceGraphRelease(q->referenceGraph);
 xideSemanticCallGraphRelease(q->callGraph);
 xideSemanticTypeGraphRelease(q->typeGraph);
 xideRenameTargetRelease(q->renameTarget);
#endif
 free(q->snapshots);
#ifdef _WIN32
 if(q->stopEvent) CloseHandle(q->stopEvent);
#else
 xrtEventDestroy(q->stopEvent);
#endif
 xrtValueRelease(q->guardFiles); xrtValueRelease(q->guardResolution);
 xideSemanticSymbolsDestroy(q->symbols);
#ifdef XLS_COMPILER_XRT
 xideSemanticDefinitionsReleaseTyped(q->definitions,q->navigationProjection);
 xideSemanticNavigationDestroy(q->deferredNavigation);
 xideSemanticNavigationDestroy(q->symbolNavigation);
 xlsSemanticCheckDestroy(q->tokenCheck);
 xlsModuleGraphRelease(q->errorImports);
 xrtValueRelease(q->headerFiles);xrtValueRelease(q->headerResolution);xrtValueRelease(q->headerDocuments);
#ifdef _WIN32
 if(q->navigationEvent)CloseHandle(q->navigationEvent);
#endif
#else
 xideSemanticDefinitionsDestroy(q->definitions);
#endif
 xlsContextRelease(q->context);free(q->queryPath); free(q->packagePath); free(q->compiler); free(q->directory); free(q->path); free(q->text); xrtValueRelease(q->result); xideCheckLockDestroy(&q->lock); free(q);
}

static xide_language_check* createSnapshots(xide_toolchains* cache,const char* compiler,const char* directory,const char* entry,const xide_language_snapshot* documents,size_t count,const char* queryPath,int line,int character,int diskEntry,xide_model_error* e)
{
 if(!cache || !compiler || !directory || !entry || (count && !documents) || (!diskEntry && !count) || count>64 || !xidePathHasExtension(entry,".xl")) { fail(e,"全文快照检查需要命名的 .xl 入口和至多 64 份文档。"); return NULL; }
 xide_language_check* q=newCheck(); if(!q) return NULL;
 q->cache=cache; q->compiler=xidePathResolveLexical(NULL,compiler); q->directory=xidePathResolveLexical(NULL,directory); q->path=xidePathResolveLexical(q->directory,entry); q->snapshots=calloc(count ? count : 1,sizeof(*q->snapshots));
 size_t bytes=0; int found=0;
 if(!q->compiler || !q->directory || !q->path || !q->snapshots) goto invalid;
 for(size_t i=0;i<count;++i) {
  const xide_language_snapshot* d=&documents[i]; size_t n=d->text ? strlen(d->text) : TEXT_LIMIT+1u;
  if(!d->path || !xidePathHasExtension(d->path,".xl") || n>TEXT_LIMIT || n>32u*1024u*1024u-bytes || (n && !xidePlatformUtf8(d->text,n))) goto invalid;
  char *path=xidePathResolveLexical(q->directory,d->path),*text=copy(d->text); if(!path || !text) { free(path); free(text); goto invalid; }
  for(size_t j=0;j<i;++j) if(xidePathLexicalEqual(path,q->snapshots[j].path) || xidePathEqual(path,q->snapshots[j].path)) { free(path); free(text); goto invalid; }
  q->snapshots[q->snapshotCount++]=(xide_language_snapshot){path,text,d->version}; bytes+=n;
  if(xidePathLexicalEqual(path,q->path)) { q->version=d->version; found=1; }
 }
 if(!found && !diskEntry) goto invalid;
 if(queryPath) {
  q->queryPath=xidePathResolveLexical(q->directory,queryPath); found=0;
  if(!q->queryPath) goto invalid;
  for(size_t i=0;i<count;++i) if(xidePathLexicalEqual(q->queryPath,q->snapshots[i].path)) {
   const char* text=q->snapshots[i].text; int offset=0,bom=strlen(text)>=3 && !memcmp(text,"\xef\xbb\xbf",3) ? 3 : 0;
   if(!xideLspPositionToOffset(text,line,character,&offset) || offset<bom) goto invalid;
   q->queryOffset=offset-bom; q->queryVersion=q->snapshots[i].version; found=1;
  }
  if(!found) goto invalid;
 }
 return q;
invalid:
 xideLanguageCheckDestroy(q); fail(e,"无法创建全文快照检查：正文、路径别名、入口或容量无效。"); return NULL;
}

static xide_language_check* startSnapshots(xide_toolchains* cache,const char* compiler,const char* directory,const char* entry,const xide_language_snapshot* documents,size_t count,const char* queryPath,int line,int character,const xide_language_completion_options* options,xide_model_error* e)
{
#ifndef XLS_COMPILER_XRT
 if(options && options->nativeBackend) { fail(e,"Native semantic analysis requires the standalone compiler-XRT host."); return NULL; }
#endif
 xide_language_check* q=createSnapshots(cache,compiler,directory,entry,documents,count,queryPath,line,character,0,e);
 if(!q) return NULL;
 if(options) { q->nativeSemantic=options->nativeBackend; q->wake=options->wake; q->wakeUser=options->user; q->completionWireFlags=options->completionWireFlags; }
 startCheckWorker(q,1,q->nativeSemantic);
 if(q->worker) return q;
 xideLanguageCheckDestroy(q); fail(e,"Cannot start copied snapshot worker."); return NULL;
}

xide_language_check* xideLanguageCheckStartSnapshots(xide_toolchains* cache,const char* compiler,const char* directory,const char* entry,const xide_language_snapshot* documents,size_t count,xide_model_error* e)
{ return xideLanguageCheckStartSnapshotsEx(cache,compiler,directory,entry,documents,count,NULL,e); }
xide_language_check* xideLanguageCheckStartSnapshotsEx(xide_toolchains* cache,const char* compiler,const char* directory,const char* entry,const xide_language_snapshot* documents,size_t count,const xide_language_analysis_options* options,xide_model_error* e)
{ return startSnapshots(cache,compiler,directory,entry,documents,count,NULL,0,0,options,e); }
xide_language_check* xideLanguageCheckStartCompletionSnapshots(xide_toolchains* cache,const char* compiler,const char* directory,const char* entry,const xide_language_snapshot* documents,size_t count,const char* queryPath,int line,int character,xide_model_error* e)
{ return xideLanguageCheckStartCompletionSnapshotsEx(cache,compiler,directory,entry,documents,count,queryPath,line,character,NULL,e); }
xide_language_check* xideLanguageCheckStartCompletionSnapshotsEx(xide_toolchains* cache,const char* compiler,const char* directory,const char* entry,const xide_language_snapshot* documents,size_t count,const char* queryPath,int line,int character,const xide_language_completion_options* options,xide_model_error* e)
{ if(!queryPath) { fail(e,"补全查询需要打开文档路径。"); return NULL; } return startSnapshots(cache,compiler,directory,entry,documents,count,queryPath,line,character,options,e); }

#ifdef XLS_COMPILER_XRT
static int retainedLabel(const char* s)
{ size_t n=s ? strlen(s) : 0; return n && n<=262144 && xrtUtf8Valid((xstrview){s,n},NULL); }
enum retained_capture {RETAIN_CHECK,RETAIN_REFERENCES,RETAIN_DECLARATIONS,RETAIN_CACHED_DECLARATIONS,RETAIN_FAMILIES,RETAIN_RENAME,RETAIN_WORKSPACE_DIAGNOSTICS,RETAIN_CALL_GRAPH,RETAIN_TYPE_GRAPH};
static xide_language_check* startRetained(xls_context* context,int configured,int signatureMode,unsigned signatureFlags,enum retained_capture captureMode,const char* keyPath,xide_toolchains* cache,const char* compiler,
 const char* directory,xls_worker* actor,const xls_analysis_document* documents,size_t count,
 const char* target,const char* queryPath,int line,int character,
 const xide_language_analysis_options* options,xtaskpool* adapters,xide_model_error* e)
{
 int declarations=captureMode==RETAIN_DECLARATIONS || captureMode==RETAIN_CACHED_DECLARATIONS;
 int closedCapture=configured && actor && !target && !queryPath &&
  (((captureMode==RETAIN_REFERENCES || captureMode==RETAIN_CALL_GRAPH || captureMode==RETAIN_TYPE_GRAPH)&&(!keyPath||(retainedLabel(keyPath)&&xrtPathIsAbs(keyPath)&&xidePathHasExtension(keyPath,".xl")&&line>=0&&character>=0))) ||
   ((captureMode==RETAIN_FAMILIES || captureMode==RETAIN_WORKSPACE_DIAGNOSTICS)&&!keyPath));
 if((configured && !context) || !cache || !compiler || !directory || (count && !documents) || count>64 ||
    (!declarations && !closedCapture && (!documents || !count || !retainedLabel(target))) || (declarations && (!configured || target || queryPath)) ||
    (!queryPath && !actor) || (queryPath && (line<0 || character<0)) || (options && !options->nativeBackend)) {
  fail(e,"Invalid retained native analysis request."); return NULL;
 }
 xide_language_check* q=newCheck(); if(!q) return NULL;
 xide_path_key* pathKeys[64]={0}; xide_path_key *entryKey=NULL,*cursorKey=NULL;
 const char* contextEntry=context ? xlsContextSpec(context)->entry : NULL;
 q->cache=cache; q->nativeSemantic=q->retainedSnapshots=1; q->semanticActor=actor;
 q->context=xlsContextRetain(context);q->configuredEntry=configured;q->cachedCheck=captureMode==RETAIN_CACHED_DECLARATIONS;
 q->signatureMode=signatureMode;q->signatureFlags=signatureFlags;
 q->renameMode=captureMode==RETAIN_RENAME;
 q->workspaceDiagnosticMode=captureMode==RETAIN_WORKSPACE_DIAGNOSTICS;
 q->callGraphMode=captureMode==RETAIN_CALL_GRAPH;
 q->typeGraphMode=captureMode==RETAIN_TYPE_GRAPH;
 q->referenceMode=captureMode==RETAIN_REFERENCES || captureMode==RETAIN_FAMILIES || q->renameMode || q->callGraphMode || q->typeGraphMode;q->familyMode=captureMode==RETAIN_FAMILIES || q->renameMode;q->declarationMode=declarations;q->referenceLine=line;q->referenceCharacter=character;
 if(keyPath){q->referencePath=copy(keyPath);if(!q->referencePath)goto invalid;}
 q->compiler=xidePathResolveLexical(NULL,compiler); q->directory=xidePathResolveLexical(NULL,directory);
 q->semanticTarget=configured ? NULL : copy(target);q->path=configured ? copy(contextEntry) : NULL;
 q->snapshots=calloc(count ? count : 1,sizeof(*q->snapshots)); q->captureThread=xrtThreadCurrentId();
 if(!q->compiler || !q->directory || (!configured && !q->semanticTarget) || (configured && !q->path) || !q->snapshots) goto invalid;
 if(context && count && !(entryKey=xidePathLexicalKey(contextEntry))) goto invalid;
 size_t bytes=0;int foundTarget=declarations || closedCapture;
 for(size_t i=0;i<count;++i) {
  const xls_analysis_document* d=&documents[i]; size_t n=xlsTextSize(d->text);
  if(!d->text || !retainedLabel(d->key) || !retainedLabel(d->path) || !xrtPathIsAbs(d->path) ||
     !xidePathHasExtension(d->path,".xl") || d->revision>UINT32_MAX || n>TEXT_LIMIT || n>32u*1024u*1024u-bytes) goto invalid;
  char *path=xidePathResolveLexical(q->directory,d->path),*key=copy(d->key);
  /* Normalize once, with the same ordinal rules used by LexicalEqual. */
  if(!path || !key || !(pathKeys[i]=xidePathLexicalKey(path))) { free(path); free(key); goto invalid; }
  /* Host paths use '/', while native callers may have canonical XRT '\\'
     paths. Verify lexical identity, then keep the context's exact entry
     spelling for the core's immutable batch/context equality contract. */
  int isEntry=context && xidePathNativeKeyCompare(pathKeys[i],entryKey)==0;
  if(context && (configured ? isEntry : !strcmp(key,target))) {
   if(!isEntry) { free(path); free(key); goto invalid; }
   free(path);path=copy(contextEntry);if(!path) {free(key);goto invalid;}
   if(configured) {if(q->semanticTarget) {free(path);free(key);goto invalid;}q->semanticTarget=copy(key);if(!q->semanticTarget) {free(path);free(key);goto invalid;}}
  }
  for(size_t j=0;j<i;++j) if(!xidePathNativeKeyCompare(pathKeys[i],pathKeys[j]) || !strcmp(key,q->snapshotKeys[j])) { free(path); free(key); goto invalid; }
  q->snapshotKeys[i]=key; q->snapshotTexts[i]=xlsTextRetain(d->text); q->snapshotIdentities[i]=d->identity;
  q->snapshots[q->snapshotCount++]=(xide_language_snapshot){path,xlsTextData(d->text),(int)((int64_t)d->revision+INT_MIN)};
  bytes+=n;
  if(target && !strcmp(key,target)) { if(!configured) q->path=copy(path);q->version=q->snapshots[i].version;foundTarget=1;if(!q->path) goto invalid; }
 }
 if(!q->path || !foundTarget) goto invalid;
 if(!xlsFrontendContextValid(context,q->path,e ? e->message : NULL,e ? sizeof(e->message) : 0)) {
  if(e) e->code=XIDE_MODEL_INVALID;
  goto done;
 }
 if(context && !xidePathLexicalEqual(q->directory,xlsContextSpec(context)->directory)) {
  fail(e,"Host build directory does not match the immutable native context."); goto done;
 }
 if(queryPath) {
  q->queryPath=xidePathResolveLexical(q->directory,queryPath); int found=0;
  if(!q->queryPath || !(cursorKey=xidePathLexicalKey(q->queryPath))) goto invalid;
  for(size_t i=0;i<count;++i) if(!xidePathNativeKeyCompare(cursorKey,pathKeys[i])) {
   size_t offset=0,bom=xlsTextSize(q->snapshotTexts[i])>=3 && !memcmp(q->snapshots[i].text,"\xef\xbb\xbf",3) ? 3 : 0;
   if(!xlsTextOffset(q->snapshotTexts[i],(xls_position){(size_t)line,(size_t)character},&offset) || offset<bom) goto invalid;
   q->queryOffset=(int)(offset-bom); q->queryVersion=q->snapshots[i].version; found=1;
  }
  if(!found) goto invalid;
 }
 if(options) { q->wake=options->wake; q->wakeUser=options->user; q->completionWireFlags=options->completionWireFlags; }
 startSnapshotAdapter(q,adapters);
 if(q->worker || q->adapterTask) goto done;
invalid:
 fail(e,"Cannot capture retained native analysis inputs.");
done:
 for(size_t i=0;i<count;++i)free(pathKeys[i]);
 free(entryKey);free(cursorKey);
 if(q->worker || q->adapterTask) return q;
 xideLanguageCheckDestroy(q);return NULL;
}
xide_language_check* xideLanguageCheckStartPooledSnapshot(xls_context* context,int configured,
 xide_toolchains* cache,const char* compiler,const char* directory,xls_worker* actor,
 const xls_analysis_document* documents,size_t count,const char* trigger,
 const xide_language_analysis_options* options,xtaskpool* adapters,xide_model_error* error)
{
 if(configured && context)directory=xlsContextSpec(context)->directory;
 return startRetained(context,configured,0,0,RETAIN_CHECK,NULL,cache,compiler,directory,
                      actor,documents,count,trigger,NULL,0,0,options,adapters,error);
}
xide_language_check* xideLanguageCheckStartPooledCompletion(xls_context* context,int configured,
 xide_toolchains* cache,const char* compiler,const char* directory,xls_worker* actor,
 const xls_analysis_document* documents,size_t count,const char* trigger,
 const char* queryPath,int line,int character,const xide_language_analysis_options* options,
 xtaskpool* adapter,xide_model_error* error)
{
 if(!queryPath || !actor){fail(error,"Invalid completion query.");return NULL;}
 if(configured && context)directory=xlsContextSpec(context)->directory;
 return startRetained(context,configured,0,0,RETAIN_CHECK,NULL,cache,compiler,directory,
                      actor,documents,count,trigger,queryPath,line,character,options,adapter,error);
}
xide_language_check* xideLanguageCheckStartRetainedInContext(xls_context* context,xide_toolchains* cache,const char* compiler,
 const char* directory,xls_worker* actor,const xls_analysis_document* documents,size_t count,
 const char* target,const char* queryPath,int line,int character,
 const xide_language_analysis_options* options,xide_model_error* error)
{ return startRetained(context,0,0,0,0,NULL,cache,compiler,directory,actor,documents,count,target,queryPath,line,character,options,NULL,error); }
xide_language_check* xideLanguageCheckStartConfigured(xls_context* context,xide_toolchains* cache,const char* compiler,
 xls_worker* actor,const xls_analysis_document* documents,size_t count,const char* target,const char* queryPath,int line,int character,
 const xide_language_analysis_options* options,xide_model_error* error)
{ return startRetained(context,1,0,0,0,NULL,cache,compiler,context ? xlsContextSpec(context)->directory : NULL,actor,documents,count,target,queryPath,line,character,options,NULL,error); }
xide_language_check* xideLanguageCheckStartPooledSignature(xls_context* context,int configured,
 xide_toolchains* cache,const char* compiler,const char* directory,xls_worker* actor,
 const xls_analysis_document* documents,size_t count,const char* trigger,
 const char* queryPath,int line,int character,unsigned flags,
 const xide_language_analysis_options* options,xtaskpool* adapter,xide_model_error* error)
{
 if(!queryPath || !actor || (flags&~3u)){fail(error,"Invalid signature query mode/options.");return NULL;}
 return startRetained(context,configured,1,flags,RETAIN_CHECK,NULL,cache,compiler,directory,actor,documents,count,trigger,queryPath,line,character,options,adapter,error);
}
xide_language_check* xideLanguageCheckStartSignature(xls_context* context,int configured,
 xide_toolchains* cache,const char* compiler,const char* directory,xls_worker* actor,
 const xls_analysis_document* documents,size_t count,const char* trigger,
 const char* queryPath,int line,int character,unsigned flags,
 const xide_language_analysis_options* options,xide_model_error* error)
{
 return xideLanguageCheckStartPooledSignature(context,configured,cache,compiler,directory,actor,documents,count,
                                             trigger,queryPath,line,character,flags,options,NULL,error);
}
xide_language_check* xideLanguageCheckStartReferenceCapture(xls_context* context,
 xide_toolchains* cache,const char* compiler,xls_worker* actor,
 const xls_analysis_document* documents,size_t count,const char* trigger,
 const char* keyPath,int line,int character,const xide_language_analysis_options* options,xide_model_error* error)
{ return startRetained(context,1,0,0,RETAIN_REFERENCES,keyPath,cache,compiler,context ? xlsContextSpec(context)->directory : NULL,actor,documents,count,trigger,NULL,line,character,options,NULL,error); }
xide_language_check* xideLanguageCheckStartFamilyCapture(xls_context* context,
 xide_toolchains* cache,const char* compiler,xls_worker* actor,
 const xls_analysis_document* documents,size_t count,const char* trigger,
 const char* keyPath,int line,int character,const xide_language_analysis_options* options,xide_model_error* error)
{return startRetained(context,1,0,0,RETAIN_FAMILIES,keyPath,cache,compiler,context ? xlsContextSpec(context)->directory : NULL,actor,documents,count,trigger,NULL,line,character,options,NULL,error);}
xide_language_check* xideLanguageCheckStartRenameCapture(xls_context* context,
 xide_toolchains* cache,const char* compiler,xls_worker* actor,
 const xls_analysis_document* documents,size_t count,const char* trigger,
 const char* path,int line,int character,const xide_language_analysis_options* options,xide_model_error* error)
{
 if(!path || !*path || line<0 || character<0){fail(error,"Invalid native rename cursor.");return NULL;}
 return startRetained(context,1,0,0,RETAIN_RENAME,path,cache,compiler,context ? xlsContextSpec(context)->directory : NULL,actor,documents,count,trigger,NULL,line,character,options,NULL,error);
}
int xideLanguageCheckCaptureRenameTarget(xide_language_check* q,xide_rename_target** target)
{
 if(target)*target=NULL;
 if(!q || !target)return 0;
 xideCheckLock(&q->lock);
 int okay=q->renameMode && q->state==XIDE_CHECK_READY && q->guardState==XIDE_GUARD_RUNNING && !cancelled(q) && q->renameTarget;
 if(okay)*target=xideRenameTargetRetain(q->renameTarget);
 xideCheckUnlock(&q->lock);return okay;
}
int xideLanguageCheckCaptureReferenceGraph(xide_language_check* q,xide_reference_graph** graph)
{
 if(graph)*graph=NULL;
 if(!q || !graph)return 0;
 xideCheckLock(&q->lock);int okay=q->familyMode && q->referenceMode && q->state==XIDE_CHECK_READY && q->guardState==XIDE_GUARD_RUNNING && !cancelled(q) && q->referenceGraph;
 if(okay)*graph=xideSemanticReferenceGraphRetain(q->referenceGraph);
 xideCheckUnlock(&q->lock);return okay;
}
xide_language_check* xideLanguageCheckStartCallCapture(xls_context* context,xide_toolchains* cache,const char* compiler,
 xls_worker* actor,const xls_analysis_document* documents,size_t count,const char* trigger,
 const char* path,int line,int character,const xide_language_analysis_options* options,xide_model_error* error)
{
 if(path && (!retainedLabel(path) || !xrtPathIsAbs(path) || !xidePathHasExtension(path,".xl") || line<0 || character<0)){
  fail(error,"Invalid native call hierarchy cursor.");return NULL;
 }
 return startRetained(context,1,0,0,RETAIN_CALL_GRAPH,path,cache,compiler,context?xlsContextSpec(context)->directory:NULL,
                      actor,documents,count,trigger,NULL,line,character,options,NULL,error);
}
int xideLanguageCheckCaptureCallGraph(xide_language_check* q,xide_call_graph** graph)
{
 if(graph)*graph=NULL;
 if(!q || !graph)return 0;
 xideCheckLock(&q->lock);
 int okay=q->callGraphMode && q->state==XIDE_CHECK_READY && q->guardState==XIDE_GUARD_RUNNING && !cancelled(q) && q->callGraph;
 if(okay)*graph=xideSemanticCallGraphRetain(q->callGraph);
 xideCheckUnlock(&q->lock);return okay;
}
xide_language_check* xideLanguageCheckStartTypeCapture(xls_context* context,xide_toolchains* cache,const char* compiler,
 xls_worker* actor,const xls_analysis_document* documents,size_t count,const char* trigger,
 const char* path,int line,int character,const xide_language_analysis_options* options,xide_model_error* error)
{
 if(path && (!retainedLabel(path) || !xrtPathIsAbs(path) || !xidePathHasExtension(path,".xl") || line<0 || character<0)){
  fail(error,"Invalid native type hierarchy cursor.");return NULL;
 }
 return startRetained(context,1,0,0,RETAIN_TYPE_GRAPH,path,cache,compiler,context?xlsContextSpec(context)->directory:NULL,
                      actor,documents,count,trigger,NULL,line,character,options,NULL,error);
}
int xideLanguageCheckCaptureTypeGraph(xide_language_check* q,xide_type_graph** graph,size_t* item,int* positionValid)
{
 if(graph)*graph=NULL;
 if(item)*item=SIZE_MAX;
 if(positionValid)*positionValid=0;
 if(!q || !graph || !item || !positionValid)return 0;
 xideCheckLock(&q->lock);
 int okay=q->typeGraphMode && q->state==XIDE_CHECK_READY && q->guardState==XIDE_GUARD_RUNNING && !cancelled(q) && q->typeGraph;
 if(okay){*graph=xideSemanticTypeGraphRetain(q->typeGraph);*item=q->typeItem;*positionValid=q->typePositionValid;}
 xideCheckUnlock(&q->lock);
 return okay;
}
int xideLanguageCheckCaptureReferences(xide_language_check* q,xide_reference_shard** shard,xide_reference_key** key)
{
 if(shard)*shard=NULL;
 if(key)*key=NULL;
 if(!q || !shard || !key)return 0;
 xideCheckLock(&q->lock);int okay=q->referenceMode && q->state==XIDE_CHECK_READY && q->guardState==XIDE_GUARD_RUNNING && !cancelled(q) && q->referenceShard;
 if(okay){*shard=xideSemanticReferenceShardRetain(q->referenceShard);*key=xideSemanticReferenceKeyRetain(q->referenceKey);}xideCheckUnlock(&q->lock);return okay;
}
int xideLanguageCheckReferenceSourceRejected(xide_language_check* q)
{
 if(!q)return 0;
 xideCheckLock(&q->lock);bool accepted=true;const xvalue* diagnostics=get(q->result,"diagnostics");
 int rejected=q->nativeSemantic && q->referenceMode && q->state==XIDE_CHECK_READY && q->guardState==XIDE_GUARD_RUNNING && !cancelled(q) && !q->referenceShard && xrtValueGetBool(get(q->result,"ok"),&accepted) && !accepted && xrtValueType(diagnostics)==XVALUE_ARRAY && xrtValueCount(diagnostics)>0;
 xideCheckUnlock(&q->lock);return rejected;
}
int xideLanguageCheckReferenceWork(xide_language_check* q,xls_check_stats* work,xls_worker_cache_stats* sessions,xide_navigation_work* navigation)
{
 if(work)memset(work,0,sizeof(*work));
 if(sessions)memset(sessions,0,sizeof(*sessions));
 if(navigation)memset(navigation,0,sizeof(*navigation));
 if(!q || !work || !sessions || !navigation)return 0;
 xideCheckLock(&q->lock);int okay=q->referenceMode && q->state==XIDE_CHECK_READY && q->guardState==XIDE_GUARD_RUNNING && !cancelled(q) && (q->referenceShard || q->typeGraph);
 if(okay){*work=q->semanticStats;*sessions=q->sessionCache;*navigation=q->navigationWork;}xideCheckUnlock(&q->lock);return okay;
}
uint64_t xideLanguageCheckReferenceThread(xide_language_check* q)
{
 if(!q)return 0;
 xideCheckLock(&q->lock);uint64_t thread=q->referenceMode && q->state==XIDE_CHECK_READY && q->guardState==XIDE_GUARD_RUNNING && !cancelled(q) && (q->referenceShard || q->typeGraph) ? q->semanticThread : 0;xideCheckUnlock(&q->lock);return thread;
}
xide_language_check* xideLanguageCheckStartDeclarationCapture(xls_context* context,
 xide_toolchains* cache,const char* compiler,xls_worker* actor,const xls_analysis_document* documents,size_t count,
 const xide_language_analysis_options* options,xide_model_error* error)
{return startRetained(context,1,0,0,RETAIN_DECLARATIONS,NULL,cache,compiler,context ? xlsContextSpec(context)->directory : NULL,actor,documents,count,NULL,NULL,0,0,options,NULL,error);}
xide_language_check* xideLanguageCheckStartCachedDeclarationCapture(xls_context* context,
 xide_toolchains* cache,const char* compiler,xls_worker* actor,const xls_analysis_document* documents,size_t count,
 const xide_language_analysis_options* options,xide_model_error* error)
{return startRetained(context,1,0,0,RETAIN_CACHED_DECLARATIONS,NULL,cache,compiler,context ? xlsContextSpec(context)->directory : NULL,actor,documents,count,NULL,NULL,0,0,options,NULL,error);}
xide_language_check* xideLanguageCheckStartWorkspaceDiagnostics(xls_context* context,
 xide_toolchains* cache,const char* compiler,xls_worker* actor,const xls_analysis_document* documents,size_t count,
 const xide_language_analysis_options* options,xide_model_error* error)
{return startRetained(context,1,0,0,RETAIN_WORKSPACE_DIAGNOSTICS,NULL,cache,compiler,context ? xlsContextSpec(context)->directory : NULL,actor,documents,count,NULL,NULL,0,0,options,NULL,error);}
int xideLanguageCheckCaptureDeclarations(xide_language_check* q,xide_semantic_symbols** symbols,xide_declaration_capture_work* work)
{
 if(symbols)*symbols=NULL;
 if(work)*work=(xide_declaration_capture_work){0};
 if(!q || !symbols)return 0;
 xideCheckLock(&q->lock);
 int okay=q->declarationMode && q->state==XIDE_CHECK_READY && q->guardState==XIDE_GUARD_RUNNING && !cancelled(q) && q->symbols;
 if(okay){*symbols=xideSemanticSymbolsRetain(q->symbols);if(work)*work=(xide_declaration_capture_work){q->semanticStats,q->sessionCache,q->symbolWork,q->semanticThread};}
 xideCheckUnlock(&q->lock);return okay;
}
int xideLanguageCheckDeclarationSourceRejected(xide_language_check* q)
{
 if(!q)return 0;
 xideCheckLock(&q->lock);bool accepted=true;const xvalue* diagnostics=get(q->result,"diagnostics");
 int rejected=q->nativeSemantic && q->declarationMode && q->state==XIDE_CHECK_READY && q->guardState==XIDE_GUARD_RUNNING && !cancelled(q) && !q->symbols && xrtValueGetBool(get(q->result,"ok"),&accepted) && !accepted && xrtValueType(diagnostics)==XVALUE_ARRAY && xrtValueCount(diagnostics)>0;
 xideCheckUnlock(&q->lock);return rejected;
}
int xideLanguageCheckMatchesContext(const xide_language_check* check,const xls_context* context)
{ return check && xlsFrontendContextsEqual(check->context,context); }
xide_language_check* xideLanguageCheckStartRetained(xide_toolchains* cache,const char* compiler,
 const char* directory,xls_worker* actor,const xls_analysis_document* documents,size_t count,
 const char* target,const char* queryPath,int line,int character,
 const xide_language_analysis_options* options,xide_model_error* error)
{ return xideLanguageCheckStartRetainedInContext(NULL,cache,compiler,directory,actor,documents,count,target,queryPath,line,character,options,error); }
#endif

static int bridgeArgument(const char* path)
{ size_t n=path ? strlen(path) : 0; return n && n<=32767 && path[0]!='-' && xidePlatformUtf8(path,n); }
static xide_language_check* runBridge(xide_toolchains* cache,const char* compiler,const char* directory,const char* entry,const xide_language_snapshot* documents,size_t count,const xide_language_bridge_options* options,int declarationsOnly,xide_model_error* e)
{
 if(count>64 || (count && !documents) || !options || options->includeCount>128 || options->cSourceCount>2048 || (options->includeCount && !options->includes) || (options->cSourceCount && !options->cSources) || (options->shared!=0 && options->shared!=1)) { fail(e,"Invalid native bridge configuration."); return NULL; }
 for(size_t i=0;i<count;++i) if(!documents || documents[i].version<=0) { fail(e,"Native bridge overlays require positive versions."); return NULL; }
 xide_language_check* q=createSnapshots(cache,compiler,directory,entry,documents,count,NULL,0,0,1,e); if(!q) return NULL;
 const char* args[2305]; size_t n=0; int okay=1;
 if(options->shared) args[n++]="-shared";
 for(size_t i=0;okay && i<options->includeCount;++i) { okay=bridgeArgument(options->includes[i]); if(okay) { args[n++]="--inc-path"; args[n++]=options->includes[i]; } }
 for(size_t i=0;okay && i<options->cSourceCount;++i) { okay=bridgeArgument(options->cSources[i]) && xidePathHasExtension(options->cSources[i],".c"); if(okay) args[n++]=options->cSources[i]; }
 q->nativeBridge=declarationsOnly ? 2 : 1; q->bridgeArgs=args; q->bridgeArgCount=n; q->externalCancel=options->cancelled; q->externalUser=options->user;
 if(okay) okay=xideLanguageSnapshotRun(q,&q->result,e);
 q->bridgeArgs=NULL; q->bridgeArgCount=0;
 if(!okay) { xideLanguageCheckDestroy(q); if(e && !*e->message) fail(e,"Native bridge query failed."); return NULL; }
 /* Retain report metadata, not a second copy of all overlay bodies. */
 for(size_t i=0;i<q->snapshotCount;++i) { free((char*)q->snapshots[i].text); q->snapshots[i].text=NULL; }
 q->state=XIDE_CHECK_READY; q->guardState=XIDE_GUARD_RUNNING; return q;
}
xide_language_check* xideLanguageBridgeRun(xide_toolchains* cache,const char* compiler,const char* directory,const char* entry,const xide_language_snapshot* documents,size_t count,const xide_language_bridge_options* options,xide_model_error* e)
{ return runBridge(cache,compiler,directory,entry,documents,count,options,0,e); }
xide_language_check* xideLanguageBridgeDeclarations(xide_toolchains* cache,const char* compiler,const char* directory,const char* entry,const xide_language_snapshot* documents,size_t count,const xide_language_bridge_options* options,xide_model_error* e)
{ return runBridge(cache,compiler,directory,entry,documents,count,options,1,e); }
xvalue* xideLanguageBridgeTake(xide_language_check* q)
{
 if(!q || !q->nativeBridge || cancelled(q) || q->guardState!=XIDE_GUARD_RUNNING) return NULL;
 xvalue* out=q->result; q->result=NULL; return out;
}
int xideLanguageBridgeGuard(xide_language_check* q,xide_model_error* e)
{
 if(!q || !q->nativeBridge || q->guardState!=XIDE_GUARD_RUNNING || cancelled(q)) return fail(e,"Native bridge input lease is invalid.");
 if(xideLanguageSnapshotGuard(q,e)) return 1;
 q->guardState=XIDE_GUARD_INVALID; return 0;
}
