#define main nativeBorrowReferenceMain
#include "analysis_semantic_memo_test.c"
#undef main
#include "analysis/typed_module_internal.h"
#include "analysis/function_unit_internal.h"
#include "analysis/ast_size.h"
#include "src/common/xl6_path_identity.h"
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
static int expectEager,expectNoGeometry,expectNoPlacement,unexpectedPlacement;
int __real_xlsFrontendSemCheckMemoFinal(XL6_AstNode*,XL6_DiagList*,const char*,int,const char*,const XL6_SourceReport*,const XL6_SourceReport*,const xls_sem_memo*,xls_sem_memo**,xls_sem_work*,size_t);
int __wrap_xlsFrontendSemCheckMemoFinal(XL6_AstNode* root,XL6_DiagList* diags,const char* module,int index,const char* path,
    const XL6_SourceReport* sources,const XL6_SourceReport* oldSources,const xls_sem_memo* old,xls_sem_memo** memo,xls_sem_work* work,size_t bytes)
{
    int result=__real_xlsFrontendSemCheckMemoFinal(root,diags,module,index,path,sources,oldSources,old,memo,work,bytes);
    if(expectNoPlacement && memo && *memo && xlsFrontendSemMemoNativeWork(*memo).reused)++unexpectedPlacement;
    return result;
}
static int extras(const XL6_AstNode* a,const XL6_AstNode* b)
{
    if(!a || !b)return a==b;
    if(!!a->source!=!!b->source || (a->source && (a->source->completionQuery!=b->source->completionQuery ||
       a->source->completionStart!=b->source->completionStart || a->source->completionEnd!=b->source->completionEnd)))return 0;
    if(a->semanticReceiverSymbolId!=b->semanticReceiverSymbolId || a->compiledPackageError!=b->compiledPackageError ||
       a->compiledPackageRoot!=b->compiledPackageRoot || !sameText(a->compiledPackageLink,b->compiledPackageLink))return 0;
    if(!extras(a->inferredType,b->inferredType) || !extras(a->semanticDeclaredType,b->semanticDeclaredType))return 0;
    for(size_t i=0;i<a->childCount;++i)if(!extras(a->children[i],b->children[i]))return 0;
    return 1;
}
static int complete(xls_semantic_check* result,const xls_analysis_document* docs,size_t count)
{
    CHECK(freshInContext(result,NULL,docs[0].path,docs,count));
    xls_semantic_input inputs[64];for(size_t i=0;i<count;++i)inputs[i]=(xls_semantic_input){docs[i].path,xlsTextData(docs[i].text),xlsTextSize(docs[i].text)};
    xls_semantic_check* fresh=xlsSemanticCheckCreate(docs[0].path,inputs,count,1,NULL,NULL,NULL,0);CHECK(fresh);
    CHECK(extras(xlsSemanticCheckAst(result),xlsSemanticCheckAst(fresh)));xlsSemanticCheckDestroy(fresh);return 1;
}
static char* body(unsigned value,int region,int local,int move)
{
    char* base=source(value,0,1);if(!base)return NULL;const char* at=strstr(base," return changed\r\n");xstrbuf out={0};
    int okay=at && xrtStrBufAppend(&out,(xstrview){base,3}) &&
        (!move || xrtStrBufAppend(&out,xrtStrView("// moved 中文😀\r\n"))) &&
        xrtStrBufAppend(&out,(xstrview){base+3,(size_t)(at-base)-3}) &&
        xrtStrBufAppendFormat(&out,"%-16s\r\n%-16s\r\n",region ? " if true then" : local ? " int extra=1" : "",region ? " end" : "") &&
        xrtStrBufAppend(&out,xrtStrView(at));
    char* result=okay ? xrtStrDup(out.Data) : NULL;xrtStrBufFree(&out);xrtFree(base);return result;
}
static size_t equalFunctions(const XL6_AstNode* a,const XL6_AstNode* b)
{
    if(!a || !b || a->childCount!=b->childCount)return 0;
    size_t count=0;for(size_t i=0;i<a->childCount;++i)if(a->children[i] && a->children[i]==b->children[i] && a->children[i]->kind==XL6_AST_FUNC)++count;
    return count;
}
static int editing(void)
{
    char* path=xrtPathAbs("native-borrow-中文😀.xl");xls_check_session* session=xlsCheckSessionCreate(NULL);CHECK(path && session);
    xls_analysis_document doc={"entry",path,NULL,1,1};xls_semantic_check* previous=NULL;
    for(unsigned v=0;v<7;++v){
        expectNoPlacement=v>=4;unexpectedPlacement=0;
        char* text=body(v+1,v==4,v==5,v==6);CHECK(text);
        xls_semantic_check* result=update(session,&doc,1,text);CHECK(result && xlsSemanticCheckInfo(result).accepted && complete(result,&doc,1));
        xls_sem_native_work work=xlsSemanticCheckNativeWork(result);xls_ast_materialize_work copies=xlsSemanticCheckMaterializationWork(result);
        printf("native-v%u retained=%llu groups=%llu reused=%llu retries=%llu bytes=%zu copied=%llu\n",v,
            (unsigned long long)work.retained,(unsigned long long)work.owners,(unsigned long long)work.reused,(unsigned long long)work.retries,work.bytes,(unsigned long long)copies.nodes);
        CHECK(work.bytes<=32u*1024u*1024u);
        CHECK(!unexpectedPlacement);
        if(!v)CHECK((expectEager || work.retained>=60) && !work.reused && !work.retries);
        if(v>=1 && v<=3){CHECK(expectEager ? !work.reused : work.reused>=60 && !work.retries);CHECK(equalFunctions(xlsSemanticCheckAst(previous),xlsSemanticCheckAst(result))==work.reused);}
        if(v==4)CHECK((expectEager || work.retries==1) && !work.reused);
        if(v==5)CHECK(!work.retries && !work.reused);
        if(v==6)CHECK(!work.reused && !work.retries);
        xlsSemanticCheckDestroy(previous);previous=result;xrtFree(text);
    }
    xlsCheckSessionDestroy(session);CHECK(xlsSemanticCheckValidate(previous));
    size_t functions=0;CHECK(xlsSemanticCheckFunctionCount(previous,&functions) && functions>=60);
    char error[256];xls_function_set* set=xlsSemanticCheckFunctionsCapture(previous,64u*1024u*1024u,NULL,NULL,error,sizeof(error));CHECK(set);
    xlsSemanticCheckDestroy(previous);CHECK(xlsFunctionSetInfo(set).functions==functions);xlsFunctionSetRelease(set);
    xlsTextRelease(doc.text);xrtFree(path);return 1;
}
static int backing(void)
{
    xls_ast_storage* storage=xlsAstStorageCreate(8u*1024u*1024u);CHECK(storage);
    XL6_AstNode* function=xlsAstStorageNode(storage,SIZE_MAX);CHECK(function);function->kind=XL6_AST_FUNC;
    XL6_AstNode* spare[512];for(size_t i=0;i<512;++i){spare[i]=xlsAstStorageNode(storage,SIZE_MAX);CHECK(spare[i]);spare[i]->kind=XL6_AST_TYPE;}
    XL6_AstNode* root=xl6AstNew(XL6_AST_MODULE,NULL);CHECK(root);xl6AstAddChild(root,function);CHECK(root->childCount==1);
    xls_typed_module* module=xlsTypedModuleTake(root);CHECK(module);
    xls_typed_function* owner=xlsTypedModuleFunction(module,0);CHECK(owner && !xlsTypedFunctionKnownBytes(owner));
    CHECK(!xlsTypedModuleMeasureFunctions(module,1,NULL,NULL) && !xlsTypedFunctionKnownBytes(owner));
    CHECK(xlsTypedModuleMeasureFunctions(module,8u*1024u*1024u,NULL,NULL));
    size_t known=xlsTypedFunctionKnownBytes(owner);uint64_t pool=xlsAstStorageWork(storage).bytes;
    CHECK(known>=pool && pool>512*sizeof(XL6_AstNode));
    CHECK(xlsTypedModuleMeasureFunctions(module,known,NULL,NULL));CHECK(!xlsTypedModuleMeasureFunctions(module,known-1,NULL,NULL));
    for(size_t i=0;i<512;++i)xl6AstFree(spare[i]);
    xlsAstStorageUnpin(storage);
    xlsTypedModuleRelease(module);CHECK(xlsTypedFunctionKnownBytes(owner)==known && xlsTypedFunctionRoot(owner)==function);xlsTypedFunctionRelease(owner);
    printf("backing snapshot=%zu,one retained node,full original pool upper bound=%llu\n",known,(unsigned long long)pool);return 1;
}
static int budgets(void)
{
    for(unsigned mode=0;mode<3;++mode){
        char* path=xrtPathAbs("native-budget.xl");xls_check_session* session=xlsCheckSessionCreate(NULL);CHECK(path && session);
        xls_analysis_document doc={"entry",path,NULL,1,1};char* text=body(1,0,0,0);CHECK(text);
        xls_semantic_check* first=update(session,&doc,1,text);xrtFree(text);CHECK(first && xlsSemanticCheckInfo(first).accepted);
        size_t required=xlsSemanticCheckNativeWork(first).bytes;CHECK(required>1);
        size_t limit=mode==0 ? 0 : mode==1 ? required-1 : required;
        xls_sem_native_control outer,inner;xlsFrontendSemNativeBegin(&outer,limit);xlsFrontendSemNativeBegin(&inner,SIZE_MAX);
        CHECK(xlsFrontendSemNativeBudget()==limit);text=body(2,0,0,0);CHECK(text);
        xls_semantic_check* current=update(session,&doc,1,text);xrtFree(text);CHECK(current && xlsSemanticCheckInfo(current).accepted);
        xls_sem_native_work work=xlsSemanticCheckNativeWork(current);CHECK(work.bytes<=limit);
        if(mode==2)CHECK(work.reused>=60 && !work.retries);else CHECK(!work.reused);
        if(mode==0)CHECK(!work.retained && !work.retries);
        if(mode==1)CHECK(work.retries==1);
        xlsFrontendSemNativeEnd(&inner);xlsFrontendSemNativeEnd(&outer);CHECK(complete(current,&doc,1));
        xlsSemanticCheckDestroy(first);xlsSemanticCheckDestroy(current);xlsCheckSessionDestroy(session);xlsTextRelease(doc.text);xrtFree(path);
    }
    return 1;
}
static int alwaysCancelled(void* unused){(void)unused;return 1;}
static int partial(void)
{
    for(unsigned mode=0;mode<7;++mode){
        xls_ast_storage* storage=xlsAstStorageCreate(1024u*1024u);CHECK(storage);
        XL6_AstNode* root=xl6AstNew(XL6_AST_MODULE,NULL);CHECK(root);
        XL6_AstNode* nodes[3];xls_typed_function* owners[3];
        for(size_t i=0;i<3;++i){
            nodes[i]=xlsAstStorageNode(storage,SIZE_MAX);CHECK(nodes[i]);nodes[i]->kind=XL6_AST_FUNC;
            xl6AstAddChild(root,nodes[i]);CHECK(root->childCount==i+1);
        }
        nodes[1]->text=xrtMalloc(4097);CHECK(nodes[1]->text);memset(nodes[1]->text,'x',4096);nodes[1]->text[4096]=0;
        xls_typed_module* module=xlsTypedModuleTake(root);CHECK(module);
        for(size_t i=0;i<3;++i){owners[i]=xlsTypedModuleFunction(module,i);CHECK(owners[i]);}
        size_t prefix=xlsTypedFunctionMetadataBytes(owners[0])+(size_t)xlsAstStorageWork(storage).bytes;
        size_t limit=mode==0 ? 0 : mode==1 ? prefix-1 : mode==3 ? prefix+4096 : mode==4 ? prefix+4097 : prefix;
        if(mode==5)nodes[1]->childCount=1; /* malformed,not a quota stop */
        int okay=xlsTypedModuleMeasureFunctions(module,limit,mode==6 ? alwaysCancelled : NULL,NULL);
        nodes[1]->childCount=0;
        int admitted=mode>=2 && mode<=4;CHECK(okay==admitted);
        CHECK(xlsTypedFunctionKnownBytes(owners[0])==(admitted ? mode==4 ? prefix+4097 : prefix : 0));
        CHECK(xlsTypedFunctionKnownBytes(owners[1])==(mode==4 ? prefix+4097 : 0));
        CHECK(xlsTypedFunctionKnownBytes(owners[2])==(mode==4 ? prefix+4097 : 0));
        xlsAstStorageUnpin(storage);xlsTypedModuleRelease(module);
        CHECK(xlsTypedFunctionRoot(owners[0])==nodes[0] && xlsTypedFunctionRoot(owners[1])==nodes[1]);
        xlsTypedFunctionRelease(owners[1]);xlsTypedFunctionRelease(owners[2]);
        CHECK(xlsTypedFunctionKnownBytes(owners[0])==(admitted ? mode==4 ? prefix+4097 : prefix : 0));
        xlsTypedFunctionRelease(owners[0]);
    }
    return 1;
}
static int indexRange(xls_index_range a,xls_index_range b)
{return a.known==b.known && a.startOffset==b.startOffset && a.endOffset==b.endOffset && a.startLine==b.startLine && a.startColumn==b.startColumn && a.endLine==b.endLine && a.endColumn==b.endColumn;}
static int writeIrStream(FILE* stream,const xls_semantic_check* result)
{
    const XL6_IrModule* ir=xlsSemanticCheckIr(result);
    if(!ir)return 0;
    XL6_Output output;
    xl6OutputInitStdFile(&output,stream);
    xl6IrDumpModuleJson(&output,ir);
    xl6OutputClose(&output);
    return !xl6OutputHasFailed(&output) && !ferror(stream) && ftell(stream)>0 && !fseek(stream,0,SEEK_SET);
}
static int sameLargeIr(const xls_semantic_check* actual,const xls_semantic_check* expected)
{
    FILE* left=tmpfile();
    if(!left)return 0;
    FILE* right=tmpfile();
    int same=right && writeIrStream(left,actual) && writeIrStream(right,expected);
    unsigned char a[16384],b[16384];
    while(same){
        size_t leftBytes=fread(a,1,sizeof(a),left);
        size_t rightBytes=fread(b,1,sizeof(b),right);
        same=leftBytes==rightBytes && !ferror(left) && !ferror(right) && !memcmp(a,b,leftBytes);
        if(leftBytes<sizeof(a))break;
    }
    if(fclose(left))same=0;
    if(right && fclose(right))same=0;
    return same;
}
static int largeComplete(xls_semantic_check* result,const xls_analysis_document* doc)
{
    /* The compatibility JSON index exceeds its original 32MiB output quota
     * here. Compare every native fact directly,without enlarging that quota
     * or treating two failed JSON exports as evidence of equality. */
    xls_semantic_input input={doc->path,xlsTextData(doc->text),xlsTextSize(doc->text)};
    xls_semantic_check* fresh=xlsSemanticCheckCreate(doc->path,&input,1,1,NULL,NULL,NULL,0);CHECK(fresh && xlsSemanticCheckInfo(fresh).accepted);
    CHECK(sameAst(xlsSemanticCheckAst(result),xlsSemanticCheckAst(fresh)) && extras(xlsSemanticCheckAst(result),xlsSemanticCheckAst(fresh)));
    char *a=xlsSemanticCheckReportJson(result,NULL),*b=xlsSemanticCheckReportJson(fresh,NULL);CHECK(a && b && !strcmp(a,b));xlsSemanticStringFree(a);xlsSemanticStringFree(b);
    const xls_semantic_index *left=xlsSemanticCheckTypedIndex(result),*right=xlsSemanticCheckTypedIndex(fresh);
    size_t count=xlsSemanticIndexCount(left);CHECK(left && right && count>90000 && count==xlsSemanticIndexCount(right));
    for(size_t i=0;i<count;++i){
        xls_index_point_fact p,q;CHECK(xlsSemanticIndexPointFact(left,i,&p) && xlsSemanticIndexPointFact(right,i,&q) && p.kind==q.kind);
        const xls_index_fact *x=&p.fact,*y=&q.fact;
        CHECK(sameText(x->kind,y->kind) && sameText(x->canonical,y->canonical));
        uint64_t xv[]={x->id,x->parent,x->source,x->selectionSource,x->declaredSymbol,x->symbol,x->targetSymbol,x->compoundOperatorSymbol,
            x->declaredType,x->referencedType,x->typeId,x->typeObjectId,x->typeAbi,x->typeObjectAbi,(uint64_t)x->typeOrigin};
        uint64_t yv[]={y->id,y->parent,y->source,y->selectionSource,y->declaredSymbol,y->symbol,y->targetSymbol,y->compoundOperatorSymbol,
            y->declaredType,y->referencedType,y->typeId,y->typeObjectId,y->typeAbi,y->typeObjectAbi,(uint64_t)y->typeOrigin};
        CHECK(!memcmp(xv,yv,sizeof(xv)) && indexRange(x->range,y->range) && indexRange(x->tokenRange,y->tokenRange) && indexRange(x->selectionRange,y->selectionRange));
    }
    CHECK(sameLargeIr(result,fresh));
    CHECK(xlsSemanticCheckValidate(result) && xlsSemanticCheckValidate(fresh));xlsSemanticCheckDestroy(fresh);return 1;
}
static int large(void)
{
    char* path=xrtPathAbs("native-partial-中文😀.xl");xls_check_session* session=xlsCheckSessionCreate(NULL);CHECK(path && session);
    xls_analysis_document doc={"entry",path,NULL,1,1};xls_semantic_check* previous=NULL;uint64_t full=0;
    for(unsigned v=0;v<3;++v){
        xstrbuf text={0};CHECK(xrtStrBufAppend(&text,xrtStrView("\xef\xbb\xbf" "func identity(int value) as int\r\n return value\r\nend\r\n")));
        for(unsigned i=0;i<512;++i){
            CHECK(xrtStrBufAppendFormat(&text,"func work_%u(int value) as int\r\n int local=value+%u\r\n if local>0 then\r\n",i,i));
            const char* expression=i%2 ? "identity(local)" : "local";
            for(unsigned j=0;j<12;++j)CHECK(xrtStrBufAppendFormat(&text," local=%s+1\r\n",expression));
            CHECK(xrtStrBufAppend(&text,xrtStrView(" else\r\n")));
            for(unsigned j=0;j<12;++j)CHECK(xrtStrBufAppendFormat(&text," local=%s-1\r\n",expression));
            CHECK(xrtStrBufAppend(&text,xrtStrView(" end\r\n return local\r\nend\r\n")));
        }
        CHECK(xrtStrBufAppendFormat(&text,"export func compute(int value) as int\r\n return identity(value)+%u\r\nend\r\n",v));
        xls_semantic_check* result=update(session,&doc,1,text.Data);xrtStrBufFree(&text);
        CHECK(result && xlsSemanticCheckInfo(result).accepted && largeComplete(result,&doc));
        xls_sem_native_work work=xlsSemanticCheckNativeWork(result);xls_ast_materialize_work copies=xlsSemanticCheckMaterializationWork(result);
        CHECK(work.retained>0 && work.retained<512 && work.bytes<=32u*1024u*1024u && !work.retries);
        if(!v){full=copies.nodes;CHECK(!work.reused);}
        else CHECK(work.reused>0 && copies.nodes<full && equalFunctions(xlsSemanticCheckAst(previous),xlsSemanticCheckAst(result))==work.reused);
        printf("partial-512-v%u retained=%llu reused=%llu bytes=%zu copied=%llu\n",v,
            (unsigned long long)work.retained,(unsigned long long)work.reused,work.bytes,(unsigned long long)copies.nodes);
        xlsSemanticCheckDestroy(previous);previous=result;
    }
    xlsCheckSessionDestroy(session);CHECK(xlsSemanticCheckValidate(previous) && largeComplete(previous,&doc));
    xlsSemanticCheckDestroy(previous);xlsTextRelease(doc.text);xrtFree(path);return 1;
}
static const XL6_AstNode* named(const XL6_AstNode* root,const char* name)
{
    for(size_t i=0;root && i<root->childCount;++i){const XL6_AstNode* n=root->children[i];
        if(n && n->kind==XL6_AST_FUNC && n->childCount && sameText(n->children[0]->text,name))return n;
    }
    return NULL;
}
static int asyncInvocations(void)
{
    static const char declarations[]=
        "async func addLater(int value) as int\r\n"
        " return value+1\r\n"
        "end\r\n"
        "class AsyncCounter\r\n"
        " async func read(int value) as int\r\n"
        "  return value+2\r\n"
        " end\r\n"
        "end\r\n"
        "async func total(int value) as int\r\n"
        " AsyncCounter counter=AsyncCounter()\r\n"
        " future<int> left=addLater(value)\r\n"
        " future<int> right=counter.read(value)\r\n"
        " return (await left)+(await right)\r\n"
        "end\r\n";
    char* path=xrtPathAbs("native-async-invocations.xl");
    xls_check_session* session=xlsCheckSessionCreate(NULL);
    CHECK(path && session);
    xls_analysis_document doc={"entry",path,NULL,1,1};
    xls_semantic_check* first=NULL;
    for(unsigned v=0;v<4;++v){
        xstrbuf text={0};
        char* base=source(v,0,0);CHECK(base);
        CHECK(xrtStrBufAppend(&text,(xstrview){base,3}) &&
              xrtStrBufAppend(&text,xrtStrView(declarations)) &&
              xrtStrBufAppend(&text,xrtStrView(base+3)));
        xrtFree(base);
        xls_semantic_check* current=update(session,&doc,1,text.Data);
        xrtStrBufFree(&text);
        CHECK(current && xlsSemanticCheckInfo(current).accepted && complete(current,&doc,1));
        if(!first){
            first=current;
        }else{
            CHECK(xlsSemanticCheckNativeWork(current).reused>=60 &&
                  named(xlsSemanticCheckAst(first),"helper_5")==named(xlsSemanticCheckAst(current),"helper_5"));
            xlsSemanticCheckDestroy(current);
        }
    }
    xlsCheckSessionDestroy(session);
    CHECK(xlsSemanticCheckValidate(first));
    xlsSemanticCheckDestroy(first);xlsTextRelease(doc.text);xrtFree(path);return 1;
}
static int interop(int owned)
{
    char* path=xrtPathAbs(owned ? "native-owned.xl" : "native-record.xl");xls_check_session* session=xlsCheckSessionCreate(NULL);CHECK(path && session);
    xls_analysis_document doc={"entry",path,NULL,1,1};xls_semantic_check* previous=NULL;
    for(unsigned v=0;v<2;++v){
        char* base=body(v+1,0,0,0);CHECK(base);xstrbuf text={0};CHECK(xrtStrBufAppend(&text,(xstrview){base,3}));
        if(owned){
            CHECK(xrtStrBufAppend(&text,xrtStrView("extern \"text\" @no_raise func nativeText() as point\nextern \"free\" @no_raise func nativeFree(point p)\nfunc make() as cstring\n int local=0\n")));
            for(unsigned i=0;i<12;++i)CHECK(xrtStrBufAppend(&text,xrtStrView(" local=local+1\n")));
            CHECK(xrtStrBufAppend(&text,xrtStrView(" return cstring.take(nativeText(),nativeFree)\nend\n")));
        }else CHECK(xrtStrBufAppend(&text,xrtStrView("extern \"record\" struct Record @header(\"record.h\")\n c_int value\nend\nfunc recordValue(Record value) as int\n int local=int(value.value)\n")));
        if(!owned){for(unsigned i=0;i<12;++i)CHECK(xrtStrBufAppend(&text,xrtStrView(" local=local+1\n")));CHECK(xrtStrBufAppend(&text,xrtStrView(" return local\nend\n")));}
        CHECK(xrtStrBufAppend(&text,xrtStrView(base+3)));expectNoPlacement=unexpectedPlacement=0;
        xls_semantic_check* result=update(session,&doc,1,text.Data);CHECK(result && xlsSemanticCheckInfo(result).accepted && complete(result,&doc,1));
        xls_sem_native_work work=xlsSemanticCheckNativeWork(result);
        printf("interop-owned%d-v%u native=%llu rejected-writes=%llu reused=%llu retries=%llu\n",owned,v,
            (unsigned long long)work.retained,(unsigned long long)work.readonlyDeclined,(unsigned long long)work.reused,(unsigned long long)work.retries);
        if(owned){CHECK(work.readonlyDeclined>=1);if(previous)CHECK(named(xlsSemanticCheckAst(previous),"make")!=named(xlsSemanticCheckAst(result),"make"));}
        if(v){CHECK(work.reused>=60 && !work.retries);if(!owned)CHECK(named(xlsSemanticCheckAst(previous),"recordValue")==named(xlsSemanticCheckAst(result),"recordValue"));}
        xlsSemanticCheckDestroy(previous);previous=result;xrtStrBufFree(&text);xrtFree(base);
    }
    xlsSemanticCheckDestroy(previous);xlsCheckSessionDestroy(session);xlsTextRelease(doc.text);xrtFree(path);return 1;
}
static int geometryEdits(unsigned mode)
{
    char* path=xrtPathAbs("native-type-origin-中文😀.xl");xls_check_session* session=xlsCheckSessionCreate(NULL);CHECK(path && session);
    xls_analysis_document doc={"entry",path,NULL,1,1};xls_semantic_check* previous=NULL;
    xls_sem_geometry_control control;if(mode==1)xlsFrontendSemGeometryBegin(&control,0);
    uint64_t full=0;
    for(unsigned v=0;v<3;++v){
        xstrbuf text={0};CHECK(xrtStrBufAppendFormat(&text,"\xef\xbb\xbf" "func changedStart() as int\r\n return %u\r\nend\r\n",v));
        for(unsigned i=0;i<60;++i){
            CHECK(xrtStrBufAppendFormat(&text,"func helper_%u(int value) as int\r\n int local=value+%u\r\n",i,i));
            for(unsigned j=0;j<12;++j)CHECK(xrtStrBufAppend(&text,xrtStrView(" local=local+1\r\n")));
            CHECK(xrtStrBufAppend(&text,xrtStrView(" return local\r\nend\r\n")));
        }
        CHECK(xrtStrBufAppendFormat(&text,"func compute(int value=%u) as int\r\n return value+%u\r\nend\r\nfunc main(...) as int\r\n return compute()\r\nend\r\n",mode==2 ? v : 0,v));
        expectNoPlacement=mode || expectNoGeometry;unexpectedPlacement=0;
        xls_semantic_check* result=update(session,&doc,1,text.Data);xrtStrBufFree(&text);
        CHECK(result && xlsSemanticCheckInfo(result).accepted && complete(result,&doc,1) && !unexpectedPlacement);
        xls_sem_native_work native=xlsSemanticCheckNativeWork(result);xls_sem_geometry_work geometry=xlsSemanticCheckGeometryWork(result);
        xls_ast_materialize_work copied=xlsSemanticCheckMaterializationWork(result);
        if(!v){full=copied.nodes;CHECK(!native.reused && !geometry.mapped);}
        else if(!mode && !expectNoGeometry){
            CHECK(native.reused>=61 && !native.retries && geometry.mapped>0 && geometry.reused==1 && !geometry.captured && geometry.bytes>0);
            CHECK(copied.nodes<full && equalFunctions(xlsSemanticCheckAst(previous),xlsSemanticCheckAst(result))==native.reused);
        }else CHECK(!native.reused && native.retries==1 && !geometry.mapped);
        if(mode==1 || expectNoGeometry)CHECK(!geometry.bytes);
        printf("geometry-mode%u-v%u mapped=%llu asset-reused=%llu native=%llu retries=%llu copied=%llu\n",mode,v,
            (unsigned long long)geometry.mapped,(unsigned long long)geometry.reused,(unsigned long long)native.reused,
            (unsigned long long)native.retries,(unsigned long long)copied.nodes);
        xlsSemanticCheckDestroy(previous);previous=result;
    }
    if(mode==1)xlsFrontendSemGeometryEnd(&control);
    xlsCheckSessionDestroy(session);CHECK(xlsSemanticCheckValidate(previous) && complete(previous,&doc,1));
    xlsSemanticCheckDestroy(previous);xlsTextRelease(doc.text);xrtFree(path);return 1;
}
static int offsetEdits(void)
{
    char* path=xrtPathAbs("native-offset-中文😀.xl");
    xls_check_session* session=xlsCheckSessionCreate(NULL);
    CHECK(path && session);
    xls_analysis_document doc={"entry",path,NULL,1,1};
    xls_semantic_check* held=NULL;
    xls_function_unit* captured=NULL;
    const XL6_AstNode *original=NULL,*originalPhysical=NULL;
    XL6_AstRange origin={0};
    const unsigned values[]={8,9,10,11,9,100,9};
    const size_t offsets[]={0,0,1,1,0,2,0};
    for(size_t i=0;i<sizeof(values)/sizeof(*values);++i){
        char* head=source(values[i],0,1);CHECK(head);
        xstrbuf text={0};
        CHECK(xrtStrBufAppend(&text,xrtStrView(head)));
        CHECK(xrtStrBufAppendFormat(&text,"func tail(int x) as int\r\n return x+%u\r\nend\r\n",values[i]));
        xrtFree(head);
        xls_semantic_check* result=update(session,&doc,1,text.Data);
        xrtStrBufFree(&text);
        CHECK(result && xlsSemanticCheckInfo(result).accepted && complete(result,&doc,1));
        xls_sem_native_work work=xlsSemanticCheckNativeWork(result);
        const XL6_AstNode* current=named(xlsSemanticCheckAst(result),"helper_5");
        const xls_typed_module* module=xlsFrontendCheckFunctionModule(result);
        const XL6_AstNode* root=xlsTypedModuleRoot(module);
        const XL6_AstNode* physical=named(root,"helper_5");
        CHECK(current && current->range.known && physical);
        if(!i){held=xlsSemanticCheckRetain(result);original=current;originalPhysical=physical;origin=current->range;}
        CHECK(current->range.startOffset==origin.startOffset+offsets[i] &&
              current->range.endOffset==origin.endOffset+offsets[i]);
        CHECK(current->range.startLine==origin.startLine && current->range.endLine==origin.endLine &&
              current->range.startColumn==origin.startColumn && current->range.endColumn==origin.endColumn);
        if(i && offsets[i]!=offsets[i-1]){
            if(!expectEager && !expectNoGeometry){
                CHECK(work.relocated>=60 && !work.retries && physical==originalPhysical);
                CHECK(physical->range.startOffset==origin.startOffset && physical->range.endOffset==origin.endOffset);
            }
            else CHECK(!work.relocated);
        }else CHECK(!work.relocated);
        if(!expectEager && !expectNoGeometry){
            size_t slot=0;
            while(slot<root->childCount && root->children[slot]!=physical)++slot;
            xls_typed_function* function=xlsTypedModuleFunction(module,slot);
            size_t prefix=SIZE_MAX;
            CHECK(function && xlsTypedFunctionRoot(function)==originalPhysical);
            CHECK(xlsTypedFunctionOffsetPrefix(function,&prefix)==(i>=2));
            if(i>=2)CHECK(prefix<=origin.startOffset);
            xlsTypedFunctionRelease(function);
        }
        if(i==2){
            char error[256];
            xls_function_unit* single=xlsSemanticCheckFunctionCapture(result,6,64u*1024u*1024u,NULL,NULL,error,sizeof(error));
            xls_function_set* set=xlsSemanticCheckFunctionsCapture(result,64u*1024u*1024u,NULL,NULL,error,sizeof(error));
            CHECK(single && set && (captured=xlsFunctionSetUnit(set,6))!=NULL);
            xls_function_info info=xlsFunctionUnitInfo(single);
            xls_function_node node;
            CHECK(info.name && !strcmp(info.name,"helper_5") && xlsFunctionUnitNode(single,1,&node) &&
                  node.range.known && node.range.startOffset==current->range.startOffset);
            xlsFunctionSetRelease(set);xlsFunctionUnitRelease(single);
        }
        CHECK(original->range.startOffset==origin.startOffset && original->range.endOffset==origin.endOffset);
        xlsSemanticCheckDestroy(result);
    }
    xlsCheckSessionDestroy(session);
    CHECK(xlsSemanticCheckValidate(held) && original->range.startOffset==origin.startOffset &&
          original->range.endOffset==origin.endOffset);
    xls_function_node node;
    xls_index_fact fact;
    CHECK(xlsFunctionUnitNode(captured,1,&node) && xlsFunctionUnitFact(captured,0,&fact) &&
          node.range.known && fact.range.known && node.range.startOffset==origin.startOffset+1 &&
          fact.range.startOffset==node.range.startOffset && fact.range.endOffset==node.range.endOffset);
    xlsFunctionUnitRelease(captured);
    xlsSemanticCheckDestroy(held);xlsTextRelease(doc.text);xrtFree(path);return 1;
}

static int lineEdits(void)
{
    const char* comment="// 中文😀\r\n // second line\n";
    const char* oneLine="// 12345678901234567890123456\r\n";
    const char* edits[]={"",comment,"",comment,oneLine," int injected = 1\r\n","\n",comment};
    const int lines[]={0,2,0,2,1,1,1,2};
    CHECK(strlen(comment)==strlen(oneLine));
    char* path=xrtPathAbs("native-line-placement-中文😀.xl");
    char* base=source(1,0,1);
    xls_check_session* session=xlsCheckSessionCreate(NULL);
    CHECK(path && base && session);
    const char* from=strstr(base," return changed\r\n");
    CHECK(from);

    xls_analysis_document doc={"entry",path,NULL,1,1};
    xls_semantic_check* retained=NULL;
    const XL6_AstNode* original=NULL;
    const XL6_AstNode* physical=NULL;
    XL6_AstRange anchor={0};
    uint64_t fullNodes=0;
    for(size_t i=0;i<sizeof edits/sizeof edits[0];++i){
        xstrbuf text={0};
        CHECK(xrtStrBufAppend(&text,(xstrview){base,(size_t)(from-base)}) &&
              xrtStrBufAppend(&text,xrtStrView(edits[i])) && xrtStrBufAppend(&text,xrtStrView(from)));
        xls_semantic_check* current=update(session,&doc,1,text.Data);
        xrtStrBufFree(&text);
        CHECK(current && xlsSemanticCheckInfo(current).accepted && complete(current,&doc,1));

        const XL6_AstNode* target=named(xlsSemanticCheckAst(current),"helper_5");
        CHECK(target && target->range.known && target->line==target->range.startLine);
        const XL6_AstNode* raw=named(xlsTypedModuleRoot(xlsFrontendCheckFunctionModule(current)),"helper_5");
        CHECK(raw);
        xls_sem_native_work work=xlsSemanticCheckNativeWork(current);
        xls_ast_materialize_work copies=xlsSemanticCheckMaterializationWork(current);
        if(!i){
            retained=xlsSemanticCheckRetain(current);
            original=target;
            physical=raw;
            anchor=original->range;
            fullNodes=copies.nodes;
        }
        CHECK(target->range.startOffset==anchor.startOffset+strlen(edits[i]) &&
              target->range.endOffset==anchor.endOffset+strlen(edits[i]));
        CHECK(target->range.startLine==anchor.startLine+lines[i] && target->range.endLine==anchor.endLine+lines[i] &&
              target->range.startColumn==anchor.startColumn && target->range.endColumn==anchor.endColumn);
        if(i>=1 && i<=4)CHECK(work.relocated>=60 && !work.retries && raw==physical && copies.nodes<fullNodes);
        if(i==5)CHECK(!work.relocated && raw!=physical);
        CHECK(original->range.startOffset==anchor.startOffset && original->range.startLine==anchor.startLine);
        xlsSemanticCheckDestroy(current);
    }
    xlsCheckSessionDestroy(session);
    CHECK(xlsSemanticCheckValidate(retained) && original->range.startOffset==anchor.startOffset &&
          original->range.startLine==anchor.startLine);
    xlsSemanticCheckDestroy(retained);
    xlsTextRelease(doc.text);
    xrtFree(base);
    xrtFree(path);
    return 1;
}

static int importedWidthPrefix(xstrview helpers)
{
    const char* entrySource="import width_dep\nfunc main(...) as int\n return width_dep.compute(3)\nend\n";
    char* entry=xrtPathAbs("width-entry.xl"),* dep=xrtPathAbs("width_dep.xl");
    xls_check_session* session=xlsCheckSessionCreate(NULL);
    CHECK(entry && dep && session);
    xls_analysis_document documents[]={{"entry",entry,NULL,21,0},{"dep",dep,NULL,22,0}};
    CHECK(setBody(&documents[0],entrySource));
    const char* split=strstr(helpers.Data," return local\r\n");
    CHECK(split);
    for(unsigned step=0;step<=12;++step){
        const unsigned value=step==12 ? 9 : step;
        const char* start=helpers.Data;
        xstrbuf member={0};
        if(step==12){
            const char* end=strstr(start,"\r\n");
            CHECK(end && xrtStrBufAppend(&member,xrtStrView("\xef\xbb\xbf// 文中😀")));
            start=end;
        }
        CHECK(xrtStrBufAppend(&member,(xstrview){start,(size_t)(split-start)}));
        if(step){
            CHECK(xrtStrBufAppendFormat(&member," int inserted=%u\r\n return local+inserted\r\n",value));
            start=split+strlen(" return local\r\n");
        }else start=split;
        CHECK(xrtStrBufAppend(&member,(xstrview){start,helpers.Size-(size_t)(start-helpers.Data)}) &&
              xrtStrBufAppendFormat(&member,"export func compute(int value) as int\r\n return identity(value)+%u\r\nend\r\n",value) &&
              setBody(&documents[1],member.Data));
        xrtStrBufFree(&member);
        xls_semantic_check* result=xlsCheckSessionCheck(session,documents,2,"entry",1,NULL,NULL,NULL,0);
        CHECK(result && xlsSemanticCheckInfo(result).accepted && complete(result,documents,2));
        xls_sem_native_work work=xlsSemanticCheckNativeWork(result);
        if(step==10){
            printf("imported width change: %llu relocated functions\n",(unsigned long long)work.relocated);
            CHECK(work.relocated>=24 && !work.retries);
        }
        if(step==12){
            printf("changed earlier source: %llu relocated functions\n",(unsigned long long)work.relocated);
            CHECK(work.relocated<24);
        }
        xlsSemanticCheckDestroy(result);
    }
    xlsCheckSessionDestroy(session);
    xlsTextRelease(documents[0].text);
    xlsTextRelease(documents[1].text);
    xrtFree(entry);
    xrtFree(dep);
    return 1;
}

static int importedPrefix(void)
{
    const char* entrySource="import prefix_left\nimport prefix_right\nfunc main(...) as int\n"
        " return prefix_left.compute(3)+prefix_right.compute(4)\nend\n";
    char* entry=xrtPathAbs("prefix-entry.xl");
    char* left=xrtPathAbs("prefix_left.xl");
    char* right=xrtPathAbs("prefix_right.xl");
    xls_check_session* session=xlsCheckSessionCreate(NULL);
    CHECK(entry && left && right && session);
    xls_analysis_document documents[]={{"entry",entry,NULL,1,0},{"left",left,NULL,2,0},{"right",right,NULL,3,0}};
    CHECK(setBody(&documents[0],entrySource));
    xstrbuf helpers={0};
    CHECK(xrtStrBufAppend(&helpers,xrtStrView("\xef\xbb\xbf// 中文😀\r\nfunc identity(int value) as int\r\n return value\r\nend\r\n")));
    for(unsigned i=0;i<32;++i){
        CHECK(xrtStrBufAppendFormat(&helpers,"func helper_%u(int value) as int\r\n int local=value+%u\r\n",i,i));
        for(unsigned j=0;j<24;++j)
            CHECK(xrtStrBufAppend(&helpers,xrtStrView(" local=identity(local)+1\r\n")));
        CHECK(xrtStrBufAppend(&helpers,xrtStrView(" return local\r\nend\r\n")));
    }
    CHECK(importedWidthPrefix((xstrview){helpers.Data,helpers.Size}));
    const char* variants[]={" return value+0", " return value+1", " int added=value+1\r\n return added"};
    xls_semantic_check* previous=NULL;
    for(size_t i=0;i<=4;++i){
        xstrbuf member={0};
        if(i>=3){
            const char* firstInitializer=strstr(helpers.Data," int local=value+0\r\n");
            const char* firstReturn=strstr(helpers.Data," return local\r\n");
            CHECK(firstInitializer && firstReturn);
            const char* from=helpers.Data;
            if(i==4){
                const char* value=strchr(firstInitializer,'0');
                CHECK(value && xrtStrBufAppend(&member,(xstrview){from,(size_t)(value-from)}) &&
                      xrtStrBufAppend(&member,xrtStrView("7")));
                from=value+1;
            }
            CHECK(xrtStrBufAppend(&member,(xstrview){from,(size_t)(firstReturn-from)}) &&
                  xrtStrBufAppend(&member,xrtStrView(" int inserted=local\r\n")));
            from=firstReturn;
            if(i==4){
                const char* secondReturn=strstr(firstReturn+1," return local\r\n");
                CHECK(secondReturn && xrtStrBufAppend(&member,(xstrview){from,(size_t)(secondReturn-from)}) &&
                      xrtStrBufAppend(&member,xrtStrView(" int inserted=local\r\n")));
                from=secondReturn;
            }
            CHECK(xrtStrBufAppend(&member,xrtStrView(from)));
        }else CHECK(xrtStrBufAppend(&member,(xstrview){helpers.Data,helpers.Size}));
        CHECK(xrtStrBufAppendFormat(&member,"export func compute(int value) as int\r\n%s\r\nend\r\n",variants[i<3 ? i : 2]));
        CHECK(setBody(&documents[1],member.Data));
        if(!i)CHECK(setBody(&documents[2],member.Data));
        xrtStrBufFree(&member);
        xls_semantic_check* current=xlsCheckSessionCheck(session,documents,3,"entry",1,NULL,NULL,NULL,0);
        CHECK(current && xlsSemanticCheckInfo(current).accepted && complete(current,documents,3));
        if(i>=3)CHECK(!xlsSemanticCheckNativeWork(current).retries);
        if(i==2){
            xls_sem_native_work work=xlsSemanticCheckNativeWork(current);
            CHECK(!work.retries && work.reused>=32);
            const XL6_AstNode* old=xlsSemanticCheckAst(previous);
            const XL6_AstNode* now=xlsSemanticCheckAst(current);
            CHECK(old->childCount==now->childCount);
            size_t shared=0;
            for(size_t slot=0;slot<now->childCount;++slot){
                const char* path=xl6AstSourcePath(now->children[slot]);
                if(old->children[slot]==now->children[slot]){
                    CHECK(path && xl6PathIdentityEqual(path,left)==1);
                    ++shared;
                }
            }
            CHECK(shared==work.reused);
        }
        xlsSemanticCheckDestroy(previous);
        previous=current;
    }
    /* An error before the remaining borrowed functions still has to report
     * a later error in the other source after the private attempt is discarded. */
    const char* identity=strstr(helpers.Data,"return value\r\n");
    CHECK(identity);
    xstrbuf leftError={0},rightError={0};
    CHECK(xrtStrBufAppend(&leftError,(xstrview){helpers.Data,(size_t)(identity-helpers.Data)}) &&
          xrtStrBufAppend(&leftError,xrtStrView("return \"左侧错误😀\"")) &&
          xrtStrBufAppend(&leftError,xrtStrView(identity+strlen("return value"))) &&
          xrtStrBufAppendFormat(&leftError,"export func compute(int value) as int\r\n%s\r\nend\r\n",variants[2]));
    CHECK(xrtStrBufAppend(&rightError,(xstrview){helpers.Data,helpers.Size}) &&
          xrtStrBufAppend(&rightError,xrtStrView("export func compute(int value) as int\r\n return \"右侧错误😀\"\r\nend\r\n")) &&
          setBody(&documents[1],leftError.Data) && setBody(&documents[2],rightError.Data));
    xls_semantic_check* rejected=xlsCheckSessionCheck(session,documents,3,"entry",1,NULL,NULL,NULL,0);
    CHECK(rejected && !xlsSemanticCheckInfo(rejected).accepted && xlsSemanticCheckInfo(rejected).diagnostics==2);
    CHECK(xlsSemanticCheckNativeWork(rejected).retries==1 && !xlsSemanticCheckNativeWork(rejected).reused);
    xls_check_diagnostic first,second;
    CHECK(xlsSemanticCheckDiagnostic(rejected,0,&first) && xlsSemanticCheckDiagnostic(rejected,1,&second));
    CHECK(xl6PathIdentityEqual(first.path,left)==1 && xl6PathIdentityEqual(second.path,right)==1);
    CHECK(complete(rejected,documents,3) && xlsSemanticCheckValidate(previous));
    xlsSemanticCheckDestroy(rejected);
    xrtStrBufFree(&leftError);
    xrtStrBufFree(&rightError);
    xlsSemanticCheckDestroy(previous);
    xlsCheckSessionDestroy(session);
    for(size_t i=0;i<3;++i)xlsTextRelease(documents[i].text);
    xrtStrBufFree(&helpers);
    xrtFree(entry);
    xrtFree(left);
    xrtFree(right);
    return 1;
}
int main(int argc,char** argv)
{
    if(argc>2 || (argc==2 && strcmp(argv[1],"--expect-eager") && strcmp(argv[1],"--expect-no-geometry")))return 2;
    expectEager=argc==2 && !strcmp(argv[1],"--expect-eager");expectNoGeometry=argc==2 && !strcmp(argv[1],"--expect-no-geometry");
    xrtAtomic32Init(&checks,0);if(!editing())return 1;
    if(!expectEager && (!backing() || !budgets() || !partial() || !large() ||
       !asyncInvocations() || !interop(0) || !interop(1) || !importedPrefix()))return 1;
    if(!expectEager && (!geometryEdits(0) || !geometryEdits(1) || !geometryEdits(2)))return 1;
    if(!offsetEdits())return 1;
    if(!expectEager && !expectNoGeometry && !lineEdits())return 1;
    printf("analysis_native_borrow_test passed:%u checks;actual ordinary native root identity,complete fresh AST/index/IR parity,region/symbol eager retries,lifetime\n",xrtAtomic32Load(&checks,XMEMORY_RELAXED));return 0;
}
#else
int main(void){puts("analysis_native_borrow_test skipped:old native representation");return 0;}
#endif
