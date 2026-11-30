"""Own-process affinity and explicit background options must fail safely."""
import json
import os
import subprocess
import sys
import unittest
from itertools import product
from pathlib import Path, PureWindowsPath
from tempfile import TemporaryDirectory
from types import SimpleNamespace
from unittest.mock import Mock, patch
from benchmark_lsp_analysis import (Counters, ResourceFloorError, append_checkpoint, evaluate, summarize,
                                    validate_affinity_options, wait_for_pair_headroom)
from check_lsp_release_candidate import check_functional, check_matrix, check_workspace_coverage
from check_lsp_release_matrix import audit_matrix, sha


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


class ReleaseMatrixReceiptTests(unittest.TestCase):
    def matrix(self, mode):
        cases = {f'{count}-{topology}-{edit}': [count, topology, edit]
                 for count, topology, edit in product((32,512), ('single','imported'),
                                                      ('literal','declaration','trailing-comment'))}
        self.images = {Path('baseline.exe'): 'baseline-hash', Path('candidate.exe'): 'candidate-hash'}
        self.processes = [dict(case=case, pair=pair, variant=variant, exit=0, cleanupErrors=[])
                          for case, pair, variant in product(cases, range(2), ('baseline','candidate'))]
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
        if functional:
            self.result.update(summary=summarize(self.queries, cases), gates=[], failedGates=0)
        else:
            self.refresh_gates()

    def refresh_gates(self):
        summary, gates = evaluate(self.queries, self.plan['cases'], {32: 1.05, 512: 1.05})
        self.result.update(summary=summary, gates=gates, failedGates=sum(not gate['passed'] for gate in gates))

    def audit(self, mode, code=0):
        return audit_matrix(self.plan, self.result, mode, 2, code, self.images)

    def add_pair_headroom(self):
        self.plan['pairHeadroomWaitSeconds'] = 30
        readings = [dict(case=case, pair=pair, phase='pair-admission', requiredGiB=5,
                         availablePhysical=8 << 30, availableCommit=6 << 30)
                    for case, pair in product(self.plan['cases'], range(2))]
        self.result['pairHeadroom'] = [dict(readings[0], availableCommit=4 << 30), *readings]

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

    def candidate_evidence(self, directory, mode, wrong_runtime=False, wait=False):
        self.matrix(mode)
        installed = {'xlang-ls.exe': 'baseline-hash', 'xl.dll': 'engine-hash',
                     'xlc.dll': 'frontend-hash', 'xge.dll': 'xge-hash'}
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
        if wait:
            self.add_pair_headroom()
            command += ['--pair-headroom-wait-seconds', '30']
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

    def test_candidate_rejects_matrix_with_another_frontend(self):
        with TemporaryDirectory() as folder:
            receipt, _, report = self.candidate_evidence(Path(folder), 'comparison', wrong_runtime=True)
            with self.assertRaisesRegex(ValueError, 'different runtime bytes: xlc.dll'):
                check_matrix(receipt, 'comparison', report, 'report-hash')


if __name__=='__main__':unittest.main()
