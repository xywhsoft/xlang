"""Restore CodeEdit inlays on the pinned IDE SDK without changing either input."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import sys


ROOT = Path(__file__).resolve().parents[2]
PARENT = ROOT / 'ide/third_party/xge_sdk'
PARENT_SHA = '3740435eb645266980dee16fad257db54204e31201d06dd6785d47bbbc6981e9'
TOPIC = '23c313358896be30e8ea2e9795f1f1bdbf99dda6'
PATCH_SHA = '05c03a60af8dd9ed4ffa905351302ef1a39cd496e21d7922f3e8639d3f64658d'
PORT = {
    'include/xui.h': 'bf3afd459ac9c8201d220cac669b84329d116052a40c021d7c7c69a465696963',
    'src/xui/code/xui_code_edit.c': 'a7459b1e04be9e80da1babec8996153f4d4595577571474db51b919fe2d9f1f7',
}


def checked(path, expected):
    data = path.read_bytes()
    if hashlib.sha256(data).hexdigest() != expected:
        raise ValueError(f'Different input bytes at {path}')
    return data


def prepare(source, out):
    # Both the old headers and the new engine must match their own SDK.
    sdk = json.loads(checked(PARENT / 'sdk_manifest.json', PARENT_SHA))
    for row in sdk['files']:
        checked(PARENT / row['path'], row['sha256'])
    pin = sdk['provenance']
    freeze = json.loads(checked(PARENT / pin['sourceFreeze'], pin['sourceFreezeSha256']))
    delta = Path(__file__).with_name('xge_ide_inlays.patch').read_bytes().replace(b'\r\n', b'\n')
    if hashlib.sha256(delta).hexdigest() != PATCH_SHA:
        raise ValueError('Unexpected inlay patch')
    if any(out.is_relative_to(p) for p in (source, PARENT, ROOT / 'release')):
        raise ValueError('Use a fresh build directory outside source, SDK and release')
    if any((path / '.git').exists() for path in out.parents):
        raise ValueError('Place the build directory outside Git checkouts')
    out.mkdir(parents=True, exist_ok=False)
    native = out / 'xge'
    endings = {}
    for row in freeze['files']:
        name = row['path']
        data = checked(source / name, row['sha256'])
        if name in PORT:
            endings[name] = b'\r\n' in data
            data = data.replace(b'\r\n', b'\n')
        target = native / name
        target.parent.mkdir(exist_ok=True, parents=True)
        target.write_bytes(data)
    if endings.keys() != PORT.keys():
        raise ValueError('The SDK does not reference the required CodeEdit sources')
    # The zero-context port applies exclusively to the verified parent. Do
    # not let a surrounding repository affect which files git apply targets.
    subprocess.run(['git', '-c', 'core.autocrlf=false', 'apply', '--unidiff-zero', '--whitespace=error', '-'],
                   cwd=native, input=delta, check=True)
    for row in freeze['files']:
        name = row['path']
        target = native / name
        if name in PORT:
            if endings[name]:
                target.write_bytes(target.read_bytes().replace(b'\r\n', b'\n').replace(b'\n', b'\r\n'))
            row['sha256'] = PORT[name]
        checked(target, row['sha256'])
    freeze.update(parentSdkSha256=PARENT_SHA, overlay=sorted(set(freeze['overlay']) | PORT.keys()),
                  inlayTopic=TOPIC, inlayPatchSha256=PATCH_SHA)
    (out / 'inlay-freeze.json').write_text(json.dumps(freeze, indent=2) + '\n', encoding='utf8', newline='\n')
    # The SDK's XRT declaration can differ from the current language runtime.
    declaration = out / 'contract/release/win_x64/include/xrt_decl.h'
    declaration.parent.mkdir(parents=True)
    declaration.write_bytes((PARENT / 'extlibs/xrt/xrt.h').read_bytes())
    print(f'Verified {len(freeze["files"])} native sources in {native}', flush=True)


def build(out):
    native = out / 'xge'
    engine = out / 'native-ide'
    sdk = out / 'sdk'
    python = [sys.executable, '-B', '-X', 'utf8']
    subprocess.run([*python, 'tools/build/build.py', 'ide', engine], cwd=native, check=True)
    subprocess.run([*python, ROOT / 'tools/stage_xge3_ide_sdk.py', '--root', out / 'contract',
                    '--native-root', native, '--engine-build', engine,
                    '--source-manifest', out / 'inlay-freeze.json', '--parent-sdk', PARENT,
                    '--out', sdk, '--report', out / 'sdk-report.json'], check=True)
    subprocess.run(['powershell.exe', '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File',
                    ROOT / 'ide/tools/verify_xge_sdk.ps1', '-SdkRoot', sdk], check=True)
    print(f'Use -XgeSdkRoot "{sdk}" for the paired IDE build.')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--source', type=Path, help='Native XGE sources matching the parent source freeze')
    parser.add_argument('--out', type=Path, required=True)
    parser.add_argument('--source-only', action='store_true')
    args = parser.parse_args()
    original = args.source or Path(json.loads((PARENT / 'xge-source-files.json').read_bytes())['root'])
    out = args.out.resolve()
    prepare(original.resolve(strict=True), out)
    if not args.source_only:
        build(out)


if __name__ == '__main__':
    main()
