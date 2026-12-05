#define main priorPersistentMain
#include "analysis_ir_persistent_test.c"
#undef main
#include "analysis/typed_module_internal.h"

typedef struct node_view_reader {xls_ir_result* view;const char* expected;int okay;} node_view_reader;
static int32 retireView(void* opaque)
{
 node_view_reader* reader=opaque;char* actual=dump(xlsFrontendIrResultModule(reader->view));
 reader->okay=actual && !strcmp(actual,reader->expected);
 xrtFree(actual);xlsFrontendIrResultDestroy(reader->view);return reader->okay ? 0 : 1;
}
static int expectView(const xls_ir_result* view,const xls_ir_result* previous)
{
 xls_ir_persistent_work work=xlsFrontendIrResultPersistentWork(view);
 CHECK(view && previous && work.reused && work.tablesShared==1);
 CHECK(xlsFrontendIrResultModule(view)->nodes==xlsFrontendIrResultModule(previous)->nodes &&
       !work.nodesCopied && !work.verified);
#if XLS_EXPERIMENTAL_IR_NODE_VIEWS
 CHECK(work.certificatesReused==1 &&
       work.nodesShared==xlsFrontendIrResultModule(previous)->nodeCount);
#endif
 return 1;
}
static int sameView(void)
{
 char* path=xrtPathAbs("node-view-中文.xl");char* text=body(0);CHECK(path && text);
 xls_semantic_check* source=baseChecked(path,text);CHECK(source && xlsSemanticCheckInfo(source).accepted);
 const XL6_AstNode* root=xlsSemanticCheckAst(source);
 xls_ast_clone_options clone={.bytes=64u*1024u*1024u};XL6_AstNode* independent=xlsAstClone(root,&clone,NULL);CHECK(independent);
 xls_ir_result* first=persistentBuild(root,NULL,32u*1024u*1024u);CHECK(first && xlsFrontendIrResultPersistentWork(first).captured);
 xls_ir_result* second=persistentBuild(independent,first,32u*1024u*1024u);CHECK(second);
 CHECK(expectView(second,first));CHECK(persistentEqual(second,independent));
 size_t budget=(size_t)xlsFrontendIrResultPersistentWork(second).metadataBytes-1;
 xls_ir_result* tight=persistentBuild(independent,first,budget);CHECK(tight);
 xls_ir_persistent_work tightWork=xlsFrontendIrResultPersistentWork(tight);
 CHECK(tightWork.reused==1 && tightWork.nodesCopied==xlsFrontendIrResultModule(first)->nodeCount);
 CHECK(tightWork.metadataBytes<=budget && xlsFrontendIrResultModule(tight)->nodes!=xlsFrontendIrResultModule(first)->nodes);
 CHECK(persistentEqual(tight,independent));xlsFrontendIrResultDestroy(tight);
 xlsFrontendIrResultDestroy(first);xlsSemanticCheckDestroy(source);
 CHECK(persistentEqual(second,independent));
 for(unsigned i=0;i<16;++i){
  xls_ir_result* next=persistentBuild(independent,second,32u*1024u*1024u);CHECK(next);
  CHECK(expectView(next,second));
  xlsFrontendIrResultDestroy(second);second=next;CHECK(persistentEqual(second,independent));
 }
 int delta=11;clone.transform=shiftedNode;clone.user=&delta;
 XL6_AstNode* moved=xlsAstClone(independent,&clone,NULL);CHECK(moved);
 xls_ir_result* relocated=persistentBuild(moved,second,32u*1024u*1024u);CHECK(relocated);
 CHECK(xlsFrontendIrResultModule(relocated)->nodes!=xlsFrontendIrResultModule(second)->nodes && xlsFrontendIrResultPersistentWork(relocated).nodesCopied>0);
 CHECK(persistentEqual(relocated,moved));CHECK(persistentEqual(second,independent));
 xls_ir_result* held=persistentBuild(moved,relocated,32u*1024u*1024u);CHECK(held);
 CHECK(expectView(held,relocated));
 xlsFrontendIrResultDestroy(second);xlsFrontendIrResultDestroy(relocated);xl6AstFree(independent);
 CHECK(persistentEqual(held,moved));
 xls_ir_result* zero=persistentBuild(moved,held,0);CHECK(zero);
 CHECK(!xlsFrontendIrResultPersistentWork(zero).reused && xlsFrontendIrResultModule(zero)->nodes!=xlsFrontendIrResultModule(held)->nodes);
 CHECK(persistentEqual(zero,moved));xlsFrontendIrResultDestroy(zero);
 node_view_reader readers[4];xthread* threads[4];char* expected=dump(xlsFrontendIrResultModule(held));CHECK(expected);
 for(unsigned i=0;i<4;++i){readers[i]=(node_view_reader){persistentBuild(moved,held,32u*1024u*1024u),expected,0};CHECK(readers[i].view && expectView(readers[i].view,held));}
 xlsFrontendIrResultDestroy(held);xl6AstFree(moved);
 for(unsigned i=0;i<4;++i){threads[i]=xrtThreadCreate(retireView,&readers[i],0);CHECK(threads[i]);}
 for(unsigned i=0;i<4;++i){CHECK(xrtThreadWait(threads[i])==XWAIT_OK && readers[i].okay);xrtThreadDestroy(threads[i]);}
 xrtFree(expected);xrtFree(path);xrtFree(text);return 1;
}
static int countPositionChecks(void* user)
{(void)user;return 0;}
static int cancelBeforeSharing(void* user)
{(void)user;return xlsFrontendCancelWork().kind==XLS_CANCEL_IR_VERIFY;}
static int typedPositionViews(void)
{
 const size_t budget=32u*1024u*1024u;
 char* path=xrtPathAbs("node-view-typed.xl");char* text=body(0);CHECK(path && text);
 xls_semantic_check* checked=baseChecked(path,text);CHECK(checked && xlsSemanticCheckInfo(checked).accepted);
 xls_ast_clone_options clone={.bytes=64u*1024u*1024u};
 XL6_AstNode* original=xlsAstClone(xlsSemanticCheckAst(checked),&clone,NULL);CHECK(original);
 XL6_AstNode* moved=xlsAstClone(original,&clone,NULL);CHECK(moved);
 xls_typed_module* input=xlsTypedModuleTake(original);CHECK(input);
 xls_typed_function** owners=xrtCalloc(original->childCount,sizeof(*owners));CHECK(owners);
 size_t shifted=SIZE_MAX,borrowed=0;
 for(size_t i=0;i<original->childCount;++i){
  xls_typed_function* function=xlsTypedModuleFunction(input,i);
  if(!function)continue;
  xl6AstFree(moved->children[i]);
  if(shifted==SIZE_MAX){
   int delta=7;clone.transform=shiftedNode;clone.user=&delta;
   moved->children[i]=xlsAstClone(original->children[i],&clone,NULL);CHECK(moved->children[i]);
   shifted=i;xlsTypedFunctionRelease(function);
  }else{
   owners[i]=function;moved->children[i]=original->children[i];++borrowed;
  }
 }
 CHECK(shifted!=SIZE_MAX && borrowed>8);
 xls_typed_module* changed=xlsTypedModuleTakeBorrowed(moved,owners,original->childCount);CHECK(changed);
 for(size_t i=0;i<original->childCount;++i)xlsTypedFunctionRelease(owners[i]);
 xrtFree(owners);xlsSemanticCheckDestroy(checked);

 XL6_DiagList diagnostics;xl6DiagInit(&diagnostics);
 xls_ir_result* first=xlsFrontendIrResultBuildTyped(input,&diagnostics,NULL,budget,NULL,budget);
 CHECK(first && !diagnostics.count && xlsFrontendIrResultPersistentWork(first).captured);
 xls_frontend_cancel_scope scope;xls_frontend_cancel_work work;
 xlsFrontendCancelBegin(&scope,countPositionChecks,NULL);
 xls_ir_result* same=xlsFrontendIrResultBuildTyped(input,&diagnostics,first,budget,NULL,budget);
 xlsFrontendCancelEnd(&scope,&work);
 CHECK(expectView(same,first) && !diagnostics.count && persistentEqual(same,original));
 CHECK(work.points[XLS_CANCEL_IR_NODE]>0 &&
       work.points[XLS_CANCEL_IR_NODE]<xlsFrontendIrResultModule(first)->nodeCount/2);
 xlsFrontendCancelBegin(&scope,cancelBeforeSharing,NULL);
 xls_ir_result* cancelled=xlsFrontendIrResultBuildTyped(input,&diagnostics,first,budget,NULL,budget);
 xlsFrontendCancelEnd(&scope,&work);
 CHECK(!cancelled && work.cancelled && work.points[XLS_CANCEL_IR_VERIFY]==1 && !diagnostics.count);

 xls_ir_result* shiftedView=xlsFrontendIrResultBuildTyped(changed,&diagnostics,same,budget,NULL,budget);
 CHECK(shiftedView && !diagnostics.count && xlsFrontendIrResultPersistentWork(shiftedView).nodesCopied);
 CHECK(persistentEqual(shiftedView,moved));
 xls_ir_result* shiftedAgain=xlsFrontendIrResultBuildTyped(changed,&diagnostics,shiftedView,budget,NULL,budget);
 CHECK(expectView(shiftedAgain,shiftedView) && !diagnostics.count && persistentEqual(shiftedAgain,moved));
 /* Returning to the original input matches all saved identities. The shifted
  * arena must still be relocated, since the proof is for the first arena. */
 xls_ir_result* restored=xlsFrontendIrResultBuildTyped(input,&diagnostics,shiftedAgain,budget,NULL,budget);
 CHECK(restored && !diagnostics.count && xlsFrontendIrResultPersistentWork(restored).nodesCopied);
 CHECK(persistentEqual(restored,original) && persistentEqual(same,original));
 xlsFrontendIrResultDestroy(restored);xlsFrontendIrResultDestroy(shiftedAgain);
 xlsFrontendIrResultDestroy(shiftedView);xlsFrontendIrResultDestroy(same);xlsFrontendIrResultDestroy(first);
 xlsTypedModuleRelease(changed);xlsTypedModuleRelease(input);xl6DiagFree(&diagnostics);
 xrtFree(path);xrtFree(text);return 1;
}
int main(void)
{xrtAtomic32Init(&checks,0);if(!sameView() || !typedPositionViews())return 1;printf("node-view passed: %u complete IR/ownership checks.\n",xrtAtomic32Load(&checks,XMEMORY_RELAXED));return 0;}
