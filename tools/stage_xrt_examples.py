"""Migrate seven xlang demos and their C companions into a fresh examples/extlibs tree."""

import argparse
from hashlib import sha256
from pathlib import Path
import re
from tempfile import TemporaryDirectory

if __package__:
    from .runtime_layout import runtime_directory, runtime_example
else:
    from runtime_layout import runtime_directory, runtime_example


ROOT = Path(__file__).resolve().parents[1]
IMPORTS = {
    "database/redis.xl": ("redis", "xredis"),
    "database/redis_live.xl": ("redis", "xredis"),
    "net/mqtt.xl": ("mqtt", "xmqtt"),
    "net/mqtt_tcp.xl": ("mqtt", "xmqtt"),
    "system/crontab.xl": ("crontab", "xcron"),
}
# These two APIs changed shape. Replace only the known original (UTF-8 with LF).
REWRITES = {
    "net/xmail.xl": ("xmail/examples/roundtrip_text.xl",
                     "1a64b9e8cfdaa074d529096ca7491a274fd63c293faadc433c60c41cd45d81da"),
    "net/xssh.xl": ("xssh/examples/service_packet.xl",
                    "e04e10752cbdc45cf88df0329e9dd6945ec831df11c28f66d9ff4e5ca518606c"),
}

# The optional C examples used retired package headers. Accept a missing file,
# the known legacy text or our current copy. Flag local edits for review.
COMPANIONS = {
    "database/redis_c.c": "871d874d4b696ce7c7f7ab606ec680e2544460aa0339f9b4db81b8bd752ea5e5",
    "database/redis_live_c.c": "b5d5e8153ed9b508425195ef57ddc0c20c685e55fb574b10b9af69ccad9ced56",
    "database/redis_resp.h": None,
    "net/mqtt_311.h": None,
    "net/mqtt_c.c": "30ed7a013d148edece554f10e0d4ef6f7a2405e24b543ebb4ff30ec808b18e42",
    "net/mqtt_tcp_c.c": "7e3e6738a1b5491b38980dfa30c23b57d96aca8f7c38059ca2e7b09feea57dc6",
}


def companion(runtime, name):
    updated = (ROOT / "examples/xrt_c" / name).read_text(encoding="utf8")
    try:
        original = runtime_example(runtime, "extlibs/" + Path(name).name)
    except FileNotFoundError:
        return updated
    source = original.read_text(encoding="utf-8-sig")
    if source != updated and sha256(source.encode("utf8")).hexdigest() != COMPANIONS[name]:
        raise ValueError(f"Review local changes before replacing {name}")
    return updated


def migrate(path, source):
    if path in REWRITES:
        target, previous = REWRITES[path]
        updated = (ROOT / "lib/bindings" / target).read_text(encoding="utf8")
        if source != updated and sha256(source.encode("utf8")).hexdigest() != previous:
            raise ValueError(f"Review local changes before replacing {path}")
        return updated
    old, new = IMPORTS[path]
    replacement = f"import {new} as {old}"
    declarations = re.compile(rf"^(?:import {old}|{replacement})(?=[ \t]*(?://|$))", re.M)
    updated, count = declarations.subn(replacement, source)
    if count != 1:
        raise ValueError(f"Expected one import of {old} in {path}, found {count}")
    return updated


def stage(runtime, out):
    """Resolve old flat and categorized layouts. Leave the input SDK intact."""
    runtime = runtime.resolve()
    if out.exists() or out.is_symlink():
        raise ValueError(f"Choose a fresh output directory: {out}")
    if out.resolve().is_relative_to(runtime):
        raise ValueError("Stage outside the input SDK")
    files = {}
    for name in (*IMPORTS, *REWRITES):
        source = runtime_example(runtime, "extlibs/" + Path(name).name)
        files[name] = migrate(name, source.read_text(encoding="utf-8-sig"))
    scripts = sorted(files)
    for name in COMPANIONS:
        files[name] = companion(runtime, name)
    out.parent.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory(dir=out.parent, prefix=".xrt-examples-") as scratch:
        tree = Path(scratch) / "extlibs"
        for name, text in files.items():
            dest = tree / name
            dest.parent.mkdir(parents=True, exist_ok=True)
            dest.write_text(text, encoding="utf8", newline="\n")
        if out.exists() or out.is_symlink():
            raise FileExistsError(out)
        tree.rename(out)
    return scripts


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--runtime", type=Path,
                        help="SDK holding the legacy examples")
    parser.add_argument("--out", type=Path, required=True, help="new examples/extlibs directory")
    args = parser.parse_args()
    try:
        scripts = stage(args.runtime or runtime_directory(ROOT), args.out)
        for path in (*scripts, *COMPANIONS):
            print(path)
    except (OSError, ValueError) as error:
        parser.exit(1, f"XRT example migration failed: {error}\n")


if __name__ == "__main__":
    main()
