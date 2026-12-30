"""Compare xmail operations against the same native provider in one image."""

import re
import shutil

from check_xhttp_client import BINDINGS
from check_xhttp_server_bench import measure_installed, run_cli
from check_xmail_content import check_installed
from generate_xmail_compose import descriptor, generate
from inventory_xrt_extlibs import inventory


PACKAGE = BINDINGS / "xmail"
WORKLOADS = {"network": ("init", "validate"), "write": ("query", "reuse"),
             "mime": ("encode", "decode"), "message": ("inspect", "lookup", "info", "header-info", "header-into", "multipart", "multipart-info", "part-info", "part-into", "reuse", "owned"),
             "part_ranges": ("ranges", "copy"),
             "tree": ("inspect", "nested", "attachment"), "stream": ("builder", "reuse", "dot"),
             "param": ("missing", "read", "save"), "compose": ("valid", "owned", "stream"),
             "names": ("match", "copy"), "locals": ("valid", "owned", "stream")}


def local_source():
    """Remove Message field access while keeping the same generated pack and workload."""
    header = (PACKAGE / "vendor/xmail.h").read_text(encoding="utf8")
    table = inventory(header.split("#if defined(XMAIL_IMPLEMENTATION) && !defined(XMAIL_IMPLEMENTATION_ONCE)")[0])
    paths, _, _, parameters, _ = descriptor(table)
    declarations = generate(table).split("export class Message")[0].replace("WriteProc sink", "mail.WriteProc sink")
    body = (PACKAGE / "bench/compose.xl").read_text(encoding="utf8")
    values = dict(re.findall(r"^    msg\.(\w+) = (.*)$", body, re.M))
    setup = ["        auto wordEncoding, addressFlags, headerLineSize = _messageInit()"]
    for param in parameters[:-3]:
        name = param.split()[-1]
        if name not in values and not name.endswith("Count"):
            raise ValueError(f"missing local input {name}")
        setup.append("        " + param + " = " + values.pop(name, "-1"))
    if values:
        raise ValueError(f"unmapped local inputs {sorted(values)}")
    args = ", ".join(paths.values())
    init = "\n".join(setup)
    for old, new in (
        ("func message()", declarations + "func message()"),
        ("        auto msg = message()", init),
        ("msg.valid()", f"_messageValid({args})"),
        ("msg.composeWrite(", f"_composeWrite({args}, "),
        ("msg.compose()", f"_compose({args})"),
        ("func main(...) as int", "func localWire() as bytes\n" + init.replace("        ", "    ") +
         f"\n    return _compose({args})\nend\n\nfunc main(...) as int"),
        ("assert same(message().compose())", "assert same(localWire())"),
    ):
        if body.count(old) != 1:
            raise ValueError(f"review changed benchmark call {old}")
        body = body.replace(old, new)
    return body


def measure(xl, out, workload, mode, pairs, warm):
    check_installed(xl.parent / "extlibs/xmail")
    source = PACKAGE / f"bench/{workload}.xl"
    if workload == "locals":
        folder = out.with_name(out.name + "-source")
        folder.mkdir(parents=True)
        source = folder / "locals.xl"
        source.write_text(local_source(), encoding="utf8", newline="\n")
        for name in ("reference.h", "compose_reference.h"):
            shutil.copyfile(PACKAGE / "bench" / name, folder / name)
    measure_installed(xl, out, workload, mode, pairs, warm, source=source,
                      reference=PACKAGE / "bench/reference.c", peers=("xmail",), scenarios=WORKLOADS[workload])


if __name__ == "__main__":
    run_cli(__doc__, WORKLOADS, "mime", measure)
