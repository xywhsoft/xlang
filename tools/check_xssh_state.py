"""Generate the XSSH transport state value adapters and check them against the inventory."""

HEADER = "xlang_xssh_transport_state.h"
GUARD = "if defined(XSSH_FEATURE_TRANSPORT_STATE)"
C_STATE = "xsshtransportstate"
C_RULES = "xsshtransportkexrules"
VALUE = "TransportState state"
REF = " @c_ref(0)"
DIRECTION = ("xsshtransportdirection", "c_uint", "direction")
MESSAGE = ("uint8", "c_uchar", "message")
FOLLOWS = ("bool", "bool", "follows")
METHODS = {
    "IdentificationCommit": [DIRECTION], "KexInitCommit": [DIRECTION, FOLLOWS],
    "MessageCommit": [DIRECTION, MESSAGE], "NewKeysCommit": [DIRECTION],
    "AuthSuccessCommit": [DIRECTION], "StateClear": [], "Close": [],
}
QUERIES = {
    "KexInitCheck": ("c_int", [DIRECTION]), "KexReplyNeeded": ("bool", []),
    "MessageCheck": ("c_int", [DIRECTION, MESSAGE]), "NewKeysCheck": ("c_int", [DIRECTION]),
    "AuthSuccessCheck": ("c_int", [DIRECTION]), "CanApplication": ("bool", [DIRECTION]),
}


def transport_state(items):
    return {name: [r for r in rows if GUARD in r["guards"]] for name, rows in items.items()
            if any(GUARD in r["guards"] for r in rows)}


def structure(records, key, name):
    types = {"uint8": "c_uchar", "uint32": "c_uint", "uint64": "uint64", "bool": "bool",
             "xsshtransportphase": "c_uint", "xsshrole": "c_uint"}
    result = [f'export extern "{key}" struct {name} @header("{HEADER}")']
    for declaration in records[key][0]["fieldDeclarations"]:
        kind, field = declaration.split()
        value = types[kind]
        if field.endswith("[XSSH_KEX_METHOD_COUNT]"):
            field = field.split("[")[0]
            value += "[20]"
        result.append(f"    {value} {field}")
    return "\n".join([*result, "end"])


CREATE = """static inline void xl6SshTransportStateInit(uint32 role, bool* ok, xsshtransportstate* result)
{
    *result = (xsshtransportstate){0};
    *ok = xrtSshTransportStateInit(result, (xsshrole)role);
}

static inline void xl6SshTransportKexRulesInit(bool* ok, xsshtransportkexrules* result)
{
    *result = (xsshtransportkexrules){0};
    *ok = xrtSshTransportKexRulesInit(result);
}

static inline void xl6SshTransportKexRuleSet(const xsshtransportkexrules* rules, uint32 direction,
                                            uint8 message, uint8 count, bool* ok, xsshtransportkexrules* result)
{
    *result = *rules;
    *ok = xrtSshTransportKexRuleSet(result, (xsshtransportdirection)direction, message, count);
}"""


def configure(table):
    # Offsets are always relative to the complete client input. No view may
    # escape the selected proposal, even if both proposals share a buffer.
    fields = table["records"]["xsshkexnegotiation"][0]["fieldDeclarations"]
    members = []
    for field in fields:
        kind, key = field.split()
        if kind != "xstrview":
            raise ValueError("review XSSH selection fields")
        members.append(f"        !xl6SshTransportName(a, base, selection->{key}, &chosen->{key})")
    condition = " ||\n".join(members).lstrip()
    return """static inline bool xl6SshTransportName(xbytesview input, size_t base, XL6SshRange field, xstrview* result)
{
    if (!field.Size && !field.Offset) {
        *result = (xstrview){0};
        return true;
    }
    if (field.Offset < base) return false;
    size_t index = field.Offset - base;
    if (index > input.Size || field.Size > input.Size - index) return false;
    *result = (xstrview){(const char*)input.Data + index, field.Size};
    return true;
}

static inline int xl6SshTransportProposals(
    const void* client, size_t clientSize, const XL6SshRange* clientRange,
    const void* server, size_t serverSize, const XL6SshRange* serverRange,
    const XL6SshKexSelection* selection, xsshkexinit* left, xsshkexinit* right, xsshkexnegotiation* chosen)
{
    xbytesview a, b;
    if (!xl6SshMessagePayload(client, clientSize, clientRange, &a) ||
        !xl6SshMessagePayload(server, serverSize, serverRange, &b)) return XSSH_ERROR_ARGUMENT;
    int code = xrtSshKexInitRead(a, left);
    if (code != XSSH_OK) return code;
    code = xrtSshKexInitRead(b, right);
    if (code != XSSH_OK) return code;
    const size_t base = clientRange ? clientRange->Offset : 0;
    if (""" + condition + """) return XSSH_ERROR_ARGUMENT;
    return XSSH_OK;
}

static inline int xl6SshTransportKexConfigure(
    const xsshtransportstate* state, const void* client, size_t clientSize, const XL6SshRange* clientRange,
    const void* server, size_t serverSize, const XL6SshRange* serverRange,
    const XL6SshKexSelection* selection, const xsshtransportkexrules* rules, xsshtransportstate* result)
{
    *result = *state;
    xsshkexinit left, right;
    xsshkexnegotiation chosen;
    int code = xl6SshTransportProposals(client, clientSize, clientRange, server, serverSize, serverRange,
                                       selection, &left, &right, &chosen);
    if (code != XSSH_OK) return code;
    const bool localClient = state->Role == XSSH_ROLE_CLIENT;
    return xrtSshTransportKexConfigure(result, localClient ? &left : &right, localClient ? &right : &left,
                                       &chosen, rules);
}

static inline int xl6SshTransportKexConfigureAll(
    const xsshtransportstate* state, const void* client, size_t clientSize, const void* server, size_t serverSize,
    const XL6SshKexSelection* selection, const xsshtransportkexrules* rules, xsshtransportstate* result)
{
    return xl6SshTransportKexConfigure(state, client, clientSize, NULL, server, serverSize, NULL,
                                      selection, rules, result);
}"""


def method_name(op):
    return {"StateClear": "clear", "StateInit": "init"}.get(op, op[:1].lower() + op[1:])


def render(table):
    records = transport_state(table["records"])
    if set(records) != {C_STATE, C_RULES, "xsshtransportphase", "xsshtransportaction", "xsshtransportdirection"}:
        raise ValueError("review XSSH transport state records")
    constants = {name: int(row["declaration"].split()[-1].removesuffix("u"))
                 for group in ("macros", "enumerators") for name, (row,) in transport_state(table[group]).items()}
    if constants["XSSH_KEX_METHOD_COUNT"] != 20:
        raise ValueError("review XSSH transport method array length")
    language = []
    for name, value in sorted(constants.items()):
        kind = "c_uchar" if name.startswith(("XSSH_KEX_METHOD_", "XSSH_MSG_")) else "c_uint"
        language.append(f"export const {kind} {name} = {value}")
    language.extend(["", structure(records, C_RULES, "KexRules"), "", structure(records, C_STATE, "TransportState"),
                     "", "export class Transport"])
    header = ['#ifndef XLANG_XSSH_TRANSPORT_STATE_H\n#define XLANG_XSSH_TRANSPORT_STATE_H\n\n'
              '#include "xlang_xssh_kexinit.h"', CREATE]
    mapping = {}

    def bind(op, params, returns, attrs, direct=False, suffix=""):
        entry = "xrtSshTransport" + op
        symbol = entry if direct else "xl6SshTransport" + op
        line = (f'static extern "{symbol}{suffix}" @header("{HEADER}") @no_raise{attrs} '
                f'func {method_name(op)}({params}) as {returns}')
        mapping.setdefault(entry, dict(owner="Transport", symbol=symbol, direct=direct, overloads=[]))["overloads"].append(line)
        language.append("    " + line)

    bind("StateInit", "c_uint role", "(bool, TransportState)", " @c_outputs(1,2)")
    bind("KexRulesInit", "", "(bool, KexRules)", " @c_outputs(0,1)")
    bind("KexRuleSet", "KexRules rules, c_uint direction, c_uchar message, c_uchar count",
         "(bool, KexRules)", REF + " @c_outputs(4,5)")
    for op, (returns, args) in QUERIES.items():
        bind(op, VALUE + "".join(f", {kind} {key}" for _, kind, key in args), returns, REF, direct=True)
    for op, args in METHODS.items():
        params = VALUE + "".join(f", {kind} {key}" for _, kind, key in args)
        types = "".join(f", {kind} {key}" for kind, _, key in args)
        inputs = "".join(f", {key}" for _, _, key in args)
        body = ["    *result = *state;"]
        output = len(args) + 1
        if op in ("StateClear", "Close"):
            returns, ctype = "TransportState", "void"
            attrs = " @c_output(1)"
            body.append(f"    xrtSshTransport{op}(result);")
        elif op == "NewKeysCommit":
            returns, ctype = "(c_int, TransportState, c_uint)", "int"
            attrs = " @c_outputs(-1,2,3)"
            body.extend(["    *actions = 0;", "    return xrtSshTransportNewKeysCommit(result, direction, actions);"])
        else:
            returns, ctype = "(c_int, TransportState)", "int"
            attrs = f" @c_outputs(-1,{output})"
            body.append(f"    return xrtSshTransport{op}(result{inputs});")
            if op == "KexInitCommit":
                params += "=false"
        tail = ", uint32* actions" if op == "NewKeysCommit" else ""
        header.append("\n".join([f"static inline {ctype} xl6SshTransport{op}(const xsshtransportstate* state{types},",
                                 f"    xsshtransportstate* result{tail})", "{", *body, "}"]))
        bind(op, params, returns, REF + attrs)
    header.append(configure(table))
    for kind in ("bytes", "Buffer"):
        for ranged in (False, True):
            first = ", WireRange clientRange" if ranged else ""
            second = ", WireRange serverRange" if ranged else ""
            params = f"{VALUE}, {kind} client{first}, {kind} server{second}, KexSelection selection, KexRules rules"
            attrs = REF + ' @c_span(1,"const void*","size_t")'
            attrs += (' @c_ref(2) @c_span(3,"const void*","size_t") @c_ref(4) @c_ref(5) @c_ref(6) @c_outputs(-1,9)'
                      if ranged else ' @c_span(2,"const void*","size_t") @c_ref(3) @c_ref(4) @c_outputs(-1,7)')
            bind("KexConfigure", params, "(c_int, TransportState)", attrs, suffix="" if ranged else "All")
    if set(mapping) != set(transport_state(table["functions"])):
        raise ValueError("review XSSH transport state functions")
    return mapping, constants, "\n".join([*language, "end", ""]), "\n\n".join(header + ["#endif\n"])


def state_mapping(package, table):
    mapping, constants, language, header = render(table)
    if ((package / "src/transport_state.xl").read_text(encoding="utf8") != language
            or (package / "include" / HEADER).read_text(encoding="utf8") != header):
        raise ValueError("review XSSH transport state projections")
    return mapping, constants
