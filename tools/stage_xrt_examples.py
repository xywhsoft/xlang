"""Migrate seven legacy xlang demos into a fresh examples/extlibs tree."""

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
    return sorted(files)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--runtime", type=Path,
                        help="SDK holding the legacy examples")
    parser.add_argument("--out", type=Path, required=True, help="new examples/extlibs directory")
    args = parser.parse_args()
    try:
        for path in stage(args.runtime or runtime_directory(ROOT), args.out):
            print(path)
    except (OSError, ValueError) as error:
        parser.exit(1, f"XRT example migration failed: {error}\n")


if __name__ == "__main__":
    main()
