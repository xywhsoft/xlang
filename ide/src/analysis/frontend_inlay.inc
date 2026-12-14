#include "analysis/index_inlay.h"
#include "analysis/frontend_module_graph.h"
#include "analysis/frontend_cursor_type.h"
#include "analysis/frontend_type_labels.h"

/* Re-render only display-sensitive facts. Do not modify the shared canonical
 * text, even for a function body reused by a later version of this module. */
const char* xlsSemanticIndexInlayType(const xls_semantic_index* index,size_t at,char** owned)
{
    if(!owned)return NULL;
    *owned=NULL;
    if(!index || at>=index->build.count)return NULL;
    const XL6_IndexFact* f=xlsIndexFactAt(&index->build,at);
    const char* type=f->canonical;
    if(!type || !f->type)return NULL;
    int imported=strstr(type,"__xl6_import_") && xlsTypeHasInternalName(type);
    if(!imported && !strstr(type,"__class_handle<"))return type;
    *owned=xlsCursorTypeStringLimited(index->build.root,f->type,8192,128,8192);
    if(imported)*owned=xlsModuleGraphDisplayType(index->modules,f->source,*owned);
    /* A selective import may expose a factory without exposing its
       return type. Suppress that one hint if no public spelling exists. */
    if(imported && *owned && xlsTypeHasInternalName(*owned))return "";
    return *owned;
}

/* One lazy table per viewport request. Read only top-level declarations and
 * immediate members, never walk bodies to resolve individual arguments. */
struct xls_inlay_parameters {
    xmap symbols;
    size_t visited;
    int limited;
};
void xlsInlayParametersDestroy(xls_inlay_parameters* p)
{
    if(p){xrtMapUnit(&p->symbols);xrtFree(p);}
}
static int xlsInlayCollect(xls_inlay_parameters* p,const XL6_AstNode* list,int global,
                           int (*cancel)(void*),void* user)
{
    for(size_t i=0;i<list->childCount && !p->limited;++i){
        if(!(p->visited%128) && cancel && cancel(user))return 0;
        if(++p->visited>32768){p->limited=1;break;}
        const XL6_AstNode* decl=list->children[i];
        if(!decl || decl->childCount<2)continue;
        const XL6_AstNode* items=decl->children[1];
        if(!items || items->kind!=XL6_AST_LIST)continue;
        if(global && (decl->kind==XL6_AST_CLASS || decl->kind==XL6_AST_PROTOCOL)){
            if(!xlsInlayCollect(p,items,0,cancel,user))return 0;
            continue;
        }
        if(decl->kind!=XL6_AST_FUNC && decl->kind!=XL6_AST_ASYNC_FUNC &&
           decl->kind!=XL6_AST_EXPORT_FUNC && decl->kind!=XL6_AST_EXTERN_FUNC)continue;
        uint32_t id=decl->semanticDeclaredSymbolId;
        if(!id || !items->childCount)continue;
        xbytesview key={(const unsigned char*)&id,sizeof(id)};
        if(xrtMapConstGet(&p->symbols,key))items=NULL; /* ambiguous */
        if(!xrtMapSet(&p->symbols,key,&items))return 0;
    }
    return 1;
}
static int xlsInlayLiteral(const XL6_AstNode* n)
{
    if(!n)return 0;
    switch(n->kind){
        case XL6_AST_INT:case XL6_AST_FLOAT:case XL6_AST_TIME:case XL6_AST_BOOL:
        case XL6_AST_CHAR:case XL6_AST_STRING:case XL6_AST_BYTES:case XL6_AST_NULL:return 1;
        case XL6_AST_UNARY:
            if(n->childCount!=1 || !n->text || (strcmp(n->text,"-") && strcmp(n->text,"+")))return 0;
            n=n->children[0];
            return n && (n->kind==XL6_AST_INT || n->kind==XL6_AST_FLOAT || n->kind==XL6_AST_TIME);
        default:return 0;
    }
}
const char* xlsSemanticIndexParameterHint(const xls_semantic_index* index,size_t at,
    xls_inlay_parameters** cache,int (*cancel)(void*),void* user)
{
    if(!index || !cache || at>=index->build.count)return NULL;
    const XL6_IndexBuild* b=&index->build;
    const XL6_IndexFact* f=xlsIndexFactAt(b,at);
    const XL6_AstNode* arg=f->node;
    if(arg->kind!=XL6_AST_ARG || arg->childCount!=1 || !xlsInlayLiteral(arg->children[0]) ||
       !f->parent || f->parent>at)return "";
    const XL6_IndexFact* list=xlsIndexFactAt(b,f->parent-1);
    if(!list->parent || list->parent>=f->parent || list->node->kind!=XL6_AST_LIST)return "";
    const XL6_IndexFact* caller=xlsIndexFactAt(b,list->parent-1);
    const XL6_AstNode *call=caller->node,*args=list->node;
    if(caller->source!=f->source || call->kind!=XL6_AST_CALL || call->childCount<2 ||
       call->children[1]!=args || !call->semanticTargetSymbolId || !call->range.known ||
       !call->tokenRange.known || !arg->range.known || arg->range.startOffset<call->tokenRange.endOffset ||
       arg->range.endOffset>call->range.endOffset || arg->range.startOffset>=arg->range.endOffset)return "";
    switch(call->semanticCallKind){
        case XL6_SEM_CALL_DIRECT:case XL6_SEM_CALL_GENERIC_DIRECT:case XL6_SEM_CALL_METHOD:
        case XL6_SEM_CALL_STATIC_METHOD:case XL6_SEM_CALL_PROTOCOL:break;
        default:return "";
    }
    size_t ordinal=0;
    for(;ordinal<args->childCount && ordinal<256;++ordinal){
        if(args->children[ordinal]==arg)break;
        if(!args->children[ordinal] || args->children[ordinal]->kind!=XL6_AST_ARG)return "";
    }
    if(ordinal>=args->childCount || ordinal>=256)return "";
    if(!*cache){
        xls_inlay_parameters* p=xrtCalloc(1,sizeof(*p));
        if(!p || !xrtMapInit(&p->symbols,sizeof(const XL6_AstNode*))){xrtFree(p);return NULL;}
        *cache=p;
        if(!b->root || !xlsInlayCollect(p,b->root,1,cancel,user))return NULL;
    }
    if((*cache)->limited)return "";
    uint32_t id=call->semanticTargetSymbolId;
    const XL6_AstNode* const* found=xrtMapConstGet(&(*cache)->symbols,
        (xbytesview){(const unsigned char*)&id,sizeof(id)});
    if(!found || !*found || ordinal>=(*found)->childCount)return "";
    const XL6_AstNode* param=(*found)->children[ordinal];
    if(!param || param->kind!=XL6_AST_PARAM || !param->text || !*param->text ||
       !param->childCount || !param->children[0] || !param->tokenRange.known ||
       !param->children[0]->range.known || !strncmp(param->text,"__xl6_",6))return "";
    /* The parser gives ... / *** / c_vararg a synthetic 'arg' sharing
       the type token. Only accept a distinct, written identifier. */
    if(param->children[0]->range.endOffset>param->tokenRange.startOffset ||
       param->tokenRange.endOffset-param->tokenRange.startOffset!=strlen(param->text))return "";
    return param->text;
}
