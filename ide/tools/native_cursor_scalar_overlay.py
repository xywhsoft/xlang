"""Avoid repeated type cloning for already resolved scalar cursor operands."""


def derive(source):
    def once(old, new):
        nonlocal source
        if source.count(old) != 1:
            raise ValueError('scalar cursor semantic seam changed: ' + old)
        source = source.replace(old, new, 1)

    definition = 'static const XL6_AstNode* xl6SemFindProtocolMethodForExprArgs(\n'
    helper = '''/* These operands already own the exact scalar type. InferAutoTypeNode
 * would only clone it and no registered class can supply a protocol method. */
static int xlsSemCursorKnownScalar(const XL6_SemContext* ctx,const XL6_AstNode* expr)
{
    if(!ctx || !ctx->completionQuery || !expr || !expr->inferredType ||
       (expr->kind==XL6_AST_NAME && ctx->flowFactCount))return 0;
    const XL6_AstNode* type=expr->inferredType;
    if(type->kind!=XL6_AST_TYPE || type->childCount || !type->text)return 0;
    const XL6_TypeInfo* info=xl6TypeRegistryFind(&ctx->types,type->text);
    return info && info->kind==XL6_TYPE_BUILTIN && !info->decl &&
        (xl6SemIsIntegerTypeName(type->text) || xl6SemIsFloatTypeName(type->text) || xl6SemIsBoolTypeName(type->text));
}

'''
    once(definition, helper + definition)
    once('    call = xl6SemProtocolTempCallNew(expr);',
         '    if(xlsSemCursorKnownScalar(ctx,expr))return NULL;\n'
         '    call = xl6SemProtocolTempCallNew(expr);')
    operands = '    op = node->text;\n    leftType = xl6SemInferAutoTypeNode(ctx, node->children[0]);'
    once(operands, '    if(xlsSemCursorKnownScalar(ctx,node->children[0]) && '
                   'xlsSemCursorKnownScalar(ctx,node->children[1]))return 0;\n' + operands)
    return source, dict(auditedSeams=3, cursorOnly=True, registry='resolved builtin scalar with no declaration',
                        flowNames='use original inference with any active narrowing')
