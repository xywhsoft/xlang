"""Exact final-Core ABI family with independently pinned source revisions."""
from pathlib import Path
import hashlib
import json
import sys

RECORD = json.loads(Path(__file__).with_name('native_final_c_interop_pins.json').read_text())
COHORT = RECORD['cohort']
PINS = RECORD['pins']
COMPLETION_PINS = {**PINS, 'src/sem/xl6_sem.c': '4ac3e20d91dbf0a5fc994d24d6c1fdb1e2e7b777d01b5bfd793f6b24cacf175d'}
CURRENT_RECORD_PATH = Path(__file__).with_name('native_current_core_pins_20261108.json')
CURRENT_RECORD = json.loads(CURRENT_RECORD_PATH.read_text(encoding='utf-8'))
CURRENT_RECORD_SHA256 = hashlib.sha256(CURRENT_RECORD_PATH.read_bytes()).hexdigest()
CURRENT_PINS = CURRENT_RECORD['pins']
PRODUCT_RECORD_PATH = Path(__file__).with_name('native_current_core_product_062_pins.json')
PRODUCT_RECORD = json.loads(PRODUCT_RECORD_PATH.read_text(encoding='utf-8'))
PRODUCT_RECORD_SHA256 = hashlib.sha256(PRODUCT_RECORD_PATH.read_bytes()).hexdigest()
PRODUCT_PINS = PRODUCT_RECORD['pins']
PROJECTION_RECORD_PATH = Path(__file__).with_name('native_current_projection_pins_20261111.json')
PROJECTION_RECORD = json.loads(PROJECTION_RECORD_PATH.read_text(encoding='utf-8'))
PROJECTION_PINS = PROJECTION_RECORD['pins']
PROJECTION_RECORD_SHA256 = hashlib.sha256(PROJECTION_RECORD_PATH.read_bytes()).hexdigest()
OWNERSHIP_RECORD_PATH = Path(__file__).with_name('native_current_ownership_pins_20261116.json')
OWNERSHIP_RECORD = json.loads(OWNERSHIP_RECORD_PATH.read_text(encoding='utf-8'))
OWNERSHIP_PINS = OWNERSHIP_RECORD['pins']
OWNERSHIP_RECORD_SHA256 = hashlib.sha256(OWNERSHIP_RECORD_PATH.read_bytes()).hexdigest()
XGE_RECORD_PATH = Path(__file__).with_name('native_current_xge_pins_20261121.json')
XGE_RECORD = json.loads(XGE_RECORD_PATH.read_text(encoding='utf-8'))
XGE_RECORD_SHA256 = hashlib.sha256(XGE_RECORD_PATH.read_bytes()).hexdigest()
XGE_REVISION = XGE_RECORD['sourceRevision']
XGE_PINS = {**OWNERSHIP_PINS, **XGE_RECORD['pins']}
XGE_CALLBACK_RECORD_PATH = Path(__file__).with_name('native_current_xge_pins_20261125.json')
XGE_CALLBACK_RECORD = json.loads(XGE_CALLBACK_RECORD_PATH.read_text(encoding='utf-8'))
XGE_CALLBACK_RECORD_SHA256 = hashlib.sha256(XGE_CALLBACK_RECORD_PATH.read_bytes()).hexdigest()
XGE_CALLBACK_REVISION = XGE_CALLBACK_RECORD['sourceRevision']
XGE_CALLBACK_PINS = {**XGE_PINS, **XGE_CALLBACK_RECORD['pins']}
CLEANUP_SCAN_RECORD_PATH = Path(__file__).with_name('native_current_cleanup_scan_pins_20261125.json')
CLEANUP_SCAN_RECORD_BYTES = CLEANUP_SCAN_RECORD_PATH.read_bytes()
CLEANUP_SCAN_RECORD = json.loads(CLEANUP_SCAN_RECORD_BYTES)
CLEANUP_SCAN_REVISION = CLEANUP_SCAN_RECORD['sourceRevision']
CLEANUP_SCAN_PINS = {**XGE_CALLBACK_PINS, **CLEANUP_SCAN_RECORD['pins']}
CURRENCY_RECORD_PATH = Path(__file__).with_name('native_current_currency_pins_20261202.json')
CURRENCY_RECORD_BYTES = CURRENCY_RECORD_PATH.read_bytes()
CURRENCY_RECORD = json.loads(CURRENCY_RECORD_BYTES)
CURRENCY_REVISION = CURRENCY_RECORD['sourceRevision']
CURRENCY_PINS = {**CLEANUP_SCAN_PINS, **CURRENCY_RECORD['pins']}
CURRENCY_ALIAS_DIAGNOSTIC_PINS = {**CURRENCY_PINS,
    'src/sem/xl6_sem.c': '662c440b09f2a78e7834b1de2f11cbd9608eaf1bda900d5541c3720cac9439a7'}
CURRENCY_LAYOUTS = (CURRENCY_PINS, CURRENCY_ALIAS_DIAGNOSTIC_PINS)
XGE_LAYOUTS = (XGE_PINS, XGE_CALLBACK_PINS, CLEANUP_SCAN_PINS, *CURRENCY_LAYOUTS)
_xge_parent = OWNERSHIP_RECORD_PATH.read_bytes().replace(b'\r\n',b'\n')
if XGE_RECORD['parentRecordSha256'] != hashlib.sha256(_xge_parent).hexdigest():
    raise ValueError('XGE frontend delta has a different audited parent')
_callback_parent = XGE_RECORD_PATH.read_bytes().replace(b'\r\n',b'\n')
if (XGE_CALLBACK_RECORD['parentRecordSha256'] != hashlib.sha256(_callback_parent).hexdigest() or
    set(XGE_CALLBACK_PINS) != set(XGE_PINS) or
    any(XGE_CALLBACK_RECORD[name] != XGE_RECORD[name] for name in ('productVersion','xrtRevision')) or
    any(XGE_CALLBACK_PINS[name] != XGE_PINS[name] for name in ('src/ast/xl6_ast.h','src/ir/xl6_ir.h','lib/xrt/xrt.h'))):
    raise ValueError('XGE callback frontend changes its reviewed SDK/AST/IR layout')
if (CLEANUP_SCAN_RECORD['parentRecordSha256'] != hashlib.sha256(
        XGE_CALLBACK_RECORD_PATH.read_bytes().replace(b'\r\n',b'\n')).hexdigest() or
        set(CLEANUP_SCAN_RECORD['pins']) != {'src/ir/xl6_ir.c'}):
    raise ValueError('Cleanup scan changes more than the reviewed IR unit')
_currency_parent = CLEANUP_SCAN_RECORD_BYTES.replace(b'\r\n', b'\n')
if (CURRENCY_RECORD['format'] != 'xlang-lsp-frontend-delta-1' or
    CURRENCY_RECORD['parentRecordSha256'] != hashlib.sha256(_currency_parent).hexdigest() or
    set(CURRENCY_PINS) - set(CLEANUP_SCAN_PINS) != set(CURRENCY_RECORD['addedPaths']) or
    CURRENCY_RECORD['productVersion'] != XGE_RECORD['productVersion']):
    raise ValueError('Currency frontend delta changes its reviewed parent or source family')
LAYOUT_PROFILES = (CURRENT_PINS, PRODUCT_PINS, PROJECTION_PINS, OWNERSHIP_PINS, *XGE_LAYOUTS)
_ownership_parent_lf = PROJECTION_RECORD_PATH.read_bytes().replace(b'\r\n',b'\n')
if (OWNERSHIP_RECORD['parentRecordSha256'] not in {hashlib.sha256(data).hexdigest() for data in (_ownership_parent_lf,_ownership_parent_lf.replace(b'\n',b'\r\n'))} or
    set(OWNERSHIP_PINS) != set(PROJECTION_PINS) | set(OWNERSHIP_RECORD['addedPaths']) or
    sorted(name for name in PROJECTION_PINS if OWNERSHIP_PINS[name] != PROJECTION_PINS[name]) != OWNERSHIP_RECORD['changedPaths'] or
    any(OWNERSHIP_PINS[name] != PROJECTION_PINS[name] for name in ('src/ast/xl6_ast.h','lib/xrt/xrt.h'))):
    raise ValueError('ownership frontend changes its reviewed source/AST/XRT family')
_projection_parent_lf = PRODUCT_RECORD_PATH.read_bytes().replace(b'\r\n',b'\n')
if (PROJECTION_RECORD['parentRecordSha256'] not in {hashlib.sha256(data).hexdigest() for data in (_projection_parent_lf,_projection_parent_lf.replace(b'\n',b'\r\n'))} or
    set(PROJECTION_PINS) != set(PRODUCT_PINS) | {'src/sem/xl6_sem_foreign_projection_compat.c','src/ir/xl6_ir_foreign_projection_compat.c'}):
    raise ValueError('projected-record frontend changes its reviewed source family')
_parent_lf = CURRENT_RECORD_PATH.read_bytes().replace(b'\r\n',b'\n')
_parent_hashes = {hashlib.sha256(data).hexdigest() for data in
                  (_parent_lf,_parent_lf.replace(b'\n',b'\r\n'))}
if (PRODUCT_RECORD['parentRecordSha256'] not in _parent_hashes or
    PRODUCT_RECORD['sourceRevision'] != CURRENT_RECORD['sourceRevision'] or
    PRODUCT_RECORD['sourcePaths'] != CURRENT_RECORD['sourcePaths'] or
    set(PRODUCT_PINS) != set(CURRENT_PINS) or
    [name for name in CURRENT_PINS if PRODUCT_PINS[name] != CURRENT_PINS[name]] != ['release/include/xl_version.h']):
    raise ValueError('product-only frontend revision changes its source/ABI family')


def sha(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def _recover_current(data, name, pins=None):
    # Share the existing exact-digest EOL recovery. No new content repair rule.
    from native_frontend_inputs import recover
    return recover(data, name, CURRENT_PINS if pins is None else pins)


def _current_runtime(frontend):
    path=frontend/'lib/xrt/xrt.h'
    if not path.is_file():return False
    data=path.read_bytes();digest=hashlib.sha256(data).hexdigest()
    if digest==PINS['lib/xrt/xrt.h']:return False
    if digest==CURRENT_PINS['lib/xrt/xrt.h']:return True
    return _recover_current(data,'lib/xrt/xrt.h') is not None


def pins_for(frontend):
    header=source_path(frontend,'src/ir/xl6_ir.h')
    if _matches(header,'src/ir/xl6_ir.h',CURRENCY_PINS):
        if _matches(frontend/'src/sem/xl6_sem.c','src/sem/xl6_sem.c',CURRENCY_ALIAS_DIAGNOSTIC_PINS):
            return CURRENCY_ALIAS_DIAGNOSTIC_PINS
        return CURRENCY_PINS
    if _matches(header,'src/ir/xl6_ir.h',XGE_PINS):
        for pins in (CLEANUP_SCAN_PINS, XGE_CALLBACK_PINS):
            if _matches(frontend/'src/ir/xl6_ir.c','src/ir/xl6_ir.c',pins):
                return pins
        return XGE_PINS
    if header.is_file() and _recover_current(header.read_bytes(),'src/ir/xl6_ir.h',OWNERSHIP_PINS) is not None:
        return OWNERSHIP_PINS
    if header.is_file() and _recover_current(header.read_bytes(),'src/ir/xl6_ir.h',PROJECTION_PINS) is not None:
        return PROJECTION_PINS
    if _current_runtime(frontend):
        path=source_path(frontend,'release/include/xl_version.h')
        if path.is_file() and _recover_current(path.read_bytes(),'release/include/xl_version.h',PRODUCT_PINS) is not None:
            return PRODUCT_PINS
        return CURRENT_PINS
    path=frontend/'src/sem/xl6_sem.c'
    return COMPLETION_PINS if path.is_file() and sha(path)==COMPLETION_PINS['src/sem/xl6_sem.c'] else PINS


def completion_facts(frontend):
    return pins_for(frontend) is not PINS


def source_revision(frontend):
    pins=pins_for(frontend)
    if currency_family(pins):return CURRENCY_REVISION
    if pins is CLEANUP_SCAN_PINS:return CLEANUP_SCAN_REVISION
    if pins is XGE_CALLBACK_PINS:return XGE_CALLBACK_REVISION
    if pins is XGE_PINS:return XGE_REVISION
    if pins is OWNERSHIP_PINS:return OWNERSHIP_RECORD['sourceRevision']
    if pins is PROJECTION_PINS:return PROJECTION_RECORD['sourceRevision']
    return CURRENT_RECORD['sourceRevision'] if pins is CURRENT_PINS or pins is PRODUCT_PINS else 'final-completion-facts-20261108' if pins is COMPLETION_PINS else 'final-core-r2-20261105'


def _matches(path,name,pins):
    return path.is_file() and _recover_current(path.read_bytes(),name,pins) is not None


def selected(frontend):
    if _matches(frontend/'src/ast/xl6_ast.h','src/ast/xl6_ast.h',CURRENCY_PINS):
        return _matches(frontend/'lib/xrt/xrt.h','lib/xrt/xrt.h',CURRENCY_PINS)
    if _matches(frontend/'src/ast/xl6_ast.h','src/ast/xl6_ast.h',XGE_PINS):
        return _matches(frontend/'lib/xrt/xrt.h','lib/xrt/xrt.h',XGE_PINS)
    if _current_runtime(frontend):
        path=frontend/'src/ast/xl6_ast.h'
        return path.is_file() and _recover_current(path.read_bytes(),'src/ast/xl6_ast.h') is not None
    return all((frontend/name).is_file() and sha(frontend/name)==PINS[name]
               for name in ('src/ast/xl6_ast.h','lib/xrt/xrt.h'))


def source_path(frontend, name, pins=None):
    direct=frontend/name
    if direct.is_file():return direct
    if xge_family(pins) and name.startswith('release/include/'):
        platform='win_x64' if sys.platform=='win32' else 'linux_x64'
        deployed=frontend/name.replace('release/include/',f'release/{platform}/include/',1)
        if deployed.is_file():return deployed
    return frontend/PROJECTION_RECORD['sourcePaths'].get(name,CURRENT_RECORD['sourcePaths'].get(name,name))


def xge_family(pins):
    return any(pins is known for known in XGE_LAYOUTS)

def currency_family(pins):
    return any(pins is known for known in CURRENCY_LAYOUTS)


def projection_family(pins):
    return pins is PROJECTION_PINS or pins is OWNERSHIP_PINS or xge_family(pins)


def profile(frontend):
    if not selected(frontend):
        raise ValueError('final frontend AST/XRT anchors differ')
    pins=pins_for(frontend);inputs={}
    if _matches(frontend/'src/ast/xl6_ast.h','src/ast/xl6_ast.h',XGE_PINS) and not xge_family(pins):
        raise ValueError('XGE frontend IR header changed or mixed')
    for name,expected in pins.items():
        path=source_path(frontend,name,pins)
        if not path.is_file():raise ValueError('final frontend contract dependency missing: '+name)
        data=path.read_bytes();actual=hashlib.sha256(data).hexdigest()
        if actual!=expected and (all(pins is not p for p in LAYOUT_PROFILES) or _recover_current(data,name,pins) is None):
            raise ValueError('final frontend contract dependency changed: '+name)
        inputs[str(path)]=actual
    return inputs


def prepare(frontend,destination):
    original=profile(frontend);pins=pins_for(frontend);revision=source_revision(frontend)
    if pins is CURRENT_PINS:original[str(CURRENT_RECORD_PATH.resolve())]=CURRENT_RECORD_SHA256
    if pins is PRODUCT_PINS:
        original[str(CURRENT_RECORD_PATH.resolve())]=CURRENT_RECORD_SHA256
        original[str(PRODUCT_RECORD_PATH.resolve())]=PRODUCT_RECORD_SHA256
    if pins is PROJECTION_PINS:
        original[str(PROJECTION_RECORD_PATH.resolve())]=PROJECTION_RECORD_SHA256
        original[str(PRODUCT_RECORD_PATH.resolve())]=PRODUCT_RECORD_SHA256
    currency = currency_family(pins)
    if currency:
        original[str(CURRENCY_RECORD_PATH.resolve())]=hashlib.sha256(CURRENCY_RECORD_BYTES).hexdigest()
    if pins is CLEANUP_SCAN_PINS or currency:
        original[str(CLEANUP_SCAN_RECORD_PATH.resolve())]=hashlib.sha256(CLEANUP_SCAN_RECORD_BYTES).hexdigest()
    if pins is XGE_CALLBACK_PINS or pins is CLEANUP_SCAN_PINS or currency:
        original[str(XGE_CALLBACK_RECORD_PATH.resolve())]=XGE_CALLBACK_RECORD_SHA256
    if xge_family(pins):
        original[str(XGE_RECORD_PATH.resolve())]=XGE_RECORD_SHA256
    if pins is OWNERSHIP_PINS or xge_family(pins):
        original[str(OWNERSHIP_RECORD_PATH.resolve())]=OWNERSHIP_RECORD_SHA256
        original[str(PROJECTION_RECORD_PATH.resolve())]=PROJECTION_RECORD_SHA256
        original[str(PRODUCT_RECORD_PATH.resolve())]=PRODUCT_RECORD_SHA256
    destination=destination.resolve();destination.mkdir(parents=True,exist_ok=False)
    projected=[]
    for name,expected in pins.items():
        source=source_path(frontend,name,pins);target=destination/name;data=source.read_bytes()
        operation='SDK-layout-projection'
        if any(pins is p for p in LAYOUT_PROFILES):
            recovered=_recover_current(data,name,pins)
            if recovered is None:raise ValueError('final frontend changed during source projection: '+name)
            data,operation=recovered
        target.parent.mkdir(parents=True,exist_ok=True);target.write_bytes(data)
        if sha(target)!=expected:
            raise ValueError('final frontend changed during source projection: '+name)
        if name!=source.relative_to(frontend).as_posix() or operation not in ('exact','SDK-layout-projection'):
            projected.append(dict(path=name,source=str(source),sha256=expected,operation=operation))
    if any(sha(path)!=expected for path,expected in original.items()):
        raise ValueError('final frontend changed during source projection')
    return destination,dict(status='final-cohort-layout-projection',cohort=COHORT,
        productVersion=XGE_RECORD['productVersion'] if xge_family(pins) else OWNERSHIP_RECORD['productVersion'] if pins is OWNERSHIP_PINS else PROJECTION_RECORD['productVersion'] if pins is PROJECTION_PINS else PRODUCT_RECORD['productVersion'] if pins is PRODUCT_PINS else None,
        sourceRevision=revision,sourceRoot=str(frontend),frontendRoot=str(destination),
        originalInputs=original,transformations=projected)
