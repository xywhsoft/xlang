"""Refresh only the XACME vendor snapshot; never the host XRT runtime."""
import argparse
import hashlib
import json
import re
from pathlib import Path
import subprocess

parser = argparse.ArgumentParser()
parser.add_argument("--xrt", type=Path, required=True)
parser.add_argument("--ref", default="HEAD", help="committed XRT revision to snapshot")
parser.add_argument("--package", type=Path, help="XACME package tree to update or verify")
parser.add_argument("--check", action="store_true")
args = parser.parse_args()
root = Path(__file__).resolve().parents[1]
target = (args.package or root / "release/win_x64/extlibs/xacme").resolve() / "upstream"
revision = subprocess.check_output(["git", "rev-parse", "--verify", f"{args.ref}^{{commit}}"],
                                   cwd=args.xrt, text=True).strip()


def read_blob(source):
    return subprocess.check_output(["git", "show", f"{revision}:{source}"], cwd=args.xrt)


files = {
    "xacme.h": "single/extlibs/xacme.h",
    "xacme_decl.h": "single/extlibs/xacme_decl.h",
    "modules.json": "extlibs/xacme/config/modules.json",
    "LICENSE": "LICENSE",
}
contents = {name: read_blob(source) for name, source in files.items()}
wait = read_blob("include/xrt/wait.h").decode("utf-8")
contents["wait-arithmetic.h"] = ("/* Extracted shared arithmetic from upstream include/xrt/wait.h. */\n"
    + "#define XRT_WAIT_FOREVER INT64_C(-1)\n"
    + wait[wait.index("/* Shared arithmetic"):wait.rfind("#endif")]).encode()
features = sorted(set(re.findall(rb"defined\((XRT_FEATURE_[A-Z0-9_]+)\)", contents["xacme.h"])))
contents["host-features.h"] = (b"/* Declaration-only hosts already expose the complete API. */\n" +
    b"".join(b"#ifndef " + f + b"\n#define " + f + b" 1\n#endif\n" for f in features))
metadata = {"repository": "xrt", "revision": revision,
    "files": {
    name: {"source": files.get(name, "include/xrt/wait.h (arithmetic only)" if name=="wait-arithmetic.h" else "single/extlibs/xacme.h (feature guards only)"),
           "sha256": hashlib.sha256(data).hexdigest()} for name, data in contents.items()}}
contents["source.json"] = (json.dumps(metadata, ensure_ascii=False, indent=2) + "\n").encode()
for name, data in contents.items():
    path = target / name
    if args.check:
        if not path.exists() or path.read_bytes() != data:
            raise SystemExit(f"stale XACME snapshot: {name}")
    else:
        path.write_bytes(data)
print("XACME snapshot verified" if args.check else "XACME snapshot updated")
