/* A protocol value exposes its requirements, never the extra members of
 * one possible implementing class. Use the dispatch checker's substitution
 * and keep every retained name, parameter and source range on the declaration. */
static XL6_AstNode* xlsSemProtocolCallableType(XL6_SemContext* ctx,const XL6_AstNode* decl,
    const XL6_AstNode* args,const XL6_AstNode* member)
{
    const XL6_AstNode* params=decl->childCount>1 ? decl->children[1] : NULL;
    XL6_AstNode* owned=NULL;
    if(params && params->childCount){
        if(!args || args->childCount!=params->childCount)return NULL;
        owned=xl6SemSubstituteGenericTypeArgs(params,args,member);
        if(!owned)return NULL;
        member=owned;
    }
    XL6_AstNode* type=member->kind==XL6_AST_ASYNC_FUNC ?
        xl6SemFunctionTypeFromInvocation(ctx,member,member) :
        xl6SemFunctionTypeFromCallableParts(xl6SemCallableParams(member),xl6SemCallableReturns(member),member);
    xl6AstFree(owned);
    return type;
}

static void xlsSemProtocolMembers(XL6_SemContext* ctx,XL6_AstNode* decl,const XL6_AstNode* concrete,
    xls_signature_scope* signature,XL6_AstNode* query,const XL6_AstNode* assignment,XL6_AstNode* index)
{
    XL6_CompletionQuery* q=ctx->completionQuery;
    const XL6_AstNode* body=decl->childCount ? decl->children[0] : NULL;
    const XL6_AstNode* args=xl6SemTypeNodeGenericArgs(concrete);
    for(size_t i=0;body && i<body->childCount && !q->error;++i){
        if(!(i%64) && xlsFrontendCancelPoint(XLS_CANCEL_SEM_EXPRESSION,1)){
            q->error="protocol member query cancelled";return;
        }
        const XL6_AstNode* member=body->children[i];
        if(!member || !member->childCount || !member->children[0])continue;
        if(member->kind==XL6_AST_GET || member->kind==XL6_AST_LET){
            if(!signature)xlsSemOfferProperty(ctx,decl,concrete,member,query,assignment,index);
            else if(index)xlsSemOfferIndexedSignature(ctx,decl,decl,args,member,query,assignment,index);
            continue;
        }
        if(assignment || index || (member->kind!=XL6_AST_FUNC && member->kind!=XL6_AST_ASYNC_FUNC))continue;
        const char* name=xl6SemMemberName(member);
        if(!name || (signature && signature->targetName && strcmp(signature->targetName,name)))continue;
        XL6_AstNode* type=xlsSemProtocolCallableType(ctx,decl,args,member);
        if(!type){q->error="cannot resolve protocol method type";return;}
        if(signature)xlsSemSignatureOffer(ctx,member,type,name);
        else xl6CompletionAdd(q,name,"method",member->semanticSymbolId,member->children[0],xl6SemCompletionType(ctx,type));
        xl6AstFree(type);
    }
}
