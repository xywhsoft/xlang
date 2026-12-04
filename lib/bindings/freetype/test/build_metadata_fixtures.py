"""Build small synthetic driver-metadata fixtures with fonttools==4.63.0."""

import argparse
from pathlib import Path
import struct

from fontTools.cffLib import FDArrayIndex, FDSelect, FontDict
from fontTools.fontBuilder import FontBuilder
from fontTools.pens.t2CharStringPen import T2CharStringPen
from fontTools.ttLib import TTFont, newTable


def cid_font(output):
    names = [".notdef", "cid00042"]
    builder = FontBuilder(1000, isTTF=False)
    builder.setupGlyphOrder(names)
    builder.setupCharacterMap({65: names[1]})
    builder.setupNameTable({"familyName": "Xlang CID Fixture", "styleName": "Regular",
                            "uniqueFontIdentifier": "Xlang CID Fixture Regular",
                            "fullName": "Xlang CID Fixture Regular", "psName": "XlangCIDFixture-Regular"})
    builder.setupHorizontalMetrics({name: (600, 0) for name in names})
    builder.setupHorizontalHeader(ascent=800, descent=-200)
    builder.setupOS2(sTypoAscender=800, sTypoDescender=-200, usWinAscent=800, usWinDescent=200)
    builder.setupPost()
    builder.font["head"].created = builder.font["head"].modified = 2082844800
    builder.font.recalcTimestamp = False
    programs = {}
    for name in names:
        pen = T2CharStringPen(600, None)
        if name != ".notdef":
            pen.moveTo((0, 0))
            pen.lineTo((300, 0))
            pen.lineTo((300, 500))
            pen.closePath()
        programs[name] = pen.getCharString()
    builder.setupCFF("XlangCIDFixture-Regular",
                     {"FullName": "Xlang CID Fixture Regular", "FamilyName": "Xlang CID Fixture",
                      "Weight": "Regular", "ROS": ("Adobe", "Identity", 3), "CIDCount": 43},
                     programs, {})
    top = builder.font["CFF "].cff.topDictIndex[0]
    dictionary = FontDict()
    dictionary.Private = top.Private
    top.FDArray = FDArrayIndex()
    top.FDArray.append(dictionary)
    top.FDSelect = FDSelect(format=0)
    top.FDSelect.gidArray = [0, 0]
    top.CharStrings.fdArray = top.FDArray
    top.CharStrings.fdSelect = top.FDSelect
    del top.Private
    builder.save(output)


def windows_font(output):
    family = b"Xlang FNT Fixture\0"
    glyph_table_offset = 148
    bitmap_offset = glyph_table_offset + 6
    bitmap = bytes.fromhex("182442427E424242")
    family_offset = bitmap_offset + len(bitmap)
    header = struct.pack(
        "<HI60s7H3BHBHHBHH4BH4IBI3HI16s",
        0x300, family_offset + len(family), b"Xlang synthetic font",
        0, 8, 72, 72, 7, 1, 0,
        1, 0, 0, 400, 0, 8, 8, 0x31, 8, 8,
        65, 65, 0, 0, 1, 0, family_offset, 0, bitmap_offset, 0,
        0x10, 1, 8, 2, 0, bytes(16),
    )
    assert len(header) == glyph_table_offset
    output.write_bytes(header + struct.pack("<HI", 8, bitmap_offset) + bitmap + family)


def bdf_font(output):
    output.write_bytes(b"""STARTFONT 2.1
FONT -xlang-metadata-medium-r-normal--8-80-72-72-c-80-iso10646-1
SIZE 8 72 72
FONTBOUNDINGBOX 8 8 0 0
STARTPROPERTIES 8
FONT_ASCENT 8
FONT_DESCENT 0
CHARSET_REGISTRY "ISO10646"
CHARSET_ENCODING "1"
DEFAULT_CHAR 65
RESOLUTION_X 72
UNDERLINE_POSITION -3
NOTICE "Xlang BDF Fixture"
ENDPROPERTIES
CHARS 1
STARTCHAR A
ENCODING 65
SWIDTH 1000 0
DWIDTH 8 0
BBX 8 8 0 0
BITMAP
18
24
42
42
7E
42
42
42
ENDCHAR
ENDFONT
""")


def truetype_font(source, output):
    with TTFont(source, recalcTimestamp=False) as font:
        font["head"].created = font["head"].modified = 2082844800
        gasp = newTable("gasp")
        gasp.version = 1
        gasp.gaspRange = {8: 0x01, 18: 0x0A, 0xFFFF: 0x0F}
        font["gasp"] = gasp
        font["OS/2"].fsType = 0x0104
        font.save(output)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output_dir", type=Path)
    parser.add_argument("--source", type=Path,
                        default=Path(__file__).with_name("fixtures") / "sfnt_fixture.ttf")
    args = parser.parse_args()
    args.output_dir.mkdir(parents=True, exist_ok=True)
    cid_font(args.output_dir / "metadata_cid.otf")
    windows_font(args.output_dir / "metadata_win.fnt")
    bdf_font(args.output_dir / "metadata_bitmap.bdf")
    truetype_font(args.source, args.output_dir / "metadata_tt.ttf")


if __name__ == "__main__":
    main()
