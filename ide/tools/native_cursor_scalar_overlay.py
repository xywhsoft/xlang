"""Reuse already resolved scalar types during native cursor analysis."""


def derive(source):
    def once(old, new):
        nonlocal source
        if source.count(old) != 1:
            raise ValueError('scalar cursor semantic seam changed: ' + old)
        source = source.replace(old, new, 1)

    definition = 'static const XL6_AstNode* xl6SemFindProtocolMethodForExprArgs(\n'
    helper = '''/* These operands already own the exact scalar type. InferAutoTypeNode
 * would only clone it and no registered class can supply a protocol method. */
static const XL6_AstNode* xlsSemCursorScalarType(const XL6_SemContext* ctx,const XL6_AstNode* expr)
{
    if(!ctx || !ctx->completionQuery || !expr || !expr->inferredType ||
       (expr->kind==XL6_AST_NAME && ctx->flowFactCount))return 0;
    const XL6_AstNode* type=expr->inferredType;
    if(type->kind!=XL6_AST_TYPE || type->childCount || !type->text)return 0;
    const XL6_TypeInfo* info=xl6TypeRegistryFind(&ctx->types,type->text);
    return info && info->kind==XL6_TYPE_BUILTIN && !info->decl &&
        (xl6SemIsIntegerTypeName(type->text) || xl6SemIsFloatTypeName(type->text) || xl6SemIsBoolTypeName(type->text)) ? type : NULL;
}

'''
    once(definition, helper + definition)
    once('    call = xl6SemProtocolTempCallNew(expr);',
         '    if(xlsSemCursorScalarType(ctx,expr))return NULL;\n'
         '    call = xl6SemProtocolTempCallNew(expr);')
    operands = '    op = node->text;\n    leftType = xl6SemInferAutoTypeNode(ctx, node->children[0]);'
    once(operands, '    if(xlsSemCursorScalarType(ctx,node->children[0]) && '
                   'xlsSemCursorScalarType(ctx,node->children[1]))return 0;\n' + operands)

    param_match = 'static int xl6SemExprParamMatchCostEx(\n'
    once(param_match, 'static const XL6_AstNode* xlsSemCursorScalarType(const XL6_SemContext*,const XL6_AstNode*);\n\n' + param_match)
    # Alias and generic guards run first. Integer literals still need the original range and rank checks.
    callable_probe = '    int contextual=xl6SemContextualCallableCost(ctx,(XL6_AstNode*)expr,typeNode,reportError,NULL);'
    once(callable_probe, '''    const XL6_AstNode* inferred=expr ? expr->inferredType : NULL;
    if(ctx->completionQuery && inferred && inferred->text && typeNode->kind==XL6_AST_TYPE &&
       !typeNode->childCount && xl6TextEquals(inferred->text,targetType) &&
       xlsSemCursorScalarType(ctx,expr) && !xl6SemExprIntegerLiteralValue(expr,NULL,NULL))return 0;

''' + callable_probe)
    # Keep the fresh-value check before the scalar copyability check.
    copyable_probe = '    typeNode = xl6SemInferAutoTypeNode(ctx, expr);\n    if ( typeNode == NULL ) {\n        return 1;\n    }\n    ok = 1;'
    once(copyable_probe, '    if(xlsSemCursorScalarType(ctx,expr))return 1;\n' + copyable_probe)

    return source, dict(auditedSeams=6, cursorOnly=True, registry='resolved builtin scalar with no declaration',
                        flowNames='use original inference with any active narrowing')
