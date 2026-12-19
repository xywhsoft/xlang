"""Check projections of SSH authentication messages and the defensive resource budget."""

import json


HEADER = "xlang_xssh_auth.h"
SPAN = '@c_span(0,"const void*","size_t")'
BUFFER = '@c_span(0,"void*","size_t")'


def auth_wire(items):
    guards = {"if defined(XSSH_FEATURE_AUTH_" + name + ")" for name in (
        "MESSAGE", "KEYBOARD", "GUARD", "PASSWORD", "PUBLICKEY", "HOSTBASED")}
    return {name: rows for name, rows in items.items() if guards.intersection(rows[0]["guards"])}


def render(table):
    source = []
    code = ["#ifndef XLANG_XSSH_AUTH_H", "#define XLANG_XSSH_AUTH_H", "", '#include "xlang_xssh_messages.h"', ""]
    mapping, constants = {}, {}
    for section in ("macros", "enumerators"):
        last = -1
        for key, (row,) in auth_wire(table[section]).items():
            value = row["declaration"].split()[-1]
            if section == 'enumerators':
                last = last + 1 if value == key else int(value)
                kind, number = 'c_uint', last
            elif value.startswith('"'):
                kind, number = "string", json.loads(value)
            elif value.startswith("UINT64_C("):
                kind, number = "uint64", int(value[9:-1])
            else:
                kind = "c_uchar" if key.startswith("XSSH_MSG_") else "c_uint"
                number = int(value.removesuffix("u"))
            constants[key] = number
            source.append(f"export const {kind} {key} = {json.dumps(number)}")
    source.append("")
    records = {
        "AuthRequest": "xstrview User, xstrview Service, xstrview Method, xbytesview Fields",
        "AuthFailure": "xstrview Methods, bool PartialSuccess",
        "AuthBanner": "xstrview Message, xstrview Language",
        "AuthPassword": "xstrview User, bool Change, xstrview Password, xstrview NewPassword",
        "AuthPasswordPrompt": "xstrview Prompt, xstrview Language",
        "AuthPublicKey": "xstrview User, bool HasSignature, xstrview Algorithm, xbytesview PublicKey, xbytesview Signature",
        "AuthPublicKeyOk": "xstrview Algorithm, xbytesview PublicKey",
        "AuthHostBased": "xstrview User, xstrview Algorithm, xbytesview PublicKey, xstrview HostName, xstrview ClientUser, xbytesview Signature",
        "AuthKeyboard": "xstrview User, xstrview Language, xstrview Submethods",
        "AuthKeyboardPrompt": "xstrview Prompt, bool Echo",
        "AuthKeyboardChallenge": "xstrview Name, xstrview Instruction, xstrview Language, uint32 Count, uint32 Index, xsshreader Reader",
        "AuthKeyboardResponses": "uint32 Count, uint32 Index, xsshreader Reader",
        "AuthGuardPolicy": "int64 TimeoutMs, uint64 ByteLimit, uint32 AttemptLimit, uint32 RoundLimit, uint32 MessageLimit",
        "AuthGuardState": "xsshauthguardpolicy Policy, double StartedTimer, uint64 Bytes, uint32 Attempts, uint32 Rounds, "
                          "uint32 Messages, xsshauthexhaustion Exhaustion, bool Complete, bool Initialized",
    }
    native = {name: "xssh" + name.lower().removesuffix("state") for name in records}
    fields = {native[name]: text.split(", ") for name, text in records.items()}
    fields.update({key: [] for key in ("xsshauthevent", "xsshauthguarddecision", "xsshauthexhaustion")})
    if fields != {k: row.get("fieldDeclarations", []) for k, (row,) in auth_wire(table["records"]).items()}:
        raise ValueError("review XSSH auth records")
    types = {"xstrview": "WireRange", "xbytesview": "WireRange", "bool": "bool", "uint32": "c_uint",
             "int64": "int64", "uint64": "uint64", "xsshauthguardpolicy": "AuthGuardPolicy",
             "xsshauthexhaustion": "c_uint", "double": "c_double", "size_t": "c_size"}
    declarations = {}
    for name in records:
        projected = not name.startswith("AuthGuard")
        typename = "XL6Ssh" + name if projected else native[name]
        declarations[name] = typename
        source.append(f'export extern "{typename}" struct {name} @header("{HEADER}")')
        if projected:
            code.append(f"typedef struct {typename} {{")
        for item in fields[native[name]]:
            kind, key = item.split()
            if kind == "xsshreader":
                source.extend(["    WireRange Range", "    c_size Position"])
                code.extend(["    XL6SshRange Range;", "    size_t Position;"])
            else:
                source.append(f"    {types[kind]} {key}")
                if projected:
                    ctype = "XL6SshRange" if types[kind] == "WireRange" else kind
                    code.append(f"    {ctype} {key};")
        if projected:
            code.extend(["} " + typename + ";", ""])
        source.extend(["end", ""])

    def expose(op, attrs, signature, suffix="", direct=False):
        target = "xrtSshAuth" + op
        symbol = target if direct else "xl6SshAuth" + op + suffix
        line = f'static extern "{symbol}" @header("{HEADER}") @no_raise ' + (attrs + " " if attrs else "") + "func " + signature
        source.append("    " + line)
        mapping.setdefault(target, dict(owner=owner, symbol=symbol, direct=direct, overloads=[]))["overloads"].append(line)

    owner = "AuthMessage"
    source.append("export class " + owner)
    expose("RequestSize", "@c_text_view(0) @c_text_view(1) @c_text_view(2) @c_outputs(-1,4)",
           "requestSize(string user, string service, string method, c_size fieldsSize) as (c_int, c_size)")
    code.extend(["""static inline int xl6SshAuthRequestSize(xstrview user, xstrview service, xstrview method,
                                        size_t fieldsSize, size_t* required)
{
    *required = 0;
    return xrtSshAuthRequestSize(user, service, method, fieldsSize, required);
}""", ""])

    def write(op, names, label=None):
        symbol = "KeyboardWriteLanguage" if op == "KeyboardLanguage" else op + "Write"
        attrs = [BUFFER]
        params, cpp, args = [], [], []
        for i, token in enumerate(names, 1):
            name = token.lstrip("*?!")
            if token.startswith("!"):
                attrs.append(f'@c_span({i},"const void*","size_t")')
                params.append("Buffer " + name)
                cpp.extend(["const void* " + name, "size_t " + name + "Size"])
                args.append("(xstrview){(const char*)" + name + ", " + name + "Size}")
                continue
            args.append(name)
            if token.startswith("*"):
                attrs.append(f"@c_bytes_view({i})")
                params.append("bytes " + name)
                cpp.append("xbytesview " + name)
            elif token.startswith("?"):
                params.append("bool " + name)
                cpp.append("bool " + name)
            else:
                attrs.append(f"@c_text_view({i})")
                params.append("string " + name)
                cpp.append("xstrview " + name)
        attrs.append(f"@c_outputs(-1,{len(cpp) + 3})")
        inputs = ", ".join(["Buffer output", *params, "c_size size=0"])
        expose(symbol, " ".join(attrs), f"write{label or op}({inputs}) as (c_int, c_size)")
        arguments = ", ".join(["&writer", *args])
        signature = ", ".join([*cpp, "size_t size", "size_t* next"])
        code.extend([f"""static inline int xl6SshAuth{symbol}(void* output, size_t capacity,
    {signature})
{{
    xsshwriter writer = {{output, capacity, size}};
    int status = xrtSshAuth{symbol}({arguments});
    *next = writer.Size;
    return status;
}}""", ""])

    def read(op, name):
        tool = op + "Read"
        record = declarations.get(name, "XL6SshRange")
        native_type = native.get(name, "xstrview")
        args = ", " + record + "* result" if name else ""
        for input_type in ("bytes", "Buffer"):
            for sliced in (False, True):
                attrs = SPAN + (" @c_ref(1)" if sliced else "")
                inputs = input_type + " input" + (", WireRange range" if sliced else "")
                if name:
                    attrs += f" @c_outputs(-1,{3 if sliced else 2})"
                output = f"(c_int, {name})" if name else "c_int"
                expose(tool, attrs, f"read{op}({inputs}) as {output}", "" if sliced else "All")
        code.extend([f"static inline int xl6SshAuth{tool}(const void* input, size_t length,",
                     f"    const XL6SshRange* range{args})", "{", "    xbytesview payload;"])
        if name:
            code.extend([f"    {native_type} value;", f"    *result = ({record}){{0}};"])
        code.append("    if (!xl6SshMessagePayload(input, length, range, &payload)) return XSSH_ERROR_ARGUMENT;")
        if name:
            code.extend([f"    int status = xrtSshAuth{tool}(payload, &value);", "    if (status != XSSH_OK) return status;"])
            if name == "WireRange":
                code.append("    *result = xl6SshMessageRange(input, value.Data, value.Size);")
            else:
                for item in fields[native_type]:
                    kind, key = item.split()
                    if kind == "xsshreader":
                        code.extend(["    result->Range = range ? *range : (XL6SshRange){0, length};",
                                     "    result->Position = value.Reader.Position;"])
                    elif types[kind] == "WireRange":
                        # Absent fields use an unrelated empty literal or NULL in XRT.
                        # Only subtract pointers into the original payload.
                        guard = {("AuthPassword", "NewPassword"): "Change",
                                 ("AuthPublicKey", "Signature"): "HasSignature"}.get((name, key))
                        condition = f"if (value.{guard}) " if guard else ""
                        code.append(f"    {condition}result->{key} = xl6SshMessageRange(input, value.{key}.Data, value.{key}.Size);")
                    else:
                        code.append(f"    result->{key} = value.{key};")
            code.append("    return XSSH_OK;")
        else:
            code.append(f"    return xrtSshAuth{tool}(payload);")
        code.extend(["}", "", f"static inline int xl6SshAuth{tool}All(const void* input, size_t length{args})", "{",
                     f"    return xl6SshAuth{tool}(input, length, NULL" + (", result);" if name else ");"), "}", ""])

    for op, names, record in (("Request", ["user", "service", "method", "*fields"], "AuthRequest"),
                              ("None", ["user"], "WireRange"), ("Failure", ["methods", "?partial"], "AuthFailure"),
                              ("Success", [], None), ("Banner", ["message", "language"], "AuthBanner"),
                              ("Keyboard", ["user", "submethods"], "AuthKeyboard")):
        write(op, names)
        read(op, record)
    write("KeyboardLanguage", ["user", "language", "submethods"], "KeyboardLanguage")
    expose("KeyboardChallengeWrite", BUFFER + ' @c_text_view(1) @c_text_view(2) @c_text_view(3) '
           '@c_array_group(5,4,2,"size_t",6) @c_array_record(5,"xsshauthkeyboardprompt") '
           '@c_array_span_field(5,"Prompt.Data","Prompt.Size",0,"const char*","size_t") @c_array_field(5,"Echo",1,"value") '
           '@c_outputs(-1,8)', "writeChallenge(Buffer output, string name, string instruction, string language, "
           "array<string> prompts, array<bool> echo, int count=-1, c_size size=0) as (c_int, c_size)")
    expose("KeyboardResponseWrite", BUFFER + ' @c_array_group(2,1,1,"size_t",2) @c_array_record(2,"xstrview") '
           '@c_array_span_field(2,"Data","Size",0,"const char*","size_t") @c_outputs(-1,5)',
           "writeResponses(Buffer output, array<string> responses, int count=-1, c_size size=0) as (c_int, c_size)")
    code.extend(["""static inline int xl6SshAuthKeyboardChallengeWrite(void* output, size_t capacity,
    xstrview name, xstrview instruction, xstrview language, const xsshauthkeyboardprompt* prompts,
    size_t count, size_t size, size_t* next)
{
    xsshwriter writer = {output, capacity, size};
    int status = xrtSshAuthKeyboardChallengeWrite(&writer, name, instruction, language, prompts, count);
    *next = writer.Size;
    return status;
}

static inline int xl6SshAuthKeyboardResponseWrite(void* output, size_t capacity,
    const xstrview* responses, size_t count, size_t size, size_t* next)
{
    xsshwriter writer = {output, capacity, size};
    int status = xrtSshAuthKeyboardResponseWrite(&writer, responses, count);
    *next = writer.Size;
    return status;
}""", ""])
    read("KeyboardChallenge", "AuthKeyboardChallenge")
    read("KeyboardResponse", "AuthKeyboardResponses")
    for op, item, result, kind, minimum, unit, tag in (
            ("Challenge", "AuthKeyboardChallenge", "AuthKeyboardPrompt", "xsshauthkeyboardprompt", 17, 6, "REQUEST"),
            ("Response", "AuthKeyboardResponses", "WireRange", "xstrview", 5, 4, "RESPONSE")):
        name = "Keyboard" + op + "Next"
        method = "nextPrompt" if op == "Challenge" else "nextResponse"
        for inp in ("bytes", "Buffer"):
            expose(name, SPAN + " @c_ref(1) @c_outputs(3,4,5)",
                   f"{method}({inp} input, {item} cursor) as (bool, {result}, {item})")
        ctype = declarations[item]
        output = declarations.get(result, "XL6SshRange")
        code.extend([f"""static inline void xl6SshAuth{name}(const void* input, size_t length,
    const {ctype}* cursor, bool* found, {output}* result, {ctype}* next)
{{
    *found = false;
    *next = *cursor;
    *result = ({output}){{0}};
    xbytesview payload;
    if (!xl6SshMessagePayload(input, length, &cursor->Range, &payload) ||
        cursor->Position < {minimum} || cursor->Position > payload.Size ||
        payload.Data[0] != XSSH_MSG_USERAUTH_INFO_{tag} || cursor->Index >= cursor->Count ||
        cursor->Index > (cursor->Position - {minimum}) / {unit} ||
        cursor->Count - cursor->Index > (payload.Size - cursor->Position) / {unit}) return;
    {native[item]} value = {{
        .Count = cursor->Count, .Index = cursor->Index, .Reader = {{payload, cursor->Position}}
    }};
    {kind} entry;
    if (!xrtSshAuth{name}(&value, &entry)) return;
    next->Position = value.Reader.Position;
    next->Index = value.Index;"""])
        if op == "Challenge":
            code.extend(["    result->Prompt = xl6SshMessageRange(input, entry.Prompt.Data, entry.Prompt.Size);",
                         "    result->Echo = entry.Echo;"])
        else:
            code.append("    *result = xl6SshMessageRange(input, entry.Data, entry.Size);")
        code.extend(["    *found = true;", "}", ""])
    owner = "AuthMethod"
    source.extend(["end", "", "export class AuthMethod"])
    expose("HostNameValid", "@c_text_view(0)", "hostNameValid(string hostName) as bool", direct=True)
    key = ["user", "algorithm", "*publicKey"]
    host = [*key, "hostName", "clientUser"]
    for op, names in (("Password", ["user", "!password"]),
                      ("PasswordChange", ["user", "!password", "!newPassword"]),
                      ("PasswordPrompt", ["prompt", "language"]),
                      ("PublicKey", key),
                      ("PublicKeySigned", [*key, "*signature"]),
                      ("PublicKeySignData", ["*sessionId", *key]),
                      ("PublicKeyOk", ["algorithm", "*publicKey"]),
                      ("HostBased", [*host, "*signature"]),
                      ("HostBasedSignData", ["*sessionId", *host])):
        write(op, names)
    for op in ("Password", "PasswordPrompt", "PublicKey", "PublicKeyOk", "HostBased"):
        read(op, "Auth" + op)

    owner = "AuthGuard"
    source.extend(["end", "", "export class AuthGuard"])
    expose("GuardPolicyInit", "@c_output(0)", "policyInit() as AuthGuardPolicy", direct=True)
    expose("GuardInit", "@c_ref(0) @c_outputs(2,3)", "init(AuthGuardPolicy policy, c_double timerSeconds) as (bool, AuthGuardState)")
    expose("GuardInit", "@c_outputs(1,2)", "init(c_double timerSeconds) as (bool, AuthGuardState)", "Default")
    expose("GuardCheck", "@c_ref(0) @c_outputs(-1,2,3)",
           "check(AuthGuardState state, c_double timerSeconds) as (c_int, c_uint, AuthGuardState)")
    expose("GuardReserve", "@c_ref(0) @c_outputs(-1,4,5)",
           "reserve(AuthGuardState state, c_uint eventKind, uint64 messageBytes, c_double timerSeconds) as (c_int, c_uint, AuthGuardState)")
    expose("GuardComplete", "@c_ref(0) @c_outputs(1,2)", "complete(AuthGuardState state) as (bool, AuthGuardState)")
    source.extend(["end", ""])
    code.extend(["""static inline void xl6SshAuthGuardInit(const xsshauthguardpolicy* policy, double timer,
                                       bool* ok, xsshauthguard* state)
{
    *state = (xsshauthguard){0};
    *ok = xrtSshAuthGuardInit(state, policy, timer);
}

static inline void xl6SshAuthGuardInitDefault(double timer, bool* ok, xsshauthguard* state)
{
    xl6SshAuthGuardInit(NULL, timer, ok, state);
}

static inline int xl6SshAuthGuardCheck(const xsshauthguard* state, double timer,
                                       uint32* decision, xsshauthguard* next)
{
    xsshauthguarddecision value = XSSH_AUTH_GUARD_DISCONNECT;
    *next = *state;
    int code = xrtSshAuthGuardCheck(next, timer, &value);
    *decision = value;
    return code;
}

static inline int xl6SshAuthGuardReserve(const xsshauthguard* state, uint32 kind, uint64 bytes, double timer,
                                         uint32* decision, xsshauthguard* next)
{
    xsshauthguarddecision value = XSSH_AUTH_GUARD_DISCONNECT;
    *next = *state;
    int code = xrtSshAuthGuardReserve(next, (xsshauthevent)kind, bytes, timer, &value);
    *decision = value;
    return code;
}

static inline void xl6SshAuthGuardComplete(const xsshauthguard* state, bool* ok, xsshauthguard* next)
{
    *next = *state;
    *ok = xrtSshAuthGuardComplete(next);
}

#endif""", ""])
    if set(mapping) != set(auth_wire(table["functions"])):
        raise ValueError("review XSSH authentication message API")
    return "\n".join(source), "\n".join(code), mapping, constants


def auth_mapping(package, table):
    language, header, mapping, constants = render(table)
    if (language != (package / "src/auth.xl").read_text(encoding="utf8") or
            header != (package / "include" / HEADER).read_text(encoding="utf8")):
        raise ValueError("authentication record projections, lifetime or array inputs changed")
    return mapping, constants
