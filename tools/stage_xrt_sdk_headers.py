"""Keep private on-disk XRT headers in sync with the compiler VFS inputs."""

import argparse
import hashlib
import json
import time
from pathlib import Path
from tempfile import NamedTemporaryFile


ROOT = Path(__file__).resolve().parents[1]


def stage(include, *, check=False, root=ROOT):
    include = Path(include).resolve()
    lock = json.loads((root / "lib/xrt/xrt.snapshot.json").read_bytes())
    # Verify both sources before changing any private file. Package source
    # builds can read these paths before TCC consults its builtin catalog.
    headers = {}
    for field, source in (("implementation", root / "lib/xrt/xrt.h"),
                          ("declarations", include / "xrt_decl.h")):
        data = source.read_bytes()
        if hashlib.sha256(data).hexdigest() != lock[field]["sha256"].lower():
            raise ValueError(f"XRT SDK input does not match the snapshot: {source}")
        headers[source.name] = data

    # These xlang ABI headers can shadow the built-in declarations in older
    # SDKs. Refresh existing aliases only, including the flat include path.
    paths = [include / rel for rel in ("xrt.h", "__xl_runtime/xrt_decl.h", "__xl_runtime/xrt.h",
                                      "__xl_compiler/include/xrt_decl.h", "__xl_compiler/include/xrt.h")]
    for name in ("xl6_sync_callback.h", "xl6_xacme_abi.h"):
        for prefix in ("", "__xl_runtime", "__xl_compiler/src/runtime"):
            paths.append(include / prefix / name)

    updates = []
    for path in paths:
        # A minimal compiler can intentionally rely entirely on its VFS.
        if not path.exists():
            continue
        if path.resolve() != path or not path.is_file():
            raise ValueError(f"expected a regular private SDK header: {path}")
        if path.name not in headers:
            headers[path.name] = (root / "src/runtime" / path.name).read_bytes()
        if path.read_bytes() != headers[path.name]:
            updates.append(path)
    if check and updates:
        raise ValueError("stale private XRT headers: " + ", ".join(map(str, updates)))
    for path in updates:
        handle = NamedTemporaryFile(dir=path.parent, delete=False)
        temp = Path(handle.name)
        try:
            with handle:
                handle.write(headers[path.name])
            temp.chmod(path.stat().st_mode & 0o777)
            # A parallel Windows compile can briefly hold a header without
            # delete sharing. Keep replacement atomic and bound the wait.
            for attempt in range(9):
                try:
                    temp.replace(path)
                    break
                except PermissionError as error:
                    if getattr(error, "winerror", None) not in (5, 32) or attempt == 8:
                        raise
                    time.sleep(0.05 * (attempt + 1))
        finally:
            temp.unlink(missing_ok=True)
    return len(updates)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("include", type=Path)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    try:
        changes = stage(args.include, check=args.check)
    except (OSError, KeyError, ValueError) as exc:
        parser.exit(1, f"XRT SDK staging failed: {exc}\n")
    print(f"Private XRT SDK headers verified ({changes} refreshed)")
