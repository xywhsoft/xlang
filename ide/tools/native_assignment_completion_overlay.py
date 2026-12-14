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
    capture_at = 'static int xlsSemCaptureAt(XL6_SemContext* ctx,XL6_AstNode* node,const XL6_AstNode* assignment,XL6_AstNode* index)'
    capture_index = 'static int xlsSemCaptureIndex(XL6_SemContext*,XL6_AstNode*,const XL6_AstNode*);'
    source = replace_one(source, capture + ';', capture + ';\n' + capture_at + ';\n' + capture_index)
    source = replace_one(source, capture + '\n{',
                         '#include "analysis/frontend_assignment_completion.inc"\n' +
                         capture + '\n{\n    return xlsSemCaptureAt(ctx,node,NULL,NULL);\n}\n' + capture_at + '\n{')
    canonical = 'text=xl6TypeToCanonicalStringLimited(ctx->root,type,8192,128,65536);'
    display = canonical.replace('xl6TypeToCanonicalStringLimited', 'xlsCursorTypeStringLimited')
    source = replace_one(source, canonical, display + 'text=xlsFrontendDisplayType(text);')
    type_function = 'static char* xl6SemCompletionType(XL6_SemContext* ctx,const XL6_AstNode* type)\n{'
    source = replace_one(source, type_function, '#include "analysis/frontend_cursor_type.h"\n' + type_function)
    # A member in the receiver or the right hand side is a read. Pass the
    # operation only for the exact target, never as mutable context state.
    members = 'static void xl6SemCompletionMembers(XL6_SemContext* ctx,XL6_AstNode* queryNode)'
    source = replace_one(source, members + '\n{',
                         '#include "analysis/frontend_property_completion.inc"\n'
                         '#include "analysis/frontend_protocol_completion.inc"\n'
                         '#include "analysis/frontend_enum_completion.inc"\n'
                         '#include "analysis/frontend_builtin_completion.inc"\n'
                         'static void xlsSemMembersAt(XL6_SemContext* ctx,XL6_AstNode* queryNode,'
                         'const XL6_AstNode* assignment,XL6_AstNode* index)\n{')
    signature = '#include "analysis/frontend_sem_signature.inc"'
    source = replace_one(source, signature,
                         members + '\n{\n    xlsSemMembersAt(ctx,queryNode,NULL,NULL);\n}\n' + signature)
    # An enum type is not an expression receiver. The original checker
    # consumes constructor calls before it visits the member expression.
    receiver = ' if (!receiver||!xl6SemCheckExpr(ctx,receiver)||xlsSemQueryErrors(ctx))'
    source = replace_one(source, receiver,
        ' if (queryNode->kind==XL6_AST_MEMBER && xlsSemEnumMembers(ctx,receiver,signature,assignment,index))return;\n' + receiver)
    enum_call = ('    ok = xl6SemCheckType(ctx, enumType);\n'
                 '    if ( (enumDecl->flags & XL6_AST_FLAG_NUMERIC_ENUM) != 0 ) {')
    source = replace_one(source, enum_call,
        '    if (ctx->completionQuery && !ctx->xlsSignature && xl6SemCaptureCompletion(ctx,callee)) {\n'
        '        if (enumDecl->flags & XL6_AST_FLAG_NUMERIC_ENUM)\n'
        '            ctx->completionQuery->error="numeric enum variants cannot be called";\n'
        '        xl6AstFree(enumType);\n'
        '        return 0;\n'
        '    }\n' + enum_call)
    class_only = ' if (!decl||decl->kind!=XL6_AST_CLASS) {q->error="receiver member completion is not supported for this semantic type";goto done;}'
    source = replace_one(source, class_only,
        ' if (!decl && concrete && xlsSemBuiltinMembers(ctx,concrete,receiver,queryNode,signature,assignment,index))goto done;\n'
        ' if (decl && !staticClass && decl->kind==XL6_AST_PROTOCOL) {\n'
        '  xlsSemProtocolMembers(ctx,decl,concrete,signature,queryNode,assignment,index);goto done;\n'
        ' }\n' + class_only)
    # Factor the admitted method's static result out of type inference.
    # The original call site still owns its receiver. Completion can borrow
    # the checked type once for all methods instead of rechecking each one.
    ruler = 'static const char* xl6SemExprStaticTypeName(XL6_SemContext* ctx, XL6_AstNode* expr)\n{'
    gate = '                if ( isContainerMethod ) {\n'
    start = source.index(gate, source.index(ruler)) + len(gate)
    end = source.index('\n                }\n                xl6AstFree(receiverType);', start)
    rule = source[start:end]
    if rule.count('xl6AstFree(receiverType);') != 5 or not rule.endswith('return "bool";'):
        raise ValueError('audit container result inference and receiver ownership')
    borrowed = '\n'.join(line[16:] for line in rule.splitlines() if 'xl6AstFree(receiverType);' not in line)
    borrowed = borrowed.replace('containerCallee->text', 'method')
    source = replace_one(source, rule,
        '                    const char* result = xlsSemContainerResultName(ctx,receiverType,containerCallee->text);\n'
        '                    xl6AstFree(receiverType);\n'
        '                    return result;')
    source = replace_one(source, ruler,
        'static const char* xlsSemContainerResultName(XL6_SemContext* ctx,const XL6_AstNode* receiverType,const char* method)\n'
        '{\n' + borrowed + '\n}\n\n' + ruler)
    # Borrow the original scalar result dispatch without inferring and
    # cloning the same receiver for each suggested intrinsic.
    def share_result(body, family):
        check = f'static const char* xl6Sem{family}CallResultTypeName(XL6_SemContext* ctx, XL6_AstNode* node)\n{{'
        fn = f'xlsSem{family}ResultName'
        start = body.index('    result = NULL;\n', body.index(check))
        end = body.index('    xl6AstFree(receiverType);\n    return result;\n}', start)
        dispatch = body[start:end]
        projected = dispatch.replace('member->text', 'name')
        if projected == dispatch or 'receiverType' in projected or 'member->' in projected:
            raise ValueError('audit intrinsic result rules for ' + family)
        body = body[:start] + f'    result = {fn}(member->text);\n' + body[end:]
        return replace_one(body, check, 'static const char* ' + fn + '(const char* name)\n'
                           '{\n    const char* result;\n' + projected + '    return result;\n}\n\n' + check)

    source = share_result(source, 'Channel')
    source = share_result(source, 'Future')
    # Enumerate the checker's admitted future calls. Audit any new argument
    # shapes before showing a guessed signature for a future operation.
    import re
    arity = 'static int xl6SemFutureMethodArgCount(const char* name)\n{'
    start = source.index(arity)
    body = source[start:source.index('\n}\n', start)]
    names = re.findall(r'xl6TextEquals\(name, "(\w+)"\)', body)
    if len(names) != 19 or len(set(names)) != len(names):
        raise ValueError('audit future method arities and callback shapes')
    table = 'static const char* const xlsFutureMethods[]={' + ','.join('"' + n + '"' for n in names) + '};\n'
    source = replace_one(source, arity, table + arity)
    # Class accessors share the existing inheritance and visibility walk.
    field = '   int field=member&&member->kind==XL6_AST_FIELD;'
    source = replace_one(source, field,
        '   if (signature && index) {\n'
        '    if (!staticClass && member) xlsSemOfferIndexedSignature(ctx,decl,owner,args,member,queryNode,assignment,index);\n'
        '    continue;\n'
        '   }\n'
        '   if (!signature && !staticClass && member && (member->kind==XL6_AST_GET || member->kind==XL6_AST_LET)) {\n'
        '    xlsSemOfferProperty(ctx,decl,concrete,member,queryNode,assignment,index);continue;\n'
        '   }\n' + field)
    filter_callable = '   if (callable && xl6SemAstHasFlag(member,XL6_AST_FLAG_C_OWNED_SPECIALIZATION)) continue;'
    source = replace_one(source, filter_callable, '   if (assignment && !index && callable) continue;\n' + filter_callable)
    source = replace_one(source, ' if (node->kind==XL6_AST_NAME) xl6SemCompletionNames(ctx);',
                         ' if (assignment && node->kind==XL6_AST_NAME)\n'
                         '  xlsSemAssignmentNames(ctx,assignment->kind==XL6_AST_ASSIGN && assignment->text ? assignment->text : "=");\n'
                         ' else if (node->kind==XL6_AST_NAME) xl6SemCompletionNames(ctx);')
    source = replace_one(source, 'xl6SemCompletionMembers(ctx,node);', 'xlsSemMembersAt(ctx,node,assignment,index);')

    # The receiver of INDEX is normally a read, even on the left of '='.
    # Only an indexed accessor needs the surrounding write and dimensions.
    index_read = '    if ( receiver != NULL && receiver->kind == XL6_AST_MEMBER ) {'
    start = source.index('static int xl6SemCheckIndexExpr(XL6_SemContext* ctx, XL6_AstNode* node)\n{')
    end = source.index('\n}\n', start)
    source = source[:start] + replace_one(source[start:end], index_read, index_read + '\n'
        '        if (ctx->completionQuery && xlsSemCaptureIndex(ctx,node,NULL)) return 0;') + source[end:]
    # Split out the compiler's key/arity check. The caller owns the inferred
    # receiver type on every exit, including invalid index counts. A candidate
    # getter can borrow its return type without checking or binding the
    # receiver expression a second time.
    end = source.index('\n}\n', start)
    routine = source[start:end]
    local = routine.index('    XL6_AstNode* index;')
    ok = routine.index('    int ok;', local)
    boundary = routine.index('    index = xl6SemIndexArgAt(node, 0);')
    owned = '    XL6_AstNode* receiverTypeNode = NULL;\n'
    infer = '    receiverTypeNode = receiver != NULL ? xl6SemInferAutoTypeNode(ctx, receiver) : NULL;\n'
    release = 'xl6AstFree(receiverTypeNode);'
    access = replace_one(routine[boundary:], infer, '')
    if access.count(release) != 3:
        raise ValueError('audit receiver type ownership in the compiler index checker')
    borrowed = ''.join(line for line in access.splitlines(keepends=True) if line.strip() != release)
    helper = ('static int xlsSemCheckResolvedIndex(XL6_SemContext* ctx,XL6_AstNode* node,'
              'XL6_AstNode* receiver,const XL6_AstNode* receiverTypeNode,int ok)\n{\n'
              + replace_one(routine[local:ok], owned, '') + borrowed + '\n}\n')
    source = (source[:start] + helper + routine[:local] + owned + routine[ok:boundary] + infer
              + '    ok=xlsSemCheckResolvedIndex(ctx,node,receiver,receiverTypeNode,ok);\n'
              + '    xl6AstFree(receiverTypeNode);\n    return ok;' + source[end:])
    start = source.index('static int xl6SemCheckAssign(XL6_SemContext* ctx, XL6_AstNode* node)\n{')
    end = source.index('\n}\n', start)
    op = '    op = node->text != NULL ? node->text : "=";'
    source = source[:start] + replace_one(source[start:end], op, op + '\n'
        '    if (ctx->completionQuery && !ctx->xlsSignature && left && left->kind==XL6_AST_NAME &&\n'
        '        xlsSemCaptureAt(ctx,left,node,NULL)) return 0;\n'
        '    if (ctx->completionQuery && left && left->kind==XL6_AST_INDEX &&\n'
        '        xlsSemCaptureIndex(ctx,left,node)) return 0;') + source[end:]
    # Leave first writes of uninitialized unions on the compiler's original
    # path: it temporarily marks the receiver initialized while checking it.
    init = '    unionInitSymbol = xl6SemUnionFieldInitSymbol(ctx, left, op);'
    source = replace_one(source, init, init + '\n'
        '    if (ctx->completionQuery && !ctx->xlsSignature && !unionInitSymbol && left &&\n'
        '        left->kind==XL6_AST_MEMBER && xlsSemCaptureAt(ctx,left,node,NULL)) return 0;')
    start = source.index('static int xl6SemCheckMultiAssign(XL6_SemContext* ctx, XL6_AstNode* node)\n{')
    end = source.index('\n}\n', start)
    targets = '    targets = node->childCount > 0 ? node->children[0] : NULL;'
    source = source[:start] + replace_one(source[start:end], targets, targets + '\n'
        '    if (ctx->completionQuery && !ctx->xlsSignature && targets) {\n'
        '        for (i=0;i<targets->childCount;++i) {\n'
        '            XL6_AstNode* target=targets->children[i];\n'
        '            if (target && (target->kind==XL6_AST_NAME || target->kind==XL6_AST_MEMBER) &&\n'
        '                xlsSemCaptureAt(ctx,target,node,NULL)) return 0;\n'
        '            if (target && target->kind==XL6_AST_INDEX && xlsSemCaptureIndex(ctx,target,node)) return 0;\n'
        '        }\n'
        '    }') + source[end:]
    return source, dict(enabled=True, domain='writable names, direct member fields and simple or indexed instance properties')
