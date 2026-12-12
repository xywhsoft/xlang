"""Compare native analysis over real stdio, or calibrate against the same image.

The historical default keeps pairs alive and alternates query order. Use
--isolated-processes for independent chains: a peer's idle analysis can consume
CPU during only one variant's requests and confound a live-pair comparison.
Optional fixed idle cadence also exercises cancellation after a user pause.
This measures configured synthetic checks, not UI latency or full LSP coverage.
Windows supplies process CPU, cycles, memory and system commit counters.
"""
from __future__ import annotations

import argparse
import ctypes
from ctypes import wintypes as w
import hashlib
import json
import math
import os
from pathlib import Path
import platform
import sys
import time

from check_lsp_automatic_diagnostics import AutomaticClient
from check_lsp_module_semantics import source, initialize, checked
from lsp_functional_resume import (chain_key, fixture_root as original_fixture_root, image, load_prefix,
                                   pair_counts, verify_plans)

CALIBRATION_POLICY = 'symmetric-repeatability-v1'
CACHED_CHECK_P50_LIMIT_MS = 10
HOST_CPU_TIME_POLICY = 'windows-system-filetime-v1'
THREAD_FIELDS = frozenset(('workerThreadId', 'captureThreadId', 'adapterThreadId'))


def work_counters(query):
    """Work performed for a request, excluding process-local thread identities."""
    return {key: value for key, value in query['result']['analysis'].items()
            if key not in THREAD_FIELDS}


def sha(path):
    with Path(path).open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def append_checkpoint(path, record, positions):
    batch = {name: record[name][position:] for name, position in positions.items()
             if len(record[name]) > position}
    if not batch:
        return
    with path.open('a', encoding='utf8', newline='\n') as stream:
        stream.write(json.dumps(batch, ensure_ascii=False, separators=(',', ':')) + '\n')
    for name, rows in batch.items():
        positions[name] += len(rows)


def distribution(values):
    ordered = sorted(values)
    if not ordered:
        raise ValueError('empty measurement distribution')
    return dict(samples=len(ordered), p50=ordered[math.ceil(.5*len(ordered))-1],
                p95=ordered[math.ceil(.95*len(ordered))-1], maximum=ordered[-1])


class SystemMemory(ctypes.Structure):
    _fields_ = [('length', w.DWORD), ('load', w.DWORD)] + [
        (name, ctypes.c_ulonglong) for name in (
            'totalPhysical', 'availablePhysical', 'totalCommit', 'availableCommit',
            'totalVirtual', 'availableVirtual', 'availableExtended')]


class ProcessMemory(ctypes.Structure):
    _fields_ = [('cb', w.DWORD), ('pageFaults', w.DWORD)] + [
        (name, ctypes.c_size_t) for name in (
            'peakWorkingSet', 'workingSet', 'peakPagedPool', 'pagedPool',
            'peakNonPagedPool', 'nonPagedPool', 'pagefile', 'peakPagefile', 'private')]


class ResourceFloorError(RuntimeError):
    pass


class Counters:
    def __init__(self):
        self.kernel = ctypes.WinDLL('kernel32', use_last_error=True)
        self.psapi = ctypes.WinDLL('psapi', use_last_error=True)
        self.kernel.GetProcessTimes.argtypes = [w.HANDLE] + [ctypes.POINTER(w.FILETIME)]*4
        self.kernel.GetProcessTimes.restype = w.BOOL
        self.kernel.GetSystemTimes.argtypes = [ctypes.POINTER(w.FILETIME)] * 3
        self.kernel.GetSystemTimes.restype = w.BOOL
        self.kernel.QueryProcessCycleTime.argtypes = [w.HANDLE, ctypes.POINTER(ctypes.c_ulonglong)]
        self.kernel.QueryProcessCycleTime.restype = w.BOOL
        self.kernel.GlobalMemoryStatusEx.argtypes = [ctypes.POINTER(SystemMemory)]
        self.kernel.GlobalMemoryStatusEx.restype = w.BOOL
        self.psapi.GetProcessMemoryInfo.argtypes = [w.HANDLE, ctypes.POINTER(ProcessMemory), w.DWORD]
        self.psapi.GetProcessMemoryInfo.restype = w.BOOL
        self.kernel.GetProcessAffinityMask.argtypes = [w.HANDLE,ctypes.POINTER(ctypes.c_size_t),ctypes.POINTER(ctypes.c_size_t)]
        self.kernel.GetProcessAffinityMask.restype = w.BOOL
        self.kernel.SetProcessAffinityMask.argtypes = [w.HANDLE,ctypes.c_size_t]
        self.kernel.SetProcessAffinityMask.restype = w.BOOL
        self.kernel.GetCurrentProcess.restype = w.HANDLE

    @staticmethod
    def require(okay):
        if not okay:
            raise ctypes.WinError(ctypes.get_last_error())

    def cpu(self, client):
        handle = int(client.process._handle)
        fields = [w.FILETIME() for _ in range(4)]
        self.require(self.kernel.GetProcessTimes(handle, *[ctypes.byref(v) for v in fields]))
        cycles = ctypes.c_ulonglong()
        self.require(self.kernel.QueryProcessCycleTime(handle, ctypes.byref(cycles)))
        milliseconds = sum((v.dwHighDateTime << 32)+v.dwLowDateTime for v in fields[2:])*.0001
        return milliseconds, cycles.value

    def system_cpu_time(self):
        fields = [w.FILETIME() for _ in range(3)]
        self.require(self.kernel.GetSystemTimes(*(ctypes.byref(value) for value in fields)))
        return {name: (value.dwHighDateTime << 32) + value.dwLowDateTime
                for name, value in zip(('idle', 'kernel', 'user'), fields, strict=True)}

    def memory(self, client):
        value = ProcessMemory()
        value.cb = ctypes.sizeof(value)
        self.require(self.psapi.GetProcessMemoryInfo(int(client.process._handle), ctypes.byref(value), value.cb))
        return {name: int(getattr(value, name)) for name in
                ('workingSet', 'peakWorkingSet', 'private', 'peakPagefile')}

    def affinity(self,client=None):
        handle=int(client.process._handle)if client else self.kernel.GetCurrentProcess()
        process,system=ctypes.c_size_t(),ctypes.c_size_t()
        self.require(self.kernel.GetProcessAffinityMask(handle,ctypes.byref(process),ctypes.byref(system)))
        return dict(processMask=process.value,systemMask=system.value)

    def set_affinity(self,mask,client=None):
        before=self.affinity(client)
        if type(mask)!=int or mask<=0 or mask&~before['systemMask']:
            raise ValueError('CPU mask must be a positive subset of the reported single-group system mask')
        handle=int(client.process._handle)if client else self.kernel.GetCurrentProcess()
        self.require(self.kernel.SetProcessAffinityMask(handle,mask))
        after=self.affinity(client)
        if after['processMask']!=mask:raise RuntimeError('CPU affinity did not take effect')
        return dict(before=before,after=after)

    def qualify(self, rows, minimum, **details):
        value = SystemMemory()
        value.length = ctypes.sizeof(value)
        self.require(self.kernel.GlobalMemoryStatusEx(ctypes.byref(value)))
        row = dict(time=time.time(), requiredGiB=minimum, **details,
                   **{name: getattr(value, name) for name, _ in value._fields_})
        rows.append(row)
        if min(value.availablePhysical, value.availableCommit) < minimum*1024**3:
            raise ResourceFloorError('system memory/commit floor: '+json.dumps(row))


def wait_for_pair_headroom(counters, readings, minimum, seconds, case, pair):
    deadline = time.monotonic() + seconds
    while True:
        try:
            counters.qualify(readings, minimum, phase='pair-admission', case=case, pair=pair)
            return
        except ResourceFloorError:
            remaining = deadline - time.monotonic()
            if remaining <= 0:
                raise
            time.sleep(min(5, remaining))


def make_body(count, generation, topology, edit):
    body = source(count, 0 if edit == 'trailing-comment' else generation, True)
    if edit == 'declaration' and generation:
        needle = ' int local = value+0\r\n'
        if body.count(needle) != 1:
            raise ValueError('shared source fixture changed')
        body = body.replace(needle, needle+f' int inserted = {generation}\r\n', 1)
        body = body.replace(' return local\r\n', ' return local+inserted\r\n', 1)
    if topology == 'single':
        body += '\nfunc main(...) as int\n return compute(3)\nend\n'
    if edit == 'trailing-comment':
        body += f'\n// trailing editor comment {generation}\n'
    return body


def validate_affinity_options(server,client,isolated):
    if server is None and client is None:return
    if not isolated or any(type(v)!=int or v<=0 for v in(server,client)):
        raise ValueError('CPU affinity requires isolated processes and both positive server/client masks')
    if server&client:raise ValueError('server and client CPU masks must be disjoint')


def summarize(rows, cases):
    summary = {}
    for case in cases:
        selected = [row for row in rows if row['case'] == case]
        data = {phase: {variant: {metric: distribution([
            row[metric] for row in selected if row['variant'] == variant and row['phase'] == phase])
            for metric in ('ms', 'cpuMs', 'cycles')} for variant in ('baseline', 'candidate')}
            for phase in ('cold', 'first', 'hot', 'exact')}
        summary[case] = data
    return summary


def evaluate(rows, cases, declaration_ratios, cpu_chains=None, *, repeatability=False):
    summary, gates = summarize(rows, cases), []

    def gate(name, actual, limit, **details):
        gates.append(dict(name=name, actual=actual, limit=limit, passed=actual <= limit, **details))

    def relative_gate(name, before, after, factor=1.05, tolerance=0, **details):
        if repeatability:
            lower, upper = sorted((before, after))
            limit = max(lower * factor, lower + tolerance)
            gate(name, upper, limit, baseline=before, candidate=after, **details)
        else:
            limit = before * factor if factor < 1 else max(before * factor, before + tolerance)
            gate(name, after, limit, baseline=before, **details)

    for case, (count, _, edit) in cases.items():
        selected, data = [row for row in rows if row['case'] == case], summary[case]
        for phase in data:
            before, after = [data[phase][v]['ms'] for v in ('baseline', 'candidate')]
            ratio = declaration_ratios[count] if phase == 'hot' and edit == 'declaration' else 1.05
            relative_gate(case+'/'+phase+'/wireP50', before['p50'], after['p50'], ratio, .5, ratio=ratio)
            if phase == 'hot':
                relative_gate(case+'/hot/wireP95', before['p95'], after['p95'], tolerance=.5)
                if cpu_chains is None:
                    a, b = [data[phase][v]['cpuMs']['p50'] for v in ('baseline', 'candidate')]
                    relative_gate(case+'/hot/cpuP50', a, b)
                else:
                    means = {}
                    for variant in ('baseline', 'candidate'):
                        chains = [p['cpuChain'] for p in cpu_chains if p['case']==case and p['variant']==variant]
                        if not chains or any(not c or c['queries']<=0 for c in chains):
                            raise RuntimeError('missing complete CPU interaction chain')
                        means[variant] = distribution([c['cpuMs']/c['queries'] for c in chains])
                        minimum = min(c['cpuMs'] for c in chains)
                        gates.append(dict(name=case+'/'+variant+'/cpuPrecisionFloor',actual=minimum,
                                          minimum=1000,passed=minimum>=1000))
                    a, b = [means[v]['p50'] for v in ('baseline','candidate')]
                    data[phase]['cpuInteractionChainMeanMs'] = means
                    relative_gate(case+'/interaction/cpuPerChangeP50', a, b)
                    extended = [p for p in cpu_chains if p['case']==case and p.get('cpuExtensionChain')]
                    if extended:
                        if len(extended) != len([p for p in cpu_chains if p['case']==case]):
                            raise RuntimeError('incomplete CPU extension set')
                        for field, label in (('cpuCadenceChain','cadence'), ('cpuExtensionChain','extension')):
                            windows = {}
                            for variant in ('baseline','candidate'):
                                chains = [p[field] for p in extended if p['variant']==variant]
                                if any(not c or c['queries']<=0 for c in chains):
                                    raise RuntimeError('missing CPU extension window')
                                windows[variant] = distribution([c['cpuMs']/c['queries'] for c in chains])
                                if field == 'cpuExtensionChain':
                                    minimum = min(c['cpuMs'] for c in chains)
                                    gates.append(dict(name=case+'/'+variant+'/extensionCpuPrecisionFloor',
                                                      actual=minimum,minimum=1000,passed=minimum>=1000))
                            a,b = [windows[v]['p50'] for v in ('baseline','candidate')]
                            data[phase][label+'CpuPerChangeMs'] = windows
                            relative_gate(case+'/'+label+'/cpuPerChangeP50', a, b)
            if phase == 'exact' and not repeatability:
                gate(case+'/exact/absoluteP50', after['p50'], CACHED_CHECK_P50_LIMIT_MS)
        a, b = [max(row['memory']['private'] for row in selected if row['variant'] == v)
                for v in ('baseline', 'candidate')]
        gate(case+'/privateExtra', abs(b-a) if repeatability else b-a, 192*1024*1024, baseline=a, candidate=b)
    return summary, gates


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--baseline', type=Path, required=True)
    parser.add_argument('--candidate', type=Path)
    modes = parser.add_mutually_exclusive_group()
    modes.add_argument('--calibrate', action='store_true', help='Require identical images and test both directions for measurement repeatability.')
    modes.add_argument('--functional-only', action='store_true', help='Check transport, results, counters and cleanup without evaluating performance gates.')
    resume = parser.add_mutually_exclusive_group()
    resume.add_argument('--resume-functional', type=Path, help='Reuse complete chains from a resource-aborted functional qualification.')
    resume.add_argument('--resume-performance', type=Path, help='Reuse complete pairs from a resource-aborted performance qualification.')
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--pairs', type=int, default=4, help='Independent process pairs per case, 2..32.')
    parser.add_argument('--small-pairs', type=int,
                        help='Increase independent 32-function pairs to an even count up to 128.')
    parser.add_argument('--isolated-processes', action='store_true', help='Run each complete process chain alone; prevent the peer LS background worker from competing with the measured LS.')
    parser.add_argument('--server-cpu-mask',type=lambda v:int(v,0),help='Optional single-group Windows CPU mask; requires a disjoint client mask and isolated processes')
    parser.add_argument('--client-cpu-mask',type=lambda v:int(v,0),help='Optional mask for this driver only; its original mask is restored on success or failure')
    parser.add_argument('--background-workspace-symbols',choices=('default','on','off'),default='default',help='Explicit indexing control for diagnostic attribution; default preserves the server default')
    parser.add_argument('--idle-between-generations-ms', type=int, default=0, help='Fixed unmeasured idle before each changed generation, isolated mode only. Zero measures continuous requests.')
    parser.add_argument('--cpu-interaction-chains', action='store_true', help='Isolated mode: compare CPU of complete changed-version chains, including prescribed idle work, normalized per change. Require >=1s CPU per process; retain raw per-query CPU gates as diagnostics.')
    parser.add_argument('--small-generations', type=int, default=0, help='Isolated mode only: fixed 32-function generation count, 4..256. Long chains improve CPU timing resolution.')
    parser.add_argument('--small-cpu-extension', type=int, default=0, help='Isolated CPU-chain mode only: append 16..2048 real changed versions to each 32-function process after all timed latency queries. No added idle; retain the original cadence CPU gate and add extension gates.')
    parser.add_argument('--generations', type=int, default=14, help='Cold plus changed versions, 4..64; then one exact repeat.')
    parser.add_argument('--functions', default='32,512')
    parser.add_argument('--topologies', default='single,imported')
    parser.add_argument('--edits', default='literal,declaration')
    parser.add_argument('--declaration-ratio-32', type=float, default=1.05)
    parser.add_argument('--declaration-ratio-512', type=float, default=1.05)
    parser.add_argument('--minimum-available-gib', type=float, default=3)
    parser.add_argument('--initial-available-gib', type=float, default=5)
    parser.add_argument('--pair-headroom-wait-seconds', type=int, default=0,
                        help='Wait up to this many seconds for initial headroom before each isolated performance pair.')
    args = parser.parse_args()
    if os.name != 'nt':
        parser.error('this process-counter backend requires Windows')
    try:validate_affinity_options(args.server_cpu_mask,args.client_cpu_mask,args.isolated_processes)
    except ValueError as error:parser.error(str(error))
    background={'default':None,'on':True,'off':False}[args.background_workspace_symbols]
    if not 2 <= args.pairs <= 32 or not 4 <= args.generations <= 64:
        parser.error('use 2..32 pairs and 4..64 generations')
    try:
        functions = [int(v) for v in args.functions.split(',')]
    except ValueError:
        parser.error('functions must be comma-separated integers')
    topologies, edits = args.topologies.split(','), args.edits.split(',')
    if not functions or len(set(functions)) != len(functions) or any(v not in (32, 512) for v in functions):
        parser.error('current fixtures support distinct 32,512 counts')
    if not topologies or len(set(topologies)) != len(topologies) or set(topologies)-{'single', 'imported'}:
        parser.error('use distinct single,imported topologies')
    if not edits or len(set(edits)) != len(edits) or set(edits)-{'literal', 'declaration', 'trailing-comment'}:
        parser.error('use distinct literal,declaration,trailing-comment edits')
    cases = {f'{count}-{topology}-{edit}': (count, topology, edit)
             for count in functions for topology in topologies for edit in edits}
    sampling = dict(mode='functional-only' if args.functional_only else 'calibration' if args.calibrate else 'comparison',
                    cases=cases, pairs=args.pairs, isolatedProcesses=args.isolated_processes)
    if args.small_pairs is not None:
        sampling['smallPairs'] = args.small_pairs
    try:
        counts = pair_counts(sampling)
    except ValueError as error:
        parser.error(str(error))
    ratios = {32: args.declaration_ratio_32, 512: args.declaration_ratio_512}
    if any(not math.isfinite(v) or not 0 < v <= 1.05 for v in ratios.values()):
        parser.error('declaration ratios must be in (0,1.05]')
    if not (math.isfinite(args.minimum_available_gib) and math.isfinite(args.initial_available_gib)
            and 0 < args.minimum_available_gib <= args.initial_available_gib):
        parser.error('require finite positive memory floor and initial headroom >= floor')
    if not args.functional_only and (args.minimum_available_gib < 3 or args.initial_available_gib < 5):
        parser.error('performance runs require >=3 GiB per-query floor and >=5 GiB initial headroom')
    if args.pair_headroom_wait_seconds < 0 or (args.pair_headroom_wait_seconds and
                                              (args.functional_only or not args.isolated_processes)):
        parser.error('pair headroom waiting requires a positive budget and isolated performance processes')
    if args.resume_functional and not (args.functional_only and args.isolated_processes):
        parser.error('resume requires isolated functional-only processes')
    if args.resume_performance and (args.functional_only or not args.isolated_processes or
                                    args.cpu_interaction_chains):
        parser.error('performance resume requires isolated processes and the standard per-query CPU samples')
    if (args.calibrate or args.functional_only) and any(v != 1.05 for v in ratios.values()):
        parser.error('benefit ratios apply only to comparison mode')
    if not args.calibrate and not args.functional_only and not args.candidate:
        parser.error('comparison requires --candidate')
    servers = dict(baseline=args.baseline.resolve(strict=True),
                   candidate=(args.candidate or args.baseline).resolve(strict=True))
    if args.calibrate and sha(servers['baseline']) != sha(servers['candidate']):
        parser.error('A/A calibration requires byte-identical executable images')
    # Record the known xlang runtime DLLs as well as executable identity.
    for name in ('xge.dll', 'xl.dll', 'xlc.dll'):
        a, b = [p.with_name(name) for p in servers.values()]
        if args.calibrate and (a.exists() != b.exists() or (a.exists() and sha(a) != sha(b))):
            parser.error('A/A runtime mismatch: '+name)
    if not 0 <= args.idle_between_generations_ms <= 10000 or (args.idle_between_generations_ms and not args.isolated_processes):
        parser.error('idle cadence requires isolated processes and must be 0..10000 ms')
    if (args.cpu_interaction_chains or args.small_generations) and not args.isolated_processes:
        parser.error('CPU interaction chains/small generations require isolated processes')
    if args.small_generations and not 4 <= args.small_generations <= 256:
        parser.error('small generations must be 4..256')
    if args.small_cpu_extension and (not args.isolated_processes or not args.cpu_interaction_chains or
                                    not 16 <= args.small_cpu_extension <= 2048 or 32 not in functions):
        parser.error('small CPU extension requires isolated CPU chains, 32-function cases and 16..2048 queries')
    output = args.output.resolve()
    resume_path = args.resume_functional or args.resume_performance
    if resume_path:
        resume_ref, prior_receipt, prior_plan, prefix = load_prefix(resume_path)
        if prior_plan['mode'] != sampling['mode']:
            raise ValueError('Cannot resume a different matrix mode.')
        prior_output = Path(resume_ref['path']).parent / 'benchmark'
        if Path(image(prior_receipt['command'], '--output')).resolve(strict=True) != prior_output:
            raise ValueError('Resume command points to a different benchmark directory.')
        fixture_root = original_fixture_root(resume_ref['path'], prior_plan).resolve(strict=True)
    else:
        fixture_root = output
    output.mkdir(parents=True, exist_ok=False)
    protected = {str(p): sha(p) for p in [*servers.values(), Path(__file__), *[
        Path(__file__).with_name(n) for n in ('check_lsp_automatic_diagnostics.py',
            'check_lsp_module_semantics.py', 'check_language_snapshots.py',
            'check_language_definitions.py', 'check_lsp_analysis_configuration.py', 'lsp_functional_resume.py')]]}
    for server in servers.values():
        for name in ('xge.dll', 'xl.dll', 'xlc.dll'):
            dll = server.with_name(name)
            if dll.is_file():
                protected[str(dll)] = sha(dll)
    prepared = {}
    for name, (_, topology, _) in cases.items():
        (output/name).mkdir()
        folder = fixture_root/name
        entry = folder/'main.xl'
        dep = folder/'dep.xl' if topology == 'imported' else entry
        members = list(dict.fromkeys((entry, dep)))
        for p in members:
            if not resume_path:
                p.write_bytes(b'// real analysis uses immutable unsaved overlays\n')
            protected[str(p)] = sha(p)
        prepared[name] = folder, entry, dep, members
    case_generations = {name: (args.small_generations if count==32 and args.small_generations else args.generations) for name,(count,_,_) in cases.items()}
    # Older interrupted runs keep the evaluation policy bound to their plan.
    repeatability = args.calibrate and (not resume_path or 'calibrationPolicy' in prior_plan)
    variation_note = ('Failed A/A gates expose measurement variation between byte-identical images.' if repeatability else
                      'Failed A/A relative gates expose variation;an absolute-budget failure can also indicate a slow baseline. Comparison alone doesnot establish causalattribution or final feature acceptance.')
    plan = dict(format='xlang-lsp-analysis-isolated-cpu-chain-1' if args.cpu_interaction_chains else 'xlang-lsp-analysis-isolated-1' if args.isolated_processes else 'xlang-lsp-analysis-pairs-1', registeredUtc=time.time(),
        **sampling, generations=list(range(args.generations))+[args.generations-1],
        declarationRatios=ratios, protected=protected,
        caseGenerations={name:list(range(n))+[n-1] for name,n in case_generations.items()},
        cpuInteractionChains=args.cpu_interaction_chains, cpuPrecisionMinimumMs=1000,
        smallCpuExtension=args.small_cpu_extension,
        cpuExtensionScope='After the unchanged latency/exact sequence, append fixed real edits without idle. Combined CPU includes the intervening exact repeat; denominator counts changed versions. Original cadence and extension CPU ratios remain additional 5percent gates; extension itself also needs >=1s CPU.',
        expectedCpuQueries=sum(counts[k] for k, spec in cases.items() if spec[0] == 32)*2*args.small_cpu_extension,
        expectedQueries=sum((n+1)*counts[k] for k,n in case_generations.items())*2,
        expectedProcesses=sum(counts.values())*2,
        order='Complete A then B chains, reversing by pair parity; no live peer LS.' if args.isolated_processes else 'Start AB/BA by pair parity. Alternate AB/BA before EVERY query generation.',
        idleBetweenGenerationsMs=args.idle_between_generations_ms,
        backgroundWorkspaceSymbols=background,
        cpuAffinity=dict(serverMask=args.server_cpu_mask,clientMask=args.client_cpu_mask,scope='Optional own-process affinity only; no system power/priority change. Applied before initialization,not before process creation.'),
        clock='didOpen/didChange through complete checked stdio reply; source generation excluded',
        checkpoints='checkpoint.jsonl appends completed samples in order; result.json contains the terminal report.',
        classifications=dict(cold='generation0', first='generation1', hot='generation2..last', exact='unchanged last-generation repeat'),
        resourceFloorGiB=args.minimum_available_gib, initialHeadroomGiB=args.initial_available_gib,
        gates='Original 5percent P50/P95/CPU nonregression,0.5ms wall tolerance,10ms cached P50,192MiB additional private. Optional declared hot-edit benefit ratios. Cycles are diagnostic,not a replacement CPU gate.',
        limits=['Synthetic native xlang/check;not UI latency,whole project orfullLSP qualification.',
                'Two idle servers retain memory;this paired environment differs from sequential-process screens.',
                'Shared nonexclusive host. No own build,other QA orsource/artifact hashing during requests.',
                'All successful slow samples retained. Failed resource/protocol/input check invalidates whole run.',
                'CPU counters may have approximately15.625ms resolution. Memory samples are after replies;OS lifetime peakworking set also reported.',
                variation_note,
                'Functional-only mode evaluates no performance gates and supports no performance conclusion.'],
        machine=dict(platform=platform.platform(), processor=platform.processor(), logicalCpus=os.cpu_count()))
    if repeatability:
        plan['calibrationPolicy'] = CALIBRATION_POLICY
        plan['gates'] = ('Symmetric 5percent P50/P95/CPU differences,0.5ms wall tolerance,192MiB private difference. '
                         'Cached P50 is also recorded for both runs. The 10ms limit applies in comparison mode.')
    sample_system_cpu = (args.isolated_processes and not args.functional_only and
                         (not resume_path or prior_plan.get('hostCpuTimePolicy') == HOST_CPU_TIME_POLICY))
    if sample_system_cpu:
        plan['hostCpuTimePolicy'] = HOST_CPU_TIME_POLICY
    if args.pair_headroom_wait_seconds:
        plan['pairHeadroomWaitSeconds'] = args.pair_headroom_wait_seconds
    if resume_path:
        verify_plans(prior_plan, plan, image(prior_receipt['command'], '--candidate'),
                     str(servers['candidate']), str(Path(__file__)))
        plan['resumeFrom'] = resume_ref
        plan['fixtureRoot'] = str(fixture_root)
    plan_path = output/'plan.json'
    plan_path.write_text(json.dumps(plan, indent=2)+'\n', encoding='utf8', newline='\n')
    record = dict(status='running', accepted=False, plan=str(plan_path), planSha256=sha(plan_path),
                  resources=[], queries=[], cpuQueries=[], processes=[])
    checkpoint_path = output/'checkpoint.jsonl'
    positions = dict.fromkeys(('resources', 'queries', 'cpuQueries', 'processes'), 0)
    retained = set()
    if resume_path:
        retained = {chain_key(row) for row in prefix['processes']}
        record.update(prefix, resumeAdmission=[])
        positions['resumeAdmission'] = 0
    if args.pair_headroom_wait_seconds:
        record.setdefault('pairHeadroom', [])
        positions['pairHeadroom'] = 0

    def publish_progress():
        (output/'progress.json').write_text(json.dumps(dict(status=record['status'],
            processes=len(record['processes']),queries=len(record['queries']),
            cpuQueries=len(record['cpuQueries']),lastCase=record['queries'][-1]['case'] if record['queries'] else None))+'\n',
            encoding='utf8',newline='\n')

    def checkpoint():
        append_checkpoint(checkpoint_path, record, positions)
        publish_progress()

    counters, answers = Counters(), {}
    for row in record['queries']:
        key = row['case'], row['generation'], row['phase'] == 'exact'
        facts = {k: v for k, v in row['result'].items() if k not in ('analysis', 'durationMs')}
        if facts != answers.setdefault(key, facts):
            raise ValueError(f'Retained responses disagree: {key}')
    original_affinity=None
    removed = {name: os.environ.pop(name, None) for name in ('XLS_CHECK_PHASE_TRACE', 'XLS_FUNCTION_STAGE_VALIDATE')}
    try:
        if args.client_cpu_mask is not None:
            original_affinity=counters.affinity()
            if (args.server_cpu_mask|args.client_cpu_mask)&~original_affinity['systemMask']:
                raise ValueError('CPU masks exceed the reported single-group system mask')
            record['driverAffinity']=counters.set_affinity(args.client_cpu_mask)
        counters.qualify(record['resumeAdmission'] if retained else record['resources'],
                         args.initial_available_gib, phase='initial')
        if retained:
            print(f'Retained {len(retained)} verified process chains.', flush=True)
        checkpoint()
        for case, (count, topology, edit) in cases.items():
            folder, entry, dep, members = prepared[case]
            for pair in range(counts[case]):
                variants = ('baseline', 'candidate')
                if args.isolated_processes:
                    if all((case, pair, variant) in retained for variant in variants):
                        continue
                    if args.pair_headroom_wait_seconds:
                        try:
                            wait_for_pair_headroom(counters, record['pairHeadroom'], args.initial_available_gib,
                                                   args.pair_headroom_wait_seconds, case, pair)
                        finally:
                            checkpoint()
                    for variant in variants[::1 if pair%2 == 0 else -1]:
                        if (case, pair, variant) in retained:
                            continue
                        counters.qualify(record['resources'], args.minimum_available_gib, phase='process', case=case, pair=pair, variant=variant)
                        host_before = counters.system_cpu_time() if sample_system_cpu else None
                        client = AutomaticClient(servers[variant], fixture_root/'absent/xl.exe', folder)
                        process_affinity=None
                        chain_begin, cpu_chain = None, None
                        cadence_chain, extension_chain = None, None
                        try:
                            if args.server_cpu_mask is not None:process_affinity=counters.set_affinity(args.server_cpu_mask,client)
                            initialize(client, entry, members, folder,background_workspace_symbols=background)
                            if topology == 'imported':
                                client.open(entry, 'import dep\nfunc main(...) as int\n return dep.compute(3)\nend\n', 1)
                            generations = plan['caseGenerations'][case]
                            for step, generation in enumerate(generations):
                                repeat = step == len(generations)-1
                                if step == 1 and args.cpu_interaction_chains:
                                    chain_begin = counters.cpu(client)
                                phase = 'exact' if repeat else 'cold' if not generation else 'first' if generation == 1 else 'hot'
                                if not repeat:
                                    body = make_body(count, generation, topology, edit)
                                if generation and not repeat and args.idle_between_generations_ms:
                                    time.sleep(args.idle_between_generations_ms/1000)
                                counters.qualify(record['resources'], args.minimum_available_gib, phase='query', case=case, pair=pair, variant=variant, generation=generation, repeat=repeat)
                                before_cpu, before_cycles = counters.cpu(client)
                                started = time.perf_counter_ns()
                                if not repeat:
                                    if generation:
                                        client.change(dep, body, generation+1)
                                    else:
                                        client.open(dep, body, 1)
                                value = checked(client, entry, generation+1 if topology == 'single' else 1)
                                elapsed = (time.perf_counter_ns()-started)/1e6
                                after_cpu, after_cycles = counters.cpu(client)
                                if not (value['ok'] and not value['count'] and value['semanticDefinitions']):
                                    raise RuntimeError('native semantic check failed: '+json.dumps(value))
                                if value['analysis']['workerThreadId'] == value['analysis']['captureThreadId']:
                                    raise RuntimeError('check did not use independent native worker')
                                facts = {k:v for k,v in value.items() if k not in ('analysis','durationMs')}
                                key = case, generation, repeat
                                if key in answers and answers[key] != facts:
                                    raise RuntimeError(f'standard result mismatch: {key}, {variant}')
                                answers.setdefault(key, facts)
                                record['queries'].append(dict(case=case, pair=pair, variant=variant,
                                    generation=generation, phase=phase, ms=elapsed, cpuMs=after_cpu-before_cpu,
                                    cycles=after_cycles-before_cycles, memory=counters.memory(client), result=value))
                                if step == len(generations)-2 and args.cpu_interaction_chains:
                                    end_cpu,end_cycles = counters.cpu(client)
                                    cpu_chain = dict(cpuMs=end_cpu-chain_begin[0],cycles=end_cycles-chain_begin[1],queries=step)
                            if count == 32 and args.small_cpu_extension:
                                cadence_chain = cpu_chain
                                extension_begin = counters.cpu(client)
                                first = case_generations[case]
                                for generation in range(first,first+args.small_cpu_extension):
                                    body = make_body(count,generation,topology,edit)
                                    counters.qualify(record['resources'],args.minimum_available_gib,
                                        phase='cpu-extension',case=case,pair=pair,variant=variant,generation=generation)
                                    before_cpu,before_cycles = counters.cpu(client)
                                    started = time.perf_counter_ns()
                                    client.change(dep,body,generation+1)
                                    value = checked(client,entry,generation+1 if topology=='single' else 1)
                                    elapsed = (time.perf_counter_ns()-started)/1e6
                                    after_cpu,after_cycles = counters.cpu(client)
                                    if not (value['ok'] and not value['count'] and value['semanticDefinitions']):
                                        raise RuntimeError('CPU extension native check failed: '+json.dumps(value))
                                    if value['analysis']['workerThreadId']==value['analysis']['captureThreadId']:
                                        raise RuntimeError('CPU extension bypassed native worker')
                                    facts = {k:v for k,v in value.items() if k not in ('analysis','durationMs')}
                                    key = case,generation,False
                                    if key in answers and answers[key]!=facts:
                                        raise RuntimeError(f'CPU extension result mismatch: {key}, {variant}')
                                    answers.setdefault(key,facts)
                                    record['cpuQueries'].append(dict(case=case,pair=pair,variant=variant,
                                        generation=generation,phase='cpu-extension',ms=elapsed,
                                        cpuMs=after_cpu-before_cpu,cycles=after_cycles-before_cycles,
                                        memory=counters.memory(client),result=value))
                                end_cpu,end_cycles = counters.cpu(client)
                                extension_chain = dict(cpuMs=end_cpu-extension_begin[0],
                                    cycles=end_cycles-extension_begin[1],queries=args.small_cpu_extension)
                                cpu_chain = dict(cpuMs=end_cpu-chain_begin[0],cycles=end_cycles-chain_begin[1],
                                    queries=cadence_chain['queries']+args.small_cpu_extension,
                                    interveningExactQueries=1)
                        finally:
                            # Join every process before launching its peer, including on failure.
                            original_error = sys.exc_info()[1]
                            stderr, errors = '', []
                            try:
                                stderr = client.stop()
                            except BaseException as error:
                                errors.append(repr(error))
                            if client.process.poll() is None:
                                try:
                                    client.process.kill(); client.process.wait(timeout=5)
                                except BaseException as error:
                                    errors.append(repr(error))
                            host_time = {}
                            if host_before is not None:
                                try:
                                    host_time['hostCpuTime'] = dict(before=host_before, after=counters.system_cpu_time())
                                except BaseException as error:
                                    errors.append(repr(error))
                            sp, tp = [output/case/f'{pair}-{variant}-{suffix}' for suffix in ('stderr.log','transcript.json')]
                            stderr_digest = transcript_digest = None
                            try:
                                sp.write_text(stderr,encoding='utf8',newline='\n')
                                tp.write_text(json.dumps(client.transcript,ensure_ascii=False,indent=2)+'\n',encoding='utf8',newline='\n')
                                stderr_digest, transcript_digest = sha(sp), sha(tp)
                            except BaseException as error:
                                errors.append(repr(error))
                            record['processes'].append(dict(case=case,pair=pair,variant=variant,
                                pid=client.process.pid,exit=client.process.returncode,stderr=str(sp),transcript=str(tp),
                                cpuChain=cpu_chain,cpuCadenceChain=cadence_chain,cpuExtensionChain=extension_chain,
                                affinity=process_affinity,
                                cleanupErrors=errors,stderrSha256=stderr_digest,transcriptSha256=transcript_digest,
                                **host_time))
                            checkpoint()
                            if not original_error and (errors or client.process.returncode or stderr):
                                raise RuntimeError('server/cleanup failed: '+json.dumps(record['processes'][-1]))
                        if client.process.poll() is None:
                            raise RuntimeError('isolated peer is still alive')
                    print(case, pair, 'isolated pair complete', flush=True)
                    continue
                clients = {}
                try:
                    for variant in variants[::1 if pair%2 == 0 else -1]:
                        counters.qualify(record['resources'], args.minimum_available_gib, phase='process', case=case, pair=pair, variant=variant)
                        client = AutomaticClient(servers[variant], output/'absent/xl.exe', folder)
                        clients[variant] = client
                        initialize(client, entry, members, folder,background_workspace_symbols=background)
                        if topology == 'imported':
                            client.open(entry, 'import dep\nfunc main(...) as int\n return dep.compute(3)\nend\n', 1)
                    for step, generation in enumerate(plan['generations']):
                        repeat = step == args.generations
                        phase = 'exact' if repeat else 'cold' if not generation else 'first' if generation == 1 else 'hot'
                        if not repeat:
                            body = make_body(count, generation, topology, edit)
                        for variant in variants[::1 if (step+pair)%2 == 0 else -1]:
                            client = clients[variant]
                            counters.qualify(record['resources'], args.minimum_available_gib, phase='query', case=case, pair=pair, variant=variant, generation=generation, repeat=repeat)
                            before_cpu, before_cycles = counters.cpu(client)
                            started = time.perf_counter_ns()
                            if not repeat:
                                if generation:
                                    client.change(dep, body, generation+1)
                                else:
                                    client.open(dep, body, 1)
                            value = checked(client, entry, generation+1 if topology == 'single' else 1)
                            elapsed = (time.perf_counter_ns()-started)/1e6
                            after_cpu, after_cycles = counters.cpu(client)
                            if not (value['ok'] and not value['count'] and value['semanticDefinitions']):
                                raise RuntimeError('native semantic check failed: '+json.dumps(value))
                            if value['analysis']['workerThreadId'] == value['analysis']['captureThreadId']:
                                raise RuntimeError('check did not use independent native worker')
                            facts = {k: v for k, v in value.items() if k not in ('analysis', 'durationMs')}
                            key = case, generation, repeat
                            if key in answers and answers[key] != facts:
                                raise RuntimeError(f'standard result mismatch: {key}, {variant}')
                            answers.setdefault(key, facts)
                            record['queries'].append(dict(case=case, pair=pair, variant=variant,
                                generation=generation, phase=phase, ms=elapsed, cpuMs=after_cpu-before_cpu,
                                cycles=after_cycles-before_cycles, memory=counters.memory(client), result=value))
                finally:
                    original_error = sys.exc_info()[1]
                    cleanup_errors = []
                    for variant, client in clients.items():
                        stderr, errors = '', []
                        try:
                            stderr = client.stop()
                        except BaseException as error:
                            errors.append(repr(error))
                            # Close every owned process even when another
                            # client's shutdown or transcript write failed.
                            if client.process.poll() is None:
                                try:
                                    client.process.kill()
                                    client.process.wait(timeout=5)
                                except BaseException as kill_error:
                                    errors.append(repr(kill_error))
                        sp, tp = [folder/f'{pair}-{variant}-{suffix}' for suffix in ('stderr.log', 'transcript.json')]
                        stderr_digest = transcript_digest = None
                        try:
                            sp.write_text(stderr, encoding='utf8', newline='\n')
                            tp.write_text(json.dumps(client.transcript, ensure_ascii=False, indent=2)+'\n', encoding='utf8', newline='\n')
                            stderr_digest, transcript_digest = sha(sp), sha(tp)
                        except BaseException as write_error:
                            errors.append(repr(write_error))
                        record['processes'].append(dict(case=case, pair=pair, variant=variant,
                            pid=client.process.pid, exit=client.process.returncode,
                            stderr=str(sp), transcript=str(tp), cleanupErrors=errors,
                            stderrSha256=stderr_digest, transcriptSha256=transcript_digest))
                        cleanup_errors.extend(errors)
                    checkpoint()
                    if cleanup_errors and original_error is None:
                        raise RuntimeError('client cleanup failed: '+repr(cleanup_errors))
                if any(client.process.returncode for client in clients.values()):
                    raise RuntimeError('server process exit failure')
                print(case, pair, 'pair complete', flush=True)
        if len(record['queries']) != plan['expectedQueries'] or len(record['processes']) != plan['expectedProcesses']:
            raise RuntimeError('incomplete measurement set')
        if len(record['cpuQueries']) != plan['expectedCpuQueries']:
            raise RuntimeError('incomplete CPU extension set')
        for row in record['processes']:
            if sha(row['stderr']) != row['stderrSha256'] or sha(row['transcript']) != row['transcriptSha256']:
                raise RuntimeError('process stderr or transcript changed after checkpoint')
        if any(sha(p) != digest for p, digest in protected.items()) or sha(plan_path) != record['planSha256']:
            raise RuntimeError('protected source, executable, fixture or plan changed')
        if args.functional_only:
            record['summary'], record['gates'] = summarize(record['queries'], cases), []
        else:
            if args.cpu_interaction_chains:
                _, diagnostics = evaluate(record['queries'], cases, ratios, repeatability=repeatability)
                record['perQueryCpuDiagnostics'] = [g for g in diagnostics if g['name'].endswith('/hot/cpuP50')]
            record['summary'], record['gates'] = evaluate(
                record['queries']+record['cpuQueries'], cases, ratios,
                record['processes'] if args.cpu_interaction_chains else None, repeatability=repeatability)
        failed = sum(not row['passed'] for row in record['gates'])
        record['status'] = ('calibration-failed' if args.calibrate else 'gates-failed') if failed else 'passed'
        record['failedGates'] = failed
    except BaseException as error:
        record.update(status='failed', error=repr(error))
        raise
    finally:
        try:
            if original_affinity is not None:
                counters.set_affinity(original_affinity['processMask'])
                record['driverAffinityRestored']=counters.affinity()==original_affinity
                if not record['driverAffinityRestored']:raise RuntimeError('driver CPU affinity was not restored')
        except BaseException as error:
            record.update(status='failed', error=repr(error))
            raise
        finally:
            for name, value in removed.items():
                if value is not None:
                    os.environ[name] = value
            # Large matrices already retain the queries. Avoid a second full copy
            # of the report and the encoder's list of fragments at shutdown.
            pending = output/'result.json.pending'
            with pending.open('w', encoding='utf8', newline='\n') as stream:
                json.dump(record, stream, ensure_ascii=False, indent=2)
                stream.write('\n')
            pending.replace(output/'result.json')
            publish_progress()

    print(json.dumps(dict(status=record['status'], queries=len(record['queries']),
        processes=len(record['processes']),cpuQueries=len(record['cpuQueries']),gates=len(record['gates']), failed=failed,
        result=str(output/'result.json'))), flush=True)
    return 2 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
