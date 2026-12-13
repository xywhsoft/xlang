#include "analysis/frontend_internal.h"
#include "analysis/frontend_cancel.h"
#include <xrt.h>
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#endif
static size_t topologyCalls,traceNodes;
static int tracing,denyTopology;
static unsigned buildMaskCalls;
static int denyBuildMask;
static const char* topologyAllocationArgument(void);
static void* trackTopologyCalloc(size_t count,size_t bytes,const char* expression)
{
    if(!strcmp(expression,"words*groups")){
        ++buildMaskCalls;if(denyBuildMask){denyBuildMask=0;return NULL;}
    }
    if(tracing && count==traceNodes && bytes==1 && !strcmp(expression,topologyAllocationArgument())){
        ++topologyCalls;if(denyTopology){denyTopology=0;return NULL;}
    }
    return xrtCalloc(count,bytes);
}
#define xrtCalloc(count,bytes) trackTopologyCalloc((count),(bytes),#count)
#include "xl6_ir.c"
#undef xrtCalloc
static const char* topologyAllocationArgument(void)
{
#ifdef XLS_NATIVE_IR_TYPE_RESOURCE_GUARD
    /* The native one-byte-per-node allocation now passes through the
     * qualified allocator helper. Keep the exact count/width and original
     * single-allocation/rejection assertions; match its parameter spelling. */
    return "n";
#else
    return "module->nodeCount";
#endif
}
#ifdef XLS_NATIVE_IR_TOPOLOGY_OBSERVER
#include "src/parser/xl6_parser_api.h"
#include "src/stdlib/xl6_stdlib.h"
#include "src/sem/xl6_sem.h"
static unsigned checks,modules,comparisons,guarded;
#define CHECK(value) do{++checks;if(!(value)){fprintf(stderr,"ir-topology-test:%d:%s\n",__LINE__,#value);return 0;}}while(0)
static int sameDiags(const XL6_DiagList* a,const XL6_DiagList* b)
{
    if(a->count!=b->count)return 0;
    for(size_t i=0;i<a->count;++i)if(a->items[i].line!=b->items[i].line || a->items[i].column!=b->items[i].column ||
        strcmp(a->items[i].message,b->items[i].message))return 0;
    return 1;
}
static char* moduleJson(const XL6_IrModule* module)
{
    XL6_Output out;if(!xl6OutputOpenMemory(&out))return NULL;xl6IrDumpModuleJson(&out,module);
    char* result=xl6OutputHasFailed(&out)?NULL:xl6OutputTakeMemoryText(&out,NULL);xl6OutputDiscard(&out);return result;
}
static int verifyPair(const XL6_IrModule* module,int expected,size_t calls,int fail,int indexed)
{
    XL6_DiagList a,b;xl6DiagInit(&a);xl6DiagInit(&b);traceNodes=module?module->nodeCount:0;
    xlsFrontendIrScanReset();tracing=1;topologyCalls=0;denyTopology=fail;
    int actual=xl6IrVerifyModule(module,&a);size_t actualCalls=topologyCalls;int actualDenied=denyTopology;
    xls_ir_scan_work work=xlsFrontendIrScanWork();tracing=0;
    xlsFrontendIrScanReset();tracing=1;topologyCalls=0;denyTopology=fail;
    int reference=xlsFrontendIrReferenceVerify(module,&b);size_t referenceCalls=topologyCalls;int referenceDenied=denyTopology;
    tracing=0;denyTopology=0;
    CHECK(actual==reference && actual==expected && sameDiags(&a,&b));
    CHECK(actualCalls==calls && referenceCalls==calls && actualDenied==referenceDenied);
    CHECK(indexed?work.indexes==1:work.indexes==0);
    CHECK(!xlsActiveIrScan);++comparisons;xl6DiagFree(&a);xl6DiagFree(&b);return 1;
}
static int hookGuards(const XL6_IrModule* module)
{
    xls_ir_scan* previous=xlsActiveIrScan;
    for(unsigned mode=0;mode<3;++mode){
        xls_ir_scan scan; xlsIrScanBegin(&scan);scan.verifying=mode!=0;scan.topologyPending=mode!=1;
        scan.module=mode==2?NULL:module;xlsActiveIrScan=&scan;
        xlsIrScanVerifyTopologyReady(module);CHECK(!scan.topology && !scan.ready && !scan.all.Data && !scan.routed.Data);
        xlsIrScanDone(&scan);CHECK(xlsActiveIrScan==previous);
    }
    return 1;
}
static int corpus(const char* source)
{
    XL6_ParseResult parsed;xl6ParseResultInit(&parsed);XL6_IrModule module;xl6IrModuleInit(&module);
    int okay=xl6ParseSource(source,"topology-unit.xl",&parsed) && xl6StdlibExpandModule(parsed.root,&parsed.diags) &&
        xl6SemCheckModuleWithIndex(parsed.root,&parsed.diags,"topology",1) && xl6IrBuildModuleFromAst(&module,parsed.root,&parsed.diags);
    if(!okay) { xl6DiagPrintText(&parsed.diags,"topology-unit.xl"); } CHECK(okay && !parsed.diags.count && module.nodeCount>8);
    char* before=moduleJson(&module);CHECK(before);
    CHECK(verifyPair(&module,1,1,0,1));CHECK(verifyPair(&module,0,1,1,0));CHECK(hookGuards(&module));
    /* The normal/reference selectors remain correctly nested. */
    xls_ir_scan outer={.originalClassifiers=1};xlsActiveIrScan=&outer;XL6_DiagList nested;xl6DiagInit(&nested);
    CHECK(xl6IrVerifyModule(&module,&nested) && !nested.count && xlsActiveIrScan==&outer && outer.originalClassifiers);
    xl6DiagFree(&nested);xlsActiveIrScan=NULL;
    for(size_t i=0;i<module.nodeCount;++i){
        XL6_IrNode saved=module.nodes[i];
        module.nodes[i].parent=UINT32_MAX;CHECK(verifyPair(&module,0,1,0,0));module.nodes[i]=saved;
        module.nodes[i].firstChild=module.childCount+1;CHECK(verifyPair(&module,0,1,0,0));module.nodes[i]=saved;
    }
    for(size_t i=0;i<module.childCount;++i){XL6_IrNodeId saved=module.children[i];module.children[i]=UINT32_MAX;
        CHECK(verifyPair(&module,0,1,0,0));module.children[i]=saved;}
    size_t* stats[]={
        &module.stats.nodeCount,&module.stats.typeCount,&module.stats.typedValueNodeCount,
        &module.stats.resolvedCallCount,&module.stats.ownershipPlanCount,&module.stats.exitPlanCount,
        &module.stats.blockCount,&module.stats.instructionCount,&module.stats.functionCount
    };
    for(size_t i=0;i<sizeof(stats)/sizeof(*stats);++i){
        ++*stats[i];
        CHECK(verifyPair(&module,0,1,0,1));
        --*stats[i];
    }
    char* after=moduleJson(&module);CHECK(after && !strcmp(before,after));xrtFree(before);xrtFree(after);
    ++modules;xl6IrModuleFree(&module);xl6ParseResultFree(&parsed);return 1;
}
static int cancelNow(void* user){(void)user;return 1;}
static int cancelledGuard(const XL6_IrModule* module)
{
    for(unsigned mode=0;mode<2;++mode){
        xls_frontend_cancel_scope scope;xls_frontend_cancel_work work;
        xlsFrontendCancelBegin(&scope,cancelNow,NULL);xlsFrontendIrScanReset();tracing=1;traceNodes=module->nodeCount;topologyCalls=0;
        XL6_DiagList diags;xl6DiagInit(&diags);int result=mode?xlsFrontendIrReferenceVerify(module,&diags):xl6IrVerifyModule(module,&diags);
        tracing=0;xlsFrontendCancelEnd(&scope,&work);CHECK(!result && !diags.count && work.cancelled && !topologyCalls && !xlsFrontendIrScanWork().indexes);
        xl6DiagFree(&diags);
    }
    return 1;
}
static int guardedStorage(void)
{
#ifdef _WIN32
    SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX|SEM_NOOPENFILEERRORBOX);
    void* memory=VirtualAlloc(NULL,4096,MEM_COMMIT|MEM_RESERVE,PAGE_NOACCESS);CHECK(memory);
    XL6_IrModule module={0};module.nodes=memory;module.nodeCount=module.nodeCapacity=1;module.root=1;module.stage=XL6_IR_STAGE_TYPED;
    CHECK(verifyPair(&module,0,0,0,0));++guarded;
    module.ready=1;module.stage=0;CHECK(verifyPair(&module,0,0,0,0));++guarded;
    module.stage=XL6_IR_STAGE_TYPED;module.root=0;CHECK(verifyPair(&module,0,0,0,0));++guarded;
    module.root=1;CHECK(cancelledGuard(&module));++guarded;
    CHECK(VirtualFree(memory,0,MEM_RELEASE));
#endif
    CHECK(verifyPair(NULL,0,0,0,0));XL6_IrModule empty={0};CHECK(verifyPair(&empty,0,0,0,0));return 1;
}
static int rejectsConversionAbi(const XL6_IrModule* module,const char* message)
{
    XL6_DiagList diags;
    xl6DiagInit(&diags);
    int accepted=xl6IrVerifyModule(module,&diags);
    int expected=!accepted && diags.count==1 && !strcmp(diags.items[0].message,message);
    xl6DiagFree(&diags);
    CHECK(expected);
    return 1;
}
static int conversionAbis(void)
{
    const char* source=
        "func convert(var boxed, array raw) as int\n"
        " array<int> values = [0]\n"
        " values = raw\n"
        " return (boxed as int) + values[0]\n"
        "end\n";
    XL6_ParseResult parsed;
    XL6_IrModule module;
    xl6ParseResultInit(&parsed);
    xl6IrModuleInit(&module);
    int okay=xl6ParseSource(source,"conversion-unit.xl",&parsed) &&
        xl6StdlibExpandModule(parsed.root,&parsed.diags) &&
        xl6SemCheckModuleWithIndex(parsed.root,&parsed.diags,"conversion",1) &&
        xl6IrBuildModuleFromAst(&module,parsed.root,&parsed.diags);
    if(!okay)xl6DiagPrintText(&parsed.diags,"conversion-unit.xl");
    CHECK(okay && !parsed.diags.count);
    XL6_IrNode* cast=NULL;
    XL6_IrNode* assignment=NULL;
    for(size_t i=0;i<module.nodeCount;++i){
        XL6_IrNode* node=&module.nodes[i];
        if(node->castAbi==XL6_IR_CAST_XVALUE_TO_I64_CHECKED)cast=node;
        if(node->implicitConversionRuntimeOp==XL6_IR_RUNTIME_ARRAY_IMPORT_CHAIN)assignment=node;
    }
    CHECK(cast && cast->castErrorAbi==XL6_IR_ERROR_ABI_MAY_RAISE);
    CHECK(assignment && assignment->implicitConversionErrorAbi==XL6_IR_ERROR_ABI_MAY_RAISE);
    const char* castMessage="typed XLIR cast has no canonical runtime identity and failure ABI";
    const char* assignmentMessage="typed XLIR contextual conversion has no canonical runtime identity and failure effect ABI";
    cast->castErrorAbi=XL6_IR_ERROR_ABI_NO_RAISE;
    CHECK(rejectsConversionAbi(&module,castMessage));
    cast->castAbi=XL6_IR_CAST_IDENTITY;
    CHECK(rejectsConversionAbi(&module,castMessage));
    cast->castAbi=XL6_IR_CAST_XVALUE_TO_I64_CHECKED;
    cast->castErrorAbi=XL6_IR_ERROR_ABI_MAY_RAISE;
    assignment->implicitConversionErrorAbi=XL6_IR_ERROR_ABI_NO_RAISE;
    CHECK(rejectsConversionAbi(&module,assignmentMessage));
    assignment->implicitConversionRuntimeOp=XL6_IR_RUNTIME_NONE;
    CHECK(rejectsConversionAbi(&module,assignmentMessage));
    assignment->implicitConversionRuntimeOp=XL6_IR_RUNTIME_ARRAY_IMPORT_CHAIN;
    assignment->implicitConversionErrorAbi=XL6_IR_ERROR_ABI_MAY_RAISE;
    CHECK(verifyPair(&module,1,1,0,1));
    xl6IrModuleFree(&module);
    xl6ParseResultFree(&parsed);
    return 1;
}
static int malformedTreeCases(void)
{
    XL6_IrNode nodes[3]={0};
    XL6_IrNodeId children[]={2,2};
    XL6_IrModule module={0};
    module.root=1;
    module.nodes=nodes;
    module.nodeCount=module.nodeCapacity=2;
    module.children=children;
    module.childCount=module.childCapacity=2;
    module.ready=1;
    module.stage=XL6_IR_STAGE_TYPED;

    /* Duplicate edges agree with the child's recorded parent. */
    nodes[0].childCount=2;
    nodes[1].parent=1;
    CHECK(verifyPair(&module,0,1,0,0));

    /* The claimed parent does not contain an edge to the node. */
    nodes[0].childCount=0;
    CHECK(verifyPair(&module,0,1,0,0));

    /* Both edges agree with their parents in a disconnected cycle. */
    module.nodeCount=module.nodeCapacity=3;
    nodes[1].firstChild=0; nodes[1].childCount=1; nodes[1].parent=3;
    nodes[2].firstChild=1; nodes[2].childCount=1; nodes[2].parent=2;
    children[0]=3;
    CHECK(verifyPair(&module,0,1,0,0));

    /* A child edge cannot point to the root. */
    module.nodeCount=module.nodeCapacity=1;
    nodes[0].childCount=1;
    children[0]=1;
    CHECK(verifyPair(&module,0,1,0,0));
    return 1;
}

static int reorderedTree(void)
{
    XL6_IrNode nodes[]={
        {.parent=2},
        {.firstChild=1,.childCount=1,.parent=3},
        {.childCount=1},
    };
    XL6_IrNodeId children[]={2,1};
    const XL6_IrModule module={.root=3,.nodes=nodes,.nodeCount=3,.children=children,.childCount=2};
    CHECK(xl6IrVerifyNodeTopology(&module,NULL));
    nodes[1].childCount=0;
    CHECK(!xl6IrVerifyNodeTopology(&module,NULL));
    return 1;
}

#if defined(XLS_NATIVE_IR_BUILD_CANDIDATES) && defined(XLS_NATIVE_IR_CLASSIFIER_PREFIXES)
#ifdef XLS_NATIVE_IR_ORDERED_INITIALIZERS
static int initializerOrder(XL6_IrModule* module)
{
    size_t count=module->valueInitializerCount;
    XL6_IrValueInitializer* rows=module->valueInitializers;
    CHECK(count>=100);
    for(size_t i=1;i<count;++i)CHECK(rows[i-1].declaration<rows[i].declaration);
    CHECK(verifyPair(module,1,1,0,1));

    XL6_IrValueInitializer first=rows[0],last=rows[count-1];
    rows[0]=last;rows[count-1]=first;
    CHECK(verifyPair(module,1,1,0,1));
    rows[count-1]=rows[1];
    CHECK(verifyPair(module,0,1,0,1));
    rows[0]=first;rows[count-1]=last;

    --module->valueInitializerCount;
    CHECK(verifyPair(module,0,1,0,1));
    ++module->valueInitializerCount;
    CHECK(verifyPair(module,1,1,0,1));
    return 1;
}
#endif

static int loopBuildCandidates(void)
{
    xstrbuf source={0};
#ifdef XLS_NATIVE_IR_MEMBER_ABI_CANDIDATES
    CHECK(xrtStrBufAppend(&source,xrtStrView(
        "class CandidateBox\n string item=\"owned\"\n"
        " func implicitValue() as string\n return item\n end\n"
        " func explicitValue() as string\n return self.item\n end\nend\n"
        "enum CandidateChoice\n Some(string value)\n None\nend\n"
        "func choose(CandidateChoice item) as string\n match item\n"
        " case Some(value)\n return value\n case None\n return \"empty\"\n end\nend\n")));
#endif
    for(unsigned i=0;i<100;++i){
        char function[256];
        int size=snprintf(function,sizeof(function),
            "func loop%u(int n) as int\n int total=0\n for i in range(n)\n total=total+i\n end\n"
            " while total<0\n total=total+1\n end\n return total\nend\n",i);
        CHECK(size>0 && (size_t)size<sizeof(function) && xrtStrBufAppend(&source,(xstrview){function,(size_t)size}));
    }
    XL6_ParseResult parsed;xl6ParseResultInit(&parsed);
    XL6_IrModule normal,reference,fallback;xl6IrModuleInit(&normal);xl6IrModuleInit(&reference);xl6IrModuleInit(&fallback);
    CHECK(xl6ParseSource(source.Data,"loop-candidates.xl",&parsed) && xl6StdlibExpandModule(parsed.root,&parsed.diags) &&
        xl6SemCheckModuleWithIndex(parsed.root,&parsed.diags,"loop_candidates",1));
    buildMaskCalls=0;
    CHECK(xl6IrBuildModuleFromAst(&normal,parsed.root,&parsed.diags) && normal.nodeCount>=1024 && buildMaskCalls==1);
    buildMaskCalls=0;
    CHECK(xlsIrClassifierReferenceBuild(&reference,parsed.root,&parsed.diags) && buildMaskCalls==0);
    denyBuildMask=1;
    CHECK(xl6IrBuildModuleFromAst(&fallback,parsed.root,&parsed.diags) && buildMaskCalls==1 && !denyBuildMask);
    char *a=moduleJson(&normal),*b=moduleJson(&reference),*c=moduleJson(&fallback);
    CHECK(a && b && c && !strcmp(a,b) && !strcmp(a,c));
    xrtFree(a);xrtFree(b);xrtFree(c);
    unsigned forLoops=0,whileLoops=0;
    for(size_t i=0;i<normal.nodeCount;++i){
        XL6_IrNode* node=&normal.nodes[i];
        if(node->kind==XL6_IR_NODE_LOOP && node->sourceKind==XL6_AST_FOR){
            CHECK(node->loopAbi!=XL6_IR_LOOP_ABI_NONE);++forLoops;
        }else if(node->kind==XL6_IR_NODE_LOOP){
            CHECK(node->loopAbi==XL6_IR_LOOP_ABI_NONE);++whileLoops;
        }
    }
    CHECK(forLoops==100 && whileLoops==100 && !xlsActiveIrBuildCandidates);
    XL6_IrNode* root=&normal.nodes[normal.root-1];
#ifdef XLS_NATIVE_IR_MEMBER_ABI_CANDIDATES
    unsigned explicitFields=0,implicitFields=0;
    xls_ir_build_candidates mask={.module=&normal};
    xlsActiveIrBuildCandidates=&mask;
    xls_ir_build_selection members=xlsIrBuildSelect(&normal,XLS_IR_BUILD_MEMBERS);
    CHECK(members.mask && members.count==normal.nodeCount);
    size_t cleanupCount=0,expected=0,patterns=0;
    xls_ir_build_selection cleanup=xlsIrBuildCleanupSelect(&normal,&cleanupCount);
    CHECK(cleanup.mask && cleanup.count==normal.nodeCount);
    size_t next=xlsIrBuildNext(cleanup,0);
    for(size_t i=0;i<normal.nodeCount;++i){
        XL6_IrNodeKind kind=normal.nodes[i].kind;
        if(kind!=XL6_IR_NODE_VALUE_DECL && kind!=XL6_IR_NODE_PATTERN)continue;
        CHECK(next==i);
        next=xlsIrBuildNext(cleanup,i+1);
        patterns+=kind==XL6_IR_NODE_PATTERN;
        ++expected;
    }
    CHECK(patterns && expected>patterns && cleanupCount==expected && next==normal.nodeCount);
    const XL6_IrModule other=normal;
    size_t otherCount=0;
    CHECK(!xlsIrBuildCleanupSelect(&other,&otherCount).mask && !otherCount);
    size_t selected=0;
    for(size_t i=xlsIrBuildNext(members,0);i<members.count;i=xlsIrBuildNext(members,i+1)){
        const XL6_IrNode* node=&normal.nodes[i];
        CHECK(node->kind==XL6_IR_NODE_MEMBER || (node->kind==XL6_IR_NODE_NAME &&
            node->implicitNameAbi==XL6_IR_IMPLICIT_NAME_CLASS_FIELD));
        if(node->memberAbi==XL6_IR_MEMBER_ABI_CLASS_FIELD_STRING_COPY){
            explicitFields+=node->kind==XL6_IR_NODE_MEMBER;
            implicitFields+=node->kind==XL6_IR_NODE_NAME;
        }
        ++selected;
    }
    CHECK(explicitFields && implicitFields && selected<normal.nodeCount);
    root->memberAbi=XL6_IR_MEMBER_ABI_LENGTH_PROTOCOL_CALL;
    root->targetSymbol=1;
    root->unionField=1;
    /* A standalone refresh still repairs the full range, even with a live mask. */
    CHECK(xl6IrRefreshMemberAbis(&normal));
    CHECK(!root->targetSymbol && root->memberAbi==XL6_IR_MEMBER_ABI_NONE && root->unionField==SIZE_MAX);
    xlsActiveIrBuildCandidates=NULL;
    xrtFree(mask.masks);
#endif
    root->loopResourceType=1;root->loopProtocolNextTarget=1;
    CHECK(xl6IrRefreshLoopAbis(&normal));
    CHECK(root->loopResourceType==XL6_IR_TYPE_INVALID && !root->loopProtocolNextTarget);
    CHECK(xl6IrVerifyModule(&normal,&parsed.diags) && !parsed.diags.count);
#ifdef XLS_NATIVE_IR_ORDERED_INITIALIZERS
    CHECK(initializerOrder(&normal));
#endif
    xl6IrModuleFree(&normal);xl6IrModuleFree(&reference);xl6IrModuleFree(&fallback);
    xl6ParseResultFree(&parsed);xrtStrBufFree(&source);return 1;
}
#endif

#ifdef XLS_NATIVE_IR_C_VARARG_SCAN
static int variadicCallLookup(void)
{
    XL6_IrNode node={.storageType=1};
    XL6_IrType type={.cAbi=XL6_IR_C_ABI_MANAGED_STRING};
    XL6_IrCallArgument arg={.expression=1};
    XL6_IrCallSite sites[]={{.origin=1,.argumentCount=1}, {.origin=1,.argumentCount=1}};
    XL6_IrModule module={.nodes=&node,.nodeCount=1,.nodeCapacity=1,
        .types={.items=&type,.count=1,.capacity=1},
        .callSites=sites,.callSiteCount=2,.callSiteCapacity=2,
        .callArguments=&arg,.callArgumentCount=1,.callArgumentCapacity=1};
    xls_ir_call_scan scan;
    xlsFrontendIrCallScanReset();
    xlsIrCallScanBegin(&scan,&module,XLS_IR_CALL_BYTES);
    CHECK(!xl6IrCVarargCallSiteHasText(&module,1));
    CHECK(xlsFrontendIrCallScanWork().indexes==1 && !xlsFrontendIrCallScanWork().queries);
    CHECK(xl6IrCallSiteGet(&module,1)==sites && xlsFrontendIrCallScanWork().queries==1);
    xlsIrCallScanDone(&scan);

    sites[1].variadicAbi=XL6_IR_CALL_VARIADIC_C;
    xlsFrontendIrCallScanReset();
    xlsIrCallScanBegin(&scan,&module,XLS_IR_CALL_BYTES);
    CHECK(!xl6IrCVarargCallSiteHasText(&module,1) && xlsFrontendIrCallScanWork().queries==1);
    xlsIrCallScanDone(&scan);

    sites[0].variadicAbi=XL6_IR_CALL_VARIADIC_C;
    for(size_t mode=0;mode<2;++mode){
        xlsFrontendIrCallScanReset();
        xlsIrCallScanBegin(&scan,&module,mode ? XLS_IR_CALL_BYTES : 0);
        CHECK(xl6IrCVarargCallSiteHasText(&module,1));
        CHECK(xlsFrontendIrCallScanWork().indexes==mode);
        xlsIrCallScanDone(&scan);
    }
    return 1;
}
#endif

static int cleanupPredecessors(void)
{
    /* Nested functions interleave in source order. Owner zero includes
     * top-level bindings. Alternate the two orderings on the same scan. */
    const xls_ir_candidate source[]={{0,2},{1,3},{4,5},{4,7},{1,8},{1,10},{0,12}};
    const size_t count=sizeof(source)/sizeof(*source);
    XL6_IrNode nodes[12]={0};
    XL6_IrModule module={.nodes=nodes,.nodeCount=12,.nodeCapacity=12};
    xls_ir_scan scan;
    xlsIrScanBegin(&scan);
    scan.module=&module;scan.nodes=nodes;scan.count=module.nodeCount;
    CHECK(xrtArrayInit(&scan.all,sizeof(XL6_IrNodeId)) &&
          xrtArrayInit(&scan.routed,sizeof(xls_ir_candidate)));
    scan.ready=1;xlsActiveIrScan=&scan;
    CHECK(!xlsIrPreviousCandidate(&module,0,13,1));
    for(size_t i=0;i<count;++i){
        CHECK(xrtArrayPush(&scan.all,&source[i].node) && xrtArrayPush(&scan.routed,&source[i]));
    }
    CHECK(xrtArraySort(&scan.routed,xlsIrCandidateCompare));
    for(unsigned owner=0;owner<=5;++owner){
        for(unsigned start=0;start<=14;++start){
            for(unsigned routed=0;routed<=1;++routed){
                XL6_IrNodeId before=start;
                for(;;){
                    XL6_IrNodeId want=0;
                    for(size_t i=0;i<count;++i)
                        if(source[i].node<before && (!routed || source[i].owner==owner))want=source[i].node;
                    XL6_IrNodeId actual=xlsIrPreviousCandidate(&module,owner,before,routed);
                    CHECK(actual==want);
                    if(!actual)break;
                    before=actual;
                }
            }
        }
    }
    CHECK(xlsIrPreviousCandidate(&module,1,11,1)==10);
    CHECK(xlsIrPreviousCandidate(&module,4,10,1)==7);
    CHECK(xlsIrPreviousCandidate(&module,4,7,0)==5);
    CHECK(xlsIrPreviousCandidate(&module,1,5,1)==3);
    CHECK(xlsIrPreviousCandidate(&module,0,3,1)==2);
    CHECK(!xlsIrPreviousCandidate(&module,0,2,1));
    CHECK(xlsIrPreviousCandidate(&module,1,UINT32_MAX,1)==10);
    XL6_IrModule other=module;
    CHECK(xlsIrPreviousCandidate(&other,1,10,1)==9);
    --module.nodeCount;
    CHECK(xlsIrPreviousCandidate(&module,1,10,1)==9);
    ++module.nodeCount;
    CHECK(xlsIrPreviousCandidate(&module,1,10,1)==8);
    CHECK(!xlsIrPreviousCandidate(&module,4,5,1));
    xlsIrScanDone(&scan);
    return 1;
}

static int run(void)
{
    const char* sources[]={
      "func leaf(int value) as int\n int local=value+1\n return local\nend\nfunc main(...) as int\n int value=leaf(2)\n return value\nend\n",
      "func values(int count) as generator<string>\n string suffix=\"owned\"\n for i in range(count)\n string item=suffix+string(i)\n yield item\n end\nend\n",
      "func guarded() as int\n string outer=\"outer\"\n try\n string inner=\"inner\"\n return 7\n catch e\n string message=e.message\n return 8\n finally\n string final=\"final\"\n end\nend\n"
    };
    for(size_t i=0;i<sizeof(sources)/sizeof(*sources);++i)CHECK(corpus(sources[i]));
    CHECK(conversionAbis());
    CHECK(malformedTreeCases());
    CHECK(reorderedTree());
    CHECK(cleanupPredecessors());
#if defined(XLS_NATIVE_IR_BUILD_CANDIDATES) && defined(XLS_NATIVE_IR_CLASSIFIER_PREFIXES)
    CHECK(loopBuildCandidates());
#endif
#ifdef XLS_NATIVE_IR_C_VARARG_SCAN
    CHECK(variadicCallLookup());
#endif
    CHECK(guardedStorage());return 1;
}
#endif
int main(void)
{
#ifdef XLS_NATIVE_IR_TOPOLOGY_OBSERVER
    if(!run())return 1;
    printf("analysis_ir_topology_test passed:%u checks;%u modules,%u comparisons,%u guarded paths;single native topology validation,full diagnostic parity,allocation rejection,node/child and conversion ABI corruptions,statistics corruption rejection,unready/stage/cancellation guards and observer scope admission\n",checks,modules,comparisons,guarded);return 0;
#else
    puts("analysis_ir_topology_test passed:observer unavailable in legacy native cohort");return 0;
#endif
}
