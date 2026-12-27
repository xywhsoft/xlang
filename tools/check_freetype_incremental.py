"""Exercise the FreeType incremental loader with true 32-bit glyph offsets."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import struct
import subprocess
import tempfile


def checksum(data):
    padded = bytes(data) + bytes(-len(data) % 4)
    return sum(word for word, in struct.iter_unpack('>I', padded)) & 0xffffffff


def long_locations(font):
    """Expand the five-glyph metrics fixture without requiring fontTools."""
    count, = struct.unpack_from('>H', font, 4)
    result = bytearray(font[:12 + 16 * count])
    tables = {}
    for pos in range(12, len(result), 16):
        name, _, start, size = struct.unpack_from('>4sIII', font, pos)
        tables[name] = bytearray(font[start:start + size])
    head = tables[b'head']
    if head[50:52] != b'\0\0' or tables[b'maxp'][4:6] != b'\0\x05':
        raise ValueError('Expected a five-glyph font with short locations')
    head[8:12] = bytes(4)
    head[50:52] = b'\0\x01'
    # Give glyph 1 a start beyond the maximum representable short location.
    # Glyph zero stays empty and both components keep their original bytes.
    gap = 1 << 17
    offsets = struct.unpack('>6H', tables[b'loca'])
    tables[b'loca'] = struct.pack('>6I', *(gap + 2 * value for value in offsets))
    tables[b'glyf'] = bytes(gap) + tables[b'glyf']
    for name, pos in zip(tables, range(12, 12 + 16 * count, 16)):
        data = tables[name]
        struct.pack_into('>III', result, pos + 4, checksum(data), len(result), len(data))
        if name == b'head':
            adjustment = len(result) + 8
        result.extend(data)
        result.extend(bytes(-len(data) % 4))
    struct.pack_into('>I', result, adjustment, (0xb1b0afba - checksum(result)) & 0xffffffff)
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cli', type=Path, required=True)
    parser.add_argument('--package-root', type=Path, required=True)
    parser.add_argument('--receipt', type=Path, required=True)
    parser.add_argument('--timeout', type=int, default=1200)
    args = parser.parse_args()
    cli = args.cli.resolve()
    root = args.package_root.resolve()
    package = root / 'freetype'
    source = package / 'test/incremental.xl'
    fixture = package / 'test/fixtures/metrics_fixture.ttf'
    original = fixture.read_bytes()
    converted = long_locations(original)
    if checksum(converted) != 0xb1b0afba:
        raise ValueError('Invalid TrueType checksum')

    with tempfile.TemporaryDirectory(prefix='xlang-loca-') as folder:
        work = Path(folder)
        font = work / 'long.ttf'
        font.write_bytes(converted)
        exe = work / ('glyphs.exe' if os.name == 'nt' else 'glyphs')
        env = dict(os.environ, XLANG_METRICS_FIXTURE=str(font), XLANG_PACKAGE_PATH=str(root))
        standalone = env.copy()
        del standalone['XLANG_PACKAGE_PATH']
        search = 'PATH' if os.name == 'nt' else 'LD_LIBRARY_PATH'
        standalone[search] = os.pathsep.join(filter(None, [str(package / 'native'), env.get(search)]))
        for mode, command in [('check', [cli, 'check', source]), ('jit', [cli, 'run', source]),
                              ('build', [cli, 'build', source, '-o', exe]), ('aot', [exe])]:
            output = subprocess.run(command, cwd=work if mode == 'aot' else cli.parent,
                                    env=standalone if mode == 'aot' else env, timeout=args.timeout,
                                    check=True, stdout=subprocess.PIPE, text=True)
            if mode in ('jit', 'aot') and output.stdout.strip() != 'FreeType incremental composite leases ok':
                raise RuntimeError(f'Unexpected glyph test output in {mode}')
    report = {'check': True, 'jit': True, 'aot': True, 'firstGlyphOffset': 131072,
              'sourceSha256': hashlib.sha256(source.read_bytes()).hexdigest(),
              'fixtureSha256': hashlib.sha256(original).hexdigest(),
              'longFixtureSha256': hashlib.sha256(converted).hexdigest(),
              'cliSha256': hashlib.sha256(cli.read_bytes()).hexdigest()}
    args.receipt.write_text(json.dumps(report, indent=2) + '\n', encoding='utf-8')
    print('FreeType long glyph offsets ok')


if __name__ == '__main__':
    main()
