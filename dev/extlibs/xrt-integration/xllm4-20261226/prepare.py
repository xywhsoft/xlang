"""Rebuild the isolated XLLM and XLLM-Session preview from two local Git commits."""

import argparse
import hashlib
from io import BytesIO
import json
import os
from pathlib import Path
import subprocess
from zipfile import ZipFile


HERE = Path(__file__).resolve().parent
XLANG = "957e5d9612166800fc098b1c1d7b22597069dc60"
XRT = "e8ce7fdca44ea0b12aecabb3e83b1b144783bd75"
INTEGRATION = "dev/extlibs/xrt-integration"
PRODUCTS = ("xllm", "xllm-session")
UPDATES = (
    ("hooks.patch", "245fb145786a9451f0059470bf460d6dd5d47f3c529ef4d7cc2ecd12ccaec67c"),
    ("dispatch.patch", "a1e50013e7cd42986cdee9cc4dac8140a7b4041389e7c35c294f9acc76b17493"),
    ("exchange.patch", "4f2c57cfebe96477683ea101048796cc0f9346d7e1aeeb41ce842941e7f64a10"),
    ("rounds.patch", "93e9ceb6376eab06c44c36249bd942c354a776c15156865e0b8d15eb272701ca"),
    ("creator.patch", "4700b166d055586b90d91b7c6bed465117c19eea6b0f3d2e27641b5e7f921fce"),
    ("wire.patch", "3dffa44a88bdc0a957afd12dd3d5133d4cd391f1a6af3c1bcdce39ebe8ef0aae"),
    ("session-core.patch", "f9e6684a11f0053275959c9dc6c1d34998f6fc335fb4b3c6c1dc42ad58f8803e"),
    ("strategy.patch", "6499e416e39115fc9fab15af6496842082201f382688a3009ddcf413a6c3215c"),
    ("events.patch", "c15751c31363e3144083d8252f6737e9bc9e0cac19f6bdbcc9131c4ba5a08df3"),
)


def git(root, *args, data=None):
    env = dict(os.environ, GIT_CEILING_DIRECTORIES=str(root.parent))
    for name in ("GIT_DIR", "GIT_WORK_TREE", "GIT_INDEX_FILE"):
        env.pop(name, None)
    return subprocess.run(["git", *args], cwd=root, env=env, input=data, stdout=subprocess.PIPE, check=True).stdout


def prepare(repository, xrt, out):
    paths = ["tools", "src/runtime", f"{INTEGRATION}/upstream.json", f"{INTEGRATION}/declarations.json"]
    paths.append("examples/learn/stdlib/21-tls/tls_lesson_identity.xl")
    paths.extend("lib/bindings/" + name for name in PRODUCTS)
    snapshot = git(repository, "-c", "core.autocrlf=false", "archive", "--format=zip", XLANG, "--", *paths)
    patch = (HERE / "package.patch").read_text(encoding="utf-8").encode()
    if hashlib.sha256(patch).hexdigest() != "49d9781630c7b45ab219c36cdbbfbd8dabce346efb35cfbbb7614734f6137a4f":
        raise ValueError("preview patch differs from the reviewed version")
    out.mkdir(parents=True, exist_ok=False)
    with ZipFile(BytesIO(snapshot)) as archive:
        for item in archive.infolist():
            if item.filename.startswith("tools/") and not item.filename.endswith(".py"):
                continue
            archive.extract(item, out)
    # Preserve the final empty line of the two recorded loopback examples.
    git(out, "-c", "core.whitespace=-blank-at-eof", "apply", "--check", "--whitespace=error", "-", data=patch)
    git(out, "-c", "core.whitespace=-blank-at-eof", "apply", "--whitespace=error", "-", data=patch)
    # The original patch can produce CRLF on Windows. Apply the next diff against LF.
    for item in ("tools/check_xllm.py", "lib/bindings/xllm/include/xlang_xllm_data.h",
                 "lib/bindings/xllm/native/data.c", "lib/bindings/xllm/test/client_peer.c"):
        file = out / item
        file.write_bytes(file.read_bytes().replace(b"\r\n", b"\n"))
    for name, digest in UPDATES:
        data = (HERE / name).read_text(encoding="utf-8").encode()
        if hashlib.sha256(data).hexdigest() != digest:
            raise ValueError("unexpected preview patch " + name)
        git(out, "-c", "core.autocrlf=false", "apply", "--check", "--whitespace=error", "-", data=data)
        git(out, "-c", "core.autocrlf=false", "apply", "--whitespace=error", "-", data=data)
    manifest = json.loads((out / INTEGRATION / "upstream.json").read_bytes())
    if manifest["revision"] != XRT:
        raise ValueError("unexpected preview revision")
    for name in PRODUCTS:
        package = out / "lib/bindings" / name
        inputs = manifest["products"][name]
        for kind in ("implementationHeader", "declarationHeader"):
            header = inputs[kind]
            content = git(xrt, "show", XRT + ":" + header["path"])
            if hashlib.sha256(content).hexdigest() != header["sha256"]:
                raise ValueError("upstream mismatch for " + header["path"])
            if kind == "implementationHeader":
                (package / "vendor" / (name + ".h")).write_bytes(content)
    session = out / "lib/bindings/xllm-session"
    for file in ("result_reference.h", "result_reference.c", "result_workload.xl"):
        output = session / "bench" / file
        output.write_bytes((HERE / "bench" / file).read_text(encoding="utf-8").encode())
    (session / "README.md").write_bytes((HERE / "lessons.md.in").read_text(encoding="utf-8").encode())
    print(out)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repository", type=Path, default=HERE.parents[3])
    parser.add_argument("--xrt", required=True, type=Path)
    parser.add_argument("--out", required=True, type=Path)
    args = parser.parse_args()
    prepare(args.repository.resolve(), args.xrt.resolve(), args.out.resolve())
