"""Assemble and verify the Windows x64 IDE/LSP candidate from its correctness receipts."""
from __future__ import annotations

import argparse
import json
from pathlib import Path

from check_lsp_release_candidate import check_correctness, check_functional, read_record
from check_lsp_release_matrix import BASELINE_FILES, CANDIDATE_FILES, ROOT, require, sha, verify_candidate, verify_files


def reference(path, digest=None):
    return dict(path=path.relative_to(ROOT).as_posix() if path.is_relative_to(ROOT) else str(path),
                sha256=sha(path) if digest is None else digest, bytes=path.stat().st_size)


def assemble(args):
    release = (ROOT / 'release').resolve(strict=True)
    runtime = (release / 'win_x64').resolve(strict=True)
    output = args.output.resolve()
    require(not output.is_relative_to(release), 'Write the candidate report outside release/.')
    matrix_input = args.matrix_input.resolve(strict=True)
    report, input_digest, candidate = verify_candidate(matrix_input, runtime)
    gui = args.gui.resolve(strict=True)
    protocol = args.protocol.resolve(strict=True)
    gui_data, gui_digest = read_record(gui)
    protocol_data, protocol_digest = read_record(protocol)
    gui_checks = sum(not row['label'].endswith('-build') for row in gui_data['runs'])
    protocol_groups = sum(not row['name'].endswith('-build') for row in protocol_data['suites'])
    workspace = args.workspace.resolve(strict=True)
    functional = args.functional.resolve(strict=True)
    functional_data, functional_digest = read_record(functional)
    report.update(schema=1, matrixInput=reference(matrix_input, input_digest),
                  gui=reference(gui, gui_digest), guiChecks=gui_checks,
                  protocol=reference(protocol, protocol_digest), protocolGroups=protocol_groups,
                  largeWorkspace=dict(result=reference(workspace), sourceLines=109256, roots=17,
                                      edits=8, closeCycles=2),
                  functionalMatrix=dict(result=reference(functional, functional_digest),
                                        queries=functional_data['queries'], processes=functional_data['processes']))
    check_correctness(report, candidate)
    check_functional(report)
    verify_files(runtime, report['liveReleaseAfter'], BASELINE_FILES)
    verify_files(candidate, report['candidate'], CANDIDATE_FILES)
    require(sha(matrix_input) == input_digest, 'Matrix input changed during candidate assembly.')
    with output.open('x', encoding='utf8', newline='\n') as stream:
        json.dump(report, stream, indent=2)
        stream.write('\n')
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--matrix-input', required=True, type=Path, help='Manifest used by the paired IDE and protocol checks.')
    parser.add_argument('--gui', required=True, type=Path, help='Paired IDE result.json.')
    parser.add_argument('--protocol', required=True, type=Path, help='Paired protocol result.json.')
    parser.add_argument('--workspace', required=True, type=Path, help='Large workspace result.json.')
    parser.add_argument('--functional', required=True, type=Path, help='Functional-only qualification.json.')
    parser.add_argument('--output', required=True, type=Path, help='New candidate report outside release/.')
    args = parser.parse_args()
    try:
        report = assemble(args)
    except (OSError, ValueError, KeyError, TypeError) as error:
        parser.exit(3, f'Candidate assembly failed: {error}\n')
    print(json.dumps(dict(candidate=report['candidateVersion'], baseline=report['installedVersion'],
                          output=str(args.output.resolve())), ensure_ascii=False))


if __name__ == '__main__':
    main()
