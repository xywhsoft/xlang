"""Prepare a disposable Tiny Core userspace with a pinned device-test kernel."""
import hashlib
import urllib.request

from check_ml_extlibs import ROOT, sha
from core_linux_guest import prepare_guest


TOOLCHAIN = ROOT / "release/win_x64/toolchains"
CLANG = TOOLCHAIN / "llvm/bin/clang.exe"
SYSROOT = TOOLCHAIN / "targets/linux_x64/sysroot"


def obtain(cache, name, url, digest, fetch):
    path = cache / name
    if not path.exists() and fetch:
        cache.mkdir(exist_ok=True, parents=True)
        with urllib.request.urlopen(url, timeout=300) as response:
            data = response.read(100 * 1024 * 1024)
        if hashlib.sha256(data).hexdigest() != digest:
            raise ValueError(f"Unexpected download from {url}")
        with path.open("xb") as file:
            file.write(data)
    if not path.is_file() or sha(path) != digest:
        raise ValueError(f"Need {path} with SHA-256 {digest} from {url}")
    return path


def guest_kernel(work, args, kernel):
    boot = work / "boot"
    boot.mkdir()
    qemu, info = prepare_guest(boot, args.vm.resolve(), args.seven.resolve())
    (boot / "vmlinuz64").write_bytes(kernel)
    info["bootSha256"] = {**info["bootSha256"], "vmlinuz64": hashlib.sha256(kernel).hexdigest()}
    info["clangSha256"] = sha(CLANG)
    return boot, qemu, info
