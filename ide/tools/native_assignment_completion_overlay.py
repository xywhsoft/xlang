"""Use the audited front end's writable-name rules at assignment cursors."""
from native_c_interop_profile import pins_for
from native_final_c_interop_profile import projection_family


def derive(source, frontend):
    if not projection_family(pins_for(frontend)):
        return source, dict(enabled=False)

    def replace_one(body, old, new):
        if body.count(old) != 1:
            raise ValueError('shared assignment completion boundary changed: ' + old)
        return body.replace(old, new)

    # Make the existing boundary predicate usable without issuing a diagnostic
    # about a candidate the user never wrote. Real reads and writes still pass
    # their own context for every diagnostic. Do not change ctx->diags.
    signature = ('static int xl6SemCheckBoundarySymbolUse(XL6_SemContext* ctx, const XL6_AstNode* node, '
                 'XL6_Symbol* sym, int writeAccess)')
    start = source.index(signature + '\n{')
    end = source.index('\n}\n', start) + 3
    predicate = source[start:end]
    if predicate.count('xl6SemErrorNode(ctx, node,') != 4:
        raise ValueError('audit lexical capture diagnostics before enabling assignment completion')
    predicate = predicate.replace(signature,
        'static int xlsSemBoundaryAllows(XL6_SemContext* ctx, const XL6_AstNode* node, '
        'XL6_Symbol* sym, int writeAccess, XL6_SemContext* report)')
    predicate = predicate.replace('xl6SemErrorNode(ctx, node,', 'xl6SemErrorNode(report, node,')
    source = (source[:start] + predicate + '\n' + signature +
              '\n{\n    return xlsSemBoundaryAllows(ctx,node,sym,writeAccess,ctx);\n}\n' + source[end:])

    # Share the original marker identity, prerequisites and duplicate checks.
    capture = 'static int xl6SemCaptureCompletion(XL6_SemContext* ctx,XL6_AstNode* node)'
    capture_at = 'static int xlsSemCaptureAt(XL6_SemContext* ctx,XL6_AstNode* node,const char* assignment)'
    source = replace_one(source, capture + ';', capture + ';\n' + capture_at + ';')
    source = replace_one(source, capture + '\n{',
                         '#include "analysis/frontend_assignment_completion.inc"\n' +
                         capture + '\n{\n    return xlsSemCaptureAt(ctx,node,NULL);\n}\n' + capture_at + '\n{')
    source = replace_one(source, ' if (node->kind==XL6_AST_NAME) xl6SemCompletionNames(ctx);',
                         ' if (assignment) xlsSemAssignmentNames(ctx,assignment);\n'
                         ' else if (node->kind==XL6_AST_NAME) xl6SemCompletionNames(ctx);')

    start = source.index('static int xl6SemCheckAssign(XL6_SemContext* ctx, XL6_AstNode* node)\n{')
    end = source.index('\n}\n', start)
    op = '    op = node->text != NULL ? node->text : "=";'
    source = source[:start] + replace_one(source[start:end], op, op + '\n'
        '    if (ctx->completionQuery && !ctx->xlsSignature && left && left->kind==XL6_AST_NAME &&\n'
        '        xlsSemCaptureAt(ctx,left,op)) return 0;') + source[end:]
    start = source.index('static int xl6SemCheckMultiAssign(XL6_SemContext* ctx, XL6_AstNode* node)\n{')
    end = source.index('\n}\n', start)
    targets = '    targets = node->childCount > 0 ? node->children[0] : NULL;'
    source = source[:start] + replace_one(source[start:end], targets, targets + '\n'
        '    if (ctx->completionQuery && !ctx->xlsSignature && targets) {\n'
        '        for (i=0;i<targets->childCount;++i) {\n'
        '            XL6_AstNode* target=targets->children[i];\n'
        '            if (target && target->kind==XL6_AST_NAME && xlsSemCaptureAt(ctx,target,"=")) return 0;\n'
        '        }\n'
        '    }') + source[end:]
    return source, dict(enabled=True, domain='direct name assignments, compound assignments and multi-return targets')
