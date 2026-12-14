"""Build the local Windows x64 GCC static archive, not part of release/."""
import pathlib, subprocess, shutil, sys, os
root = pathlib.Path(__file__).resolve().parent
out = root / 'build'
out.mkdir(exist_ok=True)
gcc = shutil.which('gcc')
ar = shutil.which('ar')
if os.name != 'nt' or not gcc or not ar:
    sys.exit('Windows host with x64 Windows GCC and ar on PATH is required')
triple = subprocess.check_output([gcc, '-dumpmachine'], text=True).strip().lower()
if not triple.startswith('x86_64-') or ('mingw' not in triple and 'windows' not in triple):
    sys.exit('expected Windows x64 compiler, got ' + triple)
objects = []
for name in ('bridge', 'hook', 'buffer', 'trampoline', 'hde64'):
    obj = out / (name + '.o')
    subprocess.run([gcc, '-std=c11', '-O2', '-I' + str(root / 'include'), '-c', str(root / 'native' / (name + '.c')), '-o', str(obj)], check=True)
    objects.append(str(obj))
archive = out / 'libxlminhook.a'
if archive.exists():
    archive.unlink()
subprocess.run([ar, 'rcs', str(archive), *objects], check=True)
