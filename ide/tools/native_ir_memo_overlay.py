"""Capture raw function IR before module passes,not finalized mutable XLIR.

build_lsp_core guards exact compiler C+header digests before this adapter.
Record every raw-builder symbol lookup and conditional/forced binding write;
all original type/name/layout/call/ownership rules still execute on misses.
"""
from __future__ import annotations

_RAW_CHILD_DISPATCH = """    for ( i = 0; children != NULL && i < sourceChildCount; ++i ) {
        children[i] = xl6IrBuildAstNode(module, root, source->children[i], source, i, diags, ok);
        if ( children[i] != XL6_IR_NODE_INVALID ) {
            XL6_IrNode* child = (XL6_IrNode*)xl6IrNodeGet(module, children[i]);
            if ( child != NULL ) child->parent = id;
        }
        if ( source->children[i] != NULL && children[i] == XL6_IR_NODE_INVALID ) *ok = 0;
    }
"""
_RAW_NODE_GET = """const XL6_IrNode* xl6IrNodeGet(const XL6_IrModule* module, XL6_IrNodeId nodeId)
{
    size_t index;

    if ( module == NULL || nodeId == XL6_IR_NODE_INVALID ) {
        return NULL;
    }
    index = (size_t)nodeId - 1;
    return index < module->nodeCount ? &module->nodes[index] : NULL;
}
"""


def _stable_sibling_dispatch(body: str, source: str) -> bool:
    guarded = _RAW_CHILD_DISPATCH.replace(
        '        children[i] =',
        '        if(xlsFrontendCancelObserved()){*ok=0;break;}\n        children[i] =',
        1,
    )
    return body.count(_RAW_CHILD_DISPATCH) + body.count(guarded) == 1 and source.count(_RAW_NODE_GET) == 1


def _inline_raw_children(body: str) -> str:
    """Give each raw-builder frame room for its common small child list."""
    declaration = '    XL6_IrNodeId* children = NULL;'
    allocation = '    if ( sourceChildCount > 0 && (children = (XL6_IrNodeId*)xrtCalloc(sourceChildCount, sizeof(*children))) == NULL ) {'
    release = '    xrtFree(children);\n    return id;'
    cancelled = '    if(xlsFrontendCancelObserved()){xrtFree(children);*ok=0;return XL6_IR_NODE_INVALID;}'
    replacements = (
        (declaration, '    XL6_IrNodeId inlineChildren[4];\n' + declaration),
        (allocation, '    if ( sourceChildCount > 0 &&\n'
                     '         (children = sourceChildCount <= sizeof(inlineChildren)/sizeof(inlineChildren[0])\n'
                     '             ? inlineChildren : (XL6_IrNodeId*)xrtCalloc(sourceChildCount, sizeof(*children))) == NULL ) {'),
        (release, '    if (children != inlineChildren) xrtFree(children);\n    return id;'),
    )
    if any(body.count(old) != 1 for old, _ in replacements) or body.count(cancelled) > 1 or (
            body.count('xrtFree(children);') != 1 + body.count(cancelled)):
        raise ValueError('Raw IR child storage or cleanup changed; audit')
    for old, new in replacements:
        body = body.replace(old, new, 1)
    return body.replace(cancelled,
                        '    if(xlsFrontendCancelObserved()){\n'
                        '        if(children!=inlineChildren)xrtFree(children);\n'
                        '        *ok=0;return XL6_IR_NODE_INVALID;\n'
                        '    }', 1)


def derive(source: str, *, current=False) -> str:
    old = 'void xl6IrModuleFree(XL6_IrModule* module)'
    if source.count(old) != 1:
        raise ValueError('IR module lifetime seam changed; audit')
    source = source.replace(old, '#include "analysis/frontend_ir_owner.inc"\n' + old)
    for old, new in {
        '        xrtFree(module->nodes[i].text);': '        xlsIrOwnerFreeText(module,i,module->nodes[i].text);',
        '        xrtFree(module->nodes[i].literalData);': '        xlsIrOwnerFreeText(module,i,module->nodes[i].literalData);',
    }.items():
        if source.count(old) != 1:
            raise ValueError('IR node text ownership seam changed; audit')
        source = source.replace(old, new)
    if current:
        old='        xrtFree(module->nodes[i].compiledPackageLink);'
        if source.count(old)!=1:raise ValueError('IR package text ownership seam changed; audit')
        source=source.replace(old,'        xlsIrOwnerFreeText(module,i,module->nodes[i].compiledPackageLink);')
    start = source.index('void xl6IrModuleFree(')
    end = source.index('\n}\n', start)
    source = source[:end] + '\n    xlsIrOwnerReset(module);' + source[end:]
    start = source.index('static XL6_IrNodeId xl6IrBuildAstNode(')
    end = source.index('\nstatic XL6_IrTypeId xl6IrClassTypeByDeclaration(', start)
    body = source[start:end]
    changes = {
        'static XL6_IrNodeId xl6IrBuildAstNode(': 'static XL6_IrNodeId xlsIrBuildAstNodeOriginal(',
        '    if ( node->symbol != XL6_SYMBOL_ID_INVALID && module->symbolNodes[node->symbol] == XL6_IR_NODE_INVALID ) module->symbolNodes[node->symbol] = id;':
            '    xlsIrMemoInitial(module,node->symbol,id);',
        '            module->symbolNodes[binding->symbol] = id;':
            '            xlsIrMemoWrite(module,binding->symbol,id);',
        '            module->symbolNodes[binding->symbol] = children[0];':
            '            xlsIrMemoWrite(module,binding->symbol,children[0]);',
    }
    for old, new in changes.items():
        if body.count(old) != 1:
            raise ValueError('raw IR fragment seam changed; audit: ' + old)
        body = body.replace(old, new)
    old = 'xl6IrNodeGet(module, module->symbolNodes[source->semanticSymbolId])'
    if body.count(old) != 2:
        raise ValueError('raw IR symbol dependency reads changed; audit')
    body = body.replace(old, 'xlsIrMemoRead(module,source->semanticSymbolId)')
    if current:
        # All raw spans and diagnostics use the checked function placement.
        old = 'source->line'
        if body.count(old) != 11:
            raise ValueError('raw IR source line reads changed; audit')
        body = body.replace(old, 'xlsIrSourceLine(source)')
        if '    size_t sourceChildCount = source ? source->childCount : 0;' in body:
            body = _inline_raw_children(body)
    # The optional cancel check only reads the latched flag. Between direct
    # sibling calls the loop sets the child's parent and propagates failure.
    stable = '#define XLS_NATIVE_IR_STABLE_SIBLINGS 1\n' if _stable_sibling_dispatch(body, source) else ''
    return source[:start] + stable + '#include "analysis/frontend_ir_memo.inc"\n' + body + source[end:]
