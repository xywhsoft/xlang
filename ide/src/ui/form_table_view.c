#include "ui/form_table_view.h"
#include "designer/uid/uid_common.h"
#include "designer/uid/uid_dock_layout.h"
#include "ui/form_dock_view.h"
#include "ui/form_asset_view.h"
#include "ui/form_text_view.h"
#include "designer/uid/uid_table_fields.h"
#include "designer/uid/uid_table_edit_xui.h"
#include "designer/uid/uid_layout.h"
#include "designer/uid/uidesign_xui.h"
#include "platform/path.h"
#include "ui/dialog.h"
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { TITLE, TYPE, WIDTH, RESIZE };
enum { ADD, DELETE, UP, DOWN, CANCEL, APPLY, DETAILS, ACTIONS };
enum { TABLE_COLUMNS, TABLE_ROWS, TABLE_MERGES, TABLE_SECTION_COUNT, DOCK_WINDOWS };
enum { COLUMN_KEY, COLUMN_VISIBLE, COLUMN_ALIGN, COLUMN_MINIMUM, COLUMN_MAXIMUM,
       COLUMN_STYLE, COLUMN_BACKGROUND, COLUMN_TEXT, COLUMN_GRID, COLUMN_NULLABLE,
       COLUMN_EDITOR_MIN, COLUMN_EDITOR_MAX, COLUMN_PRECISION, COLUMN_SETTINGS };

struct xide_form_table_view {
    xide_app* app;
    uid_document* model;
    uid_id node;
    uint64_t modelId, revision;
    uid_table_columns columns;
    uid_dock_windows windows;
    uid_dock_window_move dockMoves[UID_MAX_DOCK_WINDOWS];
    int dockMoveCount, lastDockId, dockMoveSource;
    xui_widget dockMoveDialog, dockMoveTarget, dockMoveConfirm, dockMoveCancel;
    xide_form_dock_window_view* dockWindow;
    xide_form_text_view* textView;
    xide_form_asset_view* asset;
    int assetRow,assetColumn;
    char* directory;
    uid_table_rows* rows;
    uid_table_rows* previewRows;
    uid_table_merges* merges;
    uid_table_editor_rules* editors;
    uid_table_styles cellStyles;
    xui_combobox_item_t editorChoices[UID_MAX_TABLE_EDITOR_ITEMS];
    int anchorRow, anchorColumn, dragRow, dragColumn;
    int textRow, textColumn;
    int dock, detailColumn, lastTableId, tableGrid;
    xui_widget window, grid, columnPreview, previewCaption, status, buttons[ACTIONS];
    char widths[UID_MAX_TABLE_COLUMNS][24];
    char detailValues[COLUMN_SETTINGS][24];
};

struct xide_form_table_editor {
    xide_form_table_view* sections[TABLE_SECTION_COUNT];
    xui_widget window, gridHost, tabs[TABLE_SECTION_COUNT], fullText, cancel, apply;
    uid_document* source;
    uid_document* draft;
    uid_id node;
    uint64_t sourceId, revision;
    int active;
};

static const char* const sectionKeys[] = {"columns", "rows", "merges"};
static const char* const sectionTitles[] = {"表格列", "示例数据", "合并单元格"};

static int columnIndex(const uid_table_columns* columns, int id)
{
    for (int i=0;i<columns->count;++i)
        if (columns->items[i].id==id) return i;
    return -1;
}

#define COLUMN_LABEL(id, native, label, name) [id] = label,
static const char* cellTypes[UID_COLUMN_TYPES] = {UID_TABLE_COLUMN_TYPES(COLUMN_LABEL)};
#undef COLUMN_LABEL
#define COLUMN_KIND(id, native, label, name) [id] = XUI_TABLE_CELL_TYPE_##native,
static const int tableCellKinds[UID_COLUMN_TYPES] = {UID_TABLE_COLUMN_TYPES(COLUMN_KIND)};
#undef COLUMN_KIND
static const char* dockRegions[] = {"文档区", "左侧", "右侧", "顶部", "底部"};
static const char* alignments[] = {"左对齐", "居中", "右对齐"};
static const char* emptyValues[] = {"使用默认值","允许","禁止"};
static const xui_table_view_column_t columnHeadings[] = {
    {.sTitle="列名",.fWidth=200}, {.sTitle="类型",.fWidth=100},
    {.sTitle="宽度",.fWidth=80}, {.sTitle="允许调宽",.fWidth=94},
};

static void status(xide_form_table_view* view, const char* text)
{
    (void)xuiLabelSetText(view->status, text);
    xgeRenderRequest();
}

static int refreshColumnPreview(xide_form_table_view* view)
{
    return view->columnPreview ? uidXuiSetTableColumns(view->columnPreview,view->model,view->node,
                                                       &view->columns,0,1) : XUI_OK;
}

static void finishColumnEdit(xide_form_table_view* view)
{
    status(view,refreshColumnPreview(view)==XUI_OK ? "" : "无法更新预览，请核对列宽范围。");
}

static int previewRowCount(xui_widget widget, void* user)
{
    (void)widget;
    const xide_form_table_view* view=user;
    return view->previewRows->count>1 ? 2 : 1;
}

static int previewCell(xui_widget widget, int row, int column, xui_table_view_cell_t* cell, void* user)
{
    const xide_form_table_view* view=user;
    if (row<0 || row>=previewRowCount(widget,user) || column<0 || column>=view->columns.count) return 0;
    const uid_table_column* item=&view->columns.items[column];
    *cell=(xui_table_view_cell_t){.iType=tableCellKinds[item->type],.bReadOnly=1,
        .sText=row<view->previewRows->count ? uidTableRowText(&view->previewRows->items[row],item->id) : ""};
    return 1;
}

static int optionIndex(const char* const* options, int count, const char* text)
{
    for (int i = 0; i < count; ++i)
        if (!strcmp(text, options[i])) return i;
    return -1;
}

static int selectIndex(const xide_form_table_view* view, const char* text)
{
    return optionIndex(view->dock ? dockRegions : cellTypes,
                       view->dock ? UID_DOCK_REGIONS : UID_COLUMN_TYPES,text);
}

static int rowCellKind(int type, int grid)
{
    if ((!grid && type == UID_COLUMN_ENUM) || type == UID_COLUMN_PICKER || type == UID_COLUMN_CUSTOM)
        return XUI_TABLE_CELL_TYPE_TEXT;
    return tableCellKinds[type];
}

static int configureRowEditor(const xide_form_table_view* view,int row,int column,int type,
                              xui_table_grid_editor_config_t* config,xui_combobox_item_t* choices)
{
    if (!view->tableGrid || view->merges || row<0 || row>=view->rows->count ||
        column<0 || column>=view->columns.count) return 0;
    const uid_table_column* item=&view->columns.items[column];
    return uidTableEditorsConfigure(view->editors,&item->editor,view->rows->items[row].id,item->id,
                                     type,config,choices);
}

static int sampleCellKind(const xide_form_table_view* view,int row,int column,int kind)
{
    int type=rowCellKind(kind,view->tableGrid);
    if (type!=XUI_TABLE_CELL_TYPE_ENUM) return type;
    xui_table_grid_editor_config_t config={0};
    xui_combobox_item_t choices[UID_MAX_TABLE_EDITOR_ITEMS];
    if (configureRowEditor(view,row,column,type,&config,choices))
        for (int i=0;i<config.iEnumItemCount;++i)
            if (choices[i].bEnabled) return type;
    return XUI_TABLE_CELL_TYPE_TEXT;
}

static void useFullTextEditor(xui_table_view_cell_t* cell)
{
    if (cell->iType==XUI_TABLE_CELL_TYPE_TEXTAREA ||
        (cell->iType==XUI_TABLE_CELL_TYPE_TEXT && cell->sText &&
         (strlen(cell->sText)>=XUI_TABLE_GRID_VALUE_CAPACITY || strpbrk(cell->sText,"\r\n"))))
        cell->iType=XUI_TABLE_CELL_TYPE_CUSTOM;
}

static unsigned columnEditorFlag(int row)
{
    switch (row) {
    case COLUMN_NULLABLE: return UID_EDIT_NULLABLE;
    case COLUMN_EDITOR_MIN: return UID_EDIT_MIN;
    case COLUMN_EDITOR_MAX: return UID_EDIT_MAX;
    case COLUMN_PRECISION: return UID_EDIT_PRECISION;
    default: return 0;
    }
}

static int readDetail(xide_form_table_view* view, int row, int column, xui_table_view_cell_t* cell)
{
    static const char* const labels[COLUMN_SETTINGS] = {
        "数据键", "显示列", "文字对齐", "最小宽度", "最大宽度（0 为不限）",
        "自定义颜色", "列背景", "列文字", "列网格线", "允许空值",
        "数值最小值", "数值最大值", "小数位数",
    };
    if (row < 0 || row >= COLUMN_SETTINGS || column < 0 || column > 1) return 0;
    if (!column) {
        *cell = (xui_table_view_cell_t){.sText=labels[row],.iType=XUI_TABLE_CELL_TYPE_TEXT,.bReadOnly=1};
        return 1;
    }
    const uid_table_column* item = &view->columns.items[view->detailColumn];
    char* buffer = view->detailValues[row];
    *cell = (xui_table_view_cell_t){.sText=buffer,.iType=XUI_TABLE_CELL_TYPE_TEXT};
    switch (row) {
    case COLUMN_KEY:
        cell->sText = item->key ? item->key : "";
        useFullTextEditor(cell);
        break;
    case COLUMN_VISIBLE:
    case COLUMN_STYLE:
        cell->iType = XUI_TABLE_CELL_TYPE_BOOL;
        cell->sText = (row == COLUMN_VISIBLE ? !item->hidden : item->has_style) ? "true" : "false";
        break;
    case COLUMN_ALIGN: cell->iType = XUI_TABLE_CELL_TYPE_ENUM; cell->sText = alignments[item->align]; break;
    case COLUMN_NULLABLE:
        cell->iType=XUI_TABLE_CELL_TYPE_ENUM;
        cell->sText=emptyValues[(item->editor.present & UID_EDIT_NULLABLE) ? item->editor.nullable ? 1 : 2 : 0];
        break;
    case COLUMN_EDITOR_MIN:
    case COLUMN_EDITOR_MAX:
    case COLUMN_PRECISION:
        *buffer=0;
        cell->iType=row==COLUMN_PRECISION ? XUI_TABLE_CELL_TYPE_INT : XUI_TABLE_CELL_TYPE_FLOAT;
        if (item->editor.present & columnEditorFlag(row)) {
            if (row==COLUMN_PRECISION) snprintf(buffer,sizeof(view->detailValues[0]),"%d",item->editor.precision);
            else snprintf(buffer,sizeof(view->detailValues[0]),"%.9g",row==COLUMN_EDITOR_MIN ? item->editor.minimum : item->editor.maximum);
        }
        break;
    case COLUMN_MINIMUM:
    case COLUMN_MAXIMUM:
        cell->iType = XUI_TABLE_CELL_TYPE_FLOAT;
        snprintf(buffer,sizeof(view->detailValues[0]),"%.9g",row == COLUMN_MINIMUM ?
                 (item->has_limits ? item->minimum : 24) : (item->has_limits ? item->maximum : 2048));
        break;
    default: {
        uint32_t colors[] = {item->background,item->text_color,item->grid_color};
        cell->iType = XUI_TABLE_CELL_TYPE_COLOR;
        snprintf(buffer,sizeof(view->detailValues[0]),"#%08X",colors[row - COLUMN_BACKGROUND]);
        break;
    }
    }
    return 1;
}

static int rowCount(xui_widget widget, void* user)
{
    (void)widget;
    xide_form_table_view* view = user;
    if (view->detailColumn >= 0) {
        int type=view->columns.items[view->detailColumn].type;
        return !view->tableGrid ? COLUMN_NULLABLE : type==UID_COLUMN_NUMBER || type==UID_COLUMN_INTEGER ? COLUMN_SETTINGS : COLUMN_EDITOR_MIN;
    }
    return view->rows ? view->rows->count : view->dock ? view->windows.count : view->columns.count;
}

static int readCell(xui_widget widget, int row, int column, xui_table_view_cell_t* cell, void* user)
{
    (void)widget;
    xide_form_table_view* view = user;
    if (view->detailColumn >= 0) return readDetail(view,row,column,cell);
    if (view->rows) {
        if (row < 0 || row >= view->rows->count || column < 0 || column >= view->columns.count) return 0;
        const uid_table_column* item = &view->columns.items[column];
        int kind=item->type;
        const uid_table_style* style=uidTableStyleFind(&view->cellStyles,view->rows->items[row].id,item->id);
        if (style && style->type>=0) kind=style->type;
        *cell = (xui_table_view_cell_t){.sText=uidTableRowText(&view->rows->items[row],item->id),
            .iType=view->merges ? tableCellKinds[kind] : sampleCellKind(view,row,column,kind)};
        if (view->merges) {
            cell->bReadOnly = 1;
            for (int i = 0; i < view->merges->count; ++i) {
                const uid_table_merge* merge = &view->merges->items[i];
                if (!merge->enabled || merge->row != row || merge->column != column) continue;
                cell->iRowSpan = merge->rows;
                cell->iColSpan = merge->columns;
                break;
            }
            if (row == view->anchorRow && column == view->anchorColumn) {
                cell->bHasStyle = 1;
                cell->iBackgroundColor = 0xE1EFFFFFu;
                cell->iTextColor = 0x183D68FFu;
                cell->iGridColor = 0x91AECFFFu;
            }
        } else useFullTextEditor(cell);
        return 1;
    }
    if (row < 0 || row >= rowCount(widget, user) || column < TITLE || column >= 4) return 0;
    if (view->dock) {
        const uid_dock_window* window = &view->windows.items[row];
        static const int kinds[] = {XUI_TABLE_CELL_TYPE_TEXT, XUI_TABLE_CELL_TYPE_ENUM,
                                   XUI_TABLE_CELL_TYPE_BOOL, XUI_TABLE_CELL_TYPE_BOOL};
        const char* values[] = {window->title, dockRegions[window->region],
            window->active ? "true" : "false", window->closable ? "true" : "false"};
        *cell = (xui_table_view_cell_t){.sText = values[column], .iType = kinds[column]};
        return 1;
    }
    uid_table_column* item = &view->columns.items[row];
    static const int kinds[] = {XUI_TABLE_CELL_TYPE_TEXT, XUI_TABLE_CELL_TYPE_ENUM,
                                XUI_TABLE_CELL_TYPE_FLOAT, XUI_TABLE_CELL_TYPE_BOOL};
    snprintf(view->widths[row], sizeof(view->widths[row]), "%.9g", item->width);
    const char* values[] = {item->title, cellTypes[item->type], view->widths[row], item->resizable ? "true" : "false"};
    *cell = (xui_table_view_cell_t){.sText = values[column], .iType = kinds[column]};
    if (column==TITLE) useFullTextEditor(cell);
    return 1;
}

static int configure(xui_widget widget, int row, int column, int type,
                     xui_table_grid_editor_config_t* config, void* user)
{
    (void)widget;
    (void)type;
    xide_form_table_view* view = user;
    if (row < 0 || row >= rowCount(widget, user)) return 0;
    if (view->detailColumn >= 0) {
        if (column != 1) return 0;
        if (type==XUI_TABLE_CELL_TYPE_COLOR) {
            config->bAlphaEnabled=1;
        } else if (row == COLUMN_ALIGN) {
            config->arrEnumItems = alignments;
            config->iEnumItemCount = 3;
            config->iEnumSelected = view->columns.items[view->detailColumn].align;
        } else if (row==COLUMN_NULLABLE) {
            const uid_table_editor_numbers* n=&view->columns.items[view->detailColumn].editor;
            config->arrEnumItems=emptyValues;
            config->iEnumItemCount=3;
            config->iEnumSelected=(n->present & UID_EDIT_NULLABLE) ? n->nullable ? 1 : 2 : 0;
        } else if (row>=COLUMN_EDITOR_MIN) {
            config->fMin=row==COLUMN_PRECISION ? -1 : -1000000000;
            config->fMax=row==COLUMN_PRECISION ? 9 : 1000000000;
            config->fStep=row==COLUMN_PRECISION ? 1 : 0.1f;
            config->iPrecision=row==COLUMN_PRECISION ? 0 : 3;
        } else if (row == COLUMN_MINIMUM || row == COLUMN_MAXIMUM) {
            config->fMin = 0;
            config->fMax = 65536;
            config->fStep = 0.5f;
        }
        return 1;
    }
    if (view->rows) {
        if (view->merges || column<0 || column>=view->columns.count) return 0;
        int configured=configureRowEditor(view,row,column,type,config,view->editorChoices);
        if (type==XUI_TABLE_CELL_TYPE_COLOR) {
            config->bAlphaEnabled=1;
            return 1;
        }
        return configured;
    }
    if (column == TYPE) {
        config->arrEnumItems = view->dock ? dockRegions : cellTypes;
        config->iEnumItemCount = view->dock ? UID_DOCK_REGIONS : UID_COLUMN_TYPES;
        config->iEnumSelected = view->dock ? view->windows.items[row].region : view->columns.items[row].type;
    }
    if (column == WIDTH && !view->dock) {
        config->fMin = 0;
        config->fMax = 65536;
        config->fStep = 0.5f;
    }
    return 1;
}

static int validTableWidth(const char* text)
{
    char* end;
    double value = strtod(text,&end);
    return end != text && !*end && value >= 0 && value <= 65536;
}

static int validate(xui_widget widget, int row, int column, const char* text, int type, void* user)
{
    (void)widget;
    (void)type;
    xide_form_table_view* view = user;
    if (row < 0 || row >= rowCount(widget, user) || !text) return 0;
    if (view->detailColumn >= 0) {
        if (column != 1) return 0;
        if (row == COLUMN_KEY) return strlen(text) <= UID_MAX_TEXT;
        if (row == COLUMN_ALIGN) return optionIndex(alignments,3,text) >= 0;
        if (row==COLUMN_NULLABLE) return optionIndex(emptyValues,3,text)>=0;
        if (row>=COLUMN_EDITOR_MIN) {
            char* end;
            double value=strtod(text,&end);
            return !*text || (end!=text && !*end && (row==COLUMN_PRECISION ?
                value>=-1 && value<=9 && floor(value)==value : value>=-1000000000.0 && value<=1000000000.0));
        }
        if (row == COLUMN_MINIMUM || row == COLUMN_MAXIMUM) return validTableWidth(text);
        if (row >= COLUMN_BACKGROUND) return uidCommonParseColor(text,NULL);
        return !strcmp(text,"true") || !strcmp(text,"false");
    }
    if (view->rows) return column >= 0 && column < view->columns.count && strlen(text) <= UID_MAX_TEXT;
    if (column == TITLE) return strlen(text) <= UID_MAX_TEXT;
    if (column == TYPE) return selectIndex(view, text) >= 0;
    if (column == WIDTH && !view->dock) return validTableWidth(text);
    return (column == RESIZE || (view->dock && column == WIDTH)) &&
        (!strcmp(text, "true") || !strcmp(text, "false"));
}

static int storeText(xide_form_table_view* view,int row,int column,const char* text)
{
    if (view->rows) return uidTableRowSetText(&view->rows->items[row],view->columns.items[column].id,text);
    int key=view->detailColumn>=0;
    char** value=key ? &view->columns.items[view->detailColumn].key :
        view->dock ? &view->windows.items[row].title : &view->columns.items[row].title;
    char* copy=key && !*text ? NULL : _strdup(text);
    if (!copy && (!key || *text)) return UID_ERROR;
    free(*value);
    *value=copy;
    return UID_OK;
}

static void writeDetail(xide_form_table_view* view, int row, const char* text)
{
    uid_table_column* item = &view->columns.items[view->detailColumn];
    switch (row) {
    case COLUMN_VISIBLE: item->hidden = !strcmp(text,"false"); break;
    case COLUMN_ALIGN: item->align = optionIndex(alignments,3,text); break;
    case COLUMN_MINIMUM:
    case COLUMN_MAXIMUM:
        if (!item->has_limits) { item->minimum = 24; item->maximum = 2048; item->has_limits = 1; }
        if (row == COLUMN_MINIMUM) item->minimum = strtod(text,NULL);
        else item->maximum = strtod(text,NULL);
        break;
    case COLUMN_STYLE:
        item->has_style = !strcmp(text,"true");
        break;
    case COLUMN_NULLABLE: {
        int selected=optionIndex(emptyValues,3,text);
        if (selected) { item->editor.present|=UID_EDIT_NULLABLE; item->editor.nullable=selected==1; }
        else item->editor.present&=~(unsigned)UID_EDIT_NULLABLE;
        break;
    }
    case COLUMN_EDITOR_MIN:
    case COLUMN_EDITOR_MAX:
    case COLUMN_PRECISION: {
        unsigned flag=columnEditorFlag(row);
        if (!*text) item->editor.present&=~flag;
        else {
            item->editor.present|=flag;
            if (row==COLUMN_EDITOR_MIN) item->editor.minimum=strtod(text,NULL);
            else if (row==COLUMN_EDITOR_MAX) item->editor.maximum=strtod(text,NULL);
            else item->editor.precision=(int)strtol(text,NULL,10);
        }
        break;
    }
    default: {
        uint32_t* colors[] = {&item->background,&item->text_color,&item->grid_color};
        if (!uidCommonParseColor(text,colors[row - COLUMN_BACKGROUND])) return;
        item->has_style = 1;
        break;
    }
    }
    finishColumnEdit(view);
}

static void writeCell(xui_widget widget, int row, int column, const char* text, int type, void* user)
{
    xide_form_table_view* view = user;
    if (!validate(widget, row, column, text, type, user)) return;
    if (view->rows || (view->detailColumn>=0 ? row==COLUMN_KEY : column==TITLE)) {
        if (storeText(view,row,column,text)==UID_OK) finishColumnEdit(view);
        else status(view,"无法保存文本修改。");
        return;
    }
    if (view->detailColumn >= 0) { writeDetail(view,row,text); return; }
    if (view->dock) {
        uid_dock_window* window = &view->windows.items[row];
        if (column == WIDTH) {
            int result=uidDockSetDraftActive(view->model,view->node,&view->windows,row,!strcmp(text,"true"));
            status(view,result==UID_OK ? "" : "无法选择活动标签，请检查停靠设置。");
            return;
        }
        if (column == TYPE) window->region = selectIndex(view, text);
        if (column == RESIZE) window->closable = !strcmp(text, "true");
        if (column == TYPE && window->active && !uidDockHasLayout(view->model,view->node))
            uidDockActivate(&view->windows,row);
    } else {
        uid_table_column* item = &view->columns.items[row];
        if (column == TYPE) item->type = selectIndex(view, text);
        else if (column == WIDTH) item->width = strtod(text,NULL);
        else item->resizable = !strcmp(text, "true");
    }
    finishColumnEdit(view);
}

static int applyCellText(xide_form_table_view* view,int row,int column,const char* text)
{
    if (!xideFormTableViewIsOpen(view) || !validate(view->grid,row,column,text,XUI_TABLE_CELL_TYPE_TEXT,view))
        return UID_INVALID;
    int result=storeText(view,row,column,text);
    if (result==UID_OK) {
        (void)xuiTableViewRefresh(xuiTableGridGetTableView(view->grid));
        finishColumnEdit(view);
    }
    return result;
}

static int applyFullText(const char* text,void* user)
{
    xide_form_table_view* view=user;
    return applyCellText(view,view->textRow,view->textColumn,text);
}

static int applyAsset(const char *path,void *user)
{
    xide_form_table_view* view=user;
    return applyCellText(view,view->assetRow,view->assetColumn,path);
}

static int openAssetCell(xide_form_table_view* view,int row,int column,const xui_table_view_cell_t* cell)
{
    if (cell->iType!=XUI_TABLE_CELL_TYPE_FILE && cell->iType!=XUI_TABLE_CELL_TYPE_IMAGE) return 0;
    if (xideFormAssetViewIsOpen(view->asset)) return 1;
    view->assetRow=row;
    view->assetColumn=column;
    xui_table_grid_editor_config_t config={0};
    (void)configure(view->grid,row,column,cell->iType,&config,view);
    const xide_form_asset_desc desc={.path=cell->sText,.directory=view->directory,.filter=config.sFileFilter,
        .action=config.sActionText,.focus=xuiTableGridGetTableView(view->grid),.maxBytes=UID_MAX_TEXT,
        .image=cell->iType==XUI_TABLE_CELL_TYPE_IMAGE};
    if (xideFormAssetViewOpen(&view->asset,view->app,&desc,applyAsset,view))
        status(view,"无法打开示例资源编辑器。");
    return 1;
}

static void openFullText(xide_form_table_view* view,int row,int column)
{
    xui_table_view_cell_t cell;
    if (!readCell(view->grid,row,column,&cell,view) || cell.bReadOnly ||
        (cell.iType!=XUI_TABLE_CELL_TYPE_TEXT && cell.iType!=XUI_TABLE_CELL_TYPE_CUSTOM &&
         cell.iType!=XUI_TABLE_CELL_TYPE_FILE && cell.iType!=XUI_TABLE_CELL_TYPE_IMAGE)) {
        status(view,"请选择要编辑的文本单元格。");
        return;
    }
    if (openAssetCell(view,row,column,&cell)) return;
    if (xideFormTextViewIsOpen(view->textView)) return;
    view->textRow=row;
    view->textColumn=column;
    const char* title=view->rows ? view->columns.items[column].title : view->detailColumn>=0 ? "数据键" : "列名";
    if (xideFormTextViewOpenDraft(&view->textView,view->app,title,cell.sText,
                                   xuiTableGridGetTableView(view->grid),applyFullText,view)!=UID_OK)
        status(view,"无法打开全文编辑器。");
}

static int editFullCell(xui_widget widget,int row,int column,const xui_table_view_cell_t* cell,
                        xui_rect_t anchor,void* user)
{
    (void)widget;
    (void)anchor;
    if (openAssetCell(user,row,column,cell)) return 1;
    if (cell->iType!=XUI_TABLE_CELL_TYPE_CUSTOM) return 0;
    openFullText(user,row,column);
    return 1;
}

static void removeDockWindow(uid_dock_windows* windows,int index)
{
    uidDockWindowClear(&windows->items[index]);
    --windows->count;
    if (index<windows->count)
        memmove(&windows->items[index],&windows->items[index+1],
                (size_t)(windows->count-index)*sizeof(windows->items[0]));
}

static void destroyDockMoveDialog(xide_form_table_view* view)
{
    xui_widget controls[]={view->dockMoveTarget,view->dockMoveConfirm,view->dockMoveCancel};
    for (size_t i=0;i<sizeof(controls)/sizeof(controls[0]);++i)
        if (controls[i] && !xuiWidgetGetParent(controls[i])) (void)xuiWidgetDestroy(controls[i]);
    if (view->dockMoveDialog) xideDialogDestroy(view->dockMoveDialog);
    view->dockMoveDialog=view->dockMoveTarget=view->dockMoveConfirm=view->dockMoveCancel=NULL;
}

static void dockMoveSelect(xui_widget widget,int index,int value,void* user)
{
    (void)widget;
    (void)value;
    xide_form_table_view* view=user;
    (void)xuiWidgetSetEnabled(view->dockMoveConfirm,index>=0);
}

static void dockMoveAction(xui_widget widget,void* user)
{
    xide_form_table_view* view=user;
    if (widget==view->dockMoveCancel) {
        (void)xideDialogSetOpen(view->dockMoveDialog,0);
        return;
    }
    int destination=xuiComboBoxGetSelectedValue(view->dockMoveTarget);
    int sourceIndex=uidDockWindowIndex(&view->windows,view->dockMoveSource);
    if (sourceIndex<0 || destination==view->dockMoveSource ||
        uidDockWindowIndex(&view->windows,destination)<0) return;
    for (int i=0;i<view->dockMoveCount;++i)
        if (view->dockMoves[i].to==view->dockMoveSource) view->dockMoves[i].to=destination;
    removeDockWindow(&view->windows,sourceIndex);
    xui_widget table=xuiTableGridGetTableView(view->grid);
    (void)xuiTableViewRefresh(table);
    int row=uidDockWindowIndex(&view->windows,destination);
    (void)xuiTableViewSetSelectedRow(table,row);
    (void)xuiTableViewEnsureCellVisible(table,row,0);
    (void)xideDialogSetOpen(view->dockMoveDialog,0);
    status(view,"点击「应用」后移动子控件并删除窗口。");
}

static int openDockMoveDialog(xide_form_table_view* view,int selected)
{
    xide_app* app=view->app;
    if (!view->dockMoveDialog) {
        int result=xideDialogCreate(app,&view->dockMoveDialog,"移动子控件",420,190,16);
        if (!result) result=xideDialogFormBegin(view->dockMoveDialog,320,132);
        if (!result) result=xideDialogFormText(view->dockMoveDialog,"选择保留这些子控件的停靠窗口。");
        xui_combobox_desc_t combo={.iSize=sizeof(combo),.pFont=app->uiFont,.iSelected=-1};
        if (!result) result=xuiComboBoxCreate(app->context,&view->dockMoveTarget,&combo);
        if (!result) result=xuiWidgetSetAccessibleName(view->dockMoveTarget,"目标窗口");
        if (!result) result=xuiComboBoxSetSelect(view->dockMoveTarget,dockMoveSelect,view);
        if (!result) result=xideDialogFormField(view->dockMoveDialog,"目标窗口",view->dockMoveTarget,NULL,NULL);
        xui_button_desc_t button={.iSize=sizeof(button),.pFont=app->uiFont,.sText="取消"};
        if (!result) result=xuiButtonCreate(app->context,&view->dockMoveCancel,&button);
        if (!result) result=xuiButtonSetClick(view->dockMoveCancel,dockMoveAction,view);
        button.sText="移动并删除";
        if (!result) result=xuiButtonCreate(app->context,&view->dockMoveConfirm,&button);
        if (!result) result=xuiButtonSetClick(view->dockMoveConfirm,dockMoveAction,view);
        xui_widget buttons[]={view->dockMoveCancel,view->dockMoveConfirm};
        if (!result) result=xideDialogFormActions(view->dockMoveDialog,buttons,2);
        if (!result) result=xideDialogFormEnd(view->dockMoveDialog);
        if (result!=XUI_OK) { destroyDockMoveDialog(view); return result; }
    }
    xui_combobox_item_t choices[UID_MAX_DOCK_WINDOWS]={0};
    char captions[UID_MAX_DOCK_WINDOWS][XUI_DOCK_PANEL_TITLE_CAPACITY+16];
    int count=0;
    for (int i=0;i<view->windows.count;++i) {
        if (i==selected) continue;
        const uid_dock_window* window=&view->windows.items[i];
        size_t length=strcspn(window->title,"\r\n");
        if (length>=XUI_DOCK_PANEL_TITLE_CAPACITY) length=XUI_DOCK_PANEL_TITLE_CAPACITY-1;
        while (length && ((unsigned char)window->title[length]&0xc0)==0x80) --length;
        snprintf(captions[count],sizeof(captions[0]),"%d. %.*s%s",i+1,(int)length,window->title,
                 window->title[length] ? "…" : "");
        choices[count]=(xui_combobox_item_t){.sText=captions[count],.iValue=window->id,.bEnabled=1};
        ++count;
    }
    int result=xuiComboBoxSetItemData(view->dockMoveTarget,choices,count);
    if (result==XUI_OK) result=xuiComboBoxSetSelected(view->dockMoveTarget,-1);
    if (result!=XUI_OK) return result;
    (void)xuiWidgetSetEnabled(view->dockMoveConfirm,0);
    view->dockMoveSource=view->windows.items[selected].id;
    (void)xideDialogSetFocusRestore(view->dockMoveDialog,view->buttons[DELETE]);
    result=xideDialogSetOpen(view->dockMoveDialog,1);
    if (result==XUI_OK) (void)xuiSetFocusWidget(app->context,view->dockMoveTarget);
    return result;
}

static int editDockOrder(xide_form_table_view* view, int kind, int selected)
{
    uid_dock_windows* windows = &view->windows;
    if (kind == ADD) {
        if (windows->count >= UID_MAX_DOCK_WINDOWS) return -2;
        char* title = view->lastDockId < INT_MAX ? _strdup("新窗口") : NULL;
        if (!title) { status(view, "无法新增窗口。"); return -2; }
        selected = windows->count++;
        windows->items[selected] = (uid_dock_window){.id=++view->lastDockId,.region=UID_DOCK_DOCUMENT,.closable=1,.title=title};
    } else if (selected < 0 || selected >= windows->count) return -2;
    else if (kind == DELETE) {
        int id=windows->items[selected].id;
        for (int i=0;i<view->dockMoveCount;++i) {
            if (view->dockMoves[i].to!=id) continue;
            if (windows->count==1) status(view,"请先添加一个窗口来接收子控件。");
            else if (openDockMoveDialog(view,selected)!=XUI_OK) status(view,"无法打开目标窗口选择器。");
            return -2;
        }
        removeDockWindow(windows,selected);
        if (selected == windows->count) --selected;
    } else {
        int destination = selected + (kind == UP ? -1 : 1);
        if (destination < 0 || destination >= windows->count) return -2;
        uid_dock_window window = windows->items[selected];
        windows->items[selected] = windows->items[destination];
        windows->items[destination] = window;
        selected = destination;
    }
    return selected;
}

static int nextTableId(const xide_form_table_view* view,int previous)
{
    for (int id=previous; id<INT_MAX;) {
        ++id;
        int reserved=0;
        for (int i=0; view->editors && i<view->editors->count; ++i) {
            const uid_table_editor_rule* rule=&view->editors->items[i];
            if (id==(view->rows ? rule->row : rule->column)) {
                reserved=1;
                break;
            }
        }
        if (!reserved) return id;
    }
    return 0;
}

static int editRowOrder(xide_form_table_view* view, int actionKind, int selected)
{
    uid_table_rows* rows = view->rows;
    if (actionKind == ADD) {
        if (!view->columns.count) { status(view,"请先在「表格列」中添加至少一列。"); return -2; }
        if (rows->count == UID_MAX_TABLE_ROWS) { status(view,"已达到示例数据行上限。"); return -2; }
        int id=nextTableId(view,view->lastTableId);
        if (!id) { status(view,"无法添加示例数据行。"); return -2; }
        selected = rows->count++;
        view->lastTableId=id;
        rows->items[selected] = (uid_table_row){.id=id};
    } else if (selected < 0 || selected >= rows->count) return -2;
    else if (actionKind == DELETE) {
        uidTableRowClear(&rows->items[selected]);
        --rows->count;
        memmove(&rows->items[selected],&rows->items[selected+1],(size_t)(rows->count-selected)*sizeof(rows->items[0]));
        if (selected == rows->count) --selected;
    } else {
        int destination = selected+(actionKind == UP ? -1 : 1);
        if (destination < 0 || destination >= rows->count) return -2;
        uid_table_row row = rows->items[selected];
        rows->items[selected] = rows->items[destination];
        rows->items[destination] = row;
        selected = destination;
    }
    return selected;
}

typedef struct table_order {
    int rows, count, delta, changed, removed;
    int ids[UID_MAX_TABLE_ROWS > UID_MAX_TABLE_COLUMNS ? UID_MAX_TABLE_ROWS : UID_MAX_TABLE_COLUMNS];
    int indices[UID_MAX_TABLE_ROWS > UID_MAX_TABLE_COLUMNS ? UID_MAX_TABLE_ROWS : UID_MAX_TABLE_COLUMNS];
} table_order;

static int pruneEditorRules(xide_form_table_view* view,const table_order* order,char** encoded)
{
    uid_value value;
    int result=uidGetProperty(view->model,view->node,"editorConfigs",&value);
    if (result!=UID_OK || !strcmp(value.text,"[]")) return result;
    uid_table_editor_rules* rules=malloc(sizeof(*rules));
    if (!rules) return UID_ERROR;
    result=uidTableEditorRulesRead(value.text,rules);
    int original=rules->count;
    for (int i=rules->count-1; result==UID_OK && i>=0; --i) {
        const uid_table_editor_rule* rule=&rules->items[i];
        int id=order->rows ? rule->row : rule->column;
        int j=0;
        while (j<order->count && order->ids[j]!=id) ++j;
        if (j==order->count || order->indices[j]>=0) continue;
        uidTableEditorRuleClear(&rules->items[i]);
        --rules->count;
        memmove(&rules->items[i],&rules->items[i+1],(size_t)(rules->count-i)*sizeof(*rules->items));
    }
    if (result==UID_OK && original!=rules->count) result=uidTableEditorRulesWrite(rules,encoded);
    uidTableEditorRulesClear(rules);
    free(rules);
    return result;
}

static void mapOrderIndex(table_order* order,int index,int id,int target)
{
    order->ids[index]=id;
    order->indices[index]=target;
    order->changed|=index!=target;
    order->removed|=target<0;
}

static int tableOrder(xide_form_table_view* view,const uid_table_rows* rows,table_order* order)
{
    *order=(table_order){.rows=view->rows!=NULL};
    uid_value definition;
    int result=uidGetProperty(view->model,view->node,order->rows ? "rows" : "columns",&definition);
    if (result) return result;
    if (order->rows) {
        uid_table_rows before;
        result=uidTableRowsRead(definition.text,&before);
        if (result) return result;
        order->count=before.count;
        order->delta=rows->count-before.count;
        for (int i=0;i<before.count;++i) {
            int j=0;
            while (j<rows->count && rows->items[j].id!=before.items[i].id) ++j;
            mapOrderIndex(order,i,before.items[i].id,j<rows->count ? j : -1);
        }
        uidTableRowsClear(&before);
    } else {
        uid_table_columns before;
        result=uidTableColumnsRead(definition.text,&before);
        if (result) return result;
        order->count=before.count;
        order->delta=view->columns.count-before.count;
        for (int i=0;i<before.count;++i) {
            int j=0;
            while (j<view->columns.count && view->columns.items[j].id!=before.items[i].id) ++j;
            mapOrderIndex(order,i,before.items[i].id,j<view->columns.count ? j : -1);
        }
        uidTableColumnsClear(&before);
    }
    return UID_OK;
}

static int remapTableIndex(const table_order* order,int index)
{
    if (index<0) return index;
    if (index<order->count) return order->indices[index];
    return index+(order->delta<0 ? order->delta : 0);
}

static int remapTableSpan(const table_order* order,int index,int length,int* first,int* size)
{
    int low=INT_MAX,high=-1,count=0;
    for (int i=index;i<index+length;++i) {
        int mapped=remapTableIndex(order,i);
        if (mapped<0) continue;
        if (mapped<low) low=mapped;
        if (mapped>high) high=mapped;
        ++count;
    }
    if (count && high-low+1!=count) return UID_CONFLICT;
    *first=count ? low : -1;
    *size=count;
    return UID_OK;
}

static int remapTableMerges(xide_form_table_view* view,const table_order* order,char** json)
{
    uid_value value;
    int result=uidGetProperty(view->model,view->node,"merges",&value);
    if (result || !strcmp(value.text,"[]")) return result;
    uid_table_merges merges;
    result=uidTableMergesRead(value.text,&merges);
    if (result) return result;
    int original=merges.count, changed=0;
    merges.count=0;
    for (int i=0;i<original;++i) {
        uid_table_merge merge=merges.items[i];
        int* index=order->rows ? &merge.row : &merge.column;
        int* length=order->rows ? &merge.rows : &merge.columns;
        int first,size;
        result=remapTableSpan(order,*index,*length,&first,&size);
        if (result) return result;
        changed|=first!=*index || size!=*length;
        *index=first;
        *length=size;
        if (size && (merge.rows>1 || merge.columns>1)) merges.items[merges.count++]=merge;
    }
    return changed ? uidTableMergesWrite(&merges,json) : UID_OK;
}

static int remapCellStyle(const table_order* order,uid_table_style* style,int anchor,int* changed)
{
    int* span=order->rows ? &style->row_span : &style->column_span;
    if (!order->changed || *span==1) return UID_OK;
    int previous=0;
    while (previous<order->count && order->indices[previous]!=anchor) ++previous;
    if (previous==order->count) return UID_OK;
    int first,size;
    int result=remapTableSpan(order,previous,*span,&first,&size);
    if (result) return result;
    // A styled span belongs to the cell with the stable row and column IDs.
    if (anchor!=first) return UID_CONFLICT;
    *changed|=size!=*span;
    *span=size;
    return UID_OK;
}

static int saveTableRecords(xide_form_table_view* view, const uid_table_rows* rows,
                            uid_change changes[7], int count)
{
    char* encoded[4] = {0};
    const char* keys[] = {"rowStyles","cellStyles"};
    table_order order;
    int result=tableOrder(view,rows,&order);
    if (!result && order.changed) {
        const char* key=order.rows ? "data.selectedRow" : "data.selectedColumn";
        uid_value value;
        result=uidGetProperty(view->model,view->node,key,&value);
        if (!result) {
            int mapped=remapTableIndex(&order,(int)value.number);
            if (mapped!=value.number) changes[count++]=(uid_change){view->node,key,uidNumber(mapped)};
            result=remapTableMerges(view,&order,&encoded[3]);
            if (encoded[3]) changes[count++]=(uid_change){view->node,"merges",uidArray(encoded[3])};
        }
    }
    for (int cells=0; result == UID_OK && cells<2; ++cells) {
        uid_value value;
        result = uidGetProperty(view->model,view->node,keys[cells],&value);
        if (result != UID_OK || !strcmp(value.text,"[]")) continue;
        uid_table_styles styles;
        result = uidTableStylesRead(value.text,cells,&styles);
        if (result != UID_OK) break;
        int changed=0;
        for (int i=styles.count-1; result==UID_OK && i>=0; --i) {
            uid_table_style* style = &styles.items[i];
            int row = 0, column = 0;
            while (row < rows->count && rows->items[row].id != style->row) ++row;
            while (cells && column < view->columns.count && view->columns.items[column].id != style->column) ++column;
            if (row == rows->count || (cells && column == view->columns.count)) {
                uidTableStylesRemove(&styles,i);
                changed=1;
            } else if (cells) result=remapCellStyle(&order,style,order.rows ? row : column,&changed);
        }
        if (result==UID_OK && changed) result = uidTableStylesWrite(&styles,cells,&encoded[cells]);
        uidTableStylesClear(&styles);
        if (encoded[cells]) changes[count++] = (uid_change){view->node,keys[cells],uidArray(encoded[cells])};
    }
    if (result==UID_OK && view->tableGrid && order.removed) {
        result=pruneEditorRules(view,&order,&encoded[2]);
        if (encoded[2]) changes[count++]=(uid_change){view->node,"editorConfigs",uidArray(encoded[2])};
    }
    if (result == UID_OK) result = uidSetProperties(view->model,changes,count);
    for (int i=0;i<4;++i) uidFree(encoded[i]);
    return result;
}

static int applyColumns(xide_form_table_view* view, const char* columns)
{
    uid_value current;
    int result = uidGetProperty(view->model,view->node,"rows",&current);
    if (result != UID_OK) return result;
    uid_table_rows rows;
    result = uidTableRowsRead(current.text,&rows);
    if (result != UID_OK) return result;
    int removed = 0;
    for (int i = 0; i < rows.count; ++i) {
        uid_table_row* row = &rows.items[i];
        for (int j = row->count-1; j >= 0; --j) {
            int id = row->cells[j].column;
            int k = 0;
            while (k < view->columns.count && view->columns.items[k].id != id) ++k;
            if (k == view->columns.count) {
                (void)uidTableRowSetText(row,id,"");
                removed = 1;
            }
        }
    }
    char* encoded = NULL;
    if (removed) result = uidTableRowsWrite(&rows,&encoded);
    if (result == UID_OK) {
        uid_change changes[7] = {{view->node,"columns",uidArray(columns)}, {view->node,"rows",uidArray(encoded)}};
        result = saveTableRecords(view,&rows,changes,removed ? 2 : 1);
    }
    uidTableRowsClear(&rows);
    uidFree(encoded);
    return result;
}

static int selectedMerge(const uid_table_merges* merges, int row, int column)
{
    for (int i = 0; i < merges->count; ++i)
        if (merges->items[i].row == row && merges->items[i].column == column) return i;
    for (int i = 0; i < merges->count; ++i)
        if (uidTableMergeContains(&merges->items[i],row,column)) return i;
    return -1;
}

static void markMergeAnchor(xide_form_table_view* view, int row, int column, char* message, size_t size)
{
    view->anchorRow=row;
    view->anchorColumn=column;
    snprintf(message,size,"起点为第 %d 行、第 %d 列。请选择另一角。",row+1,column+1);
}

static void editMerge(xide_form_table_view* view, int kind)
{
    static const char instruction[] = "选择起点，再选择矩形另一角的单元格。";
    xui_widget table = xuiTableGridGetTableView(view->grid);
    int row = -1, column = -1;
    if (xuiTableViewGetSelectedCell(table,&row,&column) != XUI_OK || row < 0 || column < 0) {
        status(view,"请先选择一个单元格。");
        return;
    }
    uid_table_merges* merges = view->merges;
    const char* message = instruction;
    char anchor[96];
    if (kind == ADD) {
        markMergeAnchor(view,row,column,anchor,sizeof(anchor));
        message = anchor;
    } else if (kind == DELETE) {
        if (view->anchorRow < 0) { status(view,"请先用「设为起点」标记一个单元格。"); return; }
        if (row == view->anchorRow && column == view->anchorColumn) { status(view,"请至少选择两个单元格。"); return; }
        if (merges->count == UID_MAX_TABLE_MERGES) { status(view,"已达到合并区域上限。"); return; }
        int firstRow = row < view->anchorRow ? row : view->anchorRow;
        int firstColumn = column < view->anchorColumn ? column : view->anchorColumn;
        merges->items[merges->count++] = (uid_table_merge){firstRow,firstColumn,
            abs(row-view->anchorRow)+1,abs(column-view->anchorColumn)+1,1};
        char* json = NULL;
        int result = uidTableMergesWrite(merges,&json);
        uidFree(json);
        if (result != UID_OK) {
            --merges->count;
            status(view,"所选区域与已有合并区域冲突。");
            return;
        }
        view->anchorRow = view->anchorColumn = -1;
        row = firstRow;
        column = firstColumn;
        message = "已合并选中的区域。";
    } else {
        int index = selectedMerge(merges,row,column);
        if (index < 0) { status(view,"请在一个已有的合并区域内选择单元格。"); return; }
        uid_table_merge* merge = &merges->items[index];
        if (kind == UP) {
            --merges->count;
            memmove(merge,merge+1,(size_t)(merges->count-index)*sizeof(*merge));
            message = "已拆分所选区域。";
        } else {
            merge->enabled = !merge->enabled;
            char* json = NULL;
            int result = uidTableMergesWrite(merges,&json);
            uidFree(json);
            if (result != UID_OK) {
                merge->enabled = !merge->enabled;
                status(view,"此区域和已启用的合并区域重叠。");
                return;
            }
            message = merge->enabled ? "已启用合并。" : "已停用合并。";
        }
    }
    (void)xuiTableViewRefresh(table);
    (void)xuiTableViewSetSelectedCell(table,row,column);
    status(view,message);
}

static int mergePointer(xui_widget table, const xui_event_t* event, void* user)
{
    xide_form_table_view* view = user;
    if (event->iPhase == XUI_EVENT_PHASE_BUBBLE) return XUI_OK;
    if (event->iType == XUI_EVENT_POINTER_CAPTURE_LOST) {
        view->dragRow = view->dragColumn = -1;
        return XUI_OK;
    }
    if (event->iButton != XUI_POINTER_BUTTON_LEFT ||
        (event->iType != XUI_EVENT_POINTER_DOWN && event->iType != XUI_EVENT_POINTER_UP)) return XUI_OK;
    xui_rect_t bounds = xuiWidgetGetWorldRect(table);
    int row = -1, column = -1;
    int result = xuiTableViewGetItemAt(table,event->fX-bounds.fX,event->fY-bounds.fY,&row,&column);
    if (event->iType == XUI_EVENT_POINTER_DOWN) {
        if (result != XUI_OK || row < 0 || column < 0 || xuiSetPointerCapture(view->app->context,table) != XUI_OK)
            return XUI_OK;
        view->dragRow = row;
        view->dragColumn = column;
        (void)xuiSetFocusWidget(view->app->context,table);
        (void)xuiTableViewSetSelectedCell(table,row,column);
    } else {
        int startRow = view->dragRow, startColumn = view->dragColumn;
        if (startRow < 0) return XUI_OK;
        view->dragRow = view->dragColumn = -1;
        (void)xuiReleasePointerCapture(view->app->context,table);
        if (result == XUI_OK && row >= 0 && column >= 0 && (startRow != row || startColumn != column) &&
            xuiTableViewSetSelectedCell(table,row,column) == XUI_OK) {
            view->anchorRow = startRow;
            view->anchorColumn = startColumn;
            editMerge(view,DELETE);
        }
    }
    return XUI_EVENT_DISPATCH_STOP;
}

static int showColumnDetail(xide_form_table_view* view, int selected)
{
    static const xui_table_view_column_t settings[] = {
        {.sTitle="设置",.fWidth=210}, {.sTitle="值",.fWidth=264},
    };
    int detail = selected >= 0;
    const int old = view->detailColumn;
    view->detailColumn = selected;
    if (xuiTableGridSetColumnsCopy(view->grid,detail ? settings : columnHeadings,detail ? 2 : 4) != XUI_OK) {
        view->detailColumn = old;
        return 0;
    }
    (void)xuiButtonSetText(view->buttons[DETAILS],detail ? "返回列列表" : "列设置");
    for (int i = ADD; i <= DOWN; ++i) (void)xuiWidgetSetEnabled(view->buttons[i],!detail);
    if (view->tableGrid) {
        (void)xuiButtonSetText(view->buttons[ADD],detail ? "恢复所选限制" : "添加列");
        (void)xuiWidgetSetEnabled(view->buttons[ADD],1);
    }
    xui_widget table = xuiTableGridGetTableView(view->grid);
    (void)xuiTableViewSetOffset(table,0,0);
    if (detail) (void)xuiTableViewSetSelectedCell(table,0,1);
    else (void)xuiTableViewSetSelectedRow(table,old);
    status(view,detail ? view->columns.items[selected].title : "");
    return 1;
}

static void selectPreviewColumn(xui_widget widget, int row, int column, int mode, void* user)
{
    xide_form_table_view* view=user;
    if (row<0 || column<0 || column>=view->columns.count || !xuiTableGridEndEdit(view->grid,1)) return;
    (void)widget;
    (void)mode;
    if (view->detailColumn>=0) {
        if (view->detailColumn!=column && !showColumnDetail(view,column)) status(view,"无法打开列设置。");
        return;
    }
    xui_widget table=xuiTableGridGetTableView(view->grid);
    (void)xuiTableViewSetSelectedRow(table,column);
    (void)xuiTableViewEnsureCellVisible(table,column,TITLE);
}

static void resizePreviewColumn(xui_widget widget, int column, float width, void* user)
{
    (void)widget;
    xide_form_table_view* view=user;
    if (column<0 || column>=view->columns.count) return;
    view->columns.items[column].width=width;
    (void)xuiTableViewRefresh(xuiTableGridGetTableView(view->grid));
    status(view,"");
}

static int applySection(xide_form_table_view* view)
{
    if (!uidAcceptResult(view->model,view->modelId,view->revision)) return UID_BUSY;
    char* encoded=NULL;
    int result=view->merges ? uidTableMergesWrite(view->merges,&encoded) :
        view->rows ? uidTableRowsWrite(view->rows,&encoded) : view->dock ? uidDockWindowsWrite(&view->windows,&encoded) :
        uidTableColumnsWrite(&view->columns,&encoded);
    if (result==UID_OK) {
        if (view->dock) {
            uid_dock_window_move moves[UID_MAX_DOCK_WINDOWS];
            int count=0;
            for (int i=0;i<view->dockMoveCount;++i)
                if (view->dockMoves[i].from!=view->dockMoves[i].to) moves[count++]=view->dockMoves[i];
            result=uidDockApplyWindows(view->model,view->node,encoded,moves,count);
        } else if (view->merges) {
            result=uidSetProperty(view->model,view->node,"merges",uidArray(encoded));
        } else if (view->rows) {
            uid_change changes[7]={{view->node,"rows",uidArray(encoded)}};
            result=saveTableRecords(view,view->rows,changes,1);
        } else {
            result=applyColumns(view,encoded);
        }
    }
    uidFree(encoded);
    if (result==UID_OK) view->revision=uidDocumentRevision(view->model);
    return result;
}

static void reportSectionError(xide_form_table_view* view, int result)
{
    if (result==UID_BUSY) status(view,"窗体已更新。请取消并重新打开属性编辑器。");
    else if (view->dock && result==UID_CONFLICT) status(view,"请确认每个子控件都有保留的目标窗口。");
    else if (result==UID_CONFLICT) status(view,"此调整会拆开合并区域或跨行列样式。请还原当前顺序，再调整该区域。");
    else if (view->previewRows && result==UID_INVALID) status(view,"请核对列宽和编辑器的数值范围。");
    else status(view,"无法应用修改，请检查项目的名称和设置。");
}

static void action(xui_widget widget, void* user)
{
    xide_form_table_view* view = user;
    int kind = 0;
    while (kind < ACTIONS && widget != view->buttons[kind]) ++kind;
    if (kind == ACTIONS) return;
    if (kind == CANCEL) {
        (void)xuiTableGridEndEdit(view->grid, 0);
        (void)xideDialogSetOpen(view->window, 0);
        return;
    }
    if (!view->merges && !xuiTableGridEndEdit(view->grid, 1)) return;
    if (kind == APPLY) {
        int result=applySection(view);
        if (result == UID_OK) (void)xideDialogSetOpen(view->window, 0);
        else reportSectionError(view,result);
        return;
    }
    if (view->merges) { editMerge(view,kind); return; }
    xui_widget table = xuiTableGridGetTableView(view->grid);
    int selected = xuiTableViewGetSelectedRow(table);
    if (kind==ADD && view->detailColumn>=0) {
        unsigned flag=columnEditorFlag(selected);
        if (flag) {
            view->columns.items[view->detailColumn].editor.present&=~flag;
            (void)xuiTableViewRefresh(table);
        }
        return;
    }
    if (kind == DETAILS) {
        if (view->dock) {
            if (selected<0 || selected>=view->windows.count) status(view,"请先选择要设置的窗口。");
            else if (xideFormDockWindowOpen(&view->dockWindow,view->app,&view->windows,selected,
                                            view->model,view->node,view->buttons[DETAILS])!=UID_OK)
                status(view,"无法打开窗口设置。");
            return;
        }
        if (view->detailColumn < 0 && (selected < 0 || selected >= view->columns.count)) {
            status(view,"请先选择要设置的列。");
            return;
        }
        if (!showColumnDetail(view,view->detailColumn < 0 ? selected : -1)) status(view,"无法打开列设置。");
        return;
    }
    if (view->rows) {
        selected = editRowOrder(view,kind,selected);
        if (selected < -1) return;
    } else if (view->dock) {
        selected = editDockOrder(view, kind, selected);
        if (selected < -1) return;
    } else if (kind == ADD) {
        if (view->columns.count >= UID_MAX_TABLE_COLUMNS) return;
        int id = view->lastTableId;
        uid_value current;
        uid_table_rows rows;
        if (uidGetProperty(view->model,view->node,"rows",&current) != UID_OK || uidTableRowsRead(current.text,&rows) != UID_OK) {
            status(view,"无法读取示例数据行。");
            return;
        }
        for (int i = 0; i < rows.count; ++i)
            for (int j = 0; j < rows.items[i].count; ++j)
                if (rows.items[i].cells[j].column > id) id = rows.items[i].cells[j].column;
        uidTableRowsClear(&rows);
        id=nextTableId(view,id);
        char* title = id ? _strdup("新列") : NULL;
        if (!title) { status(view, "无法新增列。"); return; }
        selected = view->columns.count++;
        view->lastTableId = id;
        view->columns.items[selected] = (uid_table_column){.id=view->lastTableId,.width=120,.type=UID_COLUMN_TEXT,.resizable=1,.title=title};
    } else if (selected < 0 || selected >= view->columns.count) return;
    else if (kind == DELETE) {
        uidTableColumnClear(&view->columns.items[selected]);
        --view->columns.count;
        if (selected < view->columns.count)
            memmove(&view->columns.items[selected], &view->columns.items[selected + 1],
                    (size_t)(view->columns.count - selected) * sizeof(view->columns.items[0]));
        if (selected == view->columns.count) --selected;
    } else {
        int destination = selected + (kind == UP ? -1 : 1);
        if (destination < 0 || destination >= view->columns.count) return;
        uid_table_column column = view->columns.items[selected];
        view->columns.items[selected] = view->columns.items[destination];
        view->columns.items[destination] = column;
        selected = destination;
    }
    (void)xuiTableViewRefresh(table);
    if (view->rows) (void)xuiTableViewSetSelectedCell(table,selected,selected>=0 ? TITLE : -1);
    else (void)xuiTableViewSetSelectedRow(table,selected);
    if (kind == ADD) (void)xuiTableGridBeginEdit(view->grid, selected, TITLE);
    finishColumnEdit(view);
}

static int createColumnPreview(xide_form_table_view* view)
{
    xui_table_view_desc_t desc={.iSize=sizeof(desc),.pFont=view->app->uiFont,
        .onCount=previewRowCount,.onCell=previewCell,.pAdapterUser=view,
        .fDefaultRowHeight=24,.fHeaderHeight=28,.iSelectedRow=-1,.iSelectedColumn=-1,
        .iSelectionMode=XUI_TABLE_VIEW_SELECTION_CELL};
    xui_label_desc_t caption={.iSize=sizeof(caption),.pFont=view->app->uiFont,
        .sText="表格预览 · 点击单元格选列，拖动表头边缘调宽",.iWrapMode=XUI_TEXT_WRAP_WORD};
    int result=xuiLabelCreate(view->app->context,&view->previewCaption,&caption);
    if (!result) result=xideDialogFormBlock(view->window,view->previewCaption,22,0);
    if (!result) result=xuiTableViewCreate(view->app->context,&view->columnPreview,&desc);
    if (!result) result=xuiTableViewSetSelect(view->columnPreview,selectPreviewColumn,view);
    if (!result) result=xuiTableViewSetColumnResize(view->columnPreview,resizePreviewColumn,view);
    if (!result) result=xideDialogFormBlock(view->window,view->columnPreview,94,0);
    return result;
}

static int create(xide_form_table_view* view, xui_widget gridHost)
{
    xide_app* app = view->app;
    xui_table_view_column_t columns[] = {
        columnHeadings[TITLE], columnHeadings[TYPE], columnHeadings[WIDTH], columnHeadings[RESIZE],
    };
    if (view->dock) {
        columns[TITLE].sTitle = "窗口标题";
        columns[TYPE].sTitle = "停靠区域";
        columns[WIDTH].sTitle = "默认活动";
        columns[RESIZE].sTitle = "可关闭";
    }
    xui_label_desc_t label = {.iSize = sizeof(label), .pFont = app->uiFont, .sText = ""};
    int result=XUI_OK;
    if (view->dock) {
        result=xideDialogCreate(app,&view->window,"编辑 DockPanel 停靠窗口",554,330,16);
        if (!result) result=xideDialogFormBegin(view->window,480,290);
    }
    if (!result && view->previewRows) result = createColumnPreview(view);
    if (!result) result = xuiTableGridCreate(app->context, &view->grid, NULL);
    if (!result && app->uiFont) result = xuiTableGridSetFont(view->grid, app->uiFont);
    if (!result && !view->rows) result = xuiTableGridSetColumnsCopy(view->grid, columns, 4);
    if (!result) result = xuiTableGridSetAdapter(view->grid,rowCount,readCell,view->merges ? NULL : writeCell,view);
    if (!result) result = xuiTableGridSetValidate(view->grid, validate, view);
    if (!result && !view->dock && !view->merges) result = xuiTableGridSetEditor(view->grid,editFullCell,view);
    if (!result) result = xuiTableGridSetEditorConfig(view->grid, configure, view);
    if (!result && view->merges) result = xuiTableGridSetEditMode(view->grid,XUI_TABLE_GRID_EDIT_DISPLAY);
    if (!result) result = xuiTableGridSetSelectionMode(view->grid,view->rows ? XUI_TABLE_VIEW_SELECTION_CELL : XUI_TABLE_VIEW_SELECTION_ROW);
    if (!result && view->merges) {
        xui_widget table = xuiTableGridGetTableView(view->grid);
        result = xuiWidgetSetEventCallback(table,mergePointer,view);
        if (!result) result = xuiWidgetSetEventInterest(table,XUI_EVENT_MASK_POINTER | XUI_EVENT_MASK_CAPTURE,1);
    }
    if (!result && gridHost) {
        if (view->previewRows) result=xideDialogFormBlock(view->window,gridHost,209,1);
        if (!result) result=xuiWidgetAddChild(gridHost,view->grid);
        if (!result) result=xuiWidgetSetSizeMode(view->grid,XUI_SIZE_FILL,XUI_SIZE_FILL);
        if (!result) result=xuiWidgetSetFlex(view->grid,1,1);
    } else if (!result) {
        result=xideDialogFormBlock(view->window,view->grid,209,1);
    }
    static const char* const buttons[] = {"添加列", "删除列", "上移", "下移", "取消", "应用"};
    static const char* const dockButtons[] = {"添加窗口", "删除窗口", "上移", "下移", "取消", "应用"};
    static const char* const rowButtons[] = {"添加行", "删除行", "上移", "下移", "取消", "应用"};
    static const char* const mergeButtons[] = {"设为起点", "合并到此", "拆分", "启用／停用", "取消", "应用"};
    const char* const* labels = view->merges ? mergeButtons : view->rows ? rowButtons : view->dock ? dockButtons : buttons;
    for (int i = 0; !result && i < (view->dock ? DETAILS : CANCEL); ++i) {
        xui_button_desc_t desc = {.iSize = sizeof(desc), .pFont = app->uiFont, .sText = labels[i]};
        result = xuiButtonCreate(app->context, &view->buttons[i], &desc);
        if (!result) result = xuiButtonSetClick(view->buttons[i], action, view);
    }
    xui_widget toolbar[5] = {view->buttons[ADD],view->buttons[DELETE],view->buttons[UP],view->buttons[DOWN]};
    int tools=4;
    if (!result && !view->rows) {
        xui_button_desc_t desc = {.iSize=sizeof(desc),.pFont=app->uiFont,.sText=view->dock ? "窗口设置" : "列设置"};
        result = xuiButtonCreate(app->context,&view->buttons[DETAILS],&desc);
        if (!result) result = xuiButtonSetClick(view->buttons[DETAILS],action,view);
        toolbar[tools++] = view->buttons[DETAILS];
    }
    if (!result) result=xideDialogFormRow(view->window,toolbar,tools,34,0);
    if (!result) result = xuiLabelCreate(app->context, &view->status, &label);
    if (!result) result=xideDialogFormBlock(view->window,view->status,22,!gridHost);
    if (!result && view->dock) {
        xui_widget actions[]={view->buttons[CANCEL],view->buttons[APPLY]};
        result=xideDialogFormActions(view->window,actions,2);
        if (!result) result=xideDialogFormEnd(view->window);
    }
    return result;
}

static xide_form_table_view* allocateView(xide_app* app, int kind)
{
    xide_form_table_view* view=calloc(1,sizeof(*view));
    if (!view) return NULL;
    view->app=app;
    view->detailColumn=-1;
    view->dock=kind==DOCK_WINDOWS;
    if (kind==TABLE_COLUMNS) {
        view->previewRows=calloc(1,sizeof(*view->previewRows));
        if (!view->previewRows) { free(view); return NULL; }
    }
    if (kind==TABLE_ROWS || kind==TABLE_MERGES) {
        view->rows=calloc(1,sizeof(*view->rows));
        if (!view->rows) { free(view); return NULL; }
    }
    if (kind==TABLE_MERGES) {
        view->merges=calloc(1,sizeof(*view->merges));
        if (!view->merges) { free(view->rows); free(view); return NULL; }
        view->anchorRow=view->anchorColumn=view->dragRow=view->dragColumn=-1;
    }
    return view;
}

static int loadView(xide_form_table_view* view, uid_document* model, uid_id node, int memberId)
{
    if (view->detailColumn >= 0 && !showColumnDetail(view,-1)) return UID_ERROR;
    (void)xuiTableGridEndEdit(view->grid, 0);
    uid_node_info info;
    view->tableGrid=uidNodeGet(model,node,&info)==UID_OK && !strcmp(info.type,"xui.tableGrid");
    uidTableColumnsClear(&view->columns);
    uidDockWindowsClear(&view->windows);
    uid_value definition;
    int result = uidGetProperty(model,node,view->dock ? "windows" : "columns",&definition);
    if (result == UID_OK)
        result = view->dock ? uidDockWindowsRead(definition.text,&view->windows) : uidTableColumnsRead(definition.text,&view->columns);
    if (result == UID_OK && view->dock) result=uidDockReadActiveFlags(model,node,&view->windows);
    if (result != UID_OK) return result;
    if (view->previewRows) {
        uidTableRowsClear(view->previewRows);
        result=uidGetProperty(model,node,"rows",&definition);
        if (result==UID_OK) result=uidTableRowsRead(definition.text,view->previewRows);
        if (result!=UID_OK) return result;
    }
    view->dockMoveCount=view->lastDockId=0;
    for (int i=0;i<view->windows.count;++i) {
        int id=view->windows.items[i].id;
        if (id>view->lastDockId) view->lastDockId=id;
        if (uidDockWindowHasChildren(model,node,id))
            view->dockMoves[view->dockMoveCount++]=(uid_dock_window_move){id,id};
    }
    view->lastTableId = 0;
    for (int i=0; i<view->columns.count; ++i)
        if (view->columns.items[i].id > view->lastTableId) view->lastTableId = view->columns.items[i].id;
    if (view->editors) uidTableEditorRulesClear(view->editors);
    if (view->tableGrid && !view->merges) {
        result=uidGetProperty(model,node,"editorConfigs",&definition);
        if (result!=UID_OK) return result;
        if (strcmp(definition.text,"[]")) {
            if (!view->editors) view->editors=malloc(sizeof(*view->editors));
            if (!view->editors) return UID_ERROR;
            result=uidTableEditorRulesRead(definition.text,view->editors);
            if (result!=UID_OK) return result;
        }
    }
    if (view->rows) {
        uidTableRowsClear(view->rows);
        uidTableStylesClear(&view->cellStyles);
        uid_value value;
        result = uidGetProperty(model,node,"rows",&value);
        if (result == UID_OK) result = uidTableRowsRead(value.text,view->rows);
        if (result != UID_OK) return result;
        result=uidGetProperty(model,node,"cellStyles",&value);
        if (result==UID_OK) result=uidTableStylesRead(value.text,1,&view->cellStyles);
        if (result!=UID_OK) return result;
        view->lastTableId = 0;
        for (int i=0; i<view->rows->count; ++i)
            if (view->rows->items[i].id > view->lastTableId) view->lastTableId = view->rows->items[i].id;
        if (view->merges) {
            view->anchorRow = view->anchorColumn = view->dragRow = view->dragColumn = -1;
            result = uidGetProperty(model,node,"merges",&value);
            if (result == UID_OK) result = uidTableMergesRead(value.text,view->merges);
            if (result != UID_OK) return result;
        }
        xui_table_view_column_t headings[UID_MAX_TABLE_COLUMNS] = {0};
        for (int i = 0; i < view->columns.count; ++i) {
            const uid_table_column* column = &view->columns.items[i];
            headings[i] = (xui_table_view_column_t){.iId=column->id,.sTitle=column->title,
                .fWidth=(float)column->width,.iType=view->merges ? tableCellKinds[column->type] : rowCellKind(column->type,view->tableGrid)};
        }
        if (xuiTableGridSetColumnsCopy(view->grid,headings,view->columns.count) != XUI_OK) return UID_ERROR;
    }
    view->model = model;
    view->node = node;
    view->modelId = uidDocumentId(model);
    view->revision = uidDocumentRevision(model);
    if (refreshColumnPreview(view)!=XUI_OK) return UID_ERROR;
    xui_widget table = xuiTableGridGetTableView(view->grid);
    (void)xuiTableViewRefresh(table);
    int count=rowCount(table,view);
    int selected=count ? 0 : -1;
    for (int i=0;memberId>0 && i<count;++i) {
        int id=view->dock ? view->windows.items[i].id : view->columns.items[i].id;
        if (id==memberId) { selected=i; break; }
    }
    if (view->rows) (void)xuiTableViewSetSelectedCell(table,view->rows->count && view->columns.count ? 0 : -1,
                                                         view->rows->count && view->columns.count ? 0 : -1);
    else (void)xuiTableViewSetSelectedRow(table,selected);
    status(view, view->rows && !view->columns.count ? "请先在「表格列」中添加至少一列。" :
        view->merges ? (view->rows->count ? "拖过矩形区域，或分别选择矩形的两个角。" : "请先添加需要合并的示例数据行。") : "");
    if (view->columnPreview && selected>=0 && !view->columns.items[selected].hidden)
        (void)xuiTableViewSetSelectedCell(view->columnPreview,0,selected);
    return UID_OK;
}

static void revealTableMember(xide_form_table_view* view, int memberId)
{
    if (memberId<=0) return;
    xui_widget table=xuiTableGridGetTableView(view->grid);
    int row=xuiTableViewGetSelectedRow(table);
    if (row>=0) (void)xuiTableViewEnsureCellVisible(table,row,0);
}

int xideFormDockViewOpen(xide_form_table_view** owner, xide_app* app, uid_document* model, uid_id node,
                        xui_widget focus, int windowId)
{
    xide_form_table_view* view=*owner;
    if (!view) {
        view=allocateView(app,DOCK_WINDOWS);
        if (!view) return UID_ERROR;
        if (create(view,NULL)!=XUI_OK) { xideFormTableViewDestroy(view); return UID_ERROR; }
        *owner=view;
    }
    if (xideFormTableViewIsOpen(view)) return UID_BUSY;
    int result=loadView(view,model,node,windowId);
    if (result!=UID_OK) return result;
    (void)xideDialogSetFocusRestore(view->window,focus);
    if (xideDialogSetOpen(view->window,1)!=XUI_OK) return UID_ERROR;
    revealTableMember(view,windowId);
    return UID_OK;
}

int xideFormTableViewIsOpen(const xide_form_table_view* view)
{
    return view && xideDialogIsOpen(view->window);
}

static void destroyUnparented(xui_widget widget)
{
    if (widget && !xuiWidgetGetParent(widget)) (void)xuiWidgetDestroy(widget);
}

static void destroyViewControls(xide_form_table_view* view)
{
    if (!view) return;
    xideFormAssetViewDestroy(view->asset);
    destroyDockMoveDialog(view);
    xideFormTextViewDestroy(view->textView);
    xideFormDockWindowDestroy(view->dockWindow);
    for (int i=0;i<ACTIONS;++i) destroyUnparented(view->buttons[i]);
    destroyUnparented(view->grid);
    destroyUnparented(view->columnPreview);
    destroyUnparented(view->previewCaption);
    destroyUnparented(view->status);
}

static void freeView(xide_form_table_view* view)
{
    if (!view) return;
    uidTableColumnsClear(&view->columns);
    uidDockWindowsClear(&view->windows);
    if (view->rows) uidTableRowsClear(view->rows);
    if (view->previewRows) uidTableRowsClear(view->previewRows);
    uidTableStylesClear(&view->cellStyles);
    if (view->editors) uidTableEditorRulesClear(view->editors);
    free(view->editors);
    free(view->rows);
    free(view->previewRows);
    free(view->merges);
    free(view->directory);
    free(view);
}

void xideFormTableViewDestroy(xide_form_table_view* view)
{
    if (!view) return;
    destroyViewControls(view);
    if (view->window) xideDialogDestroy(view->window);
    freeView(view);
}

static void showTableSection(xide_form_table_editor* editor, int section)
{
    editor->active=section;
    for (int i=0;i<TABLE_SECTION_COUNT;++i) {
        xide_form_table_view* view=editor->sections[i];
        int visible=i==section;
        (void)xuiButtonSetSelected(editor->tabs[i],visible);
        (void)xuiWidgetSetVisible(view->grid,visible);
        (void)xuiWidgetSetVisible(view->status,visible);
        if (view->columnPreview) (void)xuiWidgetSetVisible(view->columnPreview,visible);
        if (view->previewCaption) (void)xuiWidgetSetVisible(view->previewCaption,visible);
        for (int j=0;j<ACTIONS;++j)
            if (view->buttons[j]) (void)xuiWidgetSetVisible(view->buttons[j],visible);
    }
    (void)xuiWidgetSetVisible(editor->fullText,section!=TABLE_MERGES);
    (void)xideDialogSetScroll(editor->window,0,0);
}

static void closeTableEditor(xui_widget widget, void* user)
{
    (void)widget;
    xide_form_table_editor* editor=user;
    xideFormAssetViewClose(editor->sections[TABLE_ROWS]->asset);
    (void)xuiTableGridEndEdit(editor->sections[editor->active]->grid,0);
    (void)xideDialogSetOpen(editor->window,0);
    for (int i=0;i<TABLE_SECTION_COUNT;++i) editor->sections[i]->model=NULL;
    uidDocumentDestroy(editor->draft);
    editor->draft=NULL;
    editor->source=NULL;
}

static int stageTableSection(xide_form_table_editor* editor)
{
    xide_form_table_view* view=editor->sections[editor->active];
    if (!view->merges && !xuiTableGridEndEdit(view->grid,1)) return 0;
    int result=applySection(view);
    if (result!=UID_OK) reportSectionError(view,result);
    return result==UID_OK;
}

static void changeTableSection(xui_widget widget, void* user)
{
    xide_form_table_editor* editor=user;
    int target=0;
    while (target<TABLE_SECTION_COUNT && editor->tabs[target]!=widget) ++target;
    if (target==TABLE_SECTION_COUNT || target==editor->active || !stageTableSection(editor)) return;
    xide_form_table_view* view=editor->sections[target];
    if (loadView(view,editor->draft,editor->node,0)!=UID_OK) {
        status(editor->sections[editor->active],"无法打开所选表格设置。");
        return;
    }
    showTableSection(editor,target);
    xideDialogLayoutAll(view->app);
}

static int commitTableDraft(xide_form_table_editor* editor, int grid)
{
    if (!uidAcceptResult(editor->source,editor->sourceId,editor->revision)) return UID_BUSY;
    const char* keys[]={"columns","rows","merges","rowStyles","cellStyles","data.selectedRow",
                        "data.selectedColumn","editorConfigs"};
    uid_change changes[sizeof(keys)/sizeof(*keys)];
    int count=0;
    /* These properties also carry the stable-ID remaps made by the section editors. */
    for (size_t i=0;i<sizeof(keys)/sizeof(*keys)-(grid ? 0 : 1);++i) {
        uid_value before, after;
        int result=uidGetProperty(editor->source,editor->node,keys[i],&before);
        if (!result) result=uidGetProperty(editor->draft,editor->node,keys[i],&after);
        if (result) return result;
        int changed=after.text ? !before.text || strcmp(before.text,after.text) : before.number!=after.number;
        if (changed) changes[count++]=(uid_change){editor->node,keys[i],after};
    }
    return count ? uidSetProperties(editor->source,changes,count) : UID_OK;
}

static void applyTableEditor(xui_widget widget, void* user)
{
    xide_form_table_editor* editor=user;
    if (!stageTableSection(editor)) return;
    xide_form_table_view* view=editor->sections[editor->active];
    int result=commitTableDraft(editor,view->tableGrid);
    if (result==UID_OK) closeTableEditor(widget,editor);
    else reportSectionError(view,result);
}

static void editSelectedFullText(xui_widget widget, void* user)
{
    (void)widget;
    xide_form_table_editor* editor=user;
    xide_form_table_view* view=editor->sections[editor->active];
    if (view->merges || !xuiTableGridEndEdit(view->grid,1)) return;
    xui_widget table=xuiTableGridGetTableView(view->grid);
    int row=xuiTableViewGetSelectedRow(table),column=0;
    if (view->rows || view->detailColumn>=0) (void)xuiTableViewGetSelectedCell(table,&row,&column);
    openFullText(view,row,column);
}

static int createTableEditor(xide_form_table_editor* editor, xide_app* app)
{
    int result=xideDialogCreate(app,&editor->window,"编辑表格",684,474,16);
    if (!result) result=xideDialogFormBegin(editor->window,550,390);
    for (int i=0;!result && i<TABLE_SECTION_COUNT;++i) {
        xui_button_desc_t desc={.iSize=sizeof(desc),.pFont=app->uiFont,.sText=sectionTitles[i]};
        result=xuiButtonCreate(app->context,&editor->tabs[i],&desc);
        if (!result) result=xuiButtonSetClick(editor->tabs[i],changeTableSection,editor);
    }
    if (!result) result=xideDialogFormRow(editor->window,editor->tabs,TABLE_SECTION_COUNT,34,0);
    if (!result) result=xuiWidgetCreate(app->context,&editor->gridHost);
    if (!result) result=xuiWidgetSetLayoutType(editor->gridHost,XUI_LAYOUT_COLUMN);
    for (int i=0;!result && i<TABLE_SECTION_COUNT;++i) {
        xide_form_table_view* view=allocateView(app,i);
        if (!view) return XUI_ERROR_OUT_OF_MEMORY;
        editor->sections[i]=view;
        view->window=editor->window;
        result=create(view,editor->gridHost);
    }
    xui_button_desc_t desc={.iSize=sizeof(desc),.pFont=app->uiFont,.sText="编辑全文"};
    if (!result) result=xuiButtonCreate(app->context,&editor->fullText,&desc);
    if (!result) result=xuiButtonSetClick(editor->fullText,editSelectedFullText,editor);
    desc.sText="取消";
    if (!result) result=xuiButtonCreate(app->context,&editor->cancel,&desc);
    if (!result) result=xuiButtonSetClick(editor->cancel,closeTableEditor,editor);
    desc.sText="应用";
    if (!result) result=xuiButtonCreate(app->context,&editor->apply,&desc);
    if (!result) result=xuiButtonSetClick(editor->apply,applyTableEditor,editor);
    xui_widget actions[]={editor->fullText,editor->cancel,editor->apply};
    if (!result) result=xideDialogFormActions(editor->window,actions,3);
    if (!result) result=xideDialogFormEnd(editor->window);
    if (!result) result=xideDialogSetCancel(editor->window,closeTableEditor,editor);
    return result;
}

int xideFormTableEditorOpen(xide_form_table_editor** owner, xide_app* app, uid_context* registry,
                            uid_document* model, uid_id node, const char* property, const char* formPath,
                            xui_widget focus, int columnId, int row)
{
    int section=optionIndex(sectionKeys,TABLE_SECTION_COUNT,property);
    if (section<0) return UID_UNSUPPORTED;
    xide_form_table_editor* editor=*owner;
    if (!editor) {
        editor=calloc(1,sizeof(*editor));
        if (!editor) return UID_ERROR;
        if (createTableEditor(editor,app)!=XUI_OK) { xideFormTableEditorDestroy(editor); return UID_ERROR; }
        *owner=editor;
    }
    if (xideFormTableEditorIsOpen(editor)) return UID_BUSY;
    char* snapshot=NULL;
    size_t length=0;
    int result=uidDocumentSerialize(model,&snapshot,&length);
    if (!result) result=uidDocumentLoad(registry,snapshot,length,&editor->draft);
    uidFree(snapshot);
    if (result!=UID_OK) return result;
    xide_form_table_view* rowsView=editor->sections[TABLE_ROWS];
    free(rowsView->directory);
    rowsView->directory=formPath ? xidePathDirectory(formPath) : xidePathResolve(NULL,".");
    if (!rowsView->directory) {
        closeTableEditor(NULL,editor);
        return UID_ERROR;
    }
    editor->source=model;
    editor->node=node;
    editor->sourceId=uidDocumentId(model);
    editor->revision=uidDocumentRevision(model);
    editor->active=section;
    xide_form_table_view* view=editor->sections[section];
    int member=section==TABLE_COLUMNS ? columnId : 0;
    result=loadView(view,editor->draft,node,member);
    if (result!=UID_OK) { closeTableEditor(NULL,editor); return result; }
    int column=-1;
    if ((section==TABLE_ROWS || section==TABLE_MERGES) && row>=0) {
        column=columnIndex(&view->columns,columnId);
        if (row>=view->rows->count || column<0) { closeTableEditor(NULL,editor); return UID_NOT_FOUND; }
    }
    if (section==TABLE_MERGES && column>=0) {
        char message[144];
        int index=selectedMerge(view->merges,row,column);
        if (index>=0) {
            const uid_table_merge* merge=&view->merges->items[index];
            row=merge->row;
            column=merge->column;
            snprintf(message,sizeof(message),"第 %d 行、第 %d 列起，跨 %d 行、%d 列。%s",
                     row+1,column+1,merge->rows,merge->columns,merge->enabled ? "已启用。" : "已停用。");
        } else {
            markMergeAnchor(view,row,column,message,sizeof(message));
            (void)xuiTableViewRefresh(xuiTableGridGetTableView(view->grid));
        }
        status(view,message);
    }
    showTableSection(editor,section);
    (void)xideDialogSetFocusRestore(editor->window,focus);
    if (xideDialogSetOpen(editor->window,1)!=XUI_OK) { closeTableEditor(NULL,editor); return UID_ERROR; }
    if (column>=0) {
        xui_widget table=xuiTableGridGetTableView(view->grid);
        (void)xuiTableViewSetSelectedCell(table,row,column);
        (void)xuiTableViewEnsureCellVisible(table,row,column);
        (void)xuiSetFocusWidget(app->context,table);
        if (section==TABLE_ROWS) {
            xui_table_view_cell_t cell;
            if (readCell(view->grid,row,column,&cell,view) && !cell.bReadOnly)
                (void)openAssetCell(view,row,column,&cell);
        }
    } else revealTableMember(view,member);
    return UID_OK;
}

int xideFormTableEditorIsOpen(const xide_form_table_editor* editor)
{
    return editor && xideDialogIsOpen(editor->window);
}

void xideFormTableEditorDestroy(xide_form_table_editor* editor)
{
    if (!editor) return;
    for (int i=0;i<TABLE_SECTION_COUNT;++i) {
        destroyUnparented(editor->tabs[i]);
        destroyViewControls(editor->sections[i]);
    }
    destroyUnparented(editor->fullText);
    destroyUnparented(editor->cancel);
    destroyUnparented(editor->apply);
    destroyUnparented(editor->gridHost);
    if (editor->window) xideDialogDestroy(editor->window);
    for (int i=0;i<TABLE_SECTION_COUNT;++i) freeView(editor->sections[i]);
    uidDocumentDestroy(editor->draft);
    free(editor);
}

typedef struct style_field {
    const char* label;
    int kind;
    size_t offset;
} style_field;

#define STYLE_FIELD(LABEL, TYPE, MEMBER) {LABEL,XUI_TABLE_CELL_TYPE_##TYPE,offsetof(uid_table_style,MEMBER)}
#define STYLE_COLORS \
    STYLE_FIELD("自定义颜色",BOOL,has_colors), STYLE_FIELD("背景",COLOR,background), \
    STYLE_FIELD("文字颜色",COLOR,text_color), STYLE_FIELD("网格线",COLOR,grid_color)
static const style_field rowStyleFields[] = {
    STYLE_FIELD("高度（0 为默认）",FLOAT,height), STYLE_FIELD("选中",BOOL,selected),
    STYLE_FIELD("禁用",BOOL,disabled), STYLE_COLORS,
};
enum { CELL_STYLE_TYPE, CELL_STYLE_TOOLTIP };
static const style_field cellStyleFields[] = {
    [CELL_STYLE_TYPE] = STYLE_FIELD("类型",ENUM,type),
    [CELL_STYLE_TOOLTIP] = STYLE_FIELD("提示文字",TEXT,tooltip),
    STYLE_FIELD("所跨行数",INT,row_span), STYLE_FIELD("所跨列数",INT,column_span),
    STYLE_FIELD("禁用",BOOL,disabled), STYLE_FIELD("编辑中",BOOL,editing),
    STYLE_FIELD("无效",BOOL,invalid), STYLE_FIELD("已修改",BOOL,dirty), STYLE_COLORS,
};
#undef STYLE_COLORS
#undef STYLE_FIELD
static const char* styleTypes[] = {"使用列类型",
#define STYLE_TYPE(ID, CONSTANT, LABEL, LEGACY) [1+ID]=LABEL,
    UID_TABLE_COLUMN_TYPES(STYLE_TYPE)
#undef STYLE_TYPE
};

struct xide_form_table_style_view {
    xide_app* app;
    xide_form_text_view* textView;
    xui_widget window, sample, fields, selection, tooltip, reset, cancel, apply;
    uid_document* model;
    uid_id node;
    uint64_t modelId, revision;
    int cells, row, column;
    int tooltipRow, tooltipColumn;
    uid_table_rows rows;
    uid_table_columns columns;
    uid_table_styles styles, rowStyles, cellStyles;
    char rowNames[UID_MAX_TABLE_ROWS][12];
    char values[sizeof(cellStyleFields)/sizeof(cellStyleFields[0])][24];
};

static int styleFieldCount(xui_widget grid, void* user)
{
    (void)grid;
    xide_form_table_style_view* view = user;
    if (view->row < 0) return 0;
    return view->cells ? (int)(sizeof(cellStyleFields)/sizeof(*cellStyleFields)) :
                         (int)(sizeof(rowStyleFields)/sizeof(*rowStyleFields));
}

static const style_field* styleField(const xide_form_table_style_view* view, int row)
{
    return (view->cells ? cellStyleFields : rowStyleFields) + row;
}

static uid_table_style* selectedStyle(xide_form_table_style_view* view)
{
    if (view->row < 0) return NULL;
    return uidTableStyleFind(&view->styles,view->rows.items[view->row].id,
                             view->cells ? view->columns.items[view->column].id : 0);
}

static int readStyleField(xui_widget grid, int row, int column, xui_table_view_cell_t* cell, void* user)
{
    xide_form_table_style_view* view = user;
    if (row < 0 || row >= styleFieldCount(grid,user) || column < 0 || column > 1) return 0;
    const style_field* field = styleField(view,row);
    if (!column) {
        *cell = (xui_table_view_cell_t){.sText=field->label,.iType=XUI_TABLE_CELL_TYPE_TEXT,.bReadOnly=1};
        return 1;
    }
    uid_table_style defaults = uidTableStyleDefault(0,0);
    const uid_table_style* style = selectedStyle(view);
    const void* value = (const char*)(style ? style : &defaults) + field->offset;
    char* buffer = view->values[row];
    size_t size = sizeof(view->values[0]);
    *cell = (xui_table_view_cell_t){.iType=field->kind,.sText=buffer};
    switch (field->kind) {
    case XUI_TABLE_CELL_TYPE_FLOAT: snprintf(buffer,size,"%.9g",*(const double*)value); break;
    case XUI_TABLE_CELL_TYPE_INT: snprintf(buffer,size,"%d",*(const int*)value); break;
    case XUI_TABLE_CELL_TYPE_COLOR: snprintf(buffer,size,"#%08X",*(const uint32_t*)value); break;
    case XUI_TABLE_CELL_TYPE_BOOL: cell->sText = *(const int*)value ? "true" : "false"; break;
    case XUI_TABLE_CELL_TYPE_ENUM: cell->sText = styleTypes[1+*(const int*)value]; break;
    default: cell->sText = *(char* const*)value ? *(char* const*)value : ""; break;
    }
    if (view->cells && row==CELL_STYLE_TOOLTIP) useFullTextEditor(cell);
    return 1;
}

static int configureStyleField(xui_widget grid, int row, int column, int type,
                               xui_table_grid_editor_config_t* config, void* user)
{
    if (column != 1 || row < 0 || row >= styleFieldCount(grid,user)) return 0;
    xide_form_table_style_view* view = user;
    const uid_table_style* style = selectedStyle(view);
    switch (type) {
    case XUI_TABLE_CELL_TYPE_ENUM:
        config->arrEnumItems = styleTypes;
        config->iEnumItemCount = UID_COLUMN_TYPES+1;
        config->iEnumSelected = style ? style->type+1 : 0;
        break;
    case XUI_TABLE_CELL_TYPE_INT:
        config->fMin = 1;
        config->fMax = styleField(view,row)->offset == offsetof(uid_table_style,row_span) ? UID_MAX_TABLE_ROWS : UID_MAX_TABLE_COLUMNS;
        config->fStep = 1;
        break;
    case XUI_TABLE_CELL_TYPE_FLOAT:
        config->fMin = 0;
        config->fMax = 65536;
        config->fStep = 0.5f;
        config->iPrecision = 2;
        break;
    case XUI_TABLE_CELL_TYPE_COLOR:
        config->bAlphaEnabled=1;
        break;
    default: break;
    }
    return 1;
}

static int validateStyleField(xui_widget grid, int row, int column, const char* text, int type, void* user)
{
    if (column != 1 || row < 0 || row >= styleFieldCount(grid,user) || !text) return 0;
    if (type == XUI_TABLE_CELL_TYPE_COLOR) return uidCommonParseColor(text,NULL);
    if (type == XUI_TABLE_CELL_TYPE_ENUM) return optionIndex(styleTypes,UID_COLUMN_TYPES+1,text) >= 0;
    if (type == XUI_TABLE_CELL_TYPE_BOOL) return !strcmp(text,"true") || !strcmp(text,"false");
    if (type == XUI_TABLE_CELL_TYPE_FLOAT) return validTableWidth(text);
    if (type == XUI_TABLE_CELL_TYPE_INT) {
        char* end;
        long number = strtol(text,&end,10);
        xui_table_grid_editor_config_t limits = {0};
        configureStyleField(grid,row,column,type,&limits,user);
        return end != text && !*end && number >= limits.fMin && number <= limits.fMax;
    }
    return strlen(text) <= UID_MAX_TEXT;
}

static int styleSampleCount(xui_widget widget, void* user)
{
    (void)widget;
    return ((xide_form_table_style_view*)user)->rows.count;
}

static int readStyleSample(xui_widget widget, int row, int column, xui_table_view_cell_t* cell, void* user)
{
    (void)widget;
    xide_form_table_style_view* view = user;
    if (row < 0 || row >= view->rows.count || column < 0 || column > view->columns.count) return 0;
    int rowId = view->rows.items[row].id;
    *cell = (xui_table_view_cell_t){.iType=XUI_TABLE_CELL_TYPE_TEXT,.bReadOnly=1};
    if (column) {
        int columnId = view->columns.items[column-1].id;
        cell->sText = uidTableRowText(&view->rows.items[row],columnId);
        cell->iType = tableCellKinds[view->columns.items[column-1].type];
        const uid_table_styles* styles = view->cells ? &view->styles : &view->cellStyles;
        const uid_table_style* style = uidTableStyleFind(styles,rowId,columnId);
        if (style) {
            if (style->type>=0) cell->iType=tableCellKinds[style->type];
            cell->sTooltip = style->tooltip;
            cell->bEditing = style->editing;
            cell->bInvalid = style->invalid;
            cell->bDirty = style->dirty;
            cell->bHasStyle = style->has_colors;
            cell->iBackgroundColor = style->background;
            cell->iTextColor = style->text_color;
            cell->iGridColor = style->grid_color;
        }
    } else cell->sText = view->rowNames[row];
    return 1;
}

static void refreshStyleSample(xide_form_table_style_view* view)
{
    const uid_table_styles* styles = view->cells ? &view->rowStyles : &view->styles;
    xui_table_view_row_t rows[UID_MAX_TABLE_ROWS] = {0};
    for (int i=0; i<view->rows.count; ++i) {
        const uid_table_style* style = uidTableStyleFind(styles,view->rows.items[i].id,0);
        if (!style) continue;
        /* The picker allows selecting even a runtime-disabled row. */
        rows[i] = (xui_table_view_row_t){.fHeight=(float)style->height,.bHasStyle=style->has_colors,
            .iBackgroundColor=style->background,.iTextColor=style->text_color,.iGridColor=style->grid_color};
    }
    (void)xuiTableViewSetRows(view->sample,rows,view->rows.count);
    (void)xuiTableViewRefresh(view->sample);
}

static int storeStyleField(xide_form_table_style_view* view,int row,const char* text)
{
    const style_field* field = styleField(view,row);
    int type=field->kind;
    char* copy = type == XUI_TABLE_CELL_TYPE_TEXT && *text ? _strdup(text) : NULL;
    if (type == XUI_TABLE_CELL_TYPE_TEXT && *text && !copy) return UID_ERROR;
    uid_table_style* style = selectedStyle(view);
    if (!style) {
        uid_table_style initial = uidTableStyleDefault(view->rows.items[view->row].id,
                                    view->cells ? view->columns.items[view->column].id : 0);
        int result=uidTableStylesAppend(&view->styles,initial);
        if (result!=UID_OK) {
            free(copy);
            return result;
        }
        style = &view->styles.items[view->styles.count-1];
    }
    void* value = (char*)style + field->offset;
    switch (type) {
    case XUI_TABLE_CELL_TYPE_FLOAT: *(double*)value = strtod(text,NULL); break;
    case XUI_TABLE_CELL_TYPE_INT: *(int*)value = (int)strtol(text,NULL,10); break;
    case XUI_TABLE_CELL_TYPE_BOOL: *(int*)value = !strcmp(text,"true"); break;
    case XUI_TABLE_CELL_TYPE_ENUM: *(int*)value = optionIndex(styleTypes,UID_COLUMN_TYPES+1,text)-1; break;
    case XUI_TABLE_CELL_TYPE_COLOR: {
        if (!uidCommonParseColor(text,value)) return UID_INVALID;
        style->has_colors = 1;
        break;
    }
    default: free(*(char**)value); *(char**)value = copy; break;
    }
    (void)xuiWidgetSetEnabled(view->reset,1);
    refreshStyleSample(view);
    xgeRenderRequest();
    return UID_OK;
}

static void writeStyleField(xui_widget grid, int row, int column, const char* text, int type, void* user)
{
    xide_form_table_style_view* view = user;
    if (validateStyleField(grid,row,column,text,type,user) && storeStyleField(view,row,text)!=UID_OK)
        (void)xuiLabelSetText(view->selection,"无法保存样式字段。");
}

static int applyStyleTooltip(const char* text,void* user)
{
    xide_form_table_style_view* view=user;
    if (!xideFormTableStyleViewIsOpen(view) || !view->cells || view->row!=view->tooltipRow ||
        view->column!=view->tooltipColumn ||
        !validateStyleField(view->fields,CELL_STYLE_TOOLTIP,1,text,XUI_TABLE_CELL_TYPE_TEXT,view)) return UID_INVALID;
    int result=storeStyleField(view,CELL_STYLE_TOOLTIP,text);
    if (result==UID_OK) (void)xuiTableViewRefresh(xuiTableGridGetTableView(view->fields));
    return result;
}

static void openStyleTooltip(xide_form_table_style_view* view)
{
    if (!view->cells || view->row<0 || xideFormTextViewIsOpen(view->textView)) return;
    const uid_table_style* style=selectedStyle(view);
    view->tooltipRow=view->row;
    view->tooltipColumn=view->column;
    if (xideFormTextViewOpenDraft(&view->textView,view->app,"提示文字",style ? style->tooltip : NULL,
                                   xuiTableGridGetTableView(view->fields),applyStyleTooltip,view)!=UID_OK)
        (void)xuiLabelSetText(view->selection,"无法打开提示文字编辑器。");
}

static int editStyleCell(xui_widget grid,int row,int column,const xui_table_view_cell_t* cell,
                         xui_rect_t anchor,void* user)
{
    (void)grid;
    (void)anchor;
    if (row!=CELL_STYLE_TOOLTIP || column!=1 || cell->iType!=XUI_TABLE_CELL_TYPE_CUSTOM) return 0;
    openStyleTooltip(user);
    return 1;
}

static void selectStyle(xui_widget widget, int row, int column, int mode, void* user)
{
    (void)mode;
    xide_form_table_style_view* view = user;
    if (!xuiTableGridEndEdit(view->fields,1)) {
        if (view->cells) (void)xuiTableViewSetSelectedCell(widget,view->row,view->column+1);
        else (void)xuiTableViewSetSelectedRow(widget,view->row);
        return;
    }
    view->row = row >= 0 && row < view->rows.count ? row : -1;
    view->column = column-1;
    if (view->cells && (column <= 0 || column > view->columns.count)) view->row = -1;
    char caption[UID_MAX_TEXT+64];
    if (view->row < 0) snprintf(caption,sizeof(caption),"%s",view->rows.count ? "请在表格中选择要设置的位置。" : "请先添加示例数据行。");
    else if (view->cells) snprintf(caption,sizeof(caption),"第 %d 行 · %s",row+1,view->columns.items[view->column].title);
    else snprintf(caption,sizeof(caption),"第 %d 行",row+1);
    (void)xuiLabelSetText(view->selection,caption);
    (void)xuiWidgetSetEnabled(view->reset,selectedStyle(view) != NULL);
    (void)xuiWidgetSetEnabled(view->tooltip,view->cells && view->row>=0);
    xui_widget fields = xuiTableGridGetTableView(view->fields);
    (void)xuiTableViewSetOffset(fields,0,0);
    (void)xuiTableViewRefresh(fields);
    xgeRenderRequest();
}

static void styleAction(xui_widget widget, void* user)
{
    xide_form_table_style_view* view = user;
    if (widget == view->cancel) {
        (void)xuiTableGridEndEdit(view->fields,0);
        (void)xideDialogSetOpen(view->window,0);
        return;
    }
    if (!xuiTableGridEndEdit(view->fields,1)) return;
    if (widget==view->tooltip) {
        openStyleTooltip(view);
        return;
    }
    if (widget == view->reset) {
        uid_table_style* style = selectedStyle(view);
        if (style) uidTableStylesRemove(&view->styles,(int)(style-view->styles.items));
        refreshStyleSample(view);
        selectStyle(view->sample,view->row,view->column+1,0,view);
        return;
    }
    if (!uidAcceptResult(view->model,view->modelId,view->revision)) {
        (void)xuiLabelSetText(view->selection,"窗体已更新，请取消后重新打开样式窗口。");
        return;
    }
    char* json = NULL;
    int result = uidTableStylesWrite(&view->styles,view->cells,&json);
    if (result == UID_OK) result = uidSetProperty(view->model,view->node,view->cells ? "cellStyles" : "rowStyles",uidArray(json));
    uidFree(json);
    if (result == UID_OK) (void)xideDialogSetOpen(view->window,0);
    else (void)xuiLabelSetText(view->selection,"无法应用样式，请检查设置。");
}

static int createStyleView(xide_form_table_style_view* view, xide_app* app)
{
    static const xui_table_view_column_t columns[] = {
        {.sTitle="属性",.fWidth=146}, {.sTitle="值",.fWidth=202},
    };
    int result = xideDialogCreate(app,&view->window,"表格样式",810,440,16);
    if (!result) result = xideDialogFormBegin(view->window,740,385);
    xui_label_desc_t label = {.iSize=sizeof(label),.pFont=app->uiFont,.sText=""};
    if (!result) result = xuiLabelCreate(app->context,&view->selection,&label);
    if (!result) result = xideDialogFormBlock(view->window,view->selection,26,0);
    if (!result) result = xuiTableViewCreate(app->context,&view->sample,NULL);
    if (!result && app->uiFont) result = xuiTableViewSetFont(view->sample,app->uiFont);
    if (!result) result = xuiTableViewSetAdapter(view->sample,styleSampleCount,readStyleSample,view);
    if (!result) result = xuiTableViewSetSelect(view->sample,selectStyle,view);
    if (!result) result = xuiTableGridCreate(app->context,&view->fields,NULL);
    if (!result && app->uiFont) result = xuiTableGridSetFont(view->fields,app->uiFont);
    if (!result) result = xuiTableGridSetColumnsCopy(view->fields,columns,2);
    if (!result) result = xuiTableGridSetAdapter(view->fields,styleFieldCount,readStyleField,writeStyleField,view);
    if (!result) result = xuiTableGridSetValidate(view->fields,validateStyleField,view);
    if (!result) result = xuiTableGridSetEditor(view->fields,editStyleCell,view);
    if (!result) result = xuiTableGridSetEditorConfig(view->fields,configureStyleField,view);
    xui_widget panes[] = {view->sample,view->fields};
    if (!result) result = xideDialogFormRow(view->window,panes,2,290,1);
    xui_widget* buttons[] = {&view->tooltip,&view->reset,&view->cancel,&view->apply};
    const char* labels[] = {"编辑提示文字","恢复所选样式","取消","应用"};
    for (size_t i=0; !result && i<sizeof(buttons)/sizeof(*buttons); ++i) {
        xui_button_desc_t desc = {.iSize=sizeof(desc),.pFont=app->uiFont,.sText=labels[i]};
        result = xuiButtonCreate(app->context,buttons[i],&desc);
        if (!result) result = xuiButtonSetClick(*buttons[i],styleAction,view);
    }
    xui_widget actions[] = {view->tooltip,view->reset,view->cancel,view->apply};
    if (!result) result = xideDialogFormActions(view->window,actions,sizeof(actions)/sizeof(*actions));
    if (!result) result = xideDialogFormEnd(view->window);
    return result;
}

int xideFormTableStyleViewOpen(xide_form_table_style_view** owner, xide_app* app, uid_document* model,
                              uid_id node, xui_widget focus, int cells, int row, int columnId)
{
    xide_form_table_style_view* view = *owner;
    if (!view) {
        view = calloc(1,sizeof(*view));
        if (!view) return UID_ERROR;
        view->app = app;
        view->row = view->column = -1;
        if (createStyleView(view,app) != XUI_OK) { xideFormTableStyleViewDestroy(view); return UID_ERROR; }
        *owner = view;
    }
    if (xideFormTableStyleViewIsOpen(view)) return UID_BUSY;
    (void)xuiTableGridEndEdit(view->fields,0);
    view->row = view->column = -1;
    view->cells = cells;
    (void)xuiWidgetSetVisible(view->tooltip,cells);
    uidTableRowsClear(&view->rows);
    uidTableColumnsClear(&view->columns);
    uidTableStylesClear(&view->styles);
    uidTableStylesClear(&view->rowStyles);
    uidTableStylesClear(&view->cellStyles);
    uid_value rows, columns, rowStyles, cellStyles;
    if (uidGetProperty(model,node,"rows",&rows) != UID_OK || uidGetProperty(model,node,"columns",&columns) != UID_OK ||
        uidGetProperty(model,node,"rowStyles",&rowStyles) != UID_OK || uidGetProperty(model,node,"cellStyles",&cellStyles) != UID_OK) return UID_INVALID;
    int result = uidTableRowsRead(rows.text,&view->rows);
    if (result == UID_OK) result = uidTableColumnsRead(columns.text,&view->columns);
    if (result == UID_OK) result = uidTableStylesRead(rowStyles.text,0,cells ? &view->rowStyles : &view->styles);
    if (result == UID_OK) result = uidTableStylesRead(cellStyles.text,1,cells ? &view->styles : &view->cellStyles);
    if (result != UID_OK) return result;
    view->model = model;
    view->node = node;
    view->modelId = uidDocumentId(model);
    view->revision = uidDocumentRevision(model);
    xui_table_view_column_t headings[UID_MAX_TABLE_COLUMNS+1] = {{.sTitle="行",.fWidth=44}};
    for (int i=0; i<view->columns.count; ++i) {
        const uid_table_column* column = &view->columns.items[i];
        float width = (float)column->width;
        headings[i+1] = (xui_table_view_column_t){.sTitle=column->title,.fWidth=fminf(166,fmaxf(84,width))};
    }
    for (int i=0; i<view->rows.count; ++i) snprintf(view->rowNames[i],sizeof(view->rowNames[i]),"%d",i+1);
    if (xuiTableViewSetColumnsCopy(view->sample,headings,view->columns.count+1) != XUI_OK) return UID_ERROR;
    refreshStyleSample(view);
    int mode = cells ? XUI_TABLE_VIEW_SELECTION_CELL : XUI_TABLE_VIEW_SELECTION_ROW;
    (void)xuiTableViewSetSelectionMode(view->sample,mode);
    (void)xuiTableViewSetOffset(view->sample,0,0);
    int column=-1;
    if (row>=0) {
        if (cells) column=columnIndex(&view->columns,columnId)+1;
        if (row>=view->rows.count || (cells && !column)) return UID_NOT_FOUND;
    } else if (view->rows.count && (!cells || view->columns.count)) {
        row=0;
        if (cells) column=1;
    }
    if (cells) (void)xuiTableViewSetSelectedCell(view->sample,row,column);
    else (void)xuiTableViewSetSelectedRow(view->sample,row);
    selectStyle(view->sample,row,column,mode,view);
    (void)xuiWindowSetTitle(view->window,cells ? "单元格样式" : "行样式");
    (void)xideDialogSetFocusRestore(view->window,focus);
    if (xideDialogSetOpen(view->window,1)!=XUI_OK) return UID_ERROR;
    if (row>=0) (void)xuiTableViewEnsureCellVisible(view->sample,row,cells ? column : 0);
    return UID_OK;
}

int xideFormTableStyleViewIsOpen(const xide_form_table_style_view* view)
{
    return view && xideDialogIsOpen(view->window);
}

void xideFormTableStyleViewDestroy(xide_form_table_style_view* view)
{
    if (!view) return;
    xideFormTextViewDestroy(view->textView);
    xui_widget controls[] = {view->sample,view->fields,view->selection,view->tooltip,view->reset,view->cancel,view->apply};
    for (size_t i=0; i<sizeof(controls)/sizeof(*controls); ++i)
        if (controls[i] && !xuiWidgetGetParent(controls[i])) (void)xuiWidgetDestroy(controls[i]);
    if (view->window) xideDialogDestroy(view->window);
    uidTableRowsClear(&view->rows);
    uidTableColumnsClear(&view->columns);
    uidTableStylesClear(&view->styles);
    uidTableStylesClear(&view->rowStyles);
    uidTableStylesClear(&view->cellStyles);
    free(view);
}

struct xide_form_table_selection_view {
    uid_document* model;
    uid_id node;
    uint64_t modelId,revision;
    uid_preview* preview;
    xui_widget window,host,table,modeChoice,label,clear,cancel,apply;
    xui_widget position[2];
    int mode,row,column,syncing;
};

static void showTableSelection(xide_form_table_selection_view* view)
{
    int row=-1,column=-1;
    (void)xuiTableViewGetSelectedCell(view->table,&row,&column);
    const xui_table_view_column_t* heading=column>=0 ? xuiTableViewGetColumn(view->table,column) : NULL;
    char caption[UID_MAX_TEXT+64];
    if (row<0 && view->row>=0 && (view->mode==XUI_TABLE_VIEW_SELECTION_ROW || view->column>=0)) {
        snprintf(caption,sizeof(caption),"此位置在当前预览中不可选。行号和列号仍可保存到窗体。");
    } else if (!xuiTableViewGetRowCount(view->table)) {
        snprintf(caption,sizeof(caption),"请先在示例数据表单中添加行。");
    } else if (row<0) {
        snprintf(caption,sizeof(caption),"未选中。可在预览中点选行或单元格。");
    } else if (heading) {
        snprintf(caption,sizeof(caption),"第 %d 行 · %s",row+1,heading->sTitle ? heading->sTitle : "");
    } else snprintf(caption,sizeof(caption),"第 %d 行",row+1);
    (void)xuiLabelSetText(view->label,caption);
    xgeRenderRequest();
}

static int readTablePosition(xide_form_table_selection_view* view)
{
    const int limits[]={UID_MAX_TABLE_ROWS,UID_MAX_TABLE_COLUMNS};
    int values[2];
    for (int i=0;i<2;++i) {
        const char* text=xuiInputGetText(view->position[i]);
        char* end;
        long value=strtol(text,&end,10);
        if (end==text || *end || value<0 || value>limits[i]) return 0;
        values[i]=(int)value-1;
    }
    view->row=values[0];
    view->column=values[1];
    return 1;
}

static void syncTablePosition(xide_form_table_selection_view* view)
{
    const int values[]={view->row,view->column};
    view->syncing=1;
    for (int i=0;i<2;++i) {
        char number[16];
        snprintf(number,sizeof(number),"%d",values[i]+1);
        (void)xuiInputSetText(view->position[i],number);
    }
    (void)xuiWidgetSetEnabled(view->position[1],view->mode==XUI_TABLE_VIEW_SELECTION_CELL);
    (void)xuiWidgetSetEnabled(view->apply,1);
    view->syncing=0;
}

static void editTablePosition(xui_widget widget,const char* text,void* user)
{
    (void)widget;
    (void)text;
    xide_form_table_selection_view* view=user;
    if (view->syncing) return;
    int valid=readTablePosition(view);
    (void)xuiWidgetSetEnabled(view->apply,valid);
    if (!valid) {
        (void)xuiLabelSetText(view->label,"请输入有效的行号和列号。0 表示不选中。");
        xgeRenderRequest();
        return;
    }
    if (view->mode==XUI_TABLE_VIEW_SELECTION_ROW) {
        (void)xuiTableViewSetSelectedRow(view->table,-1);
        (void)xuiTableViewSetSelectedRow(view->table,view->row);
    } else {
        (void)xuiTableViewSetSelectedCell(view->table,-1,-1);
        if (view->column>=0) (void)xuiTableViewSetSelectedCell(view->table,view->row,view->column);
    }
    showTableSelection(view);
}

static void selectInitialTableCell(xui_widget widget,int row,int column,int mode,void* user)
{
    (void)widget;
    xide_form_table_selection_view* view=user;
    if (view->syncing) return;
    view->row=row;
    if (mode==XUI_TABLE_VIEW_SELECTION_CELL) view->column=column;
    syncTablePosition(view);
    showTableSelection(view);
}

static void selectTableMode(xui_widget widget,int index,int value,void* user)
{
    (void)widget;
    (void)value;
    xide_form_table_selection_view* view=user;
    if (view->syncing || index<0 || index>1 || index==view->mode) return;
    if (xuiTableViewSetSelectionMode(view->table,index)!=XUI_OK) return;
    view->mode=index;
    if (index==XUI_TABLE_VIEW_SELECTION_CELL && view->row>=0 && view->column>=0)
        (void)xuiTableViewSetSelectedCell(view->table,view->row,view->column);
    int row=-1,column=-1;
    (void)xuiTableViewGetSelectedCell(view->table,&row,&column);
    selectInitialTableCell(view->table,row,column,index,view);
}

static void tableSelectionAction(xui_widget widget,void* user)
{
    xide_form_table_selection_view* view=user;
    if (widget==view->cancel) {
        (void)xideDialogSetOpen(view->window,0);
        return;
    }
    if (widget==view->clear) {
        if (view->mode==XUI_TABLE_VIEW_SELECTION_ROW) (void)xuiTableViewSetSelectedRow(view->table,-1);
        else (void)xuiTableViewSetSelectedCell(view->table,-1,-1);
        view->row=view->column=-1;
        syncTablePosition(view);
        showTableSelection(view);
        return;
    }
    if (!uidAcceptResult(view->model,view->modelId,view->revision)) {
        (void)xuiLabelSetText(view->label,"窗体已更新，请重新打开初始选中位置表单。");
        return;
    }
    if (!readTablePosition(view)) return;
    const char* keys[]={"behavior.selectionMode","data.selectedRow","data.selectedColumn"};
    const int values[]={view->mode,view->row,view->column};
    uid_change changes[3];
    int count=0,result=UID_OK;
    for (int i=0;i<3 && !result;++i) {
        uid_value old;
        result=uidGetProperty(view->model,view->node,keys[i],&old);
        if (!result && old.number!=values[i])
            changes[count++]=(uid_change){view->node,keys[i],uidNumber(values[i])};
    }
    if (!result && count) result=uidSetProperties(view->model,changes,count);
    if (!result) (void)xideDialogSetOpen(view->window,0);
    else (void)xuiLabelSetText(view->label,"无法应用初始选中位置。");
}

static int buildTableSelectionView(xide_form_table_selection_view* view,xide_app* app)
{
    int result=xideDialogCreate(app,&view->window,"表格初始选中位置",680,490,16);
    if (!result) result=xideDialogFormBegin(view->window,530,355);
    static const char* modes[]={"单元格","整行"};
    xui_combobox_desc_t choice={.iSize=sizeof(choice),.pFont=app->uiFont};
    if (!result) result=xuiComboBoxCreate(app->context,&view->modeChoice,&choice);
    if (!result) result=xuiComboBoxSetItems(view->modeChoice,modes,2);
    if (!result) result=xuiWidgetSetAccessibleName(view->modeChoice,"选择方式");
    if (!result) result=xuiComboBoxSetSelect(view->modeChoice,selectTableMode,view);
    if (!result) result=xideDialogFormField(view->window,"选择方式",view->modeChoice,NULL,NULL);
    const char* coordinates[]={"行号","列号"};
    for (int i=0;i<2 && !result;++i) {
        xui_input_desc_t input={.iSize=sizeof(input),.pFont=app->uiFont,.sPlaceholder=coordinates[i]};
        result=xuiInputCreate(app->context,&view->position[i],&input);
        if (!result) result=xuiWidgetSetAccessibleName(view->position[i],coordinates[i]);
        if (!result) result=xuiInputSetChange(view->position[i],editTablePosition,view);
    }
    if (!result) result=xideDialogFormField(view->window,"行号和列号（0 表示无）",view->position[0],view->position[1],NULL);
    if (!result) result=xuiWidgetCreate(app->context,&view->host);
    if (!result) result=xuiWidgetSetLayoutType(view->host,XUI_LAYOUT_DOCK);
    if (!result) result=xideDialogFormBlock(view->window,view->host,280,1);
    xui_label_desc_t label={.iSize=sizeof(label),.pFont=app->uiFont,.sText=""};
    if (!result) result=xuiLabelCreate(app->context,&view->label,&label);
    if (!result) result=xideDialogFormBlock(view->window,view->label,24,0);
    xui_widget* buttons[]={&view->clear,&view->cancel,&view->apply};
    const char* labels[]={"清除选中","取消","应用"};
    for (int i=0;i<3 && !result;++i) {
        xui_button_desc_t button={.iSize=sizeof(button),.pFont=app->uiFont,.sText=labels[i]};
        result=xuiButtonCreate(app->context,buttons[i],&button);
        if (!result) result=xuiButtonSetClick(*buttons[i],tableSelectionAction,view);
    }
    xui_widget actions[]={view->clear,view->cancel,view->apply};
    if (!result) result=xideDialogFormActions(view->window,actions,3);
    if (!result) result=xideDialogFormEnd(view->window);
    return result;
}

static int tableSampleProperty(const char* key)
{
    return !strcmp(key,"columns") || !strcmp(key,"rows") || !strcmp(key,"rowStyles") ||
           !strcmp(key,"cellStyles") || !strcmp(key,"merges") || !strcmp(key,"editorConfigs") ||
           !strncmp(key,"appearance.",11) || !strncmp(key,"behavior.",9) ||
           !strncmp(key,"metrics.",8) || !strncmp(key,"value.",6);
}

static int createTableSelectionSample(xide_form_table_selection_view* view,xide_app* app,
                                      uid_context* registry,uid_document* model,uid_id id)
{
    uid_node_info node;
    if (uidNodeGet(model,id,&node)!=UID_OK) return UID_NOT_FOUND;
    const uid_control_desc* control=uidFindControl(registry,node.type);
    if (!control) return UID_UNSUPPORTED;
    uid_document* copy=NULL;
    uid_snapshot* snapshot=NULL;
    uid_id sample;
    int result=uidDocumentCreate(registry,"TableSelection",&copy);
    if (!result) result=uidBegin(copy,"Create table selection preview");
    if (!result) result=uidAddNode(copy,node.type,uidDocumentRoot(copy),"content",&sample);
    for (int i=0;!result && i<control->property_count;++i) {
        const char* key=control->properties[i].id;
        if (!tableSampleProperty(key) || !uidLayoutHas(model,id,key)) continue;
        uid_value value;
        result=uidGetProperty(model,id,key,&value);
        if (!result) result=uidSetProperty(copy,sample,key,value);
    }
    if (!result) result=uidCommit(copy);
    if (!result) result=uidSnapshotCreate(copy,&snapshot);
    if (!result) result=uidPreviewCreate(registry,snapshot,app->context,view->host,app->uiFont,NULL,&view->preview);
    if (!result) {
        xui_widget root=uidPreviewRoot(view->preview), widget=uidPreviewNodeWidget(view->preview,sample);
        int grid=!strcmp(node.type,"xui.tableGrid");
        view->table=grid ? xuiTableGridGetTableView(widget) : widget;
        if (!view->table || xuiWidgetSetLayoutType(root,XUI_LAYOUT_DOCK) ||
            xuiWidgetSetDock(root,XUI_DOCK_FILL) || xuiWidgetSetDock(widget,XUI_DOCK_FILL) ||
            (grid && xuiTableGridSetEditMode(widget,XUI_TABLE_GRID_EDIT_DISPLAY)) ||
            xuiWidgetSetAccessibleName(view->table,"初始选中预览") ||
            xuiTableViewSetSelect(view->table,selectInitialTableCell,view)) result=UID_ERROR;
    }
    if (snapshot) uidSnapshotDestroy(snapshot);
    if (copy) uidDocumentDestroy(copy);
    if (result && view->preview) {
        uidPreviewDestroy(view->preview);
        view->preview=NULL;
        view->table=NULL;
    }
    return result;
}

int xideFormTableSelectionViewOpen(xide_form_table_selection_view** owner,xide_app* app,uid_context* registry,
                                   uid_document* model,uid_id id,xui_widget focus)
{
    xide_form_table_selection_view* view=*owner;
    if (!view) {
        view=calloc(1,sizeof(*view));
        if (!view) return UID_ERROR;
        if (buildTableSelectionView(view,app)!=XUI_OK) {
            xideFormTableSelectionViewDestroy(view);
            return UID_ERROR;
        }
        *owner=view;
    }
    if (xideFormTableSelectionViewIsOpen(view)) return UID_BUSY;
    uid_value mode,row,column;
    if (uidGetProperty(model,id,"behavior.selectionMode",&mode) ||
        uidGetProperty(model,id,"data.selectedRow",&row) ||
        uidGetProperty(model,id,"data.selectedColumn",&column)) return UID_NOT_FOUND;
    if (view->preview) uidPreviewDestroy(view->preview);
    view->preview=NULL;
    view->table=NULL;
    int result=createTableSelectionSample(view,app,registry,model,id);
    if (result) return result;
    view->model=model;
    view->node=id;
    view->modelId=uidDocumentId(model);
    view->revision=uidDocumentRevision(model);
    view->mode=(int)mode.number;
    view->row=(int)row.number;
    view->column=(int)column.number;
    view->syncing=1;
    (void)xuiComboBoxSetSelected(view->modeChoice,view->mode);
    view->syncing=0;
    syncTablePosition(view);
    (void)xideDialogSetFocusRestore(view->window,focus);
    if (xideDialogSetOpen(view->window,1)!=XUI_OK) return UID_ERROR;
    editTablePosition(NULL,NULL,view);
    return UID_OK;
}

int xideFormTableSelectionViewIsOpen(const xide_form_table_selection_view* view)
{
    return view && xideDialogIsOpen(view->window);
}

void xideFormTableSelectionViewDestroy(xide_form_table_selection_view* view)
{
    if (!view) return;
    if (view->preview) uidPreviewDestroy(view->preview);
    xui_widget parts[]={view->host,view->modeChoice,view->label,view->clear,view->cancel,view->apply,
                        view->position[0],view->position[1]};
    for (size_t i=0;i<sizeof(parts)/sizeof(*parts);++i)
        if (parts[i] && !xuiWidgetGetParent(parts[i])) (void)xuiWidgetDestroy(parts[i]);
    if (view->window) xideDialogDestroy(view->window);
    free(view);
}
