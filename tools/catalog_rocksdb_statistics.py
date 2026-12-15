"""Freeze RocksDB's version-specific ticker and histogram IDs from matching statistics.h."""

import argparse
import hashlib
import json
from pathlib import Path
import re


HASHES = {'11.1.1': '240568b035dc9b0f71d4d96829a83f37d5f2a0c734f8cca3a6a317ef567d6924',
          '9.11.2': '30d32617d2aabae3d0530272904f095a5c469995a834eb540f86dc4f0dbe9c4a'}


def inventory(path, version):
    raw = path.read_bytes().replace(b'\r\n', b'\n')
    digest = hashlib.sha256(raw).hexdigest()
    if digest != HASHES[version]:
        raise ValueError(f'Expected include/rocksdb/statistics.h from tag v{version}')
    text = re.sub(r'/\*.*?\*/|//[^\n]*', '', raw.decode(), flags=re.S)
    result = {'sha256': digest}
    for name, prefix in [('Tickers', 'TICKER'), ('Histograms', 'HISTOGRAM')]:
        block = re.search(r'enum ' + name + r'\s*:\s*uint32_t\s*\{([^}]+)', text)[1]
        values = [s.strip() for s in block.split(',') if s.strip()]
        if not values[0].endswith(' = 0') or values[-1] != prefix + '_ENUM_MAX':
            raise ValueError(name)
        values[0] = values[0].removesuffix(' = 0')
        if len(set(values)) != len(values) or not all(re.fullmatch('[A-Z0-9_]+', v) for v in values):
            raise ValueError(f'Explicit numbering or non-identifier in {name}')
        result[prefix] = values[:-1]
    return result


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--windows', type=Path, required=True)
    parser.add_argument('--linux', type=Path, required=True)
    args = parser.parse_args()
    print(json.dumps({'11.1.1': inventory(args.windows, '11.1.1'),
                      '9.11.2': inventory(args.linux, '9.11.2')}, indent=2))
