"""Exercise the installed package manager, project language context, build and DAP."""
import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import time

from check_lsp_automatic_workspace import DiscoveryClient

ROOT = Path(__file__).resolve().parents[2]


def language(server, sdk, project, target='win_x64'):
    folder = project.parent
    entry = folder/'main.xl'
    uri = entry.as_uri()
    source = 'import studio.math as h\nprintln(h.twice(5))\n'
    entry.write_text(source, encoding='utf8')
    client = DiscoveryClient(server, sdk/'xl.exe', folder)
    try:
        client.send('initialize', dict(workspaceFolders=[dict(uri=folder.as_uri(), name='demo')],
                    capabilities=dict(workspace=dict(workspaceFolders=True)),
                    initializationOptions=dict(automaticDiagnostics=False, checkOnSave=False,
                                               backgroundWorkspaceSymbols=False)), 1)
        msg, _ = client.reply(1)
        assert msg['result']['capabilities']['experimental']['nativeCursorCompletion']
        client.send('initialized', {})
        until = time.monotonic()+40
        while time.monotonic() < until:
            state = client.call('xlang/workspaceDiscoveryState')
            if state['completed'] and state['idle'] and not state['dirty']:
                break
            time.sleep(.05)
        assert state['projects'] == 1 and state['sources'] == 1, state
        client.open(entry, source)
        doc = dict(uri=uri)
        result = client.call('textDocument/definition', dict(textDocument=doc, position=dict(line=1, character=11)))
        first = result[0] if isinstance(result, list) and result else result
        assert first and f'/.xlang/pm/demo.xlp/{target}/studio.math/src/helper.xl' in first['uri'], result
        edited = source.replace('twice(5)', 'tw')
        client.change(entry, edited, 2)
        value = client.call('textDocument/completion', dict(textDocument=doc, version=2,
                            position=dict(line=1, character=12)))
        assert value['available'] and any(i['label'] == 'twice' for i in value['items']), str(value)[:640]
        print(target, 'native completion and definition from the installed archive passed', flush=True)
    finally:
        client.stop()


def check(sdk, work, protocol_only, server):
    work.mkdir(parents=True, exist_ok=False)
    folder = work/'工程 01'
    folder.mkdir()
    env = dict(os.environ, XLPM_CACHE=str(work/'cache'))
    for key in ('XLD_WAIT','XLD_ATTACH','XIDE_SMOKE_JIT','XIDE_SMOKE_ATTACH','XLANG_PACKAGE_PATH'):
        env.pop(key, None)
    def run(name, cmd, expected=True, cwd=folder):
        result = subprocess.run(cmd, cwd=cwd, env=env, capture_output=True, timeout=240,
                                creationflags=getattr(subprocess, 'CREATE_NO_WINDOW', 0))
        log = result.stdout+result.stderr
        (work/(name+'.log')).write_bytes(log)
        assert (result.returncode == 0) == expected, (name, result.returncode, log.decode(errors='replace')[-1000:])
        print(name, 'passed', flush=True)
        return result.stdout
    xl = sdk/'xl.exe'
    art = work/'demo.xlpkg'
    src = work/'studio.math'
    (src/'src').mkdir(parents=True)
    (src/'src/helper.xl').write_bytes((ROOT/'test/debug/helper.xl').read_bytes())
    (src/'xlang.package.json').write_text(json.dumps(dict(format='xlang-package-1', name='studio.math',
        version='1.2.0', abiVersion='1', license='MIT', description='本地双倍计算',
        targets=['win_x64','linux_x64','android_arm64'], artifact=dict(kind='source',xlSources=['src/helper.xl']))))
    run('pack', [xl,'pm','pack',src,'--out',art])
    project = folder/'demo.xlp'
    program = folder/'main.xl'
    project.write_text(json.dumps(dict(format='xlang-project-1',kind='exe',entry='main.xl',
                                  ide=dict(name='xlpm demo'),resources=[],cSources=[])), encoding='utf8')
    program.write_text('import studio.math as h\nprintln(h.twice(5))\n', encoding='utf8')

    def gui(name, *options):
        image = work/(name+'.png')
        cmd = [sdk/'xlang_ide.exe','--hidden','--frames','10','--no-session','--size','1440','940',
               '--diagnostic-root',work/(name+'-diagnostics'),'--session-root',work/'session',
               '--compiler',xl,'--project',project,'--open-file',program,*options,'--screenshot',image]
        log = run(name, cmd, cwd=sdk)
        marker = { 'build-run': b'built=1 ran=1 code=0', 'debug': b'XIDE DAP OK:' }.get(name, b'XIDE xlpm OK:')
        assert marker in log, (name, log[-512:])
        assert image.is_file() and image.stat().st_size>1024, name

    if protocol_only:
        run('install', [xl,'pm','add',art])
    else:
        gui('install', '--xlpm-smoke', art)
        gui('sdk','--xlpm-smoke','sdk')
    lock = json.loads((folder/'demo.xlp.lock.json').read_bytes())
    assert lock['targets']['win_x64']['studio.math']['version']=='1.2.0'
    if not protocol_only:
        # Compare the GUI result with a separate CLI install. Previewing an
        # upload is local and the smoke path cancels it before submission.
        twin = work/'cli'
        twin.mkdir()
        (twin/'demo.xlp').write_text(json.dumps(dict(format='xlang-project-1',kind='exe',entry='main.xl')))
        run('cli-install', [xl,'pm','add',art], cwd=twin)
        assert (twin/'demo.xlp.lock.json').read_bytes()==(folder/'demo.xlp.lock.json').read_bytes()
        gui('author-preview', '--xlpm-smoke', 'preview:'+str(art))
        module = folder/'.xlang/pm/demo.xlp/win_x64/studio.math'
        shutil.rmtree(module)
        gui('restore','--xlpm-smoke','restore')
        assert (module/'src/helper.xl').read_bytes()==(src/'src/helper.xl').read_bytes()
        assert (twin/'demo.xlp.lock.json').read_bytes()==(folder/'demo.xlp.lock.json').read_bytes()
    stage = work/'private'
    stage.mkdir()
    original = json.loads(project.read_bytes())
    snapshot = stage/'request.xlp'
    snapshot.write_text(json.dumps(dict(original, entry=str(program)), ensure_ascii=False),encoding='utf8')
    run('snapshot',[xl,'check',snapshot,'--pm-project',project])
    run('overlay',[xl,'check',program,'--pm-project',project])
    snapshot.write_text(json.dumps(dict(original, entry=str(program),packageReferences=[]), ensure_ascii=False), encoding='utf8')
    run('reject-stale',[xl,'check',snapshot,'--pm-project',project],expected=False)
    assert b'changed since snapshot' in (work/'reject-stale.log').read_bytes()
    language(server, sdk, project)
    for target in ('linux_x64', 'android_arm64'):
        copy = work/target
        copy.mkdir()
        alternate = copy/project.name
        alternate.write_text(json.dumps(dict(original, analysisTarget=target)), encoding='utf8')
        shutil.copyfile(folder/'demo.xlp.lock.json', copy/'demo.xlp.lock.json')
        shutil.copyfile(program, copy/program.name)
        run('restore-'+target, [xl,'pm','restore','--target',target,'--offline'], cwd=copy)
        language(server, sdk, alternate, target)
    if not protocol_only:
        gui('build-run', '--task','run','--wait-task')
        debug = (ROOT/'test/debug/main.xl').read_text(encoding='utf8')
        program.write_text(debug.replace('"./helper.xl"', 'studio.math'), encoding='utf8')
        gui('debug','--debug-smoke')
        # Only this fixture is eligible for the explicit native confirmation.
        # Check the GUI result against the exact per-target member, not the set.
        platform = work/'variants'/'win_x64'
        shutil.copytree(src, platform)
        doc = json.loads((platform/'xlang.package.json').read_bytes())
        doc.update(name='studio.module', targets=['win_x64'])
        doc['artifact']['cSources'] = ['src/module.c']
        (platform/'src/module.c').write_text('int fixture_answer(void){return 42;}\n', encoding='utf8')
        (platform/'LICENSE').write_text('MIT fixture', encoding='utf8')
        (platform/'xlang.package.json').write_text(json.dumps(doc), encoding='utf8')
        group = work/'module.xlset'
        info = json.loads(run('pack-set', [xl,'pm','pack-set',platform.parent,'--out',group,'--json']))['data']
        gui('native-install','--xlpm-smoke',group)
        installed = json.loads((folder/'demo.xlp.lock.json').read_bytes())['targets']['win_x64']['studio.module']
        assert installed['native'] and installed['setSha256']==info['sha256']
        assert installed['sha256']==info['implementations']['win_x64']
    print('xlpm integration passed', work, flush=True)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--sdk', type=Path, default=ROOT/'release/win_x64')
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--protocol-only', action='store_true')
    parser.add_argument('--server', type=Path)
    args = parser.parse_args()
    sdk = args.sdk.resolve()
    check(sdk,args.output.resolve(),args.protocol_only,(args.server or sdk/'xlangs.exe').resolve())
