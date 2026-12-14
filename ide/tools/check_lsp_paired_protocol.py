"""Run the Windows stdio acceptance suite against the paired IDE and language server."""
from __future__ import annotations

import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys

from check_lsp_release_matrix import (
    ANALYSIS_BASELINE_FILES, BASELINE_FILES, CANDIDATE_FILES, ROOT, read_json, require, sha, verify_candidate, verify_files,
)
from lsp_profile_inputs import runtime_programs


PROTOCOL_SUITES = tuple((
    'stdio_entry namespace_completion workspace_references reference_proofs references workspace_symbol_frames '
    'workspace_symbols workspace_symbol_navigation workspace_symbol_refresh workspace_analysis_reuse analysis_lease '
    'workspace_folders analysis_configuration workspace_files prepare_rename standard_rename rename_candidate '
    'field_bindings generic_navigation properties native_completion native_analysis automatic_diagnostics '
    'semantic_tokens semantic_color signature_help folding highlights document_symbols native_selection '
    'definition_proofs input_state completion_import_errors imported_cursor_syntax frontend_cancel persistent_ir '
    'ir_node_view formatting edit_cycles diagnostic_pull workspace_diagnostics code_actions call_hierarchy '
    'type_definition implementation module_semantics inlay_hints incremental index_capacity automatic_workspace '
    'currency'
).split())
DECODER_BUILD = 'semantic_color_result_test-build'


def paired_suites(selection_required, type_hierarchy_required=False, candidate_version=None):
    suites = (*PROTOCOL_SUITES, 'selection') if selection_required else PROTOCOL_SUITES
    if type_hierarchy_required:
        suites += ('type_hierarchy',)
    # Historical receipts retain the suite list supported by that server.
    version = tuple(map(int, candidate_version.split('.'))) if candidate_version else ()
    if version >= (0, 138):
        suites += ('declaration',)
    if version >= (0, 139):
        suites += ('open_call',)
    if version >= (0, 140):
        suites += ('empty_argument',)
    if version >= (0, 141):
        suites += ('operand_verification',)
    if version >= (0, 142):
        suites += ('empty_expression',)
    if version >= (0, 143):
        suites += ('document_link',)
    if version >= (0, 144):
        suites += ('import_recovery',)
    if version >= (0, 146):
        suites += ('condition_completion',)
    if version >= (0, 147):
        suites += ('collection_completion',)
    if version >= (0, 150):
        suites += ('statement_completion', 'assignment_completion')
    if version >= (0, 151):
        suites += ('completion_overflow',)
    if version >= (0, 153):
        suites += ('member_assignment',)
    if version >= (0, 154):
        suites += ('property_completion',)
    if version >= (0, 155):
        suites += ('indexed_property',)
    if version >= (0, 156):
        suites += ('property_arguments',)
    if version >= (0, 157):
        suites += ('word_projection',)
    if version >= (0, 158):
        suites += ('signature_overloads',)
    if version >= (0, 159):
        suites += ('indexed_signature',)
    if version >= (0, 160):
        suites += ('signature_suffix',)
    if version >= (0, 161):
        suites += ('protocol_methods',)
    if version >= (0, 162):
        suites += ('protocol_properties',)
    if version >= (0, 163):
        suites += ('callee_recovery',)
    if version >= (0, 164):
        suites += ('enum_members',)
    if version >= (0, 165):
        suites += ('enum_signature',)
    if version >= (0, 166):
        suites += ('type_display',)
    if version >= (0, 167):
        suites += ('builtin_members',)
    if version >= (0, 168):
        suites += ('container_members',)
    if version >= (0, 169):
        suites += ('string_members',)
    if version >= (0, 170):
        suites += ('channel_members',)
    if version >= (0, 171):
        suites += ('channel_async',)
    if version >= (0, 172):
        suites += ('class_display',)
    if version >= (0, 173):
        suites += ('future_members',)
    if version >= (0, 174):
        suites += ('inlay_bindings',)
    if version >= (0, 175):
        suites += ('inlay_types',)
    if version >= (0, 176):
        suites += ('inlay_parameters',)
    if version >= (0, 177):
        suites += ('initializer_verification',)
    return suites


def check_protocol_runs(protocol, receipt, input_digest, baseline, sdk_digest, *,
                        selection_required=False, type_hierarchy_required=False, candidate_version=None):
    require(protocol['inputReportSha256'] == input_digest and
            protocol['liveReleaseBefore'] == baseline and
            all(protocol['liveReleaseAfter'].get(name) == baseline[name] for name in ANALYSIS_BASELINE_FILES),
            'The stdio run belongs to a different candidate input or installed runtime.')
    suites = protocol['suites']
    expected = paired_suites(selection_required, type_hierarchy_required, candidate_version)
    require(tuple(row['name'] for row in suites) == (DECODER_BUILD, *expected),
            'The paired protocol suite is incomplete or out of order.')
    decoder = receipt.parent / 'decoder'
    require(sha(decoder / 'semantic_color_result_test.exe') == protocol['decoderSha256'] and
            sha(decoder / 'xlang_ide_xge.dll') == protocol['decoderSdkSha256'] == sdk_digest,
            'The semantic color decoder or its matched XGE binary changed.')
    for row in suites:
        log = receipt.parent / (row['name'] + '.log')
        require(sha(log) == row['logSha256'], f'The paired protocol log changed: {log}')


def run(args):
    runtime = (ROOT / 'release/win_x64').resolve(strict=True)
    report_path = args.candidate_report.resolve(strict=True)
    report, digest, candidate = verify_candidate(report_path, runtime, args.candidate_dir)
    baseline = report['liveReleaseAfter']
    meta = read_json(candidate / 'gui-candidate-build-inputs.json')
    frozen = args.source_root.resolve(strict=True) / 'ide'
    inputs = {Path(path): identity for path, identity in meta['inputs'].items()}
    require(frozen / 'src/services/semantic_color_result.c' in inputs,
            'Use the IDE source tree bound by the build receipt.')
    require(all(sha(path) == identity for path, identity in inputs.items()), 'GUI build inputs changed.')

    decoder_source = frozen / 'tests/semantic_color_result_test.c'
    resources = meta['resources'] if isinstance(meta['resources'], list) else [meta['resources']]
    link_files = (meta['compiler'], *meta['objects'], *resources, meta['libraries'][0], decoder_source)
    linked = {str(path): sha(Path(path)) for path in link_files}
    output = args.output.resolve()
    require(not output.is_relative_to(ROOT / 'release'), 'Place protocol evidence outside release/.')
    output.mkdir(parents=True)
    temp = output / 'tmp'
    temp.mkdir()
    env = dict(os.environ, TMP=str(temp), TEMP=str(temp))
    receipt = dict(status='failed', inputReportSha256=digest, serverSha256=report['candidate']['xlang-ls.exe'],
                   suites=[], passed=0, liveReleaseBefore=baseline, linkInputs=linked)

    def check(name, argv):
        command = list(map(str, argv))
        log = output / (name + '.log')
        with log.open('xb') as stream:
            process = subprocess.run(command, cwd=runtime, env=env, stdout=stream, stderr=subprocess.STDOUT,
                                     check=False, timeout=480)
        receipt['suites'].append(dict(name=name, command=command, exit=process.returncode, logSha256=sha(log)))
        receipt['passed'] += int(process.returncode == 0)
        print(f'{name} {"passed" if process.returncode == 0 else "failed"}', flush=True)
        return process.returncode == 0

    try:
        decoder_directory = output / 'decoder'
        decoder_directory.mkdir()
        decoder = decoder_directory / 'semantic_color_result_test.exe'
        sdk = decoder_directory / 'xlang_ide_xge.dll'
        shutil.copy2(candidate / sdk.name, sdk)
        receipt['decoderSdkSha256'] = sha(sdk)
        require(receipt['decoderSdkSha256'] == report['candidate'][sdk.name], 'Decoder XGE copy differs.')
        built = check(DECODER_BUILD, [meta['compiler'], *meta['flags'], decoder_source, *meta['objects'],
                                     *resources, *meta['libraries'], '-o', decoder])
        require(built, f'Semantic color decoder failed to link. See {output / (DECODER_BUILD + ".log")}.')
        receipt['decoderSha256'] = sha(decoder)
        programs = dict(server=dict(path=candidate / 'xlang-ls.exe', sha256=receipt['serverSha256']))
        with runtime_programs(programs, runtime) as active:
            for name in paired_suites(frozen / 'src/ui/language_selection.inc' in inputs,
                                      report.get('typeHierarchyGuiRequired', False), report['candidateVersion']):
                script = Path(__file__).with_name(f'check_lsp_{name}.py')
                command = [sys.executable, '-X', 'utf8', '-B', script,
                           '--server', active['server']['path'], '--output', output / name]
                if name in ('stdio_entry', 'edit_cycles', 'incremental'):
                    command += ['--compiler', runtime / 'xl.exe']
                if name in ('signature_help', 'frontend_cancel'):
                    command += ['--expect-server-version', report['candidateVersion']]
                if name == 'ir_node_view' and args.expect_shared_nodes:
                    command += ['--expect-shared-nodes']
                if name == 'semantic_color':
                    command += ['--decoder', decoder, '--decoder-sdk-sha256', receipt['decoderSdkSha256']]
                check(name, command)
        require(receipt['passed'] == len(receipt['suites']), 'One or more paired stdio checks failed.')
        require(sha(decoder) == receipt['decoderSha256'] and sha(sdk) == receipt['decoderSdkSha256'],
                'The staged decoder inputs changed.')
        require(all(sha(path) == identity for path, identity in inputs.items()) and
                all(sha(Path(path)) == identity for path, identity in linked.items()),
                'Protocol validation inputs changed.')
        # The installed GUI can be rebuilt during stdio tests. These tests
        # use the candidate decoder and SDK, and the installed analysis runtime.
        verify_files(runtime, baseline, ANALYSIS_BASELINE_FILES)
        verify_files(candidate, report['candidate'], CANDIDATE_FILES)
        require(sha(report_path) == digest, 'Candidate input report changed.')
        receipt['status'] = 'passed'
    finally:
        receipt['liveReleaseAfter'] = {name: sha(runtime / name) for name in BASELINE_FILES}
        (output / 'result.json').write_text(json.dumps(receipt, indent=2) + '\n', encoding='utf-8')
    return receipt


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--candidate-report', type=Path, required=True)
    parser.add_argument('--candidate-dir', type=Path)
    parser.add_argument('--source-root', type=Path, required=True, help='Source root used to build the candidate.')
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--expect-shared-nodes', action='store_true')
    args = parser.parse_args()
    if os.name != 'nt':
        parser.error('Run the paired IDE protocol suite on Windows.')
    try:
        receipt = run(args)
    except (OSError, ValueError, KeyError, subprocess.TimeoutExpired) as error:
        parser.exit(1, f'Paired protocol validation failed: {error}\n')
    print(json.dumps(dict(status=receipt['status'], groups=len(receipt['suites']) - 1)))


if __name__ == '__main__':
    main()
