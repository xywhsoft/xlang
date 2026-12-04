#include "freetype_sfnt_abi.h"

#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>

_Static_assert(sizeof(FT_Sfnt_Tag) == sizeof(FT_UInt), "SFNT parsed enum ABI");

#define SAME_FIELD(Member) assert(!memcmp(&actual.Member, &expected->Member, sizeof(actual.Member)))

static void same_payload(const void *actual, size_t count, const FT_Byte *expected, FT_ULong length)
{
    assert(count == length);
    if (length) assert(actual && expected && !memcmp(actual, expected, count));
    else assert(!actual);
}

static void compare_names(FT_Face face, int has_tags)
{
    FT_UInt count = FT_Get_Sfnt_Name_Count(face);
    for (FT_UInt index = 0; index < count; ++index) {
        FT_SfntName expected;
        xl_ft_sfnt_name_ids actual;
        void *bytes = NULL;
        size_t length = 0;
        assert(FT_Get_Sfnt_Name(face, index, &expected) == 0);
        assert(xl_ft_sfnt_name(face, index, &actual, &bytes, &length) == 0);
        assert(actual.platform_id == expected.platform_id && actual.encoding_id == expected.encoding_id);
        assert(actual.language_id == expected.language_id && actual.name_id == expected.name_id);
        same_payload(bytes, length, expected.string, expected.string_len);
        xl_ft_free(bytes);
    }
    xl_ft_sfnt_name_ids no_name;
    void *bytes = NULL;
    size_t length = 0;
    FT_SfntName missing;
    assert(xl_ft_sfnt_name(face, count, &no_name, &bytes, &length) == FT_Get_Sfnt_Name(face, count, &missing));
    assert(!bytes && !length);
    for (FT_UInt id = 0x8000; id <= 0x8002; ++id) {
        FT_SfntLangTag expected;
        FT_Error status = FT_Get_Sfnt_LangTag(face, id, &expected);
        assert(xl_ft_sfnt_lang_tag(face, id, &bytes, &length) == status);
        if (status) assert(!bytes && !length);
        else {
            same_payload(bytes, length, expected.string, expected.string_len);
            xl_ft_free(bytes);
        }
        if (has_tags && id == 0x8001) assert(status == 0);
    }
}

static void compare_head(FT_Face face)
{
    const TT_Header *expected = FT_Get_Sfnt_Table(face, FT_SFNT_HEAD);
    TT_Header actual;
    assert(xl_ft_sfnt_head(face, &actual) == (expected != NULL));
    if (!expected) return;
    SAME_FIELD(Table_Version);
    SAME_FIELD(Font_Revision);
    SAME_FIELD(CheckSum_Adjust);
    SAME_FIELD(Magic_Number);
    SAME_FIELD(Flags);
    SAME_FIELD(Units_Per_EM);
    SAME_FIELD(Created);
    SAME_FIELD(Modified);
    SAME_FIELD(xMin);
    SAME_FIELD(yMin);
    SAME_FIELD(xMax);
    SAME_FIELD(yMax);
    SAME_FIELD(Mac_Style);
    SAME_FIELD(Lowest_Rec_PPEM);
    SAME_FIELD(Font_Direction);
    SAME_FIELD(Index_To_Loc_Format);
    SAME_FIELD(Glyph_Data_Format);
}

static void compare_maxp(FT_Face face)
{
    const TT_MaxProfile *expected = FT_Get_Sfnt_Table(face, FT_SFNT_MAXP);
    TT_MaxProfile actual;
    assert(xl_ft_sfnt_maxp(face, &actual) == (expected != NULL));
    if (!expected) return;
    SAME_FIELD(version);
    SAME_FIELD(numGlyphs);
    SAME_FIELD(maxPoints);
    SAME_FIELD(maxContours);
    SAME_FIELD(maxCompositePoints);
    SAME_FIELD(maxCompositeContours);
    SAME_FIELD(maxZones);
    SAME_FIELD(maxTwilightPoints);
    SAME_FIELD(maxStorage);
    SAME_FIELD(maxFunctionDefs);
    SAME_FIELD(maxInstructionDefs);
    SAME_FIELD(maxStackElements);
    SAME_FIELD(maxSizeOfInstructions);
    SAME_FIELD(maxComponentElements);
    SAME_FIELD(maxComponentDepth);
}

static void compare_os2(FT_Face face)
{
    const TT_OS2 *expected = FT_Get_Sfnt_Table(face, FT_SFNT_OS2);
    TT_OS2 actual;
    assert(xl_ft_sfnt_os2(face, &actual) == (expected != NULL));
    if (!expected) return;
    SAME_FIELD(version);
    SAME_FIELD(xAvgCharWidth);
    SAME_FIELD(usWeightClass);
    SAME_FIELD(usWidthClass);
    SAME_FIELD(fsType);
    SAME_FIELD(ySubscriptXSize);
    SAME_FIELD(ySubscriptYSize);
    SAME_FIELD(ySubscriptXOffset);
    SAME_FIELD(ySubscriptYOffset);
    SAME_FIELD(ySuperscriptXSize);
    SAME_FIELD(ySuperscriptYSize);
    SAME_FIELD(ySuperscriptXOffset);
    SAME_FIELD(ySuperscriptYOffset);
    SAME_FIELD(yStrikeoutSize);
    SAME_FIELD(yStrikeoutPosition);
    SAME_FIELD(sFamilyClass);
    SAME_FIELD(panose);
    SAME_FIELD(ulUnicodeRange1);
    SAME_FIELD(ulUnicodeRange2);
    SAME_FIELD(ulUnicodeRange3);
    SAME_FIELD(ulUnicodeRange4);
    SAME_FIELD(achVendID);
    SAME_FIELD(fsSelection);
    SAME_FIELD(usFirstCharIndex);
    SAME_FIELD(usLastCharIndex);
    SAME_FIELD(sTypoAscender);
    SAME_FIELD(sTypoDescender);
    SAME_FIELD(sTypoLineGap);
    SAME_FIELD(usWinAscent);
    SAME_FIELD(usWinDescent);
    SAME_FIELD(ulCodePageRange1);
    SAME_FIELD(ulCodePageRange2);
    SAME_FIELD(sxHeight);
    SAME_FIELD(sCapHeight);
    SAME_FIELD(usDefaultChar);
    SAME_FIELD(usBreakChar);
    SAME_FIELD(usMaxContext);
    SAME_FIELD(usLowerOpticalPointSize);
    SAME_FIELD(usUpperOpticalPointSize);
}

static void compare_horizontal(FT_Face face)
{
    const TT_HoriHeader *expected = FT_Get_Sfnt_Table(face, FT_SFNT_HHEA);
    xl_ft_sfnt_hhea actual;
    assert(xl_ft_sfnt_horizontal(face, &actual) == (expected != NULL));
    if (!expected) return;
    SAME_FIELD(Version);
    SAME_FIELD(Ascender);
    SAME_FIELD(Descender);
    SAME_FIELD(Line_Gap);
    SAME_FIELD(advance_Width_Max);
    SAME_FIELD(min_Left_Side_Bearing);
    SAME_FIELD(min_Right_Side_Bearing);
    SAME_FIELD(xMax_Extent);
    SAME_FIELD(caret_Slope_Rise);
    SAME_FIELD(caret_Slope_Run);
    SAME_FIELD(caret_Offset);
    SAME_FIELD(Reserved);
    SAME_FIELD(metric_Data_Format);
    SAME_FIELD(number_Of_HMetrics);
    assert(actual.has_long_metrics == (expected->long_metrics != NULL));
    assert(actual.has_short_metrics == (expected->short_metrics != NULL));
}

static void compare_vertical(FT_Face face)
{
    const TT_VertHeader *expected = FT_Get_Sfnt_Table(face, FT_SFNT_VHEA);
    xl_ft_sfnt_vhea actual;
    assert(xl_ft_sfnt_vertical(face, &actual) == (expected != NULL));
    if (!expected) return;
    SAME_FIELD(Version);
    SAME_FIELD(Ascender);
    SAME_FIELD(Descender);
    SAME_FIELD(Line_Gap);
    SAME_FIELD(advance_Height_Max);
    SAME_FIELD(min_Top_Side_Bearing);
    SAME_FIELD(min_Bottom_Side_Bearing);
    SAME_FIELD(yMax_Extent);
    SAME_FIELD(caret_Slope_Rise);
    SAME_FIELD(caret_Slope_Run);
    SAME_FIELD(caret_Offset);
    SAME_FIELD(Reserved);
    SAME_FIELD(metric_Data_Format);
    SAME_FIELD(number_Of_VMetrics);
    assert(actual.has_long_metrics == (expected->long_metrics != NULL));
    assert(actual.has_short_metrics == (expected->short_metrics != NULL));
}

static void compare_post(FT_Face face)
{
    const TT_Postscript *expected = FT_Get_Sfnt_Table(face, FT_SFNT_POST);
    TT_Postscript actual;
    assert(xl_ft_sfnt_post(face, &actual) == (expected != NULL));
    if (!expected) return;
    SAME_FIELD(FormatType);
    SAME_FIELD(italicAngle);
    SAME_FIELD(underlinePosition);
    SAME_FIELD(underlineThickness);
    SAME_FIELD(isFixedPitch);
    SAME_FIELD(minMemType42);
    SAME_FIELD(maxMemType42);
    SAME_FIELD(minMemType1);
    SAME_FIELD(maxMemType1);
}

static void compare_pclt(FT_Face face)
{
    const TT_PCLT *expected = FT_Get_Sfnt_Table(face, FT_SFNT_PCLT);
    TT_PCLT actual;
    assert(xl_ft_sfnt_pclt(face, &actual) == (expected != NULL));
    if (!expected) return;
    SAME_FIELD(Version);
    SAME_FIELD(FontNumber);
    SAME_FIELD(Pitch);
    SAME_FIELD(xHeight);
    SAME_FIELD(Style);
    SAME_FIELD(TypeFamily);
    SAME_FIELD(CapHeight);
    SAME_FIELD(SymbolSet);
    SAME_FIELD(TypeFace);
    SAME_FIELD(CharacterComplement);
    SAME_FIELD(FileName);
    SAME_FIELD(StrokeWeight);
    SAME_FIELD(WidthType);
    SAME_FIELD(SerifStyle);
    SAME_FIELD(Reserved);
}

#undef SAME_FIELD

static void compare_raw(FT_Face face, FT_ULong tag)
{
    FT_ULong native_size = 0, size = 0;
    FT_Error status = FT_Load_Sfnt_Table(face, tag, 0, NULL, &native_size);
    assert(xl_ft_sfnt_table_size(face, tag, &size) == status);
    void *bytes = NULL;
    size_t length = 0;
    assert(xl_ft_sfnt_load(face, tag, 0, 0, 1, &bytes, &length) == status);
    if (status || !size) {
        assert(!bytes && !length);
        return;
    }
    assert(size == native_size);
    unsigned char *expected = malloc(size);
    assert(expected && FT_Load_Sfnt_Table(face, tag, 0, expected, &native_size) == 0);
    same_payload(bytes, length, expected, native_size);
    xl_ft_free(bytes);

    const FT_Long from = (FT_Long)(size / 2);
    const FT_ULong remainder = size - (FT_ULong)from;
    assert(xl_ft_sfnt_load(face, tag, from, 0, 1, &bytes, &length) == 0);
    same_payload(bytes, length, expected + from, remainder);
    xl_ft_free(bytes);
    FT_ULong count = remainder > 8 ? 8 : remainder;
    assert(xl_ft_sfnt_load(face, tag, from, count, 0, &bytes, &length) == 0);
    same_payload(bytes, length, expected + from, count);
    xl_ft_free(bytes);
    char target[17];
    memset(target, 0x5a, sizeof(target));
    assert(xl_ft_sfnt_read_into(face, tag, from, target, sizeof(target), count) == 0);
    assert(!memcmp(target, expected + from, count));
    for (size_t i = count; i < sizeof(target); ++i) assert(target[i] == 0x5a);
    assert(xl_ft_sfnt_read_into(face, tag, from, target, 0, count) == FT_Err_Invalid_Argument);
    assert(xl_ft_sfnt_load(face, tag, (FT_Long)size, 1, 0, &bytes, &length) == FT_Err_Invalid_Argument);
    assert(!bytes && !length);
    assert(xl_ft_sfnt_load(face, tag, (FT_Long)size, 0, 1, &bytes, &length) == 0);
    assert(!bytes && !length);
    assert(xl_ft_sfnt_load(face, tag, -1, 1, 0, &bytes, &length) == FT_Err_Invalid_Argument);
    assert(!bytes && !length);
    free(expected);
}

static void compare_tables(FT_Face face)
{
    FT_ULong expected_count = 0, count = 0;
    FT_Error status = FT_Sfnt_Table_Info(face, 0, NULL, &expected_count);
    assert(xl_ft_sfnt_table_count(face, &count) == status);
    if (!status) assert(count == expected_count);
    for (FT_UInt i = 0; i < count; ++i) {
        FT_ULong expected_tag, expected_size;
        xl_ft_sfnt_table_info info;
        assert(FT_Sfnt_Table_Info(face, i, &expected_tag, &expected_size) == 0);
        assert(xl_ft_sfnt_table_record(face, i, &info) == 0);
        assert(info.tag == expected_tag && info.length == expected_size);
    }
    xl_ft_sfnt_table_info none;
    FT_ULong tag, length;
    assert(xl_ft_sfnt_table_record(face, (FT_UInt)count, &none) ==
           FT_Sfnt_Table_Info(face, (FT_UInt)count, &tag, &length));
    for (FT_UInt kind = 0; kind < FT_SFNT_MAX; ++kind)
        assert(xl_ft_sfnt_has_table(face, kind) == (FT_Get_Sfnt_Table(face, (FT_Sfnt_Tag)kind) != NULL));
    assert(!xl_ft_sfnt_has_table(face, FT_SFNT_MAX));
    compare_head(face);
    compare_maxp(face);
    compare_os2(face);
    compare_horizontal(face);
    compare_vertical(face);
    compare_post(face);
    compare_pclt(face);

    assert(xl_ft_sfnt_tag('h', 'e', 'a', 'd') == TTAG_head);
    const FT_ULong tags[] = {0, 1, TTAG_head, TTAG_name, TTAG_vhea, TTAG_PCLT, FT_MAKE_TAG('z', 'z', 'z', 'z')};
    for (size_t i = 0; i < sizeof(tags) / sizeof(tags[0]); ++i) compare_raw(face, tags[i]);
}

int main(int argc, char **argv)
{
    assert(argc == 4);
    FT_Library library;
    assert(FT_Init_FreeType(&library) == 0);
    for (int i = 1; i < argc; ++i) {
        for (FT_Long index = 0; index < (i == 2 ? 2 : 1); ++index) {
            FT_Face face;
            assert(FT_New_Face(library, argv[i], index, &face) == 0);
            compare_names(face, i != 3);
            compare_tables(face);
            FT_Done_Face(face);
        }
    }
    assert(FT_Done_FreeType(library) == 0);
    puts("FreeType native SFNT parity ok");
    return 0;
}
