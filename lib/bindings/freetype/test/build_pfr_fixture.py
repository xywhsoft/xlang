"""Build a small outline-only PFR test font with original polygonal glyphs."""
from pathlib import Path
from struct import pack


def u24(value):
    return value.to_bytes(3, 'big')


def glyph(points):
    # One contour with absolute 16-bit coordinates.
    return b'\0' + b''.join(pack('>Bhh', 0x15 if i else 0x55, *p)
                            for i, p in enumerate(points)) + b'\0'


def build(*, three_pairs=False):
    letters = [
        (65, 1280, [(32, 0), (256, 768), (384, 768), (608, 0), (480, 0),
                    (428, 192), (212, 192), (160, 0)]),
        (86, 1344, [(32, 768), (272, 0), (400, 0), (640, 768), (512, 768),
                    (336, 208), (160, 768)]),
        (0x394, 1472, [(32, 0), (368, 768), (704, 0)]),
    ]
    pairs = [(65, 86, -192), (65, 0x394, 32), (86, 65, -128), (0x394, 86, 64)]
    if three_pairs:
        # Keep the smaller regression case byte-identical to the first fixture.
        del pairs[1]
    kern = pack('>BhB', len(pairs), 0, 3)
    kern += b''.join(pack('>HHh', *entry) for entry in pairs)
    name = b'XL PFR Sample'
    extra = bytes([2, len(name), 2]) + name + bytes([len(kern), 4]) + kern

    # 1024 units per em for outlines, 2048 for widths and pair adjustments.
    physical = pack('>HHHhhhhB', 1, 1024, 2048, 0, 0, 736, 768, 0x86) + extra
    physical += u24(0) + pack('>BBBHHH', 0, 0, 0, 128, 128, len(letters))
    programs = b''
    sizes = []
    for code, advance, points in letters:
        drawing = glyph(points)
        sizes.append(len(drawing))
        physical += pack('>HhBH', code, advance, len(drawing), len(programs))
        programs += drawing

    # PFR header, single-entry directory, identity logical transform.
    offset = 58 + 7
    logical = u24(65536) + u24(0) * 2 + u24(65536) + b'\0'
    logical += pack('>H', len(physical)) + u24(offset + 18)
    directory = pack('>HH', 1, len(logical)) + u24(offset)
    header = b'PFR0' + pack('>HHHHH', 4, 0x0d0a, 58, len(directory), 58)
    for size, data in [(len(logical), logical), (len(physical), physical),
                       (max(sizes), programs)]:
        header += pack('>H', size) + u24(len(data)) + u24(offset)
        offset += len(data)
    header += bytes(14) + pack('>HBBH', 1, 0, 0, len(letters))
    assert len(header) == 58 and len(logical) == 18
    return header + directory + logical + physical + programs


if __name__ == '__main__':
    target = Path(__file__).parent / 'fixtures' / 'spacing.pfr'
    target.write_bytes(build())
