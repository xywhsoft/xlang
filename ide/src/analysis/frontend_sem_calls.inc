/* Included before the original call and function-value resolvers. The audited
 * shared semantic TU never changes module declaration membership or function
 * names while checking bodies. Signatures/types/bodies remain mutable and are
 * read by the original predicates on every candidate, never cached here. */
#include "analysis/frontend_sem_names.inc"
typedef struct xls_sem_call_scope {
    struct xls_sem_call_scope* previous;
    XL6_SemContext* context;
    const XL6_AstNode* root;
    XL6_AstNode** children;
    size_t count;
    xmap heads;
    xls_sem_overload_scan index;
    xls_sem_call_control* control;
    xls_sem_call_work work;
    int disabled;
} xls_sem_call_scope;
static _Thread_local xls_sem_call_scope* xlsActiveCallScope;
static _Thread_local xls_sem_call_control* xlsActiveCallControl;
size_t xlsFrontendSemCallsBudget(void)
{return xlsActiveCallControl ? xlsActiveCallControl->budget : XLS_SEM_NAMES_BYTES;}
static void xlsSemCallWorkAdd(xls_sem_call_work* out,const xls_sem_call_work* work)
{
    out->indexes+=work->indexes;out->rootVisits+=work->rootVisits;
    out->indexedQueries+=work->indexedQueries;out->linearQueries+=work->linearQueries;
    out->candidateVisits+=work->candidateVisits;
    if(work->bytes>out->bytes)out->bytes=work->bytes;
}
void xlsFrontendSemCallsBegin(xls_sem_call_control* scope,size_t bytes)
{
    memset(scope,0,sizeof(*scope));scope->previous=xlsActiveCallControl;
    scope->budget=bytes;xlsActiveCallControl=scope;
}
void xlsFrontendSemCallsEnd(xls_sem_call_control* scope,xls_sem_call_work* work)
{
    if(!scope || xlsActiveCallControl!=scope) return;
    xlsActiveCallControl=scope->previous;if(work)*work=scope->work;
    if(scope->previous)xlsSemCallWorkAdd(&scope->previous->work,&scope->work);
    memset(scope,0,sizeof(*scope));
}
static void xlsSemCallsBegin(xls_sem_call_scope* scope,XL6_SemContext* context)
{
    memset(scope,0,sizeof(*scope));scope->previous=xlsActiveCallScope;
    scope->context=context;scope->root=context->root;scope->children=context->root->children;scope->count=context->root->childCount;
    scope->control=xlsActiveCallControl;
    xls_sem_overload_work built={0};
    scope->index=xlsSemNamesBuild(scope->root,&scope->heads,
        scope->control ? scope->control->budget : XLS_SEM_NAMES_BYTES,&built);
    scope->index.work=NULL; /* The temporary builder work has ended. */
    scope->work.indexes=built.indexes;scope->work.rootVisits=built.rootVisits;scope->work.bytes=built.bytes;
    xlsActiveCallScope=scope;
}
static void xlsSemCallsEnd(xls_sem_call_scope* scope)
{
    if(xlsActiveCallScope!=scope) return;
    xlsActiveCallScope=scope->previous;
    if(scope->control) {
        xlsSemCallWorkAdd(&scope->control->work,&scope->work);
    }
    xrtFree(scope->index.next);xrtMapUnit(&scope->heads);
}
static int xlsSemCallsReady(xls_sem_call_scope* scope,XL6_SemContext* context)
{
    if(!scope || scope->context!=context) return 0;
    if(scope->root!=context->root || scope->children!=context->root->children || scope->count!=context->root->childCount)
        scope->disabled=1;
    return !scope->disabled && scope->index.next;
}
static size_t xlsSemCallFirstCandidate(XL6_SemContext* context,const char* name)
{
    xls_sem_call_scope* scope=xlsActiveCallScope;size_t first=0;
    if(xlsSemCallsReady(scope,context)) {
        size_t* found=xrtMapGet(&scope->heads,(xbytesview){(const unsigned char*)name,strlen(name)});
        first=found ? *found : context->root->childCount;++scope->work.indexedQueries;
    } else if(scope && scope->context==context) ++scope->work.linearQueries;
    if(scope && scope->context==context && first<context->root->childCount)++scope->work.candidateVisits;
    return first;
}
static size_t xlsSemCallFirst(XL6_SemContext* context,const char* name)
{
    xlsSemReadsName(context,name);
    return xlsSemCallFirstCandidate(context,name);
}
static size_t xlsSemCallNext(XL6_SemContext* context,size_t previous)
{
    xls_sem_call_scope* scope=xlsActiveCallScope;
    size_t next=xlsSemCallsReady(scope,context) ? scope->index.next[previous] : previous+1;
    if(scope && scope->context==context && next<context->root->childCount)++scope->work.candidateVisits;
    return next;
}
typedef struct xls_sem_header_iterator {xls_sem_call_scope* scope;XL6_SemContext* context;const char* name;size_t next;int indexed;} xls_sem_header_iterator;
static int xlsSemHeaderOpen(xls_sem_header_iterator* it,XL6_SemContext* ctx,const char* name)
{
    if(!ctx || !ctx->root || !name)return 0;
    xls_sem_call_scope* scope=xlsActiveCallScope;
    if(!scope || scope->context!=ctx || scope->root!=ctx->root || scope->children!=ctx->root->children || scope->count!=ctx->root->childCount || scope->disabled)return 0;
    int indexed=xlsSemCallsReady(scope,ctx);
    /* A refused large auxiliary index must not create a new quadratic path. */
    if(!indexed && ctx->root->childCount>=64)return 0;
    size_t first=0;if(indexed){const size_t* at=xrtMapConstGet(&scope->heads,(xbytesview){(const unsigned char*)name,strlen(name)});first=at ? *at : ctx->root->childCount;}
    *it=(xls_sem_header_iterator){scope,ctx,name,first,indexed};return 1;
}
static const XL6_AstNode* xlsSemHeaderNext(xls_sem_header_iterator* it)
{
    while(it->next<it->context->root->childCount){
        size_t i=it->next;it->next=it->indexed ? it->scope->index.next[i] : i+1;
        const XL6_AstNode* n=it->context->root->children[i];
        if(xl6SemIsFuncDecl(n) && xl6TextEquals(xl6SemFuncName(n),it->name))return n;
    }
    return NULL;
}
static int xlsSemReadHeaderKey(XL6_SemContext* ctx,const char* name,xstrbuf* key,size_t* count)
{
    *count=0;xls_sem_header_iterator it;if(!xlsSemHeaderOpen(&it,ctx,name))return 0;
    const XL6_AstNode* n;while((n=xlsSemHeaderNext(&it))){
        if(xlsFrontendCancelPoll() || !xlsSemKeyNode(key,n,1,1))return 0;
        ++*count;
    }
    return 1;
}
static int xlsSemHeaderValueInit(xls_sem_header_value* value,XL6_SemContext* ctx,const char* name,
    const xstrbuf* expected,size_t count,size_t limit)
{
    if(!value || !limit || count>limit/sizeof(XL6_AstNode*))return 0;
    xls_sem_header_value owned={0};xstrbuf proof={0};xls_sem_header_iterator it;size_t seen=0;
    if(!xlsSemHeaderOpen(&it,ctx,name) || !xrtArrayInit(&owned.roots,sizeof(XL6_AstNode*)) ||
       !xrtArrayResize(&owned.roots,count))goto failed;
    if(owned.roots.Capacity>limit/sizeof(XL6_AstNode*))goto failed;
    owned.bytes=owned.roots.Capacity*sizeof(XL6_AstNode*);
    const XL6_AstNode* node;while((node=xlsSemHeaderNext(&it))){
        if(seen>=count || owned.bytes>=limit)goto failed;
        size_t bytes=0;XL6_AstNode* clone=xlsSemHeaderClone(node,limit-owned.bytes,&bytes);if(!clone)goto failed;
        *(XL6_AstNode**)xrtArrayGet(&owned.roots,seen++)=clone;owned.bytes+=bytes;
        /* Independently validate representation against the original encoder,
         * once per new value. This includes path dictionary canonicalization. */
        if(!xlsSemKeyNode(&proof,clone,1,1))goto failed;
    }
    if(seen!=count || !xlsSemEqualKey(&proof,expected))goto failed;
    xrtStrBufFree(&proof);owned.ready=1;*value=owned;return 1;
failed:xrtStrBufFree(&proof);xlsSemHeaderValueUnit(&owned);return 0;
}
static int xlsSemHeaderValueEqual(const xls_sem_header_value* value,XL6_SemContext* ctx,const char* name)
{
    if(xlsActiveHeaderControl)++xlsActiveHeaderControl->work.comparisons;
    xls_sem_header_iterator it;if(!value || !value->ready || !xlsSemHeaderOpen(&it,ctx,name))return 0;
    size_t count=0;const XL6_AstNode* node;while((node=xlsSemHeaderNext(&it))){
        /* Keep the original observation's cancellation point for every actual
         * candidate,including before inspecting an unexpected extra overload. */
        if(xlsFrontendCancelPoll() || count>=value->roots.Count ||
           !xlsSemHeaderNodeEqual(*(XL6_AstNode* const*)xrtArrayConstGet(&value->roots,count),node,1,1))return 0;
        ++count;
    }
    if(count!=value->roots.Count)return 0;
    if(xlsActiveHeaderControl)++xlsActiveHeaderControl->work.matches;
    return 1;
}
