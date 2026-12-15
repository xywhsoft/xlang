"""Independently read the PDF output fixtures and compare the optional native format reference."""

import argparse
from pathlib import Path

from pypdf import PdfReader, __version__


def check_format(directory):
    invoice = PdfReader(directory / 'invoice.pdf', strict=True)
    assert invoice.metadata.title == 'Invoice 0027'
    page = invoice.pages[0]
    assert page['/InvoiceID'] == 'A-0027'
    assert page.extract_text().splitlines() == ['Invoice 0027', 'Total 12.50']
    assert b'% /A#20B (Unit \\(A\\)) &lt;1&amp;2&gt;\n' in page.get_contents().get_data()

    native = PdfReader(directory / 'format_native.pdf', strict=True)
    formatted = PdfReader(directory / 'format.pdf', strict=True)
    assert native.metadata.title == formatted.metadata.title == '编号 000057  3.50 %'
    original, copy = native.pages[0], formatted.pages[0]
    for index in range(32):
        key = f'/Field{index}'
        expected = f'entry {index:02d}' if index else '00EF-4294967299'
        assert original[key] == copy[key] == expected
    assert original.get_contents().get_data() == copy.get_contents().get_data()
    assert original['/Payload'].get_data() == copy['/Payload'].get_data()
    assert len(copy['/Payload'].get_data()) == 8250
    assert copy.extract_text().splitlines() == ['First (7)', '2.50', 'Last %']
    result = PdfReader(directory / 'format_errors.pdf', strict=True)
    assert result.pages[0]['/Payload'].get_data() == b'X' * 32000
    print('C and xlang metadata, 32 dictionary entries and decoded format streams agree')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('directory', type=Path, help='PDF files named after the xlang test or example')
    parser.add_argument('--format', action='store_true', help='also compare invoice, format, format_errors and format_native')
    args = parser.parse_args()
    directory = args.directory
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
    if args.format:
        check_format(directory)


if __name__ == '__main__':
    main()
