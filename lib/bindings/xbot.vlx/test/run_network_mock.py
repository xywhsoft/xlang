"""Concatenate the actual transport sources with the loopback fixture; no network beyond localhost.

Generated files stay in this package and are removed even on failure. The test
uses the same private _vlxSubmit implementation as Locate, with the repository's
loopback-only CA substituted for system trust. It does not test Locate's own
system-trust initialization/cleanup on the success path.
"""
from pathlib import Path
import os
import subprocess

root = Path(__file__).resolve().parents[4]
pkg = Path(__file__).resolve().parents[1]
out = pkg / 'test' / '_network_mock_generated.xl'
exe = pkg / 'test' / '_network_mock_generated.exe'
xl = root / 'release' / 'win_x64' / 'xl.exe'
env = os.environ.copy()
env['XLANG_PACKAGE_PATH'] = str(root / 'lib' / 'bindings')
source = 'from "../../../../examples/learn/stdlib/21-tls/tls_lesson_identity.xl" import lessonClientContext, lessonServerContext\n'
source += ''.join((pkg / 'src' / n).read_text(encoding='utf-8') + '\n' for n in ('vlx.xl', 'request.xl', 'network.xl'))
source += (pkg / 'test' / 'network_mock_body.xl').read_text(encoding='utf-8')
if out.exists() or exe.exists():
    raise SystemExit('refusing to overwrite existing generated test')
try:
    out.write_text(source, encoding='utf-8')
    for cmd in ([str(xl), 'run', str(out)], [str(xl), 'build', str(out), '-o', str(exe)], [str(exe)]):
        subprocess.run(cmd, cwd=root, env=env, check=True, timeout=120)
finally:
    out.unlink(missing_ok=True)
    exe.unlink(missing_ok=True)
