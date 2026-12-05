from native_final_c_interop_profile import COHORT as FINAL_COHORT, PINS as FINAL_PINS, CURRENT_PINS, PROJECTION_PINS, OWNERSHIP_PINS, XGE_LAYOUTS, projection_family, xge_family
from native_c_interop_profile import pins_for as final_active_pins
"""Audited current IR components; normal builds require the corrected phase cohort."""
from pathlib import Path
import hashlib
import re
from native_index_overlay import profile as index_profile
from native_ir_memo_overlay import derive as raw_memo
from native_current_retirement_profile import PINS as RETIREMENT_PINS,IR_DIGESTS as RETIREMENT_IR_DIGESTS
from native_current_unified_profile import updated_pins
from native_current_ir_profile import PINS as IR_DEPENDENCIES,PROFILES as IR_PROFILES
from native_c_interop_profile import COHORT as C_INTEROP_COHORT, PINS as C_INTEROP_PINS, selected as c_interop_selected

PINS={
    'src/ir/xl6_ir.c':'fb1c73cb62d95540fac8f524b74b518f928e1668f531c87f7cd37f31e3f0353e',
    'src/ir/xl6_ir.h':'f06775de0768d65c1b96d88fcc79abc4a800dddb088d3b36b165a2471ef99651',
    'src/ir/xl6_ir_class_identity.c':'78c3c7d0baec527c30a6dcf3c3d76f90c2c5485354c6df084cf4be2cf679eb7d',
    'src/type/xl6_type_model.c':'3f70de039edcef2d6d6345457e388d015610cb5dd0acde360e4e45df94db5f8a',
    'src/type/xl6_type_id.h':'662ae3b34d48ef626c5973db765d7d6007475692aa2448d82245ee74a9ffbde7',
}
# Shared bounds correction ee9a87a73; frozen ABI cohort remains independently
# pinned above. The phase target compiles this exact original source as oracle.
PHASE_IR_SHA256='e1ea31c336278b6729369e9f6a1bb4d86a4e945018a88f8c672c0a643e089628'
# Git archive's configured checkout conversion produces this exact CRLF copy.
# Both constants name the same committed correction; arbitrary normalization
# must not admit otherwise unknown source contents.
PHASE_IR_DIGESTS=(PHASE_IR_SHA256,'5c7a46e13b8f774c0fd27c3d66fc9c064aafc73b20386d2e9a448e9df7d78e6a',C_INTEROP_PINS['src/ir/xl6_ir.c'])+RETIREMENT_IR_DIGESTS+tuple(
    pins['src/ir/xl6_ir.c'] for pins in (FINAL_PINS,CURRENT_PINS,PROJECTION_PINS,OWNERSHIP_PINS,*XGE_LAYOUTS))


def share_async_declaration_walk(source):
    from check_native_bridge_catalog import function
    name='xl6IrInternAsyncInvocationTypes'
    body=function(source,name)
    digest=hashlib.sha256(body.encode()).hexdigest()
    if digest!='bddc4e6fb0943efa588b316399ae20f62589dc6d64977dfb13d524972bdc1856':
        return source,dict(enabled=False,sourceSha256=digest)
    visit=body.replace(name,'xlsIrVisitAsyncInvocationTypes')
    visit=visit.replace('const XL6_AstNode* source)', 'const XL6_AstNode* source, int* found)')
    visit=visit.replace('    if (source->kind == XL6_AST_ASYNC_FUNC &&',
                        '    if (source->kind == XL6_AST_ASYNC_FUNC) *found = 1;\n'
                        '    if (source->kind == XL6_AST_ASYNC_FUNC &&')
    visit=visit.replace('root, source->children[i])', 'root, source->children[i], found)')
    return source.replace(body,visit+'\n#include "analysis/frontend_ir_async.inc"',1),dict(enabled=True,sourceSha256=digest)


def defer_name_capture_verification(source: str) -> str:
    """Inspect the callable ancestors only for a mismatched name binding."""
    old = """            const XL6_IrType* storageType =
                xl6IrTypeGet(&module->types, node->storageType);
            const XL6_IrType* sourceType=declaration ? xl6IrTypeGet(&module->types,declaration->storageType) : NULL;
            XL6_IrNodeId currentCallable=xl6IrCleanupEnclosingCallable(module,(XL6_IrNodeId)(i+1));
            const XL6_IrNode* callable=xl6IrNodeGet(module,currentCallable);
            int copiedCapture=xl6IrTypeIsCOwned(sourceType) && storageType && callable &&
                callable->sourceKind==XL6_AST_ANON_FUNC &&
                currentCallable!=xl6IrCleanupEnclosingCallable(module,(XL6_IrNodeId)(declaration-module->nodes+1)) &&
                storageType->cAbi==(sourceType->cAbi==XL6_IR_C_ABI_C_STRING ? XL6_IR_C_ABI_MANAGED_STRING : XL6_IR_C_ABI_MANAGED_BYTES);
            if ( declaration != NULL && declaration->storageType != XL6_IR_TYPE_INVALID &&
                  node->storageType != declaration->storageType && !copiedCapture ) {
"""
    new = """            int storageMismatch = declaration != NULL && declaration->storageType != XL6_IR_TYPE_INVALID &&
                node->storageType != declaration->storageType;
            const XL6_IrType* storageType = storageMismatch || node->type != node->storageType
                ? xl6IrTypeGet(&module->types, node->storageType) : NULL;
            if ( storageMismatch ) {
                const XL6_IrType* sourceType = xl6IrTypeGet(&module->types, declaration->storageType);
                XL6_IrNodeId currentCallable = xl6IrTypeIsCOwned(sourceType) && storageType
                    ? xl6IrCleanupEnclosingCallable(module, (XL6_IrNodeId)(i + 1)) : XL6_IR_NODE_INVALID;
                const XL6_IrNode* callable = xl6IrNodeGet(module, currentCallable);
                if ( !callable || callable->sourceKind != XL6_AST_ANON_FUNC ||
                     currentCallable == xl6IrCleanupEnclosingCallable(module, (XL6_IrNodeId)(declaration - module->nodes + 1)) ||
                     storageType->cAbi != (sourceType->cAbi == XL6_IR_C_ABI_C_STRING
                         ? XL6_IR_C_ABI_MANAGED_STRING : XL6_IR_C_ABI_MANAGED_BYTES) ) {
"""
    diagnostic = '                return xl6IrDiag(diags, node,\n                                 "typed XLIR name reference does not match its canonical binding storage ABI");\n            }\n'
    for cleanup in ('', '                xrtFree(incoming);\n'):
        tail = cleanup + diagnostic
        if source.count(old + tail) == 1:
            inside = ''.join('    ' + line for line in tail.splitlines(keepends=True))
            return source.replace(old + tail, new + inside + '            }\n', 1)
    raise ValueError('IR name binding verification changed; audit the capture exception')


def fold_frontend_abi_literals(source: str, header: str) -> tuple[str, dict[str, str]]:
    """Evaluate fixed inputs to the audited native ABI identity function."""
    from check_native_bridge_catalog import function

    expected = 'ae843f553ba8e4feda829a829c05fa5f524abafa2fc75946293f3abea012aca0'
    if hashlib.sha256(header.encode('utf8')).hexdigest() != expected:
        raise ValueError('Frontend ABI identity function changed; audit literal folding')
    identities = {}

    def substitute(match):
        spelling = match[1]
        value = 14695981039346656037
        for byte in spelling.encode('ascii'):
            value = ((value ^ byte) * 1099511628211) & ((1 << 64) - 1)
        literal = f'0x{value or 1:016x}'
        identities[spelling] = literal
        return f'UINT64_C({literal}) /* {spelling} */'

    for name in ('xl6IrIntegerTargetFromFrontend', 'xl6IrCAbiFromFrontend'):
        body = function(source, name)
        updated, count = re.subn(r'xl6TypeAbiIdText\("([A-Za-z0-9_.]+)"\)', substitute, body)
        if not count:
            raise ValueError('Frontend ABI classifier has no audited literals: ' + name)
        source = source.replace(body, updated, 1)
    return source, identities


def derive(frontend:Path,output:Path,*,phases=False,ir_source=None):
    audited=index_profile(frontend)
    ast=frontend/'src/ast/xl6_ast.h'
    expected_ast=(final_active_pins(frontend)['src/ast/xl6_ast.h'] if c_interop_selected(frontend)
                  else '5ebb5cc003e51d954d02ad229307406a4990142d7813f755e0df3bbc9838fbb1')
    if audited[str(ast)]!=expected_ast:
        raise ValueError('current IR unit requires its current AST/parser/type/XRT cohort')
    selected_pins={**PINS,**RETIREMENT_PINS} if hashlib.sha256((frontend/'src/ir/xl6_ir.c').read_bytes()).hexdigest() in RETIREMENT_IR_DIGESTS else PINS
    selected_pins=updated_pins(frontend,selected_pins)
    for rel,digest in selected_pins.items():
        p=frontend/rel
        if rel=='src/ir/xl6_ir.c' and p.is_file() and hashlib.sha256(p.read_bytes()).hexdigest() in PHASE_IR_DIGESTS:digest=hashlib.sha256(p.read_bytes()).hexdigest()
        if not p.is_file() or hashlib.sha256(p.read_bytes()).hexdigest()!=digest:
            raise ValueError('current IR asset changed; audit representation and phase contracts: '+rel)
        audited[str(p)]=digest
    profiles=dict(IR_PROFILES)
    if c_interop_selected(frontend):
        from native_final_c_interop_profile import selected as is_final
        profiles[FINAL_COHORT if is_final(frontend) else C_INTEROP_COHORT]=updated_pins(frontend,profiles[C_INTEROP_COHORT])
    dependency_cohort=next((name for name,values in profiles.items()
        if all((frontend/rel).is_file() and hashlib.sha256((frontend/rel).read_bytes()).hexdigest()==digest for rel,digest in values.items())),None)
    if dependency_cohort is None:raise ValueError('current IR include cohort changed or mixed; audit phase contracts')
    for rel,digest in profiles[dependency_cohort].items():
        p=frontend/rel
        if not p.is_file() or hashlib.sha256(p.read_bytes()).hexdigest()!=digest:
            raise ValueError('current IR included dependency changed; audit phase contracts: '+rel)
        audited[str(p)]=digest
    profile_source=Path(__file__).with_name('native_current_ir_profile.py')
    audited[str(profile_source)]=hashlib.sha256(profile_source.read_bytes()).hexdigest()
    original=frontend/'src/ir/xl6_ir.c'
    active=final_active_pins(frontend)
    selected=original
    if phases:
        if ir_source is None and audited[str(original)] not in PHASE_IR_DIGESTS:raise ValueError('current phase qualification requires the audited shared C-vararg bounds correction')
        selected=Path(ir_source).resolve(strict=True) if ir_source is not None else original
        selected_digest=hashlib.sha256(selected.read_bytes()).hexdigest()
        if selected_digest not in PHASE_IR_DIGESTS:raise ValueError('corrected current IR source changed; audit phase and ownership contracts')
        audited[str(selected)]=selected_digest
    elif ir_source is not None:raise ValueError('IR source override is private to phase qualification')
    source=selected.read_text(encoding='utf8')
    if phases:
        from native_ir_scan_overlay import derive as scans
        from native_cancellation_overlay import ir_cancellation
        from native_initializer_overlay import derive as initializers
        from native_ir_derived_overlay import derive as derived
        source,seams=scans(source,current=True)
        from native_final_c_interop_profile import selected as final_selected
        source=ir_cancellation(source,current=True,foreign=c_interop_selected(frontend),
                               final=final_selected(frontend),data_snapshots=xge_family(active))
        source=initializers(source)
        source,derived_overlay=derived(source,output,hashlib.sha256(selected.read_bytes()).hexdigest(),audited[str(frontend/'src/ir/xl6_ir.h')],frontend=frontend)
        for name in ('native_ir_derived_overlay.py','check_native_bridge_catalog.py'):
            dependency=Path(__file__).with_name(name)
            audited[str(dependency)]=hashlib.sha256(dependency.read_bytes()).hexdigest()
    source=raw_memo(source,current=True)
    if projection_family(active):
        source='#define XLS_NATIVE_IR_RECORD_PROJECTION 1\n'+source
    if active is OWNERSHIP_PINS or xge_family(active):
        source='#define XLS_NATIVE_IR_OWNED_OUTPUT 1\n'+source
    if xge_family(active):
        source='#define XLS_NATIVE_IR_DATA_SNAPSHOTS 1\n'+source
    parameter_overlay=None
    classifier_overlay=None
    topology_overlay=None
    initializer_order=None
    if phases:
        from native_ir_parameter_overlay import derive as parameters
        source,parameter_overlay=parameters(source,frontend,hashlib.sha256(selected.read_bytes()).hexdigest(),audited[str(frontend/'src/ir/xl6_ir.h')])
        dependency=Path(__file__).with_name('native_ir_parameter_overlay.py')
        audited[str(dependency)]=hashlib.sha256(dependency.read_bytes()).hexdigest()
        from native_ir_classifier_overlay import derive as classifiers
        source,classifier_overlay=classifiers(source,frontend,hashlib.sha256(selected.read_bytes()).hexdigest(),audited[str(frontend/'src/ir/xl6_ir.h')])
        dependency=Path(__file__).with_name('native_ir_classifier_overlay.py')
        audited[str(dependency)]=hashlib.sha256(dependency.read_bytes()).hexdigest()
        from native_ir_topology_overlay import derive as topology
        source,topology_overlay=topology(source,frontend,hashlib.sha256(selected.read_bytes()).hexdigest(),audited[str(frontend/'src/ir/xl6_ir.h')])
        dependency=Path(__file__).with_name('native_ir_topology_overlay.py')
        audited[str(dependency)]=hashlib.sha256(dependency.read_bytes()).hexdigest()
        from native_initializer_overlay import derive_ordered_verification
        source,initializer_order=derive_ordered_verification(
            source,frontend,hashlib.sha256(selected.read_bytes()).hexdigest(),audited[str(frontend/'src/ir/xl6_ir.h')])
        dependency=Path(__file__).with_name('native_initializer_overlay.py')
        audited[str(dependency)]=hashlib.sha256(dependency.read_bytes()).hexdigest()
    from native_ir_exit_profile import qualify as qualify_exits
    exit_production=qualify_exits(frontend) if phases else dict(enabled=False,reason='Unaudited production phase target')
    if exit_production['enabled']:source='#define XLS_NATIVE_IR_EXIT_PRODUCTION 1\n'+source
    dependency=Path(__file__).with_name('native_ir_exit_profile.py')
    audited[str(dependency)]=hashlib.sha256(dependency.read_bytes()).hexdigest()
    dependency=Path(__file__).with_name('native_ir_type_resource.py')
    audited[str(dependency)]=hashlib.sha256(dependency.read_bytes()).hexdigest()
    compiled=output/'frontend/xl6_ir.c';compiled.parent.mkdir(parents=True,exist_ok=True)
    from native_ir_exit_range import derive as derive_exit_range
    source,exit_range=derive_exit_range(source,frontend,output)
    if exit_range.get('functionProjectionSource'):
        audited[exit_range['functionProjectionSource']]=exit_range['functionProjectionSourceSha256']
    dependency=Path(__file__).with_name('native_ir_exit_range.py')
    audited[str(dependency)]=hashlib.sha256(dependency.read_bytes()).hexdigest()
    from native_ir_pipeline_overlay import derive as derive_pipeline
    if phases:source,pipeline=derive_pipeline(source,frontend,output)
    else:
        source+='\n#include "analysis/frontend_ir_pipeline.inc"\n'
        pipeline=dict(enabled=False,reason='Complete native phase producer required')
    async_walk=dict(enabled=False)
    if phases:source,async_walk=share_async_declaration_walk(source)
    dependency=Path(__file__).with_name('native_ir_pipeline_overlay.py')
    audited[str(dependency)]=hashlib.sha256(dependency.read_bytes()).hexdigest()
    dependency=Path(__file__).with_name('native_ir_pipeline_nodes.py')
    audited[str(dependency)]=hashlib.sha256(dependency.read_bytes()).hexdigest()
    for name in ('native_ir_call_cache_overlay.py','ir_node_graph_schema.py','native_ir_name_cache_overlay.py','native_field_bindings_overlay.py','native_ir_handle_group_overlay.py'):
        dependency=Path(__file__).with_name(name)
        audited[str(dependency)]=hashlib.sha256(dependency.read_bytes()).hexdigest()
    dependency=Path(__file__).resolve().parent.parent/'src/analysis/frontend_field_ir.inc'
    audited[str(dependency)]=hashlib.sha256(dependency.read_bytes()).hexdigest()
    dependency=dependency.with_name('frontend_ir_type_resource.inc')
    audited[str(dependency)]=hashlib.sha256(dependency.read_bytes()).hexdigest()
    if async_walk['enabled']:
        dependency=dependency.with_name('frontend_ir_async.inc')
        audited[str(dependency)]=hashlib.sha256(dependency.read_bytes()).hexdigest()
    build_candidates=dict(enabled=False)
    if phases:
        from native_ir_scan_overlay import derive_build_candidates
        source,build_candidates=derive_build_candidates(
            source,hashlib.sha256(selected.read_bytes()).hexdigest(),
            audited[str(frontend/'src/ir/xl6_ir.h')],derived_overlay.get('dependencyContractSha256'))
        if build_candidates['enabled']:
            dependency=dependency.with_name('frontend_ir_build_candidates.inc')
            audited[str(dependency)]=hashlib.sha256(dependency.read_bytes()).hexdigest()
        if topology_overlay.get('reusedTreeProof'):
            from native_ir_topology_overlay import reuse_generator_close_points
            source=reuse_generator_close_points(source)
            topology_overlay['reusedGeneratorClosePoints']=True
    if 'int copiedCapture=xl6IrTypeIsCOwned(sourceType)' in source:
        source=defer_name_capture_verification(source)
    if classifier_overlay and classifier_overlay['enabled']:
        from native_ir_classifier_overlay import reuse_conversion_classification, verify_default_loop_abi
        source=verify_default_loop_abi(source)
        classifier_overlay['defaultLoopVerification']=True
        source,classifier_overlay['reusedConversionClassification']=reuse_conversion_classification(source)
    source,frontend_abi_literals=fold_frontend_abi_literals(source,(frontend/'src/type/xl6_type_id.h').read_text(encoding='utf8'))
    compiled.write_text(source,encoding='utf8',newline='\n')
    return selected,compiled,dict(source=str(selected),sourceSha256=hashlib.sha256(selected.read_bytes()).hexdigest(),
        baseFrontendSource=str(original),baseFrontendSourceSha256=audited[str(original)],
        compiledSource=str(compiled),compiledSha256=hashlib.sha256(compiled.read_bytes()).hexdigest(),
        auditedDependencies=audited,phaseQualification=phases,
        irDependencyCohort=dependency_cohort,
        derivedPhases=derived_overlay if phases else None,
        exitProduction=exit_production,
        exitRangeProduction=exit_range,
        nativePipeline=pipeline,
        asyncInvocationTraversal=async_walk,
        frontendAbiLiterals=frontend_abi_literals,
        parameterMasks=parameter_overlay,
        classifierAdmission=classifier_overlay,
        topologyObserver=topology_overlay,
        initializerOrder=initializer_order,
        buildCandidates=build_candidates,
        auditedScanSeams=seams if phases else 0,
        originalAncestorContainmentPreserved=phases,
        scope=('private current complete module phases/scans/initializer/cancellation qualification; original bounded ancestor containment retained'
               if phases else 'private current raw memo/owner units; original module passes/verifier; old scan/initializer/cancellation overlays are not admitted'))
