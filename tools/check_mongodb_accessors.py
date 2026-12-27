"""Compare the checked libbson calls with their inline variants on valid typed inputs."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile


TEST = Path(__file__).resolve().parents[1] / 'lib/bindings/mongodb/test/checked_accessors.c'
HEADERS = {
    'bson-iter.h': '35af1bc7076a4f7f04777599bf60576ed70c00e977fc5764864f2f10c201adf4',
    'bson-oid.h': 'c5ed17f400620bee57afbe1e03e28bfbba9d3958be4a7fd258d73b09713522ad',
}
BINARIES = {
    'win_x64': ('libbson2.dll', '2ce13a82887f31ed23bd6e936adec2b5b0152cb0d7aa1b346eb2064084ae7525'),
    'linux_x64': ('libbson2.so.2', '45112784a87bbdf003d776a6829831f15bd3927679042d42fc0c4b25c8f489d5'),
}
EXPECTED = 'BSON accessors ok: 630 documents, 5670 fields, 36 ObjectId pairs'


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def calls(source):
    names = set(re.findall(r'\b(bson_(?:iter|oid)_\w+)\s*\(', source))
    pairs = {name: 'bson_iter_utf8' if name == 'bson_iter_utf8_len_unsafe' else name[:-7]
             for name in sorted(names) if name.endswith('_unsafe')}
    if len(pairs) != 19 or not set(pairs.values()) <= names:
        raise ValueError('Expected 19 inline accessors and their checked variants')
    return pairs


def compare_review(pairs, review, api, manifest):
    if (review['manifestSha256'] != sha(manifest) or review['apiSha256'] != sha(api)
            or review['reviewGroups']['checkedVariant'] != sorted(pairs)
            or any(review['relatedCalls'].get(key) != value for key, value in pairs.items())):
        raise ValueError('Catalog review, package or accessor routes differ')
    evidence = json.loads(api.read_bytes())
    surface = evidence['catalogEvidence']
    imports = set().union(*(surface[k] for k in ('directOnly', 'nativeOnly', 'directAndNative')))
    if (not set(pairs.values()) <= imports or set(pairs) & imports
            or not set(pairs) <= set(evidence['bconExtraction']['unresolvedAfterExtraction'])):
        raise ValueError('Checked routes do not match the catalog evidence')
    return evidence['native_sha256']


def check(args):
    if sys.platform not in ('win32', 'linux') or sys.maxsize != 2**63 - 1:
        raise ValueError('Use a 64-bit Windows or Linux test environment')
    windows = sys.platform == 'win32'
    platform = 'win_x64' if windows else 'linux_x64'
    name, digest = BINARIES[platform]
    package = args.package_root.resolve() / 'mongodb'
    lib = package / 'native' / name
    include = args.headers.resolve() / 'bson-2.5.10'
    manifest = package / 'xlang.package.json'
    metadata = json.loads(manifest.read_bytes())
    if metadata['name'] != 'mongodb' or metadata['native']['platform'] != platform or sha(lib) != digest:
        raise ValueError('Expected the matching libbson 2.5.10 runtime')
    if any(sha(include / 'bson' / key) != value for key, value in HEADERS.items()):
        raise ValueError('Unexpected libbson accessor headers')
    pairs = calls(TEST.read_text(encoding='utf-8'))
    result = dict(schema='xlang-mongodb-accessors-v1', platform=platform, version=metadata['version'],
                  manifestSha256=sha(manifest), headersSha256=HEADERS, runtimeSha256=digest,
                  fixtureSha256=sha(TEST), toolSha256=sha(Path(__file__)), checkedVariants=pairs,
                  documentsPerRun=630, fieldsPerRun=5670, oidPairsPerRun=36, builds={},
                  scope='Valid typed inputs only. No unchecked call on a mismatch. No new public entry or import.')
    if bool(args.api) != bool(args.review):
        raise ValueError('Supply both --api and --review for a catalog cross-check')
    if args.review:
        hashes = compare_review(pairs, json.loads(args.review.read_bytes()), args.api, manifest)
        if hashes.get(name) != digest or any(sha(package / 'native' / k) != v for k, v in hashes.items()):
            raise ValueError('Catalog and tested libraries differ')
        result.update(apiSha256=sha(args.api), reviewSha256=sha(args.review))
    with tempfile.TemporaryDirectory(prefix='bson-accessors-') as tmp:
        root = Path(tmp).resolve()
        testlib = root / name
        shutil.copyfile(lib, testlib)
        env = os.environ.copy()
        if not windows:
            env['LD_LIBRARY_PATH'] = str(root)
        flags = ['-std=c11', '-mcrtdll=ucrt', '-D__USE_MINGW_ANSI_STDIO=1'] if windows else ['-std=gnu11']
        for opt in ('-O1', '-O2'):
            exe = root / ('accessors' + opt + ('.exe' if windows else ''))
            cmd = [args.cc, *flags, opt, '-Wall', '-Wextra', '-Werror', '-isystem', include, TEST, testlib, '-o', exe]
            subprocess.run(cmd, check=True, timeout=args.timeout)
            run = subprocess.run([exe], env=env, cwd=root, stdout=subprocess.PIPE, check=True, timeout=args.timeout)
            if run.stdout.decode('ascii').strip() != EXPECTED:
                raise ValueError('Incomplete accessor fixture')
            result['builds'][opt] = {'binarySha256': sha(exe), 'output': EXPECTED}
        if sha(testlib) != digest or sha(lib) != digest or sha(TEST) != result['fixtureSha256']:
            raise ValueError('Test inputs changed')
    return result


def main():
    p = argparse.ArgumentParser(description=__doc__)
    for option in ('package-root', 'headers', 'receipt'):
        p.add_argument('--' + option, type=Path, required=True)
    p.add_argument('--api', type=Path)
    p.add_argument('--review', type=Path)
    p.add_argument('--cc', default='gcc')
    p.add_argument('--timeout', type=int, default=300)
    args = p.parse_args()
    result = check(args)
    with args.receipt.open('x', encoding='utf-8', newline='\n') as out:
        json.dump(result, out, sort_keys=True, indent=2)
        out.write('\n')
    print(EXPECTED + ' (-O1, -O2)')


if __name__ == '__main__':
    main()
