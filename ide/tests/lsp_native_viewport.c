#include "xui.h"
#include "xui_test_proxy.h"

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
static xui_draw_text_proc baseDraw;
static char painted[HINT_CAPACITY][LABEL_CAPACITY];
static int paintedCount;

static int collectLabel(xui_proxy proxy, xui_draw_context draw,
    const xui_text_item_t* item, xui_rect_t box, uint32_t color, uint32_t flags)
{
    if (item && item->sText && item->iTextSize >= 2 && !memcmp(item->sText, ": ", 2)) {
        if (paintedCount >= HINT_CAPACITY || item->iTextSize >= LABEL_CAPACITY) return XUI_ERROR_LIMIT_EXCEEDED;
        memcpy(painted[paintedCount], item->sText, (size_t)item->iTextSize);
        painted[paintedCount++][item->iTextSize] = '\0';
    }
    return baseDraw(proxy, draw, item, box, color, flags);
}

static int paint(xui_context context, xui_widget editor)
{
    paintedCount = 0;
    int status = xuiWidgetInvalidate(editor, XUI_WIDGET_DIRTY_RENDER | XUI_WIDGET_DIRTY_CACHE);
    return status == XUI_OK ? xuiRenderPrepare(context) : status;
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
    CHECK(OK(xuiCodeEditApplyInlayHints(editor, version, hints, count)));
    CHECK(OK(paint(context, editor)) && paintedCount == count);
    for (int i = 0; i < count; ++i) CHECK(!strcmp(painted[i], hints[i].sLabel));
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

    xui_test_proxy_state_t proxy;
    xuiTestProxyInit(&proxy);
#if defined(XIDE_TEST_NATIVE_INLAY)
    baseDraw = proxy.tProxy.drawText;
    if (batches != NULL) proxy.tProxy.drawText = collectLabel;
#endif
    xui_context context = NULL;
    xui_widget root = NULL, editor = NULL;
    xui_font font = NULL;
    CHECK(OK(xuiCreate(&context)) && OK(xuiSetProxy(context, &proxy.tProxy)));
    CHECK(OK(xuiInputViewport(context, 640, 480)));
    CHECK(OK(proxy.tProxy.fontLoadFile(&proxy.tProxy, &font, "Viewport.ttf", 16, 0)));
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
        CHECK(OK(paint(context, editor)) && paintedCount == 0);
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

    xuiDestroy(context);
    proxy.tProxy.fontDestroy(&proxy.tProxy, font);
    return 0;
}
