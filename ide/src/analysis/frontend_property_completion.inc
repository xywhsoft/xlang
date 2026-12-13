#define XLS_SIGNATURE_INDEXED_PROPERTY 1
static int xlsSemSignatureCaptureSite(XL6_SemContext*,XL6_AstNode*,const XL6_AstNode*);
static int xlsSemSignatureOfferAt(XL6_SemContext*,const XL6_AstNode*,const XL6_AstNode*,const char*,const XL6_AstNode*);
static int xlsSemCaptureIndex(XL6_SemContext* ctx,XL6_AstNode* index,const XL6_AstNode* assignment)
{
    XL6_AstNode* member=index->childCount ? index->children[0] : NULL;
    if(!member || member->kind!=XL6_AST_MEMBER)return 0;
    if(ctx->xlsSignature){
        if(xlsSemSignatureCaptureSite(ctx,index,assignment))return 1;
    }else if(xlsSemCaptureAt(ctx,member,assignment,index))return 1;

    /* Overload selection needs the type of each index. A cursor inside one
     * of them has no type yet. Check the receiver and arguments in source
     * order, letting the usual marker hook capture the innermost scope.
     * Leave disjoint ranges and ordinary container indexing alone. */
    if(!member->childCount || !member->source || !member->source->completionQuery ||
       (assignment && (assignment->kind!=XL6_AST_ASSIGN || xl6TextEquals(assignment->text,"?="))))return 0;
    size_t count=xl6SemIndexArgCount(index);
    for(size_t i=0;i<count;++i){
        XL6_AstNode* arg=xl6SemIndexArgAt(index,i);
        if(!arg || !arg->range.known || arg->range.startOffset>member->source->completionStart ||
           arg->range.endOffset<member->source->completionEnd)continue;
        if(!xl6SemLeftNamesClassProperty(ctx,member))return 0;
        if(!xl6SemCheckExpr(ctx,member->children[0]))return 1;
        for(size_t j=0;j<=i;++j){
            XL6_AstNode* expr=xl6SemIndexArgAt(index,j);
            if(!expr || !xl6SemCheckExpr(ctx,expr))break;
        }
        return 1;
    }
    return 0;
}

static XL6_AstNode* xlsSemProtocolCallableType(XL6_SemContext*,const XL6_AstNode*,
    const XL6_AstNode*,const XL6_AstNode*);
static int xlsSemHasPropertyRead(XL6_SemContext* ctx,XL6_AstNode* decl,const char* name)
{
    if(decl->kind!=XL6_AST_PROTOCOL)return xl6SemClassHasPropertyName(ctx,decl,name,XL6_AST_GET);
    const XL6_AstNode* body=decl->childCount ? decl->children[0] : NULL;
    for(size_t i=0;body && i<body->childCount;++i){
        const XL6_AstNode* item=body->children[i];
        if(item && item->kind==XL6_AST_GET && xl6TextEquals(xl6SemMemberName(item),name))return 1;
    }
    return 0;
}

/* Share the native member walk with ordinary calls. The assignment value
 * is part of the setter declaration, not a dimension inside the brackets. */
static void xlsSemOfferIndexedSignature(XL6_SemContext* ctx,XL6_AstNode* decl,const XL6_AstNode* owner,
    const XL6_AstNode* args,const XL6_AstNode* member,XL6_AstNode* query,const XL6_AstNode* assignment,XL6_AstNode* index)
{
    int setter=assignment!=NULL,protocol=decl->kind==XL6_AST_PROTOCOL;
    if(member->kind!=(setter ? XL6_AST_LET : XL6_AST_GET) ||
       !xl6TextEquals(xl6SemMemberName(member),query->text))return;
    if(!protocol && (!xl6SemCanAccessClassMember(ctx,owner,member) ||
       xl6SemFindClassFieldNode(ctx,decl,query->text,NULL)))return;
    const XL6_AstNode* params=xl6SemCallableParams(member);
    if(!params || params->childCount<xl6SemIndexArgCount(index)+(setter ? 1u : 0u))return;
    if(setter && (assignment->kind!=XL6_AST_ASSIGN || xl6TextEquals(assignment->text,"?=") ||
        (!xl6TextEquals(assignment->text,"=") && !xlsSemHasPropertyRead(ctx,decl,query->text))))return;
    XL6_AstNode* type=protocol ? xlsSemProtocolCallableType(ctx,decl,args,member) :
        xl6SemFunctionTypeFromCallableParts(params,xl6SemCallableReturns(member),member);
    if(!protocol && type && args && xl6SemClassHasTypeParams(owner)){
        XL6_AstNode* replaced=xl6SemSubstituteClassType(owner,args,type);
        xl6AstFree(type);type=replaced;
    }
    if(!type){ctx->completionQuery->error="cannot resolve indexed property signature";return;}
    const XL6_AstNode* value=setter && assignment->childCount>=2 && xl6TextEquals(assignment->text,"=") ?
        assignment->children[1] : NULL;
    xlsSemSignatureOfferAt(ctx,member,type,query->text,value);
    xl6AstFree(type);
}

/* The selected declaration anchors the item location. A protocol resolver
 * can additionally return an owned, specialized requirement for the type. */
static XL6_AstNode* xlsSemResolvePropertyAt(XL6_SemContext* ctx,XL6_AstNode* call,
    XL6_AstNode* decl,const XL6_AstNode* concrete,const char* name,XL6_AstKind kind,XL6_AstNode** owned)
{
    if(decl->kind==XL6_AST_PROTOCOL)
        return xl6SemResolveUserProtocolPropertyEx(ctx,call,concrete,name,kind,owned,0);
    return xl6SemResolveClassPropertyEx(ctx,call,decl,concrete,name,kind,0);
}

/* Rejected candidates are not user diagnostics. The compiler decides
 * whether a getter result admits the proposed keys or compound operator. */
static int xlsSemPropertyUseValid(XL6_SemContext* ctx,XL6_AstNode* target,const XL6_AstNode* type,
    const XL6_AstNode* assignment)
{
    XL6_DiagList scratch;xl6DiagInit(&scratch);
    XL6_DiagList* saved=ctx->diags;ctx->diags=&scratch;
    int ok;
    if(assignment){
        XL6_AstNode op={.kind=XL6_AST_ASSIGN,.text=assignment->text};
        ok=xl6SemCheckCompoundAssignTypes(ctx,&op,target,assignment->children[1],assignment->text);
        xl6AstFree(op.inferredType);
    }else ok=xlsSemCheckResolvedIndex(ctx,target,target->children[0],type,1);
    ctx->diags=saved;
    ok=ok && !scratch.count;
    xl6DiagFree(&scratch);
    return ok;
}

/* Only replace the selector. The index expressions belong to the original
 * document and are borrowed for overload selection. The resolver owns
 * access checks, inherited overload selection and generic argument matching.
 * Do not bind a call plan to an unselected candidate or change the query AST. */
static void xlsSemOfferProperty(XL6_SemContext* ctx,XL6_AstNode* decl,const XL6_AstNode* concrete,
    const XL6_AstNode* member,XL6_AstNode* query,const XL6_AstNode* assignment,XL6_AstNode* index)
{
    XL6_CompletionQuery* q=ctx->completionQuery;
    const char* op=assignment && assignment->text ? assignment->text : "=";
    if(assignment && (assignment->kind!=XL6_AST_ASSIGN || assignment->childCount<2 || xl6TextEquals(op,"?=")))return;
    if(member->kind!=(assignment ? XL6_AST_LET : XL6_AST_GET))return;
    const XL6_AstNode* params=xl6SemCallableParams(member);
    size_t dimensions=xl6SemIndexArgCount(index);
    size_t arity=params ? params->childCount : 0;
    int fallback=index && !assignment && !arity;
    if(index && !dimensions)return;
    if(!fallback && arity!=dimensions+(assignment ? 1u : 0u))return;
    const char* name=xl6SemMemberName(member);
    if(!name || !member->childCount || !member->children[0] ||
       (decl->kind!=XL6_AST_PROTOCOL && xl6SemFindClassFieldNode(ctx,decl,name,NULL)))return;

    XL6_AstNode read={.kind=XL6_AST_MEMBER,.text=member->children[0]->text,
        .children=query->children,.childCount=query->childCount};
    XL6_AstNode* children[]={&read,index ? index->children[1] : NULL};
    XL6_AstNode indexed={.kind=index ? index->kind : XL6_AST_INDEX,.children=children,.childCount=2};
    XL6_AstNode* call=xl6SemProtocolTempCallNew(query);
    if(!call){q->error="cannot prepare property completion";return;}
    XL6_AstNode *type=NULL,*specialized=NULL;
    int compound=assignment && !xl6TextEquals(op,"=");
    for(size_t i=0;i<dimensions;++i){
        if(!xl6SemProtocolTempCallAddArg(call,xl6SemIndexArgAt(index,i))){
            q->error="cannot prepare property index";
            goto done;
        }
    }
    if(!assignment || compound){
        XL6_AstNode* getter=xlsSemResolvePropertyAt(ctx,call,decl,concrete,name,XL6_AST_GET,compound ? NULL : &specialized);
        if(fallback){
            /* The compiler prefers a matching indexed getter. Otherwise a
             * zero-argument getter can supply the container to subscript. */
            if(getter)goto done;
            xl6SemProtocolTempCallFree(call);
            call=xl6SemProtocolTempCallNew(query);
            if(!call){q->error="cannot prepare property read";goto done;}
            getter=xlsSemResolvePropertyAt(ctx,call,decl,concrete,name,XL6_AST_GET,&specialized);
            if(getter!=member)goto done;
        }
        if(!getter || (!assignment && getter!=member))goto done;
        if(specialized){
            const XL6_AstNode* returns=xl6SemCallableReturns(specialized);
            if(returns && returns->childCount==1)type=xl6SemCloneTypeNode(returns->children[0]);
        }else if(!assignment)type=xl6SemCloneClassCallableReturnType(ctx,concrete,decl,getter);
    }
    if(assignment){
        /* The compiler uses the property read, not the RHS operand, to
         * choose the setter of a compound assignment. Both are borrowed. */
        XL6_AstNode* value=compound ? (index ? &indexed : &read) : assignment->children[1];
        if(compound && !xlsSemPropertyUseValid(ctx,value,NULL,assignment))goto done;
        if(!value || !xl6SemProtocolTempCallAddArg(call,value)){
            q->error="cannot prepare property value";
            goto done;
        }
        if(xlsSemResolvePropertyAt(ctx,call,decl,concrete,name,XL6_AST_LET,&specialized)!=member)goto done;
        if(specialized)params=xl6SemCallableParams(specialized);
        if(!params || params->childCount!=dimensions+1)goto done;
        const XL6_AstNode* param=params->children[dimensions];
        const XL6_AstNode* args=concrete ? xl6SemTypeNodeGenericArgs(concrete) : NULL;
        if(param && param->childCount)
            type=!specialized && args && xl6SemClassHasTypeParams(decl) ? xl6SemSubstituteClassType(decl,args,param->children[0])
                                                        : xl6SemCloneTypeNode(param->children[0]);
    }
    if(!type){q->error="resolved property type is unavailable";goto done;}
    if(fallback && !xlsSemPropertyUseValid(ctx,&indexed,type,NULL))goto done;
    xl6CompletionAdd(q,name,"property",member->semanticSymbolId,member->children[0],xl6SemCompletionType(ctx,type));
done:
    xl6AstFree(specialized);
    xl6AstFree(type);
    xl6SemProtocolTempCallFree(call);
    /* Inference can cache owned types on our stack-backed expressions.
     * Their child nodes and the receiver text still belong to the input. */
    xl6AstFree(indexed.inferredType);
    xl6AstFree(read.inferredType);
}
