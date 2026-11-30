"""Evidence for resuming independent functional-only LSP process chains."""

from hashlib import file_digest, sha256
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


def load_prefix(path, expected=None):
    path = Path(path).resolve(strict=True)
    receipt, digest = read(path, expected)
    require(receipt['schema'] == 1 and receipt['inputsVerified'] is True and
            receipt['mode'] == 'functional-only' and receipt['status'] == 'benchmark-failed' and
            receipt['performanceMatrixPassed'] is False and receipt['benchmarkExit'] == 1,
            'Resume requires an interrupted functional-only qualification.')
    plan_path = path.parent / 'benchmark/plan.json'
    plan, plan_sha = read(plan_path, receipt['planSha256'])
    result, _ = read(path.parent / 'benchmark/result.json', receipt['resultSha256'])
    require(result['planSha256'] == plan_sha and Path(result['plan']).resolve() == plan_path and
            result['status'] == receipt['benchmarkStatus'] == 'failed' and
            plan['mode'] == 'functional-only' and plan['isolatedProcesses'] is True and
            not plan.get('resumeFrom') and not result['cpuQueries'],
            'Resume source is not an original isolated functional-only run.')
    resources = result['resources']
    floor = plan['resourceFloorGiB']
    require(resources, 'Resume source has no resource readings.')
    stopped = resources[-1]
    require(result['error'] == receipt['error'] and result['error'].startswith('ResourceFloorError(') and
            stopped['requiredGiB'] == floor and all(type(stopped[k]) is int and stopped[k] >= 0
                for k in ('availablePhysical', 'availableCommit')) and not adequate(stopped, floor),
            'Resume source did not stop at a resource floor.')
    process_count, query_count = len(result['processes']), len(result['queries'])
    require(process_count == receipt['processes'] and query_count == receipt['queries'],
            'Resume source counts differ from the terminal receipt.')

    initial = resources[0]
    require(initial['phase'] == 'initial' and adequate(initial, plan['initialHeadroomGiB']),
            'Retained run has an invalid initial resource reading.')
    prefix = dict(resources=[initial], processes=[], queries=[])
    ordered = [(case, pair, variant) for case in plan['cases'] for pair in range(plan['pairs'])
               for variant in (('candidate', 'baseline') if pair % 2 else ('baseline', 'candidate'))]
    require(process_count <= len(ordered), 'Resume source has unexpected process chains.')
    versions = {'baseline': receipt['baselineVersion'], 'candidate': receipt['candidateVersion']}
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
    require(0 < len(prefix['processes']) < len(ordered), 'Resume source has no usable incomplete matrix.')
    reference = dict(path=str(path), sha256=digest, retainedProcesses=len(prefix['processes']))
    return reference, receipt, plan, prefix


def verify_plans(old, new, old_candidate, new_candidate, driver):
    ignored = {'registeredUtc', 'protected', 'resumeFrom'}
    def parameters(plan):
        return json.dumps({k: v for k, v in plan.items() if k not in ignored}, sort_keys=True)
    require(parameters(old) == parameters(new), 'Resume plan changed the original matrix.')
    old_files, new_files = old['protected'].copy(), new['protected'].copy()
    require(old_files.pop(old_candidate) == new_files.pop(new_candidate), 'Resume candidate image changed.')
    # Each receipt pins its own driver version. Fixture generators and runtime inputs must match.
    require(driver in old_files and driver in new_files, 'Resume plan is missing the benchmark driver.')
    old_files.pop(driver)
    new_files.pop(driver)
    helper = str(Path(driver).with_name('lsp_functional_resume.py'))
    if helper not in old_files:
        require(helper in new_files, 'Resume plan is missing the resume helper.')
        new_files.pop(helper)
    require(old_files == new_files, 'Resume source, tooling or runtime dependency identity changed.')


def verify_resume(plan, result, command, context):
    reference = plan.get('resumeFrom')
    if not reference:
        require('--resume-functional' not in command and 'resumeAdmission' not in result,
                'Missing resume evidence for the benchmark command.')
        return
    require(plan['mode'] == 'functional-only' and
            image(command, '--resume-functional') == reference['path'], 'Invalid functional resume command.')
    actual, source, prior_plan, prefix = load_prefix(reference['path'], reference['sha256'])
    require(actual == reference and all(source[k] == context[k] for k in (
        'candidateReportSha256', 'installedHashes', 'candidateHashes', 'baselineVersion', 'candidateVersion')),
        'Resume source qualification identifies a different candidate.')
    driver = str(Path(__file__).with_name('benchmark_lsp_analysis.py'))
    verify_plans(prior_plan, plan, image(source['command'], '--candidate'), image(command, '--candidate'), driver)
    for key, rows in prefix.items():
        require(result[key][:len(rows)] == rows, 'Assembled evidence changed a retained process chain.')
    admission = result['resumeAdmission']
    require(len(admission) == 1 and admission[0]['phase'] == 'initial' and
            adequate(admission[0], plan['initialHeadroomGiB']), 'Resumed run lacks a qualified resource preflight.')
