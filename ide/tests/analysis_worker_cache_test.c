#include "analysis_test_clock.h"
#include "analysis/worker.h"
#include "analysis/frontend_internal.h"
#include "analysis/projection.h"
#include "analysis/signature_internal.h"
#include <xrt.h>
#include <stdio.h>
#include <string.h>

static unsigned checks;
#define CHECK(v) do{++checks;if(!(v)){fprintf(stderr,"analysis_worker_cache_test:%d: %s\n",__LINE__,#v);return 0;}}while(0)
enum fixture_kind {CHECK_KIND,COMPLETION_KIND,SIGNATURE_KIND};
typedef struct fixture_result {
 xls_semantic_check* check;xls_semantic_completion* completion;xls_signature_help* signature;
 xls_check_stats checks;xls_completion_stats completions;xls_signature_stats signatures;
 xls_worker_cache_stats cache;enum xls_query_state state;char error[256];
} fixture_result;
static const char *sourceA="\xef\xbb\xbf#doc\r\ndesc: A 中文😀\r\n#end\r\nfunc pick_A(int left,string right) as int\r\n return left\r\nend\r\nfunc main(...) as int\r\n int unique_A=pick_A(7,\"hi\")\r\n return unique_A\r\nend\r\n",
 *sourceB="\xef\xbb\xbf#doc\r\ndesc: B 中文😀\r\n#end\r\nfunc pick_B(int left,string right) as int\r\n return left\r\nend\r\nfunc main(...) as int\r\n int unique_B=pick_B(9,\"hi\")\r\n return unique_B\r\nend\r\n";
static void notify(void* event){xrtEventSet(event);}
static void releaseResult(fixture_result* r)
{xlsSemanticCheckDestroy(r->check);xlsSemanticCompletionDestroy(r->completion);xlsSignatureRelease(r->signature);*r=(fixture_result){0};}
static uint64_t builds(const fixture_result* r,enum fixture_kind k){return k==CHECK_KIND ? r->checks.builds : k==COMPLETION_KIND ? r->completions.builds : r->signatures.builds;}
static uint64_t hits(const fixture_result* r,enum fixture_kind k){return k==CHECK_KIND ? r->checks.hits : k==COMPLETION_KIND ? r->completions.hits : r->signatures.hits;}
static int sameResult(const fixture_result* a,const fixture_result* b,enum fixture_kind k)
{return k==CHECK_KIND ? a->check==b->check : k==COMPLETION_KIND ? a->completion==b->completion : a->signature==b->signature;}
static fixture_result query(xls_worker* w,enum fixture_kind kind,xls_context* context,const xls_analysis_document* docs,size_t count,const char* entry,const char* target)
{
 fixture_result result={0};const xls_analysis_document* d=NULL;for(size_t i=0;target && i<count;++i)if(!strcmp(docs[i].key,target))d=&docs[i];
 const char* body=d ? xlsTextData(d->text) : NULL;const char* marker=body ? strstr(body,kind==SIGNATURE_KIND ? "\"hi\"" : "return unique_") : NULL;
 if(kind!=CHECK_KIND && !marker)return result;
 size_t bom=d && xlsTextSize(d->text)>=3 && !memcmp(body,"\xef\xbb\xbf",3) ? 3 : 0;
 size_t offset=marker ? (size_t)(marker-body)+(kind==SIGNATURE_KIND ? 2 : strlen("return unique_"))-bom : 0;
 xevent event;if(!xrtEventInit(&event,false,false))return result;
 xls_query* q=kind==CHECK_KIND ? xlsWorkerCheckInContext(w,context,docs,count,entry) : kind==COMPLETION_KIND ?
  xlsWorkerCompletionInContext(w,context,docs,count,entry,target,offset) : xlsWorkerSignatureInContext(w,context,docs,count,entry,target,offset);
 if(q && xlsQuerySetWake(q,notify,&event) && xrtEventWaitFor(&event,15000000)==XWAIT_OK){
  if(kind==CHECK_KIND)result.state=xlsQueryCheckResult(q,&result.check,&result.checks,NULL,result.error,sizeof(result.error));
  else if(kind==COMPLETION_KIND)result.state=xlsQueryCompletionResult(q,&result.completion,&result.completions,NULL,result.error,sizeof(result.error));
  else result.state=xlsQuerySignatureResult(q,&result.signature,&result.signatures,NULL,result.error,sizeof(result.error));
  int found=xlsQuerySessionCache(q,&result.cache);if(result.state==XLS_QUERY_READY && !found)result.state=XLS_QUERY_FAILED;
 }
 xlsQueryDestroy(q);xrtEventUnit(&event);return result;
}
static int sameString(const char* a,const char* b){return a && b ? !strcmp(a,b) : a==b;}
static int sameAst(const XL6_AstNode* a,const XL6_AstNode* b)
{
 if(!a || !b)return a==b;
 XL6_AstNode x=*a,y=*b;x.text=y.text=x.doc=y.doc=NULL;x.literalData=y.literalData=NULL;
 x.children=y.children=NULL;x.inferredType=y.inferredType=x.semanticDeclaredType=y.semanticDeclaredType=NULL;
 x.xlsStorage=y.xlsStorage=NULL;x.xlsLeafReferences=y.xlsLeafReferences=0;x.source=y.source=NULL;x.childCapacity=y.childCapacity=0;
 if(memcmp(&x,&y,sizeof(x)) || !sameString(a->text,b->text) || !sameString(a->doc,b->doc) || !!a->literalData!=!!b->literalData ||
    (a->literalSize && memcmp(a->literalData,b->literalData,a->literalSize)) || !!a->source!=!!b->source)return 0;
 if(a->source && (a->source==b->source || !sameString(a->source->path,b->source->path) || a->source->completionQuery!=b->source->completionQuery ||
    a->source->completionStart!=b->source->completionStart || a->source->completionEnd!=b->source->completionEnd))return 0;
 if(!sameAst(a->inferredType,b->inferredType) || !sameAst(a->semanticDeclaredType,b->semanticDeclaredType))return 0;
 for(size_t i=0;i<a->childCount;++i)if(!sameAst(a->children[i],b->children[i]))return 0;
 return 1;
}
static int parity(const fixture_result* r,enum fixture_kind kind,xls_context* context,const xls_analysis_document* docs,size_t count,const char* entry,const char* target)
{
 const xls_analysis_document *e=NULL,*d=NULL;xls_semantic_input inputs[64];
 for(size_t i=0;i<count;++i){inputs[i]=(xls_semantic_input){docs[i].path,xlsTextData(docs[i].text),xlsTextSize(docs[i].text)};if(entry && !strcmp(docs[i].key,entry))e=&docs[i];if(target && !strcmp(docs[i].key,target))d=&docs[i];}
 CHECK((kind==CHECK_KIND || d) && (e || context));const char* entryPath=e ? e->path : xlsContextSpec(context)->entry;
 const char* body=d ? xlsTextData(d->text) : NULL;size_t bom=d && xlsTextSize(d->text)>=3 && !memcmp(body,"\xef\xbb\xbf",3) ? 3 : 0;
 const char* marker=body ? strstr(body,kind==SIGNATURE_KIND ? "\"hi\"" : "return unique_") : NULL;CHECK(kind==CHECK_KIND || marker);
 size_t offset=marker ? (size_t)(marker-body)+(kind==SIGNATURE_KIND ? 2 : strlen("return unique_"))-bom : 0;
 if(kind==CHECK_KIND){
  xls_semantic_check* fresh=xlsSemanticCheckCreateInContext(context,entryPath,inputs,count,1,NULL,NULL,NULL,0);CHECK(fresh && r->check);
  char *a=xlsSemanticCheckJson(fresh,NULL),*b=xlsSemanticCheckJson(r->check,NULL);CHECK(a && b && !strcmp(a,b));xlsSemanticStringFree(a);xlsSemanticStringFree(b);
  CHECK(sameAst(xlsSemanticCheckAst(fresh),xlsSemanticCheckAst(r->check)));
  CHECK(xlsSemanticCheckInfo(fresh).accepted==xlsSemanticCheckInfo(r->check).accepted);
  if(xlsSemanticCheckInfo(fresh).accepted)CHECK(xlsSemanticCheckIr(fresh) && xlsSemanticCheckIr(r->check));
  xlsSemanticCheckDestroy(fresh);
 }else if(kind==COMPLETION_KIND){
  xls_semantic_completion* fresh=xlsSemanticCompletionCreateInContext(context,entryPath,d->path,offset,inputs,count,NULL,NULL,NULL,0);CHECK(fresh && r->completion);
  char *a=xlsSemanticCompletionJson(fresh,NULL),*b=xlsSemanticCompletionJson(r->completion,NULL);CHECK(a && b && !strcmp(a,b));xlsSemanticStringFree(a);xlsSemanticStringFree(b);
  CHECK(sameAst(xlsSemanticCompletionAst(fresh),xlsSemanticCompletionAst(r->completion)));xlsSemanticCompletionDestroy(fresh);
 }else{
  xls_signature_help* fresh=xlsSignatureCreateInContext(context,entryPath,d->path,offset,inputs,count,NULL,NULL,NULL,0);CHECK(fresh && r->signature);
  xls_signature_info a=xlsSignatureInfo(fresh),b=xlsSignatureInfo(r->signature);CHECK(a.available==b.available && a.count==b.count && a.activeSignature==b.activeSignature);
  for(size_t i=0;i<a.count;++i){xls_signature_item x,y;CHECK(xlsSignatureItem(fresh,i,&x) && xlsSignatureItem(r->signature,i,&y));CHECK(sameString(x.label,y.label) && x.symbol==y.symbol && x.activeParameter==y.activeParameter);}
  CHECK(sameAst(xlsSemanticCompletionAst(xlsSignatureSemantic(fresh)),xlsSemanticCompletionAst(xlsSignatureSemantic(r->signature))));xlsSignatureRelease(fresh);
 }
 return 1;
}
typedef struct fixture {char *root,*paths[3];xls_text* text[3];xls_analysis_document docs[3];} fixture;
static int setup(fixture* f)
{
 char relative[128];snprintf(relative,sizeof(relative),"build/worker-cache-%llu-%llu",(unsigned long long)xrtThreadCurrentId(),(unsigned long long)xlsTestClockMicros());CHECK(xrtDirCreateAll(relative));f->root=xrtPathAbs(relative);CHECK(f->root);
 const char* names[]={"源A.xl","源B.xl","third.xl"};const char* bodies[]={sourceA,sourceB,sourceA};const char* keys[]={"a","b","c"};
 for(size_t i=0;i<3;++i){f->paths[i]=xrtPathJoin(f->root,names[i]);f->text[i]=xlsTextCreate(bodies[i],strlen(bodies[i]),1024*1024,NULL);CHECK(f->paths[i] && f->text[i]);f->docs[i]=(xls_analysis_document){keys[i],f->paths[i],f->text[i],i+10,1};}
 return 1;
}
static void clear(fixture* f){for(size_t i=0;i<3;++i){xlsTextRelease(f->text[i]);xrtFree(f->paths[i]);}xrtFree(f->root);}
static int switching(void)
{
 fixture f={0};CHECK(setup(&f));xls_worker* w=xlsWorkerCreate(NULL,8);CHECK(w);fixture_result first[3][2]={0};
 for(unsigned cycle=0;cycle<5;++cycle)for(unsigned kind=0;kind<3;++kind)for(size_t i=0;i<2;++i){
  fixture_result r=query(w,(enum fixture_kind)kind,NULL,f.docs,3,f.docs[i].key,f.docs[i].key);CHECK(r.state==XLS_QUERY_READY && builds(&r,(enum fixture_kind)kind)==(cycle ? 2 : i+1));
  CHECK(r.cache.sessionLimit==8 && r.cache.inputStorageLimit==64u*1024u*1024u && !r.cache.evictions && !r.cache.inputBudgetExceeded);
  CHECK(parity(&r,(enum fixture_kind)kind,NULL,f.docs,3,f.docs[i].key,f.docs[i].key));
  if(!cycle)first[kind][i]=r;else{CHECK(sameResult(&r,&first[kind][i],(enum fixture_kind)kind) && hits(&r,(enum fixture_kind)kind)==cycle*2+i-1);releaseResult(&r);}
 }
 xlsWorkerDestroy(w);for(unsigned kind=0;kind<3;++kind)for(size_t i=0;i<2;++i){CHECK(parity(&first[kind][i],(enum fixture_kind)kind,NULL,f.docs,3,f.docs[i].key,f.docs[i].key));releaseResult(&first[kind][i]);}clear(&f);return 1;
}
static int evictionAndBudget(void)
{
 CHECK(!xlsWorkerCreateWithCache(NULL,1,&(xls_worker_cache_limits){0,1}));CHECK(!xlsWorkerCreateWithCache(NULL,1,&(xls_worker_cache_limits){33,1}));CHECK(!xlsWorkerCreateWithCache(NULL,1,&(xls_worker_cache_limits){2,0}));
 fixture f={0};CHECK(setup(&f));
 for(unsigned kind=0;kind<3;++kind){
  xls_worker* w=xlsWorkerCreateWithCache(NULL,2,&(xls_worker_cache_limits){2,64u*1024u*1024u});CHECK(w);
  fixture_result a=query(w,kind,NULL,f.docs,3,"a","a"),b=query(w,kind,NULL,f.docs,3,"b","b"),r=query(w,kind,NULL,f.docs,3,"a","a");CHECK(a.state==1 && b.state==1 && r.state==1 && sameResult(&a,&r,kind));releaseResult(&r);
  r=query(w,kind,NULL,f.docs,3,"c","c");CHECK(r.state==1 && builds(&r,kind)==3 && r.cache.sessions==2 && r.cache.evictions==1);releaseResult(&r);
  r=query(w,kind,NULL,f.docs,3,"a","a");CHECK(r.state==1 && sameResult(&a,&r,kind) && builds(&r,kind)==3);releaseResult(&r);
  r=query(w,kind,NULL,f.docs,3,"b","b");CHECK(r.state==1 && !sameResult(&b,&r,kind) && builds(&r,kind)==4 && r.cache.evictions==2);CHECK(parity(&r,kind,NULL,f.docs,3,"b","b"));releaseResult(&r);xlsWorkerDestroy(w);
  CHECK(parity(&a,kind,NULL,f.docs,3,"a","a") && parity(&b,kind,NULL,f.docs,3,"b","b"));releaseResult(&a);releaseResult(&b);
  w=xlsWorkerCreateWithCache(NULL,2,&(xls_worker_cache_limits){8,1});CHECK(w);a=query(w,kind,NULL,f.docs,3,"a","a");CHECK(a.state==1 && a.cache.sessions==1 && a.cache.inputBudgetExceeded && a.cache.inputStorageBytes>1);
  r=query(w,kind,NULL,f.docs,3,"b","b");CHECK(r.state==1 && r.cache.sessions==1 && r.cache.evictions==1 && r.cache.inputBudgetExceeded);releaseResult(&r);
  r=query(w,kind,NULL,f.docs,3,"a","a");CHECK(r.state==1 && builds(&r,kind)==3 && !sameResult(&a,&r,kind));releaseResult(&r);releaseResult(&a);xlsWorkerDestroy(w);
 }
 clear(&f);return 1;
}
static int history(void)
{
 fixture f={0};CHECK(setup(&f));
 for(unsigned kind=0;kind<3;++kind){
  f.docs[1].revision=1;xls_worker* w=xlsWorkerCreate(NULL,4);CHECK(w);fixture_result a=query(w,kind,NULL,f.docs,3,"a","a");CHECK(a.state==1);
  f.docs[1].revision=20;fixture_result b=query(w,kind,NULL,f.docs,3,"b","b");CHECK(b.state==1 && builds(&b,kind)==2);
  f.docs[1].revision=19;fixture_result r=query(w,kind,NULL,f.docs,3,"a","a");CHECK(r.state==XLS_QUERY_FAILED && strstr(r.error,"revision"));releaseResult(&r);
  f.docs[1].revision=20;f.docs[1].text=f.text[2];r=query(w,kind,NULL,f.docs,3,"a","a");CHECK(r.state==XLS_QUERY_FAILED && strstr(r.error,"revision"));releaseResult(&r);f.docs[1].text=f.text[1];
  r=query(w,kind,NULL,f.docs,3,"b","b");CHECK(r.state==1 && sameResult(&b,&r,kind) && builds(&r,kind)==2);releaseResult(&r);
  xls_analysis_document closed[]={f.docs[0],f.docs[2]};r=query(w,kind,NULL,closed,2,"c","c");CHECK(r.state==1 && r.cache.pruned==1 && r.cache.sessions==2);releaseResult(&r);
  /* This stream observed B's absence. The retained A's old B revision20 is
   * not the current revision authority after reappearance;even reused caller
   * identity must match the old single-session accepted-stream behavior. */
  f.docs[1].revision=1;f.docs[1].text=f.text[2];r=query(w,kind,NULL,f.docs,3,"a","a");CHECK(r.state==1);CHECK(parity(&r,kind,NULL,f.docs,3,"a","a"));releaseResult(&r);
  f.docs[1].text=f.text[1];f.docs[1].identity+=100;r=query(w,kind,NULL,f.docs,3,"b","b");CHECK(r.state==1 && !sameResult(&b,&r,kind));CHECK(parity(&r,kind,NULL,f.docs,3,"b","b"));releaseResult(&r);
  xlsWorkerDestroy(w);releaseResult(&a);releaseResult(&b);
 }
 clear(&f);return 1;
}
static int contexts(void)
{
 fixture f={0};CHECK(setup(&f));char* project=xrtPathJoin(f.root,"fixture.xlp");CHECK(project);
 xls_context_spec spec={.kind=XLS_CONTEXT_PROJECT,.project=project,.configuration="debug",.entry=f.paths[0],.directory=f.root,.analysisProfile="worker-cache-fixture",.targetKind="exe"};
 xls_context *debug=xlsContextCreate(&spec,1024*1024,NULL),*twin=xlsContextCreate(&spec,1024*1024,NULL);spec.configuration="release";xls_context* optimized=xlsContextCreate(&spec,1024*1024,NULL);CHECK(debug && twin && optimized && debug!=twin && xlsContextEqual(debug,twin));
 xls_worker* w=xlsWorkerCreate(NULL,4);CHECK(w);
 for(unsigned kind=0;kind<3;++kind){
  fixture_result a=query(w,kind,debug,f.docs,3,"a","a"),b=query(w,kind,optimized,f.docs,3,"a","a"),r=query(w,kind,twin,f.docs,3,"a","a");
  CHECK(a.state==1 && b.state==1 && r.state==1 && builds(&r,kind)==2 && hits(&r,kind)==1 && sameResult(&a,&r,kind) && !sameResult(&a,&b,kind));
  CHECK(parity(&r,kind,twin,f.docs,3,"a","a"));releaseResult(&r);releaseResult(&a);releaseResult(&b);
 }
 xlsWorkerDestroy(w);xlsContextRelease(debug);xlsContextRelease(twin);xlsContextRelease(optimized);xrtFree(project);clear(&f);return 1;
}
static int writeSource(const char* path,const char* text)
{return xrtFileWriteAtomic(path,(xbytesview){(const unsigned char*)text,strlen(text)});}
static int replaceBody(fixture* f,size_t index,const char* import,const char* suffix)
{
 const char* old=index==1 ? sourceB : sourceA;const char* returned=strstr(old,"return unique_");CHECK(returned);
 xstrbuf text;xrtStrBufInit(&text);CHECK(xrtStrBufAppend(&text,xrtStrView("\xef\xbb\xbf")) && xrtStrBufAppend(&text,xrtStrView(import)) &&
  xrtStrBufAppend(&text,(xstrview){old+3,(size_t)(returned-old)-3}) && xrtStrBufAppend(&text,xrtStrView(index==1 ? "return unique_B" : "return unique_A")) &&
  xrtStrBufAppend(&text,xrtStrView(suffix)) && xrtStrBufAppend(&text,xrtStrView("\r\nend\r\n")));
 xls_text* next=xlsTextCreate(text.Data,text.Size,1024*1024,NULL);xrtStrBufFree(&text);CHECK(next);xlsTextRelease(f->text[index]);f->text[index]=next;f->docs[index].text=next;return 1;
}
static int diskGuards(void)
{
 fixture f={0};CHECK(setup(&f));char* shared=xrtPathJoin(f.root,"shared_dep.xl");CHECK(shared);
 const char *good="export func value() as int\n return 7\nend\n",*bad="export func value() as int\n return \"wrong\"\nend\n";
 CHECK(replaceBody(&f,0,"import shared_dep\r\n","+shared_dep.value()") && replaceBody(&f,1,"import shared_dep\r\n","+shared_dep.value()"));
 for(unsigned kind=0;kind<3;++kind){
  CHECK(writeSource(shared,good));xls_worker* w=xlsWorkerCreate(NULL,4);CHECK(w);fixture_result a=query(w,kind,NULL,f.docs,3,"a","a"),b=query(w,kind,NULL,f.docs,3,"b","b"),c=query(w,kind,NULL,f.docs,3,"c","c");CHECK(a.state==1 && b.state==1 && c.state==1);
  CHECK(writeSource(shared,bad));fixture_result r=query(w,kind,NULL,f.docs,3,"a","a");CHECK(r.state==1 && !sameResult(&a,&r,kind) && builds(&r,kind)==4);CHECK(parity(&r,kind,NULL,f.docs,3,"a","a"));releaseResult(&r);
  r=query(w,kind,NULL,f.docs,3,"b","b");CHECK(r.state==1 && !sameResult(&b,&r,kind) && builds(&r,kind)==5);CHECK(parity(&r,kind,NULL,f.docs,3,"b","b"));releaseResult(&r);
  r=query(w,kind,NULL,f.docs,3,"c","c");CHECK(r.state==1 && sameResult(&c,&r,kind) && builds(&r,kind)==5);releaseResult(&r);
  CHECK(writeSource(shared,good));r=query(w,kind,NULL,f.docs,3,"a","a");CHECK(r.state==1 && builds(&r,kind)==6);CHECK(parity(&r,kind,NULL,f.docs,3,"a","a"));releaseResult(&r);
  r=query(w,kind,NULL,f.docs,3,"b","b");CHECK(r.state==1 && builds(&r,kind)==7);CHECK(parity(&r,kind,NULL,f.docs,3,"b","b"));releaseResult(&r);
  xlsWorkerDestroy(w);releaseResult(&a);releaseResult(&b);releaseResult(&c);
 }
 xrtFree(shared);clear(&f);
 fixture missing={0};CHECK(setup(&missing));char* late=xrtPathJoin(missing.root,"late_dep.xl");CHECK(late && replaceBody(&missing,0,"import late_dep\r\n","+late_dep.value()"));
 for(unsigned kind=0;kind<3;++kind){
  CHECK(!xrtFileExists(late));xls_worker* w=xlsWorkerCreate(NULL,4);CHECK(w);fixture_result a=query(w,kind,NULL,missing.docs,3,"a","a"),b=query(w,kind,NULL,missing.docs,3,"b","b");CHECK(a.state==1 && b.state==1);
  CHECK(writeSource(late,good));fixture_result r=query(w,kind,NULL,missing.docs,3,"a","a");CHECK(r.state==1 && builds(&r,kind)==3 && !sameResult(&a,&r,kind));CHECK(parity(&r,kind,NULL,missing.docs,3,"a","a"));releaseResult(&r);
  xlsWorkerDestroy(w);releaseResult(&a);releaseResult(&b);CHECK(xrtFileDelete(late));
 }
 xrtFree(late);clear(&missing);return 1;
}
static int closedEntries(void)
{
 fixture f={0};CHECK(setup(&f));char *dep=xrtPathJoin(f.root,"querymod.xl"),*project=xrtPathJoin(f.root,"disk.xlp");CHECK(dep && project);
 const char* disk="import querymod\nfunc main(...) as int\n return querymod.value()\nend\n";
 const char* body="\xef\xbb\xbf\r\nfunc pick_dep(int left,string right) as int\r\n return left\r\nend\r\nexport func value() as int\r\n int unique_dep=pick_dep(7,\"hi\")\r\n return unique_dep\r\nend\r\n";
 xls_text* text=xlsTextCreate(body,strlen(body),1024*1024,NULL);CHECK(text && writeSource(f.paths[0],disk) && writeSource(f.paths[2],disk));
 xls_analysis_document doc={"dep",dep,text,99,1};xls_context_spec spec={.kind=XLS_CONTEXT_PROJECT,.project=project,.configuration="debug",.entry=f.paths[0],.directory=f.root,.analysisProfile="worker-disk-fixture",.targetKind="exe"};
 xls_context* a=xlsContextCreate(&spec,1024*1024,NULL);spec.entry=f.paths[2];xls_context* b=xlsContextCreate(&spec,1024*1024,NULL);CHECK(a && b);
 for(unsigned kind=0;kind<3;++kind){
  CHECK(writeSource(f.paths[0],disk));xls_worker* w=xlsWorkerCreate(NULL,4);CHECK(w);fixture_result first=query(w,kind,a,&doc,1,NULL,"dep"),second=query(w,kind,b,&doc,1,NULL,"dep"),r=query(w,kind,a,&doc,1,NULL,"dep");
  CHECK(first.state==1 && second.state==1 && r.state==1 && sameResult(&first,&r,kind) && builds(&r,kind)==2);CHECK(parity(&r,kind,a,&doc,1,NULL,"dep"));releaseResult(&r);
  CHECK(writeSource(f.paths[0],"import querymod\nfunc main(...) as int\n return querymod.value()\nend\n// different entry source\n"));r=query(w,kind,a,&doc,1,NULL,"dep");CHECK(r.state==1 && !sameResult(&first,&r,kind) && builds(&r,kind)==3);CHECK(parity(&r,kind,a,&doc,1,NULL,"dep"));releaseResult(&r);
  r=query(w,kind,b,&doc,1,NULL,"dep");CHECK(r.state==1 && sameResult(&second,&r,kind) && builds(&r,kind)==3);releaseResult(&r);xlsWorkerDestroy(w);releaseResult(&first);releaseResult(&second);
 }
 xlsContextRelease(a);xlsContextRelease(b);xlsTextRelease(text);xrtFree(dep);xrtFree(project);clear(&f);return 1;
}
static int cursorRootRoundtrip(void)
{
 fixture f={0};CHECK(setup(&f));char *dep=xrtPathJoin(f.root,"cursor_dep.xl"),*project=xrtPathJoin(f.root,"roundtrip.xlp");CHECK(dep && project);
 const char *disk="import cursor_dep\nfunc main(...) as int\n return cursor_dep.value()\nend\n",
  *overlay="import cursor_dep\nfunc main(...) as int\n return cursor_dep.value()+42\nend\n",
  *changed="import cursor_dep\nfunc main(...) as int\n return cursor_dep.value()+99\nend\n",
  *body="func pick_dep(int left,string right) as int\n return left\nend\nexport func value() as int\n int unique_dep=pick_dep(7,\"hi\")\n return unique_dep\nend\n";
 xls_text *text=xlsTextCreate(body,strlen(body),1024*1024,NULL),*openText=xlsTextCreate(overlay,strlen(overlay),1024*1024,NULL);CHECK(text && openText);
 xls_analysis_document docs[]={{"dep",dep,text,99,1},{"root",f.paths[0],openText,501,1}};
 xls_context_spec spec={.kind=XLS_CONTEXT_PROJECT,.project=project,.configuration="debug",.entry=f.paths[0],.directory=f.root,.analysisProfile="worker-cursor-roundtrip",.targetKind="exe"};
 xls_context* context=xlsContextCreate(&spec,1024*1024,NULL);CHECK(context);
 for(unsigned kind=COMPLETION_KIND;kind<=SIGNATURE_KIND;++kind){
  CHECK(writeSource(f.paths[0],disk));xls_worker* w=xlsWorkerCreate(NULL,4);CHECK(w);
  fixture_result first=query(w,kind,context,docs,1,NULL,"dep");CHECK(first.state==1 && builds(&first,kind)==1 && first.cache.sessions==1);
  fixture_result opened=query(w,kind,context,docs,2,"root","dep");CHECK(opened.state==1 && builds(&opened,kind)==2 && !sameResult(&first,&opened,kind));
  CHECK(parity(&opened,kind,context,docs,2,"root","dep"));
  fixture_result r=query(w,kind,context,docs,1,NULL,"dep");
  CHECK(r.state==1 && builds(&r,kind)==2 && hits(&r,kind)==1 && sameResult(&first,&r,kind));
  CHECK(r.cache.sessions==1 && r.cache.pruned>=1 && parity(&r,kind,context,docs,1,NULL,"dep"));releaseResult(&r);
  /* Retention is not freshness: disk changes while the entry is overlaid
     must invalidate the saved disk result on its next actual use. */
  r=query(w,kind,context,docs,2,"root","dep");CHECK(r.state==1 && builds(&r,kind)==3);releaseResult(&r);
  CHECK(writeSource(f.paths[0],changed));r=query(w,kind,context,docs,1,NULL,"dep");
  CHECK(r.state==1 && builds(&r,kind)==4 && !sameResult(&first,&r,kind));
  CHECK(parity(&r,kind,context,docs,1,NULL,"dep"));uint64_t invalidations=kind==COMPLETION_KIND?r.completions.invalidations:r.signatures.invalidations;CHECK(invalidations==1);releaseResult(&r);
  CHECK(writeSource(f.paths[0],changed));r=query(w,kind,context,docs,1,NULL,"dep");
  CHECK(r.state==1 && builds(&r,kind)==5 && (kind==COMPLETION_KIND?r.completions.invalidations:r.signatures.invalidations)==invalidations+1);releaseResult(&r);
  ++docs[0].identity;r=query(w,kind,context,docs,1,NULL,"dep");CHECK(r.state==1 && builds(&r,kind)==6 && r.cache.sessions==1 && parity(&r,kind,context,docs,1,NULL,"dep"));releaseResult(&r);
  xlsWorkerDestroy(w);releaseResult(&first);releaseResult(&opened);
  /* A one-slot cache remains bounded and may legitimately rebuild. */
  w=xlsWorkerCreateWithCache(NULL,4,&(xls_worker_cache_limits){1,64u*1024u*1024u});CHECK(w);
  first=query(w,kind,context,docs,1,NULL,"dep");opened=query(w,kind,context,docs,2,"root","dep");r=query(w,kind,context,docs,1,NULL,"dep");
  CHECK(first.state==1 && opened.state==1 && r.state==1 && builds(&r,kind)==3 && r.cache.sessions==1 && r.cache.sessionLimit==1);releaseResult(&first);releaseResult(&opened);releaseResult(&r);xlsWorkerDestroy(w);
 }
 xlsContextRelease(context);xlsTextRelease(text);xlsTextRelease(openText);xrtFree(dep);xrtFree(project);clear(&f);return 1;
}
static int zeroOpenedChecks(void)
{
 fixture f={0};CHECK(setup(&f));char* dep=xrtPathJoin(f.root,"closedmod.xl");CHECK(dep);
 const char* disk="import closedmod\nfunc main(...) as int\n return closedmod.value()\nend\n";
 CHECK(writeSource(dep,"export func value() as int\n return 1\nend\n") && writeSource(f.paths[0],disk) && writeSource(f.paths[2],disk));
 xls_context_spec spec={.kind=XLS_CONTEXT_XLANG,.entry=f.paths[0],.directory=f.root,.analysisProfile="worker-headless-fixture",.targetKind="exe"};xls_context* a=xlsContextCreate(&spec,1024*1024,NULL);spec.entry=f.paths[2];xls_context* b=xlsContextCreate(&spec,1024*1024,NULL);xls_worker* w=xlsWorkerCreate(NULL,4);CHECK(a && b && w);
 CHECK(!xlsWorkerCheck(w,NULL,0,NULL) && !xlsWorkerCheckInContext(w,a,NULL,0,"missing") && !xlsWorkerFolding(w,NULL,0,NULL,10) && !xlsWorkerSyntax(w,NULL,0,NULL));
 CHECK(!xlsWorkerCompletionInContext(w,a,NULL,0,NULL,"missing",0) && !xlsWorkerSignatureInContext(w,a,NULL,0,NULL,"missing",0));
 fixture_result first=query(w,CHECK_KIND,a,NULL,0,NULL,NULL),same=query(w,CHECK_KIND,a,NULL,0,NULL,NULL),other=query(w,CHECK_KIND,b,NULL,0,NULL,NULL);
 CHECK(first.state==XLS_QUERY_READY && first.check && xlsSemanticCheckInfo(first.check).accepted && same.check==first.check && same.checks.builds==1 && same.checks.hits>first.checks.hits);
 CHECK(other.state==XLS_QUERY_READY && other.check && other.check!=first.check && other.checks.builds==2 && parity(&first,CHECK_KIND,a,NULL,0,NULL,NULL) && parity(&other,CHECK_KIND,b,NULL,0,NULL,NULL));
 CHECK(writeSource(dep,"export func value() as int\n return 2\nend\n"));fixture_result changed=query(w,CHECK_KIND,a,NULL,0,NULL,NULL);
 CHECK(changed.state==XLS_QUERY_READY && changed.check && changed.check!=first.check && changed.checks.builds==3 && !xlsSemanticCheckValidate(first.check) && parity(&changed,CHECK_KIND,a,NULL,0,NULL,NULL));
 releaseResult(&changed);releaseResult(&first);releaseResult(&same);releaseResult(&other);xlsWorkerDestroy(w);xlsContextRelease(a);xlsContextRelease(b);xrtFree(dep);clear(&f);return 1;
}
static int retire(xls_worker* worker,uint64_t through)
{
 xfuture* future=xlsWorkerRetireEditorsThrough(worker,through);
 int okay=future && xrtFutureWaitFor(future,15000000)==XWAIT_OK && xrtFutureState(future)==XFUTURE_RESOLVED;
 xrtFutureDestroy(future);return okay;
}
static enum xls_query_state syntax(xls_worker* worker,const xls_analysis_document* doc,
    xls_analysis_snapshot* snapshot,xls_session_stats* stats)
{
 xevent event;
 if(!xrtEventInit(&event,false,false))return XLS_QUERY_FAILED;
 xls_query* q=xlsWorkerSyntax(worker,doc,1,doc->key);
 enum xls_query_state state=XLS_QUERY_FAILED;
 if(q && xlsQuerySetWake(q,notify,&event) && xrtEventWaitFor(&event,15000000)==XWAIT_OK)
  state=xlsQueryResult(q,snapshot,stats,NULL);
 xlsQueryDestroy(q);xrtEventUnit(&event);return state;
}
static void freeProjection(void* value){xrtFree(value);}
static xls_projection* makeProjection(xls_semantic_check* check)
{
 int* value=xrtMalloc(sizeof(*value));
 if(!value)return NULL;
 *value=42;
 xls_projection* result=xlsProjectionCreate(check,"key",3,value,sizeof(*value),freeProjection);
 if(!result)xrtFree(value);
 return result;
}
static int editorRetirement(void)
{
 fixture f={0};CHECK(setup(&f) && writeSource(f.paths[2],sourceA));
 xls_context_spec spec={.kind=XLS_CONTEXT_XLANG,.entry=f.paths[2],.directory=f.root,.analysisProfile="retirement",.targetKind="exe"};
 xls_context* context=xlsContextCreate(&spec,1024*1024,NULL);xls_worker* worker=xlsWorkerCreate(NULL,8);CHECK(context && worker);
 xls_projection_store* store=xlsWorkerProjectionStore(worker);CHECK(store);
 xls_analysis_document old=f.docs[0],reopened=f.docs[0];reopened.identity+=2;
 fixture_result disk=query(worker,CHECK_KIND,context,NULL,0,NULL,NULL);
 fixture_result held[3];
 for(unsigned kind=0;kind<3;++kind){held[kind]=query(worker,kind,NULL,&old,1,old.key,old.key);CHECK(held[kind].state==XLS_QUERY_READY);}
 CHECK(disk.state==XLS_QUERY_READY && held[SIGNATURE_KIND].cache.sessions==4);
 xls_analysis_snapshot oldSyntax={0},newSyntax={0},found={0};xls_session_stats stats={0};
 CHECK(syntax(worker,&old,&oldSyntax,&stats)==XLS_QUERY_READY && stats.documents==1);
 xls_projection* heldView=makeProjection(held[CHECK_KIND].check);CHECK(heldView);
 uint64_t revision=xlsProjectionRetireOther(store,held[CHECK_KIND].check);CHECK(revision);
 heldView=xlsProjectionPublishAt(store,heldView,revision);
 CHECK(retire(worker,old.identity+1));
 CHECK(!xlsProjectionAcquire(store,held[CHECK_KIND].check,"key",3));
 CHECK(*(int*)xlsProjectionValue(heldView)==42);
 xls_projection* late=makeProjection(held[CHECK_KIND].check);CHECK(late);
 CHECK(xlsProjectionPublishAt(store,late,revision)==late);
 CHECK(!xlsProjectionAcquire(store,held[CHECK_KIND].check,"key",3));xlsProjectionRelease(late);
 CHECK(syntax(worker,&old,&found,&stats)==XLS_QUERY_CANCELLED);
 for(unsigned kind=0;kind<3;++kind){
  fixture_result result=query(worker,kind,NULL,&old,1,old.key,old.key);
  CHECK(result.state==XLS_QUERY_CANCELLED);releaseResult(&result);
 }
 fixture_result same=query(worker,CHECK_KIND,context,NULL,0,NULL,NULL);
 CHECK(same.check==disk.check && same.cache.sessions==1 && same.cache.pruned==3);releaseResult(&same);
 xls_projection* diskView=makeProjection(disk.check);CHECK(diskView);
 CHECK(xlsProjectionPublish(store,diskView)==diskView && retire(worker,old.identity+1));
 xls_projection* view=xlsProjectionAcquire(store,disk.check,"key",3);CHECK(view==diskView);
 xlsProjectionRelease(view);xlsProjectionRelease(diskView);
 fixture_result fresh=query(worker,CHECK_KIND,NULL,&reopened,1,reopened.key,reopened.key);
 CHECK(fresh.state==XLS_QUERY_READY && fresh.check!=held[CHECK_KIND].check);
 CHECK(syntax(worker,&reopened,&newSyntax,&stats)==XLS_QUERY_READY && newSyntax.syntax!=oldSyntax.syntax && stats.documents==1);
 xls_projection* current=makeProjection(fresh.check);CHECK(current);
 revision=xlsProjectionRetireOther(store,fresh.check);CHECK(revision);
 CHECK(xlsProjectionPublishAt(store,current,revision)==current);
 CHECK(!xlsProjectionRetireOther(store,held[CHECK_KIND].check));
 CHECK(retire(worker,old.identity+1));
 view=xlsProjectionAcquire(store,fresh.check,"key",3);CHECK(view==current);xlsProjectionRelease(view);
 same=query(worker,CHECK_KIND,NULL,&reopened,1,reopened.key,reopened.key);
 CHECK(same.check==fresh.check);releaseResult(&same);
 CHECK(syntax(worker,&reopened,&found,&stats)==XLS_QUERY_READY && found.syntax==newSyntax.syntax);
 xlsSyntaxRelease(found.syntax);xlsSyntaxRelease(newSyntax.syntax);xlsSyntaxRelease(oldSyntax.syntax);
 xlsProjectionRelease(current);xlsProjectionRelease(heldView);
 for(unsigned kind=0;kind<3;++kind){
  CHECK(parity(&held[kind],kind,NULL,&old,1,old.key,old.key));releaseResult(&held[kind]);
 }
 releaseResult(&fresh);releaseResult(&disk);xlsWorkerDestroy(worker);xlsContextRelease(context);clear(&f);return 1;
}
int main(void)
{
 if(!switching() || !evictionAndBudget() || !history() || !contexts() || !diskGuards() || !closedEntries() || !cursorRootRoundtrip() || !zeroOpenedChecks() || !editorRetirement())return 1;
 printf("analysis_worker_cache_test passed: %u checks;three semantic kinds,full fresh AST/typed IR and JSON parity,switching/LRU/budget/current-stream versions,editor retirement,context equality and held lifetime.\n",checks);return 0;
}
