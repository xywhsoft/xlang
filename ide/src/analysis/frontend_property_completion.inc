/* Only a bare instance property is inserted here. The native resolver owns
 * access checks, inherited overload selection and generic argument matching.
 * Do not bind a call plan to an unselected candidate or change the query AST. */
static void xlsSemOfferProperty(XL6_SemContext* ctx,XL6_AstNode* decl,const XL6_AstNode* concrete,
    const XL6_AstNode* member,XL6_AstNode* query,const XL6_AstNode* assignment)
{
    XL6_CompletionQuery* q=ctx->completionQuery;
    const char* op=assignment && assignment->text ? assignment->text : "=";
    if(assignment && (assignment->kind!=XL6_AST_ASSIGN || assignment->childCount<2 || xl6TextEquals(op,"?=")))return;
    if(member->kind!=(assignment ? XL6_AST_LET : XL6_AST_GET))return;
    const XL6_AstNode* params=xl6SemCallableParams(member);
    if((params ? params->childCount : 0)!=(assignment ? 1u : 0u))return;
    const char* name=xl6SemMemberName(member);
    if(!name || !member->childCount || !member->children[0] ||
       xl6SemFindClassFieldNode(ctx,decl,name,NULL))return;

    XL6_AstNode read={.kind=XL6_AST_MEMBER,.text=member->children[0]->text,
        .children=query->children,.childCount=query->childCount};
    XL6_AstNode* call=xl6SemProtocolTempCallNew(query);
    if(!call){q->error="cannot prepare property completion";return;}
    XL6_AstNode* type=NULL;
    int compound=assignment && !xl6TextEquals(op,"=");
    if(!assignment || compound){
        XL6_AstNode* getter=xl6SemResolveClassPropertyEx(ctx,call,decl,concrete,name,XL6_AST_GET,0);
        if(!getter || (!assignment && getter!=member))goto done;
        if(!assignment)type=xl6SemCloneClassCallableReturnType(ctx,concrete,decl,getter);
    }
    if(assignment){
        /* The compiler uses the property read, not the RHS operand, to
         * choose the setter of a compound assignment. Both are borrowed. */
        XL6_AstNode* value=compound ? &read : assignment->children[1];
        if(!value || !xl6SemProtocolTempCallAddArg(call,value)){
            q->error="cannot prepare property value";
            goto done;
        }
        if(xl6SemResolveClassPropertyEx(ctx,call,decl,concrete,name,XL6_AST_LET,0)!=member)goto done;
        const XL6_AstNode* param=params->children[0];
        const XL6_AstNode* args=concrete ? xl6SemTypeNodeGenericArgs(concrete) : NULL;
        if(param && param->childCount)
            type=args && xl6SemClassHasTypeParams(decl) ? xl6SemSubstituteClassType(decl,args,param->children[0])
                                                        : xl6SemCloneTypeNode(param->children[0]);
    }
    if(!type){q->error="resolved property type is unavailable";goto done;}
    xl6CompletionAdd(q,name,"property",member->semanticSymbolId,member->children[0],xl6SemCompletionType(ctx,type));
done:
    xl6AstFree(type);
    xl6SemProtocolTempCallFree(call);
}
