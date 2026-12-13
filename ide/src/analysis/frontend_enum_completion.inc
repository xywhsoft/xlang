/* A variant is selected on a type, before value-receiver checking. Borrow
 * the concrete enum only while the compiler clones the callable result. */
static XL6_AstNode* xlsSemEnumConstructorType(const XL6_AstNode* decl,XL6_AstNode* type,const XL6_AstNode* variant)
{
    const XL6_AstNode* parameters=variant->childCount ? variant->children[0] : NULL;
    const XL6_AstNode* generics=decl->childCount>2 ? decl->children[2] : NULL;
    XL6_AstNode* owned=NULL;
    if(parameters && parameters->childCount && generics && generics->childCount){
        owned=xl6SemSubstituteGenericTypeArgs(generics,xl6SemEnumTypeArgs(type),parameters);
        if(!owned)return NULL;
        parameters=owned;
    }
    XL6_AstNode results={.kind=XL6_AST_RETURN_TYPES,.children=&type,.childCount=1,.childCapacity=1};
    XL6_AstNode* function=xl6SemFunctionTypeFromCallableParts(parameters,&results,variant);
    xl6AstFree(owned);
    return function;
}

static int xlsSemEnumMembers(XL6_SemContext* ctx,const XL6_AstNode* receiver,xls_signature_scope* signature,
    const XL6_AstNode* assignment,const XL6_AstNode* index)
{
    XL6_AstNode* decl=NULL;
    XL6_AstNode* type=xl6SemEnumTypeFromReceiver(ctx,receiver,&decl);
    if(!type)return 0;
    XL6_CompletionQuery* q=ctx->completionQuery;
    if(!decl || decl->childCount<2 || !xl6SemCheckType(ctx,type) || xlsSemQueryErrors(ctx)){
        q->error="enum type arguments are unavailable";goto done;
    }
    /* The compiler can defer a missing argument list until IR layout.
     * A cursor must not advertise an unresolved T as a concrete result. */
    const XL6_AstNode* generics=decl->childCount>2 ? decl->children[2] : NULL;
    const XL6_AstNode* args=xl6SemEnumTypeArgs(type);
    if(generics && generics->childCount && (!args || generics->childCount!=args->childCount)){
        q->error="explicit enum type arguments are required";goto done;
    }
    if(assignment || index)goto done;
    int numeric=(decl->flags & XL6_AST_FLAG_NUMERIC_ENUM)!=0;
    if(signature){
        const xls_call_site* site=&signature->data->site;
        /* Tagged constructors have positional payloads only. The projected
         * call contains earlier arguments and a placeholder for the caret. */
        if(numeric || !signature->targetName || site->namedEnd>site->namedStart ||
           !xl6SemCallArgsArePositional(ctx,signature->call,"enum constructor expects positional arguments"))goto done;
    }
    const XL6_AstNode* body=decl->children[1];
    for(size_t i=0;body && i<body->childCount && !q->error;++i){
        if(!(i%64) && xlsFrontendCancelPoint(XLS_CANCEL_SEM_EXPRESSION,1)){
            q->error="enum member query cancelled";break;
        }
        const XL6_AstNode* variant=body->children[i];
        if(!variant || variant->kind!=XL6_AST_ENUM_VARIANT || !variant->text)continue;
        if(signature && strcmp(signature->targetName,variant->text))continue;
        XL6_AstNode* fn=numeric ? NULL : xlsSemEnumConstructorType(decl,type,variant);
        if(!numeric && !fn){q->error="cannot resolve enum constructor type";break;}
        if(signature)xlsSemSignatureOffer(ctx,variant,fn,variant->text);
        else xl6CompletionAdd(q,variant->text,numeric ? "enumValue" : "enumConstructor",
            variant->semanticSymbolId,variant,xl6SemCompletionType(ctx,numeric ? type : fn));
        xl6AstFree(fn);
        if(signature)break;
    }
done:
    xl6AstFree(type);
    return 1;
}
