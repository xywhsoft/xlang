"""Candidate enumeration overlays for separately pinned IR cohorts.

Original predicates and physical order are preserved. The current compiler
already uses a bounded ancestor walk for region containment; retain it.
"""


def derive(source: str, *, current=False):
    changes = {
        '#include <wchar.h>': '#include <wchar.h>\n#include "analysis/frontend_ir.inc"',
        'static const XL6_AstNode* xl6IrFindTypeDecl(const XL6_AstNode* root, const XL6_AstNode* type)\n{':
            'static const XL6_AstNode* xlsIrFindTypeDeclOriginal(const XL6_AstNode* root, const XL6_AstNode* type)\n{',
        'int xl6IrBuildModuleFromAst(XL6_IrModule* module, const XL6_AstNode* root, XL6_DiagList* diags)\n{':
            'static int xlsIrBuildModuleOriginal(XL6_IrModule* module, const XL6_AstNode* root, XL6_DiagList* diags)\n{',
        'int xl6IrRefreshExitPlans(XL6_IrModule* module)\n{': 'static int xlsIrRefreshExitPlansOriginal(XL6_IrModule* module)\n{',
        'int xl6IrVerifyModule(const XL6_IrModule* module, XL6_DiagList* diags)\n{': 'static int xlsIrVerifyModuleOriginal(const XL6_IrModule* module, XL6_DiagList* diags)\n{',
        'static int xl6IrBuildImplicitConversionAbis(XL6_IrModule* module)\n{':
            'static int xlsIrBuildImplicitConversionAbisOriginal(XL6_IrModule* module)\n{',
        'XL6_IrNodeId origin = (XL6_IrNodeId)(node - module->nodes + 1);\n'
        '    for (i = 0; i < module->callSiteCount; ++i) {\n'
        '        const XL6_IrCallSite* site = &module->callSites[i];\n'
        '        const XL6_IrNode *declaration, *parameters = NULL, *receiver;':
            'XL6_IrNodeId origin = (XL6_IrNodeId)(node - module->nodes + 1);\n'
            '    for (i = xlsIrFirstCallCandidate(module, origin); i < module->callSiteCount;\n'
            '         i = xlsIrNextCallCandidate(module, origin, i)) {\n'
            '        const XL6_IrCallSite* site = &module->callSites[i];\n'
            '        const XL6_IrNode *declaration, *parameters = NULL, *receiver;',
        'for ( prior = 0; prior < i; ++prior )\n'
        '                if ( module->callSites[prior].origin == site->origin )':
            'for ( prior = xlsIrFirstCallCandidate(module, site->origin); prior < i;\n'
            '                  prior = xlsIrNextCallCandidate(module, site->origin, prior) )\n'
            '                if ( module->callSites[prior].origin == site->origin )',
        'for ( prior = 0; prior < module->callSiteCount; ++prior )\n'
        '                if ( module->callSites[prior].origin == site->origin )':
            'for ( prior = xlsIrFirstCallCandidate(module, site->origin); prior < module->callSiteCount;\n'
            '                  prior = xlsIrNextCallCandidate(module, site->origin, prior) )\n'
            '                if ( module->callSites[prior].origin == site->origin )',
        'static int xl6IrVerifyScopeExitActions(\n    const XL6_IrModule* module, const XL6_IrExitPlan* plan)\n{':
            'static int xlsIrVerifyScopeExitActionsOriginal(\n    const XL6_IrModule* module, const XL6_IrExitPlan* plan)\n{',
        'for ( i = afterScope ? scope->childCount + 1 : (size_t)plan->origin - 1; i > 0; --i ) {':
            'for ( i = afterScope ? scope->childCount + 1 : xlsIrPreviousCandidate(module, owner, plan->origin, routed); i > 0;\n'
            '          i = afterScope ? i - 1 : xlsIrPreviousCandidate(module, owner, (XL6_IrNodeId)i, routed) ) {',
        'for (child = afterScope ? block->childCount + 1 : (size_t)plan->origin - 1; child > 0; --child) {':
            'for (child = afterScope ? block->childCount + 1 : xlsIrPreviousCandidate(module, owner, plan->origin, routed); child > 0;\n'
            '         child = afterScope ? child - 1 : xlsIrPreviousCandidate(module, owner, (XL6_IrNodeId)child, routed)) {',
        '    for ( i = 0; i < module->nodeCount; ++i ) {\n'
        '        const XL6_IrNode* scope = &module->nodes[i];\n'
        '        XL6_IrNodeId scopeId = (XL6_IrNodeId)(i + 1);':
            '    for ( i = xlsIrFirstRegionBlock(module,candidate->region); i < module->nodeCount;\n'
            '          i = xlsIrNextRegionBlock(module,candidate->region,i) ) {\n'
            '        const XL6_IrNode* scope = &module->nodes[i];\n'
            '        XL6_IrNodeId scopeId = (XL6_IrNodeId)(i + 1);',
        'for ( j = 0; j < module->exitPlanCount; ++j ) {\n'
        '            if ( module->exitPlans[j].origin == (XL6_IrNodeId)(i + 1) ) {':
            'for ( j = xlsIrFirstPlanCandidate(module, (XL6_IrNodeId)(i + 1), module->exitPlanCount);\n'
            '              j < module->exitPlanCount;\n'
            '              j = xlsIrNextPlanCandidate(module, (XL6_IrNodeId)(i + 1), j, module->exitPlanCount) ) {\n'
            '            if ( module->exitPlans[j].origin == (XL6_IrNodeId)(i + 1) ) {',
        'for (previous = 0; previous < j; ++previous)\n'
        '                        if (module->exitPlans[previous].origin == module->exitPlans[j].origin &&':
            'for (previous = xlsIrFirstPlanCandidate(module, (XL6_IrNodeId)(i + 1), j); previous < j;\n'
            '                         previous = xlsIrNextPlanCandidate(module, (XL6_IrNodeId)(i + 1), previous, j))\n'
            '                        if (module->exitPlans[previous].origin == module->exitPlans[j].origin &&',
    }
    if current:
        del changes['    for ( i = 0; i < module->nodeCount; ++i ) {\n        const XL6_IrNode* scope = &module->nodes[i];\n        XL6_IrNodeId scopeId = (XL6_IrNodeId)(i + 1);']
        # Construction effects now query call origins for every node. Reuse
        # the same physical-order index in the two immutable build phases
        # and in the existing verifier scope; keep all argument predicates.
        changes.update({
            'const XL6_IrCallSite* xl6IrCallSiteGet(const XL6_IrModule* module, XL6_IrNodeId origin)\n{':
                'static const XL6_IrCallSite* xlsIrCallSiteGetOriginal(const XL6_IrModule* module, XL6_IrNodeId origin)\n{',
            'static int xl6IrBuildMemberAbis(XL6_IrModule* module)\n{':
                'static int xlsIrBuildMemberAbisOriginal(XL6_IrModule* module)\n{',
            'int xl6IrRefreshLoopAbis(XL6_IrModule* module)\n{':
                'static int xlsIrRefreshLoopAbisOriginal(XL6_IrModule* module)\n{',
        })
    for old,new in changes.items():
        if source.count(old)!=1:
            raise ValueError("shared IR scan seam changed; audit its native overlay: "+old)
        source=source.replace(old,new)
    return source,len(changes)


def restrict_build_loops(source, name, group, occurrences):
    from check_native_bridge_catalog import function
    body = function(source, name)
    loop = '    for ( i = 0; i < module->nodeCount; ++i )'
    if body.count(loop) != occurrences:
        raise ValueError('Native build candidate enumeration changed: ' + name)
    declaration = (
        '    xls_ir_build_selection selected=xlsIrBuildSelect(module,XLS_IR_BUILD_' + group + ');\n'
        '    if(xlsFrontendCancelObserved())return 0;\n'
    )
    selection = '    for ( i = xlsIrBuildNext(selected,0); i < selected.count; i = xlsIrBuildNext(selected,i+1) )'
    restricted = body.replace(loop, selection)
    return source.replace(body, restricted.replace(selection, declaration + selection, 1), 1)


def reuse_c_vararg_absence(source):
    from check_native_bridge_catalog import function
    body = function(source, 'xl6IrCVarargCallSiteHasText')
    lookup = 'xl6IrCallSiteGet(module, origin)'
    if body.count(lookup) != 1:
        raise ValueError('Native C-vararg lookup changed')
    return source.replace(body, body.replace(lookup, 'xlsIrCallSiteLookup(module, origin, 1)', 1), 1)


def restrict_fresh_member_abis(source):
    from check_native_bridge_catalog import function
    name = 'xlsIrBuildMemberAbisOriginal'
    body = function(source, name)
    signature = name + '(XL6_IrModule* module)'
    visit = '    for ( i = 0; i < module->nodeCount; ++i ) {'
    build = function(source, 'xlsIrBuildModuleOriginal')
    phase = '!xl6IrBuildMemberAbis(module)'
    implicit = '!xl6IrBuildImplicitNameAbis(module)'
    first_selection = '!xl6IrNormalizeExpressionCallKinds(module)'
    projects = function(source, 'xl6IrBuildNativeHandleProjects')
    seams = (
        (body, signature), (body, visit), (build, phase),
        (build, implicit), (build, first_selection),
        (projects, 'if ( access->kind != XL6_IR_NODE_MEMBER ||'),
    )
    if any(text.count(seam) != 1 for text, seam in seams):
        raise ValueError('Native fresh member ABI phase changed')
    if not (build.index(implicit) < build.index(first_selection) < build.index(phase)):
        raise ValueError('Member ABI selection requires finalized implicit names')

    # Raw creation and memo restore preserve the native NONE/SIZE_MAX defaults.
    # Independent refreshes must still clear previously derived fields.
    updated = body.replace(signature, name + '(XL6_IrModule* module,xls_ir_build_selection selected)', 1)
    updated = updated.replace(visit, (
        '    for ( i = xlsIrBuildNext(selected,0); i < selected.count;\n'
        '          i = xlsIrBuildNext(selected,i+1) ) {'
    ), 1)
    source = source.replace(body, updated, 1)
    source = source.replace(build, build.replace(phase, '!xlsIrBuildFreshMemberAbis(module)', 1), 1)
    return '#define XLS_NATIVE_IR_MEMBER_ABI_CANDIDATES 1\n' + source


def derive_build_candidates(source: str, source_digest: str, header_digest: str, dependency_contract: str):
    """Reuse physical node order in the audited module build."""
    from native_ir_derived_overlay import CURRENCY_CONTRACT_SHA256, CURRENCY_PAIR

    # Only the reviewed normal build cohort proves that kind, node order,
    # and node storage are fixed throughout these calls. Keep native loops
    # on other cohorts and when the independent component API runs alone.
    if ((source_digest, header_digest) != CURRENCY_PAIR
            or dependency_contract != CURRENCY_CONTRACT_SHA256):
        return source, dict(enabled=False)
    bodies = (
        ('xl6IrNormalizeExpressionCallKinds', 'CALLS', 1),
        ('xl6IrBuildIntrinsicCalls', 'CALLS', 1),
        ('xl6IrBuildNativeHandleBinds', 'CALLS', 1),
        ('xl6IrBuildNativeHandleProjects', 'MEMBERS', 1),
        # Fresh nodes have zeroed loop fields, including raw memo fragments
        # captured before derivation. Only for-loops can change those fields.
        # The public refresh outside the build scope retains both full scans.
        ('xlsIrRefreshLoopAbisOriginal', 'FOR_LOOPS', 2),
    )
    for name, group, occurrences in bodies:
        source = restrict_build_loops(source, name, group, occurrences)
    source = reuse_c_vararg_absence(source)
    source = restrict_fresh_member_abis(source)
    return '#define XLS_NATIVE_IR_BUILD_CANDIDATES 1\n#define XLS_NATIVE_IR_C_VARARG_SCAN 1\n' + source, dict(
        enabled=True, functions=[name for name, _, _ in bodies], bytes=1024 * 1024,
        cVarargAbsence=True, freshMemberAbis=True,
        scope='Physical-order call, member, for-loop and cleanup candidates in one audited build scope, including implicit field names. Native filters and fallbacks retained.',
    )
