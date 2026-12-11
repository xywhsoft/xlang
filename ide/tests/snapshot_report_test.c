#include "analysis_test_clock.h"
/* Exercise the actual untrusted source-report boundary in both XRT owners.
   The test owns this implementation; omit language_snapshot.o when linking. */
#include "app_xrt.h"
#include "platform/path.h"
static unsigned fixtureHashes;
static unsigned fixturePathKeys;
static size_t fixtureStreamBytes;
static bool snapshotHash(const void* data,size_t size,void* digest)
{ ++fixtureHashes; return xrtSha256(data,size,digest); }
static bool snapshotHashUpdate(xsha256* hash,const void* data,size_t size)
{ fixtureStreamBytes+=size; return xrtSha256Update(hash,data,size); }
static xide_path_key* snapshotPathKey(const char* path)
{ ++fixturePathKeys; return xidePathLexicalKey(path); }
#define xrtSha256 snapshotHash
#define xrtSha256Update snapshotHashUpdate
#ifdef _WIN32
#undef xidePathLexicalKey
#endif
#define xidePathLexicalKey snapshotPathKey
#include "../src/services/language_snapshot.c"
#undef xidePathLexicalKey
#undef xrtSha256
#undef xrtSha256Update

static unsigned fixtureChecks;
#define CHECK(v) do { ++fixtureChecks; if(!(v)) { fprintf(stderr,"snapshot_report_test:%d: %s\n",__LINE__,#v); return 0; } } while(0)
static xvalue* fixtureReport(const char* path,const char* text)
{
 size_t size=strlen(text),skip=size>=3 && !memcmp(text,"\xef\xbb\xbf",3) ? 3 : 0;
 unsigned char digest[32];char hex[65];
 if(!xrtSha256(text+skip,size-skip,digest)) return NULL;
 for(int i=0;i<32;++i) snprintf(hex+2*i,3,"%02x",digest[i]);
 xvalue *raw=xrtValueObject(),*report=xrtValueObject(),*files=xrtValueArray(),*file=xrtValueObject(),*resolution=xrtValueObject();
 int okay=raw && report && files && file && resolution &&
  put(file,"path",xrtValueString(sv(path))) && put(file,"origin",xrtValueString(sv("overlay"))) && put(file,"kind",xrtValueInt(1)) &&
  put(file,"textSize",xrtValueInt((int64)(size-skip))) && put(file,"rawSize",xrtValueInt((int64)(size-skip))) &&
  put(file,"textSha256",xrtValueString(sv(hex))) && put(file,"rawSha256",xrtValueString(sv(hex))) && xrtValueArrayAppend(files,file) &&
  put(report,"schema",xrtValueInt(1)) && put(report,"scope",xrtValueString(sv("loaded-sources-and-manifests"))) && put(report,"complete",xrtValueBool(true)) &&
  put(report,"error",xrtValueString(sv(""))) && put(report,"errorFile",xrtValueString(sv(""))) && xrtValueObjectSet(report,sv("files"),files) &&
  put(resolution,"schema",xrtValueInt(1)) && put(resolution,"scope",xrtValueString(sv("xlang-import-resolution"))) &&
  put(resolution,"probes",xrtValueArray()) && put(resolution,"packagePathObserved",xrtValueBool(false)) && put(resolution,"XLANG_PACKAGE_PATH",xrtValueNull()) &&
  xrtValueObjectSet(raw,sv("sourceReport"),report) && xrtValueObjectSet(raw,sv("resolutionReport"),resolution);
 xrtValueRelease(report);xrtValueRelease(files);xrtValueRelease(file);xrtValueRelease(resolution);
 if(!okay) {xrtValueRelease(raw);return NULL;}return raw;
}
static int fixtureSource(const char* text,const char* normalizedText)
{
 char* path=xrtPathAbs("snapshot-report-source.xl");CHECK(path);
 xvalue* valid=fixtureReport(path,text);CHECK(valid);
 xide_language_snapshot input={path,text,7};xide_language_check q={.path=path,.snapshots=&input,.snapshotCount=1};xide_model_error error={0};
 CHECK(xideLanguageCheckPackagePath(&q.packagePath,&error));
 const char* wrong="0000000000000000000000000000000000000000000000000000000000000000";
 for(int mode=0;mode<19;++mode) {
  xvalue* raw=xrtValueDeepClone(valid);CHECK(raw);xvalue* file=xrtValueArrayGet(get(get(raw,"sourceReport"),"files"),0);
  if(mode==1 || mode==3) CHECK(put(file,"textSha256",xrtValueString(sv(wrong))));
  if(mode==2 || mode==3) CHECK(put(file,"rawSha256",xrtValueString(sv(wrong))));
  if(mode==4) CHECK(xrtValueObjectRemove(file,sv("textSha256")));
  if(mode==5) CHECK(xrtValueObjectRemove(file,sv("rawSha256")));
  if(mode==6) CHECK(put(file,"textSha256",xrtValueNull()));
  if(mode==7) CHECK(put(file,"rawSha256",xrtValueInt(0)));
  if(mode==8) CHECK(put(file,"rawSha256",xrtValueString(sv(""))));
  if(mode==9) CHECK(put(file,"textSha256",xrtValueString((xstrview){"abc\0def",7})));
  if(mode==10) {char upper[65];memcpy(upper,string(get(file,"textSha256")),65);for(int i=0;i<64;++i) if(upper[i]>='a' && upper[i]<='f') upper[i]-='a'-'A';CHECK(put(file,"textSha256",xrtValueString(sv(upper))) && put(file,"rawSha256",xrtValueString(sv(upper))));}
  if(mode==11) CHECK(put(file,"rawSize",xrtValueInt(-1)));
  if(mode==12) CHECK(put(file,"textSize",xrtValueInt(8u*1024u*1024u+1u)));
  if(mode==13) CHECK(put(file,"kind",xrtValueInt(2)));
  if(mode==14) CHECK(put(file,"origin",xrtValueString(sv("disk"))));
  if(mode==15) CHECK(put(file,"rawSha256",xrtValueString(sv("fffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff"))));
  if(mode==16) CHECK(put(file,"rawSha256",xrtValueArray()));
  if(mode==17) CHECK(put(file,"textSha256",xrtValueString(sv("zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz"))) && put(file,"rawSha256",xrtValueString(sv("zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz"))));
  if(mode==18) CHECK(put(file,"path",xrtValueString(sv("relative.xl"))));
  source_graph graph={0};memset(&error,0,sizeof(error));int okay=loadGraph(&q,raw,&graph,&error);
  CHECK(okay==(mode==0));
  if(okay) {size_t skip=strlen(text)>=3 && !memcmp(text,"\xef\xbb\xbf",3) ? 3 : 0;CHECK(graph.count==1 && graph.items[0].overlay==0 && !strcmp(graph.items[0].original,text+skip) && !strcmp(graph.items[0].text,normalizedText));}
  clearGraph(&graph);xrtValueRelease(raw);
 }
 free(q.packagePath);xrtValueRelease(valid);xrtFree(path);return 1;
}
#ifdef XLS_COMPILER_XRT
#include "analysis/frontend_context.h"
#include "src/compile/xl6_source_report.h"
typedef struct { size_t polls,stop; } fixture_native_recheck;
static int cancelNativeRecheck(void* user)
{
 fixture_native_recheck* check=user;
 return ++check->polls==check->stop;
}
static int fixtureNativeRecheck(void)
{
 char name[128];
 snprintf(name,sizeof(name),"build/native-disk-recheck-%llu-%llu",
  (unsigned long long)xrtThreadCurrentId(),(unsigned long long)xlsTestClockMicros());
 char* directory=xrtPathAbs(name);
 CHECK(directory && xrtDirCreateAll(directory));
 char* path=xrtPathJoin(directory,"source.xl");
 size_t large=3*65536u+7;
 unsigned char* body=malloc(large);
 CHECK(path && body);

 for(int bom=0;bom<2;++bom) for(int empty=0;empty<2;++empty) {
  size_t prefix=bom ? 3u : 0u, size=empty ? prefix : large;
  memset(body,'x',size);
  if(bom)memcpy(body,"\xef\xbb\xbf",prefix);
  if(!empty)memcpy(body+65535,"\xf0\x9f\x98\x80",4);
  CHECK(xrtFileWriteAtomic(path,(xbytesview){body,size}));
  XL6_SourceReport report;
  xl6SourceReportInit(&report);
  size_t captured=0;
  char* text=xl6SourceReportReadText(&report,path,XL6_SOURCE_REPORT_SOURCE,&captured);
  CHECK(text && captured==size-prefix && !memcmp(text,body+prefix,captured));
  xrtFree(text);

  fixture_native_recheck check={0};
  CHECK(xlsFrontendValidateReport(&report,cancelNativeRecheck,&check)==1);
  size_t polls=check.polls;
  CHECK(polls>=(size+65535)/65536+2);
  for(size_t stop=1;stop<=polls;++stop) {
   check=(fixture_native_recheck){.stop=stop};
   CHECK(xlsFrontendValidateReport(&report,cancelNativeRecheck,&check)==-1);
   CHECK(report.complete && check.polls==stop && xl6SourceReportValidate(&report));
  }

  if(!empty) {
   /* Leave the actual file, metadata, and both digests intact. Only the
      last captured byte differs, so revalidation must compare the body. */
   report.items[0].text[captured-1]='y';
   CHECK(!xl6SourceReportValidate(&report) && !report.complete);
  }
  xl6SourceReportFree(&report);
 }
 CHECK(xrtFileDelete(path));
 free(body);xrtFree(path);xrtFree(directory);
 return 1;
}
static int fixtureDiskGroups(void)
{
 struct { const char* raw; const char* text; bool unchanged; } cases[]={
  {"", "", true},
  {"\xef\xbb\xbf", "", true},
  {"// LF\n", "// LF\n", true},
  {"\xef\xbb\xbf// 中文😀\n", "// 中文😀\n", true},
  {"// CR\r", "// CR\n", false},
  {"\xef\xbb\xbf// 中文😀\r\n// mixed\r// LF\n", "// 中文😀\n// mixed\n// LF\n", false},
 };
 char name[128];
 snprintf(name,sizeof(name),"build/snapshot-disk-groups-%llu-%llu",
  (unsigned long long)xrtThreadCurrentId(),(unsigned long long)xlsTestClockMicros());
 char* directory=xrtPathAbs(name);
 CHECK(directory && xrtDirCreateAll(directory));
 char* entry=xrtPathJoin(directory,"main.xl");
 char* dep=xrtPathJoin(directory,"disk_group_dep.xl");
 CHECK(entry && dep);
 const char* body="import disk_group_dep\nfunc main(...) as int\n return 0\nend\n";
 xide_language_snapshot snapshot={entry,body,1};
 xls_semantic_input input={entry,body,strlen(body)};
 xide_language_check q={.path=entry,.snapshots=&snapshot,.snapshotCount=1,.nativeSemantic=1};
 xide_model_error error={0};
 CHECK(xideLanguageCheckPackagePath(&q.packagePath,&error));

 for(size_t i=0;i<sizeof(cases)/sizeof(*cases);++i) {
  CHECK(xrtFileWriteAtomic(dep,(xbytesview){(const unsigned char*)cases[i].raw,strlen(cases[i].raw)}));
  char message[256];
  xls_semantic_check* checked=xlsSemanticCheckCreate(entry,&input,1,1,NULL,NULL,message,sizeof(message));
  CHECK(checked && xlsSemanticCheckInfo(checked).accepted);
  char* json=xlsSemanticCheckReportJson(checked,NULL);
  CHECK(json);
  xvalue* raw=xrtJsonParse(sv(json));xlsSemanticStringFree(json);
  CHECK(raw);
  unsigned char sha[32];size_t length=strlen(cases[i].text);
  CHECK(xrtSha256(cases[i].text,length,sha));
  for(int native=0;native<2;++native) {
   source_graph graph={.checked=native ? xlsSemanticCheckRetain(checked) : NULL};
   CHECK(loadGraph(&q,raw,&graph,&error) && graph.count==2);
   source_item* disk=&graph.items[graph.items[0].overlay<0 ? 0 : 1];
   CHECK(disk->overlay<0 && !strcmp(disk->text,cases[i].text));
   CHECK((disk->text==disk->original)==cases[i].unchanged);
   xvalue* result=xrtValueObject();CHECK(result);
   fixtureHashes=0;
   CHECK(buildDiagnostics(&q,raw,&graph,result,&error));
   CHECK(fixtureHashes==(cases[i].unchanged ? 1u : 2u));
   CHECK(validateGraph(&q,&graph,&error));
   const xvalue* group=xrtValueArrayGet(get(result,"documents"),1);
   int64 size=-1;
   CHECK(formatted(get(group,"origin"),"disk") && xrtValueEqual(get(group,"input"),disk->report));
   CHECK(xrtValueGetInt(get(group,"normalizedSize"),&size) && size==(int64)length);
   CHECK(digestEqual(sha,get(group,"normalizedSha256")));
   xrtValueRelease(result);clearGraph(&graph);
  }
  xrtValueRelease(raw);xlsSemanticCheckDestroy(checked);
 }
 CHECK(xrtFileDelete(dep));
 free(q.packagePath);xrtFree(dep);xrtFree(entry);xrtFree(directory);
 return 1;
}
static int fixtureCaptured(int cursor)
{
 char root[160];snprintf(root,sizeof(root),"build/snapshot-captured-%llu-%llu",(unsigned long long)xrtThreadCurrentId(),(unsigned long long)xlsTestClockMicros());
 char *directory=xrtPathAbs(root),*path=directory ? xrtPathJoin(directory,"entry.xl") : NULL,*dep=directory ? xrtPathJoin(directory,"snapshot_view_dep.xl") : NULL;
 CHECK(directory && path && dep && xrtDirCreateAll(directory));
 const char* dependency="\xef\xbb\xbf" "export func value() as int\r\n return 42\nend\r";
 const char* entry="\xef\xbb\xbf// 中文😀\r\nimport snapshot_view_dep\r\nfunc main(...) as int\r\n return snapshot_view_dep.value()\r\nend\r\n";
 CHECK(xrtFileWriteAtomic(dep,(xbytesview){(const unsigned char*)dependency,strlen(dependency)}));
 xls_semantic_input input={path,entry,strlen(entry)};char message[256];
 size_t at=(size_t)(strstr(entry,".value")-entry)+3-3;
 xls_semantic_check* checked=cursor ? NULL : xlsSemanticCheckCreate(path,&input,1,1,NULL,NULL,message,sizeof(message));
 xls_semantic_completion* completed=cursor ? xlsSemanticCompletionCreate(path,path,at,&input,1,NULL,NULL,message,sizeof(message)) : NULL;
 CHECK(cursor ? completed && xlsSemanticCompletionInfo(completed).available : checked && xlsSemanticCheckInfo(checked).accepted);
 char* report=cursor ? xlsSemanticCompletionJson(completed,NULL) : xlsSemanticCheckReportJson(checked,NULL);CHECK(report);
 xvalue* valid=xrtJsonParse(sv(report));xlsSemanticStringFree(report);CHECK(valid);
 xls_inputs inputs;CHECK((cursor ? xlsSemanticCompletionInputs(completed,&inputs) : xlsSemanticCheckInputs(checked,&inputs)) && inputs.sources==2 && inputs.probes);
 xide_language_snapshot snapshot={path,entry,9};xide_language_check q={.path=path,.snapshots=&snapshot,.snapshotCount=1,.nativeSemantic=1};xide_model_error error={0};
 CHECK(xideLanguageCheckPackagePath(&q.packagePath,&error));
 source_graph plain={0};fixtureHashes=0;CHECK(loadGraph(&q,valid,&plain,&error) && fixtureHashes>0);
 fixtureHashes=0;fixtureStreamBytes=0;
 CHECK(validateGraph(&q,&plain,&error) && !fixtureHashes && fixtureStreamBytes==2*strlen(dependency)-3);
 const char* wrong="0000000000000000000000000000000000000000000000000000000000000000";
 for(int mode=0;mode<13;++mode) {
  xvalue* raw=xrtValueDeepClone(valid);CHECK(raw);
  xvalue* item=xrtValueArrayGet(get(get(raw,"sourceReport"),"files"),0);CHECK(item);
  if(mode==1) CHECK(put(item,"textSha256",xrtValueString(sv(wrong))));
  if(mode==2) CHECK(put(item,"rawSha256",xrtValueString(sv(wrong))));
  if(mode==3) CHECK(put(item,"kind",xrtValueInt(2)));
  if(mode==4) CHECK(put(item,"origin",xrtValueString(sv("disk"))));
  if(mode==5) CHECK(put(item,"path",xrtValueString(sv("relative.xl"))));
  if(mode==6) CHECK(put(get(raw,"sourceReport"),"files",xrtValueArray()));
  if(mode==7) CHECK(put(item,"path",xrtValueString(sv(dep))));
  if(mode==8) CHECK(put(get(raw,"resolutionReport"),"probes",xrtValueArray()));
  if(mode==9) CHECK(put(get(raw,"resolutionReport"),"packagePathObserved",xrtValueBool(!inputs.packagePathObserved)));
  if(mode==10) CHECK(put(item,"rawSize",xrtValueInt((int64)strlen(entry))));
  if(mode==11) snapshot.text="func main(...) as int\n return 0\nend\n";
  source_graph graph={.checked=xlsSemanticCheckRetain(checked),.completed=xlsSemanticCompletionRetain(completed)};
  if(mode==12) {
   if(!graph.checked) graph.checked=xlsSemanticCheckCreate(path,&input,1,1,NULL,NULL,message,sizeof(message));
   if(!graph.completed) graph.completed=xlsSemanticCompletionCreate(path,path,at,&input,1,NULL,NULL,message,sizeof(message));
   CHECK(graph.checked && graph.completed);
  }
  memset(&error,0,sizeof(error));fixtureHashes=0;
  int okay=loadGraph(&q,raw,&graph,&error);snapshot.text=entry;CHECK(okay==(mode==0) && !fixtureHashes);
  if(okay) {
   CHECK(graph.count==plain.count && graph.bytes==plain.bytes && xrtValueEqual(graph.resolution,plain.resolution));
   for(size_t i=0;i<graph.count;++i) {
    xls_input_source source;CHECK(cursor ? xlsSemanticCompletionSource(completed,i,&source) : xlsSemanticCheckSource(checked,i,&source));
    CHECK(graph.items[i].borrowed && graph.items[i].original==source.text && !plain.items[i].borrowed);
    if(cursor && graph.items[i].overlay>=0) CHECK(!graph.items[i].text);
    else CHECK(graph.items[i].text && !strcmp(graph.items[i].text,plain.items[i].text));
    CHECK(!strcmp(graph.items[i].original,plain.items[i].original));
   }
   fixtureHashes=0;fixtureStreamBytes=0;
   CHECK(validateGraph(&q,&graph,&error) && !fixtureHashes && fixtureStreamBytes==2*strlen(dependency)-3);
   CHECK(cursor ? xlsSemanticCompletionValidate(completed) : xlsSemanticCheckValidate(checked));
   source_item* disk=&graph.items[1];
   const char* saved=disk->original;
   char* different=malloc(strlen(saved)+1);CHECK(different);
   strcpy(different,saved);
   /* Match the original size and normalized text, but change the captured bytes. */
   char* lineEnd=strstr(different,"42\n");CHECK(lineEnd);lineEnd[2]='\r';
   disk->original=different;
   CHECK(!validateGraph(&q,&graph,&error) && error.code);
   disk->original=saved;free(different);
   memset(&error,0,sizeof(error));CHECK(validateGraph(&q,&graph,&error));
  }
  clearGraph(&graph);xrtValueRelease(raw);
 }
 clearGraph(&plain);
 /* The typed rows are captured snapshots, not fresh filesystem reads. A disk
  * edit can be loaded from the old snapshot, but both publication validators
  * must reject it. The JSON-only path still rejects on its initial disk read. */
 const char* changed="export func value() as int\n return 43\nend\n";
 CHECK(xrtFileWriteAtomic(dep,(xbytesview){(const unsigned char*)changed,strlen(changed)}));
 source_graph graph={.checked=xlsSemanticCheckRetain(checked),.completed=xlsSemanticCompletionRetain(completed)};memset(&error,0,sizeof(error));fixtureHashes=0;
 CHECK(loadGraph(&q,valid,&graph,&error) && !fixtureHashes);
 source_graph legacy={0};memset(&error,0,sizeof(error));CHECK(!loadGraph(&q,valid,&legacy,&error));clearGraph(&legacy);
 memset(&error,0,sizeof(error));CHECK(!validateGraph(&q,&graph,&error) && !(cursor ? xlsSemanticCompletionValidate(completed) : xlsSemanticCheckValidate(checked)));
 xlsSemanticCheckDestroy(checked);checked=NULL;
 xlsSemanticCompletionDestroy(completed);completed=NULL;
 CHECK(graph.count==2 && strstr(graph.items[1].original,"42"));clearGraph(&graph);
 /* A transient missing candidate permanently invalidates an owner even when
    the filesystem predicate is restored. Publication must still reject it. */
 const char* missing="import snapshot_probe_only_missing\nfunc main(...) as int\n return missingValue\nend\n";
 input=(xls_semantic_input){path,missing,strlen(missing)};snapshot.text=missing;at=(size_t)(strstr(missing,"missingValue")-missing)+4;
 checked=cursor ? NULL : xlsSemanticCheckCreate(path,&input,1,0,NULL,NULL,message,sizeof(message));
 completed=cursor ? xlsSemanticCompletionCreate(path,path,at,&input,1,NULL,NULL,message,sizeof(message)) : NULL;
 CHECK(cursor ? completed!=NULL : checked!=NULL);
 report=cursor ? xlsSemanticCompletionJson(completed,NULL) : xlsSemanticCheckReportJson(checked,NULL);CHECK(report);
 xvalue* missingRaw=xrtJsonParse(sv(report));xlsSemanticStringFree(report);CHECK(missingRaw);
 graph=(source_graph){.checked=xlsSemanticCheckRetain(checked),.completed=xlsSemanticCompletionRetain(completed)};
 memset(&error,0,sizeof(error));CHECK(loadGraph(&q,missingRaw,&graph,&error) && capturedInputs(&graph,&inputs));
 char* candidate=NULL;
 for(size_t i=0;i<inputs.probes && !candidate;++i) {
  xls_input_probe p;CHECK(cursor ? xlsSemanticCompletionProbe(completed,i,&p) : xlsSemanticCheckProbe(checked,i,&p));
  size_t n=strlen(directory);if(!p.exists && !strncmp(p.path,directory,n) && (p.path[n]=='/' || p.path[n]=='\\')) candidate=xrtStrDup(p.path);
 }
 char* parent=candidate ? xrtPathParent(candidate) : NULL;
 CHECK(candidate && parent && xrtDirCreateAll(parent) && xrtFileWriteAtomic(candidate,(xbytesview){(const unsigned char*)dependency,strlen(dependency)}));
 CHECK(!(cursor ? xlsSemanticCompletionValidate(completed) : xlsSemanticCheckValidate(checked)) && xrtFileDelete(candidate));
 memset(&error,0,sizeof(error));CHECK(resolution(&q,graph.resolution,&error));
 memset(&error,0,sizeof(error));CHECK(!validateGraph(&q,&graph,&error) && strstr(error.message,"永久失效"));
 xlsSemanticCheckDestroy(checked);xlsSemanticCompletionDestroy(completed);clearGraph(&graph);xrtValueRelease(missingRaw);xrtFree(parent);xrtFree(candidate);snapshot.text=entry;
 free(q.packagePath);xrtValueRelease(valid);xrtFree(directory);xrtFree(path);xrtFree(dep);return 1;
}
#endif
static int fixtureCancelled(void* user)
{ return *(const int*)user; }
static int fixtureGraphPaths(void)
{
 char* directory=xrtPathAbs("snapshot-path-report");
 xvalue* files=xrtValueArray();
 CHECK(directory && files);
 for(size_t i=0;i<GRAPH_FILES;++i) {
  char* path=xrtFormat("%s/模块-%03zu.xl",directory,GRAPH_FILES-1-i);
  xvalue* row=xrtValueObject();
  CHECK(path && row && put(row,"path",xrtValueString(sv(path))) && xrtValueArrayAppend(files,row));
  xrtValueRelease(row);xrtFree(path);
 }
 char* entryPath=xrtFormat("%s/模块-000.xl",directory);
 const char* otherPath=string(get(xrtValueArrayGet(files,1),"path"));
 xide_language_snapshot overlays[]={{entryPath,"",1},{otherPath,"",1}};
 int cancel=0;
 xide_language_check q={.path=entryPath,.snapshots=overlays,.snapshotCount=2,.externalCancel=fixtureCancelled,.externalUser=&cancel};
 xide_model_error error={0};
 size_t entry=0;
 char* alias=xrtFormat("%s/./模块-000.xl",directory);
 CHECK(entryPath && otherPath && alias);
 for(int mode=0;mode<4;++mode) {
  source_graph graph={.items=calloc(GRAPH_FILES,sizeof(source_item)),.count=GRAPH_FILES};
  CHECK(graph.items);
  xvalue* first=xrtValueArrayGet(files,0);
  if(mode==1) CHECK(put(first,"path",xrtValueString(sv(alias))));
  if(mode==2) CHECK(put(first,"path",xrtValueString(sv("relative.xl"))));
  if(mode==3) cancel=1;
  memset(&error,0,sizeof(error));fixturePathKeys=0;
  CHECK(prepareGraphPaths(&q,files,&graph,&entry,&error)==(mode==0));
  if(!mode) {
   CHECK(entry==GRAPH_FILES-1 && graph.items[1].overlay==1 && graph.items[entry].overlay==0 && graph.items[0].overlay==-1);
   CHECK(fixturePathKeys==GRAPH_FILES+q.snapshotCount+1);
   for(size_t i=0;i<GRAPH_FILES;++i) CHECK(graph.items[i].report==xrtValueArrayGet(files,i));
  }
  if(mode==1) CHECK(strstr(error.message,"重复路径"));
  if(mode==2) CHECK(strstr(error.message,"绝对路径"));
  if(mode==3) CHECK(!fixturePathKeys && !error.code);
  clearGraph(&graph);
 }
 xrtFree(alias);xrtFree(entryPath);xrtFree(directory);xrtValueRelease(files);return 1;
}
static int fixtureWideResolution(void)
{
 xvalue* raw=fixtureReport("D:/entry.xl","");CHECK(raw);
 xvalue* report=get(raw,"resolutionReport"),*probes=get(report,"probes");
 int cancel=0;
 xide_language_check q={.externalCancel=fixtureCancelled,.externalUser=&cancel};xide_model_error e={0};CHECK(xideLanguageCheckPackagePath(&q.packagePath,&e));
 char* directory=xrtPathAbs("snapshot-wide-missing");CHECK(directory && !xrtFileExists(directory));
 for(size_t i=0;i<4096;++i){char path[1024];snprintf(path,sizeof(path),"%s/candidate-%05zu.xl",directory,i);xvalue* probe=xrtValueObject();CHECK(probe && put(probe,"path",xrtValueString(sv(path))) && put(probe,"exists",xrtValueBool(false)) && xrtValueArrayAppend(probes,probe));xrtValueRelease(probe);}
 fixturePathKeys=0;
 CHECK(resolution(&q,report,&e) && fixturePathKeys==4096);
 source_graph graph={.resolution=report};
 fixturePathKeys=0;
 CHECK(validateGraph(&q,&graph,&e) && fixturePathKeys==0);
 xvalue* last=xrtValueArrayGet(probes,4095);CHECK(put(last,"exists",xrtValueBool(true)) && !resolution(&q,report,&e) && put(last,"exists",xrtValueBool(false)));
 const char* first=string(get(xrtValueArrayGet(probes,0),"path"));CHECK(first && put(last,"path",xrtValueString(sv(first))) && !resolution(&q,report,&e));
 cancel=1;CHECK(!resolution(&q,report,&e));cancel=0;
 CHECK(put(last,"path",xrtValueString(sv("relative.xl"))) && !resolution(&q,report,&e));
 free(q.packagePath);xrtFree(directory);xrtValueRelease(raw);return 1;
}

static int fixtureResolutionChangeBeforePublication(void)
{
 char name[128];
 snprintf(name,sizeof(name),"snapshot-probe-%llu-%llu.xl",
  (unsigned long long)xrtThreadCurrentId(),(unsigned long long)xlsTestClockMicros());
 char* path=xrtPathAbs(name);
 char* entry=xrtPathAbs("snapshot-probe-entry.xl");
 CHECK(path && entry && !xrtFileExists(path));
 const char* text="func main(...) as int\n return 0\nend\n";
 xide_language_snapshot input={entry,text,7};
 xide_language_check q={.path=entry,.snapshots=&input,.snapshotCount=1};
 xide_model_error e={0};
 CHECK(xideLanguageCheckPackagePath(&q.packagePath,&e));
 xvalue *raw=fixtureReport(entry,text),*probe=xrtValueObject();
 CHECK(raw && probe && put(probe,"path",xrtValueString(sv(path))) &&
  put(probe,"exists",xrtValueBool(false)) &&
  xrtValueArrayAppend(get(get(raw,"resolutionReport"),"probes"),probe));
 xrtValueRelease(probe);

 source_graph graph={0};
 CHECK(loadGraph(&q,raw,&graph,&e));
 CHECK(xrtFileWriteAtomic(path,(xbytesview){(const unsigned char*)text,strlen(text)}));
 fixturePathKeys=0;
 int valid=validateGraph(&q,&graph,&e);
 CHECK(xrtFileDelete(path));
 CHECK(!valid && e.code && fixturePathKeys==0);
 memset(&e,0,sizeof(e));
 CHECK(validateGraph(&q,&graph,&e));

 clearGraph(&graph);
 xrtValueRelease(raw);
 free(q.packagePath);
 xrtFree(path);
 xrtFree(entry);
 return 1;
}

int main(void)
{
 if(!fixtureGraphPaths() || !fixtureWideResolution() || !fixtureResolutionChangeBeforePublication() || !fixtureSource("","") || !fixtureSource("func main(...) as int\n return 0\nend\n","func main(...) as int\n return 0\nend\n") ||
    !fixtureSource("\xef\xbb\xbf// 中文😀\r\nfunc main(...) as int\r return 0\r\nend\n","\xef\xbb\xbf// 中文😀\nfunc main(...) as int\n return 0\nend\n")) return 1;
 xstrbuf large;xrtStrBufInit(&large);
 while(large.Size<1024u*1024u) if(!xrtStrBufAppend(&large,sv("// 中文😀 unchanged source bytes\n"))) return 1;
 if(!fixtureSource(large.Data,large.Data)) return 1;
 xrtStrBufFree(&large);
#ifdef XLS_COMPILER_XRT
 if(!fixtureNativeRecheck() || !fixtureDiskGroups() || !fixtureCaptured(0) || !fixtureCaptured(1)) return 1;
#endif
 printf("snapshot_report_test passed: %u checks; real overlay graph boundary, both digest fields independently required, differing/equal forged digests, schema/path/size/origin rejection, empty/ASCII/BOM/CRLF/Unicode/1MiB and exact retained bytes.\n",fixtureChecks);return 0;
}
