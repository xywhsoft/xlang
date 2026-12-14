#include "analysis/frontend_internal.h"
#include <stdio.h>
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
/* Actual generated IR TU; this private object never enters the product. */
#include "xl6_ir.c"
#if XLS_EXPERIMENTAL_IR_EXIT_REUSE
/* Independent pre-cache header shape. New optional state must not displace
 * legacy hot fields or increase the previous opt-in allocation size. */
typedef struct xls_legacy_ir_memo_layout {
 xstrbuf context;xarray entries;size_t bytes;xls_entity_view* entities;
 xarray inputs;xls_ir_input_work inputWork;
#ifdef XLS_NATIVE_IR_DERIVED_PHASES
 xls_ir_derived_cache* derived;xls_ir_derived_work derivedWork;
#endif
} xls_legacy_ir_memo_layout;
typedef struct xls_prefixed_ir_memo_layout {
 xls_exit_asset* exits;xls_exit_result_work exitStats;
 xls_legacy_ir_memo_layout legacy;
} xls_prefixed_ir_memo_layout;
#define XLS_ASSERT_HOT_OFFSET(field) _Static_assert(offsetof(xls_ir_memo,field)==offsetof(xls_legacy_ir_memo_layout,field),"IR memo hot offset: " #field)
XLS_ASSERT_HOT_OFFSET(context);XLS_ASSERT_HOT_OFFSET(entries);XLS_ASSERT_HOT_OFFSET(bytes);XLS_ASSERT_HOT_OFFSET(entities);
XLS_ASSERT_HOT_OFFSET(inputs);XLS_ASSERT_HOT_OFFSET(inputWork);
#ifdef XLS_NATIVE_IR_DERIVED_PHASES
XLS_ASSERT_HOT_OFFSET(derived);XLS_ASSERT_HOT_OFFSET(derivedWork);
#endif
_Static_assert(offsetof(xls_ir_memo,exits)==sizeof(xls_legacy_ir_memo_layout),"IR memo optional state must follow legacy fields");
_Static_assert(sizeof(xls_ir_memo)==sizeof(xls_prefixed_ir_memo_layout),"IR memo opt-in allocation must not grow");
#undef XLS_ASSERT_HOT_OFFSET
#endif
#include "analysis/module_store.h"
#include "analysis/worker_modules.h"
#define main inputWorkerBaseMain
#include "analysis_worker_cache_test.c"
#undef main

static size_t faultAt,faultCalls,faultDenied,liveAllocations;
static int faultEnabled,allocationOverflow;
static void* trackedAllocations[64];
static int refuse(void)
{if(faultEnabled && ++faultCalls==faultAt){++faultDenied;return 1;}return 0;}
static void remember(void* p)
{if(!p || !faultEnabled)return;for(size_t i=0;i<64;++i)if(trackedAllocations[i]==p)return;for(size_t i=0;i<64;++i)if(!trackedAllocations[i]){trackedAllocations[i]=p;++liveAllocations;return;}allocationOverflow=1;}
static void forget(void* p)
{if(!p)return;for(size_t i=0;i<64;++i)if(trackedAllocations[i]==p){trackedAllocations[i]=NULL;--liveAllocations;return;}}
void* __real_xrtCalloc(size_t,size_t);void __real_xrtFree(void*);
bool __real_xrtArrayResize(xarray*,size_t);void __real_xrtArrayUnit(xarray*);
bool __real_xrtStrBufReserve(xstrbuf*,size_t);void __real_xrtStrBufFree(xstrbuf*);
bool __real_xrtMapSet(xmap*,xbytesview,const void*);
void* __wrap_xrtCalloc(size_t n,size_t s){if(refuse())return NULL;void* p=__real_xrtCalloc(n,s);remember(p);return p;}
void __wrap_xrtFree(void* p){forget(p);__real_xrtFree(p);}
bool __wrap_xrtArrayResize(xarray* a,size_t n){if(refuse())return false;void* old=a->Data;bool r=__real_xrtArrayResize(a,n);if(a->Data!=old){forget(old);remember(a->Data);}return r;}
void __wrap_xrtArrayUnit(xarray* a){forget(a->Data);__real_xrtArrayUnit(a);}
bool __wrap_xrtStrBufReserve(xstrbuf* b,size_t n){if(refuse())return false;void* old=b->Data;bool r=__real_xrtStrBufReserve(b,n);if(b->Data!=old){forget(old);remember(b->Data);}return r;}
void __wrap_xrtStrBufFree(xstrbuf* b){forget(b->Data);__real_xrtStrBufFree(b);}
bool __wrap_xrtMapSet(xmap* m,xbytesview k,const void* v){if(refuse())return false;return __real_xrtMapSet(m,k,v);}

static xls_ir_input_work lastInput;
#if XLS_IR_EXPRESSION_TABLES
static xls_ir_persistent_work expressionWork;
static size_t expressionEdits;
static unsigned expressionFailures;
static int expressionFaults(xls_typed_module* input,const xls_ir_result* previous,size_t bytes,
 const xls_entity_view* entities,xls_sem_memo* memo)
{
 const xls_ir_persistent_storage* prior=xlsIrPersistentReady(previous);
 CHECK(prior && !prior->backing);
 xls_ir_input_scope local={.previous=xlsActiveIrInput,.semantic=memo,.input=input,.root=xlsTypedModuleRoot(input)};
 xlsActiveIrInput=&local;
 uint32_t references=xrtAtomic32Load(&prior->references,XMEMORY_RELAXED);
 /* Exhaust the result, overlay and segment allocations in sequence. The
  * failed attempt must release the original table reference every time. */
 for(size_t at=1;at<=3;++at){
  faultCalls=faultDenied=0;faultAt=at;faultEnabled=1;
  xls_ir_result* denied=xlsIrExpressionBuild(input,previous,bytes,entities);
  faultEnabled=0;
  CHECK(faultDenied==1 && !denied && !liveAllocations && !allocationOverflow);
  CHECK(xrtAtomic32Load(&prior->references,XMEMORY_RELAXED)==references);
  ++expressionFailures;
 }
 CHECK(!xlsIrExpressionBuild(input,previous,prior->metadataBytes,entities));
 CHECK(!xlsIrExpressionBuild(input,previous,prior->metadataBytes+sizeof(*prior),entities));
 CHECK(xrtAtomic32Load(&prior->references,XMEMORY_RELAXED)==references);
 xlsActiveIrInput=local.previous;return 1;
}
#endif
static unsigned inputBuilds,keyOracles,badKeys;
#if XLS_EXPERIMENTAL_IR_EXIT_REUSE
xls_ir_result* __real_xlsFrontendIrResultBuildTypedCheckedExits(xls_typed_module*,XL6_DiagList*,
 const xls_ir_result*,size_t,const xls_entity_view*,size_t,xls_sem_memo*,size_t);
xls_ir_result* __wrap_xlsFrontendIrResultBuildTypedCheckedExits(xls_typed_module* input,XL6_DiagList* diags,
 const xls_ir_result* previous,size_t bytes,const xls_entity_view* entities,size_t persistent,xls_sem_memo* memo,size_t exitBytes)
{
 xls_ir_result* result=__real_xlsFrontendIrResultBuildTypedCheckedExits(input,diags,previous,bytes,entities,persistent,memo,exitBytes);
#else
xls_ir_result* __real_xlsFrontendIrResultBuildTypedChecked(xls_typed_module*,XL6_DiagList*,
 const xls_ir_result*,size_t,const xls_entity_view*,size_t,xls_sem_memo*);
xls_ir_result* __wrap_xlsFrontendIrResultBuildTypedChecked(xls_typed_module* input,XL6_DiagList* diags,
 const xls_ir_result* previous,size_t bytes,const xls_entity_view* entities,size_t persistent,xls_sem_memo* memo)
{
 xls_ir_result* result=__real_xlsFrontendIrResultBuildTypedChecked(input,diags,previous,bytes,entities,persistent,memo);
#endif
 ++inputBuilds;lastInput=xlsFrontendIrResultInputWork(result);
 const XL6_AstNode* root=xlsTypedModuleRoot(input);
#if XLS_IR_EXPRESSION_TABLES
 expressionWork=xlsFrontendIrResultPersistentWork(result);
 const xls_ir_persistent_storage* table=xlsIrPersistentReady(result);
 expressionEdits=table ? table->replacements.Count : 0;
 if(table && table->backing){
  if(!expressionFailures && !expressionFaults(input,previous,bytes,entities,memo))++badKeys;
  if(table->backing->backing || !expressionEdits || table->key.segments.Count!=root->childCount+1)++badKeys;
  for(size_t i=1;i<table->key.segments.Count;++i){
   xstrbuf key={0};
   const xls_ir_persistent_segment* part=xrtArrayConstGet(&table->key.segments,i);
   if(!xlsFrontendIrAstKey(&key,root->children[i-1],XLS_IR_KEY_EXACT) || !xlsIrMemoEqual(&key,&part->key))++badKeys;
   xrtStrBufFree(&key);
  }
 }
#endif
 if(result && result->memo)for(size_t i=0;i<result->memo->entries.Count;++i){
  const xls_ir_unit* unit=*(xls_ir_unit* const*)xrtArrayConstGet(&result->memo->entries,i);
  if(!unit)continue;
  xls_lexical_symbols symbols={0};xstrbuf key={0};
  int okay=xlsLexicalSymbolsBuild(&symbols,root->children[i],XLS_LEXICAL_SYMBOL_BYTES) &&
   xlsFrontendIrAstKeyEntities(&key,root->children[i],&symbols,entities) && xlsIrMemoEqual(&key,&unit->key);
  ++keyOracles;if(!okay)++badKeys;
  xlsLexicalSymbolsClear(&symbols);xrtStrBufFree(&key);
 }
 if(xlsActiveIrInput)++badKeys;
 return result;
}
static char* inputProgram(unsigned version)
{
 xstrbuf s={0};int okay=xrtStrBufAppend(&s,xrtStrView("\xef\xbb\xbfimport dep\r\n"));
 if(version==2)okay=okay && xrtStrBufAppend(&s,xrtStrView("// moved 中文😀\r\n"));
 if(version==3)okay=okay && xrtStrBufAppend(&s,xrtStrView("func inserted(int value) as int\r\n return value\r\nend\r\n"));
 for(unsigned i=0;okay && i<24;++i){
  if(version==4 && i==4)okay=xrtStrBufAppend(&s,xrtStrView("#doc\r\ndesc: modified 中文😀\r\n#end\r\n"));
  const char* name=version==5 && i==5 ? "other" : "value";
  okay=okay && xrtStrBufAppendFormat(&s,"func helper_%u(int %s) as int\r\n",i,name);
  if((version==6 || version==9 || version==10) && i==6)
   okay=okay && xrtStrBufAppend(&s,xrtStrView(" int additional=1\r\n"));
  if(version==10 && i==6)
   okay=okay && xrtStrBufAppend(&s,xrtStrView(" int second=additional+value\r\n int third=second+2\r\n"));
  /* Include an operator edit so this remains an ordinary raw restore case. */
  okay=okay && xrtStrBufAppendFormat(&s," if %s>0 then\r\n return %s%c%u\r\n end\r\n return 0\r\nend\r\n",name,name,
   i==0 && version==1 ? '*' : '+',i+(i==0 ? version+1 : 0));
 }
 okay=okay && xrtStrBufAppend(&s,xrtStrView("func main(...) as int\r\n int unique_main=dep.compute(helper_0(7))\r\n return unique_main\r\nend\r\n"));
 char* result=okay ? xrtStrDup(s.Data) : NULL;xrtStrBufFree(&s);return result;
}
static char* inputDump(const XL6_IrModule* ir)
{
 XL6_Output out;if(!xl6OutputOpenMemory(&out))return NULL;xl6IrDumpModuleJson(&out,ir);
 char* value=xl6OutputHasFailed(&out) ? NULL : xl6OutputTakeMemoryText(&out,NULL);xl6OutputDiscard(&out);return value;
}
static int pipeline(void)
{
 char* directory=xrtPathAbs(".");char *entry=xrtPathJoin(directory,"input-main.xl"),*dep=xrtPathJoin(directory,"dep.xl"),*project=xrtPathJoin(directory,"input-test.xlp");
 CHECK(directory && entry && dep && project);
 const char* members[]={entry,dep};xls_context_spec spec={.kind=XLS_CONTEXT_PROJECT,.project=project,.configuration="debug",.entry=entry,.directory=directory,.analysisProfile="ir-final-input",.targetKind="exe"};
 spec.lists[XLS_CONTEXT_MEMBERS]=(xls_context_strings){members,2};
 xls_context* context=xlsContextCreate(&spec,1024u*1024u,NULL);xls_module_store* store=xlsModuleStoreCreate(NULL);
 xls_worker* worker=xlsWorkerCreateWithModules(NULL,4,NULL,store);CHECK(context && store && worker);
 xls_analysis_document docs[2]={{"entry",entry,NULL,1,0},{"dep",dep,NULL,2,0}};
 uint64_t reused=0,avoided=0;fixture_result held={0};char* heldDump=NULL;
 for(unsigned generation=0;generation<14;++generation){
  unsigned trivia=generation==1 || generation==2;
  unsigned v=generation>2 ? generation-2 : 0;
  char* source=inputProgram(v);const char* dependency=v==7 ? "export func compute(int value) as int\r\n return value+2\r\nend\r\n" : "export func compute(int value) as int\r\n return value+1\r\nend\r\n";CHECK(source);
  if(trivia){
   xstrbuf edit={0};
   CHECK(xrtStrBufAppend(&edit,xrtStrView(source)) && xrtStrBufAppend(&edit,xrtStrView("\r\n// 尾部注释 😀\r\n")));
   if(generation==2)CHECK(xrtStrBufAppend(&edit,xrtStrView("// another comment\r\n")));
   xrtFree(source);source=xrtStrDup(edit.Data);xrtStrBufFree(&edit);CHECK(source);
  }
  xlsTextRelease(docs[0].text);xlsTextRelease(docs[1].text);
  docs[0].text=xlsTextCreate(source,strlen(source),1024u*1024u,NULL);docs[1].text=xlsTextCreate(dependency,strlen(dependency),1024u*1024u,NULL);
  docs[0].revision=docs[1].revision=generation+1;CHECK(docs[0].text && docs[1].text);
  unsigned before=inputBuilds;fixture_result r=query(worker,CHECK_KIND,context,docs,2,"entry","entry");
  CHECK(r.state==XLS_QUERY_READY && xlsSemanticCheckInfo(r.check).accepted && inputBuilds==before+1 && !badKeys);
  xls_ir_input_work work=lastInput;reused+=work.reused;avoided+=work.avoidedBytes;
  fprintf(stdout,"input-g%u-v%u encoded=%llu reused=%llu captured=%llu avoided=%llu proof=%llu\n",generation,v,(unsigned long long)work.encoded,(unsigned long long)work.reused,(unsigned long long)work.captured,(unsigned long long)work.avoidedBytes,(unsigned long long)work.bytes);
  /* Original raw capture declines the first interning/type-changing function
   * and main's new vararg prefix. Only the24 eligible fragments get proofs. */
  if(!generation)CHECK(work.encoded==26 && work.captured==24 && !work.reused && work.bytes);
  if(trivia)CHECK(work.bytes && !work.encoded && !work.reused && !work.captured);
  if(v==1)CHECK(work.reused>=23 && work.encoded && work.avoidedBytes && !work.copiedBytes);
  /* Insert, shift again without returning to the original frame, and
   * remove. Every retained key is independently encoded in the wrapper. */
  if(v==6 || v==7 || v>=9)CHECK(work.reused>=21 && work.encoded<=5 && work.avoidedBytes && !work.copiedBytes);
  CHECK(parity(&r,CHECK_KIND,context,docs,2,"entry","entry"));
  xls_semantic_input inputs[2];for(size_t i=0;i<2;++i)inputs[i]=(xls_semantic_input){docs[i].path,xlsTextData(docs[i].text),xlsTextSize(docs[i].text)};
  xls_semantic_check* fresh=xlsSemanticCheckCreateInContext(context,entry,inputs,2,1,NULL,NULL,NULL,0);CHECK(fresh && xlsSemanticCheckInfo(fresh).accepted);
  char *a=inputDump(xlsSemanticCheckIr(r.check)),*b=inputDump(xlsSemanticCheckIr(fresh));CHECK(a && b && !strcmp(a,b));xrtFree(b);xlsSemanticCheckDestroy(fresh);
  if(!generation){held=r;heldDump=a;}else{releaseResult(&r);xrtFree(a);}
  xrtFree(source);
 }
 CHECK(reused>=23 && avoided && keyOracles>=9*24 && !badKeys);
 xlsTextRelease(docs[0].text);xlsTextRelease(docs[1].text);xlsWorkerDestroy(worker);xlsModuleStoreRelease(store);xlsContextRelease(context);
 char* old=inputDump(xlsSemanticCheckIr(held.check));CHECK(old && !strcmp(old,heldDump));xrtFree(old);xrtFree(heldDump);releaseResult(&held);
 xrtFree(directory);xrtFree(entry);xrtFree(dep);xrtFree(project);return 1;
}
#if XLS_IR_EXPRESSION_TABLES
/* Compare both direct arithmetic and simultaneous local initializers with
 * the native verifier and a fresh build for every small magnitude. Include
 * a module without enough retained functions to enter the expression path. */
static int integerOperandPipeline(int locals,int retained)
{
 char* entry=xrtPathAbs(locals ? "initializers.xl" : "operands.xl");CHECK(entry);
 xls_worker* w=xlsWorkerCreate(NULL,4);CHECK(w);
 fixture_result held={0};char* saved=NULL;
 unsigned incremental=0,shared=0,last=retained ? 128 : 2;
 for(unsigned value=0;value<=last;++value){
  xstrbuf b={0};
  CHECK(xrtStrBufAppend(&b,xrtStrView("\xef\xbb\xbf// 参数😀\r\nfunc identity(int v) as int\r\n return v\r\nend\r\n")));
  for(unsigned i=0;i<12;++i)
   CHECK(xrtStrBufAppendFormat(&b,"func helper_%u(int v) as int\r\n return %s+%u\r\nend\r\n",
                              i,retained ? "identity(v)" : "v",i));
  if(locals){
   CHECK(xrtStrBufAppendFormat(&b,"func readLocal(int v) as int\r\n int 宽度=%u\r\n int h=%u\r\n return v+宽度+h\r\nend\r\n"
        "export func readOther(int v) as int\r\n int size=%u\r\n return size+v\r\nend\r\n"
        "func main(...) as int\r\n return readLocal(1)+readOther(2)\r\nend\r\n",value,value,value));
  }else{
   CHECK(xrtStrBufAppendFormat(&b,"func lhs(int v) as int\r\n return %u-identity(v)\r\nend\r\n"
        "func rhs(int v) as int\r\n return identity(v)+%u\r\nend\r\n"
        "func product(int v) as int\r\n return v*%u\r\nend\r\n"
        "func main(...) as int\r\n return lhs(1)+rhs(2)+product(3)\r\nend\r\n",value,value,value));
  }
  xls_analysis_document doc={"entry",entry,xlsTextCreate(b.Data,b.Size,1024u*1024u,NULL),1,value+1};
  CHECK(doc.text);
  fixture_result r=query(w,CHECK_KIND,NULL,&doc,1,"entry","entry");
  CHECK(r.state==XLS_QUERY_READY && xlsSemanticCheckInfo(r.check).accepted && !badKeys);
  if(expressionWork.tablesShared && expressionEdits==3)++shared;
  int expectedDelta=0;
#ifdef XLS_IR_TYPED_OPERAND_CERTIFICATE
  expectedDelta=retained && value && value!=10 && value!=100 && value<128;
#endif
  CHECK(expressionWork.verified==!expectedDelta);
  if(!expressionWork.verified)++incremental;
  const XL6_IrModule* ir=xlsSemanticCheckIr(r.check);
  CHECK(ir && xl6IrVerifyModule(ir,NULL));
  xls_semantic_input input={entry,b.Data,b.Size};
  xls_semantic_check* fresh=xlsSemanticCheckCreateInContext(NULL,entry,&input,1,1,NULL,NULL,NULL,0);
  CHECK(fresh && xlsSemanticCheckInfo(fresh).accepted);
  char* actual=inputDump(ir);char* expected=inputDump(xlsSemanticCheckIr(fresh));
  CHECK(actual && expected && !strcmp(actual,expected));
  xrtFree(expected);xlsSemanticCheckDestroy(fresh);
  if(value==(retained ? 9u : 1u)){held=r;saved=actual;}else{releaseResult(&r);xrtFree(actual);}
  xlsTextRelease(doc.text);xrtStrBufFree(&b);
 }
 xlsWorkerDestroy(w);
 char* after=inputDump(xlsSemanticCheckIr(held.check));
 CHECK(after && !strcmp(after,saved) && xl6IrVerifyModule(xlsSemanticCheckIr(held.check),NULL));
 xrtFree(after);xrtFree(saved);releaseResult(&held);xrtFree(entry);
 printf("%s: %u full IR comparisons, %u shared table edits, %u incremental checks\n",
        locals ? "local initializers" : "small magnitudes",last+1,shared,incremental);
 CHECK(shared==(retained ? 128u : 0u));
 return 1;
}
static int expressionPipeline(void)
{
 /* Edits move between functions and include a matching coordinate-only
  * generation. Changing the operation or a call argument must rebuild. */
 const struct {const char *first,*second,*arg;unsigned edits;const char* declaration;} cases[]={
  {"value+1","value-2","4",0,NULL},{"value+120","value-2","4",1,NULL},
  {"value+3","value-42","4",2,NULL},{"value+3","value-42","4",2,NULL},
  {"value*8","value-42","4",0,NULL},{"value*9","value-5","4",2,NULL},
  {"value*10","value-5","7",0,NULL},{"value*11","value-6","7",2,NULL},
  {"value*12","value+6","7",0,NULL},{"value*13","value+6","7",1,NULL},
  {"value*13","value+7","7",2,NULL},{"value*15","value+(-7)","7",0,NULL},
  /* Insertion changes shape. Subsequent edits can update just the typed
   * integer, including a width change and a second function in one edit. */
  {"value+seed","value+7","7",0,"int seed = 1"},
  {"value+seed","value+7","7",1,"int seed = 9223372036854775807"},
  {"value+seed","value+8","7",2,"int seed = 0"},
  {"value+seed","value+8","7",0,"int seed = -1"},
  {"value+seed","value+8","7",0,"const int seed = 2"},
  {"value+seed","value+9","7",0,"const int seed = 3"},
  {"value+7","value+9","7",0,"float seed = 4"},
  {"value+7","value+10","7",0,"float seed = 5"},
  {"value+seed","value+10","7",0,"int seed = 42"},
  {"value+seed","value+10","7",1,"int seed = 7"},
  {"value+seed","value+10","8",0,"int seed = 8"},
  {"value+7","value+10","8",0,NULL},
  {"value+seed","value+10","8",0,"int seed = 12"},
  {"value+seed","value+11","8",2,"int seed = 13"},
  {"value+seed","value+12","8",2,"int seed = 14"},
  {"value+seed","value+12","8",2,"int seed = 15"},
 };
 char* entry=xrtPathAbs("arithmetic.xl");CHECK(entry);
 xls_worker* w=xlsWorkerCreate(NULL,4);CHECK(w);
 fixture_result held={0};char* saved=NULL;
 for(size_t g=0;g<sizeof(cases)/sizeof(*cases);++g){
  xstrbuf b={0};CHECK(xrtStrBufAppend(&b,xrtStrView("\xef\xbb\xbf// 算术😀\r\n")));
  for(unsigned i=0;i<24;++i){
   const char* expr=i==5 ? cases[g].first : i==12 ? cases[g].second : "value+7";
   CHECK(xrtStrBufAppendFormat(&b,"func helper_%u(int value) as int\r\n int local = value\r\n",i));
   if(i==5 && cases[g].declaration)CHECK(xrtStrBufAppendFormat(&b," %s\r\n",cases[g].declaration));
   for(unsigned j=0;j<12;++j)if(!xrtStrBufAppend(&b,xrtStrView(" local = local+1\r\n")))return 0;
   CHECK(xrtStrBufAppendFormat(&b," return %s\r\nend\r\n",expr));
  }
  CHECK(xrtStrBufAppendFormat(&b,"func main(...) as int\r\n return helper_5(%s)\r\nend\r\n",cases[g].arg));
  if(g==3)CHECK(xrtStrBufAppend(&b,xrtStrView("// unchanged expressions\r\n")));
  xls_analysis_document doc={"entry",entry,xlsTextCreate(b.Data,b.Size,1024u*1024u,NULL),1,g+1};
  CHECK(doc.text);unsigned before=inputBuilds;
  fixture_result r=query(w,CHECK_KIND,NULL,&doc,1,"entry","entry");
  CHECK(r.state==XLS_QUERY_READY && xlsSemanticCheckInfo(r.check).accepted && inputBuilds==before+1 && !badKeys);
  CHECK(parity(&r,CHECK_KIND,NULL,&doc,1,"entry","entry"));
  xls_semantic_input input={entry,b.Data,b.Size};
  xls_semantic_check* fresh=xlsSemanticCheckCreateInContext(NULL,entry,&input,1,1,NULL,NULL,NULL,0);
  CHECK(fresh && xlsSemanticCheckInfo(fresh).accepted);
  char *a=inputDump(xlsSemanticCheckIr(r.check)),*original=inputDump(xlsSemanticCheckIr(fresh));
  CHECK(a && original && !strcmp(a,original));xrtFree(original);xlsSemanticCheckDestroy(fresh);
  printf("expression-g%zu edits=%zu verified=%llu native=%llu\n",g,expressionEdits,(unsigned long long)expressionWork.verified,
      (unsigned long long)xlsSemanticCheckNativeWork(r.check).reused);
  CHECK(expressionEdits==cases[g].edits && expressionWork.tablesShared==!!expressionEdits);
  int expectedDelta=0;
#ifdef XLS_IR_TYPED_OPERAND_CERTIFICATE
  expectedDelta=g==7 || g==9 || g==10 || g==25 || g==26 || g==27;
#endif
  CHECK(xl6IrVerifyModule(xlsSemanticCheckIr(r.check),NULL));
  if(g!=3)CHECK(expressionWork.verified==!expectedDelta && expressionWork.built==!expressionEdits);
  if(expressionEdits)CHECK(expressionWork.keyBytes && expressionWork.keyBytes<=expressionWork.metadataBytes &&
   expressionWork.metadataBytes<=XLS_IR_PERSISTENT_BYTES && (g==3 || expressionWork.nodesCopied));
  if(g==2){held=r;saved=a;}else{releaseResult(&r);xrtFree(a);}
  xlsTextRelease(doc.text);xrtStrBufFree(&b);
 }
 xlsWorkerDestroy(w);
 char* after=inputDump(xlsSemanticCheckIr(held.check));CHECK(after && !strcmp(saved,after));
 xrtFree(after);xrtFree(saved);releaseResult(&held);xrtFree(entry);
 xarray edits={0};CHECK(xrtArrayInit(&edits,sizeof(xls_ir_replacement)));
 for(size_t i=0;i<XLS_IR_EDIT_LIMIT;++i)CHECK(xlsIrExpressionEdit(&edits,i,"1"));
 CHECK(!xlsIrExpressionEdit(&edits,XLS_IR_EDIT_LIMIT,"2") && xlsIrExpressionEdit(&edits,0,"2"));
 CHECK(!xlsIrExpressionEdit(&edits,0,"1234567890123456789012345"));xrtArrayUnit(&edits);
 return 1;
}
#endif
static int projections(void)
{
 xls_typed_input_identity *id=xlsTypedInputIdentityCreate(),*other=xlsTypedInputIdentityCreate();CHECK(id && other);
 xls_lexical_symbols symbols={0};CHECK(xrtArrayInit(&symbols.order,sizeof(xls_lexical_symbol)));
 xls_lexical_symbol row={3,1};CHECK(xrtArrayPush(&symbols.order,&row));symbols.ready=1;
 xls_typed_input_identity* owner=xlsTypedInputIdentityCreate();CHECK(owner);
 xls_ir_input_key key={.identity=id,.functionOwner=owner,.functionSlot=2};key.builder.initialized=key.builder.okay=1;
 CHECK(xrtMapInit(&key.builder.seen,sizeof(size_t)) && xrtArrayInit(&key.builder.entities,sizeof(xls_ir_entity_projection)));
 xlsIrInputObserve(&key.builder,0,0);xlsIrInputObserve(&key.builder,UINT32_MAX,0);xlsIrInputObserve(&key.builder,UINT32_MAX,0);
 CHECK(key.builder.okay && key.builder.entities.Count==1);
 CHECK(!xlsIrInputCreate(&key,&symbols,NULL,sizeof(xls_ir_input_proof)));
 xls_ir_input_proof* proof=xlsIrInputCreate(&key,&symbols,NULL,XLS_IR_INPUT_BYTES);CHECK(proof);
 xlsTypedInputIdentityRelease(owner); /* The proof keeps the token alive. */
#if !XLS_EXPERIMENTAL_IR_FUNCTION_EXITS
 CHECK(xlsIrInputCanBorrowLexical(proof,&key));
 CHECK(!xlsIrInputCanBorrowLexical(proof,&(xls_ir_input_key){.identity=other,.functionOwner=owner,.functionSlot=2}));
 CHECK(!xlsIrInputCanBorrowLexical(proof,&(xls_ir_input_key){.identity=id,.functionOwner=other,.functionSlot=2}));
 CHECK(!xlsIrInputCanBorrowLexical(proof,&(xls_ir_input_key){.identity=id,.functionOwner=owner,.functionSlot=1}));
 CHECK(!xlsIrInputCanBorrowLexical(proof,&(xls_ir_input_key){.identity=id,.functionSlot=2}));
 xls_lexical_symbols restore={.order=proof->lexical,.ready=1};
 XL6_SymbolId resolved=0;CHECK(xlsLexicalSymbolResolve(&restore,1,1,&resolved) && resolved==3);
 CHECK(!xlsLexicalSymbolResolve(&restore,2,1,&resolved));
 CHECK(xlsIrInputMatch(proof,id,&restore,NULL));
 ((xls_ir_entity_projection*)proof->entities.Data)[0].identity=1;
 CHECK(!xlsIrInputMatch(proof,id,&restore,NULL));
 ((xls_ir_entity_projection*)proof->entities.Data)[0].identity=0;
#endif
 CHECK(xlsIrInputMatch(proof,id,&symbols,NULL));CHECK(!xlsIrInputMatch(proof,other,&symbols,NULL));
 ((xls_ir_entity_projection*)proof->entities.Data)[0].identity=1;CHECK(!xlsIrInputMatch(proof,id,&symbols,NULL));
 ((xls_ir_entity_projection*)proof->entities.Data)[0].identity=0;
 ((xls_lexical_symbol*)symbols.order.Data)[0].symbol=4;CHECK(!xlsIrInputMatch(proof,id,&symbols,NULL));
 ((xls_lexical_symbol*)symbols.order.Data)[0].symbol=3;proof->domain=1;CHECK(!xlsIrInputMatch(proof,id,&symbols,NULL));proof->domain=0;
 symbols.ready=0;CHECK(!xlsIrInputMatch(proof,id,&symbols,NULL));symbols.ready=1;
 xlsIrInputObserve(&key.builder,UINT32_MAX,1);CHECK(!key.builder.okay);
 xlsIrInputProofRelease(proof);xlsIrInputBuilderClear(&key.builder);xlsLexicalSymbolsClear(&symbols);
 xlsTypedInputIdentityRelease(id);xlsTypedInputIdentityRelease(other);return 1;
}
static int borrowedKeys(void)
{
 xstrbuf original={0};CHECK(xrtStrBufAppend(&original,xrtStrView("borrowed canonical key")));
 xls_ir_memo memo={0};xls_ir_memo_build build={.memo=&memo};
 xls_ir_input_key state={.borrowed=1};xstrbuf key=original;
 CHECK(!xlsIrInputKeyOwn(&state,&build,&key,original.Size-1));
 CHECK(state.borrowed && key.Data==original.Data && !memo.inputWork.copiedBytes);
 xlsIrInputKeyEnd(&state,&build,&key);CHECK(!key.Data && !strcmp(original.Data,"borrowed canonical key"));
 state=(xls_ir_input_key){.borrowed=1};key=original;
 CHECK(xlsIrInputKeyOwn(&state,&build,&key,1024));
 CHECK(!state.borrowed && key.Data!=original.Data && xlsIrMemoEqual(&key,&original) && memo.inputWork.copiedBytes==original.Size);
 xlsIrInputKeyEnd(&state,&build,&key);xrtStrBufFree(&key);CHECK(!strcmp(original.Data,"borrowed canonical key"));
 xrtStrBufFree(&original);
 xls_ir_input_builder builder={.initialized=1,.okay=1};CHECK(xrtMapInit(&builder.seen,sizeof(size_t)) && xrtArrayInit(&builder.entities,sizeof(xls_ir_entity_projection)));
 for(unsigned i=1;i<=XLS_IR_INPUT_QUERIES;++i)xlsIrInputObserve(&builder,i,0);
 CHECK(builder.okay && builder.entities.Count==XLS_IR_INPUT_QUERIES);
 xlsIrInputObserve(&builder,XLS_IR_INPUT_QUERIES+1,0);CHECK(!builder.okay && builder.entities.Count==XLS_IR_INPUT_QUERIES);
 xlsIrInputBuilderClear(&builder);return 1;
}
static int inputFaults(void)
{
 xls_typed_input_identity* id=xlsTypedInputIdentityCreate();CHECK(id);
 xls_lexical_symbols symbols={0};CHECK(xrtArrayInit(&symbols.order,sizeof(xls_lexical_symbol)));
 xls_lexical_symbol row={3,1};CHECK(xrtArrayPush(&symbols.order,&row));symbols.ready=1;
 size_t sites=0;
 for(size_t site=0;site<=sites;++site){
  xls_ir_input_key key={.identity=id};key.builder.initialized=key.builder.okay=1;
  CHECK(xrtMapInit(&key.builder.seen,sizeof(size_t)) && xrtArrayInit(&key.builder.entities,sizeof(xls_ir_entity_projection)));
  xlsIrInputObserve(&key.builder,UINT32_MAX,0);CHECK(key.builder.okay);
  faultCalls=faultDenied=0;faultAt=site;faultEnabled=1;
  xls_ir_input_proof* proof=xlsIrInputCreate(&key,&symbols,NULL,XLS_IR_INPUT_BYTES);faultEnabled=0;
  if(!site){sites=faultCalls;CHECK(proof && sites>=2 && sites<20);}else CHECK(!proof && faultDenied==1);
  xlsIrInputProofRelease(proof);xlsIrInputBuilderClear(&key.builder);CHECK(!liveAllocations && !allocationOverflow);
 }
 xls_ir_input_builder builder={.initialized=1,.okay=1};CHECK(xrtMapInit(&builder.seen,sizeof(size_t)) && xrtArrayInit(&builder.entities,sizeof(xls_ir_entity_projection)));
 faultCalls=faultDenied=0;faultAt=1;faultEnabled=1;xlsIrInputObserve(&builder,UINT32_MAX,0);faultEnabled=0;
 CHECK(faultDenied==1 && !builder.okay);xlsIrInputBuilderClear(&builder);
 xls_ir_input_proof prior={0};
 xls_ir_entity_projection miss={UINT32_MAX,0};
 CHECK(xrtArrayInit(&prior.entities,sizeof(miss)) && xrtArrayPush(&prior.entities,&miss));
 faultCalls=faultDenied=0;faultAt=1;faultEnabled=1;
 xlsIrInputCopyDependencies(&builder,&prior);faultEnabled=0;
 CHECK(faultDenied==1 && !builder.okay && prior.entities.Count==1);
 xlsIrInputBuilderClear(&builder);CHECK(!liveAllocations);
 xlsIrInputCopyDependencies(&builder,&prior);
 CHECK(builder.okay && builder.entities.Count==1 && builder.entities.Data!=prior.entities.Data);
 xrtArrayUnit(&prior.entities);
 const xls_ir_entity_projection* retained=xrtArrayConstGet(&builder.entities,0);
 CHECK(retained->native==UINT32_MAX && !retained->identity);xlsIrInputBuilderClear(&builder);
 xstrbuf original={0};CHECK(xrtStrBufAppend(&original,xrtStrView("allocation failure preserves borrowed input")));
 xls_ir_memo memo={0};xls_ir_memo_build build={.memo=&memo};xls_ir_input_key key={.borrowed=1};xstrbuf copy=original;
 faultCalls=faultDenied=0;faultAt=1;faultEnabled=1;int owned=xlsIrInputKeyOwn(&key,&build,&copy,1024);faultEnabled=0;
 CHECK(!owned && faultDenied==1 && key.borrowed && copy.Data==original.Data && !memo.inputWork.copiedBytes);
 xlsIrInputKeyEnd(&key,&build,&copy);CHECK(!copy.Data && !liveAllocations);xrtStrBufFree(&original);
 xlsLexicalSymbolsClear(&symbols);xlsTypedInputIdentityRelease(id);return 1;
}
static int retainedProofBudget(void)
{
 xls_ir_memo* previous=xrtCalloc(1,sizeof(*previous));CHECK(previous);
 xls_ir_memo* clone=xrtCalloc(1,sizeof(*clone));CHECK(clone);
 CHECK(xrtArrayInit(&previous->inputs,sizeof(xls_ir_input_proof*)) && xrtArrayResize(&previous->inputs,1));
 xls_ir_input_proof* proof=xrtCalloc(1,sizeof(*proof));CHECK(proof);
 xrtAtomic32Init(&proof->references,1);proof->bytes=sizeof(*proof);
 *(xls_ir_input_proof**)xrtArrayGet(&previous->inputs,0)=proof;
 size_t budget=previous->inputs.Capacity*sizeof(proof)+proof->bytes;
 previous->inputWork.bytes=budget;
 xlsIrInputCloneMemo(clone,previous,budget-1);
 CHECK(!clone->bytes && !clone->inputs.Count);
 faultCalls=faultDenied=0;faultAt=1;faultEnabled=1;
 xlsIrInputCloneMemo(clone,previous,budget);
 faultEnabled=0;
 CHECK(faultDenied==1 && !clone->bytes && !clone->inputs.Count && !liveAllocations);
 CHECK(xrtAtomic32Load(&proof->references,XMEMORY_RELAXED)==1);
 xlsIrInputCloneMemo(clone,previous,budget);
 CHECK(clone->inputs.Count==1 && clone->bytes==budget && clone->inputWork.bytes==budget);
 CHECK(*(xls_ir_input_proof**)xrtArrayGet(&clone->inputs,0)==proof);
 xlsFrontendIrMemoDestroy(previous);
 CHECK(xrtAtomic32Load(&proof->references,XMEMORY_RELAXED)==1);
 xlsFrontendIrMemoDestroy(clone);return 1;
}
int main(void)
{
 if(!projections() || !borrowedKeys() || !inputFaults() || !pipeline() || !retainedProofBudget())return 1;
#if XLS_IR_EXPRESSION_TABLES
 if(!expressionPipeline() || expressionFailures!=3 || !integerOperandPipeline(0,1) ||
    !integerOperandPipeline(1,1) || !integerOperandPipeline(1,0))return 1;
#endif
 printf("analysis_ir_input_test passed: %u checks,%u complete canonical key oracles;actual checked pipeline and fresh full IR/AST/diagnostics,negative entity and lexical/domain/identity guards,bounded queries,real allocation failures and borrowed key ownership,held owners\n",checks,keyOracles);return 0;
}
#else
int main(void){puts("analysis_ir_input_test passed: legacy retains original full keys");return 0;}
#endif
