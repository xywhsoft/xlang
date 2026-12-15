"""Compile type checks for direct libusb functions and record fields in a staged xlang package."""

import argparse
import hashlib
import json
from pathlib import Path
import re
import subprocess

from check_libusb_api import verify as inventory


def check(code, expression, expected, label):
    code.append(f'_Static_assert(_Generic(({expression}), {expected}: 1, default: 0), "{label}");')


def signature(name, annotations, params, result, receiver, types, sdk):
    expected = [receiver] if receiver else []
    callback = None
    for index, argument in enumerate(params.split(',') if params else ()):
        arg = argument.strip()
        if arg.startswith('c_callback '):
            if arg != 'c_callback func(NativeTransfer) callback':
                raise ValueError(f'Unexpected callback on {name}')
            callback = index
            expected.append('void (LIBUSB_CALL *)(struct libusb_transfer *)')
        else:
            expected.append(types[arg.split()[0].rstrip('?')])
    mark = re.search(r'@c_static_callback\((\d+)\)', annotations)
    if callback != (int(mark[1]) if mark else None):
        raise ValueError(f'Wrong callback parameter on {name}')
    output = re.search(r'@c_outputs\(-1,(\d+)\)', annotations)
    ret = result or 'void'
    if output:
        slot = int(output[1])
        if slot > len(expected) or not result or not result.startswith('('):
            raise ValueError(f'Wrong output on {name}')
        ret, extra = result[1:-1].split(',')
        expected.insert(slot, types[extra] + '*')
    convention = '' if name in sdk['inline'] or name in sdk['aliases'] else 'LIBUSB_CALL '
    return f'{types[ret.rstrip("?")]} ({convention}*)({", ".join(expected) or "void"})'


def verify(root, compiler):
    sdk = inventory(root)
    package = root / 'libusb'
    source = '\n'.join((package / filename).read_text(encoding='utf-8') for filename in sdk['sources'])
    types = {'c_uchar': 'unsigned char', 'c_ushort': 'unsigned short', 'c_int': 'int',
             'c_uint': 'unsigned int', 'c_size': 'size_t', 'point': 'void*', 'void': 'void'}
    types.update({key: value for value, key in re.findall(r'extern "([^"]+)" class (\w+)', source)})
    code = ['#include <libusb_native_transfer_abi.h>']
    functions = {}
    fields = {}
    callback_calls = 0
    receiver = None
    for line in re.sub(r',\n        ', ', ', source).splitlines():
        cls = re.match(r'^(?:export )?extern "([^"]+)" class \w+', line)
        if cls:
            receiver = cls[1]
        elif line == 'end':
            receiver = None
        fn = re.match(r'^(?:export |    )?extern "(libusb_\w+)" (.*?)func \w+\((.*?)\)(?: as ([\w?,()]+))?$', line)
        if fn:
            name, annotations, params, result = fn.groups()
            if name in functions:
                raise ValueError(f'Repeated direct declaration {name}')
            pointer = signature(name, annotations, params, result, receiver, types, sdk)
            check(code, '&' + name, pointer, name)
            functions[name] = pointer
        if not receiver or 'struct libusb_' not in receiver or '@c_field' not in line:
            continue
        field = re.fullmatch(r'    extern "(\w+)" @c_field\b(.*?) (get|let) \w+\((.*?)\)(?: as (\w+\??))?', line)
        if not field:
            if '@c_field_call' in line and receiver == 'struct libusb_transfer*' and '"callback"' in line:
                check(code, '((struct libusb_transfer*)0)->callback',
                      'void (LIBUSB_CALL *)(struct libusb_transfer *)', 'callback invocation')
                callback_calls += 1
                continue
            raise ValueError(f'Unknown field declaration {line}')
        name, annotations, mode, args, result = field.groups()
        label = receiver + '.' + name
        expression = f'(({receiver})0)->{name}'
        if result == 'bytes':
            if '@c_length("extra_length","int")' not in annotations or '@c_result("bytes_view")' not in annotations:
                raise ValueError(f'Unexpected byte view on {name}')
            check(code, f'(({receiver})0)->extra_length', 'int', label + ' length')
            expected = 'const unsigned char*'
        else:
            expected = types[(result if mode == 'get' else args.split()[0]).rstrip('?')]
        if mode == 'let':
            # Require a writable lvalue as well as a compatible scalar or pointer.
            check(code, '&' + expression, expected + '*', label + ' write')
        check(code, expression, expected, label)
        if mode in fields.get(label, {}):
            raise ValueError(f'Duplicate {mode} accessor for {label}')
        fields.setdefault(label, {})[mode] = expected
    if len(functions) != 44 or set(functions) != set(sdk['direct']):
        raise ValueError(f'Missing signature checks: {sorted(set(sdk["direct"]) ^ functions.keys())}')
    if (len(fields) != 70 or not all('get' in item for item in fields.values())
            or sum('let' in item for item in fields.values()) != 15 or callback_calls != 1):
        raise ValueError('Unexpected libusb field or callback inventory')
    unit = '\n'.join(code) + '\n'
    subprocess.run([compiler, '-std=c11', '-fsyntax-only', '-Werror', '-isystem', str(package / 'include'),
                    '-x', 'c', '-'], input=unit.encode(), check=True, timeout=60)
    return {'platform': sdk['platform'], 'sdk': sdk['sdk'], 'version': sdk['version'],
            'manifestSha256': sdk['manifestSha256'], 'sources': sdk['sources'], 'headerSha256': sdk['headerSha256'],
            'unitSha256': hashlib.sha256(unit.encode()).hexdigest(), 'directSignatures': functions, 'fields': fields,
            'callbackCalls': callback_calls}


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--package-root', type=Path, required=True)
    parser.add_argument('--compiler', default='gcc')
    parser.add_argument('--receipt', type=Path, required=True)
    args = parser.parse_args()
    result = verify(args.package_root, args.compiler)
    args.receipt.write_text(json.dumps(result, indent=2) + '\n', encoding='utf-8', newline='\n')
    print(f'{result["platform"]}: {len(result["directSignatures"])} signatures, {len(result["fields"])} fields')
