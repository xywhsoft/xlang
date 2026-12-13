"""Skip the immutable leading module functions when saving assignment state."""
from native_c_interop_profile import pins_for
from native_final_c_interop_profile import CURRENCY_PINS


def derive(source, frontend):
    # Only this exact front end has been audited. Its module scope is
    # append-only. Function names are born assigned, cannot be targets of
    # assignment or out calls and never change kind. Locals and the entire
    # suffix starting at the first non-function keep their original order.
    if pins_for(frontend) is not CURRENCY_PINS:
        return source, dict(enabled=False)

    def replace_one(body, old, new):
        if body.count(old) != 1:
            raise ValueError('audit assignment snapshot boundary: ' + old)
        return body.replace(old, new)

    source = replace_one(source, '    struct XL6_Scope* parent;\n} XL6_Scope;',
                         '    struct XL6_Scope* parent;\n    size_t xlsFunctionPrefix;\n'
                         '} XL6_Scope;\n#define XLS_SEM_FUNCTION_PREFIX 1')
    # ScopeInit zeroes the whole scope. Publish only after a successful add,
    # never on a failed allocation, duplicate name or overload reuse.
    append = '    scope->count += 1;\n    xl6ScopeIndexLastSymbol(scope);'
    source = replace_one(source, append,
                         '    if (!scope->parent && scope->xlsFunctionPrefix==scope->count && kind==XL6_SYM_FUNC)\n'
                         '        ++scope->xlsFunctionPrefix;\n' + append)
    start = source.index('static int xl6SemCaptureAssignmentSnapshot(')
    end = source.index('static void xl6SemRestoreAssignmentSnapshot(', start)
    body = replace_one(source[start:end], 'count += scope->count;',
                       'count += scope->count - scope->xlsFunctionPrefix;')
    body = replace_one(body, 'for ( i = 0; i < scope->count; ++i )',
                       'for ( i = scope->xlsFunctionPrefix; i < scope->count; ++i )')
    return source[:start] + body + source[end:], dict(
        enabled=True, domain='module function prefix in assignment snapshots and global state keys')
