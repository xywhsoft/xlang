"""Scope canonical initializer lookup to audited immutable IR phases."""
def derive(source: str) -> str:
    changes={
        'static int xl6IrValueInitializerMayRaise(\n    const XL6_IrModule* module, XL6_IrNodeId declaration)\n{':
            'static int xlsIrValueInitializerMayRaiseOriginal(\n    const XL6_IrModule* module, XL6_IrNodeId declaration)\n{',
        'const XL6_IrValueInitializer* xl6IrValueInitializerGet(\n    const XL6_IrModule* module, XL6_IrNodeId declaration)\n{':
            'static const XL6_IrValueInitializer* xlsIrValueInitializerGetOriginal(\n    const XL6_IrModule* module, XL6_IrNodeId declaration)\n{',
    }
    for old,new in changes.items():
        if source.count(old)!=1:raise ValueError('initializer lookup seam changed; audit original first-match rules')
        source=source.replace(old,new)
    start=source.index('static int xlsIrBuildModuleOriginal(')
    end=source.index('\nconst XL6_IrNode* xl6IrNodeGet',start)
    body=source[start:end]
    loop='    for ( i = 0; i < module->nodeCount; ++i ) {'
    cancel='if(xlsFrontendCancelPoint(XLS_CANCEL_IR_PHASE,0)){xl6IrModuleFree(module);return 0;}'
    verify='    if ( xlsFrontendCancelPoint(XLS_CANCEL_IR_PHASE,1) || !xl6IrVerifyModule(module, diags) )'
    if any(body.count(v)!=1 for v in [loop,cancel,verify]):raise ValueError('IR statistics scope changed; audit read-only table and cancellation cleanup')
    body=body.replace(loop,'    xls_ir_initializer_scope initializers;xlsFrontendIrInitializerBegin(&initializers,module);\n'+loop)
    body=body.replace(cancel,'if(xlsFrontendCancelPoint(XLS_CANCEL_IR_PHASE,0)){xlsFrontendIrInitializerEnd(&initializers);xl6IrModuleFree(module);return 0;}')
    body=body.replace(verify,'    xlsFrontendIrInitializerEnd(&initializers);\n'+verify)
    source=source[:start]+body+source[end:]
    gate='''                    "XLIR value declaration has duplicate initializer contracts");
    }
    for ( i = 0; i < module->nodeCount; ++i ) {'''
    if source.count(gate)!=1:raise ValueError('initializer verification gate changed; audit complete original arena validation before any index proof')
    return source.replace(gate,gate.replace('    for ( i = 0;', '    xlsIrInitializerValidated(module);\n    for ( i = 0;'))


def derive_ordered_verification(source, frontend, source_digest, header_digest):
    """Validate physically ordered initializer rows using a single cursor."""
    from check_native_bridge_catalog import function
    from native_c_interop_profile import pins_for
    from native_ir_derived_overlay import current_contract, current_pair

    if not current_pair(source_digest, header_digest) or not current_contract(pins_for(frontend)):
        return source, dict(enabled=False)

    body = function(source, 'xlsIrVerifyModuleOriginal')
    rows = ('    for ( i = 0; i < module->valueInitializerCount; ++i ) {\n'
            '        const XL6_IrValueInitializer* initializer = &module->valueInitializers[i];')
    duplicates = '''        for ( prior = 0; prior < i; ++prior )
            if ( module->valueInitializers[prior].declaration == initializer->declaration )
                return xl6IrDiag(diags, declaration,
                    "XLIR value declaration has duplicate initializer contracts");'''
    validated = '    xlsIrInitializerValidated(module);'
    coverage = '''        for ( initializerIndex = 0;
              initializerIndex < module->valueInitializerCount;
              ++initializerIndex )
            if ( module->valueInitializers[initializerIndex].declaration == declarationId )
                matches += 1;'''
    seams = (rows, duplicates, validated, coverage)
    if any(body.count(v) != 1 for v in seams):
        raise ValueError('Native initializer verification order changed')
    if [body.index(v) for v in seams] != sorted(body.index(v) for v in seams):
        raise ValueError('Initializer coverage precedes row validation')

    # The builder emits one row per declaration in ascending node ID order.
    # A strict prefix proves uniqueness only so long as it stays ordered.
    # Losing that proof falls back to the original scan at the current row.
    ordered = ('    int orderedInitializers = module->nodeCount <= UINT32_MAX &&\n'
               '        (!xlsActiveIrScan || !xlsActiveIrScan->originalClassifiers);\n')
    duplicate_check = '''        if (orderedInitializers && i &&
            module->valueInitializers[i - 1].declaration >= initializer->declaration)
            orderedInitializers = 0;
'''
    ordered_coverage = '''        if (orderedInitializers) {
            while (initializerCursor < module->valueInitializerCount &&
                   module->valueInitializers[initializerCursor].declaration < declarationId)
                ++initializerCursor;
            matches = initializerCursor < module->valueInitializerCount &&
                module->valueInitializers[initializerCursor].declaration == declarationId;
        } else {
'''

    def indent(block):
        return '\n'.join('    ' + line for line in block.splitlines())

    updated = body.replace(rows, ordered + rows, 1)
    updated = updated.replace(duplicates, duplicate_check + '        if (!orderedInitializers) {\n' +
                              indent(duplicates) + '\n        }', 1)
    updated = updated.replace(validated, validated + '\n    size_t initializerCursor = 0;', 1)
    updated = updated.replace(coverage, ordered_coverage + indent(coverage) + '\n        }', 1)
    return ('#define XLS_NATIVE_IR_ORDERED_INITIALIZERS 1\n' + source.replace(body, updated, 1),
            dict(enabled=True, scope='Ordered initializer validation and coverage'))
