/* Continuations use the checker's actual callback type constructors. The
 * result of then is still a type parameter until its callback is checked. */
static void xlsSemFutureContinuation(XL6_SemContext* ctx,const XL6_AstNode* concrete,
    XL6_AstNode* query,xls_signature_scope* signature,const char* name)
{
    XL6_AstNode* input=xl6SemCloneFutureValueTypeFromType(ctx,concrete);
    if(!input){ctx->completionQuery->error="cannot resolve future payload";return;}
    /* A display-only generic name cannot resolve to an unrelated type alias
     * called U in the user's module. Never attach it to the analyzed AST. */
    XL6_AstNode generic={.kind=XL6_AST_NAME,.text="U"};
    XL6_AstNode error={.kind=XL6_AST_TYPE,.text="error"};
    int map=xl6TextEquals(name,"then"),recover=xl6TextEquals(name,"catch");
    XL6_AstNode* callback=xl6SemNewFutureCallbackType(map ? input : recover ? &error : NULL,
        map ? &generic : recover ? input : NULL,query);
    XL6_AstNode* mapped=map ? xl6SemNewGenericContainerType("future",xl6SemCloneTypeNode(&generic),query) : NULL;
    XL6_AstNode* value=map ? mapped : (XL6_AstNode*)concrete;
    if(!callback || !value || callback->childCount!=2 ||
       callback->children[0]->childCount!=(size_t)(map || recover) ||
       callback->children[1]->childCount!=(size_t)(map || recover)){
        ctx->completionQuery->error="cannot resolve future callback type";
    }else{
        xls_intrinsic_arg arg={"callback",callback};
        XL6_AstNode returns={.kind=XL6_AST_RETURN_TYPES,.children=&value,.childCount=1,.childCapacity=1};
        xlsSemDirectMethod(ctx,signature,query,name,&arg,1,&returns);
    }
    xl6AstFree(mapped);
    xl6AstFree(callback);
    xl6AstFree(input);
}

static void xlsSemFutureMembers(XL6_SemContext* ctx,const XL6_AstNode* concrete,
    XL6_AstNode* query,xls_signature_scope* signature)
{
    if(!xlsSemPositionalSignature(ctx,signature))return;
    XL6_CompletionQuery* q=ctx->completionQuery;
    const XL6_AstNode* types=xl6SemTypeNodeGenericArgs(concrete);
    for(size_t i=0;i<sizeof(xlsFutureMethods)/sizeof(*xlsFutureMethods) && !q->error;++i){
        const char* name=xlsFutureMethods[i];
        if(signature && !xl6TextEquals(signature->targetName,name))continue;
        int count=xl6SemFutureMethodArgCount(name);
        const char* result=xlsSemFutureResultName(name);
        if(!result || count<0 || count>1){q->error="unknown future method";break;}
        if(xl6TextEquals(result,"future")){
            if(types && types->childCount==1)xlsSemFutureContinuation(ctx,concrete,query,signature,name);
            continue;
        }
        XL6_AstNode type={.kind=XL6_AST_TYPE,.text=(char*)result};
        XL6_AstNode* value=&type;
        XL6_AstNode returns={.kind=XL6_AST_RETURN_TYPES,.children=&value,.childCount=1,.childCapacity=1};
        XL6_AstNode param={.kind=XL6_AST_TYPE,.text=xl6TextEquals(name,"setDebugName") ? "string" : "int"};
        xls_intrinsic_arg arg={xl6TextEquals(name,"setDebugName") ? "name" :
            xl6TextEquals(name,"waitUntil") ? "deadlineMs" : "timeoutMs",&param};
        xlsSemDirectMethod(ctx,signature,query,name,&arg,(size_t)count,&returns);
    }
}
