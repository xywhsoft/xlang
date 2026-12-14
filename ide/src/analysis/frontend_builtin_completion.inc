/* Intrinsics have no declaration or symbol location. Share the compiler's
 * admission and type rules, and leave user-defined members to their owners. */
static void xlsSemBuiltinMethod(XL6_SemContext* ctx,xls_signature_scope* signature,const char* name,
    const XL6_AstNode* params,const XL6_AstNode* returns,const XL6_AstNode* decl,const XL6_AstNode* at)
{
    XL6_AstNode* function=xl6SemFunctionTypeFromCallableParts(params,returns,at);
    if(!function){ctx->completionQuery->error="cannot resolve built-in method type";return;}
    if(signature)xlsSemSignatureOffer(ctx,decl,function,name);
    else xl6CompletionAdd(ctx->completionQuery,name,"method",0,NULL,xl6SemCompletionType(ctx,function));
    xl6AstFree(function);
}

#include "analysis/frontend_container_completion.inc"
#include "analysis/frontend_string_completion.inc"

static int xlsSemBuiltinMembers(XL6_SemContext* ctx,const XL6_AstNode* concrete,XL6_AstNode* receiver,
    XL6_AstNode* query,xls_signature_scope* signature,const XL6_AstNode* assignment,const XL6_AstNode* index)
{
    XL6_CompletionQuery* q=ctx->completionQuery;
    int length=xl6SemSafeMemberLengthReceiverIsContainer(ctx,concrete);
    int ordinary=query->kind==XL6_AST_MEMBER;
    int stringify=ordinary && xl6SemTypeNameHasImplicitToString(concrete->text);
    if(!length && !stringify)return 0;
    if(assignment || index)return 1;
    if(!signature && length){
        XL6_AstNode probe=*query;
        probe.text="length";
        XL6_AstNode* type=ordinary ? xl6SemCloneMemberFieldType(ctx,&probe) : xl6SemCloneSafeMemberResultType(ctx,&probe);
        if(!type){q->error="cannot resolve length type";return 1;}
        xl6CompletionAdd(q,"length","property",0,NULL,xl6SemCompletionType(ctx,type));
        xl6AstFree(type);
    }
    if(!ordinary || q->error)return 1;
    if(stringify && (!signature || (xl6TextEquals(signature->targetName,"toString") &&
       !signature->data->site.argument && !signature->data->site.namedEnd)) &&
       xl6SemExprHasImplicitToString(ctx,receiver)){
        XL6_AstNode result={.kind=XL6_AST_TYPE,.text="string"};
        XL6_AstNode* string=&result;
        XL6_AstNode returns={.kind=XL6_AST_RETURN_TYPES,.children=&string,.childCount=1,.childCapacity=1};
        xlsSemBuiltinMethod(ctx,signature,"toString",NULL,&returns,NULL,query);
    }
    if(!q->error && xl6TextEquals(concrete->text,"string"))xlsSemStringMembers(ctx,query,signature);
    else if(!q->error)xlsSemContainerMembers(ctx,concrete,query,signature);
    return 1;
}
