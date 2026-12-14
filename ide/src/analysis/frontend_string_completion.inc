/* Normal signature projection has already expanded the named method. Its
 * parameter names must remain attached to the module until serialization.
 * A completion marker has no spelling, so parse only the library entries
 * for this receiver, without adding declarations to unrelated scopes. */
#include "src/parser/xl6_parser_api.h"
#include "analysis/frontend_string_methods.h"

static void xlsSemStringMethod(XL6_SemContext* ctx,xls_signature_scope* signature,
    const char* name,const XL6_AstNode* function,XL6_AstNode* query)
{
    const XL6_AstNode* all=xl6SemCallableParams(function);
    const XL6_AstNode* self=all && all->childCount ? all->children[0] : NULL;
    if(!self || !self->childCount || !xl6TextEquals(self->children[0]->text,"string")){
        ctx->completionQuery->error="invalid implicit string receiver";return;
    }
    XL6_AstNode params={.kind=XL6_AST_LIST,.children=all->children+1,
                        .childCount=all->childCount-1,.childCapacity=all->childCount-1};
    XL6_AstNode* parts[]={NULL,&params};
    XL6_AstNode decl={.kind=XL6_AST_FUNC,.children=parts,.childCount=2,.childCapacity=2};
    xlsSemBuiltinMethod(ctx,signature,name,&params,xl6SemCallableReturns(function),&decl,query);
}

static void xlsSemStringMembers(XL6_SemContext* ctx,XL6_AstNode* query,xls_signature_scope* signature)
{
    XL6_CompletionQuery* q=ctx->completionQuery;
    if(signature){
        const char* name=signature->targetName;
        const char* internal=name ? xl6StdlibImplicitMethodInternalName("string",name) : NULL;
        if(!internal)return;
        for(size_t i=xlsSemCallFirst(ctx,internal);i<ctx->root->childCount && !q->error;i=xlsSemCallNext(ctx,i)){
            const XL6_AstNode* fn=ctx->root->children[i];
            if(xl6SemIsFuncDecl(fn) && xl6TextEquals(xl6SemFuncName(fn),internal))
                xlsSemStringMethod(ctx,signature,name,fn,query);
        }
        return;
    }
    size_t cursor=0;
    const char *name,*internal,*source;
    while(!q->error && xlsFrontendStringMethodNext(&cursor,&name,&internal,&source)){
        if(xlsFrontendCancelPoint(XLS_CANCEL_SEM_EXPRESSION,1)){q->error="string member query cancelled";return;}
        XL6_ParseResult parsed;
        xl6ParseResultInit(&parsed);
        int found=0;
        if(source && xl6ParseSource(source,"<stdlib>",&parsed) && parsed.root){
            for(size_t i=0;i<parsed.root->childCount && !q->error;++i){
                const XL6_AstNode* fn=parsed.root->children[i];
                if(xl6SemIsFuncDecl(fn) && xl6TextEquals(xl6SemFuncName(fn),internal)){
                    xlsSemStringMethod(ctx,NULL,name,fn,query);
                    found=1;
                }
            }
        }
        xl6ParseResultFree(&parsed);
        if(!found)q->error="cannot resolve implicit string method declaration";
    }
}
