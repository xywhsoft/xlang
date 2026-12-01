"""Preserve audited native pure-pass bodies; enumerate uncached function ranges.

The current IR cohort and all includes are pinned by native_current_ir_overlay.
Reference bodies are extracted before any enumeration change. Legacy C is not
adapted. Query/type/output/ownership boundaries require a fresh source audit
when this cohort changes; a raw memo identity alone is never a final-IR proof.
"""
from pathlib import Path
import hashlib
from check_native_bridge_catalog import function
from native_c_interop_profile import PINS as C_INTEROP_PINS
from native_final_c_interop_profile import CLEANUP_SCAN_PINS, CURRENCY_PINS, XGE_CALLBACK_PINS
import json

# The reviewed current retirement cohort,including its exact LF checkout.
# Other already-supported compiler cohorts keep their original pure passes.
COHORTS={
    (C_INTEROP_PINS['src/ir/xl6_ir.c'],C_INTEROP_PINS['src/ir/xl6_ir.h']),
    ('a5cb13b8ea19560a592717c5799c9a2e89ebb74fe331a6f5918d1ca46e8f7b53','2673e4889b4cd4cd68a49f0d87b9991a01959addc005136df4cd18e10997f2b4'),
    ('10ebdce6803d96609ea7aac51e9b395b0d04a15fb8190d39b8d285295c2975d4','1e77f92bffbd498d676077921a872444b934f78cf1b6f1a8ee33b33982ff40c0'),
}

CURRENT_PAIR=('efea885b3dbd41264f9104679d438d59666bd84ce0f0f00a7aa0381ed446e29a', '938d45bdace241c83d566b4e165f467b7b3b8f5802c09e4952538ac17923c62a')
CURRENT_CONTRACT_SHA256='4c5759ffbabc7b01ef0d49d3e27e81b5cce63f4c00a034c28d5e7d567b0c7f15'
PRODUCT_062_CONTRACT_SHA256='1a9281b76f173e01fb668bd816ee7b1ae3e6f8ac1198e33d71fc8dd29d0ec09e'
PROJECTION_PAIR=('317c2f29eecdc831c89ceff736262df42e576feba54fcb6829e40003348973b0','227a9ca6453f970a873c3c99649c103ed591c3916c24f53e1fc07c5735f1447e')
PROJECTION_CONTRACT_SHA256='6c0070c7c03edde822b763dc313609ce92964a9bf59d0f0f339cebf6335d8424'
OWNERSHIP_PAIR=('a9d5fe5e0cdc4fbcd76422633b6491d4be80891fabc9a7c59391c8c50cdf7205','0b30d4c791c379807a10f31cf5fae8415f778239f03386931a54ad7a6257b25b')
OWNERSHIP_CONTRACT_SHA256='128b1359947ddb3b2a8065e51095ec8ec6294c566d6ba58449fdc704f709b687'
XGE_PAIR=('f9de331a20302050512fa90598674ac1ab9562ad269a7693a6ce6ecdde1b6285',
          '1cd93ac1de368345ed7fe8b0f0d225b6e12876d2a9966ebbafa479b032c22434')
XGE_CONTRACT_SHA256='503807ac3496ea9e006f94e38fad5268c74aafe43954fb5d71bba217ccaf71a2'
XGE_CALLBACK_PAIR=(XGE_CALLBACK_PINS['src/ir/xl6_ir.c'], XGE_CALLBACK_PINS['src/ir/xl6_ir.h'])
XGE_CALLBACK_CONTRACT_SHA256='fb3a16189e15962d1e9b0965dceaa09a6e5632140e283e8cbe13216d1e486a47'
CLEANUP_SCAN_PAIR=(CLEANUP_SCAN_PINS['src/ir/xl6_ir.c'], CLEANUP_SCAN_PINS['src/ir/xl6_ir.h'])
CLEANUP_SCAN_CONTRACT_SHA256='9fe06924109a3710d6b5459438e8d5d80095705efd7cc57813af83ac0c2488a8'
CURRENCY_PAIR = (CURRENCY_PINS['src/ir/xl6_ir.c'], CURRENCY_PINS['src/ir/xl6_ir.h'])
CURRENCY_CONTRACT_SHA256 = 'cfe63ce246e0a713c768abce283588d1ae581b1e3058b819f72c85504ac39af2'


def current_pair(source_digest,header_digest):
    return (source_digest,header_digest) in (CURRENT_PAIR,PROJECTION_PAIR,OWNERSHIP_PAIR,XGE_PAIR,
                                            XGE_CALLBACK_PAIR,CLEANUP_SCAN_PAIR,CURRENCY_PAIR)


def current_contract(pins):
    return contract_digest(pins) in (CURRENT_CONTRACT_SHA256,PRODUCT_062_CONTRACT_SHA256,
        PROJECTION_CONTRACT_SHA256,OWNERSHIP_CONTRACT_SHA256,XGE_CONTRACT_SHA256,
        XGE_CALLBACK_CONTRACT_SHA256,CLEANUP_SCAN_CONTRACT_SHA256,CURRENCY_CONTRACT_SHA256)


def contract_digest(pins):
    return hashlib.sha256(json.dumps(pins,sort_keys=True,separators=(',',':')).encode()).hexdigest()


def derive(source: str, output: Path, source_digest: str, header_digest: str, *, frontend=None):
    current=current_pair(source_digest,header_digest)
    dependency_contract=None
    if current:
        from native_c_interop_profile import pins_for,profile
        if frontend is None or not current_contract(pins_for(frontend)):
            return source,dict(enabled=False,scope='Current pure phases require their complete reviewed dependency contract')
        profile(frontend)
        dependency_contract=contract_digest(pins_for(frontend))
    if not current and (source_digest,header_digest) not in COHORTS:
        return source,dict(enabled=False,scope='Unreviewed derived-phase compiler pair;retain original native pure passes')
    references=[];bodies={}
    for name,renamed,phase,loops in (
        ('xl6IrBuildOperatorErrorAbis','xlsIrBuildOperatorAbisOriginal','OPERATOR',1),
        ('xl6IrBuildIndexWriteAbis','xlsIrBuildIndexWriteAbisOriginal','INDEX',2),
    ):
        original=function(source,name);body=original
        signature='static int '+name+'(XL6_IrModule* module)'
        if body.count(signature)!=1:raise ValueError('native pure-pass declaration changed: '+name)
        loop='for ( i = 0; i < module->nodeCount; ++i )'
        if body.count(loop)!=loops:raise ValueError('native pure-pass enumeration changed: '+name)
        references.append(body.replace(signature,'static int xlsDerivedReference'+phase+'(XL6_IrModule* module)',1))
        body=body.replace(signature,'static int '+renamed+'(XL6_IrModule* module)',1)
        body=body.replace(loop,'for ( i = xlsIrDerivedNext(module,XLS_IR_DERIVED_'+phase+',0); i < module->nodeCount && (XLS_IR_DERIVED_BODY_HIT(XLS_IR_DERIVED_'+phase+'),1); i = xlsIrDerivedNext(module,XLS_IR_DERIVED_'+phase+',i+1) )')
        source=source.replace(original,body,1);bodies[name]=hashlib.sha256(original.encode()).hexdigest()
    foreign=source_digest==C_INTEROP_PINS['src/ir/xl6_ir.c'] or current
    point=('    if ( xlsFrontendCancelPoint(XLS_CANCEL_IR_PHASE,1) || !xl6IrBuildForeignClassBases(module) )' if foreign else
           '    if ( xlsFrontendCancelPoint(XLS_CANCEL_IR_PHASE,1) || !xl6IrInternAsyncInvocationTypes(module, root, root) )')
    if source.count(point)!=1:raise ValueError('native complete raw-module fence changed')
    source=source.replace(point,'    xlsIrDerivedActivate(module);\n'+point,1)
    point='''        if ( node->type == XL6_IR_TYPE_INVALID ) node->type = signature;
        if ( node->storageType == XL6_IR_TYPE_INVALID ) node->storageType = signature;'''
    named=function(source,'xl6IrBuildNamedCallableAbis')
    references.append(named.replace('static int xl6IrBuildNamedCallableAbis(', 'static int xlsDerivedReferenceNAMED(',1))
    bodies['xl6IrBuildNamedCallableAbis']=hashlib.sha256(named.encode()).hexdigest()
    if source.count(point)!=1:raise ValueError('native named-callable type writes changed')
    source=source.replace(point,'''        int xlsDerivedInputChanged=node->type==XL6_IR_TYPE_INVALID || node->storageType==XL6_IR_TYPE_INVALID;
'''+point+'''
        if(xlsDerivedInputChanged)xlsIrDerivedInputPatch(module,i);''',1)
    reference=output/'frontend/ir_derived_reference.inc'
    reference.parent.mkdir(parents=True,exist_ok=True)
    reference.write_text('\n'.join(references),encoding='utf8',newline='\n')
    source='#define XLS_NATIVE_IR_DERIVED_PHASES 1\n#ifndef XLS_IR_DERIVED_BODY_HIT\n#define XLS_IR_DERIVED_BODY_HIT(phase) ((void)0)\n#endif\n'+source
    return source,dict(enabled=True,dependencyContractSha256=dependency_contract,sourceSha256=source_digest,headerSha256=header_digest,originalBodies=bodies,reference=str(reference),referenceSha256=hashlib.sha256(reference.read_bytes()).hexdigest(),
        scope='Pure operator/index ABI outputs only;immutable per-function assets;exact type/runtime/union context and actual raw cleanliness;original bodies on misses;full original verifier retained')
