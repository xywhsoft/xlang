"""Audited cooperative abort points; original compiler assets stay immutable.

Called only after build_lsp_core's exact compiler-source digest checks. Abort
uses the original return/cleanup paths, never asynchronous jumps or signals.
An ordinary native reuse attempt can also return early when its caller will
discard it and run the complete checker on a fresh tree.
"""
from __future__ import annotations


def once(source: str, old: str, new: str) -> str:
    if source.count(old) != 1:
        raise ValueError('shared cancellation seam changed; audit: ' + old)
    return source.replace(old, new)


def semantic_cancellation(source: str, *, native_reuse: bool=False) -> str:
    for name, kind in [('xl6SemCheckExpr', 'EXPRESSION'), ('xl6SemCheckStmt', 'STATEMENT')]:
        seam = f'static int {name}(XL6_SemContext* ctx, XL6_AstNode* node)\n{{'
        source = once(source, seam, seam + f'\n    if(xlsFrontendCancelPoint(XLS_CANCEL_SEM_{kind},0))return 0;')
    start = source.index('int xl6SemCheckModuleWithQuery(')
    end = source.index('\nint xl6SemCheckModuleWithIndex(', start)
    body = source[start:end]
    body = once(body, '    XL6_SemContext ctx;',
                '    XL6_SemContext ctx;\n    xls_sem_call_scope callScope;\n    int xlsCallsActive=0;')
    body = once(body, '    xls_sem_call_scope callScope;\n    xlsSemCallsBegin(&callScope,&ctx);',
                '    xlsSemCallsBegin(&callScope,&ctx);xlsCallsActive=1;')
    loop = '    for ( i = 0; i < root->childCount; ++i ) {'
    if body.count(loop) != 4:
        raise ValueError('shared module declaration/body loops changed; audit cancellation cleanup')
    body = body.replace(loop, loop + '\n        if(xlsFrontendCancelPoint(XLS_CANCEL_SEM_MODULE,1)){ok=0;goto xls_sem_cancel_cleanup;}')
    body = once(body, '    xlsSemCallsEnd(&callScope);',
                '    xlsSemCallsEnd(&callScope);xlsCallsActive=0;\n'
                '    if(xlsFrontendCancelPoint(XLS_CANCEL_SEM_MODULE,1)){ok=0;goto xls_sem_cancel_cleanup;}')
    body = once(body, '    xl6SemPopScope(&ctx, &globalScope);',
                'xls_sem_cancel_cleanup:\n    if(xlsCallsActive)xlsSemCallsEnd(&callScope);\n'
                '    xl6SemPopScope(&ctx, &globalScope);')
    if native_reuse:
        start_bodies = body.index('    xlsSemMemoBegin(&ctx);\n')
        end_bodies = body.index('    /* Summaries may refer', start_bodies)
        # The memo rejects an ordinary attempt with omitted bodies on any
        # diagnostic or failed restore. Test before the first body and after
        # each body, including the last, then use the existing cleanup path.
        bodies = once(body[start_bodies:end_bodies], loop,
            '    const xls_raw_scope* xlsRawAttempt=xlsRawBodyScopeCurrent();\n'
            '    if(query || !xlsRawAttempt || !xlsRawAttempt->ordinary || !xlsRawAttempt->deferred)xlsRawAttempt=NULL;\n'
            '    for ( i = 0; ; ++i ) {\n'
            '        if(xlsRawAttempt && (xlsRawAttempt->failed || (diags && diags->count))){ok=0;goto xls_sem_cancel_cleanup;}\n'
            '        if(i>=root->childCount)break;')
        body = body[:start_bodies] + bodies + body[end_bodies:]
        body = once(body, '    if(!xlsNativeStatus)ok=0;',
                    '    if(!xlsNativeStatus){ok=0;goto xls_sem_cancel_cleanup;}')
    return source[:start] + body + source[end:]


def ir_cancellation(source: str, *, current=False, foreign=False, final=False, data_snapshots=False) -> str:
    start = source.index('static XL6_IrNodeId xl6IrBuildAstNode(')
    end = source.index('\nstatic XL6_IrTypeId xl6IrClassTypeByDeclaration(', start)
    body = source[start:end]
    body = once(body, '    XL6_IrNodeId id;',
                '    if(xlsFrontendCancelPoint(XLS_CANCEL_IR_NODE,0)){*ok=0;return XL6_IR_NODE_INVALID;}\n'
                '    XL6_IrNodeId id;')
    child_count='sourceChildCount' if foreign else 'source->childCount'
    child_loop='    for ( i = 0; children != NULL && i < '+child_count+'; ++i ) {'
    body = once(body, child_loop,
                child_loop+'\n'
                '        if(xlsFrontendCancelObserved()){*ok=0;break;}')
    seam = '    node = &module->nodes[(size_t)id - 1];\n    /* ' + ('`auto` declarations' if current else 'An indexed accessor')
    body = once(body, seam,
                '    if(xlsFrontendCancelObserved()){xrtFree(children);*ok=0;return XL6_IR_NODE_INVALID;}\n' + seam)
    source = source[:start] + body + source[end:]
    start = source.index('static int xlsIrBuildModuleOriginal(XL6_IrModule* module, const XL6_AstNode* root, XL6_DiagList* diags)\n{')
    end = source.index('\nconst XL6_IrNode* xl6IrNodeGet(', start)
    body = source[start:end]
    body = once(body, '    xl6IrModuleFree(module); xl6IrModuleInit(module);',
                '    xl6IrModuleFree(module); xl6IrModuleInit(module);\n'
                '    if(xlsFrontendCancelPoint(XLS_CANCEL_IR_PHASE,1))return 0;')
    # This exact sequential chain owns no temporary heap allocations between
    # calls. A cancelled helper uses the existing module-free failure branch.
    if foreign:
        body=once(body,'    if (!xl6IrBuildForeignClassBases(module))',
                  '    if ( !xl6IrBuildForeignClassBases(module) )')
    a = body.index('    if ( !xl6IrBuildForeignClassBases(' if foreign else '    if ( !xl6IrInternAsyncInvocationTypes(')
    b = body.index('    if ( buildFailure != NULL )', a)
    phases = body[a:b]
    if final:
        import re
        expected=('xl6IrBuildForeignClassBases', 'xl6IrInternAsyncInvocationTypes', 'xl6IrBuildNamedCallableAbis', 'xl6IrInternProjectionDomains', 'xl6IrTypePoolFinalizeCallableResults', 'xl6IrBuildOwnedReadResults', 'xl6IrBuildUnionLayouts', 'xl6IrCloseOutputSizes', 'xl6IrCloseOutputRecords', 'xl6IrCloseOutputViews', 'xl6IrCloseNativeSequences', 'xl6IrBuildEnumLayouts', 'xl6IrRefreshClassLayoutsDetailed', 'xl6IrBuildClassStaticFields', 'xl6IrCloseRegions', 'xl6IrClosePacks', 'xl6IrCloseArrayGroups', 'xl6IrBuildImplicitNameAbis', 'xl6IrBuildProtocolDispatchTables', 'xl6IrRefreshNominalIdentitySets', 'xl6IrNormalizeExpressionCallKinds', 'xl6IrBuildDynamicMethodRegistry', 'xl6IrBuildIntrinsicCalls', 'xl6IrRefreshDynamicMethodAdmissions', 'xl6IrBuildCallSites', 'xl6IrBuildValueInitializers', 'xl6IrBuildNativeHandleBinds', 'xl6IrBuildNativeHandleProjects', 'xl6IrBuildOperatorErrorAbis', 'xl6IrBuildCastAbis', 'xl6IrBuildMemberAbis', 'xl6IrBuildDynamicCalls', 'xl6IrBuildIndexWriteAbis', 'xl6IrRefreshLoopAbis', 'xl6IrBuildImplicitConversionAbis', 'xl6IrRefreshExitPlans')
        if data_snapshots:
            boundary=expected.index('xl6IrClosePacks')
            expected=expected[:boundary]+('xl6IrCloseDataSnapshots',)+expected[boundary:]
        if tuple(re.findall(r'if \( !(\w+)\(',phases))!=expected:
            raise ValueError('final IR phase ownership/cancellation chain differs')
    elif phases.count('if ( !') != (29 if foreign else 28 if current else 26):
        raise ValueError('shared IR build phase chain changed; audit cancellation')
    phases = phases.replace('if ( !', 'if ( xlsFrontendCancelPoint(XLS_CANCEL_IR_PHASE,1) || !')
    phases = once(phases, 'else if ( (buildFailure = xl6IrBuildClassDispatchTables(',
                  'else if ( xlsFrontendCancelPoint(XLS_CANCEL_IR_PHASE,1) || (buildFailure = xl6IrBuildClassDispatchTables(')
    # The dispatch-table assignment can produce NULL on the cancelled arm.
    phases = once(phases, '!= NULL ) { }', '!= NULL ) { if(xlsFrontendCancelObserved())buildFailure="cancelled XLIR class dispatch build"; }')
    body = body[:a] + phases + body[b:]
    loop = '    for ( i = 0; i < module->nodeCount; ++i ) {'
    body = once(body, loop, loop + '\n        if(xlsFrontendCancelPoint(XLS_CANCEL_IR_PHASE,0)){xl6IrModuleFree(module);return 0;}')
    body = once(body, '    if ( !xl6IrVerifyModule(module, diags) )',
                '    if ( xlsFrontendCancelPoint(XLS_CANCEL_IR_PHASE,1) || !xl6IrVerifyModule(module, diags) )')
    source = source[:start] + body + source[end:]
    start = source.index('static int xlsIrVerifyModuleOriginal(const XL6_IrModule* module, XL6_DiagList* diags)\n{')
    end = source.index('\nstatic ', start)
    body = source[start:end]
    body = once(body, '    size_t i;', '    if(xlsFrontendCancelPoint(XLS_CANCEL_IR_VERIFY,1))return 0;\n    size_t i;')
    a = body.index('    incoming = (uint32*)xrtCalloc(')
    b = body.index('    xrtFree(incoming);\n    for ( i = 0; i < module->nodeCount;', a) + len('    xrtFree(incoming);')
    parts = [body[:a], body[a:b], body[b:]]
    loop = 'for ( i = 0; i < module->nodeCount; ++i ) {'
    if [part.count(loop) for part in parts] != [4, 2, 1]:
        raise ValueError('shared verifier node loops/owned incoming arena changed; audit cleanup')
    for index, part in enumerate(parts):
        cleanup = 'xrtFree(incoming);' if index == 1 else ''
        parts[index] = part.replace(loop, loop + '\n        if(xlsFrontendCancelPoint(XLS_CANCEL_IR_VERIFY,0)){' + cleanup + 'return 0;}')
    return source[:start] + ''.join(parts) + source[end:]
