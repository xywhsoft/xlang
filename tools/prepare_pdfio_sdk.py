"""Prepare the pinned PDFio 1.6.6 sources for the xlang binding."""

import argparse
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import tarfile
import tempfile


ROOT = Path(__file__).resolve().parents[1]
ARCHIVE_SHA256 = 'c721924fb506705235ffea2d1b34fdec8108188caa480f1904a8ef5921bbf5d5'
NATIVE = ROOT / 'lib/bindings/pdf/native'
PATCHES = ('pdfio-1.6.6-metadata.patch', 'pdfio-1.6.6-info-text.patch', 'pdfio-1.6.6-copy.patch',
           'pdfio-1.6.6-output.patch', 'pdfio-1.6.6-format.patch')
if os.name == 'nt':
    PATCHES += ('pdfio-1.6.6-windows-temp.patch',)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--archive', type=Path, required=True)
    args = parser.parse_args()
    output = args.output.resolve()
    if output.exists():
        parser.error(f'Use a fresh SDK destination: {output}')

    output.parent.mkdir(parents=True, exist_ok=True)
    with args.archive.open('rb') as archive:
        if hashlib.file_digest(archive, 'sha256').hexdigest() != ARCHIVE_SHA256:
            parser.error('PDFio archive does not match the pinned SHA-256')
        archive.seek(0)
        with tempfile.TemporaryDirectory(dir=output.parent, prefix='pdfio-sdk-') as work:
            with tarfile.open(fileobj=archive, mode='r:gz') as sources:
                sources.extractall(work, filter='data')
            sdk = Path(work) / 'pdfio-1.6.6'
            for name in PATCHES:
                # The pinned archive uses LF even on a Windows checkout.
                patch = (NATIVE / name).read_bytes().replace(b'\r\n', b'\n')
                subprocess.run(['git', '-c', 'core.autocrlf=false', 'apply', '--unidiff-zero', '-'],
                               cwd=sdk, input=patch, check=True)
            shutil.copyfile(NATIVE / 'pdfio_info_text.h', sdk / 'pdfio_info_text.h')
            sdk.rename(output)
    print(output)


if __name__ == '__main__':
    main()
