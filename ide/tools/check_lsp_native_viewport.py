"""Drive the real language server with visible source ranges from XUI CodeEdit."""

import argparse
import json
import os
from pathlib import Path
import shlex
import shutil
import subprocess

from check_language_definitions import position
from check_lsp_automatic_diagnostics import AutomaticClient
from lsp_profile_inputs import digest, runtime_programs


ROOT = Path(__file__).resolve().parents[2]
METHOD = 'textDocument/inlayHint'
ROW_COUNT = 26


def run(command, cwd, env, log):
    result = subprocess.run(command, cwd=cwd, env=env, capture_output=True, timeout=180, check=False)
    log.write_bytes(result.stdout + result.stderr)
    assert result.returncode == 0, (result.returncode, log, result.stderr.decode('utf-8', 'replace')[-3000:])
    return result.stdout


def request(uri, text, interval, version):
    first, end = interval
    finish = dict(line=end, character=0) if end <= ROW_COUNT else position(text, len(text))
    return dict(textDocument=dict(uri=uri), version=version,
                range=dict(start=dict(line=first, character=0), end=finish))


def hints(text, first, end, edited):
    result = []
    for line in range(first, min(end, ROW_COUNT)):
        name = f'数{line:02}'
        kind = 'string' if edited and line == 0 else 'int'
        result.append(dict(position=position(text, text.index(name) + len(name)), label=': ' + kind, kind=1))
    return result


def check_server(server, out, document, text, edited, scenes, proof):
    client = AutomaticClient(server, out / 'absent/xl.exe', out)
    try:
        client.send('initialize',
                    dict(capabilities=dict(textDocument=dict(inlayHint={})),
                         initializationOptions=dict(automaticDiagnostics=False, checkOnSave=False,
                                                    backgroundWorkspaceSymbols=False)), 1)
        reply, _ = client.reply(1)
        assert reply['result']['capabilities']['inlayHintProvider'] == {}
        client.send('initialized', {})
        version = scenes[0]['version']
        uri = document.as_uri()
        client.open(document, text, version)
        for scene in scenes:
            changed = scene['scene'] == 'edited'
            source = edited if changed else text
            if changed:
                client.change(document, edited, scene['version'])
                client.request += 1
                client.send(METHOD, request(uri, text, scenes[0]['ranges'][0], version), client.request)
                stale, _ = client.reply(client.request)
                assert stale.get('error', {}).get('code') == -32602, stale
                proof['staleVersionError'] = -32602
            actual = []
            for first, end in scene['ranges']:
                response = client.call(METHOD, request(uri, source, (first, end), scene['version']))
                assert response == hints(source, first, end, changed), (scene, response)
                actual.extend(response)
            proof['viewports'].append(dict(**scene, hints=actual))
    finally:
        stderr = client.stop()
        (out / 'transcript.json').write_text(json.dumps(client.transcript, ensure_ascii=False, indent=2) + '\n',
                                             encoding='utf-8')
        assert client.process.returncode == 0, stderr


def check_paint(executable, out, document, env, proof):
    batches = out / 'inlay-batches.tsv'
    records = []
    expected = []
    for view in proof['viewports']:
        records.append(f"{view['version']} {len(view['hints'])}")
        expected.append(dict(scene=view['scene'], version=view['version'], painted=len(view['hints'])))
        for hint in view['hints']:
            position = hint['position']
            label = hint['label']
            assert label and not any(ch in label for ch in '\t\r\n')
            records.append(f"{position['line']} {position['character']}\t{label}")
    batches.write_bytes(('\n'.join(records) + '\n').encode('utf-8'))
    output = run([str(executable), str(document), str(batches)], out, env, out / 'inlay-paint.log')
    actual = [json.loads(line) for line in output.splitlines()]
    assert actual == expected, actual
    proof['painted'] = actual


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--xge-source', type=Path, required=True)
    parser.add_argument('--sdk', type=Path, required=True)
    parser.add_argument('--server', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--paint', action='store_true', help='apply the server replies with an SDK supporting inline hints')
    args = parser.parse_args()
    xge = args.xge_source.resolve(strict=True)
    sdk = args.sdk.resolve(strict=True)
    server = args.server.resolve(strict=True)
    out = args.output.resolve()
    windows = os.name == 'nt'
    compiler = shutil.which(os.environ.get('CC', 'gcc'))
    if not compiler:
        parser.error('Set CC or put GCC on PATH.')
    include_recipe = xge / 'config/includes.rsp'
    fixture = ROOT / 'ide/tests/lsp_native_viewport.c'
    config = sdk / 'xge_build_config.h'
    font = Path(os.environ.get('XIDE_VIEWPORT_FONT') or
                (Path(os.environ['WINDIR']) / 'Fonts/consola.ttf' if windows else
                 '/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf'))
    if not font.is_file():
        parser.error('Set XIDE_VIEWPORT_FONT to the path of a TrueType font.')
    image = sdk / ('xge.dll' if windows else 'libxge.so')
    library = sdk / 'xge.lib' if windows else image
    ide_source = ROOT / 'ide/src'
    xrt_config = xge / 'extlibs/xrt/xrt_config.h'
    paint_sources = (ide_source / 'editor/lsp_coordinates.c', ide_source / 'platform/text_utf.c') if args.paint else ()
    paint_headers = (*[path.with_suffix('.h') for path in paint_sources], xrt_config) if args.paint else ()
    inputs = (fixture, config, font, include_recipe, xge / 'include/xui.h',
              image, library, server, *paint_sources, *paint_headers)
    protected = {str(path): digest(path) for path in inputs}
    out.mkdir()
    tmp = out / 'tmp'
    tmp.mkdir()
    env = dict(os.environ, XIDE_VIEWPORT_FONT=str(font.resolve()), TEMP=str(tmp), TMP=str(tmp), TMPDIR=str(tmp))
    lib_path = 'PATH' if windows else 'LD_LIBRARY_PATH'
    env[lib_path] = str(sdk) + os.pathsep + env.get(lib_path, '')
    libraries = (['-lws2_32', '-liphlpapi', '-lgdi32', '-luser32', '-lshell32', '-lopengl32',
                  '-lole32', '-loleaut32', '-lwinmm', '-lavrt'] if windows else ['-lpthread', '-ldl'])
    executable = out / ('native-viewport.exe' if windows else 'native-viewport')
    paint_flags = ['-DXIDE_TEST_NATIVE_INLAY=1', '-I' + str(ide_source), '-include', str(xrt_config)] if args.paint else []
    command = [compiler, '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-Wno-unused-parameter',
               '-Wno-unused-function', '-Wno-cast-function-type', '-DXGE_DLL', '-DXUI_DLL', '-DXGE_DEBUGMODE=0',
               *([] if windows else ['-D_GNU_SOURCE=1']), *shlex.split(include_recipe.read_text(encoding='utf-8')),
               '-include', str(config), *paint_flags, str(fixture), *map(str, paint_sources),
               str(library), '-lm', *libraries, '-o', str(executable)]
    proof = dict(status='failed', protected=protected, compile=command, viewports=[])
    try:
        run(command, xge, env, out / 'compile.log')
        if windows:
            local_image = out / image.name
            shutil.copyfile(image, local_image)
            assert digest(local_image) == protected[str(image)]
        document = out / 'viewport.xl'
        text = ''.join(f'auto 数{i:02} = {i}\n' for i in range(ROW_COUNT))
        edited = text.replace(' = 0\n', ' = "new"\n', 1)
        document.write_bytes(text.encode('utf-8'))
        capture = run([str(executable), str(document)], out, env, out / 'viewport-captures.log')
        scenes = [json.loads(line) for line in capture.splitlines()]
        assert [row['scene'] for row in scenes] == ['top', 'folded', 'bottom', 'edited']
        top, folded, bottom, updated = scenes
        assert top['version'] > 0 and top['version'] == folded['version'] == bottom['version']
        assert updated['version'] > top['version'], scenes
        for scene in scenes:
            previous_end = -1
            for first, end in scene['ranges']:
                assert previous_end < first < end <= ROW_COUNT + 1 and first >= 0, scene
                previous_end = end
        assert len(top['ranges']) == 1 and top['ranges'][0][0] == 0
        assert (len(folded['ranges']) == 2 and folded['ranges'][0] == [0, 2] and
                folded['ranges'][1][0] == 11), folded
        assert bottom['ranges'][0][0] > 11 and bottom['ranges'][-1][1] == ROW_COUNT + 1
        assert updated['ranges'] == top['ranges'], updated
        runtime = ROOT / 'release/win_x64' if windows else None
        with runtime_programs({'server': dict(path=server, sha256=protected[str(server)])}, runtime) as selected:
            check_server(Path(selected['server']['path']), out, document, text, edited, scenes, proof)
        if args.paint:
            check_paint(executable, out, document, env, proof)
        assert document.read_bytes() == text.encode('utf-8')
        assert all(digest(path) == hexdigest for path, hexdigest in protected.items())
        proof['status'] = 'passed'
    finally:
        (out / 'result.json').write_text(json.dumps(proof, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
    coverage = 'native viewport, stdio hints and native painting' if args.paint else 'native viewport and stdio hints'
    print(f'PASS {coverage}: top, folded, bottom, edited, stale version', flush=True)


if __name__ == '__main__':
    main()
