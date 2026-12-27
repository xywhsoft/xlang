"""Build the companion against a local demo2 checkout without editing it."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
OUT = ROOT / "build" / "showcase" / "circuit"
SDK = Path(os.environ.get("XLANG_HOME", ROOT / "release" / "win_x64")).resolve()
XL = SDK / "xl.exe"
MODULES = ("vanilla.io", "vanilla.logic", "vanilla.sequential")
ENGINE = (
	"core/globals.xl", "core/lang.h", "core/lang.c",
	"simulation/digital/digital.xl",
)



# 把头文件与原版仿真器保持在同一目录层级，避免使用游戏的发布目录。
def prepare(game):
	files = {name: game / name for name in ENGINE}
	# Only collect quoted peer headers from the digital engine. A new include
	# must resolve in this checkout even if a previous build copied it already.
	pending = ["digital.c", "digital.h"]
	seen = set()
	while pending:
		leaf = pending.pop()
		if leaf in seen:
			continue
		seen.add(leaf)
		name = f"simulation/digital/{leaf}"
		source = game / name
		files[name] = source
		if not source.is_file():
			raise SystemExit(f"Missing demo2 source {source}")
		headers = re.findall(r'^\s*#\s*include\s+"([\w.-]+\.h)"', source.read_text(encoding="utf-8-sig"), re.M)
		pending.extend(h for h in headers if h != "xrt.h")
	for package in MODULES:
		name = f"scenes/chip/assets/modules/{package}/module.xlon"
		files[name] = game / name
	for name, source in files.items():
		if not source.is_file():
			raise SystemExit(f"Missing demo2 source {source}")
		target = OUT / "engine" / name
		target.parent.mkdir(parents=True, exist_ok=True)
		shutil.copyfile(source, target)
	fingerprint = {name: hashlib.sha256((OUT / "engine" / name).read_bytes()).hexdigest()
	               for name in files}
	(OUT / "inputs.json").write_text(json.dumps(fingerprint, indent=2) + "\n", encoding="utf-8")



# 只安装随附的器件目录与中文字体，绝不复制存档、个人模块或脚本。
def assets(folder):
	for module in MODULES:
		target = folder / "assets" / "scenes" / "chip" / "modules" / module
		target.mkdir(parents=True, exist_ok=True)
		shutil.copyfile(OUT / "engine" / "scenes" / "chip" / "assets" / "modules" /
		                module / "module.xlon", target / "module.xlon")
	fonts = folder / "assets" / "fonts"
	fonts.mkdir(parents=True, exist_ok=True)
	for name in ("NotoSansMonoCJKsc-Regular.otf", "LICENSE", "COPYRIGHT.txt", "source.json"):
		shutil.copyfile(SDK / "data" / "fonts" / name, fonts / name)



# 等待真实进程退出，保留检查结果和错误输出。
def run(*args, cwd=ROOT, timeout=1200):
	result = subprocess.run([str(part) for part in args], cwd=cwd, timeout=timeout,
	                        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
	                        creationflags=subprocess.CREATE_NO_WINDOW)
	if result.stdout:
		print(result.stdout.decode("utf-8", errors="replace").rstrip(), flush=True)
	result.check_returncode()



# 两个独立进程使用同一可移动安装的存档，从不同工作目录启动。
def check():
	with tempfile.TemporaryDirectory(prefix="board-", dir=OUT) as temporary:
		folder = Path(temporary) / "实验 台"
		assets(folder)
		exe = folder / "check.exe"
		run(XL, "build", HERE / "check.xl", "-o", exe)
		run(exe, cwd=ROOT, timeout=60)
		run(exe, "resume", cwd=SDK, timeout=60)



# 独立的测试程序使用临时安装。指定输出时保留读回的图像和实例存档。
def check_ui(output):
	with tempfile.TemporaryDirectory(prefix="touch-", dir=OUT) as temporary:
		folder = Path(temporary)
		assets(folder)
		exe = folder / "check_ui.exe"
		frames = output.resolve() if output else folder / "frames"
		if frames.exists():
			raise SystemExit(f"Expected a new folder: {frames}")
		frames.parent.mkdir(parents=True, exist_ok=True)
		run(XL, "build", HERE / "check_ui.xl", "--cc", "clang", "-O0", "-o", exe)
		run(exe, frames, cwd=SDK, timeout=120)
		digests = set()
		for name in ("half", "truth", "edit", "resume", "scope"):
			data = (frames / f"{name}.rgba").read_bytes()
			if len(data) != 1280 * 838 * 4 or len(set(data)) < 12:
				raise SystemExit(f"Invalid frame: {name}")
			digests.add(hashlib.sha256(data).digest())
		if len(digests) != 5:
			raise SystemExit("Repeated frame")
		print("Five distinct 1280 x 838 frames OK", flush=True)



# 仅更新本项目的可执行文件和只读素材，保留已有工作台存档。
def desktop():
	folder = OUT / "desktop"
	folder.mkdir(parents=True, exist_ok=True)
	exe = folder / "pulse.exe"
	run(XL, "build", HERE / "scope.xlp", "--cc", "clang", "-O0", "-o", exe)
	assets(folder)
	print(exe)







# 在用户指定的 demo2 工程副本上构建，不依赖当前工作目录。
def main():
	parser = argparse.ArgumentParser(description=__doc__)
	parser.add_argument("action", choices=("prepare", "check", "check-ui", "desktop", "all"),
	                    default="check", nargs="?")
	parser.add_argument("--source", type=Path, default=Path(os.environ.get(
		"CIRCUIT_DEMO2", "D:/game_git/数字电路模拟器/demo2")))
	parser.add_argument("--frames", type=Path, help="New output folder for the UI test")
	args = parser.parse_args()
	prepare(args.source.resolve() / "game")
	if args.action in ("check", "all"):
		check()
	if args.action in ("check-ui", "all"):
		check_ui(args.frames)
	if args.action in ("desktop", "all"):
		desktop()



if __name__ == "__main__":
	main()
