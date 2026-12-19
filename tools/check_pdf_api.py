"""Check the pinned PDFio header catalog against a qualified xlang candidate.

The reported cases contain generated call sites. They need not execute every
branch. Bridge imports describe the compiled library, including internal helpers.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile

# One public binding path for each PDFio call that needs native adaptation.
# Require the public operation's own path even if other helpers use that symbol.
BRIDGES = {
    'pdfioArrayAppendArray': 'xl_pdf_append_array',
    'pdfioArrayAppendBinary': 'xl_pdf_append_binary',
    'pdfioArrayAppendDate': 'xl_pdf_append_date',
    'pdfioArrayAppendDict': 'xl_pdf_append_dict',
    'pdfioArrayCreateColorFromMatrix': 'xl_pdf_color_matrix',
    'pdfioArrayCreateColorFromPalette': 'xl_pdf_color_palette',
    'pdfioArrayCreateColorFromStandard': 'xl_pdf_color_standard',
    'pdfioArrayGetBinary': 'xl_pdf_array_binary',
    'pdfioArrayGetDate': 'xl_pdf_array_date',
    'pdfioArrayGetType': 'xl_pdf_array_type',
    'pdfioContentMatrixConcat': 'xl_pdf_concat_matrix',
    'pdfioContentSetLineCap': 'xl_pdf_line_cap',
    'pdfioContentSetLineJoin': 'xl_pdf_line_join',
    'pdfioContentSetTextMatrix': 'xl_pdf_text_matrix',
    'pdfioContentSetTextRenderingMode': 'xl_pdf_text_rendering',
    'pdfioContentTextShowJustified': 'xl_pdf_text_justified',
    'pdfioDictGetBinary': 'xl_pdf_dict_binary',
    'pdfioDictGetDate': 'xl_pdf_dict_date',
    'pdfioDictGetRect': 'xl_pdf_dict_rect',
    'pdfioDictGetType': 'xl_pdf_dict_type',
    'pdfioDictSetArray': 'xl_pdf_set_array',
    'pdfioDictSetBinary': 'xl_pdf_set_binary',
    'pdfioDictSetDate': 'xl_pdf_set_date',
    'pdfioDictSetDict': 'xl_pdf_set_dict',
    'pdfioDictSetRect': 'xl_pdf_set_rect',
    'pdfioFileAddOutputIntent': 'xl_pdf_output_intent',
    'pdfioFileClose': 'xl_pdf_close',
    'pdfioFileCreate': 'xl_pdf_create',
    'pdfioFileCreateFontObjFromData': 'xl_pdf_font_data',
    'pdfioFileCreateICCObjFromData': 'xl_pdf_icc_data',
    'pdfioFileCreateImageObjFromData': 'xl_pdf_image_data',
    'pdfioFileCreateOutput': 'xl_pdf_create_io',
    'pdfioFileCreateTemporary': 'xl_pdf_create_io',
    'pdfioFileGetCreationDate': 'xl_pdf_creation_date',
    'pdfioFileGetModificationDate': 'xl_pdf_modification_date',
    'pdfioFileGetNumPages': 'xl_pdf_pages',
    'pdfioFileGetPermissions': 'xl_pdf_permissions',
    'pdfioFileGetVersion': 'xl_pdf_version',
    'pdfioFileOpen': 'xl_pdf_open_io',
    'pdfioFileSetCreationDate': 'xl_pdf_set_creation_date',
    'pdfioFileSetLanguage': 'xl_pdf_set_language',
    'pdfioFileSetModificationDate': 'xl_pdf_set_modification_date',
    'pdfioFileSetPermissions': 'xl_pdf_set_permissions',
    'pdfioImageGetBytesPerLine': 'xl_pdf_image_row_bytes',
    'pdfioObjCreateStream': 'xl_pdf_create_stream',
    'pdfioPageDictAddColorSpace': 'xl_pdf_add_color_space',
    'pdfioStreamGetToken': 'xl_pdf_stream_token',
    'pdfioStreamPeek': 'xl_pdf_stream_peek',
    'pdfioStreamRead': 'xl_pdf_stream_read',
}


def require(condition, description):
    if not condition:
        raise ValueError(description)


def read(path):
    return path.read_text(encoding='utf-8')


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def check_bridge_sources():
    root = Path(__file__).resolve().parents[1] / 'lib/bindings/pdf/native'
    files = sorted(root.glob('pdf_*.c'))
    sources = '\n'.join(read(path) for path in files)
    # Match the outer closing brace in column zero or the end of a one-line function.
    bodies = dict(re.findall(r'^XL_EXPORT [^{;]*?\b(xl_pdf_\w+)\([^;{]*\)\s*\{([^\n{}]*?(?=}$)|.*?(?=^}))',
                             re.sub(r'/\*.*?\*/|//[^\n]*', '', sources, flags=re.S), re.S | re.M))
    for target, entry in BRIDGES.items():
        require(re.search(r'\b' + target + r'\b', bodies[entry]), f'{entry} must reference {target}')
    return {path.name: sha(path) for path in files}


def verify_inputs(cli, package, receipt, catalog):
    require(receipt['package'] == 'pdf' and receipt['platform'] == ('win_x64' if os.name == 'nt' else 'linux_x64'),
            'Expected a native PDF receipt for this host')
    require(sha(package / 'xlang.package.json') == receipt['manifest_sha256'], 'Manifest changed')
    for root, tag in ((cli.parent, 'runtime'), (package / 'native', 'native'), (package, 'source'), (package, 'header')):
        for name, digest in receipt[tag + '_sha256'].items():
            require(sha(root / name) == digest, f'{name} changed after qualification')
    for name in ('pdfio.h', 'pdfio-content.h'):
        require(catalog['headers'][name] == receipt['header_sha256']['include/' + name], f'Wrong catalog for {name}')


def check_declarations(package, catalog, sources, directory):
    # Use the target compiler to compare types, enum values and field layout.
    program = ['#include <stddef.h>', '#include <string.h>', '#include "pdfio-content.h"']
    constants = dict(re.findall(r'^export const (?:c_int|string) (\w+) = (.+)$', sources, re.M))
    functions = {}
    enums = []
    fields = []
    callbacks = []
    for decl in catalog['declarations']:
        kind, name = decl['kind'], decl['name']
        if kind == 'FunctionDecl':
            signature = decl['type'].replace('(', '(*)(', 1)
            program.append(f'_Static_assert(_Generic(&{name}, {signature}: 1, default: 0), "{name}");')
            functions[name] = decl['type']
        elif kind == 'TypedefDecl' and name.endswith('_cb_t'):
            program.append(f'_Static_assert(_Generic(({name})0, {decl["type"]}: 1, default: 0), "{name}");')
            callbacks.append(name)
        elif kind == 'EnumConstantDecl':
            symbol = name.split('::')[-1]
            key = symbol.removeprefix('PDFIO_').replace('CS_', 'COLOR_').replace('VALTYPE_', 'VALUE_')
            program.append(f'_Static_assert({symbol} == ({constants[key]}), "{symbol}");')
            enums.append(key)
        elif kind == 'FieldDecl':
            field = name.removeprefix('pdfio_rect_s::')
            require(field in ('x1', 'y1', 'x2', 'y2') and decl['type'] == 'double', name)
            index = ('x1', 'y1', 'x2', 'y2').index(field)
            program.append(f'_Static_assert(offsetof(pdfio_rect_t, {field}) == {index} * sizeof(double), "{field}");')
            fields.append(field)
    require(len(fields) == 4 and len(callbacks) == 4 and len(enums) == 55 and len(functions) == 195,
            'Unexpected PDFio 1.6.6 declaration counts')
    require(set(catalog['macros']) == {'PDFIO_H', 'PDFIO_CONTENT_H', 'PDFIO_VERSION',
                                      'PDFIO_VERSION_MAJOR', 'PDFIO_VERSION_MINOR'}, 'Review changed public macros')
    for name in ('VERSION', 'VERSION_MAJOR', 'VERSION_MINOR'):
        require(constants[name] == catalog['macros']['PDFIO_' + name], name)
    program.extend([
        '_Static_assert(sizeof(pdfio_rect_t) == 4 * sizeof(double), "rectangle");',
        '_Static_assert(_Generic((pdfio_matrix_t *)0, double (*)[3][2]: 1, default: 0), "matrix");',
        '_Static_assert(_Generic((pdfio_permission_t)0, int: 1, default: 0), "permissions");',
        'int main(void) { return strcmp(PDFIO_VERSION, "1.6.6") != 0; }',
    ])
    source = directory / 'signatures.c'
    exe = directory / ('signatures.exe' if os.name == 'nt' else 'signatures')
    source.write_text('\n'.join(program) + '\n', encoding='utf-8')
    subprocess.run(['gcc', '-std=c11', '-Wall', '-Wextra', '-Werror', '-isystem', package / 'include',
                    source, '-o', exe], check=True, timeout=30)
    subprocess.run([exe], check=True, timeout=10)
    return functions, {'enums': sorted(enums), 'fields': sorted(fields), 'callbacks': sorted(callbacks),
                       'version': constants['VERSION'].strip('"'), 'compiled_assertions_sha256': sha(source)}


def generated_sites(cli, package, receipt, directory, timeout=90):
    env = dict(os.environ, XLANG_PACKAGE_PATH=str(package.parent))
    sites = {}
    generated = directory / 'case.c'
    for case in receipt['results']:
        require(all(case[step] for step in ('check', 'jit', 'aot')), 'Incomplete case ' + case['case'])
        source = package / case['case']
        require(case['case'] in receipt['source_sha256'], 'Unverified input ' + case['case'])
        subprocess.run([cli, 'cgen', source, '--emit', generated], env=env, cwd=cli.parent,
                       check=True, stdout=subprocess.DEVNULL, timeout=timeout)
        code = read(generated)
        checked = set(re.findall(r'XLIR_NATIVE_IS_FUNCTION\(&((?:pdfio[A-Z]|xl_pdf_)\w*),', code))
        calls = set(re.findall(r'\b((?:pdfio[A-Z]|xl_pdf_)\w*)\(', code))
        for symbol in sorted(checked & calls):
            sites.setdefault(symbol, []).append(case['case'])
        generated.unlink()
    return sites


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('cli', 'package-root', 'catalog', 'receipt', 'output'):
        parser.add_argument('--' + name, type=Path, required=True)
    parser.add_argument('--timeout', type=int, default=90, help='Time limit in seconds for each xl cgen invocation')
    args = parser.parse_args()
    if args.timeout < 1:
        parser.error('--timeout must be positive')
    cli = args.cli.resolve(strict=True)
    package = args.package_root.resolve() / 'pdf'
    receipt = json.loads(read(args.receipt))
    catalog = json.loads(read(args.catalog))
    verify_inputs(cli, package, receipt, catalog)
    sources = '\n'.join(read(package / name) for name in receipt['source_sha256'] if name.startswith('src/'))
    direct = set(re.findall(r'extern "(pdfio\w+)"[^\n]*\bfunc\s', sources))
    native = package / 'native'
    command = (['objdump', '-p', native / 'xlang_pdf.dll'] if os.name == 'nt'
               else ['nm', '-D', '--undefined-only', native / 'libxlang_pdf.so'])
    imports = set(re.findall(r'\bpdfio[A-Z]\w*', subprocess.check_output(command, text=True)))
    require(imports - direct == BRIDGES.keys(), 'Check the bridge-only API mapping')
    bridge_hashes = check_bridge_sources()
    with tempfile.TemporaryDirectory(prefix='pdfio-api-') as work:
        functions, contracts = check_declarations(package, catalog, sources, Path(work))
        require(direct | imports == functions.keys(), 'Function set differs: ' + str((direct | imports) ^ functions.keys()))
        sites = generated_sites(cli, package, receipt, Path(work), args.timeout)
    verify_inputs(cli, package, receipt, catalog)
    missing = sorted(name for name in functions if BRIDGES.get(name, name) not in sites)
    result = {'platform': receipt['platform'], 'receipt_sha256': sha(args.receipt), 'catalog_sha256': sha(args.catalog),
              'contracts': contracts, 'direct': len(direct), 'bridge_only': len(imports - direct),
              'bridge_sources_sha256': bridge_hashes, 'without_generated_site': missing,
              'functions': {name: {'type': functions[name], 'direct': name in direct, 'bridge': name in imports,
                                   'binding': BRIDGES.get(name, name),
                                   'generated_in': sites.get(BRIDGES.get(name, name), [])} for name in sorted(functions)}}
    args.output.write_text(json.dumps(result, indent=2) + '\n', encoding='utf-8')
    print(f'{len(functions)} signatures, {len(direct)} direct, {len(imports - direct)} additional bridge imports')
    require(not missing, 'Missing call sites: ' + ', '.join(missing))


if __name__ == '__main__':
    main()
