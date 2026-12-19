#include "xui.h"
#include "xge.h"
#include <stdlib.h>

#include <stdio.h>
#include <string.h>

#if defined(XIDE_TEST_NATIVE_INLAY)
#include "editor/lsp_coordinates.h"
#endif

#define CHECK(expression) do { \
    if (!(expression)) { \
        fprintf(stderr, "viewport fixture line %d: %s\n", __LINE__, #expression); \
        return 1; \
    } \
} while (0)
#define OK(expression) ((expression) == XUI_OK)

static int capture(xui_widget editor, const char* scene)
{
    xui_code_range_t ranges[64];
    uint32_t version = 0;
    int count = 0;
    CHECK(OK(xuiCodeEditGetVisibleLineRanges(editor, ranges, 64, &count, &version)));
    CHECK(count > 0 && count <= 64);
    printf("{\"scene\":\"%s\",\"version\":%u,\"ranges\":[", scene, (unsigned)version);
    for (int i = 0; i < count; ++i)
        printf("%s[%d,%d]", i ? "," : "", ranges[i].iStart, ranges[i].iEnd);
    puts("]}");
    return 0;
}

#if defined(XIDE_TEST_NATIVE_INLAY)
enum { HINT_CAPACITY = 64, LABEL_CAPACITY = 128 };
static xui_surface target;
typedef unsigned char frame[480][640][4];
static frame baseline, actual;

static int paint(xui_context context, xui_widget editor, frame pixels)
{
    xui_rect_i_t full = {0,0,640,480};
    CHECK(OK(xuiLayout(context)));
    CHECK(OK(xuiWidgetInvalidate(editor, XUI_WIDGET_DIRTY_RENDER | XUI_WIDGET_DIRTY_CACHE)));
    CHECK(OK(xuiSurfaceClear(target, 0)) && OK(xuiRender(context, target, &full, 1)));
    CHECK(OK(xuiSurfaceReadRGBA(target, pixels, 640 * 4)));
    return 0;
}

static int applyAndPaint(xui_context context, xui_widget editor, FILE* batches, const char* scene)
{
    if (batches == NULL) return capture(editor, scene);
    unsigned version;
    int count;
    char header[LABEL_CAPACITY];
    CHECK(fgets(header, sizeof(header), batches) != NULL);
    CHECK(sscanf(header, "%u %d", &version, &count) == 2 && count > 0 && count <= HINT_CAPACITY);
    xui_code_document document = xuiCodeEditGetDocument(editor);
    CHECK(version == xuiCodeDocumentGetVersion(document));
    char labels[HINT_CAPACITY][LABEL_CAPACITY];
    xui_code_inlay_hint_t hints[HINT_CAPACITY];
    for (int i = 0; i < count; ++i) {
        CHECK(fgets(labels[i], sizeof(labels[i]), batches) != NULL);
        int row, column, prefix = 0, offset;
        CHECK(sscanf(labels[i], "%d %d%n", &row, &column, &prefix) == 2);
        CHECK(labels[i][prefix] == '\t' && labels[i][prefix + 1] != '\0');
        char* newline = strchr(labels[i] + prefix + 1, '\n');
        CHECK(newline != NULL);
        *newline = '\0';
        CHECK(xideCodeDocumentLspToOffset(document, row, column, &offset));
        hints[i] = (xui_code_inlay_hint_t){sizeof(hints[i]), offset, labels[i] + prefix + 1};
    }
    /* Prove that each server label contributes pixels. Substitute one label
     * at a time, keeping document version, fold state and viewport fixed. */
    CHECK(OK(xuiCodeEditApplyInlayHints(editor, version, hints, count)));
    CHECK(!paint(context, editor, actual));
    CHECK(!paint(context, editor, baseline));
    for (int i = 0; i < count; ++i) {
        const char* saved = hints[i].sLabel;
        hints[i].sLabel = ": WWWW";
        CHECK(OK(xuiCodeEditApplyInlayHints(editor, version, hints, count)));
        CHECK(!paint(context, editor, actual));
        if (!memcmp(actual, baseline, sizeof(actual))) {
            fprintf(stderr,"hint %d (%s) has no visible pixels in %s\n",i,saved,scene);
            return 1;
        }
        hints[i].sLabel = saved;
    }
    CHECK(OK(xuiCodeEditApplyInlayHints(editor, version, hints, count)));
    CHECK(!paint(context, editor, actual) && !memcmp(actual, baseline, sizeof(actual)));
    printf("{\"scene\":\"%s\",\"version\":%u,\"painted\":%d}\n", scene, version, count);
    return 0;
}
#endif

int main(int argc, char** argv)
{
#if defined(XIDE_TEST_NATIVE_INLAY)
    CHECK(argc == 2 || argc == 3);
    FILE* batches = argc == 3 ? fopen(argv[2], "rb") : NULL;
    CHECK(argc == 2 || batches != NULL);
#else
    CHECK(argc == 2);
#endif
    FILE* input = fopen(argv[1], "rb");
    CHECK(input != NULL);
    char source[4096];
    size_t size = fread(source, 1, sizeof(source) - 1, input);
    int complete = feof(input) && !ferror(input);
    fclose(input);
    CHECK(complete && size > 0);
    source[size] = '\0';

    xge_desc_t app = {.iWidth=640,.iHeight=480,.iRunMode=XGE_RUN_MANUAL,.iFlags=XGE_INIT_OFFSCREEN};
    xge_graphics_context graphics = NULL;
    CHECK(xgeInit(&app)==XGE_OK);
    CHECK(xgeGraphicsContextCreateOffscreenOwned(&graphics,640,480,NULL)==XGE_OK);
    CHECK(xgeBegin()==XGE_OK);
    xui_context context = NULL;
    xui_widget root = NULL, editor = NULL;
    xui_font font = NULL;
    CHECK(OK(xuiCreate(&context)));
    CHECK(OK(xuiInputViewport(context, 640, 480)));
    CHECK(OK(xuiContextXgeLoadFont(context, &font, getenv("XIDE_VIEWPORT_FONT"), 16, XUI_FONT_FORMAT_TTF)));
#if defined(XIDE_TEST_NATIVE_INLAY)
    xui_surface_desc_t spec = {.iWidth=640,.iHeight=480,.iFlags=XUI_SURFACE_USAGE_TARGET};
    CHECK(OK(xuiSurfaceCreate(context, &target, &spec)));
#endif
    CHECK(OK(xuiWidgetCreate(context, &root)) && OK(xuiSetRootWidget(context, root)));
    CHECK(OK(xuiWidgetSetLayoutType(root, XUI_LAYOUT_MANUAL)));
    xui_code_edit_desc_t desc = {.iSize = sizeof(desc), .pFont = font, .sText = source};
    CHECK(OK(xuiCodeEditCreate(context, &editor, &desc)) && OK(xuiWidgetAddChild(root, editor)));
    CHECK(OK(xuiWidgetSetRect(editor, (xui_rect_t){23, 39, 240, 136})) && OK(xuiLayout(context)));
#if defined(XIDE_TEST_NATIVE_INLAY)
#define SCENE(name) applyAndPaint(context, editor, batches, name)
#else
#define SCENE(name) capture(editor, name)
#endif
    CHECK(SCENE("top") == 0);

    xui_code_fold_range_t fold = {.iSize = sizeof(fold), .iStartLine = 1, .iEndLine = 10,
                                .iFlags = XUI_CODE_FOLD_HEADER | XUI_CODE_FOLD_COLLAPSED};
    xui_code_fold_state folds = xuiCodeEditGetFoldState(editor);
    CHECK(OK(xuiCodeFoldStateSetRanges(folds, &fold, 1)));
    CHECK(SCENE("folded") == 0);
    xui_code_document document = xuiCodeEditGetDocument(editor);
    int end = xuiCodeDocumentGetLength(document);
    CHECK(OK(xuiEditSetSelection(editor, end, end)) && OK(xuiCodeEditEnsureCaretVisible(editor)));
    CHECK(SCENE("bottom") == 0);
    CHECK(!strcmp(xuiCodeEditGetText(editor), source));

    int firstEnd = 0;
    const char replacement[] = "\"new\"";
    CHECK(OK(xuiCodeDocumentGetLineRange(document, 0, NULL, &firstEnd)));
    CHECK(firstEnd > 0 && source[firstEnd - 1] == '0');
    CHECK(OK(xuiCodeDocumentReplace(document, firstEnd - 1, firstEnd, replacement)));
    const char* edited = xuiCodeEditGetText(editor);
    CHECK(edited && !memcmp(edited, source, (size_t)firstEnd - 1));
    CHECK(!memcmp(edited + firstEnd - 1, replacement, sizeof(replacement) - 1));
    CHECK(!strcmp(edited + firstEnd + sizeof(replacement) - 2, source + firstEnd));
    CHECK(OK(xuiCodeFoldStateSetRanges(folds, NULL, 0)));
    CHECK(OK(xuiCodeEditSetScroll(editor, 0.0f, 0.0f)));
#if defined(XIDE_TEST_NATIVE_INLAY)
    if (batches != NULL) {
        xui_code_inlay_hint_t stale = {sizeof(stale), 0, ": stale"};
        uint32_t version = xuiCodeDocumentGetVersion(document);
        CHECK(xuiCodeEditApplyInlayHints(editor, version - 1, &stale, 1) == XUI_ERROR_INVALID_STATE);
        CHECK(!paint(context, editor, baseline));
        CHECK(OK(xuiCodeEditApplyInlayHints(editor, version, NULL, 0)));
        CHECK(!paint(context, editor, actual) && !memcmp(actual, baseline, sizeof(actual)));
    }
#endif
    CHECK(SCENE("edited") == 0);
#undef SCENE
#if defined(XIDE_TEST_NATIVE_INLAY)
    if (batches != NULL) {
        CHECK(fgetc(batches) == EOF && !ferror(batches));
        fclose(batches);
    }
#endif

#if defined(XIDE_TEST_NATIVE_INLAY)
    CHECK(OK(xuiSurfaceReleaseChecked(target)));
#endif
    CHECK(OK(xuiDestroyChecked(context)));
    CHECK(OK(xuiFontReleaseChecked(font)));
    CHECK(xgeEnd()==XGE_OK && xgeGraphicsContextReleaseChecked(graphics)==XGE_OK);
    CHECK(xgeUnitChecked()==XGE_OK);
    return 0;
}
