"""Create the offline XRT lesson reader for a staged SDK or extracted trial."""

import argparse
import json
from pathlib import Path
import re

from check_xrt_package_inputs import member, read


def lessons(runtime, platform):
    if platform not in ("win_x64", "linux_x64"):
        raise ValueError(f"unsupported platform {platform}")
    folder = runtime / "examples/learn"
    catalog = read(member(folder, "catalog.json"))
    if catalog["schema"] != 1:
        raise ValueError("unsupported catalog")
    entries, paths = [], set()
    for row in catalog["lessons"]:
        if platform not in row.get("platforms", [platform]):
            continue
        key = row["path"]
        if (not re.fullmatch(r"extlibs/[\w.-]+/[\w.-]+\.xl", key)
                or key.casefold() in paths):
            raise ValueError(f"invalid or duplicate lesson path {key}")
        paths.add(key.casefold())
        requirement = row["extension"]
        name = requirement["name"]
        package = read(member(runtime / "extlibs", f"{name}/xlang.package.json"))
        if (requirement["version"] != package["version"] or name != package["name"]
                or requirement.get("abiVersion", package["abiVersion"]) != package["abiVersion"]):
            raise ValueError(f"package mismatch for {key}")
        main = member(folder, key)
        files = {main.name: main.read_text(encoding="utf-8-sig")}
        for extra in row.get("files", []):
            if extra in files:
                raise ValueError(f"duplicate course file {extra}")
            files[extra] = member(main.parent, extra).read_text(encoding="utf-8-sig")
        if not isinstance(row["stdout"], str) or not isinstance(row["title"], str):
            raise ValueError(f"invalid lesson metadata for {key}")
        command = ".\\xl.exe" if platform == "win_x64" else "./xl"
        entries.append(dict(title=row["title"], path=key, package=name, version=package["version"],
                            files=files, command=f"{command} run examples/learn/{key}", stdout=row["stdout"]))
    if not entries:
        raise ValueError("no lessons for the selected SDK")
    return dict(platform=platform, lessons=entries)


def render(data):
    template = Path(__file__).with_suffix(".html").read_text(encoding="utf8")
    payload = json.dumps(data, ensure_ascii=False, separators=(",", ":")).replace("<", "\\u003c")
    return template.replace("@@COURSES@@", payload)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--runtime", required=True, type=Path, help="SDK root containing examples and extlibs")
    parser.add_argument("--platform", choices=("win_x64", "linux_x64"), required=True)
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()
    try:
        data = lessons(args.runtime.resolve(), args.platform)
        page = render(data)
        with args.out.open("x", encoding="utf8", newline="\n") as output:
            output.write(page)
        print(f"{len(data['lessons'])} lessons in {args.out}")
    except (KeyError, OSError, ValueError) as error:
        parser.exit(1, f"could not generate XRT lesson guide: {error}\n")


if __name__ == "__main__":
    main()
