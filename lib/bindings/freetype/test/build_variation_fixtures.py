"""Build the synthetic variation fonts with fonttools==4.63.0."""

import argparse
from pathlib import Path
from textwrap import dedent

from fontTools.misc import eexec
from fontTools.misc.psCharStrings import T1CharString
from fontTools.ttLib import TTFont
from fontTools.ttLib.tables._f_v_a_r import Axis, NamedInstance
from fontTools.ttLib.tables.otTables import VarRegionAxis


def variable_font(source, path):
    with TTFont(source, recalcTimestamp=False) as font:
        names = font["name"]
        # Decode the original one-axis glyph variation table before adding an axis.
        font["gvar"].ensureDecompiled()
        width = Axis()
        width.axisTag = "wdth"
        width.minValue, width.defaultValue, width.maxValue = 75, 100, 125
        width.flags = 1
        width.axisNameID = names.addName("Width")
        font["fvar"].axes.append(width)
        regions = font["COLR"].table.VarStore.VarRegionList
        regions.RegionAxisCount = 2
        for region in regions.Region:
            neutral = VarRegionAxis()
            neutral.StartCoord = neutral.PeakCoord = neutral.EndCoord = 0.0
            region.VarRegionAxis.append(neutral)

        for label, ps_name, weight, size in (
            ("Bold Wide", "XlangTestColor-BoldWide", 900, 125),
            ("Medium", None, 520, 100),
        ):
            instance = NamedInstance()
            instance.subfamilyNameID = names.addName(label)
            instance.postscriptNameID = names.addName(ps_name) if ps_name else 0xFFFF
            instance.coordinates = {"wght": weight, "wdth": size}
            font["fvar"].instances.append(instance)
        font.save(path)


def charstring(name, program):
    char = T1CharString(program=program)
    char.compile()
    return f"/{name} {len(char.bytecode)} RD ".encode("ascii") + char.bytecode + b" ND\n"


def multiple_master_font(path):
    header = dedent("""\
        %!PS-AdobeFont-1.0: XlangTestMM-Regular 1.0
        14 dict begin
        /FontName /XlangTestMM-Regular def
        /FontType 1 def
        /PaintType 0 def
        /FontMatrix [0.001 0 0 0.001 0 0] readonly def
        /FontBBox [0 0 600 700] readonly def
        /FontInfo 4 dict dup begin
        /FamilyName (Xlang Test MM) def
        /FullName (Xlang Test MM Regular) def
        /Weight (Regular) def
        end readonly def
        /Encoding StandardEncoding def
        /BlendAxisTypes [/Weight] def
        /BlendDesignPositions [[0] [1]] def
        /BlendDesignMap [[[100 0] [900 1]]] def
        /WeightVector [0.75 0.25] def
        currentdict end
        currentfile eexec
        """).encode("ascii")
    private = dedent("""\
        dup /Private 8 dict dup begin
        /RD {string currentfile exch readstring pop} executeonly def
        /ND {noaccess def} executeonly def
        /NP {noaccess put} executeonly def
        /lenIV -1 def
        /Subrs 0 array def
        2 index /CharStrings 2 dict dup begin
        """).encode("ascii")
    private += charstring(".notdef", [0, 500, "hsbw", "endchar"])
    private += charstring("A", [0, 500, "hsbw", 0, 0, "rmoveto",
                                320, 0, "rlineto", 0, 600, "rlineto",
                                -320, 0, "rlineto", "closepath", "endchar"])
    private += b"end end readonly put put\ndup /FontName get exch definefont pop\nmark currentfile closefile\n"
    encrypted, _ = eexec.encrypt(b"\x00\x00\x00\x00" + private, 55665)
    hexdata = encrypted.hex().upper().encode("ascii")
    body = b"\n".join(hexdata[i:i + 64] for i in range(0, len(hexdata), 64))
    path.write_bytes(header + body + b"\n" + (b"0" * 64 + b"\n") * 8 + b"cleartomark\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output_dir", type=Path)
    parser.add_argument("--color-font", type=Path,
                        default=Path(__file__).with_name("fixtures") / "color_fixture.ttf")
    args = parser.parse_args()
    args.output_dir.mkdir(parents=True, exist_ok=True)
    variable_font(args.color_font, args.output_dir / "variation_fixture.ttf")
    multiple_master_font(args.output_dir / "master_fixture.pfa")
