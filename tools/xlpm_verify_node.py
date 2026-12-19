"""Link an XGE source submission inside one disposable offline container per target."""
import argparse
from hashlib import sha256
from io import BytesIO
import json
from pathlib import Path
import re
import subprocess
import zipfile

LIMIT = 1 << 20
TARGETS = ("win_x64", "linux_x64", "android_arm64")
IMAGE = re.compile(r"[a-z0-9][a-z0-9._/-]*@sha256:([a-f0-9]{64})")

# The controller never extracts an archive or runs the compiler. This program
# is passed verbatim to Python in the isolated guest, without user interpolation.
GUEST = r"""
from hashlib import sha256
import json, os, re, subprocess, sys, tempfile
from pathlib import Path

def check(ok, stage):
    if not ok:
        raise SystemExit(stage)

def digest(path):
    return sha256(path.read_bytes()).hexdigest()

def invoke(*args):
    with tempfile.TemporaryFile() as output:
        child = subprocess.run([xl, *args], stdin=subprocess.DEVNULL, stdout=output,
                               stderr=subprocess.DEVNULL, timeout=720)
        check(child.returncode == 0, 'failed at ' + args[0] + ' ' + args[1])
        output.seek(0)
        return output.read(1 << 20)

def verify(xl_path, target, raw):
    global xl
    xl = xl_path
    work = Path(tempfile.mkdtemp()).resolve()
    os.chdir(work)
    os.environ.update(HOME=str(work), XLPM_CACHE=str(work/'cache'), TEMP=str(work), TMPDIR=str(work))
    archive = Path('candidate.xlpkg')
    archive.write_bytes(raw)
    package = json.loads(invoke('pm','publish',str(archive),'--dry-run','--submit','--offline','--json'))['data']
    name = package['name']
    units = package['artifact'].get('cSources')
    check(re.fullmatch(r'[a-z][a-z_0-9]{0,47}\.[a-z][a-z_0-9]{0,47}',name)
          and units and target in package['targets'], 'invalid native manifest')
    Path('main.xl').write_text('import ' + name + ' as checked\nprintln(1)\n',encoding='utf8')
    Path('app.xlp').write_text(json.dumps(dict(format='xlang-project-1',kind='exe',entry='main.xl')),encoding='utf8')
    invoke('pm','add',str(archive),'--target',target,'--allow-native','--offline')
    lock = Path('app.xlp.lock.json')
    graph = json.loads(lock.read_bytes())['targets'][target]
    check(set(graph)=={name} and graph[name]['sha256']==sha256(raw).hexdigest() and graph[name]['native'],
          'unexpected installed graph')
    plan = Path('plan.json')
    out = Path(dict(win_x64='app.exe',linux_x64='app',android_arm64='app.so')[target])
    flags = ['--activity'] if target=='android_arm64' else []
    invoke('build','app.xlp','--target',target,'--cc','clang','-O0','--plan-json',str(plan),'-o',str(out),*flags)
    details = json.loads(plan.read_bytes())
    installed = work/'.xlang/pm/app.xlp'/target/name
    [selected] = details['packages']
    check(details['target']==target and details['backend']=='clang' and selected['name']==name
          and Path(selected['dir']).resolve()==installed and selected['version']==package['version']
          and selected['abiVersion']==package['abiVersion'] and not selected['dependencies']
          and {installed/unit for unit in units}=={Path(p).resolve() for p in details['cSources']},
          'unexpected compiler inputs')
    with out.open('rb') as f:
        head = f.read(64)
        if target=='win_x64':
            f.seek(int.from_bytes(head[60:64],'little'))
            check(head[:2]==b'MZ' and f.read(6)==b'PE\0\0\x64\x86','wrong PE')
        else:
            check(head[:6]==b'\x7fELF\x02\x01' and int.from_bytes(head[18:20],'little')==
                  (183 if target=='android_arm64' else 62),'wrong ELF')
    print(json.dumps(dict(target=target,artifact=digest(out),lock=digest(lock),plan=digest(plan))))

verify('/opt/xlang/xl',sys.argv[1],sys.stdin.buffer.read((1<<20)+1))
"""


def read_targets(raw):
    if not 0 < len(raw) <= LIMIT:
        raise ValueError("expected a source archive up to 1 MiB")
    with zipfile.ZipFile(BytesIO(raw)) as source:
        manifest = source.getinfo("xlang.package.json")
        if (len(source.infolist()) > 128 or manifest.compress_type != zipfile.ZIP_STORED
                or manifest.file_size > 32768 or manifest.compress_size != manifest.file_size):
            raise ValueError("unexpected archive layout")
        data = json.loads(source.read(manifest))
    targets = data["targets"]
    if (not isinstance(targets, list) or not 1 <= len(targets) <= 3
            or any(t not in TARGETS for t in targets) or len(set(targets)) != len(targets)
            or not data["artifact"].get("cSources")):
        raise ValueError("expected C sources and explicit platform targets")
    return targets


def qualify(raw, image):
    match = IMAGE.fullmatch(image)
    if not match:
        raise ValueError("specify the local verifier image by name@sha256:digest")
    builds = []
    for target in read_targets(raw):
        cmd = ["docker", "run", "--rm", "-i", "--pull=never", "--network=none", "--read-only",
               "--cap-drop=ALL", "--security-opt=no-new-privileges", "--pids-limit=128",
               "--memory=2g", "--memory-swap=2g", "--cpus=2", "--user=65534:65534", "--log-driver=none",
               "--tmpfs=/tmp:rw,nosuid,nodev,size=1024m,mode=1777", "--workdir=/tmp",
               "--entrypoint=/usr/bin/timeout", image, "-k", "10", "900",
               "/usr/bin/python3", "-I", "-B", "-c", GUEST, target]
        result = subprocess.run(cmd, input=raw, capture_output=True, timeout=950)
        if result.returncode:
            raise RuntimeError(f"{target} failed in verifier ({result.returncode}): "
                               f"{result.stderr[:256].decode('utf8', errors='replace')!r}")
        row = json.loads(result.stdout)
        if (set(row) != {"target","artifact","plan","lock"} or row["target"] != target
                or not all(re.fullmatch("[0-9a-f]{64}", row[k]) for k in ("artifact","plan","lock"))):
            raise ValueError("invalid response from verification node")
        builds.append(row)
    return dict(format="xlpm-offline-link-1", sha256=sha256(raw).hexdigest(), image=match[1], builds=builds)


def generate(archive, image, output):
    with archive.open("rb") as src:
        result = qualify(src.read(LIMIT + 1), image)
    with output.open("x", encoding="utf8") as stream:
        json.dump(result, stream, indent=2)
        stream.write("\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path)
    parser.add_argument("--image", required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    generate(args.archive, args.image, args.output)
