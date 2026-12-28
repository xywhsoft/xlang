"""Compare the two pinned MongoDB 2.5.10 SDK symbol tables without loading the libraries."""
import argparse
import json
import re
import subprocess
from pathlib import Path

if __package__:
    from . import review_mongodb_api as review
else:
    import review_mongodb_api as review


def exports(text, windows):
    """Select named PE exports or defined, visible ELF functions from GNU objdump."""
    if windows:
        marker = '[Ordinal/Name Pointer] Table'
        if 'file format pei-x86-64' not in text or text.count(marker) != 1:
            raise ValueError('Expected one PE x64 export table')
        table = re.split(r'\r?\n[ \t]*\r?\n', text.split(marker)[1], maxsplit=1)[0]
        names = set(re.findall(
            r'^[ \t]*\[[ \t]*\d+\][ \t]+(?:\+base\[\s*\d+\]\s+[0-9a-fA-F]+\s+)?'
            r'([A-Za-z_]\w*)[ \t]*\r?$', table, re.M))
    else:
        if 'file format elf64-x86-64' not in text or 'DYNAMIC SYMBOL TABLE:' not in text:
            raise ValueError('Expected an ELF x64 dynamic symbol table')
        names = set()
        for line in text.split('DYNAMIC SYMBOL TABLE:', 1)[1].splitlines():
            fields = line.split()
            if (len(fields) in (6, 7) and fields[1] in ('g', 'w') and fields[2] == 'DF'
                    and fields[3].startswith('.') and not fields[-2].startswith(('(', '.hidden', '.internal'))):
                names.add(fields[-1])
    if not names:
        raise ValueError('No SDK exports detected')
    return names


def functions(catalog_file, include):
    catalog = json.loads(catalog_file.read_bytes())
    for name in ('bson-2.5.10/bson/bson.h', 'mongoc-2.5.10/mongoc/mongoc.h'):
        if review.sha(include / name) != catalog['headers'][name]:
            raise ValueError(f'SDK header mismatch for {name}')
    found = {}
    for entry in catalog['declarations']:
        if entry['kind'] != 'FunctionDecl':
            continue
        name, header = entry['name'], entry['header']
        if found.setdefault(name, header) != header:
            raise ValueError(f'Ambiguous declaration for {name}')
    if not found:
        raise ValueError('No function declarations')
    return found


def inspect(sdk, libs, catalog, windows, objdump):
    names = functions(catalog, sdk)
    config = sdk / 'mongoc-2.5.10/mongoc/mongoc-config.h'
    flags = re.findall(r'^#define MONGOC_ENABLE_CLIENT_SIDE_ENCRYPTION[ \t]+([01])[ \t]*$',
                       config.read_text(encoding='utf-8'), re.M)
    if len(flags) != 1:
        raise ValueError('Missing or ambiguous SDK configuration')
    libraries, defined = {}, set()
    for lib in ('libbson2', 'libmongoc2'):
        path = libs / (lib + ('.dll' if windows else '.so.2'))
        digest = review.sha(path)
        listing = subprocess.check_output([objdump, '-p' if windows else '-T', path],
                                          text=True, encoding='utf-8', errors='replace')
        symbols = exports(listing, windows) & names.keys()
        if not symbols or review.sha(path) != digest or defined & symbols:
            raise ValueError(f'Empty, changed or ambiguous SDK export set in {path.name}')
        defined.update(symbols)
        libraries[lib] = dict(file=path.name, sha256=digest, catalogExports=len(symbols),
                              names=sorted(symbols))
    return names, dict(libraries=libraries, catalogSha256=review.sha(catalog),
                       configSha256=review.sha(config), clientSideEncryptionConfigured=flags == ['1'],
                       exported=len(defined), absent=sorted(names.keys() - defined))


def classify(reviewed, api, names, platform):
    """Use one binding's name groups as a reference, without inferring Linux call coverage."""
    surface = api['catalogEvidence']
    groups = {'directOrNative': sorted(set().union(
        *(surface[k] for k in ('directOnly', 'nativeOnly', 'directAndNative'))))}
    groups['inlinePaths'] = sorted(set().union(
        *(set(api[key]['paths']) for key, _ in review.STEPS),
        set(api.get('readerErrorEvidence', {}).get('paths', {}))))
    groups.update(reviewed['reviewGroups'])
    if (sum(map(len, groups.values())) != len(names)
            or set().union(*groups.values()) != set(names)
            or not set(platform['absent']) <= set(names)):
        raise ValueError('Name groups do not partition the SDK')
    absent = set(platform['absent'])
    result = {}
    for key, group in groups.items():
        result[key] = dict(exported=len(set(group) - absent),
                           missing=sorted(set(group) & absent))
    return result


def run(args):
    api = json.loads(args.windows_api.read_bytes())
    if api['platform'] != 'win_x64':
        raise ValueError('Expected Windows binding evidence')
    reviewed = review.run(args.windows_catalog, args.windows_api, args.windows_sdk, args.package_root)
    package = args.package_root / 'mongodb' / 'native'
    names, win = inspect(args.windows_sdk, package, args.windows_catalog, True, args.objdump)
    other, linux = inspect(args.linux_sdk / 'include', args.linux_sdk / 'lib',
                           args.linux_catalog, False, args.objdump)
    if names != other:
        raise ValueError('Windows and Linux declaration maps differ')
    for lib in win['libraries'].values():
        if api['native_sha256'].get(lib['file']) != lib['sha256']:
            raise ValueError('Different libraries in binding and export evidence')
    for platform in (win, linux):
        platform['groups'] = classify(reviewed, api, names, platform)
    same = all(win['libraries'][lib]['names'] == linux['libraries'][lib]['names']
               for lib in win['libraries'])
    return dict(schema='xlang-mongodb-sdk-exports-v1', version=reviewed['version'],
                catalogFunctions=len(names), sameCatalogExportsPerLibrary=same,
                windowsApiSha256=reviewed['apiSha256'], toolSha256=review.sha(Path(__file__)),
                classificationToolSha256=reviewed['toolSha256'], win_x64=win, linux_x64=linux,
                scope='Symbol tables only. Both tables are grouped by Windows binding evidence. '
                      'An exported name does not establish enabled support or successful execution.')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('windows-sdk', 'windows-catalog', 'windows-api', 'package-root',
                 'linux-sdk', 'linux-catalog', 'receipt'):
        parser.add_argument('--' + name, type=Path, required=True)
    parser.add_argument('--objdump', default='objdump')
    args = parser.parse_args()
    result = run(args)
    args.receipt.write_text(json.dumps(result, indent=2, sort_keys=True) + '\n', encoding='utf-8')
    for platform in ('win_x64', 'linux_x64'):
        print(platform, result[platform]['exported'], 'of', result['catalogFunctions'], 'exported')


if __name__ == '__main__':
    main()
