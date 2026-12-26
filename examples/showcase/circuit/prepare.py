"""Build the companion against a local demo2 checkout without editing it."""
import argparse
import hashlib
import json
import os
from pathlib import Path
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
	"simulation/digital/digital.xl", "simulation/digital/digital.c",
	"simulation/digital/digital.h", "simulation/digital/execution.h",
	"simulation/digital/archive.h", "simulation/digital/packages.h",
	"simulation/digital/lessons.h",
)



# 把头文件与原版仿真器保持在同一目录层级，避免使用游戏的发布目录。
def prepare(game):
	files = {name: game / name for name in ENGINE}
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



# 等待真实进程退出，把错误和最后几行检查结果留在终端。
def run(*args, cwd=ROOT, timeout=1200):
	subprocess.run([str(part) for part in args], cwd=cwd, check=True, timeout=timeout,
	               creationflags=subprocess.CREATE_NO_WINDOW)



# 两个独立进程使用同一可移动安装的存档，从不同工作目录启动。
def check():
	with tempfile.TemporaryDirectory(prefix="board-", dir=OUT) as temporary:
		folder = Path(temporary) / "实验 台"
		assets(folder)
		exe = folder / "check.exe"
		run(XL, "build", HERE / "check.xl", "-o", exe)
		run(exe, cwd=ROOT, timeout=60)
		run(exe, "resume", cwd=SDK, timeout=60)







# 在用户指定的 demo2 工程副本上构建，不依赖当前工作目录。
def main():
	parser = argparse.ArgumentParser(description=__doc__)
	parser.add_argument("action", choices=("prepare", "check"), default="check", nargs="?")
	parser.add_argument("--source", type=Path, default=Path(os.environ.get(
		"CIRCUIT_DEMO2", "D:/game_git/数字电路模拟器/demo2")))
	args = parser.parse_args()
	prepare(args.source.resolve() / "game")
	if args.action == "check":
		check()



if __name__ == "__main__":
	main()
