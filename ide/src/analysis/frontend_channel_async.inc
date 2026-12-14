/* The compiler only expands these generic helpers when a spelled method is
 * present. A completion marker must not add declarations to the edited
 * module. Read the same library source privately for the bare receiver. */
#include "analysis/frontend_channel_methods.h"
#include "src/parser/xl6_parser_api.h"
#include "src/stdlib/xl6_stdlib_data.h"

static void xlsSemChannelAsyncMethod(XL6_SemContext* ctx,const XL6_AstNode* types,
    const XL6_AstNode* fn,const char* name,XL6_AstNode* query,xls_signature_scope* signature)
{
    const XL6_AstNode* all=xl6SemCallableParams(fn);
    const XL6_AstNode* self=all && all->childCount ? all->children[0] : NULL;
    const XL6_AstNode* generics=xl6SemFuncTypeParams(fn);
    XL6_CompletionQuery* q=ctx->completionQuery;
    if(!generics || generics->childCount!=1 || !self || !self->childCount ||
       !xl6SemIsChannelTypeName(self->children[0]->text)){
        q->error="invalid implicit channel receiver";return;
    }
    XL6_AstNode params={.kind=XL6_AST_LIST,.children=all->children+1,
                        .childCount=all->childCount-1,.childCapacity=all->childCount-1};
    XL6_AstNode* generic=xl6SemFunctionTypeFromCallableParts(&params,xl6SemCallableReturns(fn),query);
    XL6_AstNode* concrete=generic ? xl6SemSubstituteGenericTypeArgs(generics,types,generic) : NULL;
    xl6AstFree(generic);
    if(!concrete){q->error="cannot specialize implicit channel method";return;}
    if(signature){
        /* Names belong to the real module, not a short-lived substitution. */
        XL6_AstNode* parts[]={NULL,&params};
        XL6_AstNode decl={.kind=XL6_AST_FUNC,.children=parts,.childCount=2,.childCapacity=2};
        xlsSemSignatureOffer(ctx,&decl,concrete,name);
    }else xl6CompletionAdd(q,name,"method",0,NULL,xl6SemCompletionType(ctx,concrete));
    xl6AstFree(concrete);
}

static void xlsSemChannelAsyncMembers(XL6_SemContext* ctx,const XL6_AstNode* types,
    XL6_AstNode* query,xls_signature_scope* signature)
{
    XL6_CompletionQuery* q=ctx->completionQuery;
    if(signature){
        const char* name=signature->targetName;
        const char* internal=name ? xl6StdlibImplicitMethodInternalName("channel",name) : NULL;
        if(!internal)return;
        for(size_t i=xlsSemCallFirst(ctx,internal);i<ctx->root->childCount && !q->error;i=xlsSemCallNext(ctx,i)){
            const XL6_AstNode* fn=ctx->root->children[i];
            if(xl6SemIsFuncDecl(fn) && xl6TextEquals(xl6SemFuncName(fn),internal))
                xlsSemChannelAsyncMethod(ctx,types,fn,name,query,signature);
        }
        return;
    }
    if(!xlsFrontendChannelLibraryAvailable())return;
    XL6_ParseResult library;
    xl6ParseResultInit(&library);
    if(!xl6ParseSource(xl6StdlibChannelDirectFutureSource,"<stdlib>",&library) || !library.root)
        q->error="cannot read channel library declarations";
    size_t cursor=0;
    const char* name;
    while(!q->error && (name=xlsFrontendChannelMethodNext(&cursor))!=NULL){
        if(xlsFrontendCancelPoint(XLS_CANCEL_SEM_EXPRESSION,1)){q->error="channel member query cancelled";break;}
        const char* internal=xl6StdlibImplicitMethodInternalName("channel",name);
        int found=0;
        for(size_t i=0;i<library.root->childCount;++i){
            const XL6_AstNode* fn=library.root->children[i];
            if(xl6SemIsFuncDecl(fn) && xl6TextEquals(xl6SemFuncName(fn),internal)){
                xlsSemChannelAsyncMethod(ctx,types,fn,name,query,NULL);
                found=1;break;
            }
        }
        if(!found)q->error="missing channel library method";
    }
    xl6ParseResultFree(&library);
}
