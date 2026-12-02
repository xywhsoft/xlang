#include "xui.h"
#include "xui_test_proxy.h"

#include <stdio.h>
#include <string.h>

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

int main(int argc, char** argv)
{
    CHECK(argc == 2);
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
    CHECK(capture(editor, "top") == 0);

    xui_code_fold_range_t fold = {.iSize = sizeof(fold), .iStartLine = 1, .iEndLine = 10,
                                .iFlags = XUI_CODE_FOLD_HEADER | XUI_CODE_FOLD_COLLAPSED};
    xui_code_fold_state folds = xuiCodeEditGetFoldState(editor);
    CHECK(OK(xuiCodeFoldStateSetRanges(folds, &fold, 1)));
    CHECK(capture(editor, "folded") == 0);
    xui_code_document document = xuiCodeEditGetDocument(editor);
    int end = xuiCodeDocumentGetLength(document);
    CHECK(OK(xuiEditSetSelection(editor, end, end)) && OK(xuiCodeEditEnsureCaretVisible(editor)));
    CHECK(capture(editor, "bottom") == 0);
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
    CHECK(capture(editor, "edited") == 0);

    xuiDestroy(context);
    proxy.tProxy.fontDestroy(&proxy.tProxy, font);
    return 0;
}
