"""Verify libusb public numeric declarations against the header shipped in the package."""

import argparse
import json
import os
from pathlib import Path
import re
import shutil
import tempfile

from check_native_extlib import check_output, run, sha256


HEADER_ONLY = {
    'LIBUSB_H', 'LIBUSB_CALL', 'LIBUSB_CALLV', 'LIBUSB_FLEXIBLE_ARRAY',
    'LIBUSB_DEPRECATED_FOR', 'LIBUSB_PACKED',
}
VERSION_MACROS = {'LIBUSB_API_VERSION', 'LIBUSBX_API_VERSION'}
# These names have the same portable xlang values even with the 1.0.29 SDK.
INTRODUCED_IN_1_0_30 = {
    'CLASS_AUDIO_VIDEO', 'CLASS_BILLBOARD', 'CLASS_TYPE_C_BRIDGE',
    'CLASS_BULK_DISPLAY_PROTOCOL', 'CLASS_I3C', 'CLASS_MCTP',
    'DEVICE_STRING_MANUFACTURER', 'DEVICE_STRING_PRODUCT', 'DEVICE_STRING_SERIAL_NUMBER',
    'DEVICE_STRING_COUNT', 'DEVICE_STRING_BYTES_MAX',
}


def inventory(header):
    text = re.sub(r'/\*.*?\*/|//[^\n]*', '', header.read_text(encoding='utf-8'), flags=re.S)
    enum_blocks = re.findall(r'^(?:typedef )?enum(?:\s+libusb_\w+)?\s*\{([^}]+)\}', text, re.M)
    enums = {
        name for body in enum_blocks
        for name in re.findall(r'^\s*(LIBUSB_[A-Z][A-Z0-9_]+)\s*(?:=|,|$)', body, re.M)
    }
    macros = set(re.findall(r'^#\s*define\s+(LIBUSBX?_[A-Z][A-Z0-9_]+)\b', text, re.M))
    version = int(re.search(r'^#\s*define\s+LIBUSB_API_VERSION\s+(0x[0-9a-fA-F]+)', text, re.M)[1], 16)
    return enums, macros - HEADER_ONLY - VERSION_MACROS, version


def declarations(package, manifest):
    values = {}
    for filename in manifest['artifact']['xlSources']:
        source = package / filename
        for line in source.read_text(encoding='utf-8').splitlines():
            if not line.startswith('export const '):
                continue
            match = re.fullmatch(r'export const (c_int|c_uint) (\w+) = (-?\d+|0x[0-9a-fA-F]+)', line)
            if not match:
                raise AssertionError(f'{source}: non-literal constant declaration {line!r}')
            _, name, value = match.groups()
            if name in values:
                raise AssertionError(f'{source}: duplicate constant {name}')
            values[name] = int(value, 0)
    return values


def verify(cli, package, timeout):
    manifest = json.loads((package / 'xlang.package.json').read_text(encoding='utf-8'))
    native = package / 'native'
    include = package / 'include'
    header = include / 'libusb.h'
    enums, macros, version = inventory(header)
    values = declarations(package, manifest)
    native_names = {name.removeprefix('LIBUSB_') for name in enums | macros}
    older_names = INTRODUCED_IN_1_0_30 if version == 0x0100010B else set()
    missing = native_names - values.keys()
    unmapped = values.keys() - native_names - older_names
    if missing or unmapped:
        raise AssertionError(f'Missing declarations: {sorted(missing)}; undeclared by either pin: {sorted(unmapped)}')
    if not older_names <= values.keys():
        raise AssertionError(f'Missing newer-header declarations: {sorted(older_names - values.keys())}')
    environ = {**os.environ, 'XLANG_PACKAGE_PATH': str(package.parent)}
    windows = os.name == 'nt'
    with tempfile.TemporaryDirectory(prefix='xlang-libusb-constants-') as directory:
        work = Path(directory)
        c = work / 'assertions.c'
        statements = [
            f'_Static_assert((int64_t)LIBUSB_{name} == {values[name]}, "LIBUSB_{name}");'
            for name in sorted(native_names)
        ]
        statements += [
            f'_Static_assert({macro} == {version}, "{macro}");' for macro in sorted(VERSION_MACROS)
        ]
        c.write_text('#include <libusb.h>\n' + '\n'.join(statements) + '\n', encoding='ascii')
        run(['gcc', '-std=c11', '-fsyntax-only', '-Werror', '-isystem', include, c],
            os.environ, work, timeout)
        generated = work / 'constants.xl'
        checks = [f'    assert int(libusb.{name}) == {value}' for name, value in sorted(values.items())]
        checks.append(f'    assert int(libusb.nativeApiVersion()) == {version}')
        expected = 'libusb constants ok'
        generated.write_text('import libusb\n\nfunc main(...)\n' + '\n'.join(checks) +
                             f'\n    println("{expected}")\nend\n', encoding='ascii')
        for library in native.iterdir():
            shutil.copy2(library, work)
        run([cli, 'check', generated], environ, cli.parent, timeout)
        check_output([cli, 'run', generated], environ, cli.parent, expected, timeout)
        executable = work / ('constants.exe' if windows else 'constants')
        run([cli, 'build', generated, '-o', executable], environ, cli.parent, timeout)
        deployment = environ.copy()
        deployment.pop('XLANG_PACKAGE_PATH', None)
        deployment['PATH' if windows else 'LD_LIBRARY_PATH'] = str(work)
        check_output([executable], deployment, work, expected, timeout)
        report = {'bridge_sha256': sha256(native / manifest['native']['loadName']),
                  'header_sha256': sha256(header), 'api_version': version,
                  'enum_members': len(enums), 'numeric_macros': len(macros),
                  'version_aliases': sorted(VERSION_MACROS),
                  'declarations_from_newer_header': sorted(older_names),
                  'validated_declarations': len(values), 'check': True, 'jit': True, 'aot': True}
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cli', type=Path, required=True)
    parser.add_argument('--package-root', type=Path, required=True)
    parser.add_argument('--receipt', type=Path)
    parser.add_argument('--timeout', type=int, default=140)
    args = parser.parse_args()
    cli = args.cli.resolve(strict=True)
    package = args.package_root.resolve(strict=True) / 'libusb'
    result = json.dumps(verify(cli, package, args.timeout), indent=2) + '\n'
    if args.receipt:
        args.receipt.write_text(result, encoding='utf-8')
    print(result, end='')


if __name__ == '__main__':
    main()
