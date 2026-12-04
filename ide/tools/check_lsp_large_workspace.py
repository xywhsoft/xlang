"""Exercise foreground latency, index retirement and reopening in a large workspace."""
import argparse
import copy
import json
from pathlib import Path
import sys
import time

from benchmark_lsp_analysis import Counters, sha
from check_language_definitions import position
from check_lsp_automatic_diagnostics import AutomaticClient
from check_lsp_frontend_cancel import params
from check_lsp_module_semantics import checked, initialize, source
from lsp_linux_counters import LinuxCounters
from lsp_profile_inputs import runtime_programs

ROOT = Path(__file__).resolve().parents[2]
COMPLETION='textDocument/completion'
SIGNATURE='textDocument/signatureHelp'
CHECK='xlang/check'
WORKSPACE='workspace/symbol'
TAIL=('func choose(int left,string right) as int\r\n return left\r\nend\r\n'
      'func main(...) as int\r\n int doneLocal=choose(7,"hello")\r\n return doneLocal\r\nend\r\n')


def send(method,data=None,rid=None):
    message=dict(jsonrpc='2.0',method=method,params=data or {})
    if rid is not None: message['id']=rid
    return message


def setup(folder, unit_count):
    main=folder/'入口😀.xl'
    light='\ufeff// 编辑😀\r\n'+TAIL
    members={main:light}
    markers={}
    digits=max(2,len(str(unit_count-1)))
    for i in range(unit_count):
        suffix=f'{i:0{digits}d}'
        path=folder/f'unit_{suffix}.xl'
        marker=f'workspaceNeedle_{suffix}'
        original=source(220,i,True).replace('export func compute(',f'export func {marker}(')
        members[path]=original
        markers[path]=marker
    for path,body in members.items(): path.write_bytes(body.encode('utf8'))
    assert sum(body.count('\n') for body in members.values())>=6250*unit_count
    return main,members,markers


def run(server, version, runtime, output, require_reclamation, unit_count=16,
        require_idle_trim=False, preempt_idle_trim=False, close_cycles=1, search_on_close=False,
        member_edits=False):
    if output.is_relative_to((ROOT/'release').resolve()):
        raise ValueError('Write workspace evidence outside the release directory.')
    output.mkdir(parents=True,exist_ok=False)
    folder=output/'workspace'
    folder.mkdir()
    main,members,markers=setup(folder,unit_count)
    member_paths=tuple(markers)
    marker=markers[member_paths[-1]]
    index_timeout=60*max(1,unit_count//16)
    heavy=source(512,0,True).split('export func compute(')[0]+TAIL
    light=members[main]
    current=light.replace('doneLocal','doneCurrent').replace('编辑','新版编辑')
    windows=sys.platform=='win32'
    engine_names=('xl.dll','xlc.dll') if windows else ('libxl.so','libxlc.so')
    memory_field='private' if windows else 'privateResident'
    helpers=('check_lsp_frontend_cancel.py','check_lsp_module_semantics.py','check_lsp_automatic_diagnostics.py',
             'check_language_snapshots.py','check_language_definitions.py','benchmark_lsp_analysis.py',
             'lsp_linux_counters.py','lsp_profile_inputs.py')
    protected={str(path):sha(path) for path in (*members,server,*(runtime/name for name in engine_names),Path(__file__),
                                               *(Path(__file__).with_name(name) for name in helpers))}
    evidence=dict(status='failed', serverVersion=version, serverSha256=protected[str(server)],
                  platform=sys.platform, memoryField=memory_field,
                  sourceLines=sum(body.count('\n') for body in members.values()), roots=len(members),
                  samples=[], protected=protected, phases=[], resources=[], requireReclamation=require_reclamation,
                  requireIdleTrim=require_idle_trim, preemptIdleTrim=preempt_idle_trim,
                  closeCycles=close_cycles, searchOnClose=search_on_close, repeatedClose=[], memberEdits=[],
                  indexTimeoutSeconds=index_timeout)
    counters=Counters() if windows else LinuxCounters()

    def snapshot(label):
        counters.qualify(evidence['resources'], 3, phase=label)
        evidence['samples'].append(dict(phase=label,**counters.memory(client)))

    def stats():
        return client.call('xlang/workspaceSymbolStats')['background']

    def retained_stores():
        values=client.call('xlang/analysisStats')
        return {name:values[name] for name in ('moduleStore','entityStore')}

    def wait(predicate, label, timeout=60):
        deadline=time.monotonic()+timeout
        while True:
            counters.qualify(evidence['resources'],3,phase=label)
            value=stats()
            assert not value['failed'],value
            if predicate(value): return value
            assert time.monotonic()<deadline, (label, value)
            time.sleep(.02)

    def exercise_member_edits():
        for phase in range(2):
            for member in member_paths[-4:]:
                original=markers[member]
                renamed=original.replace('workspaceNeedle_', 'movedNeedle_', 1)
                stale, expected=(original,renamed) if phase==0 else (renamed,original)
                body=members[member].replace(original,renamed) if phase==0 else members[member]
                previous=stats()['completed']
                member.write_bytes(body.encode('utf8'))
                started=time.perf_counter_ns()
                client.send('workspace/didChangeWatchedFiles',dict(changes=[dict(uri=member.as_uri(),type=2)]))
                rebuilt=wait(lambda bg:bg['completed']>previous and not bg['running'] and not bg['pending'],
                             'member-edit')
                elapsed=(time.perf_counter_ns()-started)/1e6
                assert rebuilt['captured']==1 and rebuilt['reused']==len(members)-1,rebuilt
                offset=body.index(expected)
                location=dict(uri=member.as_uri(),range=dict(start=position(body,offset),
                                                             end=position(body,offset+len(expected))))
                rows=client.call(WORKSPACE,dict(query=expected))
                assert len(rows)==1 and rows[0]['name']==expected and rows[0]['location']==location,rows
                assert client.call(WORKSPACE,dict(query=stale))==[]
                evidence['memberEdits'].append(dict(member=member.stem,phase=phase,wallMs=elapsed,work=rebuilt))

    def cursor(method, body, doc_version):
        start=time.perf_counter()
        result=client.call(method,params(method,main,body,doc_version))
        assert result['version']==doc_version and result['analysis']['workerThreadId']!=result['analysis']['captureThreadId'],result
        if method==COMPLETION:
            label='doneLocal' if 'doneLocal' in body else 'doneCurrent'
            assert [item['label'] for item in result['items']]==[label],result
        else:
            assert result['activeParameter']==1 and result['signatures'][result['activeSignature']]['label']=='choose(int left, string right) as int',result
        evidence['phases'].append(dict(name=method,version=doc_version,wallMs=(time.perf_counter()-start)*1000))

    try:
        counters.qualify(evidence['resources'],3,phase='initial')
        with runtime_programs({'server':dict(path=str(server),sha256=protected[str(server)])},
                              None if server.parent==runtime else runtime) as lease:
            client=AutomaticClient(lease['server']['path'],folder/'no-executor/xl.exe',folder)
            try:
                info=initialize(client,main,list(members),folder,background_workspace_symbols=True)
                assert info['serverInfo']['version']==version,info
                initial_configuration=client.transcript[0]['send']['params']['initializationOptions']['analysisConfiguration']
                client.open(main,light,1)
                running=wait(lambda bg:bg['running'],'idle-start')
                snapshot('indexing')
                cursor(COMPLETION,light,1)
                cursor(SIGNATURE,light,1)
                cancelled=stats()
                assert cancelled['cancelled']>running['cancelled'],(running,cancelled)
                evidence['phases'].append(dict(name='foreground-preempts-idle', before=running,after=cancelled))

                client.change(main,heavy,2)
                queries=dict(workspace=(10,WORKSPACE,dict(query=marker)),
                             completion=(11,COMPLETION,params(COMPLETION,main,heavy,2)),
                             signature=(12,SIGNATURE,params(SIGNATURE,main,heavy,2)),
                             check=(13,CHECK,params(CHECK,main,heavy,2)))
                changed=dict(textDocument=dict(uri=main.as_uri(),version=3),contentChanges=[dict(text=current)])
                rebuild_started=time.perf_counter()
                client.batch([*[send(method,data,rid) for rid,method,data in queries.values()],
                              send('xlang/diagnosticStats',{},14),
                              send('$/cancelRequest',dict(id=11)),send('textDocument/didChange',changed)])
                ids={rid for rid,_,_ in queries.values()}|{14}
                replies={}
                while len(replies)<len(ids):
                    reply=client.next()
                    rid=reply.get('id')
                    if rid in ids:
                        assert rid not in replies,reply
                        replies[rid]=reply
                evidence['replies']=replies
                expected={10:-32801,11:-32800,12:-32801,13:-32801}
                assert all(replies[rid].get('error',{}).get('code')==code for rid,code in expected.items()),replies
                assert 'result' in replies[14],replies[14]
                assert not any(item.get('version')==2 and item['diagnostics'] for item in client.events),client.events
                evidence['phases'].append(dict(name='concurrent-cancellation',codes=expected))
                snapshot('cancelled')

                cursor(COMPLETION,current,3)
                cursor(SIGNATURE,current,3)
                check=checked(client,main,3)
                assert check['ok'] and not check['count'] and check['semanticDefinitions'],check
                complete=wait(lambda bg:bg['completed']>=1 and not bg['pending'] and not bg['running'],
                              'rebuilt',index_timeout)
                rebuild_ms=(time.perf_counter()-rebuild_started)*1000
                assert complete['roots']==len(members) and complete['index.rows']>1750*unit_count//8,complete
                snapshot('indexed')

                navigation={}
                for i in (0,unit_count//2,unit_count-1):
                    member=member_paths[i]
                    needle=markers[member]
                    body=members[member]
                    begin=body.index(needle)
                    location=dict(uri=member.as_uri(),range=dict(start=position(body,begin),
                                                                 end=position(body,begin+len(needle))))
                    started=time.perf_counter()
                    answer=client.call(WORKSPACE,dict(query=needle))
                    elapsed=(time.perf_counter()-started)*1000
                    assert len(answer)==1 and answer[0]['name']==needle and answer[0]['location']==location,answer
                    warmed=client.call('xlang/workspaceSymbolStats')
                    assert warmed['reused']==len(members) and not warmed['captured'],warmed
                    navigation[needle]=dict(wallMs=elapsed,symbols=answer)
                evidence['phases'].append(dict(name='current-full-cohort-and-warm-navigation', background=complete,
                                               rebuildWallMs=rebuild_ms,navigation=navigation,
                                               foreground={k:v for k,v in warmed.items() if k!='background'}))
                if member_edits:
                    exercise_member_edits()

                # Edits can leave a different live set than the initial index build.
                # Measure the state this close actually starts from.
                snapshot('before-close')
                client.send('textDocument/didClose',dict(textDocument=dict(uri=main.as_uri())))
                packet=dict(epoch=2,catalog=dict(schema=1,projects=[],selectedProject='',packagePath=''))
                stamp=client.call('xlang/configureAnalysis',packet)
                assert stamp['epoch']==2 and not stamp['projects'],stamp
                if search_on_close:
                    assert client.call(WORKSPACE,dict(query=marker))==[]
                if preempt_idle_trim:
                    retiring=wait(lambda bg:bg['epoch']==2 and bg['running'],'retiring')
                    client.open(main,light,1)
                    cursor(COMPLETION,light,1)
                    cursor(SIGNATURE,light,1)
                    preempted=stats()
                    assert preempted['cancelled']>retiring['cancelled'],(retiring,preempted)
                    evidence['phases'].append(dict(name='foreground-preempts-retirement',before=retiring,after=preempted))
                    client.send('textDocument/didClose',dict(textDocument=dict(uri=main.as_uri())))
                emptied=wait(lambda bg:bg['epoch']==2 and not bg['pending'] and not bg['running'] and
                             not bg['index.rows'],'removed')
                assert not emptied['index.rows'] and client.call(WORKSPACE,dict(query=marker))==[],emptied
                snapshot('removed')
                evidence['closedStores']=retained_stores()
                memory = {sample['phase']: sample[memory_field] for sample in evidence['samples']}
                evidence['reclaimedPrivateBytes'] = memory['before-close'] - memory['removed']
                if require_reclamation:
                    assert evidence['reclaimedPrivateBytes'] >= 256*1024**2, (
                        'workspace close reclaimed less than 256 MiB of private memory', memory)
                if require_idle_trim:
                    assert memory['removed'] < 256*1024**2, memory

                for cycle in range(2,close_cycles+1):
                    epoch=2*cycle-1
                    configuration=copy.deepcopy(initial_configuration)
                    configuration['epoch']=epoch
                    stamp=client.call('xlang/configureAnalysis',configuration)
                    assert stamp['epoch']==epoch and stamp['projects']==1,stamp
                    client.open(main,light,1)
                    client.change(main,current,2)
                    cursor(COMPLETION,current,2)
                    cursor(SIGNATURE,current,2)
                    indexed=wait(lambda bg:bg['epoch']==epoch and not bg['pending'] and not bg['running'] and
                                 bg['index.rows']>1750*unit_count//8,f'cycle-{cycle}-indexed',index_timeout)
                    assert indexed['roots']==len(members),indexed
                    assert client.call(WORKSPACE,dict(query=marker))==navigation[marker]['symbols']
                    before=counters.memory(client)

                    client.send('textDocument/didClose',dict(textDocument=dict(uri=main.as_uri())))
                    stamp=client.call('xlang/configureAnalysis',dict(packet,epoch=epoch+1))
                    assert stamp['epoch']==epoch+1 and not stamp['projects'],stamp
                    if search_on_close:
                        assert client.call(WORKSPACE,dict(query=marker))==[]
                    closed=wait(lambda bg:bg['epoch']==epoch+1 and not bg['pending'] and not bg['running'] and
                                not bg['index.rows'],f'cycle-{cycle}-closed')
                    assert not closed['roots'] and client.call(WORKSPACE,dict(query=marker))==[],closed
                    after=counters.memory(client)
                    evidence['repeatedClose'].append(dict(cycle=cycle,indexed=before,closed=after,
                                                          stores=retained_stores()))
                    if require_idle_trim:
                        assert after[memory_field] < 256*1024**2,(cycle,after[memory_field])

                client.open(main,light,1)
                cursor(COMPLETION,light,1)
                cursor(SIGNATURE,light,1)
                assert client.call(WORKSPACE,dict(query=marker))==[]
                smaller=copy.deepcopy(initial_configuration)
                smaller['epoch']=2*close_cycles+1
                member=member_paths[0]
                smaller['catalog']['projects'][0]['lists']['members']=[main.as_posix(),member.as_posix()]
                stamp=client.call('xlang/configureAnalysis',smaller)
                assert stamp['epoch']==smaller['epoch'] and stamp['projects']==1,stamp
                reopened=wait(lambda bg:bg['epoch']==smaller['epoch'] and not bg['pending'] and not bg['running'],'reopened')
                assert reopened['roots']==2 and reopened['index.rows']>220,reopened
                assert client.call(WORKSPACE,dict(query=marker))==[]
                new_rows=client.call(WORKSPACE,dict(query=markers[member]))
                assert len(new_rows)==1 and new_rows[0]['location']['uri']==member.as_uri(),new_rows
                snapshot('reopened')
                evidence['phases'].append(dict(name='remove-workspace-and-reopen-smaller-workspace',closed=emptied,reopened=reopened))
                assert all(sum(row.get('receive',{}).get('id')==rid for row in client.transcript)==1 for rid in ids)
            finally:
                stderr=client.stop()
                (output/'transcript.json').write_text(json.dumps(client.transcript,ensure_ascii=False,indent=2)+'\n',encoding='utf8')
                (output/'stderr.log').write_text(stderr,encoding='utf8')
                evidence.update(exit=client.process.returncode,stderr=stderr,pid=client.process.pid)
                assert client.process.returncode==0 and not stderr, evidence
        assert all(sha(path)==digest for path,digest in protected.items())
        evidence['status']='passed'
    except BaseException as error:
        evidence['error']=repr(error)[:3000]
        raise
    finally:
        (output/'result.json').write_text(json.dumps(evidence,ensure_ascii=False,indent=2)+'\n',encoding='utf8')
    print(json.dumps(dict(status=evidence['status'],version=version,roots=evidence['roots'],sourceLines=evidence['sourceLines'],
                          samples=evidence['samples'])),flush=True)


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--server',type=Path,required=True)
    parser.add_argument('--version',required=True)
    parser.add_argument('--output',type=Path,required=True)
    parser.add_argument('--require-reclamation',action='store_true',help='Check the private member actor was retired.')
    parser.add_argument('--units',type=int,choices=(4,8,16,160),default=16,
                        help='Number of closed source members. Use 160 for over one million source lines.')
    parser.add_argument('--require-idle-trim',action='store_true',help='Check private commit (Windows) or private residency (Linux) falls below 256 MiB after close.')
    parser.add_argument('--preempt-idle-trim',action='store_true',help='Reopen the file while empty-scope maintenance runs.')
    parser.add_argument('--close-cycles',type=int,default=1,help='Repeat full workspace retirement in the same server process.')
    parser.add_argument('--search-on-close',action='store_true',help='Search the empty catalog before idle cleanup.')
    parser.add_argument('--member-edits',action='store_true',help='Change and restore symbols in four closed members.')
    args=parser.parse_args()
    if sys.platform not in ('win32','linux'):parser.error('This process-counter test requires Windows or Linux.')
    if args.close_cycles<1:parser.error('--close-cycles must be at least 1.')
    runtime=(ROOT/'release'/('win_x64' if sys.platform=='win32' else 'linux_x64')).resolve(strict=True)
    run(args.server.resolve(strict=True),args.version,runtime,args.output.resolve(),args.require_reclamation,
        args.units,args.require_idle_trim,args.preempt_idle_trim,args.close_cycles,args.search_on_close,args.member_edits)
