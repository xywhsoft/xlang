"""Exercise currency using the normal xlang CLI on either platform."""

import argparse
import os
from pathlib import Path
import subprocess
import sys
import tempfile


ROOT = Path(__file__).resolve().parent.parent


def run(*parts):
    return subprocess.run(
        parts, check=True, capture_output=True, text=True, encoding="utf-8", cwd=ROOT
    )


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", type=Path, required=True)
    parser.add_argument("--sdk", type=Path)
    args = parser.parse_args()
    cli = args.xl.resolve()
    sdk = args.sdk or ROOT / "release" / ("win_x64" if os.name == "nt" else "linux_x64") / "include"
    cases = ROOT / "test" / "cases"

    with tempfile.TemporaryDirectory(prefix="xlang-currency-") as directory:
        output = Path(directory)
        for name in ("currency_scalar", "currency_values", "currency_c_abi"):
            inputs = [cases / f"{name}.xl"]
            if name == "currency_c_abi":
                source = output / "currency_abi_driver.xl"
                source.write_text(inputs[0].read_text(encoding="utf-8") +
                    "\nassert exportedEcho(-$12.3456) == -$12.3456\n", encoding="utf-8")
                inputs = [source, cases / "currency_c_abi_host.c", "--inc-path", sdk.resolve()]
            run(cli, "run", *inputs)
            binary = output / (name + (".exe" if os.name == "nt" else ""))
            run(cli, "build", *inputs, "-o", binary)
            run(binary)

        shared = output / ("currency_bridge.dll" if os.name == "nt" else "currency_bridge.so")
        run(cli, "build", cases / "currency_c_abi.xl", cases / "currency_c_abi_host.c",
            "--inc-path", sdk.resolve(), "-shared", "-o", shared)
        run(sys.executable, "-c", """
import ctypes
import sys

library = ctypes.CDLL(sys.argv[1])
echo = library.xlang_currency_echo
echo.argtypes = [ctypes.c_int64]
echo.restype = ctypes.c_int64
assert echo(-123456) == -123456
""", shared)

        source = output / "literal.xl"
        source.write_text(
            "auto a = $900719925474.0993\ncurrency b = 900719925474.0993\nassert a == b\n",
            encoding="utf-8",
        )
        generated = output / "generated.c"
        run(cli, "cgen", source, "--emit", generated)
        code = generated.read_text(encoding="utf-8")
        assert code.count("9007199254740993LL") == 2
        assert "xrtCurrencyParse(" not in code
        assert "xl6CurrencyFromIntV1(" not in code

    failures = {
        "currency_fraction_digits": "at most four fractional digits",
        "currency_overflow_literal": "currency literal out of range",
        "currency_implicit_conversion": "target currency, value int",
        "currency_multiply_amounts": "multiplication by a signed integer factor",
    }
    for name, expected in failures.items():
        result = subprocess.run(
            [cli, "check", ROOT / "test" / "negative" / f"{name}.xl"],
            capture_output=True,
            text=True,
            encoding="utf-8",
            cwd=ROOT,
        )
        assert result.returncode != 0, name
        assert expected in result.stdout + result.stderr, result
    print("currency JIT, AOT, native ABI and compiler diagnostics passed")


if __name__ == "__main__":
    try:
        main()
    except subprocess.CalledProcessError as failure:
        raise SystemExit(f"{failure}\n{failure.stdout}{failure.stderr}") from failure
