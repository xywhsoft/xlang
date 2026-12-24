"""Compare the staged FreeType ABI with the SDK, bridge and xlang sources.

This is a symbol inventory. The separate native suite tests runtime behavior.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess


MAC_ONLY = {
    'FT_GetFilePath_From_Mac_ATS_Name', 'FT_GetFile_From_Mac_ATS_Name',
    'FT_GetFile_From_Mac_Name', 'FT_New_Face_From_FOND',
    'FT_New_Face_From_FSSpec', 'FT_New_Face_From_FSRef',
}


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def symbols(path, imports=False):
    if os.name == 'nt':
        command = ['objdump', '-p', path]
    else:
        command = ['nm', '-D', '--undefined-only' if imports else '--defined-only', path]
    output = subprocess.check_output(command, timeout=90).decode('utf8', 'replace')
    return set(re.findall(r'\b(?:FT|FTC)_\w+\b', output))


def source(path):
    return re.sub(r'/\*.*?\*/|//[^\n]*', '', path.read_text(encoding='utf-8'), flags=re.S)


FACE_PREDICATES = {
    'FT_HAS_HORIZONTAL': 'hasHorizontal',
    'FT_HAS_VERTICAL': 'hasVertical',
    'FT_HAS_KERNING': 'hasKerning',
    'FT_IS_SCALABLE': 'isScalable',
    'FT_IS_SFNT': 'isSfnt',
    'FT_IS_FIXED_WIDTH': 'isFixedWidth',
    'FT_HAS_FIXED_SIZES': 'hasFixedSizes',
    'FT_HAS_FAST_GLYPHS': 'hasFastGlyphs',
    'FT_HAS_GLYPH_NAMES': 'hasGlyphNames',
    'FT_HAS_MULTIPLE_MASTERS': 'hasMultipleMasters',
    'FT_IS_NAMED_INSTANCE': 'isNamedInstance',
    'FT_IS_VARIATION': 'isVariation',
    'FT_IS_CID_KEYED': 'isCidKeyed',
    'FT_IS_TRICKY': 'isTricky',
    'FT_HAS_COLOR': 'hasColor',
    'FT_HAS_SVG': 'hasSvg',
    'FT_HAS_SBIX': 'hasSbix',
    'FT_HAS_SBIX_OVERLAY': 'hasSbixOverlay',
}


def face_predicates(package, sdk):
    names = set(re.findall(r'^\s*#define\s+(FT_(?:HAS|IS)_\w+)\s*\(',
                           source(sdk / 'freetype.h'), re.MULTILINE))
    if names != set(FACE_PREDICATES):
        raise ValueError(f'Unexpected face macros: {sorted(names ^ set(FACE_PREDICATES))}')
    face = source(package / 'src/face_types.xl').split('export class FaceInfo', 1)[1].split('\nend', 1)[0]
    methods = set(re.findall(r'\bfunc\s+(\w+)\(\) as bool\b', face))
    missing = set(FACE_PREDICATES.values()) - methods
    if missing:
        raise ValueError(f'Missing FaceInfo methods: {sorted(missing)}')
    return dict(FACE_PREDICATES)


def verify(package):
    manifest = package / 'xlang.package.json'
    meta = json.loads(manifest.read_bytes())
    if meta['name'] != 'freetype':
        raise ValueError('Expected a FreeType candidate')
    sdk = package / 'include/freetype'
    native = package / 'native'
    vendor = native / ('libfreetype-6.dll' if os.name == 'nt' else 'libfreetype.so.6')
    bridge = native / meta['native']['loadName']
    if digest(bridge) != meta['native']['sha256']:
        raise ValueError('Bridge hash differs from package metadata')
    headers = sorted(sdk.rglob('*.h'), key=lambda p: p.as_posix())
    declared = set()
    for header in headers:
        declared.update(re.findall(r'\bFT_EXPORT\s*\([^)]+\)\s*((?:FT|FTC)_\w+)\s*\(', source(header)))
    exports = symbols(vendor)
    if len(exports) != 218 or declared - exports != MAC_ONLY or exports - declared:
        raise ValueError(f'Unexpected SDK: {len(exports)} exports, header differences {sorted(exports ^ declared)}')
    imports = symbols(bridge, imports=True)
    if imports - exports:
        raise ValueError(f'Unknown FreeType imports: {sorted(imports - exports)}')
    xl_files = [package / name for name in meta['artifact']['xlSources']]
    wrappers = sorted((package / 'include').glob('*.h'))
    evidence = {name: [] for name in sorted(exports)}
    for name in sorted(imports):
        evidence[name].append('native bridge import')
    for path in xl_files:
        for name in set(re.findall(r'extern "((?:FT|FTC)_\w+)"', source(path))) & exports:
            evidence[name].append('xlang declaration in ' + path.name)
    for path in wrappers:
        for name in set(re.findall(r'\b((?:FT|FTC)_\w+)\s*\(', source(path))) & exports:
            evidence[name].append('inline adapter in ' + path.name)
    missing = [key for key, items in evidence.items() if not items]
    if missing:
        raise ValueError(f'No binding reference for {missing}')
    files = [manifest, vendor, bridge, *xl_files, *wrappers, *headers]
    report = dict(platform=meta['native']['platform'], version=meta['version'],
                  exported=len(exports), excludedMacOnly=sorted(MAC_ONLY), imports=len(imports),
                  evidence=evidence, sha256={p.relative_to(package).as_posix(): digest(p) for p in files})
    if 'test/face_predicates.xl' in meta['coverage']['tests']:
        report['facePredicates'] = face_predicates(package, sdk)
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--package-root', type=Path, required=True)
    parser.add_argument('--receipt', type=Path, required=True)
    args = parser.parse_args()
    report = verify(args.package_root.resolve(strict=True) / 'freetype')
    args.receipt.write_text(json.dumps(report, indent=2) + '\n', encoding='utf-8')
    print('FreeType inventory:', report['exported'], 'SDK exports,', report['imports'], 'bridge imports')


if __name__ == '__main__':
    main()
