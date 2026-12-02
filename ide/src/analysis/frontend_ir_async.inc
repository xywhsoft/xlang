/* The native visitor still produces every invocation type in AST order.
 * A retained, immutable function can exclude the entire visit only after a
 * complete native walk found no async declarations, including nested ones. */
static int xl6IrInternAsyncInvocationTypes(XL6_IrModule* module,
    const XL6_AstNode* root,const XL6_AstNode* source)
{
#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS
    const xls_ir_input_scope* scope=xlsActiveIrInput;
    if(scope && scope->input && scope->root==root && root && source==root && root->kind==XL6_AST_MODULE){
        for(size_t i=0;i<root->childCount;++i){
            if((i&63u)==0 && xlsFrontendCancelPoint(XLS_CANCEL_IR_PHASE,1))return 0;
            const XL6_AstNode* child=root->children[i];
            xls_typed_function* owned=xlsTypedModuleFunction(scope->input,i);
            int matches=owned && xlsTypedFunctionRoot(owned)==child;
            int found=0,okay=1;
            if(!matches || !xlsTypedFunctionHasNoAsyncDeclarations(owned)){
                okay=xlsIrVisitAsyncInvocationTypes(module,root,child,&found);
                if(okay && matches && !found)xlsTypedFunctionRememberNoAsyncDeclarations(owned);
            }
            xlsTypedFunctionRelease(owned);
            if(!okay)return 0;
        }
        return 1;
    }
#endif
    int found=0;
    return xlsIrVisitAsyncInvocationTypes(module,root,source,&found);
}
