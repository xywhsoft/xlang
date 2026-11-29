/* Compile the actual generated frontend privately with one-shot XRT
 * operation refusals. Product code has no fault hook. The ordinary core's
 * semantic TU is not pulled from the archive: this fixture supplies it. */
#include "analysis/completion_session.h"
#include "analysis/signature_session.h"
#include "analysis/signature_internal.h"
#include "analysis/frontend_internal.h"
#include <xrt.h>
#include <stdio.h>
#include <string.h>
static _Thread_local size_t failRawSize;
static _Thread_local unsigned failRawNth,failTailOnce;
static _Thread_local xmap* observedSourcePool;
static _Thread_local unsigned sourceLookups,sourceInsertions,failSourceInsertion;
static int denyTail(size_t count,size_t size);
static bool bodyArrayInit(xarray* array,size_t size)
{if(size==failRawSize && failRawNth && !--failRawNth)return false;return xrtArrayInit(array,size);}
static void* bodyCalloc(size_t count,size_t size)
{if(denyTail(count,size)){failRawNth=1;return NULL;}return xrtCalloc(count,size);}
static bool bodyMapHas(const xmap* map,xbytesview key)
{if(observedSourcePool && map==observedSourcePool)++sourceLookups;return xrtMapHas(map,key);}
static bool bodyMapSet(xmap* map,xbytesview key,const void* value)
{if(observedSourcePool && map==observedSourcePool && ++sourceInsertions==failSourceInsertion)return false;return xrtMapSet(map,key,value);}
#define xrtArrayInit bodyArrayInit
#define xrtCalloc bodyCalloc
#define xrtMapHas bodyMapHas
#define xrtMapSet bodyMapSet
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wextra"
#pragma GCC diagnostic ignored "-Wpointer-sign"
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wunused-variable"
#pragma GCC diagnostic ignored "-Wunused-but-set-variable"
#pragma GCC diagnostic ignored "-Wformat-truncation"
#pragma GCC diagnostic ignored "-Wdangling-pointer"
#include "xl6_sem.c"
#pragma GCC diagnostic pop
#undef xrtArrayInit
#undef xrtCalloc
#undef xrtMapHas
#undef xrtMapSet
static int denyTail(size_t count,size_t size)
{
 if(failTailOnce && count==1 && size==sizeof(xls_sem_tail) && xlsActiveSemBuild && xlsActiveSemBuild->bodyJobs.Count){--failTailOnce;return 1;}
 return 0;
}
static unsigned checks;
#define CHECK(v) do{++checks;if(!(v)){fprintf(stderr,"analysis_completion_body_failure_test:%d: %s\n",__LINE__,#v);return 0;}}while(0)
static int sourcePool(void)
{
 const char* path="重复😀.xl";
 const char* otherPath="other.xl";
 XL6_AstNode* root=xl6AstNew(XL6_AST_MODULE,NULL);
 XL6_AstNode* first=xl6AstNew(XL6_AST_BLOCK,NULL);
 XL6_AstNode* second=xl6AstNew(XL6_AST_BLOCK,NULL);
 XL6_AstNode* other=xl6AstNew(XL6_AST_BLOCK,NULL);
 XL6_AstNode* again=xl6AstNew(XL6_AST_BLOCK,NULL);
 XL6_AstNode* unsourced=xl6AstNew(XL6_AST_BLOCK,NULL);
 CHECK(root && first && second && other && again && unsourced);
 for(unsigned i=0;i<64;++i){
  XL6_AstNode* a=xl6AstNew(XL6_AST_BLOCK,NULL);
  XL6_AstNode* b=xl6AstNew(XL6_AST_BLOCK,NULL);
  CHECK(a && b);xl6AstAddChild(first,a);xl6AstAddChild(second,b);
 }
 CHECK(first->childCount==64 && second->childCount==64);
 CHECK(xl6AstSetSourceTree(first,path) && xl6AstSetSourceTree(second,path) && xl6AstSetSourceTree(other,otherPath));
 CHECK(first->source!=second->source);
 first->source->completionQuery=1;first->source->completionStart=9;first->source->completionEnd=11;
 second->source->completionQuery=1;second->source->completionStart=20;second->source->completionEnd=24;
 xl6AstCopySource(again,first);
 xl6AstAddChild(root,first);xl6AstAddChild(root,unsourced);xl6AstAddChild(root,second);
 xl6AstAddChild(root,other);xl6AstAddChild(root,again);
 CHECK(root->childCount==5);
 xmap sources={0};
 CHECK(xrtMapInit(&sources,sizeof(XL6_AstNode*)) && xrtMapSetDrop(&sources,xlsSemSourceUnpin,NULL));
 observedSourcePool=&sources;sourceLookups=sourceInsertions=0;failSourceInsertion=2;
 CHECK(!xlsSemSourcePool(root,&sources) && sourceLookups==3 && sourceInsertions==2 && xrtMapCount(&sources)==1);
 observedSourcePool=NULL;xrtMapUnit(&sources);
 CHECK(xrtMapInit(&sources,sizeof(XL6_AstNode*)) && xrtMapSetDrop(&sources,xlsSemSourceUnpin,NULL));
 observedSourcePool=&sources;sourceLookups=sourceInsertions=failSourceInsertion=0;
 CHECK(xlsSemSourcePool(root,&sources) && sourceLookups==4 && sourceInsertions==2 && xrtMapCount(&sources)==2);
 observedSourcePool=NULL;
 XL6_AstNode* const* pin=xrtMapConstGet(&sources,(xbytesview){(const unsigned char*)path,strlen(path)});
 CHECK(pin && (*pin)->source==first->source);
 xl6AstFree(root);
 CHECK((*pin)->source->completionQuery==1 && (*pin)->source->completionStart==9 && (*pin)->source->completionEnd==11);
 xrtMapUnit(&sources);return 1;
}
static int sameText(const char* a,const char* b) { return a && b ? !strcmp(a,b) : a==b; }
static int sameRange(XL6_AstRange a,XL6_AstRange b)
{ return a.known==b.known && a.startOffset==b.startOffset && a.endOffset==b.endOffset && a.startLine==b.startLine && a.startColumn==b.startColumn && a.endLine==b.endLine && a.endColumn==b.endColumn; }
static int sameAst(const XL6_AstNode* a,const XL6_AstNode* b)
{
    if(!a || !b) return a==b;
    if(a->kind!=b->kind || a->flags!=b->flags || !sameText(a->text,b->text) || !sameText(a->doc,b->doc) ||
       a->literalSize!=b->literalSize || a->literalScalar!=b->literalScalar || a->literalDecoded!=b->literalDecoded || !!a->literalData!=!!b->literalData ||
       (a->literalSize && memcmp(a->literalData,b->literalData,a->literalSize)) || a->line!=b->line || a->column!=b->column ||
       !sameRange(a->range,b->range) || !sameRange(a->tokenRange,b->tokenRange) || !sameText(xl6AstSourcePath(a),xl6AstSourcePath(b)) ||
       !!a->source!=!!b->source || (a->source && (a->source->completionQuery!=b->source->completionQuery || a->source->completionStart!=b->source->completionStart || a->source->completionEnd!=b->source->completionEnd)) || a->semanticTypeId!=b->semanticTypeId || a->semanticTypeAbiId!=b->semanticTypeAbiId || a->semanticSymbolId!=b->semanticSymbolId ||
       a->semanticDeclaredSymbolId!=b->semanticDeclaredSymbolId || a->semanticTargetSymbolId!=b->semanticTargetSymbolId ||
       a->semanticCompoundOperatorSymbolId!=b->semanticCompoundOperatorSymbolId || a->semanticCallKind!=b->semanticCallKind ||
       a->semanticLvalueKind!=b->semanticLvalueKind || a->semanticOwnership!=b->semanticOwnership || a->semanticExitKind!=b->semanticExitKind ||
       a->semanticScopeDepth!=b->semanticScopeDepth || a->semanticTargetScopeDepth!=b->semanticTargetScopeDepth ||
       a->semanticRegionId!=b->semanticRegionId || a->semanticTargetRegionId!=b->semanticTargetRegionId || a->childCount!=b->childCount) return 0;
    if(!sameAst(a->inferredType,b->inferredType) || !sameAst(a->semanticDeclaredType,b->semanticDeclaredType)) return 0;
    for(size_t i=0;i<a->childCount;++i) if(!sameAst(a->children[i],b->children[i])) return 0;
    return 1;
}


static int setSource(xls_analysis_document* doc,unsigned generation,int signature,size_t* offset)
{
 xstrbuf text={0};
 for(unsigned i=0;i<16;++i)CHECK(xrtStrBufAppendFormat(&text,"func stable_%u(int value) as int\n if value>0 then\n return value+%u\n end\n return 0\nend\n",i,i));
 CHECK(xrtStrBufAppend(&text,xrtStrView("func choose(int left,string right) as int\n return left\nend\nfunc choose(int left,int right) as int\n return right\nend\nfunc main(...) as int\n")));
 if(signature){CHECK(xrtStrBufAppendFormat(&text," return choose(stable_0(7),\"%u\")\nend\n",generation));*offset=(size_t)(strrchr(text.Data,'"')-text.Data);}
 else{CHECK(xrtStrBufAppendFormat(&text," int completionLocal=stable_0(%u)\n return completionL\nend\n",generation));*offset=(size_t)(strstr(text.Data,"return completionL")-text.Data)+strlen("return completionL");}
 xls_text* next=xlsTextCreate(text.Data,text.Size,1024*1024,NULL);CHECK(next);xlsTextRelease(doc->text);doc->text=next;++doc->revision;xrtStrBufFree(&text);return 1;
}
static int completionParity(xls_semantic_completion* result,const xls_analysis_document* doc,size_t offset)
{
 xls_semantic_input in={doc->path,xlsTextData(doc->text),xlsTextSize(doc->text)};
 xls_semantic_completion* fresh=xlsSemanticCompletionCreate(doc->path,doc->path,offset,&in,1,NULL,NULL,NULL,0);CHECK(fresh && xlsSemanticCompletionInfo(fresh).available);
 char *a=xlsSemanticCompletionJson(result,NULL),*b=xlsSemanticCompletionJson(fresh,NULL);CHECK(a && b && !strcmp(a,b));xlsSemanticStringFree(a);xlsSemanticStringFree(b);
 CHECK(sameAst(xlsSemanticCompletionAst(result),xlsSemanticCompletionAst(fresh)));xlsSemanticCompletionDestroy(fresh);return 1;
}
static int completionFailures(void)
{
 char* path=xrtPathAbs("completion-body-failures.xl");CHECK(path);xls_analysis_document doc={.key="entry",.path=path,.identity=1};
 xls_completion_session* session=xlsCompletionSessionCreate(NULL);CHECK(session);size_t offset=0;
 CHECK(setSource(&doc,0,0,&offset));xls_semantic_completion* initial=xlsCompletionSessionQuery(session,&doc,1,"entry","entry",offset,NULL,NULL,NULL,0);CHECK(initial && xlsSemanticCompletionInfo(initial).available);xlsSemanticCompletionDestroy(initial);
 CHECK(setSource(&doc,1,0,&offset));xls_semantic_completion* first=xlsCompletionSessionQuery(session,&doc,1,"entry","entry",offset,NULL,NULL,NULL,0);CHECK(first && xlsSemanticCompletionTailWork(first).bodyFunctions>=16);
 char* before=xlsSemanticCompletionJson(first,NULL);CHECK(before);failRawNth=1;
 CHECK(!xlsSemanticCompletionAst(first) && !failRawNth && xlsSemanticCompletionInfo(first).available);
 xls_sem_tail_work w=xlsSemanticCompletionTailWork(first);CHECK(w.bodyFailures==1 && !w.bodyMaterialized && !w.materialized);
 char* after=xlsSemanticCompletionJson(first,NULL);CHECK(after && !strcmp(before,after));xlsSemanticStringFree(after);xlsSemanticStringFree(before);
 CHECK(completionParity(first,&doc,offset));w=xlsSemanticCompletionTailWork(first);CHECK(w.bodyFailures==1 && w.bodyMaterialized==w.bodyFunctions && w.materialized);
 CHECK(setSource(&doc,2,0,&offset));xls_semantic_completion* partial=xlsCompletionSessionQuery(session,&doc,1,"entry","entry",offset,NULL,NULL,NULL,0);CHECK(partial && xlsSemanticCompletionTailWork(partial).bodyFunctions>=16);
 failRawNth=2;CHECK(!xlsSemanticCompletionAst(partial) && !failRawNth);w=xlsSemanticCompletionTailWork(partial);CHECK(w.bodyMaterialized==1 && w.bodyFailures==1 && !w.materialized);
 /* A later query may read this immutable memo while its prior AST remains
  * partially materialized. Destruction needs neither a retry nor old owner. */
 CHECK(setSource(&doc,3,0,&offset));xls_semantic_completion* next=xlsCompletionSessionQuery(session,&doc,1,"entry","entry",offset,NULL,NULL,NULL,0);CHECK(next && xlsSemanticCompletionInfo(next).available && completionParity(next,&doc,offset));xlsSemanticCompletionDestroy(partial);xlsSemanticCompletionDestroy(next);
 CHECK(setSource(&doc,4,0,&offset));failTailOnce=1;
 xls_semantic_completion* fallback=xlsCompletionSessionQuery(session,&doc,1,"entry","entry",offset,NULL,NULL,NULL,0);CHECK(fallback && !failTailOnce && !failRawNth && xlsSemanticCompletionInfo(fallback).available);
 w=xlsSemanticCompletionTailWork(fallback);CHECK(w.bodyRetries==1 && !w.deferred && !w.bodyFunctions && completionParity(fallback,&doc,offset));xlsSemanticCompletionDestroy(fallback);
 xlsCompletionSessionDestroy(session);CHECK(xlsSemanticCompletionAst(first));xlsSemanticCompletionDestroy(first);xlsTextRelease(doc.text);xrtFree(path);return 1;
}
static int sameSignatures(xls_signature_help* result,xls_signature_help* fresh)
{
 xls_signature_info a=xlsSignatureInfo(result),b=xlsSignatureInfo(fresh);CHECK(a.available && b.available && a.count==b.count && a.activeSignature==b.activeSignature && a.argument==b.argument && a.offset==b.offset);
 for(size_t i=0;i<a.count;++i){xls_signature_item x,y;CHECK(xlsSignatureItem(result,i,&x) && xlsSignatureItem(fresh,i,&y) && sameText(x.label,y.label) && sameText(x.documentation,y.documentation) && x.parameters==y.parameters && x.activeParameter==y.activeParameter && x.symbol==y.symbol);
  for(size_t j=0;j<x.parameters;++j){xls_signature_parameter p,q;CHECK(xlsSignatureParameter(result,i,j,&p) && xlsSignatureParameter(fresh,i,j,&q) && sameText(p.name,q.name) && p.labelStart==q.labelStart && p.labelEnd==q.labelEnd && p.optional==q.optional && p.variadic==q.variadic);}
 }
 char *left=xlsSignatureInputJson(result,NULL),*right=xlsSignatureInputJson(fresh,NULL);CHECK(left && right && !strcmp(left,right));xlsSemanticStringFree(left);xlsSemanticStringFree(right);
 CHECK(sameAst(xlsSemanticCompletionAst(xlsSignatureSemantic(result)),xlsSemanticCompletionAst(xlsSignatureSemantic(fresh))));return 1;
}
static int signatureFailure(void)
{
 char* path=xrtPathAbs("signature-body-failures.xl");CHECK(path);xls_analysis_document doc={.key="entry",.path=path,.identity=7};xls_signature_session* session=xlsSignatureSessionCreate(NULL);CHECK(session);size_t offset=0;
 CHECK(setSource(&doc,0,1,&offset));xls_signature_help* first=xlsSignatureSessionQueryInContext(session,NULL,&doc,1,"entry","entry",offset,NULL,NULL,NULL,0);CHECK(first && xlsSignatureInfo(first).available);xlsSignatureRelease(first);
 CHECK(setSource(&doc,1,1,&offset));failTailOnce=1;
 xls_signature_help* result=xlsSignatureSessionQueryInContext(session,NULL,&doc,1,"entry","entry",offset,NULL,NULL,NULL,0);CHECK(result && !failTailOnce && !failRawNth && xlsSignatureInfo(result).available);
 CHECK(xlsSemanticCompletionTailWork(xlsSignatureSemantic(result)).bodyRetries==1);
 xls_semantic_input in={path,xlsTextData(doc.text),xlsTextSize(doc.text)};xls_signature_help* fresh=xlsSignatureCreateInContext(NULL,path,path,offset,&in,1,NULL,NULL,NULL,0);CHECK(fresh && sameSignatures(result,fresh));
 xlsSignatureSessionDestroy(session);xlsTextRelease(doc.text);CHECK(xlsSignatureInfo(result).available);xlsSignatureRelease(result);xlsSignatureRelease(fresh);xrtFree(path);return 1;
}
int main(void)
{
 failRawSize=sizeof(xls_sem_raw);
 if(!sourcePool() || !completionFailures() || !signatureFailure())return 1;
 printf("analysis_completion_body_failure_test passed: %u checks;real generated frontend,one-shot container refusals,atomic/delayed/partial AST retry,independent memo lifetime,and original-route completion/signature fallback\n",checks);return 0;
}

/* Exercise the original semantic-fact body-view fallback deliberately. The
 * separate raw-native fixture tests the default compiler-copy producer.
 * No language/parity/failure assertion below is relaxed. */
#include "analysis/frontend_raw_body.h"
int __wrap_xlsRawBodyMemoAdmit(const void* memo,xls_raw_unit* unit,const char* path,const XL6_AstRange* range,size_t* bytes)
{(void)memo;(void)unit;(void)path;(void)range;(void)bytes;return 0;}
