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
}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--archive', type=Path)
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
        sdk.rename(output)
    print(output)


if __name__ == '__main__':
    main()
