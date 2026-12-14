"""Own-process affinity and explicit background options must fail safely."""
import json
from contextlib import redirect_stdout
from io import StringIO
import os
import subprocess
import sys
import unittest
from itertools import count, product
from pathlib import Path, PureWindowsPath
from tempfile import TemporaryDirectory
from types import SimpleNamespace
from unittest.mock import Mock, patch
import benchmark_lsp_analysis as benchmark
import check_lsp_release_matrix as matrix
from benchmark_lsp_analysis import (CALIBRATION_POLICY, HOST_CPU_TIME_POLICY, Counters, ResourceFloorError,
                                    append_checkpoint, evaluate, summarize, validate_affinity_options,
                                    wait_for_pair_headroom)
from check_lsp_paired_protocol import DECODER_BUILD, PROTOCOL_SUITES, check_protocol_runs
from check_lsp_release_candidate import check_functional, check_matrix, check_sampling, check_workspace_coverage
from check_lsp_release_matrix import ANALYSIS_BASELINE_FILES, audit_matrix, sha
from inspect_lsp_calibration import analyze as inspect_calibration
from inspect_lsp_comparison import inspect as inspect_comparison
from lsp_functional_resume import load_prefix, pair_counts, verify_resume


class AffinityOptionTests(unittest.TestCase):
    def test_default_is_unchanged(self):validate_affinity_options(None,None,False)
    def test_disjoint_masks(self):validate_affinity_options(2,1,True)
    def test_both_masks_are_required(self):
        for pair in((2,None),(None,1)):
            with self.assertRaisesRegex(ValueError,'both positive'):validate_affinity_options(*pair,True)
    def test_masks_must_be_positive(self):
        for pair in((0,1),(-1,2),(True,2)):
            with self.assertRaisesRegex(ValueError,'positive'):validate_affinity_options(*pair,True)
    def test_overlap_is_rejected(self):
        with self.assertRaisesRegex(ValueError,'disjoint'):validate_affinity_options(3,1,True)
    def test_live_peer_mode_is_rejected(self):
        with self.assertRaisesRegex(ValueError,'isolated'):validate_affinity_options(2,1,False)


class PairHeadroomWaitTests(unittest.TestCase):
    def test_resamples_until_headroom_recovers(self):
        counters = SimpleNamespace(qualify=Mock(side_effect=[ResourceFloorError('low commit'), None]))
        readings = []
        with patch('benchmark_lsp_analysis.time.monotonic', side_effect=[0, 1]), \
             patch('benchmark_lsp_analysis.time.sleep') as sleep:
            wait_for_pair_headroom(counters, readings, 5, 10, 'fixture', 2)
        self.assertEqual(counters.qualify.call_count, 2)
        counters.qualify.assert_called_with(readings, 5, phase='pair-admission', case='fixture', pair=2)
        sleep.assert_called_once_with(5)

    def test_expiry_and_counter_failure_end_wait(self):
        for error, clock, delays in ((ResourceFloorError('low commit'), [0, 2, 3], 1),
                                     (OSError('counter failed'), [0], 0)):
            counters = SimpleNamespace(qualify=Mock(side_effect=error))
            with patch('benchmark_lsp_analysis.time.monotonic', side_effect=clock), \
                 patch('benchmark_lsp_analysis.time.sleep') as sleep, self.assertRaises(type(error)):
                wait_for_pair_headroom(counters, [], 5, 3, 'fixture', 0)
            self.assertEqual(sleep.call_count, delays)


class BenchmarkAdmissionTests(unittest.TestCase):
    def test_failed_resume_admission_preserves_the_prior_qualified_receipt(self):
        admitted = dict(phase='initial', requiredGiB=5, availableCommit=6 << 30, availablePhysical=8 << 30)
        rejected = dict(admitted, availableCommit=4 << 30)
        plan = dict(initialHeadroomGiB=5, resumeFrom={'retainedProcesses': 2})
        result = dict(error='ResourceFloorError(initial admission)', resources=[admitted],
                      resumeAdmission=[rejected], queries=[{}, {}], processes=[{}, {}])
        receipt = {}
        matrix.record_benchmark_failure(receipt, plan, result)
        self.assertEqual(receipt['status'], 'resource-preflight')
        self.assertEqual(receipt['benchmarkPreflight'], rejected)
        self.assertEqual((receipt['queries'], receipt['processes']), (2, 2))

    def test_in_run_resource_stop_remains_eligible_for_checkpoint_recovery(self):
        admitted = dict(phase='initial', requiredGiB=5, availableCommit=6 << 30, availablePhysical=8 << 30)
        later = dict(admitted, phase='query', requiredGiB=3, availableCommit=2 << 30)
        result = dict(error='ResourceFloorError(query)', resources=[admitted, later], queries=[{}], processes=[{}])
        receipt = {}
        matrix.record_benchmark_failure(receipt, dict(initialHeadroomGiB=5), result)
        self.assertEqual(receipt['status'], 'benchmark-failed')
        self.assertNotIn('benchmarkPreflight', receipt)

    def test_stdio_admission_ignores_only_installed_gui_changes(self):
        with TemporaryDirectory() as directory:
            root = Path(directory)
            runtime, candidate = root / 'runtime', root / 'candidate'
            runtime.mkdir()
            candidate.mkdir()
            for names, target in ((matrix.BASELINE_FILES, runtime), (matrix.CANDIDATE_FILES[:-1], candidate)):
                for name in names:
                    (target / name).write_text(target.name + name, encoding='utf8')
            expected = {name: sha(candidate / name) for name in matrix.CANDIDATE_FILES[:-1]}
            metadata = candidate / 'gui-candidate-build-inputs.json'
            metadata.write_text(json.dumps(dict(
                languageServerSha256=expected['xlang-ls.exe'], outputs={'xlang_ide': expected['xlang_ide.exe']},
                runtimeLibrary={'sdkDllSha256': expected['xlang_ide_xge.dll']}, cLspEnabled=False)), encoding='utf8')
            expected[metadata.name] = sha(metadata)
            report = root / 'pair.json'
            report.write_text(json.dumps(dict(platform='win_x64', candidateDirectory=str(candidate), candidate=expected,
                liveReleaseAfter={name: sha(runtime / name) for name in matrix.BASELINE_FILES})), encoding='utf8')

            for name in ('xlang_ide.exe', 'xlang_ide_xge.dll'):
                (runtime / name).write_bytes(b'rebuilt installed GUI')
            matrix.verify_candidate(report, runtime, analysis_only=True)
            with self.assertRaisesRegex(ValueError, 'xlang_ide'):
                matrix.verify_candidate(report, runtime)
            before = (runtime / 'xlc.dll').read_bytes()
            (runtime / 'xlc.dll').write_bytes(b'changed compiler')
            with self.assertRaisesRegex(ValueError, 'xlc.dll'):
                matrix.verify_candidate(report, runtime, analysis_only=True)
            (runtime / 'xlc.dll').write_bytes(before)
            (candidate / 'xlang_ide_xge.dll').write_bytes(b'changed candidate SDK')
            with self.assertRaisesRegex(ValueError, 'xlang_ide_xge.dll'):
                matrix.verify_candidate(report, runtime, analysis_only=True)

class CheckpointTests(unittest.TestCase):
    def test_each_checkpoint_appends_only_new_rows(self):
        record = dict(resources=[{'phase': 'initial'}], queries=[], cpuQueries=[], processes=[])
        positions = dict.fromkeys(record, 0)
        with TemporaryDirectory() as directory:
            path = Path(directory) / 'checkpoint.jsonl'
            append_checkpoint(path, record, positions)
            prefix = path.read_bytes()
            record['queries'].append({'value': '初回'})
            record['processes'].append({'exit': 0})
            append_checkpoint(path, record, positions)
            append_checkpoint(path, record, positions)
            self.assertTrue(path.read_bytes().startswith(prefix))
            rows = [json.loads(line) for line in path.read_bytes().splitlines()]
            self.assertEqual(rows, [{'resources': record['resources']},
                                    {name: record[name] for name in ('queries', 'processes')}])

    def test_write_failure_keeps_the_pending_rows(self):
        record, positions = {'queries': [{'phase': 'cold'}]}, {'queries': 0}
        with TemporaryDirectory() as directory:
            path = Path(directory) / 'missing' / 'checkpoint.jsonl'
            with self.assertRaises(FileNotFoundError):
                append_checkpoint(path, record, positions)
            self.assertEqual(positions['queries'], 0)
            path.parent.mkdir()
            append_checkpoint(path, record, positions)
            self.assertEqual(json.loads(path.read_bytes()), record)
            self.assertEqual(positions['queries'], 1)


@unittest.skipUnless(os.name=='nt','Windows process affinity backend')
class WindowsAffinityTests(unittest.TestCase):
    def setUp(self):self.counters=Counters();self.original=self.counters.affinity()
    def tearDown(self):
        self.counters.set_affinity(self.original['processMask'])
        self.assertEqual(self.counters.affinity(),self.original)
    def test_current_process_mask_is_verified_and_restored(self):
        bit=self.original['processMask']&-self.original['processMask']
        value=self.counters.set_affinity(bit);self.assertEqual(value['before'],self.original);self.assertEqual(value['after']['processMask'],bit)
    def test_invalid_masks_do_not_change_process(self):
        for value in(0,-1,True,1<<self.original['systemMask'].bit_length()):
            with self.assertRaisesRegex(ValueError,'positive subset'):self.counters.set_affinity(value)
            self.assertEqual(self.counters.affinity(),self.original)
    def test_owned_child_can_use_cores_outside_inherited_driver_mask(self):
        bits=[1<<i for i in range(self.original['processMask'].bit_length())if self.original['processMask']&(1<<i)]
        if len(bits)<2:self.skipTest('two allowed logical CPUs required')
        self.counters.set_affinity(bits[0]);child=None
        try:
            child=subprocess.Popen([sys.executable,'-c','import time;time.sleep(30)'],stdout=subprocess.PIPE,stderr=subprocess.PIPE)
            client=SimpleNamespace(process=child);value=self.counters.set_affinity(bits[-1],client);self.assertEqual(value['after']['processMask'],bits[-1])
        finally:
            if child is not None:child.kill();child.communicate(timeout=10)


class WorkspaceReceiptTests(unittest.TestCase):
    def setUp(self):
        stores = dict(moduleStore={}, entityStore={})
        changed = dict(captured=1, reused=16)
        self.result = dict(roots=17, closeCycles=2, closedStores=stores,
                           repeatedClose=[dict(cycle=2, stores=stores)],
                           memberEdits=[dict(member='unit_12', phase=phase, work=dict(changed))
                                        for phase in range(2)])
        self.expected = dict(closeCycles=2, edits=2)

    def test_counts_recorded_close_cycles_and_distinct_edits(self):
        check_workspace_coverage(self.result, self.expected)

    def test_cache_fields_cannot_stand_in_for_a_second_close(self):
        self.result['repeatedClose'].clear()
        with self.assertRaisesRegex(ValueError, 'incomplete close cycles'):
            check_workspace_coverage(self.result, self.expected)

    def test_repeated_close_must_identify_the_actual_cycle(self):
        self.result['repeatedClose'][0]['cycle'] = 3
        with self.assertRaisesRegex(ValueError, 'incomplete close cycles'):
            check_workspace_coverage(self.result, self.expected)

    def test_duplicate_or_full_rebuild_edit_does_not_count(self):
        last = self.result['memberEdits'][1]
        last['phase'] = 0
        with self.assertRaisesRegex(ValueError, 'incomplete member edits'):
            check_workspace_coverage(self.result, self.expected)
        last.update(phase=1, work=dict(captured=17, reused=0))
        with self.assertRaisesRegex(ValueError, 'incomplete member edits'):
            check_workspace_coverage(self.result, self.expected)


class PairedProtocolReceiptTests(unittest.TestCase):
    def setUp(self):
        temporary = TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.directory = Path(temporary.name)
        decoder = self.directory / 'decoder'
        decoder.mkdir()
        self.sdk = decoder / 'xlang_ide_xge.dll'
        self.sdk.write_bytes(b'matched SDK')
        self.sdk_digest = sha(self.sdk)
        executable = decoder / 'semantic_color_result_test.exe'
        executable.write_bytes(b'test decoder')
        self.baseline = {**{name: 'analysis hash' for name in ANALYSIS_BASELINE_FILES},
                         'xlang_ide.exe': 'old installed GUI', 'xlang_ide_xge.dll': 'old installed SDK'}
        self.protocol = dict(inputReportSha256='test input', liveReleaseBefore=self.baseline,
                             liveReleaseAfter=self.baseline, decoderSha256=sha(executable),
                             decoderSdkSha256=self.sdk_digest, suites=[])
        for name in (DECODER_BUILD, *PROTOCOL_SUITES):
            log = self.directory / (name + '.log')
            log.write_text(name, encoding='utf8')
            self.protocol['suites'].append(dict(name=name, logSha256=sha(log)))

    def check(self, version=None):
        check_protocol_runs(self.protocol, self.directory / 'result.json', 'test input', self.baseline,
                            self.sdk_digest, candidate_version=version)

    def test_paired_protocol_requires_versioned_declaration_and_call_suites(self):
        self.check('0.137')
        for version in ('0.138', '0.1000', '1.0'):
            with self.subTest(version=version), self.assertRaisesRegex(ValueError, 'incomplete or out of order'):
                self.check(version)
        log = self.directory / 'declaration.log'
        log.write_text('passed', encoding='utf8')
        self.protocol['suites'].append(dict(name='declaration', logSha256=sha(log)))
        self.check('0.138')
        with self.assertRaisesRegex(ValueError, 'incomplete or out of order'):
            self.check('0.139')
        log = self.directory / 'open_call.log'
        log.write_text('passed', encoding='utf8')
        self.protocol['suites'].append(dict(name='open_call', logSha256=sha(log)))
        self.check('0.139')
        with self.assertRaisesRegex(ValueError, 'incomplete or out of order'):
            self.check('0.140')
        log = self.directory / 'empty_argument.log'
        log.write_text('passed', encoding='utf8')
        self.protocol['suites'].append(dict(name='empty_argument', logSha256=sha(log)))
        self.check('0.140')
        with self.assertRaisesRegex(ValueError, 'incomplete or out of order'):
            self.check('0.141')
        log = self.directory / 'operand_verification.log'
        log.write_text('passed', encoding='utf8')
        self.protocol['suites'].append(dict(name='operand_verification', logSha256=sha(log)))
        self.check('0.141')
        with self.assertRaisesRegex(ValueError, 'incomplete or out of order'):
            self.check('0.142')
        log = self.directory / 'empty_expression.log'
        log.write_text('passed', encoding='utf8')
        self.protocol['suites'].append(dict(name='empty_expression', logSha256=sha(log)))
        self.check('0.142')
        with self.assertRaisesRegex(ValueError, 'incomplete or out of order'):
            self.check('0.143')
        log = self.directory / 'document_link.log'
        log.write_text('passed', encoding='utf8')
        self.protocol['suites'].append(dict(name='document_link', logSha256=sha(log)))
        self.check('0.143')
        with self.assertRaisesRegex(ValueError, 'incomplete or out of order'):
            self.check('0.144')
        log = self.directory / 'import_recovery.log'
        log.write_text('passed', encoding='utf8')
        self.protocol['suites'].append(dict(name='import_recovery', logSha256=sha(log)))
        self.check('0.144')
        self.check('0.145')
        with self.assertRaisesRegex(ValueError, 'incomplete or out of order'):
            self.check('0.146')
        log = self.directory / 'condition_completion.log'
        log.write_text('passed', encoding='utf8')
        self.protocol['suites'].append(dict(name='condition_completion', logSha256=sha(log)))
        self.check('0.146')
        with self.assertRaisesRegex(ValueError, 'incomplete or out of order'):
            self.check('0.147')
        log = self.directory / 'collection_completion.log'
        log.write_text('passed', encoding='utf8')
        self.protocol['suites'].append(dict(name='collection_completion', logSha256=sha(log)))
        for version in ('0.147', '0.149'):
            self.check(version)
        with self.assertRaisesRegex(ValueError, 'incomplete or out of order'):
            self.check('0.150')
        log = self.directory / 'statement_completion.log'
        log.write_text('passed', encoding='utf8')
        self.protocol['suites'].append(dict(name='statement_completion', logSha256=sha(log)))
        with self.assertRaisesRegex(ValueError, 'incomplete or out of order'):
            self.check('0.150')
        log = self.directory / 'assignment_completion.log'
        log.write_text('passed', encoding='utf8')
        self.protocol['suites'].append(dict(name='assignment_completion', logSha256=sha(log)))
        self.check('0.150')
        with self.assertRaisesRegex(ValueError, 'incomplete or out of order'):
            self.check('0.151')
        log = self.directory / 'completion_overflow.log'
        log.write_text('passed', encoding='utf8')
        self.protocol['suites'].append(dict(name='completion_overflow', logSha256=sha(log)))
        self.check('0.151')
        with self.assertRaisesRegex(ValueError, 'incomplete or out of order'):
            self.check('0.153')
        log = self.directory / 'member_assignment.log'
        log.write_text('passed', encoding='utf8')
        self.protocol['suites'].append(dict(name='member_assignment', logSha256=sha(log)))
        self.check('0.153')
        with self.assertRaisesRegex(ValueError, 'incomplete or out of order'):
            self.check('0.154')
        log = self.directory / 'property_completion.log'
        log.write_text('passed', encoding='utf8')
        self.protocol['suites'].append(dict(name='property_completion', logSha256=sha(log)))
        self.check('0.154')
        with self.assertRaisesRegex(ValueError, 'incomplete or out of order'):
            self.check('0.155')
        log = self.directory / 'indexed_property.log'
        log.write_text('passed', encoding='utf8')
        self.protocol['suites'].append(dict(name='indexed_property', logSha256=sha(log)))
        self.check('0.155')
        with self.assertRaisesRegex(ValueError, 'incomplete or out of order'):
            self.check('0.156')
        log = self.directory / 'property_arguments.log'
        log.write_text('passed', encoding='utf8')
        self.protocol['suites'].append(dict(name='property_arguments', logSha256=sha(log)))
        self.check('0.156')
        with self.assertRaisesRegex(ValueError, 'incomplete or out of order'):
            self.check('0.157')
        log = self.directory / 'word_projection.log'
        log.write_text('passed', encoding='utf8')
        self.protocol['suites'].append(dict(name='word_projection', logSha256=sha(log)))
        self.check('0.157')
        with self.assertRaisesRegex(ValueError, 'incomplete or out of order'):
            self.check('0.158')
        log = self.directory / 'signature_overloads.log'
        log.write_text('passed', encoding='utf8')
        self.protocol['suites'].append(dict(name='signature_overloads', logSha256=sha(log)))
        self.check('0.158')
        with self.assertRaisesRegex(ValueError, 'incomplete or out of order'):
            self.check('0.159')
        log = self.directory / 'indexed_signature.log'
        log.write_text('passed', encoding='utf8')
        self.protocol['suites'].append(dict(name='indexed_signature', logSha256=sha(log)))
        self.check('0.159')
        with self.assertRaisesRegex(ValueError, 'incomplete or out of order'):
            self.check('0.160')
        log = self.directory / 'signature_suffix.log'
        log.write_text('passed', encoding='utf8')
        self.protocol['suites'].append(dict(name='signature_suffix', logSha256=sha(log)))
        self.check('0.160')
        with self.assertRaisesRegex(ValueError, 'incomplete or out of order'):
            self.check('0.161')
        log = self.directory / 'protocol_methods.log'
        log.write_text('passed', encoding='utf8')
        self.protocol['suites'].append(dict(name='protocol_methods', logSha256=sha(log)))
        self.check('0.161')
        with self.assertRaisesRegex(ValueError, 'incomplete or out of order'):
            self.check('0.162')
        log = self.directory / 'protocol_properties.log'
        log.write_text('passed', encoding='utf8')
        self.protocol['suites'].append(dict(name='protocol_properties', logSha256=sha(log)))
        self.check('0.162')
        with self.assertRaisesRegex(ValueError, 'incomplete or out of order'):
            self.check('0.163')
        log = self.directory / 'callee_recovery.log'
        log.write_text('passed', encoding='utf8')
        self.protocol['suites'].append(dict(name='callee_recovery', logSha256=sha(log)))
        self.check('0.163')
        with self.assertRaisesRegex(ValueError, 'incomplete or out of order'):
            self.check('0.164')
        log = self.directory / 'enum_members.log'
        log.write_text('passed', encoding='utf8')
        self.protocol['suites'].append(dict(name='enum_members', logSha256=sha(log)))
        self.check('0.164')
        with self.assertRaisesRegex(ValueError, 'incomplete or out of order'):
            self.check('0.165')
        log = self.directory / 'enum_signature.log'
        log.write_text('passed', encoding='utf8')
        self.protocol['suites'].append(dict(name='enum_signature', logSha256=sha(log)))
        self.check('0.165')
        with self.assertRaisesRegex(ValueError, 'incomplete or out of order'):
            self.check('0.166')
        log = self.directory / 'type_display.log'
        log.write_text('passed', encoding='utf8')
        self.protocol['suites'].append(dict(name='type_display', logSha256=sha(log)))
        self.check('0.166')
        with self.assertRaisesRegex(ValueError, 'incomplete or out of order'):
            self.check('0.167')
        log = self.directory / 'builtin_members.log'
        log.write_text('passed', encoding='utf8')
        self.protocol['suites'].append(dict(name='builtin_members', logSha256=sha(log)))
        self.check('0.167')
        with self.assertRaisesRegex(ValueError, 'incomplete or out of order'):
            self.check('0.168')
        log = self.directory / 'container_members.log'
        log.write_text('passed', encoding='utf8')
        self.protocol['suites'].append(dict(name='container_members', logSha256=sha(log)))
        self.check('0.168')
        with self.assertRaisesRegex(ValueError, 'incomplete or out of order'):
            self.check('0.169')
        log = self.directory / 'string_members.log'
        log.write_text('passed', encoding='utf8')
        self.protocol['suites'].append(dict(name='string_members', logSha256=sha(log)))
        self.check('0.169')
        with self.assertRaisesRegex(ValueError, 'incomplete or out of order'):
            self.check('0.170')
        log = self.directory / 'channel_members.log'
        log.write_text('passed', encoding='utf8')
        self.protocol['suites'].append(dict(name='channel_members', logSha256=sha(log)))
        self.check('0.170')
        with self.assertRaisesRegex(ValueError, 'incomplete or out of order'):
            self.check('0.171')
        log = self.directory / 'channel_async.log'
        log.write_text('passed', encoding='utf8')
        self.protocol['suites'].append(dict(name='channel_async', logSha256=sha(log)))
        self.check('0.171')
        with self.assertRaisesRegex(ValueError, 'incomplete or out of order'):
            self.check('0.172')
        log = self.directory / 'class_display.log'
        log.write_text('passed', encoding='utf8')
        self.protocol['suites'].append(dict(name='class_display', logSha256=sha(log)))
        self.check('0.172')
        with self.assertRaisesRegex(ValueError, 'incomplete or out of order'):
            self.check('0.173')
        log = self.directory / 'future_members.log'
        log.write_text('passed', encoding='utf8')
        self.protocol['suites'].append(dict(name='future_members', logSha256=sha(log)))
        self.check('0.173')
        with self.assertRaisesRegex(ValueError, 'incomplete or out of order'):
            self.check('0.174')
        log = self.directory / 'inlay_bindings.log'
        log.write_text('passed', encoding='utf8')
        self.protocol['suites'].append(dict(name='inlay_bindings', logSha256=sha(log)))
        self.check('0.174')
        with self.assertRaisesRegex(ValueError, 'incomplete or out of order'):
            self.check('0.175')
        log = self.directory / 'inlay_types.log'
        log.write_text('passed', encoding='utf8')
        self.protocol['suites'].append(dict(name='inlay_types', logSha256=sha(log)))
        self.check('0.175')
        with self.assertRaisesRegex(ValueError, 'incomplete or out of order'):
            self.check('0.176')
        log = self.directory / 'inlay_parameters.log'
        log.write_text('passed', encoding='utf8')
        self.protocol['suites'].append(dict(name='inlay_parameters', logSha256=sha(log)))
        self.check('0.176')
        with self.assertRaisesRegex(ValueError, 'incomplete or out of order'):
            self.check('0.177')
        log = self.directory / 'initializer_verification.log'
        log.write_text('passed', encoding='utf8')
        self.protocol['suites'].append(dict(name='initializer_verification', logSha256=sha(log)))
        for version in ('0.177', '0.1000', '1.0'):
            self.check(version)

    def test_paired_protocol_rejects_a_missing_suite_or_changed_log(self):
        self.check()
        last = self.protocol['suites'].pop()
        with self.assertRaisesRegex(ValueError, 'incomplete or out of order'):
            self.check()
        self.protocol['suites'].append(last)
        log = self.directory / (last['name'] + '.log')
        log.write_bytes(b'different output')
        with self.assertRaisesRegex(ValueError, 'log changed'):
            self.check()

    def test_paired_protocol_rejects_a_different_decoder_sdk(self):
        self.sdk.write_bytes(b'previous SDK')
        self.protocol['decoderSdkSha256'] = sha(self.sdk)
        with self.assertRaisesRegex(ValueError, 'matched XGE binary changed'):
            self.check()

    def test_paired_protocol_tracks_only_the_analysis_runtime_after_admission(self):
        after = {**self.baseline, 'xlang_ide.exe': 'current GUI', 'xlang_ide_xge.dll': 'current installed SDK'}
        self.protocol['liveReleaseAfter'] = after
        self.check()
        for name in ANALYSIS_BASELINE_FILES:
            with self.subTest(changed=name):
                self.protocol['liveReleaseAfter'] = {**after, name: 'changed input'}
                with self.assertRaisesRegex(ValueError, 'different candidate input or installed runtime'):
                    self.check()


class ReleaseMatrixReceiptTests(unittest.TestCase):
    def matrix(self, mode, small_pairs=None):
        cases = {f'{count}-{topology}-{edit}': [count, topology, edit]
                 for count, topology, edit in product((32,512), ('single','imported'),
                                                      ('literal','declaration','trailing-comment'))}
        self.images = {Path('baseline.exe'): 'baseline-hash', Path('candidate.exe'): 'candidate-hash'}
        arms = ('baseline', 'candidate')
        self.processes = [dict(case=case, pair=pair, variant=variant, exit=0, cleanupErrors=[])
                          for case, spec in cases.items()
                          for pair in range(small_pairs if small_pairs and spec[0] == 32 else 2)
                          for variant in (arms[::-1] if small_pairs and pair % 2 else arms)]
        generations = [*range(14), 13]
        phases = ['cold', 'first', *['hot']*12, 'exact']
        self.queries = [dict(case=row['case'], pair=row['pair'], variant=row['variant'], generation=gen, phase=phase,
                             ms=4.0, cpuMs=1.0, cycles=1000, memory=dict(private=1 << 20),
                             result=dict(ok=True, count=0, semanticDefinitions=1,
                                         version=gen + 1 if cases[row['case']][1] == 'single' else 1,
                                         analysisContext=dict(epoch=1),
                                         analysis=dict(workerThreadId=2, captureThreadId=1)))
                        for row in self.processes for gen, phase in zip(generations, phases, strict=True)]
        functional = mode == 'functional-only'
        initial = 3 if functional else 5
        resources = [dict(phase='initial', requiredGiB=initial, availableCommit=initial << 30, availablePhysical=8 << 30)]
        for process in self.processes:
            chain = {key: process[key] for key in ('case', 'pair', 'variant')}
            reading = dict(**chain, requiredGiB=3, availableCommit=6 << 30, availablePhysical=8 << 30)
            resources.append(dict(**reading, phase='process'))
            resources.extend(dict(**reading, phase='query', generation=gen, repeat=phase == 'exact')
                             for gen, phase in zip(generations, phases, strict=True))
        self.plan = dict(mode=mode, isolatedProcesses=True, cases=cases, pairs=2, generations=generations,
                         backgroundWorkspaceSymbols=False, declarationRatios={'32':1.05,'512':1.05},
                         resourceFloorGiB=3, initialHeadroomGiB=initial, expectedCpuQueries=0,
                         expectedQueries=len(self.queries), expectedProcesses=len(self.processes),
                         protected={str(path): digest for path, digest in self.images.items()})
        self.result = dict(status='passed', queries=self.queries, processes=self.processes, cpuQueries=[],
                           resources=resources)
        if small_pairs:
            self.plan.update(smallPairs=small_pairs, idleBetweenGenerationsMs=0, cpuInteractionChains=False,
                             caseGenerations=dict.fromkeys(cases, generations))
            if mode == 'calibration':
                self.plan['calibrationPolicy'] = CALIBRATION_POLICY
        if functional:
            self.result.update(summary=summarize(self.queries, cases), gates=[], failedGates=0)
        else:
            self.refresh_gates()

    def refresh_gates(self):
        summary, gates = evaluate(self.queries, self.plan['cases'], {32: 1.05, 512: 1.05},
                                  repeatability='calibrationPolicy' in self.plan)
        self.result.update(summary=summary, gates=gates, failedGates=sum(not gate['passed'] for gate in gates))

    def audit(self, mode, code=0):
        return audit_matrix(self.plan, self.result, mode, 2, code, self.images)

    def add_pair_headroom(self):
        self.plan['pairHeadroomWaitSeconds'] = 30
        readings = [dict(case=case, pair=pair, phase='pair-admission', requiredGiB=5,
                         availablePhysical=8 << 30, availableCommit=6 << 30)
                    for case, spec in self.plan['cases'].items()
                    for pair in range(self.plan.get('smallPairs', 2) if spec[0] == 32 else 2)]
        self.result['pairHeadroom'] = [dict(readings[0], availableCommit=4 << 30), *readings]

    def add_host_cpu_time(self):
        self.plan['hostCpuTimePolicy'] = HOST_CPU_TIME_POLICY
        for row in self.processes:
            idle = 1 if row['variant'] == 'baseline' else 4
            row['hostCpuTime'] = dict(before=dict(idle=10, kernel=20, user=30),
                                      after=dict(idle=10 + idle, kernel=24, user=36))

    def test_host_cpu_time_is_audited_as_context_without_changing_gates(self):
        self.matrix('comparison')
        original = self.audit('comparison')
        self.add_host_cpu_time()
        measured = self.audit('comparison')
        self.assertEqual(measured.pop('hostCpuTime'),
                         dict(policy=HOST_CPU_TIME_POLICY, samples=len(self.processes), belowClockResolution=0,
                              minimumIdlePercent=10.0, medianIdlePercent=25.0, maximumIdlePercent=40.0))
        self.assertEqual(original, measured)
        row = self.processes[0]
        sample = row['hostCpuTime']
        previous = sample['after']
        sample['after'] = sample['before'].copy()
        self.assertEqual(self.audit('comparison')['hostCpuTime']['belowClockResolution'], 1)
        sample['after'] = previous
        sample['after']['idle'] += 5
        with self.assertRaisesRegex(ValueError, 'Inconsistent host CPU time'):
            self.audit('comparison')
        row.pop('hostCpuTime')
        with self.assertRaisesRegex(ValueError, 'Missing or invalid host CPU time'):
            self.audit('comparison')
        self.plan.pop('hostCpuTimePolicy')
        with self.assertRaisesRegex(ValueError, 'Unplanned host CPU time'):
            self.audit('comparison')

    def prepare_calibration_inspection(self):
        self.matrix('calibration')
        self.plan.update(calibrationPolicy=CALIBRATION_POLICY, cpuInteractionChains=False,
                         caseGenerations={case: self.plan['generations'] for case in self.plan['cases']})
        for row in self.queries:
            row['result']['durationMs'] = 1
        self.refresh_gates()

    def test_calibration_inspection_uses_samples_at_the_failed_wire_ranks(self):
        self.prepare_calibration_inspection()
        self.add_host_cpu_time()
        case = '512-imported-declaration'
        indices = [i for i, row in enumerate(self.processes)
                   if row['case'] == case and row['pair'] == 1]
        first, second = indices
        self.processes[first], self.processes[second] = self.processes[second], self.processes[first]
        selected = [q for q in self.queries if q['case'] == '512-imported-declaration' and q['phase'] == 'cold']
        for row in selected:
            if row['variant'] == 'candidate':
                row['ms'] = (32, 100)[row['pair']]
                row['result']['analysis']['workerThreadId'] = 3
                row['result']['durationMs'] = (20, 101)[row['pair']]
        self.refresh_gates()
        self.result['status'] = 'calibration-failed'
        report = inspect_calibration(self.plan, self.result)
        self.assertEqual(report['matchingWorkCounterPairs'], report['matchedRequests'])
        self.assertEqual(report['unavailableCheckTimeSamples'], 1)
        failure, = report['failedWireGates']
        self.assertEqual(failure['gate']['name'], '512-imported-declaration/cold/wireP50')
        self.assertEqual(failure['samples']['candidate']['pair'], 0)
        self.assertEqual(failure['samples']['candidate']['outsideReportedCheckMs'], 12)
        self.assertEqual(failure['samples']['candidate']['hostIdlePercentDuringProcess'], 40.0)
        self.assertEqual(failure['samples']['candidate']['firstArmInPair'], 'baseline')
        self.assertEqual(failure['pairedShifts']['samples'], 2)
        self.assertEqual(failure['pairedShifts']['checkTimeSamples'], 1)
        self.assertEqual(failure['tails']['candidate'], dict(samples=2, allowedAboveLimit=1,
                         aboveLimit=2, aboveLimitByPair={0: 1, 1: 1}))
        self.assertEqual(failure['tails']['baseline']['aboveLimit'], 0)
        self.assertEqual(failure['pairedShifts']['medianCandidateMinusBaseline']['reportedCheckMs'], 19)
        by_order = failure['pairedShiftsByFirstArm']
        self.assertEqual(by_order['baseline']['samples'], 1)
        self.assertEqual(by_order['candidate']['samples'], 1)
        self.assertEqual(by_order['baseline']['medianCandidateMinusBaseline']['wireMs'], 28)
        self.assertEqual(by_order['candidate']['medianCandidateMinusBaseline']['wireMs'], 96)

    def test_comparison_inspection_separates_checked_and_remaining_time_for_matched_requests(self):
        self.matrix('comparison')
        self.plan.update(cpuInteractionChains=False,
                         caseGenerations={case: self.plan['generations'] for case in self.plan['cases']})
        for row in self.queries:
            row['result']['durationMs'] = 1
            if row['case'] == '32-single-literal' and row['phase'] == 'cold' and row['variant'] == 'candidate':
                row['ms'] += 10
                row['result']['durationMs'] = 9
        self.refresh_gates()
        self.result['status'] = 'gates-failed'
        with self.assertRaisesRegex(ValueError, 'Expected an isolated calibration'):
            inspect_calibration(self.plan, self.result)
        report = inspect_calibration(self.plan, self.result, 'comparison')
        failure, = report['failedWireGates']
        self.assertEqual(failure['gate']['name'], '32-single-literal/cold/wireP50')
        self.assertEqual(failure['pairedShifts']['medianCandidateMinusBaseline'],
                         dict(wireMs=10, processCycles=0, reportedCheckMs=8, outsideReportedCheckMs=2))
        changed = next(row for row in self.queries if row['variant'] == 'candidate')
        changed['result']['version'] += 1
        with self.assertRaisesRegex(ValueError, 'Responses differ between matched requests'):
            inspect_calibration(self.plan, self.result, 'comparison')

    def test_calibration_inspection_rejects_incomplete_or_changed_evidence(self):
        self.prepare_calibration_inspection()
        self.queries.append(self.queries[0])
        with self.assertRaisesRegex(ValueError, 'duplicate request'):
            inspect_calibration(self.plan, self.result)
        self.queries.pop()
        row = self.queries.pop()
        with self.assertRaisesRegex(ValueError, 'missing matched'):
            inspect_calibration(self.plan, self.result)
        self.queries.append(row)
        self.result['failedGates'] = 1
        with self.assertRaisesRegex(ValueError, 'summaries disagree'):
            inspect_calibration(self.plan, self.result)

    def test_calibration_inspection_reports_work_counter_disagreement(self):
        self.prepare_calibration_inspection()
        self.queries[0]['result']['analysis']['entryFullParses'] = 1
        report = inspect_calibration(self.plan, self.result)
        self.assertEqual(report['matchingWorkCounterPairs'], report['matchedRequests'] - 1)

    def test_control_requires_equal_work_even_on_reversed_and_exact_requests(self):
        self.matrix('calibration', small_pairs=4)
        case = '32-single-literal'
        chain = [row for row in self.queries if row['case'] == case and row['pair'] == 1]
        for row in chain:
            analysis = row['result']['analysis']
            if row['variant'] == 'candidate':
                analysis.update(workerThreadId=21, captureThreadId=22, adapterThreadId=23)
            analysis['irFragments'] = dict(reused=0 if row['phase'] == 'exact' else 4)
        self.assertEqual(self.audit('calibration')['status'], 'calibration-passed')
        chain[-1]['result']['analysis']['irFragments']['reused'] = 1
        with self.assertRaisesRegex(ValueError, 'Calibration analysis work differs.*exact'):
            self.audit('calibration')

    def test_comparison_may_do_less_work_with_the_same_answer(self):
        self.matrix('comparison', small_pairs=4)
        self.queries[0]['result']['analysis']['irFragments'] = dict(reused=12)
        self.assertEqual(self.audit('comparison')['status'], 'performance-matrix-passed')

    def test_calibration_inspection_reports_the_observed_cpu_grid_and_cycles(self):
        self.prepare_calibration_inspection()
        case = '512-imported-declaration'
        for row in self.queries:
            if row['case'] == case and row['phase'] == 'hot':
                row['cpuMs'] = 187.5 if row['variant'] == 'baseline' else 171.875
                row['cycles'] = 2000000 if row['variant'] == 'baseline' else 2010000
        self.refresh_gates()
        self.result['status'] = 'calibration-failed'
        cpu, = inspect_calibration(self.plan, self.result)['failedCpuGates']
        self.assertEqual(cpu['gate']['name'], case+'/hot/cpuP50')
        self.assertEqual(cpu['observedCpuStepMs'], 15.625)
        self.assertEqual(cpu['cpuMedianGapMs'], 15.625)
        self.assertEqual(cpu['processCyclesP50'], {'baseline': 2000000, 'candidate': 2010000})
        self.assertEqual(cpu['pairedCycleDeltaP50'], 10000)

    def test_cpu_rank_crossing_and_slow_pairs_leave_original_gates_intact(self):
        self.prepare_calibration_inspection()
        case = '32-single-literal'
        for arm, zeros in [('baseline', 12), ('candidate', 11)]:
            edits = [q for q in self.queries if q['case'] == case and q['variant'] == arm and q['phase'] == 'hot']
            for i, row in enumerate(edits):
                row.update(cpuMs=0 if i < zeros else 15.625, cycles=200)
                if arm == 'candidate' and i < 3:
                    row['ms'] = 12
                elif i == 3:
                    row['ms'] = 4.5  # Equal to the P95 limit, not over it.
        self.refresh_gates()
        self.result['status'] = 'calibration-failed'
        original = json.dumps(self.result)
        report = inspect_calibration(self.plan, self.result)
        self.assertEqual(json.dumps(self.result), original)
        self.assertEqual(report['failedGates'], 2)
        hot = report['hotCpuSamples'][case]
        self.assertEqual(hot['observedStepMs'], 15.625)
        a, b = hot['baseline'], hot['candidate']
        self.assertEqual((a['medianRank'], a['equalRanks'], b['equalRanks']), (12, [1, 12], [12, 24]))
        self.assertEqual((a['cpuP50Ms'], b['cpuP50Ms']), (0, 15.625))
        self.assertEqual((a['zeroCpuSamples'], b['zeroCpuSamples']), (12, 11))
        self.assertEqual(a['sampledCpuTotalMs'], 12 * 15.625)
        self.assertEqual(b['sampledCpuMeanMs'], 13 * 15.625 / 24)
        self.assertEqual(a['processCyclesTotal'], 24 * 200)
        self.assertEqual(b['processCyclesP50'], 200)
        failure, = report['failedWireGates']
        self.assertEqual(failure['tails']['candidate'], dict(samples=24, allowedAboveLimit=1,
                         aboveLimit=3, aboveLimitByPair={0: 3}))

    def test_inspection_verifies_continuous_cpu_windows_and_keeps_wire_gates(self):
        self.matrix('comparison')
        case = '32-single-literal'
        cases = {case: self.plan['cases'][case]}
        generations = self.plan['generations']
        self.plan.update(cases=cases, caseGenerations={case: generations}, cpuInteractionChains=True,
                         smallCpuExtension=16, expectedCpuQueries=64)
        queries = [row for row in self.queries if row['case'] == case]
        processes = [row for row in self.processes if row['case'] == case]
        extensions = []
        for row in queries:
            if row['variant'] == 'candidate' and row['phase'] == 'hot' and row['generation'] == 13:
                row['ms'] = 6.0
            if row['phase'] == 'exact':
                for generation in range(14, 30):
                    extensions.append(dict(row, phase='cpu-extension', generation=generation,
                                           result=dict(row['result'], version=generation + 1)))
        for process in processes:
            extension_ms = 1024 if process['pair'] == 0 else 1040
            process.update(cpuCadenceChain=dict(cpuMs=13, cycles=13000, queries=13),
                           cpuExtensionChain=dict(cpuMs=extension_ms, cycles=16000, queries=16),
                           cpuChain=dict(cpuMs=extension_ms + 13, cycles=29000, queries=29,
                                         interveningExactQueries=1))
        ratios = {32: 1.05}
        summary, gates = evaluate(queries + extensions, cases, ratios, processes)
        _, short_gates = evaluate(queries, cases, ratios)
        result = dict(queries=queries, cpuQueries=extensions, processes=processes, summary=summary, gates=gates,
                      status='gates-failed', failedGates=1,
                      perQueryCpuDiagnostics=[gate for gate in short_gates if gate['name'].endswith('/hot/cpuP50')])
        report = inspect_calibration(self.plan, result, 'comparison')
        self.assertEqual(report['failedWireGates'][0]['gate']['name'], case + '/hot/wireP95')
        cpu = report['cpuInteractionChains']
        self.assertEqual(cpu['matchedExtensionRequests'], 32)
        self.assertTrue(all(gate['passed'] for gate in cpu['gates']))
        self.assertEqual(cpu['windows'][case]['extension']['candidate']['cpuPerChangeP50'], 64)

        extensions.append(extensions[0])
        with self.assertRaisesRegex(ValueError, 'Incomplete CPU extension requests'):
            inspect_calibration(self.plan, result, 'comparison')
        extensions.pop()
        processes[0]['cpuChain']['cpuMs'] -= 1
        with self.assertRaisesRegex(ValueError, 'does not contain both windows'):
            inspect_calibration(self.plan, result, 'comparison')

    def add_affinity(self):
        self.plan['cpuAffinity'] = dict(serverMask=0x30, clientMask=0x4)
        masks = {key: dict(processMask=mask, systemMask=0xff)
                 for key, mask in (('old', 0xff), ('client', 0x4), ('server', 0x30))}
        self.result['driverAffinity'] = dict(before=masks['old'], after=masks['client'])
        self.result['driverAffinityRestored'] = True
        for process in self.processes:
            process['affinity'] = dict(before=masks['client'], after=masks['server'])

    def test_audits_driver_and_each_server_affinity(self):
        self.matrix('comparison')
        self.add_affinity()
        self.assertEqual(self.audit('comparison')['cpuAffinity'], dict(serverMask=0x30, clientMask=4, systemMask=0xff))
        self.processes[-1]['affinity'] = None
        with self.assertRaisesRegex(ValueError, 'Language-server CPU affinity'):
            self.audit('comparison')

    def test_rejects_missing_driver_restoration_and_unplanned_affinity(self):
        self.matrix('calibration')
        self.add_affinity()
        self.result['driverAffinityRestored'] = False
        with self.assertRaisesRegex(ValueError, 'was not restored'):
            self.audit('calibration')
        del self.plan['cpuAffinity']
        with self.assertRaisesRegex(ValueError, 'Unplanned CPU affinity'):
            self.audit('calibration')

    def test_pair_headroom_keeps_failed_wait_reads_separate(self):
        self.matrix('comparison')
        self.add_pair_headroom()
        audited = self.audit('comparison')
        self.assertEqual(audited['pairHeadroomWaitSeconds'], 30)
        self.assertEqual(audited['pairHeadroomReadings'], 25)
        self.assertEqual(audited['minimumAvailableCommitGiB'], 5)
        self.result['pairHeadroom'][1]['availablePhysical'] = 4 << 30
        with self.assertRaisesRegex(ValueError, 'first qualified'):
            self.audit('comparison')

    def test_pair_headroom_rejects_missing_or_reordered_pairs(self):
        self.matrix('comparison')
        self.add_pair_headroom()
        readings = self.result['pairHeadroom']
        readings.append(readings.pop(2))
        with self.assertRaisesRegex(ValueError, 'Missing or unordered'):
            self.audit('comparison')

    def test_functional_success_never_qualifies_performance(self):
        self.matrix('functional-only')
        report = self.audit('functional-only')
        self.assertEqual(report['status'], 'functional-results-passed')
        self.assertFalse(report['performanceMatrixPassed'])
        with self.assertRaisesRegex(ValueError, 'requested matrix'):
            self.audit('comparison')

    def test_formal_gates_and_exit_must_agree(self):
        self.matrix('comparison')
        self.assertTrue(self.audit('comparison')['performanceMatrixPassed'])
        for row in self.queries:
            if row['case'] == '32-single-literal' and row['variant'] == 'candidate' and row['phase'] == 'cold':
                row['ms'] = 40.0
        self.refresh_gates()
        with self.assertRaisesRegex(ValueError, 'reported status disagree'):
            self.audit('comparison')
        self.result['status'] = 'gates-failed'
        self.assertEqual(self.audit('comparison', 2)['status'], 'gates-failed')
        self.result['gates'].pop()
        with self.assertRaisesRegex(ValueError, 'benchmark gates'):
            self.audit('comparison', 2)

    def test_recomputes_performance_gates_from_the_queries(self):
        self.matrix('comparison')
        self.result['gates'][0]['limit'] *= 2
        with self.assertRaisesRegex(ValueError, 'gates or summary differ'):
            self.audit('comparison')

    def test_requires_a_resource_reading_for_each_process_and_query(self):
        self.matrix('calibration')
        self.result['resources'][2] = self.result['resources'][3]
        with self.assertRaisesRegex(ValueError, 'resource readings'):
            self.audit('calibration')
        self.matrix('calibration')
        self.result['resources'].pop()
        with self.assertRaisesRegex(ValueError, 'resource readings'):
            self.audit('calibration')

    def test_rejects_nonfinite_measurements_and_divergent_native_answers(self):
        self.matrix('comparison')
        self.queries[0]['ms'] = float('nan')
        with self.assertRaisesRegex(ValueError, 'Invalid benchmark measurement'):
            self.audit('comparison')
        self.matrix('comparison')
        self.queries[0]['result']['semanticDefinitions'] = 2
        with self.assertRaisesRegex(ValueError, 'responses differ'):
            self.audit('comparison')

    def test_calibration_resource_identity_and_query_completeness(self):
        self.matrix('calibration')
        self.assertFalse(self.audit('calibration')['performanceMatrixPassed'])
        with self.assertRaisesRegex(ValueError, 'Wrong benchmark program'):
            audit_matrix(self.plan, self.result, 'calibration', 2, 0, {Path('baseline.exe'): 'different'})
        self.queries[0] = self.queries[1]
        with self.assertRaisesRegex(ValueError, 'duplicate benchmark queries'):
            self.audit('calibration')
        self.matrix('calibration')
        self.result['resources'][0]['availableCommit'] -= 1
        with self.assertRaisesRegex(ValueError, 'resource readings'):
            self.audit('calibration')
        self.matrix('calibration')
        self.result['resources'].pop()
        with self.assertRaisesRegex(ValueError, 'resource readings'):
            self.audit('calibration')

    def test_equal_slow_cache_only_fails_the_candidate_budget(self):
        for mode in ('calibration', 'comparison'):
            self.matrix(mode)
            case = '32-single-literal'
            if mode == 'calibration':
                self.plan['calibrationPolicy'] = CALIBRATION_POLICY
            for query in self.queries:
                if query['case'] == case and query['phase'] == 'exact':
                    query['ms'] = 14.0
            self.refresh_gates()
            if mode == 'calibration':
                report = self.audit(mode)
                self.assertEqual(report['status'], 'calibration-passed')
                self.assertEqual(report['gateCount'], 84)
                self.assertEqual(report['cachedP50OverBudget'], [dict(case=case, variant=v, p50=14.0)
                                                               for v in ('baseline', 'candidate')])
            else:
                self.result['status'] = 'gates-failed'
                report = self.audit(mode, 2)
                self.assertEqual(report['gateCount'], 96)
                self.assertEqual(report['failedGates'], [case + '/exact/absoluteP50'])

    def test_repeatability_fails_in_either_label_order(self):
        case = '512-single-declaration'
        for slow in ('baseline', 'candidate'):
            self.matrix('calibration')
            self.plan['calibrationPolicy'] = CALIBRATION_POLICY
            for query in self.queries:
                if query['case'] == case and query['variant'] == slow and query['phase'] == 'hot':
                    query.update(ms=8.0, cpuMs=2.0, memory=dict(private=240 << 20))
            self.refresh_gates()
            self.result['status'] = 'calibration-failed'
            report = self.audit('calibration', 2)
            self.assertEqual(report['failedGates'], [case + '/' + suffix for suffix in
                                                     ('hot/wireP50', 'hot/wireP95', 'hot/cpuP50', 'privateExtra')])

    def test_unrecognized_policy_or_calibration_on_comparison_cannot_skip_gates(self):
        for mode, policy in (('calibration', 'unknown'), ('comparison', CALIBRATION_POLICY)):
            self.matrix(mode)
            self.plan['calibrationPolicy'] = policy
            with self.assertRaisesRegex(ValueError, 'calibration policy'):
                self.audit(mode)

    def test_expanded_sampling_counts_each_case_and_preserves_all_gates(self):
        for mode, gates in [('comparison', 96), ('calibration', 84)]:
            self.matrix(mode, small_pairs=4)
            self.add_pair_headroom()
            verified = self.audit(mode)
            self.assertEqual((verified['processes'], verified['queries'], verified['gateCount']), (72, 1080, gates))
            self.assertEqual(verified['pairHeadroomReadings'], 37)
            inspection = inspect_calibration(self.plan, self.result, mode)
            self.assertEqual(inspection['matchedRequests'], 540)
            if mode == 'comparison':
                self.assertEqual(inspect_comparison(self.plan, self.result)['trials'], 36)
            self.result['pairHeadroom'].pop(4)
            with self.assertRaisesRegex(ValueError, 'unordered'):
                self.audit(mode)

    def test_small_pairs_cannot_reduce_samples_or_change_cadence(self):
        self.matrix('comparison', small_pairs=4)
        for invalid in (None, False, 0, 2, 3, 4.0, 130):
            with self.assertRaises(ValueError):
                pair_counts(dict(self.plan, smallPairs=invalid))
        for invalid in (dict(mode='functional-only'), dict(isolatedProcesses=False), dict(cases={'large': [512]})):
            with self.assertRaises(ValueError):
                pair_counts(dict(self.plan, **invalid))
        self.plan['idleBetweenGenerationsMs'] = 10
        with self.assertRaisesRegex(ValueError, 'cadence'):
            self.audit('comparison')
        self.plan['idleBetweenGenerationsMs'] = 0
        self.processes[6]['pair'] = 1
        with self.assertRaisesRegex(ValueError, 'process chain'):
            self.audit('comparison')
        with self.assertRaisesRegex(ValueError, 'process chains'):
            inspect_calibration(self.plan, self.result, 'comparison')

    def test_expanded_samples_cannot_be_dropped_from_gate_evaluation(self):
        self.matrix('comparison', small_pairs=4)
        for query in self.queries:
            if (query['pair'] == 3 and query['case'] == '32-single-literal' and
                    query['phase'] == 'hot' and query['variant'] == 'candidate'):
                query['ms'] *= 2
        with self.assertRaisesRegex(ValueError, 'gates or summary'):
            self.audit('comparison')
        self.refresh_gates()
        self.result['status'] = 'gates-failed'
        self.assertEqual(self.audit('comparison', 2)['failedGates'], ['32-single-literal/hot/wireP95'])

    def candidate_evidence(self, directory, mode, wrong_runtime=False, wait=False, affinity=False, repeatability=False,
                           small_pairs=None):
        self.matrix(mode, small_pairs=small_pairs)
        if repeatability:
            self.plan['calibrationPolicy'] = CALIBRATION_POLICY
            self.refresh_gates()
        installed = {'xlang-ls.exe': 'baseline-hash', 'xl.exe': 'compiler-hash', 'xl.dll': 'engine-hash',
                     'xlc.dll': 'frontend-hash', 'xge.dll': 'xge-hash', 'xlang_ide_xge.dll': 'private-gui-hash',
                     'xlang_ide.exe': 'gui-hash'}
        candidate = {'xlang-ls.exe': 'candidate-hash'}
        base_image = PureWindowsPath(r'D:\runtime\xlang-ls.exe')
        other_image = base_image
        images = {base_image: installed['xlang-ls.exe']}
        if mode != 'calibration':
            other_image = base_image.with_name('.lsp-profile-test.exe')
            images[other_image] = candidate['xlang-ls.exe']
        self.plan['protected'] = {str(path): digest for path, digest in images.items()}
        for name in ('xl.dll', 'xlc.dll', 'xge.dll'):
            self.plan['protected'][str(base_image.with_name(name))] = installed[name]
        if wrong_runtime:
            self.plan['protected'][str(base_image.with_name('xlc.dll'))] = 'wrong-frontend-hash'
        command = ['bench.py', '--baseline', str(base_image), '--candidate', str(other_image)]
        if small_pairs:
            command += ['--pairs', '2', '--small-pairs', str(small_pairs)]
        if wait:
            self.add_pair_headroom()
            command += ['--pair-headroom-wait-seconds', '30']
        if affinity:
            self.add_affinity()
            command += ['--server-cpu-mask', '0x30', '--client-cpu-mask', '0x4']
        files = directory / 'benchmark'
        files.mkdir(parents=True)
        plan, results = files / 'plan.json', files / 'result.json'
        plan.write_text(json.dumps(self.plan), encoding='utf8')
        self.result['planSha256'] = sha(plan)
        results.write_text(json.dumps(self.result), encoding='utf8')
        receipt = directory / 'qualification.json'
        summary = audit_matrix(self.plan, self.result, mode, 2, 0, images)
        receipt.write_text(json.dumps(dict(
            schema=1, mode=mode, inputsVerified=True, candidateReportSha256='report-hash',
            installedHashes=installed, candidateHashes=candidate,
            baselineVersion='0.110', candidateVersion='0.111', benchmarkStatus='passed', benchmarkExit=0,
            command=command,
            planSha256=sha(plan), resultSha256=sha(results), **summary)), encoding='utf8')
        report = dict(liveReleaseAfter=installed, candidate=candidate, installedVersion='0.110',
                      candidateVersion='0.111')
        return receipt, results, report

    def test_candidate_requires_the_registered_small_pair_count(self):
        with TemporaryDirectory() as folder:
            receipt, _, report = self.candidate_evidence(Path(folder), 'calibration', small_pairs=4, wait=True)
            self.assertEqual(check_matrix(receipt, 'calibration', report, 'report-hash')['smallPairs'], 4)
            data = json.loads(receipt.read_bytes())
            data['command'][data['command'].index('--small-pairs') + 1] = '6'
            receipt.write_text(json.dumps(data), encoding='utf8')
            with self.assertRaisesRegex(ValueError, 'process pair counts'):
                check_matrix(receipt, 'calibration', report, 'report-hash')

    def test_calibration_and_comparison_must_match_expanded_sampling(self):
        full = dict(pairs=32, smallPairs=128)
        check_sampling(full, full.copy())
        for other in (dict(pairs=32), dict(full, pairs=4), dict(full, smallPairs=64)):
            for a, b in ((full, other), (other, full)):
                with self.assertRaisesRegex(ValueError, 'same expanded'):
                    check_sampling(a, b)

    def test_candidate_accepts_calibration_and_comparison_for_the_same_pair(self):
        with TemporaryDirectory() as folder:
            for mode, status in (('calibration', 'calibration-passed'), ('comparison', 'performance-matrix-passed')):
                receipt, _, report = self.candidate_evidence(Path(folder) / mode, mode)
                verified = check_matrix(receipt, mode, report, 'report-hash')
                self.assertEqual(verified['status'], status)
                self.assertEqual(verified['gateCount'], 96)
            with self.assertRaisesRegex(ValueError, 'different candidate'):
                check_matrix(receipt, 'calibration', report, 'report-hash')
            with self.assertRaisesRegex(ValueError, 'different candidate'):
                check_matrix(receipt, 'comparison', report, 'other-report-hash')

    def test_candidate_reaudits_versioned_calibration(self):
        with TemporaryDirectory() as folder:
            receipt, _, report = self.candidate_evidence(Path(folder), 'calibration', repeatability=True)
            verified = check_matrix(receipt, 'calibration', report, 'report-hash')
            self.assertEqual(verified['gateCount'], 84)
            self.assertEqual(verified['calibrationPolicy'], CALIBRATION_POLICY)

    def test_performance_can_use_the_verified_matrix_input(self):
        with TemporaryDirectory() as folder:
            directory = Path(folder)
            receipt, _, report = self.candidate_evidence(directory / 'comparison', 'comparison')
            report['platform'] = 'win_x64'
            original = directory / 'candidate-input.json'
            original.write_text(json.dumps(report), encoding='utf8')
            preview_digest = sha(original)
            recorded = json.loads(receipt.read_bytes())
            recorded['candidateReportSha256'] = preview_digest
            receipt.write_text(json.dumps(recorded), encoding='utf8')
            assembled = dict(report, matrixInput=dict(path=str(original), sha256=preview_digest))
            assembled['liveReleaseAfter'] = report['liveReleaseAfter'].copy()
            assembled['liveReleaseAfter']['xlang_ide_xge.dll'] = 'updated-installed-gui'
            self.assertEqual(check_matrix(receipt, 'comparison', assembled, 'assembled-hash'),
                             check_matrix(receipt, 'comparison', report, preview_digest))
            assembled['liveReleaseAfter']['xlc.dll'] = 'updated-compiler'
            with self.assertRaisesRegex(ValueError, 'different analysis baseline'):
                check_matrix(receipt, 'comparison', assembled, 'assembled-hash')
            assembled['liveReleaseAfter']['xlc.dll'] = report['liveReleaseAfter']['xlc.dll']
            original.write_text(json.dumps(dict(report, candidateVersion='other')), encoding='utf8')
            with self.assertRaisesRegex(ValueError, 'Evidence digest differs'):
                check_matrix(receipt, 'comparison', assembled, 'assembled-hash')
            assembled['matrixInput']['sha256'] = sha(original)
            with self.assertRaisesRegex(ValueError, 'input identifies a different candidate'):
                check_matrix(receipt, 'comparison', assembled, 'assembled-hash')

    def test_candidate_rejects_changed_raw_result(self):
        with TemporaryDirectory() as folder:
            receipt, results, report = self.candidate_evidence(Path(folder), 'comparison')
            results.write_text('{}', encoding='utf8')
            with self.assertRaisesRegex(ValueError, 'Evidence digest differs'):
                check_matrix(receipt, 'comparison', report, 'report-hash')

    def test_candidate_checks_pair_headroom_argument(self):
        with TemporaryDirectory() as folder:
            receipt, _, report = self.candidate_evidence(Path(folder), 'comparison', wait=True)
            self.assertEqual(check_matrix(receipt, 'comparison', report, 'report-hash')['pairHeadroomReadings'], 25)
            data = json.loads(receipt.read_bytes())
            data['command'][-1] = '10'
            receipt.write_text(json.dumps(data), encoding='utf8')
            with self.assertRaisesRegex(ValueError, 'command disagrees'):
                check_matrix(receipt, 'comparison', report, 'report-hash')

    def test_candidate_checks_affinity_arguments(self):
        with TemporaryDirectory() as folder:
            receipt, _, report = self.candidate_evidence(Path(folder), 'calibration', affinity=True)
            self.assertEqual(check_matrix(receipt, 'calibration', report, 'report-hash')['cpuAffinity']['clientMask'], 4)
            data = json.loads(receipt.read_bytes())
            data['command'][-1] = '0x2'
            receipt.write_text(json.dumps(data), encoding='utf8')
            with self.assertRaisesRegex(ValueError, 'disagrees with its CPU affinity policy'):
                check_matrix(receipt, 'calibration', report, 'report-hash')

    def test_candidate_rejects_declared_functional_count_mismatch(self):
        with TemporaryDirectory() as folder:
            receipt, _, report = self.candidate_evidence(Path(folder), 'functional-only')
            report['matrixInput'] = dict(sha256='report-hash')
            report['functionalMatrix'] = dict(result=dict(path=str(receipt), sha256=sha(receipt)),
                                              queries=len(self.queries), processes=len(self.processes))
            self.assertEqual(check_functional(report)['queries'], len(self.queries))
            report['functionalMatrix']['queries'] -= 1
            with self.assertRaisesRegex(ValueError, 'counts differ'):
                check_functional(report)

    def test_completed_matrices_can_follow_a_new_gui_with_identical_analysis(self):
        for mode, status in (('functional-only', 'functional-results-passed'),
                             ('comparison', 'performance-matrix-passed'), ('calibration', 'calibration-passed')):
            with self.subTest(mode=mode), TemporaryDirectory() as folder:
                directory = Path(folder)
                receipt, _, original = self.candidate_evidence(directory, mode)
                original['platform'] = 'win_x64'
                original['candidate'].update({
                    'xlang_ide.exe': 'old-candidate-gui', 'xlang_ide_xge.dll': 'old-candidate-sdk',
                })
                original_path = directory / 'original.json'
                original_path.write_text(json.dumps(original), encoding='utf8')
                recorded = json.loads(receipt.read_bytes())
                recorded.update(candidateReport=str(original_path), candidateReportSha256=sha(original_path),
                                candidateHashes=original['candidate'])
                receipt.write_text(json.dumps(recorded), encoding='utf8')
                updated = dict(original, liveReleaseAfter={**original['liveReleaseAfter'],
                                                           'xlang_ide_xge.dll': 'current-installed-sdk'},
                               candidate={**original['candidate'], 'xlang_ide.exe': 'current-candidate-gui',
                                          'xlang_ide_xge.dll': 'current-candidate-sdk'})

                def verify(report):
                    current = directory / 'current.json'
                    current.write_text(json.dumps(report), encoding='utf8')
                    assembled = dict(report, matrixInput=dict(path=str(current), sha256=sha(current)))
                    return check_matrix(receipt, mode, assembled, 'assembled-hash')

                verified = verify(updated)
                self.assertEqual(verified['status'], status)
                self.assertEqual(verified['originalMatrixInput']['sha256'], sha(original_path))
                for key in ANALYSIS_BASELINE_FILES:
                    with self.subTest(baseline=key):
                        changed = dict(updated, liveReleaseAfter={**updated['liveReleaseAfter'], key: 'changed'})
                        with self.assertRaisesRegex(ValueError, 'matrix baseline changed'):
                            verify(changed)
                changed = dict(updated, candidate={**updated['candidate'], 'xlang-ls.exe': 'changed'})
                with self.assertRaisesRegex(ValueError, 'candidate language server changed'):
                    verify(changed)
                original_path.write_text('{}', encoding='utf8')
                with self.assertRaisesRegex(ValueError, 'Evidence digest differs'):
                    verify(updated)

                receipt.write_text(json.dumps(dict(recorded, status='benchmark-failed')), encoding='utf8')
                with self.assertRaisesRegex(ValueError, 'must be complete'):
                    verify(updated)

    def test_candidate_rejects_matrix_with_another_frontend(self):
        with TemporaryDirectory() as folder:
            receipt, _, report = self.candidate_evidence(Path(folder), 'comparison', wrong_runtime=True)
            with self.assertRaisesRegex(ValueError, 'different runtime bytes: xlc.dll'):
                check_matrix(receipt, 'comparison', report, 'report-hash')


class FunctionalResumeTests(unittest.TestCase):
    def setUp(self):
        temporary = TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.folder = Path(temporary.name).resolve()
        self.benchmark = self.folder / 'benchmark'
        self.benchmark.mkdir()
        self.receipt_path = self.folder / 'qualification.json'
        self.driver = str(Path(__file__).with_name('benchmark_lsp_analysis.py'))
        self.plan = dict(mode='functional-only', isolatedProcesses=True, pairs=1,
                         cases={'fixture': [32, 'single', 'literal']},
                         caseGenerations={'fixture': [0, 1, 1]},
                         resourceFloorGiB=3, initialHeadroomGiB=3,
                         protected={'old.exe': 'candidate-hash', 'fixture.xl': 'fixture-hash',
                                    self.driver: 'old-driver'})
        self.initial = dict(phase='initial', requiredGiB=3, availableCommit=4 << 30, availablePhysical=8 << 30)
        self.result = dict(status='failed', cpuQueries=[], queries=[], processes=[], resources=[self.initial],
                           error='ResourceFloorError(example)')
        for variant, steps in (('baseline', 3), ('candidate', 1)):
            key = dict(case='fixture', pair=0, variant=variant)
            stderr = self.benchmark / (variant + '.log')
            stderr.write_bytes(b'')
            transcript = [dict(receive=dict(id=1, result=dict(serverInfo=dict(version=variant))))]
            self.result['resources'].append(dict(self.initial, **key, phase='process'))
            for i, (generation, phase) in enumerate(((0, 'cold'), (1, 'first'), (1, 'exact'))[:steps], 2):
                answer = {'generation': generation}
                self.result['queries'].append(dict(**key, generation=generation, phase=phase, result=answer))
                self.result['resources'].append(dict(self.initial, **key, phase='query', generation=generation,
                                                    repeat=phase == 'exact'))
                transcript += [dict(send=dict(method='xlang/check', id=i)), dict(receive=dict(id=i, result=answer))]
            transcript.append(dict(send=dict(method='exit')))
            path = self.benchmark / (variant + '.json')
            self.write(path, transcript)
            self.result['processes'].append(dict(**key, exit=0, cleanupErrors=[], stderr=str(stderr),
                stderrSha256=sha(stderr), transcript=str(path), transcriptSha256=sha(path)))
        self.result['resources'].append(dict(self.result['resources'][-1], availableCommit=2 << 30))
        self.receipt = dict(schema=1, inputsVerified=True, mode='functional-only', status='benchmark-failed',
                            performanceMatrixPassed=False, benchmarkExit=1, benchmarkStatus='failed',
                            baselineVersion='baseline', candidateVersion='candidate', candidateReportSha256='report',
                            installedHashes={}, candidateHashes={}, processes=2, queries=4, error=self.result['error'],
                            command=['--candidate', 'old.exe'])
        self.save_origin()

    @staticmethod
    def write(path, data):
        path.write_text(json.dumps(data), encoding='utf8')

    def save_origin(self):
        plan = self.benchmark / 'plan.json'
        self.write(plan, self.plan)
        result = self.benchmark / 'result.json'
        self.result.update(plan=str(plan), planSha256=sha(plan))
        self.write(result, self.result)
        self.receipt.update(planSha256=sha(plan), resultSha256=sha(result))
        self.write(self.receipt_path, self.receipt)

    def assembled(self):
        reference, _, _, prefix = load_prefix(self.receipt_path)
        protected = dict(self.plan['protected'])
        protected['new.exe'] = protected.pop('old.exe')
        protected[self.driver] = 'new-driver'
        protected[str(Path(self.driver).with_name('lsp_functional_resume.py'))] = 'resume-helper'
        plan = dict(self.plan, protected=protected, resumeFrom=reference)
        command = ['--resume-functional', reference['path'], '--candidate', 'new.exe']
        return plan, dict(prefix, resumeAdmission=[self.initial]), command

    def test_discards_the_whole_incomplete_chain_and_checks_admission(self):
        plan, result, command = self.assembled()
        self.assertEqual(plan['resumeFrom']['retainedProcesses'], 1)
        self.assertEqual(len(result['queries']), 3)
        self.assertEqual(len(result['resources']), 5)
        self.assertTrue(all(row['variant'] == 'baseline' for row in result['queries']))
        verify_resume(plan, result, command, self.receipt)
        result['resumeAdmission'] = [dict(self.initial, availableCommit=2 << 30)]
        with self.assertRaisesRegex(ValueError, 'qualified resource preflight'):
            verify_resume(plan, result, command, self.receipt)

    def test_rejects_different_response_or_candidate(self):
        plan, result, command = self.assembled()
        with self.assertRaisesRegex(ValueError, 'different candidate'):
            verify_resume(plan, result, command, dict(self.receipt, candidateReportSha256='other'))
        result['queries'][0]['result'] = {'generation': 2}
        with self.assertRaisesRegex(ValueError, 'changed a retained process chain'):
            verify_resume(plan, result, command, self.receipt)

    def test_rejects_changed_fixture_and_transcript(self):
        plan, result, command = self.assembled()
        plan['protected']['fixture.xl'] = 'different'
        with self.assertRaisesRegex(ValueError, 'dependency identity changed'):
            verify_resume(plan, result, command, self.receipt)
        path = Path(result['processes'][0]['transcript'])
        path.write_text('[]', encoding='utf8')
        with self.assertRaisesRegex(ValueError, 'Changed resume evidence'):
            load_prefix(self.receipt_path)

    def test_rejects_nonresource_stop(self):
        self.result['error'] = self.receipt['error'] = 'RuntimeError(result mismatch)'
        self.save_origin()
        with self.assertRaisesRegex(ValueError, 'did not stop at a resource floor'):
            load_prefix(self.receipt_path)

    def test_accepts_legacy_resource_floor_error_with_insufficient_memory(self):
        self.result['error'] = self.receipt['error'] = "RuntimeError('system memory/commit floor: sample')"
        self.save_origin()
        self.assertEqual(load_prefix(self.receipt_path)[0]['retainedProcesses'], 1)
        self.result['resources'][-1]['availableCommit'] = 4 << 30
        self.save_origin()
        with self.assertRaisesRegex(ValueError, 'did not stop at a resource floor'):
            load_prefix(self.receipt_path)

    @unittest.skipUnless(os.name == 'nt', 'isolated benchmark driver requires Windows')
    def test_driver_runs_only_missing_chains_after_a_resource_stop(self):
        self.exercise_driver_resume(performance=False)

    @unittest.skipUnless(os.name == 'nt', 'isolated benchmark driver requires Windows')
    def test_driver_resumes_performance_twice_and_restarts_each_interrupted_pair(self):
        self.exercise_driver_resume(performance=True)

    @unittest.skipUnless(os.name == 'nt', 'isolated benchmark driver requires Windows')
    def test_driver_recovers_checkpoint_after_the_terminal_report_is_lost(self):
        self.exercise_driver_resume(performance=True, checkpoint=True)

    @unittest.skipUnless(os.name == 'nt', 'isolated benchmark driver requires Windows')
    def test_driver_resume_preserves_repeatability_policy(self):
        self.exercise_driver_resume(performance=True, calibration=True)

    def test_extra_pairs_survive_checkpoint_and_repeated_resource_interruptions(self):
        self.exercise_driver_resume(True, checkpoint=True, expanded=True)

    def exercise_driver_resume(self, performance, checkpoint=False, calibration=False, expanded=False):
        images = {key: self.folder / (key + '.exe') for key in ('baseline', 'candidate')}
        if checkpoint:
            runtime = self.folder / 'release/win_x64'
            runtime.mkdir(parents=True)
            images = dict(baseline=runtime/'xlang-ls.exe', candidate=runtime/('.lsp-profile-'+'1'*32+'.exe'))
        for version, executable in images.items():
            executable.write_text(version, encoding='utf8')
        if calibration:
            images['candidate'] = images['baseline']
        if checkpoint:
            report_path = self.folder/'candidate.json'
            self.write(report_path, {'fixture': True})
            self.receipt.update(candidateReportSha256=sha(report_path),
                                installedHashes={'xlang-ls.exe': sha(images['baseline'])},
                                candidateHashes={'xlang-ls.exe': sha(images['candidate'])})
            report = dict(liveReleaseAfter=self.receipt['installedHashes'], candidate=self.receipt['candidateHashes'],
                          installedVersion='baseline', candidateVersion='candidate')
        started = []
        stop_at = (1, 'baseline') if performance else (0, 'candidate')

        class Client:
            def __init__(self, executable, *_):
                version = executable.read_text(encoding='utf8')
                started.append(version)
                self.transcript = [dict(receive=dict(id=1, result=dict(serverInfo=dict(version=version))))]
                self.process = SimpleNamespace(pid=len(started), returncode=0, poll=lambda: 0)

            def open(self, *_):
                pass

            change = open

            def stop(self):
                self.transcript.append(dict(send=dict(method='exit')))
                return ''

        def qualification(rows, floor, **fields):
            fail = (fields.get('pair'), fields.get('variant')) == stop_at and fields.get('generation') == 2
            rows.append(dict(**fields, requiredGiB=floor, availableCommit=(2 if fail else 6) << 30,
                             availablePhysical=8 << 30))
            if fail:
                raise ResourceFloorError('planned fixture stop')

        def checked(client, entry, version):
            answer = dict(ok=True, count=0, semanticDefinitions=True, version=version,
                          analysis=dict(workerThreadId=2, captureThreadId=1))
            rid = len(client.transcript) + 10
            client.transcript += [dict(send=dict(method='xlang/check', id=rid)), dict(receive=dict(id=rid, result=answer))]
            return answer

        ticks = count(1)

        def system_cpu_time():
            step = next(ticks)
            return dict(idle=step, kernel=step * 2, user=step * 3)

        counters = Mock(qualify=qualification, cpu=lambda _: (0, 0), memory=lambda _: {'private': 0},
                        system_cpu_time=system_cpu_time)
        cmd = ['benchmark', '--baseline', str(images['baseline']), '--candidate', str(images['candidate']),
               '--isolated-processes', '--functions', '32', '--topologies', 'single',
               '--edits', 'literal', '--pairs', '3' if performance else '2', '--generations', '4',
               '--background-workspace-symbols', 'off']
        if performance:
            cmd += ['--pair-headroom-wait-seconds', '45']
        else:
            cmd += ['--functional-only', '--initial-available-gib', '3']
        if calibration:
            cmd.append('--calibrate')
        if expanded:
            cmd += ['--small-pairs', '4']

        def assert_started(versions):
            self.assertEqual(started, ['baseline'] * len(versions) if calibration else versions)

        def start(folder, previous=None):
            output = self.folder / folder / 'benchmark'
            command = cmd + ['--output', str(output)]
            if previous:
                command += ['--resume-performance' if performance else '--resume-functional', str(previous)]
            started.clear()
            with patch.object(sys, 'argv', command):
                if stop_at is None:
                    self.assertEqual(benchmark.main(), 0)
                else:
                    with self.assertRaises(ResourceFloorError):
                        benchmark.main()
            result = json.loads((output/'result.json').read_bytes())
            plan = json.loads((output/'plan.json').read_bytes())
            receipt = dict(self.receipt, mode=plan['mode'], processes=len(result['processes']),
                           queries=len(result['queries']), error=result.get('error'), command=command,
                           planSha256=sha(output/'plan.json'), resultSha256=sha(output/'result.json'))
            path = output.parent/'qualification.json'
            self.write(path, receipt)
            return path, receipt, plan, result, command

        with (patch.object(benchmark, 'Counters', return_value=counters),
              patch.object(benchmark, 'AutomaticClient', Client),
              patch.object(benchmark, 'initialize'), patch.object(benchmark, 'checked', checked),
              patch.object(benchmark.time, 'perf_counter_ns', side_effect=count(step=1000)),
              redirect_stdout(StringIO())):
            original, _, _, _, _ = start('source')
            assert_started(['baseline', 'candidate', 'candidate', 'baseline'] if performance else ['baseline', 'candidate'])
            previous = original
            if performance:
                stop_at = (2, 'candidate')
                previous, _, _, _, _ = start('interrupted-resume', original)
                assert_started(['candidate', 'baseline', 'baseline', 'candidate'])
                if checkpoint:
                    directory = previous.parent / 'benchmark'
                    journal = directory / 'checkpoint.jsonl'
                    with journal.open('ab') as stream:
                        stream.write(b'{"resources":[')
                    (directory / 'result.json').rename(directory / 'saved-result.json')
                    previous.rename(previous.with_name('saved-qualification.json'))
                    previous = previous.with_name('checkpoint-recovery.json')
                    options = SimpleNamespace(output=directory.parent, candidate_report=report_path,
                                              candidate_dir=None, mode='comparison', pairs=3,
                                              small_pairs=4 if expanded else None)
                    with (patch.multiple(matrix, ROOT=self.folder, FUNCTIONS=(32,), TOPOLOGIES=('single',),
                                         EDITS=('literal',), GENERATIONS=4),
                          patch.object(matrix, 'verify_candidate', return_value=(report, sha(report_path), None))):
                        images['baseline'].write_text('changed', encoding='utf8')
                        with self.assertRaisesRegex(ValueError, 'Changed checkpoint input'):
                            matrix.capture_checkpoint(options)
                        self.assertFalse(previous.exists())
                        images['baseline'].write_text('baseline', encoding='utf8')
                        self.assertEqual(matrix.capture_checkpoint(options), 0)
                    self.assertEqual(load_prefix(previous)[0]['retainedProcesses'], 4)
            stop_at = None
            _, receipt, plan, final, command = start('resumed', previous)
        assert_started(['baseline', 'candidate', 'candidate', 'baseline'] if expanded else
                       ['baseline', 'candidate'] if performance else ['candidate', 'candidate', 'baseline'])
        if calibration:
            self.assertEqual(plan['calibrationPolicy'], CALIBRATION_POLICY)
            self.assertEqual(len(final['gates']), 7)
        expected_pairs = 4 if expanded else 3 if performance else 2
        self.assertEqual(len(final['queries']), expected_pairs * 10)
        self.assertEqual(len(final['processes']), expected_pairs * 2)
        first_replaced = 4 if performance else 1
        self.assertTrue(Path(final['processes'][first_replaced]['transcript']).is_relative_to(self.folder/'resumed'))
        if performance:
            self.assertEqual([row['pair'] for row in final['pairHeadroom']], list(range(expected_pairs)))
            self.assertFalse(any(Path(row['transcript']).is_relative_to(self.folder/'source')
                                 for row in final['processes'][2:]))
        verify_resume(plan, final, command, receipt)
        if performance:
            final['pairHeadroom'][0]['availableCommit'] = 1 << 30
            with self.assertRaisesRegex(ValueError, 'changed a retained process chain'):
                verify_resume(plan, final, command, receipt)
        if checkpoint:
            journal.write_bytes(journal.read_bytes() + b'\n')
            with self.assertRaisesRegex(ValueError, 'Changed resume evidence'):
                load_prefix(previous)


if __name__=='__main__':unittest.main()
