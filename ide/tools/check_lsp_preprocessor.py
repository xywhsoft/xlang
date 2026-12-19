"""Test conditional branch changes against the native language server."""
import argparse
import json
from pathlib import Path
import tempfile

from check_language_snapshots import Client
from check_lsp_analysis_configuration import LISTS, PROFILE
from check_lsp_module_semantics import checked

ROOT = Path(__file__).resolve().parents[2]
SDK = ROOT / 'release/win_x64'


def verify(server, folder, target=0):
    entry = folder / 'main.xl'
    entry.write_text('#error "disk version"\n', encoding='utf8')
    lists = {key: [] for key in LISTS}
    lists.update(members=[entry.as_posix()], xlDefines=['APP=1', 'APP=2'])
    context = dict(schema=1, kind='project', project=(folder/'project.xlp').as_posix(),
                   configuration='release', entry=entry.as_posix(), directory=folder.as_posix(),
                   analysisProfile=PROFILE, targetKind='exe', packagePath='', lists=lists)
    if target:
        context.update(schema=3, nativeSelection="auto-aot", clangTarget=target,
                       apiLevel=24 if target == 3 else 0, activity=int(target == 3))
    config = dict(epoch=1, catalog=dict(schema=1, projects=[context],
                  selectedProject=context['project'], packagePath=''))
    client = Client(server, SDK/'xl.exe', folder)
    client.request = 1
    try:
        options = dict(automaticDiagnostics=False, checkOnSave=False, analysisConfiguration=config)
        client.send('initialize', dict(capabilities={}, initializationOptions=options), 1)
        reply, _ = client.reply(1)
        assert 'error' not in reply, reply
        client.send('initialized', {})
        if target:
            macro = ["", "XL_OS_WINDOWS", "XL_OS_LINUX", "XL_OS_ANDROID"][target]
            good = (f"#if {macro} && XL_BACKEND_CLANG && APP == 2\n"
                    "from pkg.math import add_one\n"
                    "println(add_one(1))\nprintln(app.resourceDir())\n"
                    "println(app.configDir())\nprintln(app.tempDir())\n"
                    "println(app.clipboardText())\nprintln(app.setClipboardText(\"text\"))\n"
                    "println(app.pickFile())\nprintln(app.hasPermission(\"sample\"))\n"
                    "println(app.lifecycleState())\n"
                    '#else\n#error "wrong Clang target"\n#end\n')
            cases = [(good, None), ('println(tcc.run("int main(){return 0;}"))\n', 'XL_HAS_EMBEDDED_TCC')]
            if target != 1:
                cases.append(("import clipboard\n", "unsupported on "))
            if target == 3:
                cases.append(('process.open("file")\n', "app.openUri"))
            cases.append((good, None))
            for index, (source, reason) in enumerate(cases, 1):
                if index == 1:
                    client.open(entry, source)
                else:
                    client.change(entry, source, index)
                result = checked(client, entry, index)
                assert result["ok"] == (reason is None), result
                if reason:
                    assert reason in str(result["diagnostics"]), result
            return
        version = json.loads((ROOT/'ide/data/version.json').read_text(encoding='utf8'))['displayVersion']
        major, minor, patch = map(int, version.split('.'))
        source = f'''#define 类型 int
#if XL_OS_WINDOWS && APP == 2 && XL_VERSION_CODE == {major<<16|minor<<8|patch}
func main(...) as int
    类型 b = 1
    return b
end
#else
#error "inactive target"
import "./missing.xl" as absent
#end
'''
        for index, current in enumerate((source, source.replace('APP == 2', 'APP == 3'),
                                         source, source.replace('b = 1', 'b = missing'), source), 1):
            if index == 1:
                client.open(entry, current)
            else:
                client.change(entry, current, index)
            result = checked(client, entry, index)
            assert result['ok'] == (index % 2 == 1), result
            if index == 2:
                assert 'inactive target' in str(result['diagnostics']), result
            if index == 4:
                assert 'missing' in str(result['diagnostics']), result
    finally:
        client.stop()


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--server', type=Path, default=SDK/'xlangs.exe')
    args = parser.parse_args()
    work = ROOT/'ide/build/Release'
    work.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=work, prefix='pp-check-') as tmp:
        for target in range(4):
            verify(args.server.resolve(), Path(tmp), target)
    print('PASS xlangs project defines, type macros, platform selection and Clang diagnostics on all three targets')
