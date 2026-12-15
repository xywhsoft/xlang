"""Construct independent PDF information dictionaries with exact string bytes."""

import argparse
from pathlib import Path


def literal(raw):
    return b'(' + b''.join(f'\\{byte:03o}'.encode('ascii') for byte in raw) + b')'


def hex_string(raw):
    return b'<' + raw.hex().encode('ascii') + b'>'


def write_pdf(path, info, version=b'1.7'):
    objects = (
        b'<< /Type /Catalog /Pages 2 0 R >>',
        b'<< /Type /Pages /Kids [3 0 R] /Count 1 /MediaBox [0 0 10 10] >>',
        b'<< /Type /Page /Parent 2 0 R >>',
        b'<< ' + b' '.join(b'/' + key + b' ' + val for key, val in info.items()) + b' >>',
    )
    data = bytearray(b'%PDF-' + version + b'\n%\xe2\xe3\xcf\xd3\n')
    offsets = [0]
    for index, obj in enumerate(objects, 1):
        offsets.append(len(data))
        data += f'{index} 0 obj\n'.encode('ascii') + obj + b'\nendobj\n'
    xref = len(data)
    data += b'xref\n0 5\n0000000000 65535 f \n'
    for offset in offsets[1:]:
        data += f'{offset:010d} 00000 n \n'.encode('ascii')
    data += f'trailer\n<< /Size 5 /Root 1 0 R /Info 4 0 R >>\nstartxref\n{xref}\n%%EOF\n'.encode('ascii')
    path.write_bytes(data)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output', type=Path)
    out = parser.parse_args().output
    out.mkdir()
    write_pdf(out / 'pdfdoc.pdf', {
        b'Title': literal(b'\xc3\xa9'),
        b'Author': literal(b'\xfe\xff' + 'Ω中文𐏿'.encode('utf-16-be')),
        b'Subject': hex_string(b'Cr\xe8me \x80 \xa0'),
        b'Keywords': b'()',
    })
    write_pdf(out / 'pdf20.pdf', {
        b'Title': literal(b'\xef\xbb\xbf' + 'PDF 2.0 文本'.encode()),
        b'Author': hex_string(b'\xfe\xff\xd8\x00\x00\x41'),
    }, version=b'2.0')
    write_pdf(out / 'legacy.pdf', {
        b'Title': hex_string('Résumé'.encode()),
        b'Producer': b'(pdfio/1.6.6)',
    })


if __name__ == '__main__':
    main()
