"""Exercise locked target libraries through TCC, Clang and an optional offline Linux VM."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import datetime
from pathlib import Path
import platform
import shutil

from check_cross import check_binary
from check_eco import invoke
from eco_dashboard import dashboard
from eco_inventory import ROOT, read, sha, probe_identity
from eco_native import LOCK, TRIPLES, library_name, verify
from eco_packages import write_lock
from runtime_layout import runtime_directory
from xlpm_linux_guest import run as run_linux


CASES = {
    "freetype": (ROOT / "lib/bindings/freetype/test/fallback.xl", "FONT_FALLBACK_OK"),
    "yaml": (ROOT / "test/eco/configuration.xl", "YAML_CONFIG_OK"),
}


def check_plan(plan, target, packages, name, info):
    entries = plan["packages"]
    folder = packages / name
    library = folder / "native" / library_name(name, target)
    if (plan["target"] != target or plan["triple"] != TRIPLES[target] or plan["backend"] != "clang"
            or len(entries) != 1 or entries[0]["name"] != name
            or entries[0]["version"] != info["version"] or entries[0]["abiVersion"] != info["abi"]
            or Path(entries[0]["dir"]).resolve() != folder.resolve()
            or [Path(p).resolve() for p in plan["links"]] != [library.resolve()]
            or plan["loadlibs"] != ([] if target == "win_x64" else plan["links"])
            or sha(library) != info["native"]):
        raise ValueError(f"wrong native package selection for {name} on {target}")
    return library


def run_target(sdk, dest, target, lock, vm):
    xl = sdk / "xl.exe"
    packages = sdk / "toolchains/targets" / target / "extlibs"
    row = dict(target=target, backend="clang", tests={})
    for name, (test, marker) in CASES.items():
        folder = dest / target / name
        folder.mkdir(parents=True)
        output = folder / (name + {"win_x64": ".exe", "linux_x64": "", "android_arm64": ".so"}[target])
        flags = ["--activity", "--api-level", "24"] if target == "android_arm64" else []
        plan = folder / "plan.json"
        invoke([xl, "build", test, "--cc", "clang", "--target", target,
                "-O0", *flags, "--plan-json", plan, "-o", output], folder)
        check_binary(output, target)
        lib = check_plan(read(plan), target, packages, name, lock["packages"][target][name])
        info = dict(level="L3", triple=TRIPLES[target], artifact=sha(output), source=sha(test),
                    native=sha(lib), plan=sha(plan))
        if target == "win_x64":
            shutil.copyfile(lib, folder / lib.name)
            text = invoke([output], folder, marker=marker)
            (folder / "run.log").write_text(text, encoding="utf8")
            info.update(level="L5", behavior=marker, environment=platform.platform())
        elif target == "linux_x64" and vm:
            run_linux(vm, output, folder / "guest", library=lib, marker=marker)
            guest = read(folder / "guest/guest.json")
            info.update(level="L5", behavior=marker, environment=guest["environment"], guest=guest)
        row["tests"][name] = info
        print(target, name, info["level"], flush=True)
    return row


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sdk", type=Path, default=runtime_directory(ROOT))
    parser.add_argument("--lock", type=Path, default=LOCK)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--vm", type=Path, help="Debian 12 guest kit with QEMU, kernel and initramfs")
    parser.add_argument("--inventory", type=Path)
    args = parser.parse_args()
    sdk = args.sdk.resolve()
    base = args.out.resolve()
    targets = sdk / "toolchains/targets"
    lock = read(args.lock)
    verify(targets, lock)
    before = probe_identity(sdk)
    sources = {k: sha(path) for k, (path, _) in CASES.items()}
    inventory = read(args.inventory) if args.inventory else None
    if inventory:
        if inventory["probe"] != "installed" or inventory["identity"] != before:
            raise ValueError("inventory is not for the installed SDK")
        for name in CASES:
            for target in TRIPLES:
                if inventory["packages"][name]["evidence"][target]["state"] != "L1":
                    raise ValueError(f"failed target import: {target}/{name}")
    base.mkdir(exist_ok=False, parents=True)
    host = dict(target="win_x64", backend="tcc", tests={})
    for name, (path, marker) in CASES.items():
        packages = targets / "win_x64/extlibs"
        text = invoke([sdk / "xl.exe", "run", path, "--extlibs", packages], base, marker=marker)
        (base / (name + "-tcc.log")).write_text(text, encoding="utf8")
        host["tests"][name] = dict(level="L5", behavior=marker, environment=platform.platform(),
                                   packages="win_x64/extlibs", source=sha(path))
    vm = args.vm.resolve() if args.vm else None
    with ThreadPoolExecutor(3) as pool:
        rows = list(pool.map(lambda t: run_target(sdk, base, t, lock, vm), TRIPLES))
    verify(targets, lock)
    if before != probe_identity(sdk) or sources != {k: sha(path) for k, (path, _) in CASES.items()}:
        raise ValueError("native SDK or tests changed during validation")
    result = dict(format="xlang-native-gate-1", date=datetime.date.today().isoformat(),
                  host=platform.platform(), identity=before, lock=sha(args.lock),
                  groups={k: [k] for k in CASES}, matrix=[host, *rows])
    write_lock(base / "gate.json", result)
    dashboard(result, inventory, base / "dashboard.html")


if __name__ == "__main__":
    main()
