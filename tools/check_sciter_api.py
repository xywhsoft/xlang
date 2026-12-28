"""Inventory pinned Sciter tables, engine slots, and the xlang C boundary.

Generate probes with --generate, compile each with C++17 and the same include
paths as the native tests plus -Ilib/bindings/sciter/native, and run each with
the engine path and an output file named legacy.txt or standard.txt. Pass that
directory to --measure. An entry or a source reference is not a behavior test.
"""
import argparse
import hashlib
import json
from pathlib import Path
import re
import subprocess
import tempfile


TABLES = {'api': 'sciter-x-api.h', 'graphics': 'sciter-x-graphics.h', 'request': 'sciter-x-request.h'}
ENGINES = ('legacy', 'standard')
STATES = {'available', 'null', 'notDeclared', 'missingTable'}
ROOT = Path(__file__).resolve().parents[1] / 'lib/bindings/sciter'


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def without_comments(source):
    return re.sub(r'/\*.*?\*/|//[^\n]*', ' ', source, flags=re.S)


def declarations(path):
    # Keep conditional source names. Only the compiled probe decides whether
    # they name actual function pointers on this platform.
    source = without_comments(path.read_text(encoding='utf-8-sig'))
    names = re.findall(r'\bSCFN\s*\(\s*(\w+)\s*\)', source)
    if not names or len(names) != len(set(names)):
        raise ValueError(f'Empty or ambiguous SCFN inventory in {path}')
    return names


def control_ids(path):
    source = without_comments(path.read_text(encoding='utf-8-sig'))
    ids = {}
    for name, value in re.findall(r'^\s*(CTL_\w+)\s*=\s*(\w+)', source, re.M):
        ids[name] = int(value) if value.isdecimal() else ids[value]
    if 'CTL_EDIT' not in ids or 'CTL_HTMLAREA' not in ids:
        raise ValueError(f'Missing control types in {path}')
    return ids


def verify_controls(controls, root):
    expected = {}
    for engine, ids in controls.items():
        peer = controls['standard' if engine == 'legacy' else 'legacy']
        prefix = 'CLASSIC_' if engine == 'legacy' else 'STANDARD_'
        for name, value in ids.items():
            expected[name if peer.get(name) == value else prefix + name] = value
    source = (root / 'src/dom.xl').read_text(encoding='utf-8-sig')
    pattern = r'^export const c_uint ((?:(?:CLASSIC|STANDARD)_)?CTL_\w+)\s*=\s*(\d+)'
    actual = {k: int(v) for k, v in re.findall(pattern, source, re.M)}
    if actual != expected:
        raise ValueError(f'Control type mismatch: {sorted(expected.items() ^ actual.items())}')
    return len(actual)


def probe(engine, tables):
    # void* placeholders must not be counted as callable slots. SFINAE also
    # handles names absent under the current SDK preprocessor conditions.
    code = r'''#include "sciter_ENGINE.cpp"
#include <cstdio>
#include <type_traits>
thread_local size_t sciter_active_callbacks = 0;

#define SLOT(name) \
template<class T> auto slot_##name(const T *table, int) \
    -> std::enable_if_t<std::is_function_v<std::remove_pointer_t<decltype(table->name)>>, const char *> \
{ return !table ? "missingTable" : (table->name ? "available" : "null"); } \
template<class T> const char *slot_##name(const T *, ...) { return "notDeclared"; }

'''.replace('ENGINE', engine)
    code += ''.join(f'SLOT({name})\n' for name in sorted({k for names in tables.values() for k in names}))
    code += r'''
int main(int argc, char **argv)
{
    if (argc != 3) return 2;
    const auto *api = load_engine(argv[1]);
    if (!api) return 3;
    auto *graphics = api->GetSciterGraphicsAPI ? api->GetSciterGraphicsAPI() : nullptr;
    auto *request = api->GetSciterRequestAPI ? api->GetSciterRequestAPI() : nullptr;
    auto *out = std::fopen(argv[2], "w");
    if (!out) return 4;
    std::fprintf(out, "ENGINE %u\n", static_cast<unsigned>(api->version));
'''.replace('ENGINE', engine)
    for table, names in tables.items():
        for name in names:
            code += f'    std::fprintf(out, "{table} {name} %s\\n", slot_{name}({table}, 0));\n'
    return code + '    return std::fclose(out) ? 5 : 0;\n}\n'


def measurements(path, engine, tables):
    lines = path.read_text(encoding='ascii').splitlines()
    version = 9 if engine == 'legacy' else 10
    if not lines or lines[0] != f'{engine} {version}':
        raise ValueError(f'Wrong probe or ABI in {path}')
    expected = {(table, name) for table, names in tables.items() for name in names}
    rows = {}
    for line in lines[1:]:
        table, name, state = line.split()
        key = table, name
        if key in rows or key not in expected or state not in STATES:
            raise ValueError(f'Invalid or duplicate probe result: {line}')
        rows[key] = state
    if rows.keys() != expected:
        raise ValueError(f'Missing probe results: {sorted(expected - rows.keys())}')
    return rows


def check_bridge(root, library):
    functions = {name for path in (root / 'include').glob('*.h')
                 for name in re.findall(r'\b(xl_sciter_\w+)\s*\(', without_comments(path.read_text(encoding='utf-8-sig')))}
    bindings = {name for path in (root / 'src').glob('*.xl')
                for name in re.findall(r'extern "(xl_sciter_\w+)"[^\n]*?\bfunc\b', path.read_text(encoding='utf-8-sig'))}
    # The compatibility export delegates to the checked call used by Window.run().
    if functions - bindings != {'xl_sciter_run'} or bindings - functions or 'xl_sciter_run_checked' not in bindings:
        raise ValueError(f'C and xlang declaration mismatch: {sorted(functions ^ bindings)}')
    result = {'headerFunctions': len(functions), 'xlangFunctions': len(bindings),
              'compatibility': {'xl_sciter_run': 'xl_sciter_run_checked'}}
    if library:
        windows = library.suffix.lower() == '.dll'
        command = ['objdump', '-p'] if windows else ['nm', '-D', '--defined-only']
        text = subprocess.check_output([*command, str(library)], encoding='utf-8', errors='replace')
        pattern = (r'^\s*\[\s*\d+\][ \t]+(?:\+base\[\s*\d+\]\s+\w+\s+)?(xl_sciter_\w+)\s*$' if windows
                   else r'^\S+\s+[TW]\s+(xl_sciter_\w+)\s*$')
        exports = set(re.findall(pattern, text, re.M))
        if exports != functions:
            raise ValueError(f'Runtime exports differ from public declarations: {sorted(exports ^ functions)}')
        result.update(exports=len(exports), runtimeSha256=digest(library))
    return result


def source_identifiers(native, engine):
    # Exclude .inc files included directly by only the other adapter. Shared
    # files still contain both sides of their own conditional compilation.
    direct = {}
    for name in ENGINES:
        text = (native / f'sciter_{name}.cpp').read_text(encoding='utf-8-sig')
        direct[name] = set(re.findall(r'^\s*#\s*include\s+"([^"]+\.inc)"', without_comments(text), re.M))
    skip = set.union(*direct.values()) - direct[engine]
    source = '\n'.join(without_comments(p.read_text(encoding='utf-8-sig'))
                       for p in sorted(native.glob('*.inc')) if p.name not in skip)
    return set(re.findall(r'\b\w+\b', source))


def compiled_members(lines, tables):
    """Identify table reads and member-pointer template instantiations in GCC GIMPLE."""
    # Locations refer to the adapters, not inline helpers defined by the SDK.
    # For some templates the pointer appears only in the function signature.
    members = set()
    templates = set()
    for line in lines:
        if re.search(r'sciter_\w+\.inc:\d+:\d+\]', line):
            members.update(re.findall(r'->(\w+)\b', line))
        if line.startswith(' ') and '{anonymous}::' in line and '&_ISciterAPI::' in line:
            templates.update(re.findall(r'&_ISciterAPI::(\w+)\b', line))
    found = {}
    for table, names in tables.items():
        direct = set(names) & members
        indirect = set(names) & templates if table == 'api' else set()
        if not direct and not indirect:
            raise ValueError(f'No compiled references for Sciter {table}, check GCC dump format')
        found[table] = {'memberRead': sorted(direct), 'templateArgument': sorted(indirect),
                        'noReference': sorted(set(names) - direct - indirect)}
    return found


def compile_references(source, sdk, include, engine, tables):
    adapter = source / 'native' / f'sciter_{engine}.cpp'
    with tempfile.TemporaryDirectory(prefix='sciter-references-') as work:
        dump = Path(work) / 'adapter.gimple'
        args = ['g++', '-std=c++17', '-O1', '-I', str(sdk), '-I', str(include),
                '-I', str(source / 'include'), '-c', str(adapter),
                '-fdump-tree-gimple-lineno=' + dump.as_posix(), '-o', str(Path(work) / 'adapter.o')]
        subprocess.run(args, check=True, timeout=1800)
        with dump.open(encoding='utf-8', errors='replace') as lines:
            evidence = compiled_members(lines, tables)
    return {'compiler': subprocess.check_output(['g++', '-dumpfullversion'], encoding='ascii').strip(),
            'adapterSha256': digest(adapter), 'tables': evidence}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--sdk', required=True, type=Path, help='SDK include directory with legacy and standard')
    parser.add_argument('--source', type=Path, default=ROOT)
    parser.add_argument('--runtime', type=Path, help='staged DLL or shared object')
    parser.add_argument('--generate', type=Path, help='directory for the two generated C++ probes')
    parser.add_argument('--measure', type=Path, help='directory with the two probe results')
    parser.add_argument('--compile-references', type=Path, metavar='RUNTIME_INCLUDE',
                        help='Compile each adapter with GCC and inspect table member references')
    parser.add_argument('--output', type=Path)
    args = parser.parse_args()
    controls = {name: control_ids(args.sdk / name / 'sciter-x-dom.h') for name in ENGINES}
    result = {'bridge': check_bridge(args.source, args.runtime),
              'controlConstants': verify_controls(controls, args.source),
              'scope': 'SCFN names in three pinned headers per SDK. Shared includes contain both source branches. '
                       'Non-null pointers and textual references do not prove mapping or behavior.',
              'engines': {}}
    if args.compile_references:
        result['compilerScope'] = ('GCC GIMPLE member reads in adapter includes and API template arguments. '
                                   'A guard may read a slot without calling it. No assertion of runtime coverage.')
    for engine in ENGINES:
        identifiers = source_identifiers(args.source / 'native', engine)
        folder = args.sdk / engine
        tables = {table: declarations(folder / header) for table, header in TABLES.items()}
        if args.generate:
            args.generate.mkdir(parents=True, exist_ok=True)
            (args.generate / f'{engine}.cpp').write_text(probe(engine, tables), encoding='utf-8', newline='\n')
        states = measurements(args.measure / f'{engine}.txt', engine, tables) if args.measure else {}
        out = result['engines'][engine] = {
            'headersSha256': {name: digest(folder / name) for name in [*TABLES.values(), 'sciter-x-dom.h']},
            'controlIds': len(controls[engine]), 'tables': {}}
        if args.compile_references:
            refs = compile_references(args.source, args.sdk, args.compile_references, engine, tables)
            out['compilerReferences'] = refs
            for table, entries in refs['tables'].items():
                absent = [name for name in entries['noReference'] if states.get((table, name)) == 'available']
                if absent:
                    print(engine, table, 'available without compiled reference', absent)
        for table, names in tables.items():
            groups = {}
            for name in names:
                state = states.get((table, name), 'unmeasured')
                key = 'mentioned' if name in identifiers else 'unmentioned'
                groups.setdefault(state, {'mentioned': [], 'unmentioned': []})[key].append(name)
            out['tables'][table] = groups
            print(engine, table, {s: (len(d['mentioned']), len(d['unmentioned'])) for s, d in groups.items()})
    if args.output:
        args.output.write_text(json.dumps(result, indent=2, sort_keys=True) + '\n', encoding='utf-8')
    print(result['bridge'], result['controlConstants'])


if __name__ == '__main__':
    main()
