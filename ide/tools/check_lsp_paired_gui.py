"""Replay IDE/LSP native checks with the exact GUI, SDK, and server candidate."""
from __future__ import annotations

import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys

from check_lsp_release_matrix import BASELINE_FILES, ROOT, read_json, require, sha, verify_candidate
from check_lsp_module_semantics import source as module_source
from gui_render_receipt import rendered_at_least


FIXTURES = {
    'references_view_test': ('', 'implementations'),
    'catalog_view_test': ('',),
    'completion_view_test': ('',),
    'definition_view_test': ('type-facts',),
    'input_test': ('',),
    'automatic_diagnostics_view_test': ('',),
    'formatting_view_test': ('', '--manual'),
    'call_hierarchy_view_test': ('', '--manual'),
}
PAIR = ('xlang_ide.exe', 'xlang_ide_xge.dll', 'xlang-ls.exe')
INLAY_FLAG = '-DXIDE_ENABLE_XUI_INLAYS=1'


def hashes(directory, names):
    return {name: sha(directory / name) for name in names}


def checked_run(receipt, label, command, out, runtime, env, timeout=180):
    argv = list(map(str, command))
    log = out / (label + '.log')
    with log.open('xb') as stream:
        process = subprocess.run(argv, cwd=runtime, env=env, stdout=stream, stderr=subprocess.STDOUT,
                                 timeout=timeout, check=False)
    receipt['runs'].append(dict(label=label, argv=argv, exit=process.returncode, logSha256=sha(log)))
    output = log.read_bytes()
    require(process.returncode == 0, f'{label} exited {process.returncode}. See {log}.')
    print(f'{label} passed', flush=True)
    return output


def run(args):
    release = (ROOT / 'release/win_x64').resolve(strict=True)
    report, digest, candidate = verify_candidate(args.candidate_report.resolve(strict=True), release,
                                                 args.candidate_dir)
    meta = read_json(candidate / 'gui-candidate-build-inputs.json')
    frozen = args.source_root.resolve(strict=True) / 'ide'
    inputs = {Path(path): expected for path, expected in meta['inputs'].items()}
    require((frozen / 'src/ui/language_view.c') in inputs, 'Use the IDE source tree bound by the build receipt.')
    require(all(sha(path) == expected for path, expected in inputs.items()), 'GUI build inputs changed.')
    fixtures = dict(FIXTURES)
    if report.get('typeHierarchyGuiRequired'):
        fixtures['call_hierarchy_view_test'] += ('--types', '--types-manual')
    if INLAY_FLAG in meta['flags']:
        fixtures['inlay_view_test'] = ('',)
    if frozen / 'src/ui/language_selection.inc' in inputs:
        fixtures['selection_view_test'] = ('', '--manual')
    if report.get('signatureHelpGuiRequired'):
        fixtures['signature_view_test'] = ('',)
        fixtures['signature_frame_test'] = ('',)
    resources = meta['resources'] if isinstance(meta['resources'], list) else [meta['resources']]
    tested = {Path(path): sha(Path(path)) for path in (*meta['objects'], *resources, meta['libraries'][0])}
    fixture_sources = {name: frozen / 'tests' / (name + '.c') for name in fixtures}
    fixture_hashes = {name: sha(path) for name, path in fixture_sources.items()}

    out = args.output.resolve()
    require(not out.is_relative_to(ROOT / 'release'), 'Place GUI validation output outside release/.')
    runtime = out / 'runtime'
    runtime.mkdir(parents=True)
    tmp = out / 'tmp'
    tmp.mkdir()
    env = dict(os.environ, TEMP=str(tmp), TMP=str(tmp))
    receipt = dict(status='failed', runtime=str(runtime), liveReleaseBefore=hashes(release, BASELINE_FILES),
                   candidate=report['candidate'], inputReportSha256=digest, runs=[],
                   testSources=fixture_hashes, linkInputs={str(path): value for path, value in tested.items()})

    def check(label, command, timeout=180):
        return checked_run(receipt, label, command, out, runtime, env, timeout)

    try:
        for name in BASELINE_FILES:
            shutil.copy2((candidate if name in PAIR else release) / name, runtime / name)
        for name in ('data', 'include'):
            shutil.copytree(release / name, runtime / name)
        defaults = release / 'option/defaults'
        if defaults.is_dir():
            shutil.copytree(defaults, runtime / 'option/defaults')
        catalog = args.catalog.resolve(strict=True)
        check('catalog-publish-build', [sys.executable, '-B', ROOT / 'ide/tools/catalog_publish.py',
              '--pair', catalog, '--data', runtime / 'data', '--work', out / 'catalog-transactions'])
        names = ('commands.json', 'catalog-sources/index.json')
        receipt['catalog'] = hashes(runtime / 'data', names)
        require(receipt['catalog'] == hashes(catalog, names), 'The isolated runtime has different catalog inputs.')
        receipt['isolatedRuntimeBefore'] = hashes(runtime, BASELINE_FILES)

        for extension, content in (('c', 'int main(void){ return 0; }\n'),
                                   ('xl', 'func main(...) as int\n return 0\nend\n')):
            document = out / ('smoke.' + extension)
            document.write_text(content, encoding='utf-8')
            picture = out / (extension + '.png')
            output = check('render-' + extension, [runtime / 'xlang_ide.exe', '--hidden', '--frames', '24',
                           '--no-session', '--settings', out / (extension + '-settings.json'),
                           '--session-root', out / (extension + '-session'),
                           '--diagnostic-root', out / (extension + '-diag'), '--compiler', runtime / 'xl.exe',
                           '--open-file', document, '--screenshot', picture])
            require(rendered_at_least(output.decode('utf-8', errors='replace'), 24) and
                    picture.read_bytes().startswith(b'\x89PNG\r\n\x1a\n'), 'Bounded IDE render did not produce a PNG.')

        compiler = Path(meta['compiler'])
        toolchain = frozen / 'tests/toolchain_program'
        fake = runtime / 'xide_toolchain_program.exe'
        resource = out / 'toolchain.res.o'
        check('legacy-driver-resource-build', [compiler.with_name('windres.exe'),
              toolchain.with_suffix('.rc'), '-O', 'coff', '-o', resource])
        check('legacy-driver-build', [compiler, '-std=c11', '-Wall', '-Wextra', '-Werror', '-O2',
              toolchain.with_suffix('.c'), resource, '-lshell32', '-o', fake])

        if 'signature_frame_test' in fixtures:
            signature_input = out / 'signature-frame.xl'
            helpers = module_source(128, 0, False).split('export func compute(', 1)[0]
            signature_input.write_text(helpers +
                'func choose(int left,string right) as int\n return left\nend\n'
                'func choose(string left,string right) as int\n return 0\nend\n'
                'func main(...) as int\n return choose(7, "hello")\nend\n',
                encoding='utf-8', newline='')
            receipt['signatureFrameSourceSha256'] = sha(signature_input)

        for name, modes in fixtures.items():
            executable = runtime / (name + '.exe')
            units = meta['objects']
            if name not in ('input_test', 'catalog_view_test'):
                completion_fixtures = ('completion_view_test', 'signature_view_test', 'signature_frame_test')
                embedded = 'src_ui_completion_view.c.o' if name in completion_fixtures else 'src_ui_language_view.c.o'
                units = [part for part in units if Path(part).name != embedded]
                require(len(units) == len(meta['objects']) - 1, f'Expected one embedded fixture object for {name}.')
            check(name + '-build', [compiler, *meta['flags'], fixture_sources[name], *units, *resources,
                  *meta['libraries'], '-o', executable])
            for mode in modes:
                label = name + ('-' + mode.lstrip('-') if mode else '')
                if name == 'catalog_view_test':
                    command = [executable]
                else:
                    case = out / label
                    case.mkdir()
                    command = [executable, case]
                    if name != 'input_test':
                        command.append(runtime / 'xl.exe')
                    if name == 'completion_view_test':
                        command.append(fake)
                    if name == 'signature_frame_test':
                        command += [signature_input, '2', '0', 'raw']
                    if mode:
                        command.append(mode)
                result = check(label, command)
                require((name + ' passed:').encode() in result, f'{label} did not reach its fixture acceptance.')

        require(all(sha(path) == value for path, value in {**inputs, **tested}.items()) and
                fixture_hashes == {name: sha(path) for name, path in fixture_sources.items()},
                'GUI validation inputs changed.')
        if 'signature_frame_test' in fixtures:
            require(sha(signature_input) == receipt['signatureFrameSourceSha256'],
                    'The signature frame input changed during validation.')
        installed_pair = {**receipt['liveReleaseBefore'], **{name: report['candidate'][name] for name in PAIR}}
        require(receipt['isolatedRuntimeBefore'] == hashes(runtime, BASELINE_FILES) == installed_pair,
                'The isolated runtime does not match the candidate and engine.')
        verify_candidate(args.candidate_report.resolve(strict=True), release, candidate)
        require(sha(args.candidate_report) == digest, 'The candidate input report changed.')
        receipt['status'] = 'passed'
    finally:
        receipt['liveReleaseAfter'] = hashes(release, BASELINE_FILES)
        (out / 'result.json').write_text(json.dumps(receipt, indent=2) + '\n', encoding='utf-8')
    return receipt


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--candidate-report', type=Path, required=True)
    parser.add_argument('--candidate-dir', type=Path)
    parser.add_argument('--source-root', type=Path, required=True, help='Source root used to build the candidate')
    parser.add_argument('--catalog', type=Path, required=True, help='Command catalog pair for the installed engine')
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    try:
        receipt = run(args)
    except (OSError, ValueError, KeyError, subprocess.TimeoutExpired) as error:
        parser.exit(1, f'Paired GUI validation failed: {error}\n')
    print(json.dumps(dict(status=receipt['status'],
                          checks=sum(not row['label'].endswith('-build') for row in receipt['runs']))))


if __name__ == '__main__':
    main()
