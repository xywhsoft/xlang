"""Build the synthetic OpenType SVG fixture with fonttools==4.63.0."""

import argparse
from pathlib import Path

from fontTools.ttLib import TTFont, newTable
from fontTools.ttLib.tables.S_V_G_ import SVGDocument


def build(source, output):
    rect = '<path fill="#137cbd" d="M0 0H2V2H0Z"/>'
    xml = '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 2 2">' + rect * 8 + '</svg>'
    with TTFont(source, recalcTimestamp=False) as font:
        glyph = font.getGlyphID(font.getBestCmap()[65])
        table = newTable("SVG ")
        table.docList = [SVGDocument(xml, glyph, glyph, True)]
        font["SVG "] = table
        font.save(output)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("--source", type=Path,
                        default=Path(__file__).with_name("fixtures") / "sfnt_fixture.ttf")
    args = parser.parse_args()
    build(args.source, args.output)
