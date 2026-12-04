"""Build synthetic SFNT metadata fixtures with fonttools==4.63.0."""

import argparse
from pathlib import Path
from struct import pack

from fontTools.fontBuilder import FontBuilder
from fontTools.ttLib import TTCollection, TTFont
from fontTools.ttLib.tables.DefaultTable import DefaultTable


def raw_table(font, tag, data):
    table = DefaultTable(tag)
    table.data = data
    font[tag] = table


def name_table(font):
    records = [(n.platformID, n.platEncID, n.langID, n.nameID, n.toBytes())
               for n in font["name"].names]
    records.extend([
        (3, 1, 0x8000, 4000, "BaseTag".encode("utf-16-be")),
        (3, 1, 0x8001, 4001, "汉\x00字".encode("utf-16-be")),
        (1, 0, 0, 4002, b"A\x00\xff"),
    ])
    records.sort(key=lambda record: record[:4])
    tags = [tag.encode("utf-16-be") for tag in ("en-US", "zh-Hans")]
    names = bytearray()
    strings = bytearray()
    for platform, encoding, language, name, data in records:
        names.extend(pack(">6H", platform, encoding, language, name, len(data), len(strings)))
        strings.extend(data)
    names.extend(pack(">H", len(tags)))
    for data in tags:
        names.extend(pack(">HH", len(data), len(strings)))
        strings.extend(data)
    return pack(">3H", 1, len(records), 6 + len(names)) + names + strings


def generate(source, output_dir):
    output_dir.mkdir(parents=True, exist_ok=True)
    output = output_dir / "sfnt_fixture.ttf"
    with TTFont(source, recalcTimestamp=False) as font:
        raw_table(font, "name", name_table(font))
        raw_table(font, "PCLT", pack(">II6H16s8s6sbbBB",
                                    0x00010000, 0x13579BDF, 620, 470, 0x21, 0x835, 715, 0x307,
                                    b"Xlang PCLT\x80\xff\x00\x11\x22\x33",
                                    b"\x01\x80\x00\x21\x33\x44\x55\xff",
                                    b"XLANG!", -2, -3, 0x77, 0x66))
        builder = FontBuilder(font=font)
        builder.setupVerticalMetrics({glyph: (730, -20) for glyph in font.getGlyphOrder()})
        builder.setupVerticalHeader(ascent=700, descent=-100, lineGap=23,
                                    caretSlopeRise=1, caretSlopeRun=0, caretOffset=-7)
        font["head"].created = 0x100000001
        font["head"].modified = 0x200000002
        font["OS/2"].version = 5
        font["OS/2"].achVendID = "XLNG"
        font["OS/2"].panose.bFamilyType = 2
        font["OS/2"].panose.bWeight = 7
        font["OS/2"].usLowerOpticalPointSize = 1
        font["OS/2"].usUpperOpticalPointSize = 72
        font["post"].italicAngle = -12.5
        font["post"].underlinePosition = -93
        font.save(output)

    with TTFont(output, recalcTimestamp=False) as first, TTFont(output, recalcTimestamp=False) as second:
        del second["PCLT"]
        del second["vhea"]
        del second["vmtx"]
        collection = TTCollection()
        collection.fonts = [first, second]
        collection.save(output_dir / "sfnt_collection.ttc", shareTables=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output_dir", type=Path)
    parser.add_argument("--variation-font", type=Path,
                        default=Path(__file__).with_name("fixtures") / "variation_fixture.ttf")
    args = parser.parse_args()
    generate(args.variation_font, args.output_dir)
