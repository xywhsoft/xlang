"""Evidence for resuming isolated LSP process chains and performance pairs."""

from hashlib import file_digest, sha256
from itertools import groupby
import json
from pathlib import Path


def require(condition, message):
    if not condition:
        raise ValueError(message)


def read(path, expected=None):
    data = Path(path).read_bytes()
    digest = sha256(data).hexdigest()
    require(expected is None or digest == expected, f'Changed resume evidence: {path}')
    return json.loads(data), digest


def sha(path):
    with Path(path).open('rb') as stream:
        return file_digest(stream, 'sha256').hexdigest()


def chain_key(row):
    return row['case'], row['pair'], row['variant']


def validate_small_pairs(pairs, small, mode, isolated):
    require(isolated is True and mode in ('calibration', 'comparison') and
            type(small) is int and pairs < small <= 128 and small % 2 == 0,
            'Small-file sampling requires more pairs (even, up to 128) in isolated performance runs.')


def pair_counts(plan):
    """Resolve the registered number of independent pairs for each fixture."""
    pairs, cases = plan['pairs'], plan['cases']
    if 'smallPairs' not in plan:
        return dict.fromkeys(cases, pairs)
    small = plan['smallPairs']
    validate_small_pairs(pairs, small, plan['mode'], plan['isolatedProcesses'])
    require(any(spec[0] == 32 for spec in cases.values()), 'Missing 32-function fixture for --small-pairs.')
    return {case: small if spec[0] == 32 else pairs for case, spec in cases.items()}


def planned_pairs(plan):
    return [(case, pair) for case, count in pair_counts(plan).items() for pair in range(count)]


def adequate(row, floor):
    return row['requiredGiB'] == floor and all(
        type(row[name]) is int and row[name] >= floor * 2**30
        for name in ('availablePhysical', 'availableCommit'))


def image(command, flag):
    index = command.index(flag) + 1
    require(index < len(command), f'Missing argument for {flag}.')
    return command[index]


def verify_process(process, queries, version):
    require(type(process['exit']) is int and process['exit'] == 0 and not process['cleanupErrors'] and
            process['stderrSha256'] == sha256(b'').hexdigest() == sha(process['stderr']),
            'Retained process did not exit cleanly.')
    transcript, _ = read(process['transcript'], process['transcriptSha256'])
    requests = [row['send']['id'] for row in transcript if row.get('send', {}).get('method') == 'xlang/check']
    require(len(requests) == len(set(requests)), 'Retained transcript repeats a request ID.')
    replies = [row['receive'] for row in transcript if row.get('receive', {}).get('id') in requests]
    require(len(replies) == len(requests) == len(queries) and
            [reply['id'] for reply in replies] == requests and
            [reply['result'] for reply in replies] == [query['result'] for query in queries],
            'Retained responses differ from the process transcript.')
    initialized = [row['receive']['result']['serverInfo']['version'] for row in transcript
                   if row.get('receive', {}).get('id') == 1]
    require(initialized == [version] and transcript[-1].get('send', {}).get('method') == 'exit',
            'Retained transcript has the wrong initialized version or missing process exit.')


def fixture_root(path, plan):
    if 'fixtureRoot' in plan:
        return Path(plan['fixtureRoot'])
    origin = plan.get('resumeFrom', {}).get('path', path)
    return Path(origin).parent / 'benchmark'


def retained_headroom(plan, result, pairs):
    rows = []
    groups = groupby(result['pairHeadroom'], lambda row: (row['case'], row['pair']))
    floor = plan['initialHeadroomGiB']
    for expected in pairs:
        key, readings = next(groups, (None, ()))
        readings = list(readings)
        require(key == expected and readings and all(row['phase'] == 'pair-admission' and
                row['requiredGiB'] == floor and all(type(row[k]) is int and row[k] >= 0
                    for k in ('availablePhysical', 'availableCommit')) for row in readings) and
                not any(adequate(row, floor) for row in readings[:-1]) and adequate(readings[-1], floor),
                'Retained performance pair lacks qualified admission.')
        rows.extend(readings)
    return rows


def checkpoint_samples(path, expected):
    data = path.read_bytes()
    require(sha256(data).hexdigest() == expected, f'Changed resume evidence: {path}')
    samples = dict(resources=[], queries=[], cpuQueries=[], processes=[])
    for line in data.split(b'\n')[:-1]:
        batch = json.loads(line)
        require(isinstance(batch, dict) and batch and all(
            key in ('resources', 'queries', 'cpuQueries', 'processes', 'pairHeadroom', 'resumeAdmission')
            and isinstance(rows, list) and rows for key, rows in batch.items()), 'Invalid checkpoint batch.')
        for key, rows in batch.items():
            samples.setdefault(key, []).extend(rows)
    return samples


def load_prefix(path, expected=None, ancestors=frozenset()):
    path = Path(path).resolve(strict=True)
    require(path not in ancestors, 'Cyclic benchmark resume evidence.')
    receipt, digest = read(path, expected)
    mode = receipt['mode']
    checkpoint = receipt['status'] == 'checkpoint-interrupted'
    require(receipt['schema'] == 1 and receipt['inputsVerified'] is True and
            mode in ('functional-only', 'calibration', 'comparison') and receipt['performanceMatrixPassed'] is False and
            (checkpoint or (receipt['status'] == 'benchmark-failed' and receipt['benchmarkExit'] == 1)),
            'Resume requires an interrupted matrix qualification.')
    plan_path = path.parent / 'benchmark/plan.json'
    plan, plan_sha = read(plan_path, receipt['planSha256'])
    result_path = plan_path.with_name('result.json')
    if checkpoint:
        require(not result_path.exists() and not path.with_name('qualification.json').exists(),
                'Checkpoint recovery requires a run without a terminal report.')
        result = checkpoint_samples(plan_path.with_name('checkpoint.jsonl'), receipt['checkpointSha256'])
    else:
        result, _ = read(result_path, receipt['resultSha256'])
        require(result['planSha256'] == plan_sha and Path(result['plan']).resolve() == plan_path and
                result['status'] == receipt['benchmarkStatus'] == 'failed', 'Invalid terminal resume result.')
    require(plan['mode'] == mode and plan['isolatedProcesses'] is True and
            not plan.get('cpuInteractionChains') and not result['cpuQueries'],
            'Resume source did not use the supported isolated matrix.')
    verify_resume(plan, result, receipt['command'], receipt, ancestors | {path})
    resources = result['resources']
    floor = plan['resourceFloorGiB']
    require(resources, 'Resume source has no resource readings.')
    process_count, query_count = len(result['processes']), len(result['queries'])
    if not checkpoint:
        stopped = resources[-1]
        headroom = result.get('pairHeadroom', [])
        stopped_floor, stopped_phases = floor, ('process', 'query')
        if headroom and not adequate(headroom[-1], plan['initialHeadroomGiB']):
            stopped, stopped_floor = headroom[-1], plan['initialHeadroomGiB']
            stopped_phases = ('pair-admission',)
        require(result['error'] == receipt['error'] and result['error'].startswith(
                    ('ResourceFloorError(', "RuntimeError('system memory/commit floor: ")) and
                stopped['phase'] in stopped_phases and stopped['requiredGiB'] == stopped_floor and
                all(type(stopped[k]) is int and stopped[k] >= 0 for k in ('availablePhysical', 'availableCommit'))
                and not adequate(stopped, stopped_floor), 'Resume source did not stop at a resource floor.')
        require(process_count == receipt['processes'] and query_count == receipt['queries'],
                'Resume source counts differ from the terminal receipt.')

    initial = resources[0]
    require(initial['phase'] == 'initial' and adequate(initial, plan['initialHeadroomGiB']),
            'Retained run has an invalid initial resource reading.')
    prefix = dict(resources=[initial], processes=[], queries=[])
    pairs = planned_pairs(plan)
    ordered = [(case, pair, variant) for case, pair in pairs
               for variant in (('candidate', 'baseline') if pair % 2 else ('baseline', 'candidate'))]
    require(process_count <= len(ordered), 'Resume source has unexpected process chains.')
    versions = {'baseline': receipt['baselineVersion'], 'candidate': receipt['candidateVersion']}
    if mode == 'calibration':
        versions['candidate'] = versions['baseline']
    for ordinal, process in enumerate(result['processes']):
        chain = chain_key(process)
        require(chain == ordered[ordinal], 'Retained process chains are out of order.')
        generations = plan['caseGenerations'][chain[0]]
        start = len(prefix['queries'])
        queries = result['queries'][start:start + len(generations)]
        if len(queries) < len(generations):
            require(ordinal == process_count - 1, 'Incomplete process before the interrupted chain.')
            break
        at = len(prefix['resources'])
        readings = resources[at:at + len(generations) + 1]
        steps = [(g, 'exact' if i == len(generations) - 1 else 'cold' if i == 0 else 'first' if i == 1 else 'hot')
                 for i, g in enumerate(generations)]
        require([(chain_key(q), q['generation'], q['phase']) for q in queries] ==
                [(chain, g, phase) for g, phase in steps], 'Retained query sequence is incomplete.')
        require(len(readings) == len(steps) + 1 and
                all(chain_key(r) == chain and adequate(r, floor) for r in readings) and
                readings[0]['phase'] == 'process' and
                [(r['phase'], r['generation'], r['repeat']) for r in readings[1:]] ==
                [('query', g, phase == 'exact') for g, phase in steps], 'Invalid retained resource sequence.')
        verify_process(process, queries, versions[chain[2]])
        prefix['resources'].extend(readings)
        prefix['processes'].append(process)
        prefix['queries'].extend(queries)
    if mode != 'functional-only' and len(prefix['processes']) % 2:
        unpaired = prefix['processes'].pop()
        count = len(plan['caseGenerations'][unpaired['case']])
        del prefix['queries'][-count:]
        del prefix['resources'][-(count + 1):]
    retained = len(prefix['processes'])
    previous = plan.get('resumeFrom', {}).get('retainedProcesses', 0)
    limit = len(ordered) if checkpoint else len(ordered) - 1
    require(previous < retained <= limit, 'Resume source has no newly completed chains or pairs.')
    if plan.get('pairHeadroomWaitSeconds'):
        prefix['pairHeadroom'] = retained_headroom(plan, result, pairs[:retained // 2])
    reference = dict(path=str(path), sha256=digest, retainedProcesses=retained)
    return reference, receipt, plan, prefix


def verify_plans(old, new, old_candidate, new_candidate, driver):
    ignored = {'registeredUtc', 'protected', 'resumeFrom', 'fixtureRoot'}
    def parameters(plan):
        return json.dumps({k: v for k, v in plan.items() if k not in ignored}, sort_keys=True)
    require(parameters(old) == parameters(new), 'Resume plan changed the original matrix.')
    old_files, new_files = old['protected'].copy(), new['protected'].copy()
    require(old_files.pop(old_candidate) == new_files.pop(new_candidate), 'Resume candidate image changed.')
    # Each receipt pins its own driver and resume verifier. Fixture generators and runtime inputs must match.
    require(driver in old_files and driver in new_files, 'Resume plan is missing the benchmark driver.')
    old_files.pop(driver)
    new_files.pop(driver)
    helper = str(Path(driver).with_name('lsp_functional_resume.py'))
    old_files.pop(helper, None)
    require(helper in new_files, 'Resume plan is missing the resume helper.')
    new_files.pop(helper)
    require(old_files == new_files, 'Resume source, tooling or runtime dependency identity changed.')


def verify_resume(plan, result, command, context, ancestors=frozenset()):
    functional = plan['mode'] == 'functional-only'
    flag = '--resume-functional' if functional else '--resume-performance'
    opposite = '--resume-performance' if functional else '--resume-functional'
    reference = plan.get('resumeFrom')
    if not reference:
        require(flag not in command and opposite not in command and
                'resumeAdmission' not in result and 'fixtureRoot' not in plan,
                'Missing resume evidence for the benchmark command.')
        return
    require(command.count(flag) == 1 and opposite not in command and image(command, flag) == reference['path'],
            'Invalid matrix resume command.')
    actual, source, prior_plan, prefix = load_prefix(reference['path'], reference['sha256'], ancestors)
    require(actual == reference and all(source[k] == context[k] for k in (
        'candidateReportSha256', 'installedHashes', 'candidateHashes', 'baselineVersion', 'candidateVersion')),
        'Resume source qualification identifies a different candidate.')
    if not functional or 'fixtureRoot' in plan:
        require(fixture_root(reference['path'], prior_plan) == Path(plan['fixtureRoot']),
                'Resume fixture root changed.')
    driver = str(Path(__file__).with_name('benchmark_lsp_analysis.py'))
    verify_plans(prior_plan, plan, image(source['command'], '--candidate'), image(command, '--candidate'), driver)
    for key, rows in prefix.items():
        require(result[key][:len(rows)] == rows, 'Assembled evidence changed a retained process chain.')
    admission = result['resumeAdmission']
    require(len(admission) == 1 and admission[0]['phase'] == 'initial' and
            adequate(admission[0], plan['initialHeadroomGiB']), 'Resumed run lacks a qualified resource preflight.')
