"""Stage the matched browser automation packages outside the installed SDK."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil

ROOT = Path(__file__).resolve().parents[1]
NAMES = ("xcdp", "xbot.web", "xbot")


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def stage(destination, runtime):
    destination = destination.resolve()
    runtime = runtime.resolve()
    if destination.is_relative_to(runtime) or destination.is_relative_to(ROOT / "lib"):
        raise ValueError("Use a fresh staging directory outside the SDK and sources")
    source = ROOT / "lib/bindings"
    inputs = {}
    packages = {}
    for name in NAMES:
        folder = source / name
        meta = json.loads((folder / "xlang.package.json").read_bytes())
        if meta["name"] != name or meta["artifact"]["kind"] != "source":
            raise ValueError("Unexpected package " + name)
        packages[name] = meta
        files = [folder / "xlang.package.json", folder / "README.md"]
        artifact = meta["artifact"]
        for path in artifact["xlSources"] + artifact["cSources"]:
            files.append(folder / path)
        for path in artifact.get("includeDirs", []):
            files.extend((folder / path).rglob("*.h"))
        examples = folder / "examples"
        files.extend(p for p in examples.glob("*.xl") if p.is_file())
        if name == "xbot.web":
            files.extend(examples / "cart" / p for p in ("main.xl", "main.xlp", "webtest.json"))
        for file in files:
            if not file.resolve().is_relative_to(folder.resolve()) or ".." in file.parts:
                raise ValueError(f"Invalid package path {file}")
            inputs[file.relative_to(source)] = digest(file)
    for meta in packages.values():
        for dep in meta["dependencies"]:
            target = packages.get(dep["name"])
            if target is None:
                target = json.loads((runtime / "extlibs" / dep["name"] / "xlang.package.json").read_bytes())
            if any(dep[k] != target[k] for k in ("name", "version", "abiVersion")):
                raise ValueError(f"Unmatched dependency {dep}")
    destination.mkdir(parents=True)
    for relative, expected in inputs.items():
        dest = destination / relative
        dest.parent.mkdir(exist_ok=True, parents=True)
        shutil.copyfile(source / relative, dest)
        if digest(dest) != expected:
            raise ValueError(f"Changed package input {relative}")
    # The shipped IDE project runs with the surrounding SDK, even after relocation.
    project = destination / "xbot.web/examples/cart/main.xlp"
    data = json.loads(project.read_bytes())
    task = data["ide"]["configurations"][0]["test"]
    task["program"] = "../../../../xl.exe"
    task["environment"].pop("XLANG_PACKAGE_PATH")
    project.write_text(json.dumps(data, ensure_ascii=False, indent=4) + "\n", encoding="utf-8", newline="\n")
    if any(digest(source / p) != h for p, h in inputs.items()):
        raise ValueError("Sources changed while staging")
    return dict(inputs={p.as_posix(): h for p, h in inputs.items()},
                outputs={p.as_posix(): digest(destination / p) for p in inputs})


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--runtime", type=Path, default=ROOT / "release/win_x64")
    options = parser.parse_args()
    print(json.dumps(stage(options.out, options.runtime), indent=2))
