"""Restore the isolated XWORK 4 preview on top of the model/session preview."""

import argparse
import hashlib
from io import BytesIO
import json
import os
from pathlib import Path
import subprocess
import sys
from zipfile import ZipFile


HERE = Path(__file__).resolve().parent
XLANG = "957e5d9612166800fc098b1c1d7b22597069dc60"
XRT = "e35787083e5ad680f51825d7d644bc6916dc5d5a"
INTEGRATION = "dev/extlibs/xrt-integration"
DEPENDENCIES = ("xhttp", "xhttp-policy", "xhttp-client", "xwork")


def git(root, *args, data=None):
    env = dict(os.environ, GIT_CEILING_DIRECTORIES=str(root.parent))
    for name in ("GIT_DIR", "GIT_WORK_TREE", "GIT_INDEX_FILE"):
        env.pop(name, None)
    return subprocess.run(["git", *args], cwd=root, env=env, input=data,
                          stdout=subprocess.PIPE, check=True).stdout


PATCHES = (
    ("package.patch", "94d058d28f082e341ccaebcb7878272be6ba74902b620ea2d7788dd24e638ea2"),
    ("contracts.patch", "f24cd164c7fc09525aed15b2e80dcdc47821bee30486081004242dcd3436b164"),
    ("selection.patch", "c2f11feed35c778d58e97f0ff140a41fcdca26ab68034c9fc05b09430b637468"),
    ("skills.patch", "2f2a26337ca39304595060f17959605a9824170a89489d2b9d1a7a5c60f6f05b"),
    ("bench.patch", "d0ede971916c48eea86a796921a9d020d72aa232cf845365e2f0aaa0ca85b5f9"),
    ("reuse.patch", "39fb79cf5917a0e34b285c17db610d29882b9599505e0c905e0d26c28cbb4212"),
)


def prepare(repository, xrt, out):
    patches = []
    for name, digest in PATCHES:
        data = (HERE / name).read_text(encoding="utf-8").encode()
        if hashlib.sha256(data).hexdigest() != digest:
            raise ValueError("unexpected XWORK patch " + name)
        patches.append(data)
    parent = repository / INTEGRATION / "xllm4-20261226/prepare.py"
    subprocess.run([sys.executable, "-B", parent, "--repository", repository,
                    "--xrt", xrt, "--out", out], check=True)
    # The parent preview may have been applied with core.autocrlf enabled.
    for item in (f"{INTEGRATION}/declarations.json", f"{INTEGRATION}/upstream.json",
                 "lib/bindings/xllm/include/xlang_xllm_data.h", "lib/bindings/xllm/native/data.c"):
        file = out / item
        file.write_bytes(file.read_bytes().replace(b"\r\n", b"\n"))
    paths = ["lib/bindings/" + name for name in DEPENDENCIES]
    # Native staging also needs these non-Python inputs. The Windows stack
    # probe is compiled only when the target object references ___chkstk_ms.
    paths.extend(("tools/xrt_hosted", "lib/bindings/xmqtt/hosted/win_stack_probe.S"))
    snapshot = git(repository, "-c", "core.autocrlf=false", "archive", "--format=zip", XLANG, "--", *paths)
    with ZipFile(BytesIO(snapshot)) as archive:
        archive.extractall(out)
    for patch in patches:
        git(out, "-c", "core.autocrlf=false", "apply", "--check", "--whitespace=error", "-", data=patch)
        git(out, "-c", "core.autocrlf=false", "apply", "--whitespace=error", "-", data=patch)
    manifest = json.loads((out / INTEGRATION / "upstream.json").read_bytes())
    if manifest["revision"] != XRT or len(manifest["products"]) != 25:
        raise ValueError("unexpected XRT revision or product count")
    for name in (*DEPENDENCIES, "xllm", "xllm-session"):
        inputs = manifest["products"][name]
        for kind in ("implementationHeader", "declarationHeader"):
            header = inputs[kind]
            content = git(xrt, "show", XRT + ":" + header["path"])
            if hashlib.sha256(content).hexdigest() != header["sha256"]:
                raise ValueError("unexpected upstream header " + header["path"])
            if kind == "implementationHeader":
                vendor = out / "lib/bindings" / name / "vendor" / (name + ".h")
                if name == "xwork":
                    vendor.write_bytes(content)
                elif vendor.read_bytes() != content:
                    raise ValueError("mismatched peer " + name)
    print("Restored XWORK preview at", out)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repository", type=Path, default=HERE.parents[3])
    parser.add_argument("--xrt", required=True, type=Path)
    parser.add_argument("--out", required=True, type=Path)
    args = parser.parse_args()
    prepare(args.repository.resolve(), args.xrt.resolve(), args.out.resolve())
