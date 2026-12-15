"""Read PDF output from stream_output.xl, output.xl and document_io.xl with pypdf."""

import argparse
from pathlib import Path

from pypdf import PdfReader, __version__


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('directory', type=Path, help='PDF files named after the xlang test or example')
    directory = parser.parse_args().directory
    print('pypdf', __version__)
    example = PdfReader(directory / 'stream_output.pdf', strict=True)
    assert example.pdf_header == '%PDF-1.6'
    assert len(example.pages) == 1
    assert example.pages[0].extract_text().strip() == 'Written through a PDF output callback'
    print('Streaming output header and extracted text ok')

    for name in ('output.pdf', 'output.pdf.copy.pdf'):
        document = PdfReader(directory / name, strict=True)
        assert document.pdf_header == '%PDF-1.7'
        assert len(document.pages) == 1
        page = document.pages[0]
        assert tuple(page.mediabox) == (0, 0, 333, 444)
        assert page['/Payload'].get_data() == b'\0\xffAB' * 8192 + b'tail'
        assert page.get_contents().get_data() == b'q Q\n'
    print('32768 binary bytes plus tail in the streamed and copied documents ok')

    document = PdfReader(directory / 'document_io.pdf', strict=True)
    assert document.pdf_header == '%PDF-1.4'
    first, second = document.pages
    assert tuple(first.mediabox) == (-12, 8, 288, 458)
    assert tuple(first.cropbox) == (1, 17, 250, 395)
    assert tuple(second.mediabox) == (0, 0, 400, 600)
    protected = PdfReader(directory / 'document_io.pdf.aes.pdf', strict=True, password='reader')
    assert protected.is_encrypted and protected.metadata.title == 'Protected'
    assert protected.pages[0].extract_text().strip() == 'Protected input'
    print('Page boxes and encrypted text ok')


if __name__ == '__main__':
    main()
