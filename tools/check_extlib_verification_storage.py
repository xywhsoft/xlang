"""Verify retained extension test records after their scratch trees are removed."""
import argparse
import hashlib
import json
from pathlib import Path, PurePosixPath, PureWindowsPath
import re


PROVENANCE = Path(__file__).resolve().parents[1] / 'dev/release-materials/provenance'


def child(root, name):
    # The same metadata may be verified from either host platform.
    if (not name or '\\' in name or ':' in name or PureWindowsPath(name).anchor or
            any(part in ('', '.', '..') for part in name.split('/'))):
        raise ValueError(f'Invalid archive path {name!r}')
    path = (root / name).resolve(strict=True)
    if not path.is_relative_to(root.resolve(strict=True)):
        raise ValueError(f'Archive path outside {root}')
    return path


def check(path, expected):
    with path.open('rb') as stream:
        if hashlib.file_digest(stream, 'sha256').hexdigest() != expected:
            raise ValueError(f'Hash mismatch for {path}')


def verify(index, ledger_root=None):
    summary = json.loads(index.read_bytes())
    if summary['schema'] != 'xlang-extlib-verification-storage-v1':
        raise ValueError(f'Unexpected storage schema in {index.name}')
    recorded = PurePosixPath(summary['ledgerRoot'])
    root = ledger_root or Path(summary['ledgerRoot'])
    retained = removed = copies = 0
    seen = set()
    for entry in summary['builds']:
        ledger = child(root, entry['ledger'])
        if ledger in seen:
            raise ValueError(f'Repeated ledger {ledger}')
        seen.add(ledger)
        check(ledger, entry['ledgerSha256'])
        record = json.loads(ledger.read_bytes())
        if record['verifiedRoot'] != entry['before'] or record['archivedAt'] != entry['records']:
            raise ValueError(f'Wrong archive mapping for {ledger}')
        archive = child(root, PurePosixPath(entry['records']).relative_to(recorded).as_posix())
        if 'acceptance' in entry:
            check(child(index.parent, entry['acceptance']), record['acceptanceSha256'])
        files = record['metadataSha256']
        outputs = record['discardedBinaries']
        duplicates = record.get('stagingDuplicates', {})
        if len(files.keys() | outputs.keys() | duplicates.keys()) != len(files) + len(outputs) + len(duplicates):
            raise ValueError(f'Overlapping ledger entries in {ledger}')
        for name, digest in files.items():
            check(child(archive, name), digest)
        # Deleted binaries have only a recorded digest and size. Never
        # resolve a historical scratch path or require it to be empty now.
        for name, (digest, size) in outputs.items():
            if not re.fullmatch(r'[0-9a-f]{64}', digest) or not isinstance(size, int) or size < 0:
                raise ValueError(f'Invalid binary record in {ledger} for {name}')
        for name, (digest, size, original) in duplicates.items():
            relative = PurePosixPath(original).relative_to(recorded.parent).as_posix()
            source = child(root.parent, relative)
            check(source, digest)
            if source.stat().st_size != size:
                raise ValueError(f'Size mismatch for retained copy of {name}')
        if (len(outputs) != entry['removedFiles'] or
                sum(v[1] for v in outputs.values()) != entry['binaryBytes'] or
                len(duplicates) != entry.get('stagingCopies', 0) or
                sum(v[1] for v in duplicates.values()) != entry.get('copyBytes', 0)):
            raise ValueError(f'Incorrect storage totals in {ledger}')
        retained += len(files)
        removed += len(outputs)
        copies += len(duplicates)
    return len(seen), retained, removed, copies


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('index', nargs='*', type=Path)
    parser.add_argument('--ledger-root', type=Path, help='Relocated record directory under the candidate root')
    args = parser.parse_args()
    indexes = args.index or sorted(PROVENANCE.glob('extlib-verification-storage-*.json'))
    if not indexes:
        parser.error('No extension verification storage indexes found')
    for index in indexes:
        ledgers, files, binaries, copies = verify(index, args.ledger_root)
        print(f'{index.name} | {ledgers} ledgers | {files} verified records | '
              f'{binaries} discarded binary entries | {copies} verified originals')


if __name__ == '__main__':
    main()
