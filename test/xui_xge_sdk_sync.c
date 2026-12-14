/* C counterpart to cases/xui_xge_sdk_sync.xl. Link against the public desktop SDK. */
#include <stdio.h>
#include "xge.h"
#include "xui.h"

#define CHECK(expr) do { if (!(expr)) { fprintf(stderr, "%d: %s\n", __LINE__, #expr); return 1; } } while (0)

static int count(xui_widget widget, void *user)
{
    (void)widget;
    return *(int *)user;
}

static int cell(xui_widget widget, int row, int col, xui_table_view_cell_t *out, void *user)
{
    (void)widget; (void)row; (void)col; (void)user;
    out->sText = "cell";
    return XUI_OK;
}

static int merge(xui_widget widget, int row, int col, int *rows, int *cols, void *user)
{
    (void)widget;
    ++*(int *)user;
    if (row || col) return 0;
    *rows = 2;
    *cols = 1;
    return 1;
}

int main(void)
{
    xui_context ui = NULL;
    xui_widget table = NULL;
    int modelRows = 3, calls = 0, before;
    xui_rect_t vertical, single, rect;
    xui_table_view_column_t columns[] = {{.sTitle="A", .fWidth=100}, {.sTitle="B", .fWidth=100}};
    xui_table_view_merge_span_t spans[] = {{0,1,3,8}, {9,0,1,8}, {0,0,1,8}};
    CHECK(XGE_EVENT_MOUSE_CANCEL == 27 && XUI_LAYOUT_MANUAL_FILL == 8);
    CHECK(XUI_TR_FILE_UP_ONE_LEVEL == 113 && XUI_TR_FILE_REFRESH == 114 && XUI_TR_COUNT == 115);
    CHECK(XUI_TERMINAL_HAS_SCROLL_POSITION == 1);
    CHECK(XUI_TREE_VIEW_HIT_NONE == 0 && XUI_TREE_VIEW_HIT_ROW == 1);
    CHECK(XUI_TREE_VIEW_HIT_EXPANDER == 2 && XUI_TREE_VIEW_HIT_CHECKBOX == 3);
    CHECK(xuiCreate(&ui) == XUI_OK);
    CHECK(xuiTableViewCreate(ui, &table, NULL) == XUI_OK);
    CHECK(xuiTableViewSetColumns(table, columns, 2) == XUI_OK);
    CHECK(xuiTableViewSetAdapter(table, count, cell, &modelRows) == XUI_OK);
    CHECK(xuiTableViewSetMergeProvider(table, merge, &calls) == XUI_OK);
    CHECK(xuiTableViewGetCellContentRect(table, 1, 0, &vertical) == XUI_OK);
    CHECK(vertical.fY == 0 && vertical.fW == 100 && calls > 0);
    CHECK(xuiTableViewSetMergeSpans(table, NULL, 0) == XUI_OK);
    before = calls;
    CHECK(xuiTableViewGetCellContentRect(table, 1, 0, &single) == XUI_OK);
    CHECK(single.fY > 0 && single.fH * 2 == vertical.fH && calls == before);
    CHECK(xuiTableViewSetMergeSpans(table, spans, 3) == XUI_OK);
    CHECK(xuiTableViewGetCellContentRect(table, 0, 1, &rect) == XUI_OK);
    CHECK(rect.fX == 0 && rect.fW == 200 && rect.fH == single.fH);
    spans[2].iColSpan = 0;
    CHECK(xuiTableViewSetMergeSpans(table, spans + 2, 1) < 0);
    CHECK(xuiTableViewGetCellContentRect(table, 0, 1, &rect) == XUI_OK && rect.fW == 200);
    spans[2].iColSpan = 2;
    spans[2].iRowSpan = 8;
    CHECK(xuiTableViewSetMergeSpans(table, spans + 2, 1) == XUI_OK);
    CHECK(xuiTableViewGetCellContentRect(table, 2, 1, &rect) == XUI_OK && rect.fH == single.fH * 3);
    modelRows = 2;
    CHECK(xuiTableViewRefreshAdapter(table) >= 0);
    CHECK(xuiTableViewGetCellContentRect(table, 1, 1, &rect) == XUI_OK);
    CHECK(rect.fH == single.fH * 2 && calls == before);
    CHECK(xuiTableViewClearMergeSpans(table) == XUI_OK);
    CHECK(xuiTableViewGetCellContentRect(table, 1, 0, &rect) == XUI_OK && rect.fY == 0 && calls > before);
    xuiDestroy(ui);
    puts("XUI_XGE_SDK_SYNC_OK");
    return 0;
}
