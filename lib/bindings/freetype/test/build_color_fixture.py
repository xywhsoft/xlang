"""Build the synthetic COLR/CPAL acceptance font with fonttools==4.63.0."""

import argparse
from pathlib import Path

from fontTools.colorLib.builder import ColorPaletteType, buildCOLR, buildCPAL, populateCOLRv0
from fontTools.fontBuilder import FontBuilder
from fontTools.pens.ttGlyphPen import TTGlyphPen
from fontTools.ttLib.tables.otTables import CompositeMode, ExtendMode, PaintFormat
from fontTools.varLib.builder import buildVarData, buildVarRegionList, buildVarStore


GLYPHS = [
    "v0", "layers", "linear", "radial", "sweep", "transform", "translate",
    "scale", "rotate", "skew", "composite", "reference", "solid", "variable",
]


def paint(kind, **fields):
    return {"Format": getattr(PaintFormat, "Paint" + kind), **fields}


def solid(index, alpha=1.0):
    return paint("Solid", PaletteIndex=index, Alpha=alpha)


def glyph(fill):
    return paint("Glyph", Glyph="shape", Paint=fill)


def line(extend):
    return {
        "Extend": extend,
        "ColorStop": [
            {"StopOffset": 0.0, "PaletteIndex": 0, "Alpha": 1.0},
            {"StopOffset": 0.5, "PaletteIndex": 0xFFFF, "Alpha": 0.5},
            {"StopOffset": 1.0, "PaletteIndex": 1, "Alpha": 0.75},
        ],
    }


def rectangle():
    pen = TTGlyphPen(None)
    pen.moveTo((0, 0))
    pen.lineTo((600, 0))
    pen.lineTo((600, 700))
    pen.lineTo((0, 700))
    pen.closePath()
    return pen.glyph()


def generate(path):
    font = FontBuilder(1000, isTTF=True)
    glyph_order = [".notdef", "shape", *GLYPHS]
    font.setupGlyphOrder(glyph_order)
    font.setupCharacterMap({65 + i: name for i, name in enumerate(GLYPHS)})
    font.setupGlyf({name: rectangle() if name == "shape" else TTGlyphPen(None).glyph()
                    for name in glyph_order})
    font.setupHorizontalMetrics({name: (800, 0) for name in glyph_order})
    font.setupHorizontalHeader(ascent=900, descent=-100)
    font.setupNameTable({
        "familyName": "Xlang Test Color",
        "styleName": "Regular",
        "fullName": "Xlang Test Color Regular",
        "psName": "XlangTestColor-Regular",
        "uniqueFontIdentifier": "Xlang Test Color 1.0",
    })
    font.setupOS2(sTypoAscender=900, sTypoDescender=-100, usWinAscent=900, usWinDescent=100)
    font.setupPost()
    font.setupFvar([("wght", 100, 400, 900, "Weight")], [])
    font.setupGvar({name: [] for name in glyph_order})

    linear = dict(x0=10, y0=20, x1=410, y1=20, x2=10, y2=520)
    variable_line = line(ExtendMode.PAD)
    for i, stop in enumerate(variable_line["ColorStop"]):
        stop["VarIndexBase"] = 6 + 2 * i
    region_list = buildVarRegionList([{"wght": (0, 1, 1)}], ["wght"])
    data = buildVarData([0], [[0]] * 9 + [[4096], [0], [0]], optimize=False)
    paints = {
        "layers": paint("ColrLayers", Layers=[glyph(solid(0, 0.5)), glyph(solid(1))]),
        "linear": paint("LinearGradient", ColorLine=line(ExtendMode.PAD), **linear),
        "radial": paint("RadialGradient", ColorLine=line(ExtendMode.REPEAT),
                        x0=20, y0=30, r0=40, x1=250, y1=260, r1=270),
        "sweep": paint("SweepGradient", ColorLine=line(ExtendMode.REFLECT),
                       centerX=60, centerY=70, startAngle=-45, endAngle=90),
        "transform": paint("Transform", Paint=solid(0), Transform=(1.5, 0.25, -0.5, 1, 25, -30)),
        "translate": paint("Translate", Paint=solid(0), dx=21, dy=-22),
        "scale": paint("ScaleAroundCenter", Paint=solid(0), scaleX=1.25, scaleY=0.5,
                       centerX=30, centerY=-40),
        "rotate": paint("RotateAroundCenter", Paint=solid(0), angle=90, centerX=15, centerY=25),
        "skew": paint("SkewAroundCenter", Paint=solid(0), xSkewAngle=45, ySkewAngle=-22.5,
                      centerX=23, centerY=24),
        "composite": paint("Composite", SourcePaint=solid(1), CompositeMode=CompositeMode.SRC_OVER,
                           BackdropPaint=solid(0, 0.5)),
        "reference": paint("ColrGlyph", Glyph="layers"),
        "solid": solid(1, 0.75),
        "variable": paint("VarLinearGradient", ColorLine=variable_line, VarIndexBase=0, **linear),
    }
    glyph_map = font.font.getReverseGlyphMap()
    font.font["COLR"] = buildCOLR(paints, version=1, glyphMap=glyph_map,
                                 varStore=buildVarStore(region_list, [data]),
                                 clipBoxes={"layers": (-10, -20, 610, 720)})
    populateCOLRv0(font.font["COLR"].table, {"v0": [("shape", 0), ("shape", 0xFFFF)]}, glyph_map)
    font.font["CPAL"] = buildCPAL(
        [[(1, 0, 0, 1), (0, 0, 1, 0.5)], [(0, 1, 0, 1), (1, 1, 0, 1)]],
        paletteTypes=[ColorPaletteType.USABLE_WITH_LIGHT_BACKGROUND, ColorPaletteType.USABLE_WITH_DARK_BACKGROUND],
        paletteLabels=["Warm", "Cool"], paletteEntryLabels=["Primary", None],
        nameTable=font.font["name"],
    )
    font.setupHead(created=2082844800, modified=2082844800)
    font.font.recalcTimestamp = False
    path.parent.mkdir(parents=True, exist_ok=True)
    font.save(path)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("path", type=Path)
    generate(parser.parse_args().path)
