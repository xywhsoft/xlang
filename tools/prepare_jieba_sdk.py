"""Prepare reproducible CppJieba 5.6.7 sources for the xlang binding."""

import argparse
import hashlib
import io
from pathlib import Path
import subprocess
import tarfile
import tempfile
import urllib.request


ROOT = Path(__file__).resolve().parents[1]
ARCHIVE_URL = 'https://codeload.github.com/yanyiwu/cppjieba/tar.gz/refs/tags/v5.6.7'
ARCHIVE_SHA256 = '08322f7c2a06a88e52eb0fdbc286ec86a85abae5b2a33b1e1430dba50b71960e'
PATCHES = {
    'cppjieba-5.6.7-runtime-dictionary.patch': ('DictTrie.hpp',),
    'cppjieba-5.6.7-textrank.patch': ('TextRankExtractor.hpp',),
    'cppjieba-5.6.7-trie.patch': ('Trie.hpp', 'DictTrie.hpp'),
    'cppjieba-5.6.7-keywords.patch': ('KeywordExtractor.hpp',),
    'cppjieba-5.6.7-hmm.patch': ('HMMModel.hpp',),
    'cppjieba-5.6.7-crlf.patch': ('DictTrie.hpp', 'KeywordExtractor.hpp', 'TextRankExtractor.hpp'),
    'cppjieba-5.6.7-idf.patch': ('HMMModel.hpp', 'KeywordExtractor.hpp'),
    'cppjieba-5.6.7-frequency.patch': ('DictTrie.hpp',),
    'cppjieba-5.6.7-prune.patch': ('Trie.hpp',),
    'cppjieba-5.6.7-cache.patch': ('DictTrie.hpp',),
    'cppjieba-5.6.7-separators.patch': ('SegmentBase.hpp', 'Jieba.hpp'),
    'cppjieba-5.6.7-atomic.patch': ('DictTrie.hpp',),
}


def prepare_limonp(source, sdk):
    # CppJieba's archive omits its submodule. Only copy the pinned header set.
    files = sorted((source / 'limonp').glob('*.hpp'), key=lambda p: p.name)
    contents = {p.name: p.read_bytes().replace(b'\r\n', b'\n') for p in files}
    data = b''.join(name.encode() + b'\0' + value + b'\0' for name, value in contents.items())
    if hashlib.sha256(data).hexdigest() != '1645fdb94108032c740c5865a9ecdaa42f062d23a599b813877d0489fd6fe6e4':
        raise ValueError('Expected the unmodified limonp 1.0.2 headers under <source>/limonp')
    target = sdk / 'include/limonp'
    target.mkdir()
    for name, value in contents.items():
        (target / name).write_bytes(value)
    patch = ROOT / 'lib/bindings/jieba/native/limonp-1.0.2-allocation.patch'
    subprocess.run(['git', 'apply', '--unidiff-zero', '-'], cwd=sdk, check=True,
                   input=patch.read_bytes().replace(b'\r\n', b'\n'))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--archive', type=Path)
    parser.add_argument('--limonp', type=Path, required=True,
                        help='directory containing the original limonp 1.0.2 limonp/*.hpp files')
    args = parser.parse_args()
    output = args.output.resolve()
    if output.exists():
        parser.error(f'Use a fresh SDK destination: {output}')
    if args.archive:
        archive = args.archive.read_bytes()
    else:
        with urllib.request.urlopen(ARCHIVE_URL, timeout=45) as response:
            archive = response.read()
    if hashlib.sha256(archive).hexdigest() != ARCHIVE_SHA256:
        raise ValueError('CppJieba archive does not match the pinned SHA-256')

    output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=output.parent, prefix='jieba-sdk-') as work:
        with tarfile.open(fileobj=io.BytesIO(archive), mode='r:gz') as sources:
            sources.extractall(work, filter='data')
        sdk = Path(work) / 'cppjieba-5.6.7'
        for patch, headers in PATCHES.items():
            for header in headers:
                path = sdk / 'include/cppjieba' / header
                # Normalize text so the pinned patch applies on either host.
                path.write_text(path.read_text(encoding='utf-8'), encoding='utf-8', newline='\n')
            # A Windows checkout may convert the patch itself to CRLF as well.
            diff = (ROOT / 'lib/bindings/jieba/native' / patch).read_bytes().replace(b'\r\n', b'\n')
            subprocess.run(['git', 'apply', '--unidiff-zero', '-'], input=diff, cwd=sdk, check=True)
        prepare_limonp(args.limonp, sdk)
        sdk.rename(output)
    print(output)


if __name__ == '__main__':
    main()
