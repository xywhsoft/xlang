"""Use native topology admission for optional indexes and verifier traversal."""
import hashlib
import re
from check_native_bridge_catalog import function
from native_ir_derived_overlay import current_pair,current_contract
from native_c_interop_profile import pins_for
from native_final_c_interop_profile import OWNERSHIP_PINS, currency_family, xge_family

BODY_SHA256='c989f2e46adbdb57d629193e0be8d35e813a1d602c467af97bcb237e069b5d98'
OWNERSHIP_BODY_SHA256='0c7898bb5630f124ff6bc0082d3ff0b22ea20c5acbfcf8c4860c65888e9fdb6d'
XGE_BODY_SHA256='4a6546bc84afa01e030be53a8f3f168226090570a954075323c5beda273d7fcd'
CURRENCY_BODY_SHA256 = '9fbb5035bccf4cb4bff01a8f32ca5151ac5d7999414e25c42cd5f4a66ace34de'
CURRENCY_TOPOLOGY_SHA256 = 'e7437307cb54fb2791e90bef3eadbda247086a82e065060ff3bf5e0ea0f92ec2'
FEATURE='XLS_NATIVE_IR_TOPOLOGY_OBSERVER'


def replace_once(text, old, new):
    if text.count(old) != 1:
        raise ValueError('Native IR topology accounting seam changed: ' + old)
    return text.replace(old, new, 1)


def reuse_tree_proof(source, verifier):
    topology = function(source, 'xl6IrVerifyNodeTopology')
    if hashlib.sha256(topology.encode('utf8')).hexdigest() != CURRENCY_TOPOLOGY_SHA256:
        raise ValueError('Native IR tree proof changed')
    admission = '    if (!xl6IrVerifyNodeTopology(module, diags)) return 0;'
    allocation = (
        '    incoming = (uint32*)xrtCalloc(module->nodeCount, sizeof(*incoming));\n'
        '    if ( incoming == NULL ) {\n'
        '        return xl6IrDiag(diags, NULL, "cannot verify XLIR module");\n'
        '    }\n'
    )
    children = ('        for ( j = 0; j < node->childCount; ++j ) {\n'
                '            XL6_IrNodeId child')
    release = '    xrtFree(incoming);\n'
    next_validation = release + '    for ( i = 0; i < module->nodeCount; ++i ) {'
    anchors = (admission, allocation, children, next_validation)
    if any(verifier.count(anchor) != 1 for anchor in anchors):
        raise ValueError('Native IR topology accounting boundaries changed')
    start, alloc, count_children, end = (verifier.index(anchor) for anchor in anchors)
    if not start < alloc < count_children < end:
        raise ValueError('Native IR topology accounting precedes admission')

    # The admitted tree already has reciprocal parents, unique incoming
    # edges, a parentless root, and no orphans or cycles. Preserve the outer
    # node ABI loop and use the preflight proof for its immutable topology.
    body = verifier[:count_children] + '    }\n' + verifier[end + len(release):]
    body = replace_once(body, '    uint32* incoming;\n', '')
    body = replace_once(body, allocation, '')
    body, frees = re.subn(r'(?m)^ +xrtFree\(incoming\);\n', '', body)
    body = replace_once(body, '{xrtFree(incoming);return 0;}', '{return 0;}')
    body = replace_once(body, 'xrtFree(incoming);return xl6IrDiag', 'return xl6IrDiag')
    if frees != 23 or re.search(r'\bincoming\b', body):
        raise ValueError('Native IR topology accounting ownership changed')
    return body


def reuse_empty_foreign_contracts(verifier):
    # With zero table counts and zero node-side facts, these audited
    # validators have no records to inspect and their absence checks pass.
    # Keep the exact native order and leave the validators that also read
    # type/call-target data active even when the auxiliary tables are empty.
    names = (
        'OwnedOutputs', 'ForeignOutputs', 'OutputRecords', 'OutputSizes', 'OutputViews',
        'Regions', 'Packs', 'ArrayGroups', 'ForeignParameters', 'ForeignFieldLengths',
        'ForeignStorage', 'ForeignRetains', 'ForeignCallbackSpans',
    )
    first = '    if (!xl6IrVerifyOwnedOutputs(module,diags)'
    verifier = replace_once(verifier, first,
        '    const int foreignContractsAbsent=xlsIrForeignContractsAbsent(module);\n' + first)
    for name in names:
        check = f'!xl6IrVerify{name}(module,diags)'
        verifier = replace_once(verifier, check, f'(!foreignContractsAbsent && {check})')
    return verifier


def reuse_ordered_tree_proof(source):
    original = function(source, 'xl6IrVerifyNodeTopology')
    changed = replace_once(original, '    size_t i, j;\n',
                           '    size_t i, j, linkedChildren = 0;\n'
                           '    int parentsBeforeChildren = 1;\n')
    changed = replace_once(changed, '        for (j = 0; j < node->childCount; ++j) {\n',
                           '        parentsBeforeChildren &= node->parent < i + 1;\n'
                           '        for (j = 0; j < node->childCount; ++j) {\n')
    changed = replace_once(changed, '            marks[child - 1] = 1;\n        }\n    }\n',
                           '            marks[child - 1] = 1;\n'
                           '        }\n'
                           '        linkedChildren += node->childCount;\n'
                           '    }\n')
    changed = replace_once(changed, '    marks[module->root - 1] = 3;\n',
                           '    /* Unique incoming edges cover every non-root node. If every\n'
                           '     * parent precedes its children, no parent chain can cycle. */\n'
                           '    if (parentsBeforeChildren && linkedChildren == module->nodeCount - 1 &&\n'
                           '        !(xlsActiveIrScan && xlsActiveIrScan->originalClassifiers)) {\n'
                           '        xrtFree(marks);\n'
                           '        return 1;\n'
                           '    }\n'
                           '    marks[module->root - 1] = 3;\n')
    return replace_once(source, original, changed)


def reuse_generator_close_points(source):
    refresh = function(source, 'xlsIrRefreshExitPlansOriginal')
    publish = 'module->nodes[i].generatorClosePointAbi = xl6IrGeneratorClosePointForNode(module, (XL6_IrNodeId)(i + 1));'
    append_call = 'xl6IrAppendGeneratorClosePlan(module, (XL6_IrNodeId)(i + 1))'
    if (refresh.count(publish) != 1 or refresh.count(append_call) != 2 or
            refresh.index(publish) > refresh.index(append_call) or
            source.count('xl6IrAppendGeneratorClosePlan(') != 3):
        raise ValueError('Generator close points must precede both native plan writers')

    needs_plan = function(source, 'xl6IrGeneratorNodeNeedsClosePlan')
    local = '    XL6_IrGeneratorClosePointAbi abi = xl6IrGeneratorClosePointForNode(module, id);\n'
    predicate = replace_once(needs_plan,
        'xl6IrGeneratorNodeNeedsClosePlan(const XL6_IrModule* module, XL6_IrNodeId id)',
        'xlsIrGeneratorClosePointNeedsPlan(XL6_IrGeneratorClosePointAbi abi)')
    predicate = replace_once(predicate, local, '')
    wrapper = needs_plan[:needs_plan.index('{') + 1] + (
        '\n    return xlsIrGeneratorClosePointNeedsPlan(xl6IrGeneratorClosePointForNode(module, id));\n}')
    source = replace_once(source, needs_plan, predicate + '\n\n' + wrapper)

    # Refresh writes every close point before appending a plan. The builder
    # collects statistics from those points after refreshing the plans.
    source = replace_once(source, '    if (!xl6IrGeneratorNodeNeedsClosePlan(module, origin)) return 1;',
        '    if (!xlsIrGeneratorClosePointNeedsPlan(module->nodes[origin - 1].generatorClosePointAbi)) return 1;')
    builder = function(source, 'xlsIrBuildModuleOriginal')
    count = 'module->stats.exitPlanCount += xl6IrGeneratorNodeNeedsClosePlan(module, (XL6_IrNodeId)(i + 1));'
    if builder.index('!xl6IrRefreshExitPlans(module)') > builder.index(count):
        raise ValueError('Generator close points must be ready before collecting statistics')
    source = replace_once(source, builder, replace_once(builder, count,
        'module->stats.exitPlanCount += xlsIrGeneratorClosePointNeedsPlan(node->generatorClosePointAbi);'))

    verifier = function(source, 'xlsIrVerifyModuleOriginal')
    check = '        if (node->generatorClosePointAbi != xl6IrGeneratorClosePointForNode(module, (XL6_IrNodeId)(i + 1)))'
    changed = replace_once(verifier, check,
        '        XL6_IrGeneratorClosePointAbi closePoint = xl6IrGeneratorClosePointForNode(module, (XL6_IrNodeId)(i + 1));\n'
        '        if (node->generatorClosePointAbi != closePoint)')
    changed = replace_once(changed,
        '        exits += xl6IrGeneratorNodeNeedsClosePlan(module, (XL6_IrNodeId)(i + 1));',
        '        int needsClosePlan = xlsIrGeneratorClosePointNeedsPlan(closePoint);\n'
        '        exits += needsClosePlan;')
    changed = replace_once(changed,
        'closePlans != (size_t)xl6IrGeneratorNodeNeedsClosePlan(module, (XL6_IrNodeId)(i + 1))',
        'closePlans != (size_t)needsClosePlan')
    return replace_once(source, verifier, changed)


def derive(source,frontend,source_digest,header_digest):
    pins=pins_for(frontend)
    if not current_pair(source_digest,header_digest) or not current_contract(pins):
        return source,dict(enabled=False,scope='Unreviewed cohort;original wrapper preflight retained')
    source=source.replace('\r\n','\n').replace('\r','\n')
    if '#define '+FEATURE in source:raise ValueError('Topology observer overlay already applied')
    body=function(source,'xlsIrVerifyModuleOriginal')
    # Currency changes the original verifier's scalar checks after topology
    # admission. The observation point and the entry checks stay the same.
    reuse = currency_family(pins)
    if reuse:
        expected = CURRENCY_BODY_SHA256
    else:
        expected = XGE_BODY_SHA256 if xge_family(pins) else OWNERSHIP_BODY_SHA256 if pins is OWNERSHIP_PINS else BODY_SHA256
    if hashlib.sha256(body.encode('utf8')).hexdigest()!=expected:
        raise ValueError('Native IR verifier changed;audit initialization and topology admission order')
    point='if (!xl6IrVerifyNodeTopology(module, diags)) return 0;'
    include='#include "analysis/frontend_ir.inc"'
    if body.count(point)!=1 or source.count(include)!=1:
        raise ValueError('Native IR topology observer seam changed')
    observed = body.replace(point,point+'\n    xlsIrScanVerifyTopologyReady(module);',1)
    definitions = '#define '+FEATURE+' 1\n'
    if reuse:
        observed = reuse_empty_foreign_contracts(reuse_tree_proof(source, observed))
        source = reuse_ordered_tree_proof(source)
        definitions += '#define XLS_NATIVE_IR_EMPTY_FOREIGN_CONTRACTS 1\n'
    source=source.replace(body,observed,1)
    source=source.replace(include,definitions+include,1)
    details = dict(enabled=True, originalBodySha256=expected, reusedTreeProof=reuse, orderedTreeProof=reuse,
                   reusedEmptyForeignContracts=reuse,
                   scope='Native topology admission, optional indexes, and all ABI rules.')
    if reuse:
        details['topologyBodySha256'] = CURRENCY_TOPOLOGY_SHA256
    return source, details
