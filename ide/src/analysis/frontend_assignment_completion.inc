/* Included in the pinned semantic checker. A write uses the declared type
 * even if the current value has been narrowed by a preceding condition. */
static void xlsSemAssignmentNames(XL6_SemContext* ctx,const char* op)
{
    XL6_CompletionQuery* q=ctx->completionQuery;
    int readsOld=!xl6TextEquals(op,"=") && !ctx->suppressDefiniteAssignment;
    xls_type_alias_scope aliases;
    xlsSemCompletionTypesBegin(&aliases,ctx->root);
    for(XL6_Scope* scope=ctx->scope;scope && !q->error;scope=scope->parent){
        for(size_t i=0;i<scope->count && !q->error;++i){
            XL6_Symbol* sym=&scope->items[i];
            if((readsOld && !sym->definitelyAssigned) || xl6ScopeFind(ctx->scope,sym->name)!=sym)continue;
            XL6_AstNode name={.kind=XL6_AST_NAME,.text=sym->name};
            if(!xl6SemExprIsWritableLValue(ctx,&name) || !xlsSemBoundaryAllows(ctx,&name,sym,1,NULL))continue;
            xl6CompletionAdd(q,sym->name,"variable",sym->id,sym->declaration,xl6SemCompletionType(ctx,sym->type));
        }
    }
    xlsFrontendTypeAliasEnd(&aliases);
}
