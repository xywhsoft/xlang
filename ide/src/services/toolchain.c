#include "services/toolchain.h"
#include "platform/process.h"
#include "platform/path.h"
#ifdef _WIN32
#include <windows.h>
#include <winver.h>
#else
#include <errno.h>
#include <sys/stat.h>
#endif
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <ctype.h>
#define HELP_LIMIT 65535u
#define CACHE_COUNT 16u
#define CACHE_AGE_MS (5u*60u*1000u)
#define QUERY_TIMEOUT_MS 15000u

#ifdef _WIN32
#define QUERY_MUTEX CRITICAL_SECTION
#define QUERY_THREAD HANDLE
#define QUERY_WORKER_RESULT DWORD WINAPI
#define queryLock EnterCriticalSection
#define queryUnlock LeaveCriticalSection
#define queryMutexDestroy DeleteCriticalSection
#define queryTick GetTickCount64
#define validHelpUtf8(text, length) MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text,(int)length,NULL,0)
static int initializeMutex(QUERY_MUTEX* lock) { InitializeCriticalSection(lock); return 1; }
#else
#define QUERY_MUTEX xmutex
#define QUERY_THREAD xthread*
#define QUERY_WORKER_RESULT int32
#define queryLock xrtMutexLock
#define queryUnlock xrtMutexUnlock
#define queryMutexDestroy xrtMutexUnit
#define validHelpUtf8(text, length) xrtUtf8Valid((xstrview){text,length},NULL)
static int initializeMutex(QUERY_MUTEX* lock) { return xrtMutexInit(lock); }
static uint64_t queryTick(void) { return (uint64_t)(xrtTimer()*1000); }
#endif

typedef struct cache_item { xide_toolchain_profile profile; uint64_t tick; } cache_item;
struct xide_toolchains { QUERY_MUTEX lock; cache_item items[CACHE_COUNT]; size_t next;
 /* Query registry/admission belong to the single request owner, not workers. */
 xide_toolchain_request* requests; uint64_t holdToken,holdSerial;
};
struct xide_toolchain_request {
 QUERY_MUTEX lock; QUERY_THREAD worker;
#ifdef _WIN32
 volatile LONG cancel;
#else
 xatomic32 cancel;
 xevent wake;
#endif
 xide_toolchains* cache; char *compiler,*directory; int force;
 enum xide_toolchain_request_state state; char error[512]; xide_toolchain_profile result;
 xide_toolchain_request *previous,*next;
};
static int fail(xide_model_error* error,const char* message) { if(error) { error->code=XIDE_MODEL_INVALID; snprintf(error->message,sizeof(error->message),"%s",message); } return 0; }
static char* copy(const char* s) { if(!s) return NULL; size_t n=strlen(s)+1; char* p=malloc(n); if(p) memcpy(p,s,n); return p; }
#ifdef _WIN32
static wchar_t* wide(const char* s) { int n=s ? MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s,-1,NULL,0) : 0; wchar_t* w=n ? malloc((size_t)n*sizeof(*w)) : NULL; if(w && !MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s,-1,w,n)) { free(w); w=NULL; } return w; }
#endif
void xideToolchainProfileClear(xide_toolchain_profile* p) { if(p) { free(p->compiler); free(p->directory); free(p->help); memset(p,0,sizeof(*p)); } }
int xideToolchainProfileCopy(xide_toolchain_profile* out,const xide_toolchain_profile* from)
{
 if(!out || !from || !from->compiler || !from->directory || !from->help) return 0;
 if(out==from) return 1;
 xide_toolchain_profile p=*from; p.compiler=copy(from->compiler); p.directory=copy(from->directory); p.help=copy(from->help);
 if(!p.compiler || !p.directory || !p.help) { xideToolchainProfileClear(&p); return 0; }
 xideToolchainProfileClear(out); *out=p; return 1;
}
static int token(const char* line,const char* name)
{
 size_t n=strlen(name);
 for(const char* p=line;(p=strstr(p,name))!=NULL;++p) {
  int before=p==line || isspace((unsigned char)p[-1]) || strchr("[|(,",p[-1]);
  int after=!p[n] || isspace((unsigned char)p[n]) || strchr("]|),=",p[n]);
  if(before && after) return 1;
 }
 return 0;
}
int xideToolchainParseHelp(const char* help,size_t length,uint32_t* commands,uint32_t* options,xide_model_error* error)
{
 if(error) memset(error,0,sizeof(*error));
 if(!help || !length || length>HELP_LIMIT || !commands || !options || memchr(help,0,length) || !validHelpUtf8(help,length)) return fail(error,"Compiler help is empty, oversized, contains NUL, or is not valid UTF-8.");
 char* text=malloc(length+1); if(!text) return fail(error,"Cannot allocate compiler help parser."); memcpy(text,help,length); text[length]=0;
 uint32_t c=0,o=0; const char* names[]={"build","run","check","lex","parse","ir","cgen","abi","impdef","c-bridge"};
 for(char* line=text;line && *line;) {
  char* next=strchr(line,'\n'); if(next) *next++=0;
  while(*line && isspace((unsigned char)*line)) ++line;
  if(!strncmp(line,"xl",2) && isspace((unsigned char)line[2])) { line+=2; while(*line && isspace((unsigned char)*line)) ++line; }
  for(unsigned i=0;i<10;++i) {
   size_t n=strlen(names[i]); if(strncmp(line,names[i],n) || (line[n] && !isspace((unsigned char)line[n]))) continue;
   c|=1u<<i;
   if(i==0) {
    const char* flags[]={"-o","--inc-path","--lib-path","--link","--res","-shared","--save-temps","--emit-header","--backend"};
    for(unsigned j=0;j<9;++j) if(token(line,flags[j])) o|=1u<<j;
    if(token(line,"--shared")) o|=XIDE_TOOL_SHARED;
    if(token(line,"--input-report")) o|=XIDE_TOOL_BUILD_INPUT_REPORT;
    if(token(line,"--gc-sections")) o|=XIDE_TOOL_BUILD_GC_SECTIONS;
   }
   if(i==2) { if(token(line,"--json")) o|=XIDE_TOOL_CHECK_JSON; if(token(line,"--source-overlay")) o|=XIDE_TOOL_CHECK_OVERLAY; if(token(line,"--source-report")) o|=XIDE_TOOL_CHECK_SOURCE_REPORT; if(token(line,"--semantic-index")) o|=XIDE_TOOL_CHECK_SEMANTIC_INDEX; if(token(line,"--completion-at")) o|=XIDE_TOOL_CHECK_COMPLETION; }
   if(i==7 && token(line,"--json")) o|=XIDE_TOOL_ABI_JSON;
   if(i==9) { if(token(line,"--json")) o|=XIDE_TOOL_CBRIDGE_JSON; if(token(line,"--c-environment")) o|=XIDE_TOOL_CBRIDGE_ENVIRONMENT; }
   break;
  }
  line=next;
 }
 free(text); *commands=c; *options=o; return 1;
}
int xideToolchainCapture(const char* compiler,xide_toolchain_stamp* out,xide_model_error* error)
{
 if(error) memset(error,0,sizeof(*error));
 if(!compiler || !*compiler || !out) return fail(error,"A compiler path is required.");
#ifndef _WIN32
 const char* requested=compiler;
 char* physical=xidePathResolve(NULL,requested);
 if(!physical) return fail(error,"Cannot resolve the compiler identity path.");
 compiler=physical;
#endif
 xide_toolchain_stamp stamp={0}; char* base=xidePathDirectory(compiler);
 if(!base) {
#ifndef _WIN32
  free(physical);
#endif
  return fail(error,"Cannot prepare the compiler directory.");
 }
#ifdef _WIN32
 const char* siblings[]={"xlc.dll","xl.dll"};
#else
 const char* siblings[]={"libxlc.so","libxl.so"};
#endif
 int okay=1;
 for(int i=0;i<3 && okay;++i) {
  char* path=i ? xidePathResolveLexical(base,siblings[i-1]) : copy(compiler);
#ifdef _WIN32
  wchar_t* w=wide(path);
  if(!path || !w) { free(path); free(w); okay=fail(error,"Cannot prepare toolchain identity paths."); break; }
  DWORD attributes=GetFileAttributesW(w),code=GetLastError(); free(w);
  if(i && attributes==INVALID_FILE_ATTRIBUTES && (code==ERROR_FILE_NOT_FOUND || code==ERROR_PATH_NOT_FOUND)) stamp.present[i]=0;
#else
  if(!path) { okay=fail(error,"Cannot prepare toolchain identity paths."); break; }
  struct stat entry;
  if(i && lstat(path,&entry)!=0 && (errno==ENOENT || errno==ENOTDIR)) stamp.present[i]=0;
#endif
  else { stamp.present[i]=1; okay=xideFileSnapshotInspect(path,&stamp.files[i],error); }
  free(path);
 }
 free(base);
#ifndef _WIN32
 if(okay) {
  char* current=xidePathResolve(NULL,requested);
  if(!current || strcmp(physical,current)) okay=fail(error,"Compiler path changed during toolchain inspection.");
  free(current);
 }
 free(physical);
#endif
 if(okay) *out=stamp;
 return okay;
}
int xideToolchainStampEqual(const xide_toolchain_stamp* a,const xide_toolchain_stamp* b)
{ if(!a || !b) return 0; for(int i=0;i<3;++i) if(a->present[i]!=b->present[i] || (a->present[i] && !xideFileSnapshotEqual(&a->files[i],&b->files[i]))) return 0; return 1; }
int xideToolchainValidate(const char* compiler,const xide_toolchain_stamp* stamp,xide_model_error* error)
{ xide_toolchain_stamp now={0}; if(!xideToolchainCapture(compiler,&now,error)) return 0; return xideToolchainStampEqual(stamp,&now) ? 1 : fail(error,"Compiler or sibling runtime files changed; request a fresh toolchain query/build."); }
xide_toolchains* xideToolchainsCreate(void) { xide_toolchains* cache=calloc(1,sizeof(*cache)); if(cache && !initializeMutex(&cache->lock)) { free(cache); return NULL; } return cache; }
void xideToolchainsDestroy(xide_toolchains* cache) { if(cache) { for(size_t i=0;i<CACHE_COUNT;++i) xideToolchainProfileClear(&cache->items[i].profile); queryMutexDestroy(&cache->lock); free(cache); } }
uint64_t xideToolchainsSuspend(xide_toolchains* c,xide_model_error* e)
{
 if(!c || c->holdToken || c->holdSerial==UINT64_MAX){fail(e,"Toolchain queries cannot acquire another source-reader hold.");return 0;}
 return c->holdToken=++c->holdSerial;
}
int xideToolchainsSuspended(const xide_toolchains* c,uint64_t token)
{
 if(!c || !token || c->holdToken!=token)return 0;
 for(const xide_toolchain_request* q=c->requests;q;q=q->next)if(!xideToolchainRequestStopped(q))return 0;
 return 1;
}
int xideToolchainsResume(xide_toolchains* c,uint64_t token,xide_model_error* e)
{
 if(!c || !token || c->holdToken!=token)return fail(e,"Toolchain source-reader hold is stale.");
 c->holdToken=0;return 1;
}
int xideToolchainsAdmissionHeld(const xide_toolchains* c){return c && c->holdToken!=0;}
int xideToolchainsSourceLeaseCurrent(const xide_toolchains* c,uint64_t token)
{return c&&token&&c->holdToken==token;}
#ifdef _WIN32
static void fileVersion(const char* compiler,char result[64])
{
 wchar_t* w=wide(compiler); if(!w) return; DWORD ignored=0,n=GetFileVersionInfoSizeW(w,&ignored); void* data=n && n<=4u*1024u*1024u ? malloc(n) : NULL;
 if(data && GetFileVersionInfoW(w,0,n,data)) { VS_FIXEDFILEINFO* info=NULL; UINT count=0; if(VerQueryValueW(data,L"\\",(void**)&info,&count) && count>=sizeof(*info) && info->dwSignature==0xfeef04bdu) snprintf(result,64,"%u.%u.%u.%u",HIWORD(info->dwFileVersionMS),LOWORD(info->dwFileVersionMS),HIWORD(info->dwFileVersionLS),LOWORD(info->dwFileVersionLS)); }
 free(data); free(w);
}
static uint64_t fileTime(void) { FILETIME ft; GetSystemTimeAsFileTime(&ft); return ((uint64_t)ft.dwHighDateTime<<32)|ft.dwLowDateTime; }
#else
static uint64_t fileTime(void)
{
 int64 milliseconds;
 return xrtTimeToUnixMs(xrtNow(),&milliseconds) ? (uint64_t)milliseconds : 0;
}
#endif
int xideToolchainObserve(xide_toolchains* cache,const char* compiler,const char* directory,const xide_toolchain_stamp* before,const char* help,size_t length,xide_toolchain_profile* out,xide_model_error* error)
{
 if(!cache || !compiler || !directory || !before || !out) return fail(error,"Cannot record a toolchain observation without its captured request.");
 xide_toolchain_profile p={0}; if(!xideToolchainParseHelp(help,length,&p.commands,&p.options,error)) return 0;
#ifdef _WIN32
 fileVersion(compiler,p.fileVersion);
#endif
 if(!xideToolchainValidate(compiler,before,error)) return 0;
 p.compiler=copy(compiler); p.directory=copy(directory); p.help=malloc(length+1); p.stamp=*before; p.observedAt=fileTime();
 if(!p.compiler || !p.directory || !p.help) { xideToolchainProfileClear(&p); return fail(error,"Cannot allocate the toolchain observation."); }
 memcpy(p.help,help,length); p.help[length]=0;
 queryLock(&cache->lock); size_t slot=CACHE_COUNT;
 for(size_t i=0;i<CACHE_COUNT;++i) if(cache->items[i].profile.compiler && !strcmp(cache->items[i].profile.compiler,compiler) && !strcmp(cache->items[i].profile.directory,directory)) { slot=i; break; }
 if(slot==CACHE_COUNT) { slot=cache->next++%CACHE_COUNT; }
 int okay=xideToolchainProfileCopy(&cache->items[slot].profile,&p); if(okay) cache->items[slot].tick=queryTick(); queryUnlock(&cache->lock);
 if(!okay) { xideToolchainProfileClear(&p); return fail(error,"Cannot retain the toolchain cache entry."); }
 xideToolchainProfileClear(out); *out=p; return 1;
}
static int cached(xide_toolchains* cache,const char* compiler,const char* directory,const xide_toolchain_stamp* stamp,xide_toolchain_profile* out)
{
 int found=0; queryLock(&cache->lock);
 for(size_t i=0;i<CACHE_COUNT;++i) { cache_item* item=&cache->items[i];
  if(item->profile.compiler && !strcmp(item->profile.compiler,compiler) && !strcmp(item->profile.directory,directory) && queryTick()-item->tick<=CACHE_AGE_MS && xideToolchainStampEqual(stamp,&item->profile.stamp)) { found=xideToolchainProfileCopy(out,&item->profile); if(found) out->cached=1; break; }
 }
 queryUnlock(&cache->lock); return found;
}
#ifdef _WIN32
static int cancelled(xide_toolchain_request* q) { return InterlockedCompareExchange(&q->cancel,0,0)!=0; }
#else
static int cancelled(xide_toolchain_request* q) { return xrtAtomic32Load(&q->cancel,XMEMORY_ACQUIRE)!=0; }
static void queryWake(void* user) { xide_toolchain_request* q=user; xrtEventSet(&q->wake); }
#endif
static QUERY_WORKER_RESULT queryWorker(void* user)
{
 xide_toolchain_request* q=user; xide_toolchain_profile p={0}; xide_model_error error={0}; xide_toolchain_stamp stamp={0}; char help[HELP_LIMIT+1]={0}; size_t used=0; xide_process* process=NULL; int success=0; uint64_t began=queryTick();
 if(cancelled(q) || !xideToolchainCapture(q->compiler,&stamp,&error)) goto done;
 if(!q->force && cached(q->cache,q->compiler,q->directory,&stamp,&p)) { success=1; goto done; }
 const char* args[]={"--help"}; xide_process_spec spec={.program=q->compiler,.directory=q->directory,.arguments=args,.argumentCount=1};
 process=xideProcessStart(&spec,error.message,sizeof(error.message)); if(!process) goto done;
#ifndef _WIN32
 xideProcessSetWake(process,queryWake,q);
#endif
 int stop=0; xide_process_info info={0}; uint64_t processBegan=queryTick();
 for(;;) {
  if(cancelled(q) || queryTick()-processBegan>QUERY_TIMEOUT_MS) { xideProcessCancel(process); stop=1; if(!cancelled(q)) fail(&error,"Compiler help query exceeded the 15 second limit."); }
  char bytes[8192]; size_t n=xideProcessRead(process,bytes,sizeof(bytes));
  if(n) { if(n>HELP_LIMIT-used) { xideProcessCancel(process); stop=1; fail(&error,"Compiler help exceeds the 64 KiB query limit."); } else if(!stop) { memcpy(help+used,bytes,n); used+=n; help[used]=0; } }
  xideProcessGetInfo(process,&info); if(info.state==XIDE_PROCESS_FINISHED && !n) break;
#ifdef _WIN32
  if(!n) Sleep(5);
#else
  if(!n) {
   uint64_t elapsed=queryTick()-processBegan;
   int64 wait=stop ? 1000 : elapsed>=QUERY_TIMEOUT_MS ? 1 : (int64)(QUERY_TIMEOUT_MS-elapsed);
   xrtEventWaitFor(&q->wake,XIDE_XRT_TIMEOUT_MS(wait));
  }
#endif
 }
 if(stop || cancelled(q)) goto done;
 if(!info.started || info.ioError || info.droppedBytes || info.exit.Kind!=XPROCESS_EXIT_CODE || info.exit.Code!=0) { fail(&error,*info.error ? info.error : "Compiler --help failed or its output was incomplete."); goto done; }
 success=xideToolchainObserve(q->cache,q->compiler,q->directory,&stamp,help,used,&p,&error);
done:
 if(process) { xideProcessDestroy(process); } p.durationMs=queryTick()-began;
 queryLock(&q->lock); q->state=cancelled(q) ? XIDE_TOOL_QUERY_CANCELLED : success ? XIDE_TOOL_QUERY_READY : XIDE_TOOL_QUERY_FAILED;
 if(q->state==XIDE_TOOL_QUERY_READY) { q->result=p; memset(&p,0,sizeof(p)); } else snprintf(q->error,sizeof(q->error),"%s",cancelled(q) ? "工具链查询已取消。" : *error.message ? error.message : "工具链查询未完成。");
 queryUnlock(&q->lock); xideToolchainProfileClear(&p); return 0;
}
xide_toolchain_request* xideToolchainRequest(xide_toolchains* cache,const char* compiler,const char* directory,int force,xide_model_error* error)
{
 if(xideToolchainsAdmissionHeld(cache)){fail(error,"Toolchain queries are suspended for a source operation.");return NULL;}
 if(error) { memset(error,0,sizeof(*error)); } if(!cache || !compiler || !*compiler || !directory || !*directory) { fail(error,"Select a compiler before querying its profile."); return NULL; }
 xide_toolchain_request* q=calloc(1,sizeof(*q)); if(!q) { fail(error,"Cannot allocate toolchain query."); return NULL; }
 if(!initializeMutex(&q->lock)) { free(q); fail(error,"Cannot initialize the toolchain query lock."); return NULL; }
#ifndef _WIN32
 xrtAtomic32Init(&q->cancel,0);
 if(!xrtEventInit(&q->wake,false,false)) {
  queryMutexDestroy(&q->lock); free(q); fail(error,"Cannot initialize the toolchain query wake event."); return NULL;
 }
#endif
 q->cache=cache; q->compiler=xidePathResolve(NULL,compiler); q->directory=xidePathResolve(NULL,directory); q->force=!!force;
 q->next=cache->requests;if(q->next)q->next->previous=q;cache->requests=q;
#ifdef _WIN32
 if(q->compiler && q->directory) q->worker=CreateThread(NULL,0,queryWorker,q,0,NULL);
#else
 if(q->compiler && q->directory) q->worker=xrtThreadCreate(queryWorker,q,0);
#endif
 if(!q->worker) { xideToolchainRequestDestroy(q); fail(error,"Cannot prepare the background toolchain query."); return NULL; } return q;
}
enum xide_toolchain_request_state xideToolchainRequestState(xide_toolchain_request* q,char* message,size_t capacity)
{ if(!q) return XIDE_TOOL_QUERY_FAILED; queryLock(&q->lock); enum xide_toolchain_request_state state=q->state; if(message && capacity) snprintf(message,capacity,"%s",q->error); queryUnlock(&q->lock); return state; }
int xideToolchainRequestResult(xide_toolchain_request* q,xide_toolchain_profile* out)
{ if(!q || !out) return 0; queryLock(&q->lock); int okay=q->state==XIDE_TOOL_QUERY_READY && xideToolchainProfileCopy(out,&q->result); queryUnlock(&q->lock); return okay; }
#ifdef _WIN32
void xideToolchainRequestCancel(xide_toolchain_request* q) { if(q) InterlockedExchange(&q->cancel,1); }
int xideToolchainRequestStopped(const xide_toolchain_request* q)
{return !q || !q->worker || WaitForSingleObject(q->worker,0)==WAIT_OBJECT_0;}
#else
void xideToolchainRequestCancel(xide_toolchain_request* q)
{ if(q) { xrtAtomic32Store(&q->cancel,1,XMEMORY_RELEASE); queryWake(q); } }
int xideToolchainRequestStopped(const xide_toolchain_request* q)
{ return !q || !q->worker || xrtThreadWaitFor(q->worker,XIDE_XRT_TIMEOUT_MS(0))==XWAIT_OK; }
#endif
void xideToolchainRequestDestroy(xide_toolchain_request* q)
{
 if(!q) return;
 xideToolchainRequestCancel(q);
#ifdef _WIN32
 if(q->worker) { WaitForSingleObject(q->worker,INFINITE); CloseHandle(q->worker); }
#else
 if(q->worker) { xrtThreadWait(q->worker); xrtThreadDestroy(q->worker); }
 xrtEventUnit(&q->wake);
#endif
 if(q->previous) q->previous->next=q->next;
 else q->cache->requests=q->next;
 if(q->next) q->next->previous=q->previous;
 free(q->compiler); free(q->directory);
 xideToolchainProfileClear(&q->result);
 queryMutexDestroy(&q->lock);
 free(q);
}
