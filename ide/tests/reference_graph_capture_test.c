#define main referenceCaptureOriginalMain
#include "reference_capture_test.c"
#undef main
#undef CHECK
#define CHECK(v) do{++checks;if(!(v)){fprintf(stderr,"reference_graph_capture_test:%d:%s\n",__LINE__,#v);return 0;}}while(0)
static int graphCaptureRun(void)
{
 char* dir=xrtPathAbs("build/reference-graph-capture");CHECK(dir && xrtDirCreateAll(dir));char *entry=xrtPathJoin(dir,"入口😀.xl"),*dep=xrtPathJoin(dir,"dep.xl"),*compiler=xrtPathJoin(dir,"absent-xl.exe"),*unusedPath=xrtPathJoin(dir,"unused.xl");CHECK(entry && dep && compiler && unusedPath);
 const char* body="\xef\xbb\xbf" "import dep\r\nclass Child extends dep.Base\r\n override func read() as int\r\n return 2\r\n end\r\nend\r\nfunc through(dep.Reader value) as int\r\n return value.read()\r\nend\r\nfunc main(...) as int\r\n return through(Child())\r\nend\r\n";
 const char* lib="\xef\xbb\xbf" "export protocol Reader\r\n func read() as int\r\nend\r\nexport class Base\r\n virtual func read() as int\r\n return 1\r\n end\r\nend\r\n";
 CHECK(writeText(entry,body) && writeText(dep,lib));xls_context_spec spec={.kind=XLS_CONTEXT_XLANG,.entry=entry,.directory=dir,.analysisProfile="xlang-ls/compiler-xrt-v1",.targetKind="exe"};xls_context* context=xlsContextCreate(&spec,16u*1024u*1024u,NULL);xide_toolchains* cache=xideToolchainsCreate();xls_worker* actor=xlsWorkerCreate(NULL,8);CHECK(context && cache && actor);
 xls_text* text=xlsTextCreate(body,strlen(body),strlen(body),NULL);char* unused=xrtMalloc(512u*1024u);CHECK(text && unused);memset(unused,' ',512u*1024u);xls_text* other=xlsTextCreate(unused,512u*1024u,512u*1024u,NULL);xrtFree(unused);CHECK(other);xls_analysis_document docs[]={{"entry",entry,text,1,1},{"unused",unusedPath,other,2,1}};
 int line,column;CHECK(xideLspOffsetToPosition(body,(int)(strstr(body,"read()")-body),&line,&column));xide_model_error error={0};xide_language_analysis_options options={.nativeBackend=1};xls_check_stats before,after;xls_worker_cache_stats sessions;xide_navigation_work navigation;xide_reference_graph* graph=NULL;
 xide_language_check* q=xideLanguageCheckStartReferenceCapture(context,cache,compiler,actor,docs,2,"entry",entry,line,column,&options,&error);CHECK(q && ready(q,XIDE_CHECK_READY) && !xideLanguageCheckCaptureReferenceGraph(q,&graph) && !graph);CHECK(xideLanguageCheckReferenceWork(q,&before,&sessions,&navigation) && before.builds==1);xideLanguageCheckDestroy(q);
 xide_reference_key* heldKey=NULL;xide_language_input_guard* heldGuard=NULL;
 for(size_t i=0;i<2;++i){hashBytes=0;q=xideLanguageCheckStartFamilyCapture(context,cache,compiler,actor,docs,2,"entry",entry,line,column,&options,&error);CHECK(q && ready(q,XIDE_CHECK_READY));xide_reference_shard* shard=NULL;xide_reference_key* key=NULL;xide_reference_graph* captured=NULL;CHECK(xideLanguageCheckCaptureReferences(q,&shard,&key) && shard && key && xideLanguageCheckCaptureReferenceGraph(q,&captured) && captured);xide_reference_shard* shared=xideSemanticReferenceGraphRetainShard(captured);CHECK(shared==shard);xideSemanticReferenceShardRelease(shared);
  CHECK(xideLanguageCheckReferenceWork(q,&after,&sessions,&navigation) && after.builds==before.builds && after.hits>before.hits && navigation.hit==1 && !navigation.built);before=after;
  enum xide_reference_family_error why;xide_reference_family* f=xideSemanticReferenceGraphFamily(captured,key,0,NULL,NULL,&why);xide_reference_family_info info;CHECK(f && xideSemanticReferenceFamilyInfo(f,&info) && info.members==3 && info.sources==2 && info.kinds==3);xideSemanticReferenceFamilyRelease(f);
  xide_language_input_guard* guard=xideLanguageCheckCaptureInputGuard(q,&error);CHECK(guard && xideLanguageInputGuardValidate(guard,NULL,NULL,&error));xvalue* result=xideLanguageCheckResult(q);CHECK(result && !get(result,"analysis") && !get(result,"documents") && !get(result,"diagnostics") && hashBytes<65536);xrtValueRelease(result);
  if(i){graph=captured;heldKey=key;heldGuard=guard;xideLanguageCheckCancel(q);xide_reference_graph* denied=NULL;CHECK(!xideLanguageCheckCaptureReferenceGraph(q,&denied) && !denied);}else{xideSemanticReferenceGraphRelease(captured);xideSemanticReferenceKeyRelease(key);xideLanguageInputGuardRelease(guard);}
  xideLanguageCheckDestroy(q);xideSemanticReferenceShardRelease(shard);
 }
 CHECK(writeText(dep,"func broken(\n") && !xideLanguageInputGuardValidate(heldGuard,NULL,NULL,&error));q=xideLanguageCheckStartFamilyCapture(context,cache,compiler,actor,docs,2,"entry",NULL,0,0,&options,&error);CHECK(q && ready(q,XIDE_CHECK_READY) && xideLanguageCheckReferenceSourceRejected(q));xide_reference_graph* rejected=NULL;CHECK(!xideLanguageCheckCaptureReferenceGraph(q,&rejected) && !rejected);xideLanguageCheckDestroy(q);
 CHECK(writeText(dep,lib));q=xideLanguageCheckStartFamilyCapture(context,cache,compiler,actor,docs,2,"entry",NULL,0,0,&options,&error);CHECK(q && ready(q,XIDE_CHECK_READY));xide_reference_shard* shard=NULL;xide_reference_key* noKey=NULL;CHECK(xideLanguageCheckCaptureReferences(q,&shard,&noKey) && shard && !noKey && xideLanguageCheckCaptureReferenceGraph(q,&rejected) && rejected);xideLanguageCheckDestroy(q);xideSemanticReferenceShardRelease(shard);xideSemanticReferenceGraphRelease(rejected);
 q=xideLanguageCheckStartFamilyCapture(context,cache,compiler,actor,docs,2,"entry",entry,line,column,&options,&error);CHECK(q);xideLanguageCheckCancel(q);CHECK(!xideLanguageCheckCaptureReferenceGraph(q,&rejected) && !rejected);xideLanguageCheckDestroy(q);
 xlsWorkerDestroy(actor);xideToolchainsDestroy(cache);xlsContextRelease(context);xlsTextRelease(text);xlsTextRelease(other);
 enum xide_reference_family_error why;xide_reference_family* f=xideSemanticReferenceGraphFamily(graph,heldKey,0,NULL,NULL,&why);xide_reference_family_info info;CHECK(f && xideSemanticReferenceFamilyInfo(f,&info) && info.members==3);xideSemanticReferenceFamilyRelease(f);xideSemanticReferenceGraphRelease(graph);xideSemanticReferenceKeyRelease(heldKey);xideLanguageInputGuardRelease(heldGuard);
 xrtFree(entry);xrtFree(dep);xrtFree(compiler);xrtFree(unusedPath);xrtFree(dir);return 1;
}
static int callGraphCaptureRun(void)
{
 char* dir=xrtPathAbs("build/call-graph-capture");
 CHECK(dir && xrtDirCreateAll(dir));
 char *entry=xrtPathJoin(dir,"入口😀.xl"), *dep=xrtPathJoin(dir,"dep.xl");
 char* compiler=xrtPathJoin(dir,"absent-xl.exe");
 CHECK(entry && dep && compiler);
 const char* body="\xef\xbb\xbf"
  "import dep\r\n"
  "func main(...) as int\r\n"
  " auto callback = dep.only\r\n"
  " auto thunk = func() as int => dep.only(11)\r\n"
  " auto worker = dep.Worker()\r\n"
  " string 文本 = \"😀\"; return dep.pick(1)+dep.pick(2)+dep.pick(文本)+worker.run()+thunk()\r\n"
  "end\r\n";
 const char* lib="\xef\xbb\xbf"
  "export func only(int value) as int\r\n return value\r\nend\r\n"
  "export func pick(int value) as int\r\n"
  " if value > 0\r\n  return pick(value-1)\r\n end\r\n return 0\r\nend\r\n"
  "export func pick(string text) as int\r\n return 7\r\nend\r\n"
  "export class Worker\r\n func run() as int\r\n return pick(3)\r\n end\r\nend\r\n";
 CHECK(writeText(entry,body) && writeText(dep,lib));
 xls_context_spec spec={.kind=XLS_CONTEXT_XLANG,.entry=entry,.directory=dir,
  .analysisProfile="xlang-ls/compiler-xrt-v1",.targetKind="exe"};
 xls_context* context=xlsContextCreate(&spec,16u*1024u*1024u,NULL);
 xide_toolchains* cache=xideToolchainsCreate();
 xls_worker* actor=xlsWorkerCreate(NULL,8);
 xls_text* text=xlsTextCreate(body,strlen(body),strlen(body),NULL);
 CHECK(context && cache && actor && text);
 xls_analysis_document doc={"entry",entry,text,1,1};
 xide_language_analysis_options options={.nativeBackend=1};
 xide_model_error error={0};
 int line,column;
 const char* pick=strstr(body,"pick(1)");
 CHECK(pick && xideLspOffsetToPosition(body,(int)(pick-body),&line,&column));
 xide_language_check* q=xideLanguageCheckStartReferenceCapture(context,cache,compiler,actor,&doc,1,"entry",entry,line,column,&options,&error);
 xls_check_stats cold,warm;
 xls_worker_cache_stats sessions;
 xide_navigation_work navigation;
 xide_call_graph* graph=NULL;
 CHECK(q && ready(q,XIDE_CHECK_READY) && !xideLanguageCheckCaptureCallGraph(q,&graph) && !graph);
 CHECK(xideLanguageCheckReferenceWork(q,&cold,&sessions,&navigation) && cold.builds==1);
 xideLanguageCheckDestroy(q);

 q=xideLanguageCheckStartCallCapture(context,cache,compiler,actor,&doc,1,"entry",entry,line,column,&options,&error);
 CHECK(q && ready(q,XIDE_CHECK_READY) && xideLanguageCheckCaptureCallGraph(q,&graph));
 CHECK(xideLanguageCheckReferenceWork(q,&warm,&sessions,&navigation) &&
       warm.builds==cold.builds && warm.hits>cold.hits && navigation.hit==1);
 xide_reference_shard* shard=NULL;
 xide_reference_key* key=NULL;
 CHECK(xideLanguageCheckCaptureReferences(q,&shard,&key) && shard && key);
 xide_reference_shard* shared=xideSemanticCallGraphRetainShard(graph);
 CHECK(shared==shard);
 xideSemanticReferenceShardRelease(shared);
 xideSemanticReferenceShardRelease(shard);
 xide_language_input_guard* guard=xideLanguageCheckCaptureInputGuard(q,&error);
 CHECK(guard && xideLanguageInputGuardValidate(guard,NULL,NULL,&error));
 xideLanguageCheckCancel(q);
 xide_call_graph* denied=NULL;
 CHECK(!xideLanguageCheckCaptureCallGraph(q,&denied) && !denied);
 xideLanguageCheckDestroy(q);

 q=xideLanguageCheckStartCallCapture(context,cache,compiler,actor,NULL,0,NULL,NULL,0,0,&options,&error);
 CHECK(q && ready(q,XIDE_CHECK_READY));
 xide_reference_key* noKey=NULL;
 CHECK(xideLanguageCheckCaptureCallGraph(q,&denied) && denied &&
       xideLanguageCheckCaptureReferences(q,&shard,&noKey) && shard && !noKey);
 xideSemanticReferenceShardRelease(shard);
 xideSemanticCallGraphRelease(denied);
 xideLanguageCheckDestroy(q);
 CHECK(writeText(dep,"func unfinished(\r\n") && !xideLanguageInputGuardValidate(guard,NULL,NULL,&error));
 q=xideLanguageCheckStartCallCapture(context,cache,compiler,actor,&doc,1,"entry",entry,line,column,&options,&error);
 CHECK(q && ready(q,XIDE_CHECK_READY) && xideLanguageCheckReferenceSourceRejected(q));
 denied=NULL;
 CHECK(!xideLanguageCheckCaptureCallGraph(q,&denied) && !denied);
 xideLanguageCheckDestroy(q);
 xlsWorkerDestroy(actor);
 xideToolchainsDestroy(cache);
 xlsContextRelease(context);
 xlsTextRelease(text);

 xide_call_graph_info info;
 CHECK(xideSemanticCallGraphInfo(graph,&info) && info.items==5 && info.calls==6 && info.bytes>info.ownedBytes);
 size_t main=SIZE_MAX,integer=SIZE_MAX,string=SIZE_MAX,method=SIZE_MAX,only=SIZE_MAX;
 for(size_t i=0;i<info.items;++i){
  xide_call_item item;
  CHECK(xideSemanticCallGraphItem(graph,i,&item));
  CHECK(item.range.start.offset<item.selection.start.offset &&
        item.range.end.offset>=item.selection.end.offset);
  if(item.name.Size==4 && !memcmp(item.name.Data,"main",4)){
   CHECK(xidePathLexicalEqual(item.path,entry) && item.kind==12 && item.selection.start.line==1);
   main=i;
  }else{
   CHECK(xidePathLexicalEqual(item.path,dep));
   if(item.name.Size==3 && !memcmp(item.name.Data,"run",3)){CHECK(item.kind==6);method=i;}
   else if(item.name.Size==4 && !memcmp(item.name.Data,"only",4))only=i;
   else if(item.name.Size==4 && !memcmp(item.name.Data,"pick",4)){
    CHECK(item.kind==12);
    if(item.selection.start.line==3)integer=i;
    else if(item.selection.start.line==9)string=i;
   }
  }
 }
 CHECK(main<info.items && integer<info.items && string<info.items && method<info.items && only<info.items);
 size_t found=SIZE_MAX;
 CHECK(xideSemanticCallGraphFind(graph,key,&found)==XIDE_REFERENCE_MATCH && found==integer);
 xide_call_view calls;
 CHECK(xideSemanticCallGraphCalls(graph,main,0,&calls) && calls.count==4);
 unsigned overloads[2]={0};
 for(size_t i=0;i<calls.count;++i){
  xide_call_site site;
  CHECK(xideSemanticCallGraphCallAt(&calls,i,&site) && site.from==main &&
        site.range.start.line==line && site.range.end.line==line);
  if(site.to==integer){
   int occurrenceLine,start,end;
   const char* spelling=overloads[0] ? strstr(body,"dep.pick(2)") : strstr(body,"dep.pick(1)");
   CHECK(spelling && xideLspOffsetToPosition(body,(int)(spelling-body),&occurrenceLine,&start) &&
         xideLspOffsetToPosition(body,(int)(spelling-body+strlen("dep.pick(1)")),&occurrenceLine,&end));
   CHECK(site.range.start.character==start && site.range.end.character==end);
   ++overloads[0];
  }else if(site.to==string)++overloads[1];
  else CHECK(site.to==method);
 }
 CHECK(overloads[0]==2 && overloads[1]==1);
 CHECK(xideSemanticCallGraphCalls(graph,only,1,&calls) && !calls.count);
 CHECK(xideSemanticCallGraphCalls(graph,integer,1,&calls) && calls.count==4);
 unsigned fromMain=0,recursive=0,fromMethod=0;
 for(size_t i=0;i<calls.count;++i){
  xide_call_site site;
  CHECK(xideSemanticCallGraphCallAt(&calls,i,&site) && site.to==integer);
  fromMain+=site.from==main;
  recursive+=site.from==integer;
  fromMethod+=site.from==method;
 }
 CHECK(fromMain==2 && recursive==1 && fromMethod==1);
 xideLanguageInputGuardRelease(guard);
 xideSemanticCallGraphRelease(graph);
 xideSemanticReferenceKeyRelease(key);
 xrtFree(entry);xrtFree(dep);xrtFree(compiler);xrtFree(dir);
 return 1;
}

int main(void)
{
 if(!graphCaptureRun() || !callGraphCaptureRun())return 1;
 printf("reference_graph_capture_test passed: %u checks; detached reference/call graphs, exact and keyless checks, overloads, method, recursion, UTF-16, anonymous boundary, warm analysis reuse and guard rejection\n",checks);
 return 0;
}
