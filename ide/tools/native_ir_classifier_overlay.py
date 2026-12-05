"""Inline native classifier admission, retaining the complete original rules.

Only the audited current IR cohort is eligible. Copy output initialization and
early rejection verbatim; admitted nodes still use the unchanged native body.
Reference scopes select that body directly, including in nested build phases.
"""
import hashlib
from check_native_bridge_catalog import function
from native_ir_derived_overlay import current_pair, current_contract
from native_c_interop_profile import pins_for


SPECS = (
    ('xl6IrClassifyLoopAbi',
     '7b823681b882acef030f75a78bd7e48837f8d130278caabd64c7f7d49a5c47dc',
     '    if ( errorAbi != NULL )', '    targets = xl6IrNodeGet', '',
     'module,node,errorAbi,keyAbi,itemAbi,resourceAbi,resourceType,'
     'protocolIterTarget,protocolNextTarget,protocolIterableReceiverType,'
     'protocolIteratorReceiverType,protocolIteratorType,protocolNextResultType,'
     'protocolItemType,generatorItemType'),
    ('xl6IrClassifyImplicitNameAbi',
     '917ec574589afe3852f15dea537091e783e8d476157fd1a8fb616129c7dfa4dd',
     '    if ( receiverTypeOut != NULL )', '    callableId =',
     '    const XL6_IrNode* name = xl6IrNodeGet(module,id);\n',
     'module,id,receiverTypeOut,fieldDeclarationOut'),
    ('xl6IrClassifyMemberAbi',
     'e7e68109061173a54a24ae8ab12219e3caa1645bc054e1221f78400e1e12d2d1',
     '    if ( module == NULL', '    receiver = xl6IrNodeGet', '',
     'module,member'),
)


def reuse_conversion_classification(source: str) -> tuple[str, bool]:
    """Pass freshly classified conversion facts to the error ABI classifiers."""
    classifiers = (
        ('xl6IrClassifyCastAbi', '03005960d2a514fcac096ab5d045ffd12b6cd992b5e6f38f2fd37db28d8daf0e'),
        ('xl6IrClassifyImplicitConversionRuntimeOp', 'd244b3b7e9b58e3582a011ad95a01f7cfda201be672ddd785a7088c6247e08d9'),
    )
    if any(hashlib.sha256(function(source, name).encode('utf8')).hexdigest() != digest
           for name, digest in classifiers):
        return source, False

    edits = (
        ('''static XL6_IrErrorAbi xl6IrClassifyCastErrorAbi(
    const XL6_IrModule* module, const XL6_IrNode* node)
{
    XL6_IrCastAbi abi;
    if ( node == NULL || node->sourceKind != XL6_AST_TYPE_AS )
        return XL6_IR_ERROR_ABI_INVALID;
    abi = xl6IrClassifyCastAbi(module, node);
''', '''static XL6_IrErrorAbi xl6IrClassifyCastErrorAbi(
    XL6_IrCastAbi abi)
{
'''),
        ('xl6IrClassifyCastErrorAbi(module, &module->nodes[i]);',
         'xl6IrClassifyCastErrorAbi(module->nodes[i].castAbi);'),
        ('xl6IrClassifyCastErrorAbi(module, node);',
         'xl6IrClassifyCastErrorAbi(expectedCastAbi);'),
        ('''static XL6_IrErrorAbi xl6IrClassifyImplicitConversionErrorAbi(
    const XL6_IrModule* module, const XL6_IrNode* node)
{
    XL6_IrRuntimeOp runtimeOp;
''', '''static XL6_IrErrorAbi xl6IrClassifyImplicitConversionErrorAbi(
    const XL6_IrModule* module, const XL6_IrNode* node, XL6_IrRuntimeOp runtimeOp)
{
'''),
        ('    runtimeOp = xl6IrClassifyImplicitConversionRuntimeOp(module, node);\n', ''),
        ('''xl6IrClassifyImplicitConversionErrorAbi(
                module, &module->nodes[i]);''', '''xl6IrClassifyImplicitConversionErrorAbi(
                module, &module->nodes[i], module->nodes[i].implicitConversionRuntimeOp);'''),
        ('xl6IrClassifyImplicitConversionErrorAbi(module, node);',
         'xl6IrClassifyImplicitConversionErrorAbi(module, node, expectedImplicitConversionRuntimeOp);'),
    )
    if any(source.count(old) != 1 for old, _ in edits):
        raise ValueError('Native conversion error classification changed; audit reuse of derived conversion facts')
    for old, new in edits:
        source = source.replace(old, new, 1)
    return source, True


def verify_default_loop_abi(source: str) -> str:
    """Compare default loop fields directly on nodes the classifier rejects."""
    body = function(source, 'xlsIrVerifyModuleOriginal')
    declarations_begin = body.index('        XL6_IrErrorAbi expectedLoopErrorAbi;')
    declarations_end = body.index('        /* Source spelling', declarations_begin)
    classifier_begin = body.index('        XL6_IrLoopAbi expectedLoopAbi = xl6IrClassifyLoopAbi(')
    classifier_end = body.index('        size_t j;', classifier_begin)
    comparison_begin = body.index('        if ( node->loopAbi < XL6_IR_LOOP_ABI_NONE ||')
    comparison_end = body.index(' ) {\n', comparison_begin)
    declarations = body[declarations_begin:declarations_end]
    classifier = body[classifier_begin:classifier_end]
    comparison = body[comparison_begin:comparison_end]
    digest = hashlib.sha256((declarations + classifier + comparison).encode('utf8')).hexdigest()
    if digest != 'a77359fa6637042a36fcbb0ac91be42b882ec78b7a8cc60f0f91c24ab27067e4':
        raise ValueError('Native verifier loop fields changed; audit non-for defaults')
    for name, digest in (
        ('xl6IrLoopKeyLifetimeAbi', '84aa10a7ae6ec9c826056e92743fee69b6df22ad8abecf7ab03d0fd6736361ac'),
        ('xl6IrLoopItemLifetimeAbi', '5bfd1b5825f01f044255d761d09b335b5047ac9d88fa19e64237c43e6914253e'),
    ):
        if hashlib.sha256(function(source, name).encode('utf8')).hexdigest() != digest:
            raise ValueError('Native loop lifetime defaults changed: ' + name)

    default_case = '''        int loopAbiMatches;
        if ( (node->kind != XL6_IR_NODE_LOOP || node->sourceKind != XL6_AST_FOR) &&
             (!xlsActiveIrScan || !xlsActiveIrScan->originalClassifiers) ) {
            _Static_assert(XL6_IR_LOOP_ABI_NONE == 0 && XL6_IR_ERROR_ABI_INVALID == 0 &&
                XL6_IR_LOOP_KEY_NONE == 0 && XL6_IR_LOOP_ITEM_NONE == 0 &&
                XL6_IR_LOOP_TARGET_LIFETIME_NONE == 0 && XL6_IR_LOOP_RESOURCE_NONE == 0 &&
                XL6_IR_TYPE_INVALID == 0, "Non-for nodes have zero loop ABI fields");
            loopAbiMatches = !(node->loopAbi | node->loopErrorAbi | node->loopKeyAbi |
                node->loopItemAbi | node->loopKeyLifetimeAbi | node->loopItemLifetimeAbi |
                node->loopResourceAbi | node->loopResourceType | node->loopProtocolIterTarget |
                node->loopProtocolNextTarget | node->loopProtocolIterableReceiverType |
                node->loopProtocolIteratorReceiverType | node->loopProtocolIteratorType |
                node->loopProtocolNextResultType | node->loopProtocolItemType | node->loopGeneratorItemType);
        } else {
'''
    native_case = ''.join('    ' + line for line in (declarations + classifier).splitlines(keepends=True))
    original_condition = comparison.removeprefix('        if ( ')
    original_condition = original_condition.replace('\n', '\n    ')
    checked = (default_case + native_case + '            loopAbiMatches = !(' + original_condition +
               ');\n        }\n        if ( !loopAbiMatches')
    updated = (body[:declarations_begin] + body[declarations_end:classifier_begin] +
               body[classifier_end:comparison_begin] + checked + body[comparison_end:])
    return source.replace(body, updated, 1)


def derive(source, frontend, source_digest, header_digest):
    if not current_pair(source_digest,header_digest) or not current_contract(pins_for(frontend)):
        return source, dict(enabled=False, scope='Unreviewed cohort; native classifiers retained')
    bodies = [(spec, function(source, spec[0])) for spec in SPECS]
    for (name, digest, *_), body in bodies:
        if hashlib.sha256(body.encode('utf8')).hexdigest() != digest:
            raise ValueError('Native classifier changed; audit admission and output defaults: ' + name)
    if '#define XLS_NATIVE_IR_CLASSIFIER_PREFIXES' in source:
        raise ValueError('Classifier overlay already applied')
    for (name, _, begin, end, locals_, arguments), body in bodies:
        brace = body.index('{')
        signature = body[:brace].strip()
        start = body.index(begin, brace)
        finish = body.index(end, start)
        prefix = body[start:finish]
        original = 'xlsClassifyOriginal_' + name
        renamed = signature.replace(name, original, 1)
        inline = signature.replace('static ', 'static XLS_CLASSIFY_INLINE ', 1)
        # In the pinned native implicit classifier every non-default output
        # and ABI update is inside classLayouts iteration. All earlier getters
        # and ancestor tests are read-only and have no diagnostics. An empty
        # table therefore returns exactly the already initialized defaults.
        empty = ('    if(!module->classLayoutCount)return XL6_IR_IMPLICIT_NAME_NONE;\n'
                 if name == 'xl6IrClassifyImplicitNameAbi' else '')
        wrapper = (inline + '\n{\n'
                   '    if(xlsActiveIrScan && xlsActiveIrScan->originalClassifiers)\n'
                   '        return ' + original + '(' + arguments + ');\n' + locals_ + prefix + empty +
                   '    return ' + original + '(' + arguments + ');\n}\n')
        source = source.replace(body, signature + ';\n' + renamed + '\n' + body[brace:] + '\n' + wrapper, 1)
    source = '''#define XLS_NATIVE_IR_CLASSIFIER_PREFIXES 1
#if defined(__GNUC__) || defined(__clang__)
#define XLS_CLASSIFY_INLINE inline __attribute__((always_inline))
#elif defined(_MSC_VER)
#define XLS_CLASSIFY_INLINE __forceinline
#else
#define XLS_CLASSIFY_INLINE inline
#endif
''' + source
    return source, dict(enabled=True, bodies={s[0]: s[1] for s in SPECS},
                        scope='Native output defaults/admission copied verbatim; unchanged heavy bodies; empty class table shortcut; original reference scope; no result cache or new TLS object')
