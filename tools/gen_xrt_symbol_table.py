#!/usr/bin/env python3

"""从当前 xruntime 产品单头生成 TCC 运行时符号清单。"""

from __future__ import annotations

import argparse
from pathlib import Path
import re


IMPLEMENTATION_MARKERS = (
    "#if defined(XRUNTIME_IMPLEMENTATION) && !defined(XRUNTIME_IMPLEMENTATION_ONCE)",
    "#if defined(XRT_IMPLEMENTATION) && !defined(XRT_IMPLEMENTATION_ONCE)",
)
FUNCTION = re.compile(
    r"\bXRT_API\s+[^;{}]*?\b(xrt[A-Za-z0-9_]*)\s*\([^;{}]*\)\s*;",
    re.DOTALL,
)
# XRT declares these detail functions for separately linked extensions.
EXTENSION_LINK_FUNCTION = re.compile(
    r"\bXRT_API\s+[^;{}]*?\b(__xrtNetEngineSchedule|__xrtFutureWaitUntil(?:Cancel)?)"
    r"\s*\([^;{}]*\)\s*;"
)


def _declarations(header: Path) -> str:
    """返回去除注释和预处理指令后的产品公共声明区。"""

    text = header.read_text(encoding="utf-8")
    markers = [text.find(value) for value in IMPLEMENTATION_MARKERS]
    markers = [value for value in markers if value >= 0]
    if not markers:
        raise ValueError(f"runtime implementation marker is missing: {header}")
    marker = min(markers)
    text = text[:marker]
    text = re.sub(r"/\*.*?\*/", " ", text, flags=re.DOTALL)
    text = re.sub(r"//[^\r\n]*", " ", text)
    text = re.sub(
        r"(?m)^[ \t]*#[^\r\n]*(?:\\\r?\n[^\r\n]*)*",
        " ",
        text,
    )
    return text


def _api_names(header: Path) -> list[str]:
    """提取并校验产品单头暴露的公共函数名。"""

    names = FUNCTION.findall(_declarations(header))
    unique = sorted(set(names))
    if len(unique) != len(names):
        raise ValueError(f"duplicate XRT_API function declarations were found: {header}")
    if not unique:
        raise ValueError(f"no runtime API functions were found: {header}")
    return unique



def _render(*headers: Path) -> str:
    """按稳定顺序渲染 TCC 运行时函数清单。"""

    names: set[str] = set()
    for header in headers:
        owned = set(_api_names(header))
        owned.update(EXTENSION_LINK_FUNCTION.findall(_declarations(header)))
        # XCRON and XMail dependencies live behind XRT_IMPLEMENTATION. Verify
        # their exact signatures before adding them to the JIT link table.
        if header.name == "xrt.h":
            core = header.read_text(encoding="utf-8")
            normalized = " ".join(core.split()).replace("( ", "(").replace(" )", ")")
            for signature in (
                "xtime __xrtNowWithSubMs(uint32* pSubNs)",
                "xwaitresult __xrtEventWaiterWaitUntil(xeventwaiter* pWaiter, double iDeadline)",
                "xnetstream* __xrtNetConnect(xnetengine* pEngine, xnetresolver* pResolver, cstr sHost, "
                "uint16 iPort, const xnetdialconfig* pConfig, const xnetstreamevents* pStreamEvents, "
                "ptr pStreamData, double iDeadline, xcancel* pCancel)",
                "xnetbytes* __xrtNetStreamRecv(xnetstream* pStream, size_t iMaxBytes, double iDeadline, xcancel* pCancel)",
                "bool __xrtNetStreamWait(xnetstream* pStream, xnetstreamwait Wait, double iDeadline, xcancel* pCancel)",
            ):
                if normalized.count("XRT_API " + signature + ";") != 1:
                    raise ValueError("check extension dependency: " + signature)
                owned.add(signature.split("(")[0].split()[-1])
        overlap = names & owned
        if overlap:
            raise ValueError(f"runtime products duplicate API ownership: {sorted(overlap)[:5]}")
        names.update(owned)
    unique = sorted(names)

    lines = [
        "/* 由 tools/gen_xrt_symbol_table.py 或 .ps1 生成；不要手工修改。 */",
        f"/* 当前登记 {len(unique)} 个 XRT/xruntime 公共及扩展链接函数。 */",
    ]
    lines.extend(f"XL_XRT_SYMBOL({name})" for name in unique)
    return "\n".join(lines) + "\n"


def main() -> int:
    """生成清单，或验证提交的清单与当前单头一致。"""

    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=Path(__file__).resolve().parents[1])
    parser.add_argument("--check", action="store_true")
    arguments = parser.parse_args()

    root = arguments.root.resolve()
    header = root / "lib" / "xruntime" / "xruntime.h"
    output = root / "src" / "api" / "xl_xrt_symbols.inc"
    expected = _render(root / "lib" / "xrt" / "xrt.h", header)

    if arguments.check:
        actual = output.read_text(encoding="utf-8") if output.is_file() else ""
        if actual != expected:
            print(f"runtime symbol table is stale: {output}")
            return 1
        print(f"runtime symbol table is current: {expected.count('XL_XRT_SYMBOL(')} functions")
        return 0

    output.write_text(expected, encoding="utf-8", newline="\n")
    print(f"generated {output}: {expected.count('XL_XRT_SYMBOL(')} functions")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
