"""Build the synthetic advance, cmap format 14 and composite fixture."""
import argparse
from pathlib import Path

from fontTools.fontBuilder import FontBuilder
from fontTools.pens.ttGlyphPen import TTGlyphPen
from fontTools.ttLib.tables._c_m_a_p import CmapSubtable


def build(output):
    names = [".notdef", "A", "A.alt", "B", "AB"]
    builder = FontBuilder(1000)
    builder.setupGlyphOrder(names)
    builder.setupCharacterMap({65: "A", 66: "B", 67: "AB"})
    variations = CmapSubtable.newSubtable(14)
    variations.platformID = 0
    variations.platEncID = 5
    variations.language = 0xFF
    variations.cmap = {}
    variations.uvsDict = {
        0xFE0E: [(65, None), (66, "A.alt")],
        0xE0100: [(65, "A.alt"), (67, None)],
    }
    builder.font["cmap"].tables.append(variations)

    glyphs = {}
    for name in names[:-1]:
        pen = TTGlyphPen(None)
        if name != ".notdef":
            pen.moveTo((0, 0))
            pen.lineTo((0, 500))
            pen.lineTo((300, 100 if name == "A.alt" else 500))
            pen.lineTo((300, 0))
            pen.closePath()
        glyphs[name] = pen.glyph()
    pen = TTGlyphPen(glyphs)
    pen.addComponent("A", (1, 0, 0, 1, 0, 0))
    pen.addComponent("B", (0.5, 0, 0, 0.75, 350, -20))
    glyphs["AB"] = pen.glyph()
    builder.setupGlyf(glyphs)
    builder.setupHorizontalMetrics({name: (500 + 100 * i, 0) for i, name in enumerate(names)})
    builder.setupVerticalMetrics({name: (1000 + 50 * i, 50) for i, name in enumerate(names)})
    builder.setupHorizontalHeader(ascent=800, descent=-200)
    builder.setupVerticalHeader(ascent=500, descent=-500)
    builder.setupNameTable({
        "familyName": "Xlang Metrics Fixture",
        "styleName": "Regular",
        "uniqueFontIdentifier": "Xlang Metrics Fixture Regular",
        "fullName": "Xlang Metrics Fixture Regular",
        "psName": "XlangMetricsFixture-Regular",
    })
    builder.setupOS2(sTypoAscender=800, sTypoDescender=-200, usWinAscent=800, usWinDescent=200)
    builder.setupPost()
    builder.font["head"].created = builder.font["head"].modified = 2082844800
    builder.font.recalcTimestamp = False
    builder.save(output)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    build(parser.parse_args().output)
