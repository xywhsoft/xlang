"""Inventory a pinned SDK's declarations and C macros for a parity audit."""

import argparse
import hashlib
import json
from pathlib import Path
import re
import subprocess


DECLARATIONS = {
    'FunctionDecl', 'TypedefDecl', 'TypeAliasDecl', 'VarDecl',
    'RecordDecl', 'CXXRecordDecl', 'FieldDecl', 'EnumDecl', 'EnumConstantDecl',
    'CXXMethodDecl', 'CXXConstructorDecl', 'CXXDestructorDecl', 'CXXConversionDecl',
}
CONTAINERS = {
    'TranslationUnitDecl', 'LinkageSpecDecl', 'ExternCContextDecl', 'NamespaceDecl',
    'RecordDecl', 'CXXRecordDecl', 'EnumDecl', 'ClassTemplateDecl', 'FunctionTemplateDecl',
}


def inventory(root, directory, headers, public_roots, public_cpp=False):
    entries = {}
    current_file = None
    current_line = None

    def visit(node, owners=(), visible=True):
        nonlocal current_file, current_line
        kind = node.get('kind')
        loc = node.get('loc', {})
        loc = loc.get('expansionLoc', loc)
        if 'file' in loc and not loc['file'].startswith('<'):
            current_file = Path(loc['file']).resolve()
            current_line = None
        if 'line' in loc:
            current_line = loc['line']

        file = current_file
        name = node.get('name')
        public = file and (file in headers or any(file.is_relative_to(path) for path in public_roots))
        # An out-of-line definition at namespace scope repeats an existing
        # class member. Its lexical parent is not its semantic owner.
        if public_cpp and (node.get('explicitlyDeleted') or (
                kind in ('CXXMethodDecl', 'CXXConstructorDecl', 'CXXDestructorDecl', 'CXXConversionDecl')
                and node.get('previousDecl') and node.get('parentDeclContextId'))):
            visible = False
        if visible and public and kind in DECLARATIONS and not node.get('isImplicit'):
            location = file.relative_to(directory).as_posix() if file.is_relative_to(directory) else file.name
            qualified = '::'.join((*owners, name)) if name else '::'.join(owners)
            entry = {'kind': kind, 'name': qualified, 'header': location}
            if 'type' in node:
                entry['type'] = node['type']['qualType']
            if kind in ('RecordDecl', 'CXXRecordDecl', 'FieldDecl', 'EnumDecl'):
                entry['line'] = current_line
                entry['column'] = loc.get('col')
            if kind == 'FunctionDecl' and node.get('variadic'):
                entry['variadic'] = True
            if public_cpp:
                for flag in ('virtual', 'pure'):
                    if node.get(flag):
                        entry[flag] = True
            if name or kind in ('RecordDecl', 'CXXRecordDecl', 'EnumDecl'):
                entries[json.dumps(entry, sort_keys=True)] = entry

        if kind in CONTAINERS:
            next_owners = owners
            if kind in ('NamespaceDecl', 'RecordDecl', 'CXXRecordDecl', 'EnumDecl') and name:
                next_owners = (*owners, name)
            # Access changes apply to subsequent siblings only. Still visit
            # hidden members because Clang elides repeated source locations.
            record = public_cpp and kind == 'CXXRecordDecl'
            accessible = not record or node.get('tagUsed') != 'class'
            for child in node.get('inner', ()):
                if record and child.get('kind') == 'AccessSpecDecl':
                    accessible = child['access'] == 'public'
                visit(child, next_owners, visible and accessible)

    visit(root)
    return [entries[key] for key in sorted(entries)]


def run(command, source):
    return subprocess.run(command, input=source, text=True, encoding='utf-8',
                          stdout=subprocess.PIPE, check=True).stdout


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--sdk-root', type=Path, required=True)
    parser.add_argument('--header', type=Path, action='append', required=True, help='path under SDK root')
    parser.add_argument('--public-root', type=Path, action='append', default=[], help='optional transitive include tree')
    parser.add_argument('-I', dest='includes', type=Path, action='append', default=[])
    parser.add_argument('-D', '--define', action='append', default=[], help='preprocessor definition for the SDK build')
    parser.add_argument('--macro-prefix', action='append', default=[])
    parser.add_argument('--language', choices=('c', 'c++'), default='c')
    parser.add_argument('--public-cpp', action='store_true',
                        help='Exclude private, protected and explicitly deleted C++ members')
    parser.add_argument('--compiler', default='clang')
    parser.add_argument('--target', help='optional Clang target triple for a matched foreign SDK')
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()

    if args.public_cpp and args.language != 'c++':
        parser.error('--public-cpp requires --language c++')
    directory = args.sdk_root.resolve(strict=True)
    requested = [(directory / path).resolve(strict=True) for path in args.header]
    public_roots = [(directory / path).resolve(strict=True) for path in args.public_root]
    if not all(path.is_relative_to(directory) for path in (*requested, *public_roots)):
        parser.error('Use header and public-root paths inside the pinned SDK')

    source = ''.join(f'#include "{path.as_posix()}"\n' for path in requested)
    standard = 'c11' if args.language == 'c' else 'c++17'
    command = [args.compiler, '-x', args.language, f'-std={standard}',
               *(value for path in [directory, *args.includes] for value in ('-I', str(path)))]
    command.extend('-D' + definition for definition in args.define)
    if args.target:
        command.append(f'--target={args.target}')
    ast = json.loads(run([*command, '-fsyntax-only', '-Xclang', '-ast-dump=json', '-'], source))
    declarations = inventory(ast, directory, set(requested), public_roots, args.public_cpp)
    macros = {}
    if args.macro_prefix:
        for line in run([*command, '-E', '-dM', '-'], source).splitlines():
            match = re.fullmatch(r'#define ([A-Za-z_]\w*)(.*)', line)
            if match and match[1].startswith(tuple(args.macro_prefix)):
                macros[match[1]] = match[2].lstrip()
    if not declarations:
        parser.error('The selected SDK headers produced no declarations')
    output = {
        'headers': {path.relative_to(directory).as_posix(): hashlib.sha256(path.read_bytes()).hexdigest()
                    for path in requested},
        'declarations': declarations,
        'macros': macros,
    }
    args.output.write_text(json.dumps(output, sort_keys=True, indent=2) + '\n', encoding='utf-8')


if __name__ == '__main__':
    main()
