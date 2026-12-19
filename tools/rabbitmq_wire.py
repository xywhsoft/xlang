"""Generate checked AMQP method and property layouts from rabbitmq-c 0.18.1."""

import hashlib
import re


FRAMING_SHA256 = '87995cf86e14e056ed39dd1cb783a3eadfc01ff4967fc93ecad06cdbbe7b7381'
TYPES = {
    'amqp_boolean_t': ('BOOLEAN', 'boolean', 'boolean(true)'),
    'amqp_bytes_t': ('BYTES', 'bytes', r'binary(b"a\0b")'),
    'amqp_table_t': ('TABLE', 'table', 'table(["x"], [rabbitmq.Field.i32(17)])'),
    **{f'uint{bits}_t': (f'U{bits}', f'u{bits}', f'u{bits}(uint{bits}({value}))')
       for bits, value in ((8, 200), (16, 50000), (32, 3000000000), (64, 4294967297))},
}


def constant_checks(folder, generated):
    """Compile every numeric SDK constant against the headers used to build the bridge."""
    source = '\n'.join([generated, *(p.read_text(encoding='utf-8') for p in sorted(folder.glob('*.xl')))])
    values = re.findall(r'^export const (?:c_u?int|uint16) (AMQP_\w+) = (-?\d+)$', source, re.M)
    constants = dict(values)
    # A private decoder discriminator has no public header name.
    if constants.pop('AMQP_PSEUDOFRAME_PROTOCOL_HEADER', None) != '65':
        raise ValueError('Unexpected protocol header discriminator')
    if len(constants) != 186 or len(constants) + 1 != len(values):
        raise ValueError(f'Unexpected number of numeric rabbitmq-c constants: {len(constants)}')
    checks = ['#ifdef XL_RABBITMQ_TLS', '#include <rabbitmq-c/ssl_socket.h>']
    for tls in (True, False):
        for name, value in sorted(constants.items()):
            if name.startswith('AMQP_TLS') == tls:
                checks.append(f'_Static_assert({name} == ({value}), "{name}");')
        if tls:
            checks.append('#endif')
    return '\n'.join(checks) + '\n'


def generate(header):
    text = header.read_text(encoding='utf-8')
    if hashlib.sha256(text.encode()).hexdigest() != FRAMING_SHA256:
        raise ValueError('Expected the rabbitmq-c 0.18.1 framing.h')
    methods = dict(re.findall(r'#define (AMQP_\w+_METHOD)\s+\\?\s*\(\(amqp_method_number_t\)(0x\w+)\)', text))
    classes = dict(re.findall(r'#define (AMQP_\w+_CLASS)\s+\((0x\w+)\)', text))
    structs = dict(re.findall(r'typedef struct amqp_(\w+)_t_ \{([^}]+)\}', text))
    if (len(methods), len(classes), len(structs)) != (66, 8, 74):
        raise ValueError('Unexpected rabbitmq-c framing declarations')

    definitions, layouts, constants, cases = [], [], [], []
    method_fields = property_fields = max_fields = 0
    for symbol, number in {**methods, **classes}.items():
        props = symbol in classes
        name = symbol[5:].rsplit('_', 1)[0].lower()
        record = name + ('_properties' if props else '')
        typename = f'amqp_{record}_t'
        entries, keys, values = [], [], []
        for ctype, field in re.findall(r'^\s+(\w+)\s+(\w+);', structs[record], re.M):
            if field in ('_flags', 'dummy'):
                continue
            kind, slot, sample = TYPES[ctype]
            flag = f'AMQP_{name.upper()}_{field.upper()}_FLAG' if props else '0'
            if props and ctype == 'amqp_bytes_t':
                kind, sample = 'UTF8', r'utf8("a\0b")'
            if props and field == 'timestamp':
                kind, sample = 'TIMESTAMP', 'timestamp(uint64(4294967297))'
            entries.append(f'    WIRE_MEMBER({typename}, {field}, {kind}, {slot}, {flag}),')
            keys.append(f'"{field}"')
            values.append('rabbitmq.Field.' + sample)
        count = len(entries)
        max_fields = max(max_fields, count)
        if props:
            definitions.append(f'_Static_assert(offsetof({typename}, _flags) == 0, "property flags");')
            property_fields += count
        else:
            method_fields += count
        descriptor = f'fields_{record}' if count else 'NULL'
        if entries:
            definitions.extend([f'static const WireMember {descriptor}[] = {{', *entries, '};'])
        layouts.append(f'    {{{symbol}, {int(props)}, sizeof({typename}), {count}, {descriptor}}},')
        constants.append(f'export const c_uint {symbol} = {int(number, 16)}')
        cases.append(f'    verify(rabbitmq.{symbol}, {str(props).lower()}, '
                     f'[{", ".join(keys)}], [{", ".join(values)}])')
    definitions.append(f'enum {{ WIRE_MAX_FIELDS = {max_fields} }};')
    definitions.extend(['static const WireLayout layouts[] = {', *layouts, '};'])
    stats = {'methods': len(methods), 'classes': len(classes),
             'methodFields': method_fields, 'propertyFields': property_fields}
    return ('\n'.join(definitions) + '\n', '\n'.join(constants) + '\n', '\n'.join(cases), stats)
