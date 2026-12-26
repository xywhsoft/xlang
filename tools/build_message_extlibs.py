"""Build a pinned messaging library in an external cache with a verified file inventory."""
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import tarfile
import tempfile

from check_ml_extlibs import WINDOWS, command, download, sha


def static_sdk(work, spec, cc, cxx, fetch):
    base = work.parent
    archive = base / "downloads" / (spec["source"] + ".tar.gz")
    download(archive, spec["url"], spec["sha256"], fetch)
    cache = base / (spec["name"] + "-cache")
    cache.mkdir(parents=True, exist_ok=True)
    flags = ["-G", "MinGW Makefiles" if WINDOWS else "Unix Makefiles", "-DCMAKE_BUILD_TYPE=Release",
             "-DCMAKE_POSITION_INDEPENDENT_CODE=ON", "-DCMAKE_POLICY_VERSION_MINIMUM=3.5", *spec["options"]]
    identity = [spec, flags, command(["cmake", "--version"], work), sha(Path(__file__))]
    for language, compiler in (("C", cc), ("CXX", cxx)):
        path = shutil.which(compiler)
        if not path:
            raise ValueError(f"Missing compiler: {compiler}")
        flags.append(f"-DCMAKE_{language}_COMPILER={Path(path).as_posix()}")
        identity.extend(command([compiler, arg], work) for arg in ("-dumpmachine", "--version"))
    key = hashlib.sha256(json.dumps(identity, sort_keys=True).encode()).hexdigest()[:24]
    sdk = cache / key

    def inventory(folder):
        return {p.relative_to(folder).as_posix(): sha(p) for p in sorted(folder.rglob("*"))
                if p.is_file() and p != folder / "checksums.json"}

    if not sdk.exists():
        build = Path(tempfile.mkdtemp(prefix="build-", dir=cache))
        with tarfile.open(archive) as tar:
            tar.extractall(build, filter="data")
        source = build / spec["source"]
        if WINDOWS:
            for name, before, after in spec.get("windows_patches", ()):
                path = source / name
                data = path.read_bytes()
                if data.count(before.encode()) != 1:
                    raise ValueError(f"Unexpected source for {name}")
                path.write_bytes(data.replace(before.encode(), after.encode()))
        output = build / "stage"
        prefix = f"-ffile-prefix-map={build.as_posix()}=upstream"
        with (build / "compile.log").open("wb") as log:
            for args in (["cmake", "-S", source, "-B", "obj", *flags, f"-DCMAKE_C_FLAGS={prefix}",
                          f"-DCMAKE_CXX_FLAGS={prefix}"],
                         ["cmake", "--build", "obj", "--parallel", "3", "--target", spec["target"]]):
                p = subprocess.run(args, cwd=build, stdout=log, stderr=subprocess.STDOUT, timeout=1800)
                if p.returncode:
                    raise RuntimeError(f"Build failed in {build}, see compile.log")
        libraries = [p for p in (build / "obj").rglob("*.a")
                     if spec["library"] in p.name and not p.name.endswith(".dll.a")]
        if len(libraries) != 1:
            raise ValueError(f"Unexpected static libraries at {build}: {libraries}")
        output.mkdir()
        shutil.copy2(libraries[0], output / "core.a")
        for path, dest in spec["headers"].items():
            public = output / "include" / dest
            public.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(source / path, public)
        for notice in spec["notices"]:
            shutil.copy2(source / notice, output)
        (output / "checksums.json").write_text(json.dumps(inventory(output)), encoding="utf-8")
        try:
            output.rename(sdk)
        except OSError:
            if not sdk.is_dir():
                raise
    if inventory(sdk) != json.loads((sdk / "checksums.json").read_text(encoding="utf-8")):
        raise ValueError(f"Invalid SDK in {sdk}")
    return sdk
