"""Build the WebAuthn verifier and exercise it with ephemeral python-fido2 test credentials."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import hashlib
import json
import os
from pathlib import Path
import platform
import secrets
import shutil
import subprocess
import sys
import tempfile
import threading
import time
import urllib.request
import zipfile

from check_ml_extlibs import PLATFORM, ROOT, WINDOWS, archive_package, compiler_identity, sha, tree, verify


BINDING = ROOT / "lib/bindings/passkey"
LIBRARY = "xl_passkey.dll"
GO_FILE = "go1.27.5.windows-amd64.zip"
GO_SHA = "d32fac0b088b92c35df5c230fd5e8a71f3b68c5196c5c53dd349cbcb989e1847"
GO_URL = "https://go.dev/dl/" + GO_FILE
FIDO = "fido2-2.3.0-py3-none-any.whl"
FIDO_URL = "https://files.pythonhosted.org/packages/5d/3e/98772a7e5f38bf7047997d12709e308d42d492b284b66f922827505122bf/" + FIDO
FIDO_SHA = "5fccd1751dcee50a27c2d437c5469b92eaaabc85611a7b63eb51e605247014ad"


def obtain(cache, name, url, digest, fetch):
    path = cache / name
    if not path.exists() and fetch:
        cache.mkdir(exist_ok=True, parents=True)
        with urllib.request.urlopen(url, timeout=300) as response:
            data = response.read(100 * 1024 * 1024)
        if hashlib.sha256(data).hexdigest() != digest:
            raise ValueError(f"Unexpected download from {url}")
        with path.open("xb") as file:
            file.write(data)
    if not path.is_file() or sha(path) != digest:
        raise ValueError(f"Need {path} with SHA-256 {digest} from {url}")
    return path


def prepare_inputs(base, fetch):
    cache = base / "downloads"
    modules = json.loads((BINDING / "native/modules.json").read_text("utf-8"))
    for row in modules:
        repo, version = row["repository"], row["version"]
        name = "passkey-" + repo.replace("/", "-") + "-" + version + ".zip"
        obtain(cache, name, f"https://codeload.github.com/{repo}/zip/refs/tags/{version}", row["sha256"], fetch)
    obtain(cache, FIDO, FIDO_URL, FIDO_SHA, fetch)
    toolchain = obtain(cache, GO_FILE, GO_URL, GO_SHA, fetch)
    folder = base / "passkey-prep" / "v127"
    root = folder / "go"
    with zipfile.ZipFile(toolchain) as z:
        if not root.exists():
            z.extractall(folder)
        for rel in ("bin/go.exe", "pkg/tool/windows_amd64/cgo.exe", "pkg/tool/windows_amd64/compile.exe",
                    "pkg/tool/windows_amd64/link.exe", "LICENSE", "PATENTS"):
            if sha(root / rel) != hashlib.sha256(z.read("go/" + rel)).hexdigest():
                raise RuntimeError(f"Unexpected cached Go toolchain file {rel}")
    return root, modules


def stage_sources(folder, deps, cache):
    replacements = []
    modules = []
    for i, row in enumerate(deps):
        module, version = row["module"], row["version"]
        name = "passkey-" + row["repository"].replace("/", "-") + "-" + version + ".zip"
        path = cache / name
        if sha(path) != row["sha256"]:
            raise ValueError(f"Unexpected module archive {name}")
        rel = f"deps/m{i:02d}"
        with zipfile.ZipFile(path) as z:
            prefix = z.namelist()[0]
            if not z.read(prefix + "go.mod").decode().startswith("module " + module + "\n"):
                raise ValueError(f"Wrong Go module {module}")
            for member in z.infolist():
                if member.is_dir():
                    continue
                sub = member.filename.removeprefix(prefix)
                if not member.filename.startswith(prefix) or not sub or ".." in sub.split("/") or "\\" in sub:
                    raise ValueError("Invalid module path")
                dst = folder / rel / sub
                if not dst.resolve().is_relative_to((folder / rel).resolve()):
                    raise ValueError("Unexpected module path")
                dst.parent.mkdir(exist_ok=True, parents=True)
                dst.write_bytes(z.read(member))
        replacements.append(f"replace {module} => ./{rel}")
        modules.append(f"require {module} {version}")
    text = "module xlang.local/passkey\n\ngo 1.26.0\n\n" + "\n".join(modules + replacements) + "\n"
    (folder / "go.mod").write_text(text, encoding="utf-8", newline="\n")


def manifest(package, lib):
    spec = "native/" + lib.name
    config = {
        "name": "passkey", "version": "2.0.0", "format": "xlang-package-1",
        "kind": "demo6-extlib", "abiVersion": "1",
        "artifact": {"kind": "source", "xlSources": ["src/legacy.xl", "src/ceremony.xl"], "includeDirs": ["include"]},
        "links": [spec], "loadlibs": [spec], "dependencies": [],
        "native": {"singleton": True, "loadName": lib.name, "version": "0.18.2",
                   "linkage": "dynamic", "platform": PLATFORM, "sha256": sha(lib)},
    }
    (package / "xlang.package.json").write_text(json.dumps(config, indent=2) + "\n", encoding="utf-8")


def notices(source, package, modules, root):
    folder = package / "notices"
    folder.mkdir()
    for i, row in enumerate(modules):
        local = source / "deps" / f"m{i:02d}"
        texts = [p for p in sorted(local.iterdir()) if p.name.lower().startswith(("license", "notice", "patents"))]
        if not texts:
            raise ValueError(f"Missing notice for {row['module']}")
        for file in texts:
            shutil.copyfile(file, folder / (row["repository"].replace("/", "-") + "-" + file.name))
    for name in ("LICENSE", "PATENTS"):
        shutil.copyfile(root / name, folder / ("go-" + name))
    runtime = Path(shutil.which("gcc")).resolve().parent.parent / "COPYING.MinGW-w64-runtime.txt"
    shutil.copyfile(runtime, folder / runtime.name)
    shutil.copyfile(BINDING / "native/modules.json", folder / "modules.json")


def build(work, root, modules):
    package = work / "extlibs/passkey"
    library = package / "native" / LIBRARY
    library.parent.mkdir(parents=True)
    for part in ("src", "include", "examples", "test"):
        shutil.copytree(BINDING / part, package / part)
    shutil.copy2(BINDING / "README.md", package)
    source = work / "bridge"
    stage_sources(source, modules, work.parent / "downloads")
    shutil.copyfile(BINDING / "native/main.go", source / "main.go")
    notices(source, package, modules, root)
    wrapper = ROOT / "tools/passkey_cc.py"
    cc = f'"{Path(sys.executable).as_posix()}" -B "{wrapper.as_posix()}"'
    prep = work.parent / "passkey-prep"
    env = dict(os.environ, GOROOT=str(root), GOPATH=str(prep / "deps"), GOCACHE=str(prep / "buildcache-127"),
               GOMODCACHE=str(prep / "modules"), GOENV="off", GOWORK="off", GOTOOLCHAIN="local",
               GOPROXY="off", CGO_ENABLED="1", CC=cc, TMP=str(work), TEMP=str(work),
               GOMAXPROCS="1", GOGC="off", GOMEMLIMIT="768MiB", GODEBUG="asyncpreemptoff=1")
    args = [root / "bin/go.exe", "build", "-p=2", "-buildmode=c-shared", "-mod=readonly",
            "-trimpath", "-buildvcs=false", "-ldflags=-s -w -buildid= -extldflags=-Wl,--no-insert-timestamp",
            "-o", LIBRARY, "."]
    subprocess.run(args, env=env, cwd=source, check=True, timeout=2700)
    shutil.copyfile(source / LIBRARY, library)
    image = library.read_bytes()
    for path in (source, work, root, ROOT):
        if str(path).encode() in image or path.as_posix().encode() in image:
            raise ValueError(f"Leaked build path: {path}")
    manifest(package, library)
    return archive_package(package, work)


class Authenticator:
    """Fresh local software credential. No private key is written to disk."""
    def __init__(self):
        from cryptography.hazmat.primitives.asymmetric import ec
        self.key = ec.generate_private_key(ec.SECP256R1())
        self.id = secrets.token_bytes(32)
        self.challenges = set()

    def reply(self, options, mode):
        from cryptography.hazmat.primitives import hashes
        from cryptography.hazmat.primitives.asymmetric import ec
        from fido2.cose import ES256
        from fido2.utils import websafe_encode, websafe_decode
        from fido2.webauthn import AttestedCredentialData, AttestationObject, AuthenticatorData, CollectedClientData

        pub = options["publicKey"]
        create = "rp" in pub
        challenge = websafe_decode(pub["challenge"])
        if len(challenge) < 32 or challenge in self.challenges:
            raise ValueError("Unexpected WebAuthn challenge")
        self.challenges.add(challenge)
        uid = b"\x01\x02\0xl"
        rp = "example.test"
        if create:
            selection = pub["authenticatorSelection"]
            if (pub["rp"]["id"] != rp or websafe_decode(pub["user"]["id"]) != uid or
                    selection["userVerification"] != "required" or selection["residentKey"] != "required" or
                    pub["pubKeyCredParams"] != [{"type": "public-key", "alg": -7}]):
                raise ValueError("Unexpected creation options")
        else:
            allowed = pub["allowCredentials"]
            if (pub["rpId"] != rp or pub["userVerification"] != "required" or len(allowed) != 1 or
                    websafe_decode(allowed[0]["id"]) != self.id):
                raise ValueError("Unexpected assertion options")
        kind = "webauthn.create" if create else "webauthn.get"
        origin = "https://example.test" if mode != "origin" else "https://different.test"
        data = CollectedClientData.create(kind, challenge, origin)
        flags = AuthenticatorData.FLAG.UP
        if mode != "unverified":
            flags |= AuthenticatorData.FLAG.UV
        rp_hash = hashlib.sha256(rp.encode("ascii")).digest()
        fields = {"clientDataJSON": websafe_encode(data)}
        if create:
            credential = AttestedCredentialData.create(bytes(16), self.id, ES256.from_cryptography_key(self.key.public_key()))
            auth = AuthenticatorData.create(rp_hash, flags | AuthenticatorData.FLAG.AT, 1, credential)
            fields["attestationObject"] = websafe_encode(AttestationObject.create("none", auth, {}))
        else:
            count = 3 if mode == "second" else 2
            auth = AuthenticatorData.create(rp_hash, flags, count)
            key = self.key if mode != "different-key" else ec.generate_private_key(ec.SECP256R1())
            sig = key.sign(auth + data.hash, ec.ECDSA(hashes.SHA256()))
            fields.update(authenticatorData=websafe_encode(auth), signature=websafe_encode(sig), userHandle=websafe_encode(uid))
        return {"id": websafe_encode(self.id), "rawId": websafe_encode(self.id), "type": "public-key",
                "response": fields, "clientExtensionResults": {}}


STEPS = ("create", "origin", "unverified", "different-key", "first", "counter", "second")


def emulate(prefix, stop):
    device = Authenticator()
    for step in STEPS:
        base = str(prefix) + "-" + step
        deadline = time.monotonic() + 180
        while not Path(base + ".ready").exists():
            if stop.is_set() or time.monotonic() > deadline:
                raise TimeoutError(f"Missing requests for {step}")
            time.sleep(0.05)
        data = json.loads(Path(base + ".options").read_text(encoding="utf-8-sig"))
        reply = device.reply(data, step)
        tmp = Path(base + ".tmp")
        tmp.write_text(json.dumps(reply), encoding="utf-8")
        tmp.replace(base + ".json")
    return len(device.challenges)


def exercise(work, package):
    from importlib.metadata import version
    import cryptography

    folder = work / "reference"
    with zipfile.ZipFile(work.parent / "downloads" / FIDO) as z:
        z.extractall(folder)
    sys.path.insert(0, str(folder))
    import fido2
    if not Path(fido2.__file__).is_relative_to(folder) or version("fido2") != "2.3.0":
        raise RuntimeError("Unexpected python-fido2 installation")
    peers = {}
    stop = threading.Event()

    def prepare(case, source):
        if source.name != "flow.xl":
            return []

        def arguments(mode):
            path = case / mode
            peers[mode] = pool.submit(emulate, path, stop)
            return [str(path)]
        return arguments

    with ThreadPoolExecutor(2) as pool:
        try:
            tests = verify(package, package / "native" / LIBRARY, work, prepare=prepare)
        finally:
            stop.set()
    if [peers[mode].result() for mode in ("jit", "aot")] != [len(STEPS), len(STEPS)]:
        raise RuntimeError("Missing independent WebAuthn fixture cases")
    return tests, {"provider": "python-fido2", "version": version("fido2"), "sha256": FIDO_SHA,
                   "cryptography": cryptography.__version__, "stepsPerMode": STEPS,
                   "credentialType": "ES256", "acceptedCounters": [1, 2, 3]}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--work", type=Path, required=True)
    parser.add_argument("--fetch", action="store_true")
    parser.add_argument("--verify-rebuild", action="store_true")
    args = parser.parse_args()
    base = args.work.resolve()
    if base.is_relative_to(ROOT) or sys.version_info < (3, 12):
        parser.error("Choose an external work directory and Python 3.12+")
    if not WINDOWS or platform.machine().lower() not in ("amd64", "x86_64"):
        parser.error("Use Windows x64 for the WebAuthn fixture")
    base.mkdir(parents=True, exist_ok=True)
    work = Path(tempfile.mkdtemp(prefix=f"passkey-{PLATFORM}-", dir=base))
    print(work, flush=True)
    compiler, sources = compiler_identity(), tree(BINDING)
    builders = {name: sha(ROOT / "tools" / name) for name in
                ("check_passkey_extlib.py", "passkey_cc.py", "check_ml_extlibs.py", "check_core_extlibs.py")}
    root, modules = prepare_inputs(base, args.fetch)
    binutils = {}
    for name in ("gcc", "objcopy", "objdump"):
        if not shutil.which(name):
            parser.error("Need MinGW w64devkit GCC and binutils")
        version = subprocess.check_output([name, "--version"], timeout=30, encoding="utf-8", errors="replace")
        binutils[name] = {"version": version.splitlines()[0], "sha256": sha(Path(shutil.which(name)))}
    archive, package = build(work, root, modules)
    library = package / "native" / LIBRARY
    imports = subprocess.check_output(["objdump", "-p", library], timeout=30, encoding="utf-8", errors="replace")
    dlls = sorted(s.split("DLL Name:", 1)[1].strip().lower() for s in imports.splitlines() if "DLL Name:" in s)
    if dlls != ["kernel32.dll", "msvcrt.dll"]:
        raise RuntimeError(f"Unexpected DLL imports: {dlls}")
    tests, reference = exercise(work, package)
    report = {
        "name": "passkey", "platform": PLATFORM, "compiler": compiler, "sources": sources, "tests": tests,
        "installed": False, "archive": archive.as_posix(), "archiveSha256": sha(archive),
        "reference": reference, "builders": builders, "upstreamVersion": modules[0]["version"],
        "nativeSha256": sha(library), "imports": dlls, "go": {"archive": GO_FILE, "sha256": GO_SHA},
        "modules": modules, "toolchain": binutils, "notices": tree(package / "notices"),
        "checks": ["check", "JIT", "AOT", "go-webauthn, ephemeral independent FIDO2 ES256 authenticator",
                   "registration, two successful user-verified assertions and persisted counter updates",
                   "origin, account binding, user verification, signature, counter, single-use and malformed replies"],
    }
    if args.verify_rebuild:
        other = Path(tempfile.mkdtemp(prefix=f"passkey-{PLATFORM}-repeat-", dir=base))
        second, _ = build(other, root, modules)
        if sha(archive) != sha(second):
            raise ValueError(f"Rebuild differs: {second}")
        report["rebuild"] = {"archive": second.as_posix(), "archiveSha256": sha(second)}
        report["checks"].append("byte-identical archives built in separate directories")
    if compiler_identity() != compiler or tree(BINDING) != sources:
        raise RuntimeError("Compiler or bindings changed during verification")
    if any(sha(ROOT / "tools" / name) != digest for name, digest in builders.items()):
        raise RuntimeError("Verification tools changed during verification")
    (work / "verification.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(f"Verified {len(tests)} cases in {package}")


if __name__ == "__main__":
    main()
