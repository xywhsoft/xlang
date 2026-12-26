"""Check Win64 OLE import inputs by compilation and PE inspection only.

No generated executable, COM, UI or clipboard operation is run.
"""
from pathlib import Path
import argparse,hashlib,json,re,shutil,subprocess,time

OLE_IMPORTS = {
    "OLE32.dll": {
        "ReleaseStgMedium", "CLSIDFromProgID", "CoCreateInstance", "CoInitializeEx", "CoUninitialize",
    },
    "OLEAUT32.dll": {
        "SafeArrayCreate", "SafeArrayCreateVector", "SafeArrayDestroy", "SafeArrayGetDim",
        "SafeArrayGetElement", "SafeArrayGetLBound", "SafeArrayGetUBound", "SafeArrayPutElement",
        "SysAllocString", "SysAllocStringLen", "SysFreeString", "SysStringLen",
        "VariantChangeType", "VariantClear",
    },
}


def check_definitions(directory):
    paths = []
    for dll, expected in OLE_IMPORTS.items():
        path = directory / (Path(dll).stem.lower() + ".def")
        tokens = path.read_text(encoding="ascii").split()
        if (tokens[:3] != ["LIBRARY", dll, "EXPORTS"] or len(tokens[3:]) != len(expected)
                or set(tokens[3:]) != expected):
            raise ValueError(f"unexpected Win64 import definitions in {path}")
        paths.append(path)
    return paths


def check_extension_imports(listing):
    # The package fixture exercises IDispatch, strings, variants and SAFEARRAYs.
    # ReleaseStgMedium is covered by the independent native runtime fixture.
    for dll, symbols in OLE_IMPORTS.items():
        sections = re.split(r"(?im)^\s*DLL Name:\s*", listing)
        table = next((part for part in sections if part.splitlines()
                      and part.splitlines()[0].strip().lower() == dll.lower()), "")
        missing = sorted(name for name in symbols - {"ReleaseStgMedium"}
                         if not re.search(rf"\b{re.escape(name)}\b", table))
        if missing:
            raise ValueError(f"{dll} missing imports: {', '.join(missing)}")


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    for name in ('root','tcc','tcc-dist','out'):parser.add_argument('--'+name,type=Path,required=True)
    parser.add_argument('--extension-pe', type=Path, help='Also inspect the standalone test/cases/extlib_com.xl executable')
    a=parser.parse_args();root=a.root.resolve();out=a.out.resolve();out.mkdir(exist_ok=False)
    sha=lambda p:hashlib.sha256(Path(p).read_bytes()).hexdigest()
    fixture=root/'test/cases/native_com_ole32_import.c';definition=root/'res/tcc/win64/x86_64/lib/ole32.def'
    definitions = check_definitions(definition.parent)
    if a.extension_pe:
        definitions.append(a.extension_pe.resolve())
    inputs={str(p):sha(p)for p in [Path(__file__).resolve(),fixture,*definitions,root/'src/runtime/xl6_native_com_win_abi.h',a.tcc,root/'build_dll.bat']}
    assert '-lOle32' in (root/'build_dll.bat').read_text()
    report=dict(complete=False,passed=False,shippingDelivery=False,scope=__doc__,generatedProgramExecuted=False,inputs=inputs,rows=[])
    def save():(out/'results.json').write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8')
    def run(name,command):
        start=time.monotonic();result=subprocess.run(list(map(str,command)),capture_output=True,timeout=180);log=out/(name+'.log');log.write_bytes(result.stdout+result.stderr);report['rows'].append(dict(name=name,exitCode=result.returncode,command=list(map(str,command)),seconds=round(time.monotonic()-start,3),logSha256=sha(log)));save();print(name,result.returncode,flush=True);assert not result.returncode,log
    try:
        target=out/'ole32-link-only.exe'
        run('tcc-link',[a.tcc,'-B'+str(a.tcc_dist),'-std=c11','-I'+str(root),fixture,'-L'+str(definition.parent),'-lole32','-o',target])
        run('pe-import-inspection',[shutil.which('objdump'),'-p',target])
        text=(out/'pe-import-inspection.log').read_text();assert 'DLL Name: OLE32.dll' in text and 'ReleaseStgMedium' in text
        if a.extension_pe:
            run('extension-pe-imports', [shutil.which('objdump'), '-p', a.extension_pe.resolve()])
            check_extension_imports((out / 'extension-pe-imports.log').read_text())
        report['generatedPeSha256']=sha(target);report.update(complete=True,passed=True)
    except Exception as error:report['error']=str(error);raise
    finally:report['inputsUnchanged']=all(sha(p)==v for p,v in inputs.items());save()
if __name__=='__main__':main()
