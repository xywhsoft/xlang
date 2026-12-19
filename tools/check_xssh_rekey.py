"""Generate value-based XSSH rekey policy, counter and decision adapters."""

import re


HEADER = "xlang_xssh_rekey.h"
ATTRS = f'@header("{HEADER}") @no_raise'
GUARD = "if defined(XSSH_FEATURE_TRANSPORT_REKEY)"


def rekey(items):
    return {key: rows for key, rows in items.items() if GUARD in rows[0]["guards"]}


def render(table):
    constants = {}
    language = []
    for key, (row,) in sorted(rekey(table["macros"]).items()):
        match = re.fullmatch(r"define " + key + r" UINT64_C\((\d+)\)", row["declaration"])
        if not match:
            raise ValueError("unexpected XSSH rekey limit " + key)
        constants[key] = int(match[1])
        language.append(f"export const uint64 {key} = {constants[key]}")
    for key, (row,) in sorted(rekey(table["enumerators"]).items()):
        constants[key] = int(row["declaration"].split()[-1])
        language.append(f"export const c_uint {key} = {constants[key]}")
    records = rekey(table["records"])
    types = {"uint64": "uint64", "double": "c_double", "bool": "bool", "xsshrekeypolicy": "RekeyPolicy",
             "xsshrekeycounter": "RekeyCounter", "xsshrekeystate": "RekeyState"}
    if set(records) != {"xsshrekeypolicy", "xsshrekeycounter", "xsshrekeystate", "xsshrekeydecision"}:
        raise ValueError("review XSSH rekey records")
    for key in ("xsshrekeypolicy", "xsshrekeycounter", "xsshrekeystate"):
        language.extend(["", f'export extern "{key}" struct {types[key]} @header("{HEADER}")'])
        for declaration in records[key][0]["fieldDeclarations"]:
            kind, field = declaration.split()
            language.append(f"    {types[kind]} {field}")
        language.append("end")
    language.extend(["", "export class Rekey"])
    header = ['#ifndef XLANG_XSSH_REKEY_H\n#define XLANG_XSSH_REKEY_H\n\n#include "xlang_xssh_wire.h"']
    mapping = {}

    def bind(name, params, result, attrs, direct=False, suffix=""):
        entry = "xrtSshRekey" + name
        symbol = entry if direct else "xl6SshRekey" + name
        method = name[0].lower() + name[1:]
        line = f'static extern "{symbol}{suffix}" {ATTRS} {attrs} func {method}({params}) as {result}'
        language.append("    " + line)
        mapping.setdefault(entry, dict(owner="Rekey", symbol=symbol, direct=direct, overloads=[]))["overloads"].append(line)

    bind("PolicyInit", "", "RekeyPolicy", "@c_output(0)", direct=True)
    bind("Init", "RekeyPolicy policy, c_double timerSeconds", "(bool, RekeyState)", "@c_ref(0) @c_outputs(2,3)")
    bind("Init", "c_double timerSeconds", "(bool, RekeyState)", "@c_outputs(1,2)", suffix="Default")
    header.append("""static inline void xl6SshRekeyInit(const xsshrekeypolicy* policy, double timer,
                                   bool* ok, xsshrekeystate* result)
{
    *result = (xsshrekeystate){0};
    *ok = xrtSshRekeyInit(result, policy, timer);
}

static inline void xl6SshRekeyInitDefault(double timer, bool* ok, xsshrekeystate* result)
{
    xl6SshRekeyInit(NULL, timer, ok, result);
}""")
    for name in ("Request", "ResetSend", "ResetReceive", "Reset", "Complete"):
        timed = name.startswith("Reset")
        params = "RekeyState state" + (", c_double timerSeconds" if timed else "")
        output = 2 if timed else 1
        bind(name, params, "(bool, RekeyState)", f"@c_ref(0) @c_outputs({output},{output + 1})")
        typed, args = (", double timer", ", timer") if timed else ("", "")
        header.append(f"""static inline void xl6SshRekey{name}(const xsshrekeystate* state{typed},
    bool* ok, xsshrekeystate* result)
{{
    *result = *state;
    *ok = xrtSshRekey{name}(result{args});
}}""")
    bind("Check", "RekeyState state, c_double timerSeconds", "(c_int, c_uint)", "@c_ref(0) @c_outputs(-1,2)")
    header.append("""static inline int xl6SshRekeyCheck(const xsshrekeystate* state, double timer, uint32* decision)
{
    xsshrekeydecision value = XSSH_REKEY_NONE;
    int code = xrtSshRekeyCheck(state, timer, &value);
    *decision = (uint32)value;
    return code;
}""")
    for name in ("ReserveSend", "ReserveReceive"):
        bind(name, "RekeyState state, uint64 wireBytes, uint64 cipherBlocks, c_double timerSeconds",
             "(c_int, RekeyState, c_uint)", "@c_ref(0) @c_outputs(-1,4,5)")
        header.append(f"""static inline int xl6SshRekey{name}(const xsshrekeystate* state, uint64 wireBytes,
    uint64 cipherBlocks, double timer, xsshrekeystate* result, uint32* decision)
{{
    *result = *state;
    xsshrekeydecision value = XSSH_REKEY_NONE;
    int code = xrtSshRekey{name}(result, wireBytes, cipherBlocks, timer, &value);
    *decision = (uint32)value;
    return code;
}}""")
    if set(mapping) != set(rekey(table["functions"])):
        raise ValueError("review XSSH rekey entry points")
    return mapping, constants, "\n".join([*language, "end", ""]), "\n\n".join(header + ["#endif\n"])


def rekey_mapping(package, table):
    mapping, constants, language, header = render(table)
    if ((package / "src/rekey.xl").read_text(encoding="utf8") != language
            or (package / "include" / HEADER).read_text(encoding="utf8") != header):
        raise ValueError("review XSSH rekey projections")
    return mapping, constants
