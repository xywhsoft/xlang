#include "uid_xui_internal.h"
#include <limits.h>
#include "uid_scalar_controls.h"
#include "uid_hyperlink_fields.h"
#include "uid_scroll_controls.h"
#include "uid_table_fields.h"
#include "uid_table_edit_xui.h"
#include "uid_tree_fields.h"
#include "uid_section_fields.h"
#include "uid_window_fields.h"
#include "uid_list_fields.h"
#include "uid_dock_fields.h"
#include "uid_display_fields.h"
#include "uid_canvas.h"
#include "uid_chart.h"
#include "uid_bar.h"
#include "uid_popup.h"
#include "uid_msgtip.h"
#include "uid_msgbox.h"
#include "uid_input_fields.h"
#include "uid_navigation.h"
#include "uid_picker.h"
#include "uid_cascader.h"
#include "uid_combo.h"
#include "uid_selection.h"
#include "uid_panel.h"
#include "uid_label.h"
#include "uid_dock_layout.h"
#include "uid_message.h"
#include "uid_timeline.h"
#include "uid_property_grid.h"
#include "uid_terminal.h"
#include "uid_markdown.h"
#include "uid_code_edit.h"
#include "uid_game.h"
#include "uid_graph.h"
#include "uid_layout.h"
#include "uid_common.h"
#include "uid_button.h"

#define TABLE_TYPE(ID, CONSTANT, LABEL, LEGACY) [ID] = XUI_TABLE_CELL_TYPE_##CONSTANT,
static const int table_types[UID_COLUMN_TYPES] = {UID_TABLE_COLUMN_TYPES(TABLE_TYPE)};
#undef TABLE_TYPE

static int editor_time_only(int mode) {
    return mode==XUI_DATE_PICKER_MODE_TIME || mode==XUI_DATE_PICKER_MODE_TIME_RANGE;
}

static int editor_clock(const char *text, int64_t *out) {
    int hour,minute,second=0,end=0;
    if (sscanf(text,"%d:%d:%d %n",&hour,&minute,&second,&end)!=3 || !end) {
        second=0;
        end=0;
        if (sscanf(text,"%d:%d %n",&hour,&minute,&end)!=2 || !end) return 0;
    }
    if (text[end] || hour<0 || hour>23 || minute<0 || minute>59 || second<0 || second>59) return 0;
    *out=hour*XRT_TIME_HOUR+minute*XRT_TIME_MINUTE+second*XRT_TIME_SECOND;
    return 1;
}

int uidTableEditorParseDate(const char *text, int mode, int64_t *out) {
    if (editor_time_only(mode)) return editor_clock(text,out);
    static const char *const formats[]={"%Y-%m-%d %T","%Y-%m-%d %H:%M","%Y-%m-%d",
                                        "%Y/%m/%d %T","%Y/%m/%d %H:%M","%Y/%m/%d"};
    xerror *previous=xrtTakeError();
    int matched=0;
    for (size_t i=0; !matched && i<sizeof(formats)/sizeof(*formats); ++i) {
        xtime time;
        matched=xrtTimeParse((xstrview){text,strlen(text)},(xstrview){formats[i],strlen(formats[i])},&time);
        xrtErrorFree(xrtTakeError());
        if (matched) *out=time;
    }
    if (!matched && (mode==XUI_DATE_PICKER_MODE_DATETIME || mode==XUI_DATE_PICKER_MODE_DATETIME_RANGE) && editor_clock(text,out)) {
        *out+=xrtDatePart(xrtNow());
        matched=1;
    }
    xrtSetErrorTake(previous);
    return matched;
}

void uidTableEditorFormatDate(int64_t value, int mode, char *text, size_t capacity) {
    const char *format=editor_time_only(mode) ? "%T" :
        mode==XUI_DATE_PICKER_MODE_DATE || mode==XUI_DATE_PICKER_MODE_DATE_RANGE ? "%Y-%m-%d" : "%Y-%m-%d %T";
    if (capacity) text[0]=0;
    (void)xrtTimeWrite(text,capacity,value,0,(xstrview){format,strlen(format)});
}

int uidParseDuration(const char *text,int64_t unit,int64_t *out) {
    if (editor_clock(text,out)) return 1;
    double total=0;
    int any=0;
    for (;;) {
        text+=strspn(text," \t,");
        if (!*text) break;
        char *end;
        double amount=strtod(text,&end);
        if (end==text || !isfinite(amount) || amount<0) return 0;
        text=end+strspn(end," \t");
        switch (*text) {
        case 'd': case 'D': total+=amount*XRT_TIME_DAY; ++text; break;
        case 'h': case 'H': total+=amount*XRT_TIME_HOUR; ++text; break;
        case 'm': case 'M': total+=amount*XRT_TIME_MINUTE; ++text; break;
        case 's': case 'S':
        default: total+=amount*unit; if (*text=='s' || *text=='S') ++text; break;
        }
        any=1;
    }
    if (!any || !isfinite(total) || total>315537897599999.0) return 0;
    *out=(int64_t)llround(total);
    return 1;
}

int uidTableEditorParseSpan(const char *text,int64_t *out)
{
    return uidParseDuration(text,1,out);
}

static int configure_editor_numbers(const uid_table_editor_numbers *n, int type, int column,
                                    xui_table_grid_editor_config_t *config) {
    unsigned flags = n->present;
    if (type == XUI_TABLE_CELL_TYPE_INT || type == XUI_TABLE_CELL_TYPE_FLOAT) {
        if (flags & (UID_EDIT_MIN|UID_EDIT_MAX)) {
            const int integer=type==XUI_TABLE_CELL_TYPE_INT;
            config->fMin = (flags & UID_EDIT_MIN) ? (float)n->minimum : integer ? (float)INT_MIN : -1000000000.0f;
            config->fMax = (flags & UID_EDIT_MAX) ? (float)n->maximum : integer ? (float)INT_MAX : 1000000000.0f;
        }
        if ((flags & UID_EDIT_STEP) && !column) config->fStep=(float)n->step;
        if ((flags & UID_EDIT_PRECISION) && (!column || type == XUI_TABLE_CELL_TYPE_FLOAT)) config->iPrecision=n->precision;
    } else flags &= UID_EDIT_NULLABLE;
    if (flags & UID_EDIT_NULLABLE) config->bNullable=n->nullable;
    return flags != 0;
}

void uidTableEditorConfigureRule(const uid_table_editor_rule *rule,int type,
                                 xui_table_grid_editor_config_t *config,xui_combobox_item_t *choices)
{
    configure_editor_numbers(&rule->numbers,type,0,config);
    switch (type) {
    case XUI_TABLE_CELL_TYPE_ENUM:
        if (rule->choice_count) {
            for (int j=0; j<rule->choice_count; ++j) {
                const uid_table_editor_choice *choice=&rule->choices[j];
                choices[j]=(xui_combobox_item_t){.sText=choice->text,.iValue=choice->value,.bEnabled=choice->enabled};
            }
            config->arrEnumItems=NULL;
            config->arrEnumEnabled=NULL;
            config->arrEnumItemData=choices;
            config->iEnumItemCount=rule->choice_count;
            config->iEnumSelected=-1;
        }
        if (rule->present & UID_EDIT_SELECTED) config->iEnumSelected=rule->selected;
        if (rule->present & UID_EDIT_USE_VALUE) config->bEnumUseValue=rule->use_value;
        if (rule->present & UID_EDIT_SELECTED_VALUE) config->iEnumSelectedValue=rule->selected_value;
        break;
    case XUI_TABLE_CELL_TYPE_COLOR:
        if (rule->present & UID_EDIT_ALPHA) config->bAlphaEnabled=rule->alpha;
        if (rule->palette_count) { config->arrPalette=rule->palette; config->iPaletteCount=rule->palette_count; }
        break;
    case XUI_TABLE_CELL_TYPE_PICKER:
    case XUI_TABLE_CELL_TYPE_CUSTOM:
    case XUI_TABLE_CELL_TYPE_FILE:
    case XUI_TABLE_CELL_TYPE_IMAGE:
        if (rule->action) config->sActionText=rule->action;
        if (rule->filter) config->sFileFilter=rule->filter;
        break;
    case XUI_TABLE_CELL_TYPE_DATE:
    case XUI_TABLE_CELL_TYPE_TIME:
    case XUI_TABLE_CELL_TYPE_DATETIME:
        if (rule->present & UID_EDIT_DATE_MODE) { config->iDateMode=rule->date_mode; config->bDateModeSet=1; }
        if (rule->present & UID_EDIT_SECONDS) config->bShowSecond=rule->seconds;
        if (rule->present & UID_EDIT_DATE_MIN) { config->tDateMin=rule->date_minimum; config->bDateHasMin=1; }
        if (rule->present & UID_EDIT_DATE_MAX) { config->tDateMax=rule->date_maximum; config->bDateHasMax=1; }
        if (rule->present & UID_EDIT_SPAN) config->tDefaultRangeSpan=rule->span;
        if (rule->format) config->sDateFormat=rule->format;
        if (rule->separator) config->sRangeSeparator=rule->separator;
        break;
    default: break;
    }

}

int uidTableEditorsConfigure(const uid_table_editor_rules *rules, const uid_table_editor_numbers *column_numbers,
    int row, int column, int type, xui_table_grid_editor_config_t *config, xui_combobox_item_t *choices) {
    int matched=0;
    for (int i=0; rules && i<rules->count; ++i) {
        const uid_table_editor_rule *rule=&rules->items[i];
        if ((rule->row && rule->row!=row) || (rule->column && rule->column!=column) ||
            (rule->type>=0 && table_types[rule->type]!=type)) continue;
        matched=1;
        uidTableEditorConfigureRule(rule,type,config,choices);
    }
    /* Column limits and precision take precedence over matching rules, as in XGE. */
    if (column_numbers && configure_editor_numbers(column_numbers,type,1,config)) matched=1;
    return matched;
}

typedef struct uid_table_preview {
    uid_table_rows rows;
    uid_table_merges merges;
    uid_table_styles cell_styles;
    const uid_table_style *cells[UID_MAX_TABLE_ROWS][UID_MAX_TABLE_COLUMNS];
    uid_table_editor_rules *editors;
    uid_table_editor_numbers editor_columns[UID_MAX_TABLE_COLUMNS];
    xui_combobox_item_t editor_choices[UID_MAX_TABLE_EDITOR_ITEMS];
    int columns[UID_MAX_TABLE_COLUMNS], types[UID_MAX_TABLE_COLUMNS];
    int column_count;
} uid_table_preview;

static int preview_table_count(xui_widget widget, void *user) {
    (void)widget;
    return ((uid_table_preview *)user)->rows.count;
}

static int preview_table_cell(xui_widget widget, int row, int column, xui_table_view_cell_t *cell, void *user) {
    (void)widget;
    uid_table_preview *table = user;
    if (row < 0 || row >= table->rows.count || column < 0 || column >= table->column_count) return 0;
    cell->sText = uidTableRowText(&table->rows.items[row], table->columns[column]);
    cell->iType = table->types[column];
    const uid_table_style *style = table->cells[row][column];
    if (style) {
        if (style->type >= 0) cell->iType = table_types[style->type];
        cell->sTooltip = style->tooltip;
        cell->iRowSpan = style->row_span;
        cell->iColSpan = style->column_span;
        cell->bDisabled = style->disabled;
        cell->bEditing = style->editing;
        cell->bInvalid = style->invalid;
        cell->bDirty = style->dirty;
        cell->bHasStyle = style->has_colors;
        cell->iBackgroundColor = style->background;
        cell->iTextColor = style->text_color;
        cell->iGridColor = style->grid_color;
    }
    for (int i = 0; i < table->merges.count; ++i) {
        const uid_table_merge *merge = &table->merges.items[i];
        if (merge->row != row || merge->column != column) continue;
        cell->iRowSpan = merge->enabled ? merge->rows : 1;
        cell->iColSpan = merge->enabled ? merge->columns : 1;
        break;
    }
    return 1;
}

static void preview_table_set(xui_widget widget, int row, int column, const char *text, int type, void *user) {
    (void)widget;
    (void)type;
    uid_table_preview *table = user;
    if (row >= 0 && row < table->rows.count && column >= 0 && column < table->column_count)
        (void)uidTableRowSetText(&table->rows.items[row], table->columns[column], text);
}

static int preview_table_config(xui_widget widget, int row, int column, int type,
                                 xui_table_grid_editor_config_t *config, void *user) {
    (void)widget;
    uid_table_preview *table=user;
    if (row<0 || row>=table->rows.count || column<0 || column>=table->column_count) return 0;
    return uidTableEditorsConfigure(table->editors,&table->editor_columns[column],table->rows.items[row].id,
                                     table->columns[column],type,config,table->editor_choices);
}

static int preview_table_styles(uid_instance *item, const uid_document *document, int grid) {
    uid_table_preview *table = item->table;
    uid_value rows, cells;
    if (uidGetProperty(document,item->id,"rowStyles",&rows) != UID_OK ||
        uidGetProperty(document,item->id,"cellStyles",&cells) != UID_OK) return UID_INVALID;
    if (strcmp(cells.text,"[]")) {
        int result = uidTableStylesRead(cells.text,1,&table->cell_styles);
        if (result != UID_OK) return result;
        for (int i = 0; i < table->cell_styles.count; ++i) {
            const uid_table_style *style = &table->cell_styles.items[i];
            int row = 0, column = 0;
            while (row < table->rows.count && table->rows.items[row].id != style->row) ++row;
            while (column < table->column_count && table->columns[column] != style->column) ++column;
            if (row < table->rows.count && column < table->column_count) table->cells[row][column] = style;
        }
    }
    if (!strcmp(rows.text,"[]")) return UID_OK;
    uid_table_styles styles;
    int result = uidTableStylesRead(rows.text,0,&styles);
    if (result != UID_OK) return result;
    xui_table_view_row_t native[UID_MAX_TABLE_ROWS] = {0};
    for (int i = 0; i < table->rows.count; ++i) {
        const uid_table_style *style = uidTableStyleFind(&styles,table->rows.items[i].id,0);
        if (!style) continue;
        native[i] = (xui_table_view_row_t){.fHeight=(float)style->height,.bSelected=style->selected,
            .bDisabled=style->disabled,.bHasStyle=style->has_colors,.iBackgroundColor=style->background,
            .iTextColor=style->text_color,.iGridColor=style->grid_color};
    }
    uidTableStylesClear(&styles);
    return grid ? xuiTableGridSetRows(item->widget,native,table->rows.count) :
                  xuiTableViewSetRows(item->widget,native,table->rows.count);
}

static int preview_table_init(uid_instance *item, const uid_document *document, int grid, int design) {
    uid_value rows, columns, merges;
    if (uidGetProperty(document, item->id, "rows", &rows) != UID_OK ||
        uidGetProperty(document, item->id, "columns", &columns) != UID_OK ||
        uidGetProperty(document, item->id, "merges", &merges) != UID_OK) return UID_INVALID;
    if (!strcmp(rows.text, "[]")) return UID_OK;
    uid_table_preview *table = calloc(1, sizeof(*table));
    if (!table) return UID_ERROR;
    item->table = table;
    int result = uidTableRowsRead(rows.text, &table->rows);
    if (result != UID_OK) return result;
    result = uidTableMergesRead(merges.text, &table->merges);
    if (result != UID_OK) return result;
    uid_table_columns column_list;
    result = uidTableColumnsRead(columns.text, &column_list);
    if (result != UID_OK) return result;
    table->column_count = column_list.count;
    int has_column_editor=0;
    for (int i = 0; i < column_list.count; ++i) {
        table->columns[i] = column_list.items[i].id;
        table->types[i] = table_types[column_list.items[i].type];
        table->editor_columns[i]=column_list.items[i].editor;
        has_column_editor |= column_list.items[i].editor.present != 0;
    }
    uidTableColumnsClear(&column_list);
    result = grid ? xuiTableGridSetAdapter(item->widget,preview_table_count,preview_table_cell,design ? NULL : preview_table_set,table)
                  : xuiTableViewSetAdapter(item->widget,preview_table_count,preview_table_cell,table);
    if (result == UID_OK && grid) {
        uid_value editors;
        result=uidGetProperty(document,item->id,"editorConfigs",&editors);
        if (result == UID_OK && strcmp(editors.text,"[]")) {
            table->editors=malloc(sizeof(*table->editors));
            result=table->editors ? uidTableEditorRulesRead(editors.text,table->editors) : UID_ERROR;
        }
        if (result == UID_OK && (has_column_editor || table->editors))
            result=xuiTableGridSetEditorConfig(item->widget,preview_table_config,table);
    }
    return result == UID_OK ? preview_table_styles(item,document,grid) : result;
}

int uidXuiSetTableColumns(xui_widget widget, const uid_document *document, uid_id id,
                          const uid_table_columns *columns, int grid, float zoom) {
    char ids[UID_MAX_TABLE_COLUMNS][24];
    xui_table_view_column_t native[UID_MAX_TABLE_COLUMNS]={0};
    for (int i=0;i<columns->count;++i) {
        const uid_table_column *column=&columns->items[i];
        snprintf(ids[i],sizeof(ids[i]),"column_%d",column->id);
        native[i]=(xui_table_view_column_t){.iId=column->id,.sId=column->key ? column->key : ids[i],.sTitle=column->title,
            .fWidth=(float)((column->width ? column->width : uid_num(document,id,"metrics.columnWidth",100))*zoom),
            .fMinWidth=(float)((column->has_limits ? column->minimum : 24)*zoom),
            .fMaxWidth=(float)((column->has_limits ? column->maximum : 2048)*zoom),
            .bVisible=!column->hidden,.bVisibleSet=1,.bResizable=column->resizable,.bResizableSet=1,
            .iAlign=column->align,.iType=table_types[column->type],.bHasStyle=column->has_style,
            .iBackgroundColor=column->background,.iTextColor=column->text_color,.iGridColor=column->grid_color};
    }
    return grid ? xuiTableGridSetColumnsCopy(widget,native,columns->count) :
                  xuiTableViewSetColumnsCopy(widget,native,columns->count);
}

static int apply_table_columns(xui_widget widget, const uid_document *document, uid_id id, int grid, float zoom) {
    uid_value value;
    uid_table_columns columns;
    int result=uidGetProperty(document,id,"columns",&value);
    if (!result) result=uidTableColumnsRead(value.text,&columns);
    if (result) return result;
    result=uidXuiSetTableColumns(widget,document,id,&columns,grid,zoom);
    uidTableColumnsClear(&columns);
    return result;
}

static int apply_table_selection(xui_widget view, const uid_document *document, uid_id id, int mode) {
    int row=(int)uid_num(document,id,"data.selectedRow",0);
    int column=(int)uid_num(document,id,"data.selectedColumn",-1);
    if (row>=xuiTableViewGetRowCount(view)) row=-1;
    if (mode==XUI_TABLE_VIEW_SELECTION_ROW) return xuiTableViewSetSelectedRow(view,row);
    if (column<0 || column>=xuiTableViewGetColumnCount(view)) row=-1;
    return xuiTableViewSetSelectedCell(view,row,row<0 ? -1 : column);
}

static int apply_table_style(xui_widget widget, const uid_document *document, uid_id id, int grid, float zoom) {
    xui_widget view = grid ? xuiTableGridGetTableView(widget) : widget;
#define TABLE_NUM(KEY, DEFAULT) uid_num(document,id,KEY,DEFAULT)
    float width=(float)(TABLE_NUM("metrics.columnWidth",100)*zoom);
    float rowHeight=(float)(TABLE_NUM("metrics.rowHeight",24)*zoom);
    float headerHeight=(float)(TABLE_NUM("metrics.headerHeight",26)*zoom);
    int mode = (int)TABLE_NUM("behavior.selectionMode",1);
    int styled=uidTableHasStyle(document,id,grid);
    if (grid && (styled || uidLayoutHas(document,id,"behavior.editMode"))) {
        int result=xuiTableGridSetEditMode(widget,(int)TABLE_NUM("behavior.editMode",1));
        if (result) return result;
    }
    if (!styled) {
        int result=xuiTableGridSetSelectionMode(widget,mode);
        if (!result && zoom!=1) result=xuiTableViewSetDefaultMetrics(view,width,rowHeight,headerHeight);
        return result ? result : apply_table_selection(view,document,id,mode);
    }
#define TABLE_COLOR(FIELD, KEY, LABEL, DEFAULT) .FIELD=(uint32_t)TABLE_NUM(KEY,DEFAULT),
    xui_table_view_colors_t colors = {UID_TABLE_BODY_COLORS(TABLE_COLOR)
        .iBarColor=(uint32_t)TABLE_NUM("appearance.trackColor",0xE4EBF3FFu),
        .iThumbColor=(uint32_t)TABLE_NUM("appearance.thumbColor",0xAAB8C8FFu)};
#undef TABLE_COLOR
    int scrollbar=(int)TABLE_NUM("behavior.scrollbarMode",0);
    int result;
    if (grid) {
        result=xuiTableGridSetSelectionMode(widget,mode);
        if (!result) result=xuiTableGridSetScrollbarMode(widget,scrollbar);
        if (!result) result=xuiTableGridSetDefaultMetrics(widget,width,rowHeight,headerHeight);
        if (!result) result=xuiTableGridSetColorStyle(widget,&colors);
    } else {
        result=xuiTableViewSetSelectionMode(view,mode);
        if (!result) result=xuiTableViewSetScrollbarMode(view,scrollbar);
        if (!result) result=xuiTableViewSetDefaultMetrics(view,width,rowHeight,headerHeight);
        if (!result) result=xuiTableViewSetColorStyle(view,&colors);
    }
#define TABLE_COLOR(FIELD, KEY, LABEL, DEFAULT) (uint32_t)TABLE_NUM(KEY,DEFAULT),
    const uint32_t scroll[] = {UID_TABLE_SCROLL_COLORS(TABLE_COLOR)};
#undef TABLE_COLOR
    if (!result) result=xuiTableViewSetScrollbarColors(view,scroll[0],scroll[1],scroll[2],scroll[3],scroll[4],scroll[5]);
    if (!result) result=apply_table_selection(view,document,id,mode);
    if (!result && !uidLayoutHas(document,id,"value.offsetX") && !uidLayoutHas(document,id,"value.offsetY"))
        result=xuiTableViewSetOffset(view,0,0);
#undef TABLE_NUM
    return result;
}

const uid_xui_adapter *uid_adapter(const uid_context *c, const char *type) {
    int i;
    for (i = 0; c && i < c->control_count; ++i)
        if (!strcmp(c->controls[i].id, type))
            return c->adapters[i];
    return NULL;
}
static void adapter_free(void *p) {
    uid_xui_adapter *a = p;
    free((void *)a->type);
    free((void *)a->c_runtime_type);
    free(a);
}
int uidXuiRegisterAdapter(uid_context *c, const uid_xui_adapter *a) {
    int i;
    uid_xui_adapter *copy;
    if (!c || !a || a->size != sizeof(*a) || !a->type || !a->create || !a->apply || c->callbacks)
        return UID_INVALID;
    for (i = 0; i < c->control_count; ++i)
        if (!strcmp(c->controls[i].id, a->type))
            break;
    if (i == c->control_count)
        return UID_NOT_FOUND;
    if (c->adapters[i])
        return UID_CONFLICT;
    copy = malloc(sizeof(*copy));
    if (!copy)
        return UID_ERROR;
    *copy = *a;
    copy->type = uid_dup(a->type);
    copy->c_runtime_type = uid_dup(a->c_runtime_type);
    if (!copy->type || !copy->c_runtime_type) {
        adapter_free(copy);
        return UID_ERROR;
    }
    c->adapters[i] = copy;
    c->free_adapter = adapter_free;
    return UID_OK;
}
static int box_paint(xui_widget w, xui_draw_context draw, uint32_t state, void *user) {
    xui_proxy_t p;
    xui_rect_t r = xuiWidgetGetContentRect(w);
    (void)state;
    if (xuiGetProxy(xuiWidgetGetContext(w), &p))
        return XUI_ERROR;
    p.drawRectFill(&p, draw, r, (uint32_t)(uintptr_t)user);
    return p.drawRectStroke(&p, draw, r, 1, 0xB9C7D8FFu);
}

static int widget_paint(xui_widget widget, xui_draw_context draw, uint32_t state, void *user) {
    (void)state;
    uid_instance *item = user;
    xui_proxy_t proxy;
    int result = xuiGetProxy(xuiWidgetGetContext(widget), &proxy);
    if (result != XUI_OK) return result;
    xui_rect_t bounds = xuiWidgetGetContentRect(widget);
    uint32_t background = (uint32_t)uid_num(item->scene->document,item->id,"appearance.backgroundColor",0xF7FBFFFFu);
    uint32_t border = (uint32_t)uid_num(item->scene->document,item->id,"appearance.borderColor",0x6F87A4FFu);
    result = proxy.drawRectFill(&proxy,draw,bounds,background);
    return result == XUI_OK ? proxy.drawRectStroke(&proxy,draw,bounds,1,border) : result;
}

static int create_widget(xui_context xui, xui_font font, const uid_document *document, uid_id id,
                         xui_widget *out, void *user) {
    (void)font;
    (void)document;
    (void)id;
    (void)user;
    int result = xuiWidgetCreate(xui, out);
    return result == XUI_OK ? xuiWidgetSetLayoutType(*out, XUI_LAYOUT_MANUAL) : result;
}

int uidToastCreatePreviewWidget(xui_context context, xui_widget *widget)
{
#ifdef XUI_HAS_TOAST_PREVIEW_WIDGET
    return xuiToastCreatePreviewWidget(context,widget);
#else
    return xuiWidgetCreate(context,widget);
#endif
}

static int create_toast_widget(xui_context context, xui_font font, const uid_document *document,
                               uid_id id, xui_widget *out, void *user)
{
    (void)font; (void)document; (void)id; (void)user;
    return uidToastCreatePreviewWidget(context,out);
}

xui_widget uid_scroll_frame(xui_widget widget) {
    if (!widget) return NULL;
    xui_context context = xuiWidgetGetContext(widget);
    xui_widget_type type = xuiWidgetGetType(widget);
    if (type == xuiScrollFrameGetType(context)) return widget;
    if (type == xuiScrollViewGetType(context)) return xuiScrollViewGetFrameWidget(widget);
    if (type == xuiPopupGetType(context)) return xuiPopupGetFrameWidget(widget);
    return NULL;
}

int uidXuiSetTreeItems(xui_widget widget, const uid_tree_items *tree) {
    xui_tree_view_node_t nodes[UID_MAX_TREE_ITEMS];
    for (int i = 0; i < tree->count; ++i) {
        const uid_tree_item *item = &tree->items[i];
        nodes[i] = (xui_tree_view_node_t){.iId=item->id,.iParent=item->parent,
            .iDepth=uidTreeDepth(tree,i),.sText=item->text,.bExpanded=item->expanded,.bEnabled=item->enabled,
            .bHasChildren=uidTreeHasChildren(tree,item->id),.bIconReserved=item->icon,
            .bCheckReserved=item->checkbox,.bChecked=item->checked};
    }
    return xuiTreeViewSetNodes(widget,tree->count ? nodes : NULL,tree->count);
}

static int create_advanced_input(xui_context context,xui_font font,const uid_document *document,uid_id id,
                                 xui_widget *out,void *user) {
    (void)document;
    (void)id;
    return uidInputCreate(context,font,(int)(intptr_t)user,out);
}

static int create_navigation(xui_context context,xui_font font,const uid_document *document,uid_id id,
                                 xui_widget *out,void *user) {
    (void)document;
    (void)id;
    return uidNavigationCreate(context,font,(int)(intptr_t)user,out);
}

static int create_selection(xui_context context,xui_font font,const uid_document *document,uid_id id,xui_widget *out,void *user)
{
    (void)document;
    (void)id;
    return uidSelectionCreate(context,font,(int)(intptr_t)user,out);
}

static xui_widget selection_host(xui_widget widget,const char *slot,void *user)
{
    (void)user;
    return slot && !strcmp(slot,"content") ? widget : NULL;
}

static int create_combo(xui_context context,xui_font font,const uid_document *document,uid_id id,xui_widget *out,void *user)
{
    (void)document;
    (void)id;
    (void)user;
    return uidComboCreate(context,font,out);
}

static int create_property_grid(xui_context context,xui_font font,const uid_document *doc,uid_id id,xui_widget *out,void *user)
{
    (void)doc;
    (void)id;
    (void)user;
    return uidGridCreate(context,font,out);
}

static int create_markdown(xui_context context,xui_font font,const uid_document *document,uid_id id,xui_widget *out,void *user)
{
    int kind=(int)(intptr_t)user;
    uid_markdown settings=uidMarkdownGet(document,id,kind);
    return uidMarkdownCreate(context,font,kind,&settings,1,out);
}

static int create_code_edit(xui_context context,xui_font font,const uid_document *document,uid_id id,xui_widget *out,void *user)
{
    (void)user;
    return uidCodeCreate(context,font,document,id,1,0,out);
}

static int create_terminal(xui_context context,xui_font font,const uid_document *document,uid_id id,xui_widget *out,void *user)
{
    (void)document;
    (void)id;
    (void)user;
    const xui_terminal_desc_t desc={.iSize=sizeof(desc),.pFont=font};
    return xuiTerminalCreate(context,out,&desc);
}

static int create_joystick(xui_context context,xui_font font,const uid_document *doc,uid_id id,xui_widget *out,void *user)
{
    (void)font;
    (void)user;
    const xui_virtual_joystick_desc_t style=uidJoystickStyle(doc,id,1);
    return xuiVirtualJoystickCreate(context,out,&style);
}

static int create_inventory(xui_context context,xui_font font,const uid_document *doc,uid_id id,xui_widget *out,void *user)
{
    (void)doc;
    (void)id;
    (void)user;
    const xui_inventory_grid_desc_t desc={.iSize=sizeof(desc),.pFont=font};
    return xuiInventoryGridCreate(context,out,&desc);
}

static int create_flow_graph(xui_context context,xui_font font,const uid_document *document,uid_id id,xui_widget *out,void *user)
{
    (void)font;
    (void)user;
    return uidGraphCreateWidget(document,id,context,out);
}

static int create_timeline(xui_context context,xui_font font,const uid_document *document,uid_id id,xui_widget *out,void *user)
{
    (void)document;
    (void)id;
    (void)user;
    return uidTimelineCreate(context,font,out);
}

static int create_message(xui_context context,xui_font font,const uid_document *document,uid_id id,xui_widget *out,void *user)
{
    (void)document;
    (void)id;
    (void)user;
    return uidMessageCreate(context,font,out);
}

static int create_cascader(xui_context context,xui_font font,const uid_document *document,uid_id id,xui_widget *out,void *user)
{
    (void)document;
    (void)id;
    (void)user;
    const xui_cascader_desc_t desc={.iSize=sizeof(desc),.pFont=font};
    return xuiCascaderCreate(context,out,&desc);
}

static int create_color_picker(xui_context context,xui_font font,const uid_document *document,uid_id id,xui_widget *out,void *user)
{
    (void)document;
    (void)id;
    (void)user;
    return uidColorPickerCreate(context,font,out);
}

static int create_date_picker(xui_context context,xui_font font,const uid_document *document,uid_id id,xui_widget *out,void *user)
{
    (void)document;
    (void)id;
    (void)user;
    return uidDatePickerCreate(context,font,out);
}


static int create_list(xui_context xui, xui_font font, const uid_document *document, uid_id id, xui_widget *out) {
    uid_value value;
    uid_list_rows rows;
    if (uidGetProperty(document,id,"items",&value)!=UID_OK || uidListRowsRead(value.text,&rows)!=UID_OK)
        return UID_INVALID;
    const char *titles[UID_MAX_LIST_ROWS];
    int enabled[UID_MAX_LIST_ROWS];
    for (int i=0; i<rows.count; ++i) {
        titles[i]=rows.items[i].text;
        enabled[i]=rows.items[i].enabled;
    }
    xui_list_view_desc_t desc={.iSize=sizeof(desc),.pFont=font,.iSelected=-1,
        .arrItems=titles,.arrEnabled=enabled,.iItemCount=rows.count,
        .iSelectionMode=(int)uid_num(document,id,"behavior.selectionMode",0),
        .iScrollbarMode=(int)uid_num(document,id,"behavior.scrollbarMode",0),
        .bNotifyRepeatSelect=(int)uid_num(document,id,"behavior.repeatSelect",0)};
    int result=xuiListViewCreate(xui,out,&desc);
    int indices[UID_MAX_LIST_ROWS];
    int count=uidListInitialSelection(&rows,(int)uid_num(document,id,"data.selected",-1),desc.iSelectionMode!=0,indices);
    for (int i=0; !result && i<count; ++i)
        result=xuiListViewSetItemSelected(*out,indices[i],1);
    uidListRowsClear(&rows);
    return result;
}

static int apply_list(xui_widget widget, const uid_document *document, uid_id id, float zoom) {
    unsigned groups=uidListStyleGroups(document,id);
    if (!groups) return XUI_OK;
#define METRIC(KEY,LABEL,STYLE,DEFAULT,MIN,MAX) (float)uid_num(document,id,KEY,DEFAULT)*zoom,
#define COLOR(KEY,LABEL,STYLE,DEFAULT) (uint32_t)uid_num(document,id,KEY,DEFAULT),
    const float metrics[]={UID_LIST_METRICS(METRIC)};
    const uint32_t colors[]={UID_LIST_COLORS(COLOR)};
    const uint32_t scrollbar[]={UID_LIST_SCROLL_COLORS(COLOR)};
#undef COLOR
#undef METRIC
    int result=XUI_OK;
    if (groups&UID_LIST_SIZE) result=xuiListViewSetMetrics(widget,metrics[0],metrics[1],metrics[2]);
    if (!result && (groups&UID_LIST_PALETTE))
        result=xuiListViewSetColors(widget,colors[0],colors[1],colors[2],colors[3],colors[4],colors[5],colors[6],colors[7]);
    if (!result && (groups&UID_LIST_SCROLL_PALETTE))
        result=xuiListViewSetScrollbarColors(widget,scrollbar[0],scrollbar[1],scrollbar[2],scrollbar[3],scrollbar[4],scrollbar[5]);
    return result;
}

static int list_preview_style(xui_widget widget, const uid_document *document, uid_id id, float zoom) {
    unsigned groups=uidListStyleGroups(document,id);
    xui_style_property_t properties[3+8+6];
    size_t count=0;
#define METRIC(KEY,LABEL,STYLE,DEFAULT,MIN,MAX) properties[count++]=(xui_style_property_t){.iSize=sizeof(xui_style_property_t),.sName=STYLE, \
    .tValue={.iSize=sizeof(xui_style_value_t),.iType=XUI_STYLE_VALUE_FLOAT,.fFloat=(float)uid_num(document,id,KEY,DEFAULT)*zoom}};
#define COLOR(KEY,LABEL,STYLE,DEFAULT) properties[count++]=(xui_style_property_t){.iSize=sizeof(xui_style_property_t),.sName=STYLE, \
    .tValue={.iSize=sizeof(xui_style_value_t),.iType=XUI_STYLE_VALUE_COLOR,.iColor=(uint32_t)uid_num(document,id,KEY,DEFAULT)}};
    if (groups&UID_LIST_SIZE) { UID_LIST_METRICS(METRIC) }
    if (groups&UID_LIST_PALETTE) { UID_LIST_COLORS(COLOR) }
    if (groups&UID_LIST_SCROLL_PALETTE) { UID_LIST_SCROLL_COLORS(COLOR) }
#undef COLOR
#undef METRIC
    return count ? xuiWidgetSetInlineStyle(widget,properties,count) : XUI_OK;
}

static int create_tree(xui_context xui, xui_font font, const uid_document *d, uid_id id, xui_widget *out) {
    uid_value value;
    int result = uidGetProperty(d,id,"nodes",&value);
    if (result != UID_OK) return result;
    uid_tree_items tree;
    result = uidTreeItemsRead(value.text,&tree);
    if (result != UID_OK) return result;
    result = xuiTreeViewCreate(xui,out,NULL);
    if (!result && font) result = xuiTreeViewSetFont(*out,font);
    if (!result) result = uidXuiSetTreeItems(*out,&tree);
    uidTreeItemsClear(&tree);
#define COLOR(FIELD, KEY, LABEL, DEFAULT) (uint32_t)uid_num(d,id,KEY,DEFAULT),
    const uint32_t body[] = {UID_TREE_BODY_COLORS(COLOR)};
    const uint32_t decoration[] = {UID_TREE_DECORATION_COLORS(COLOR)};
    const uint32_t scroll[] = {UID_TABLE_SCROLL_COLORS(COLOR)};
#undef COLOR
    if (!result) result = xuiTreeViewSetColors(*out,body[0],body[1],body[2],body[3],body[4],body[5],body[6],body[7]);
    if (!result) result = xuiTreeViewSetDecorationColors(*out,decoration[0],decoration[1],decoration[2]);
    if (!result) result = xuiTreeViewSetScrollbarColors(*out,scroll[0],scroll[1],scroll[2],scroll[3],scroll[4],scroll[5]);
    if (!result) result = xuiTreeViewSetScrollbarMode(*out,(int)uid_num(d,id,"behavior.scrollbarMode",0));
    return result;
}

static int apply_dock_regions(xui_widget widget,const uid_document *document,uid_id id,float zoom)
{
    uid_dock_region regions[UID_DOCK_REGIONS];
    int result=uidDockRegionsGet(document,id,regions);
    for (int i=0; !result && i<UID_DOCK_REGIONS; ++i) {
        uid_dock_region rule=uidDockEffectiveRegion(document,id,i,regions[i]);
        if (rule.mode!=UID_DOCK_REGION_DEFAULT)
            result=xuiDockPanelSetRegionSize(widget,i,rule.mode,(float)rule.size*(rule.mode==UID_DOCK_REGION_PIXEL ? zoom : 1));
    }
    return result;
}

static int apply_dock_settings(xui_widget widget, const uid_document *document, uid_id id, float zoom) {
    unsigned groups=uidDockStyleGroups(document,id);
    int result=XUI_OK;
    if (groups&UID_DOCK_METRICS_SET) {
#define METRIC(FIELD,KEY,LABEL,DEFAULT) .FIELD=(float)uid_num(document,id,KEY,DEFAULT)*zoom,
        xui_dock_panel_metrics_t metrics={.iSize=sizeof(metrics), UID_DOCK_METRICS(METRIC)};
#undef METRIC
        metrics.fTabMaxWidth=(float)uidDockTabMaxWidth(document,id)*zoom;
        result=xuiDockPanelSetMetrics(widget,&metrics);
    }
    if (!result && (groups&UID_DOCK_COLORS_SET)) {
#define COLOR(FIELD,KEY,LABEL,STYLE,DEFAULT) .FIELD=(uint32_t)uid_num(document,id,KEY,DEFAULT),
        const xui_dock_panel_colors_t colors={UID_DOCK_COLORS(COLOR)};
#undef COLOR
        result=xuiDockPanelSetColors(widget,&colors);
    }
    if (!result) result=apply_dock_regions(widget,document,id,zoom);
    uid_dock_text text;
    if (!result) result=uidDockTextGet(document,id,"data.menuTitles",&text);
    for (int i=0; !result && i<UID_DOCK_TEXT_COUNT; ++i)
        if (*text.items[i]) result=xuiDockPanelSetMenuTitle(widget,i+1,text.items[i]);
    if (!result) result=uidDockTextGet(document,id,"data.tooltips",&text);
    for (int i=0; !result && i<UID_DOCK_TEXT_COUNT; ++i)
        if (*text.items[i]) result=xuiDockPanelSetTooltipText(widget,i+1,text.items[i]);
    return result;
}

static int dock_preview_style(xui_widget widget, const uid_document *document, uid_id id) {
    if (!(uidDockStyleGroups(document,id)&UID_DOCK_COLORS_SET)) return XUI_OK;
#define COLOR(FIELD,KEY,LABEL,STYLE,DEFAULT) {.iSize=sizeof(xui_style_property_t),.sName=STYLE, \
    .tValue={.iSize=sizeof(xui_style_value_t),.iType=XUI_STYLE_VALUE_COLOR,.iColor=(uint32_t)uid_num(document,id,KEY,DEFAULT)}},
    const xui_style_property_t properties[]={UID_DOCK_COLORS(COLOR)};
#undef COLOR
    return xuiWidgetSetInlineStyle(widget,properties,sizeof(properties)/sizeof(*properties));
}

int uidXuiDockAddWindows(xui_widget dock, xui_font font, const uid_document *document,
                        uid_id id, const uid_dock_windows *windows, float zoom, int draft) {
    xui_context context=xuiWidgetGetContext(dock);
    int native[UID_MAX_DOCK_WINDOWS], panes[UID_MAX_DOCK_WINDOWS];
    uid_dock_plan plan;
    uidDockPlan(windows,&plan);
    int result=XUI_OK;
    for (int i=0; !result && i<windows->count; ++i) {
        const uid_dock_window *item=&windows->items[i];
        xui_widget client=NULL;
        native[i]=-1;
        result=xuiWidgetCreate(context,&client);
        if (!result) result=xuiWidgetSetLayoutType(client,XUI_LAYOUT_MANUAL);
        if (!result && item->content && (!document || !uidDockWindowHasChildren(document,id,item->id))) {
            xui_widget label=NULL;
            xui_label_desc_t desc={.iSize=sizeof(desc),.pFont=font,.sText=item->content,.iTextColor=0x36445AFFu};
            result=xuiLabelCreate(context,&label,&desc);
            if (!result) result=xuiWidgetSetRect(label,(xui_rect_t){8*zoom,8*zoom,340*zoom,24*zoom});
            if (!result) result=xuiWidgetSetHitTestVisible(label,0);
            if (!result) result=xuiWidgetAddChild(client,label);
            if (result && label) xuiWidgetDestroy(label);
        }
        if (!result) result=xuiDockPanelAddWindow(dock,item->title,client,&native[i]);
        if (result && client && native[i]<0) xuiWidgetDestroy(client);
        if (!result) result=xuiDockPanelSetWindowUserData(dock,native[i],(void *)(intptr_t)item->id);
        if (!result && item->state==UID_DOCK_FLOATING && zoom!=1) {
            float minimum_width=0,minimum_height=0;
            result=xuiDockPanelGetWindowMinSize(dock,native[i],&minimum_width,&minimum_height);
            if (!result) result=xuiDockPanelSetWindowMinSize(dock,native[i],minimum_width*zoom,minimum_height*zoom);
        }
    }
    if (!result && uidDockHasLayout(document,id)) {
        xvalue *state=NULL;
        result=draft ? uidDockStateForDraft(document,id,windows,zoom,&state) :
            uidDockStateForWindows(document,id,windows,zoom,&state);
        if (!result) result=xuiDockPanelLoadState(dock,state);
        if (!result) result=apply_dock_regions(dock,document,id,zoom);
        xrtValueRelease(state);
        return result;
    }
    for (int step=0; !result && step<windows->count; ++step) {
        int i=plan.order[step], pane=plan.pane[i];
        const uid_dock_window *item=&windows->items[i];
        if (pane!=i) result=xuiDockPanelDockWindowToPane(dock,native[i],panes[pane]);
        else result=xuiDockPanelDockWindow(dock,native[i],item->region,
            plan.side[i] ? plan.side[i] : XUI_DOCK_PANEL_SIDE_FILL,(float)item->ratio,&panes[i]);
    }
    for (int i=0; !result && i<windows->count; ++i)
        if (windows->items[i].active) result=xuiDockPanelSetPaneActiveWindow(dock,panes[plan.pane[i]],native[i]);
    for (int i=0; !result && i<windows->count; ++i) {
        const uid_dock_window *item=&windows->items[i];
        if (item->state==UID_DOCK_AUTO_HIDE) result=xuiDockPanelAutoHideWindow(dock,native[i]);
        if (item->state==UID_DOCK_FLOATING) {
            uid_dock_bounds rect=uidDockFloatBounds(item);
            result=xuiDockPanelFloatWindow(dock,native[i],(xui_rect_t){round(rect.x*zoom),round(rect.y*zoom),
                round(rect.width*zoom),round(rect.height*zoom)});
        }
        if (!result && item->state==UID_DOCK_HIDDEN) result=xuiDockPanelHideWindow(dock,native[i]);
        if (!result) result=xuiDockPanelSetWindowFlags(dock,native[i],item->closable,!item->locked);
    }
    return result;
}

static void tabs_close(xui_widget widget, int index, void *user) {
    (void)widget;
    (void)index;
    (void)user;
}

static int create_sections(xui_context xui, xui_font font, const uid_document *d, uid_id id, int kind, xui_widget *out) {
    uid_sections sections;
    int result=uidSectionsGet(d,id,kind,&sections);
    if (result!=UID_OK) return result;
#define COLOR(KEY,LABEL,DEFAULT) (uint32_t)uid_num(d,id,KEY,DEFAULT),
    if (kind==UID_SECTION_TABS) {
        const char *titles[UID_MAX_TABS_PAGES];
        int enabled[UID_MAX_TABS_PAGES], dirty[UID_MAX_TABS_PAGES];
        for (int i=0; i<sections.count; ++i) {
            titles[i]=sections.items[i].title;
            enabled[i]=sections.items[i].enabled;
            dirty[i]=sections.items[i].dirty;
        }
        xui_tabs_desc_t desc={.iSize=sizeof(desc),.arrItems=titles,.arrEnabled=enabled,.arrDirty=dirty,
            .iItemCount=sections.count,.pFont=font,.iSelected=(int)uid_num(d,id,"data.selected",0),
            .iPlacement=(int)uid_num(d,id,"behavior.placement",0),
            .bScrollable=uid_num(d,id,"behavior.scrollable",1)!=0};
        result=xuiTabsCreate(xui,out,&desc);
        if (!result) result=xuiTabsSetClose(*out,tabs_close,uid_num(d,id,"behavior.closeButtons",1)!=0,NULL);
        const uint32_t colors[]={UID_TABS_COLORS(COLOR)};
        const uint32_t frame[]={UID_TABS_FRAME_COLORS(COLOR)};
        if (!result) result=xuiTabsSetColors(*out,colors[0],colors[1],colors[2],colors[3],colors[4],colors[5],colors[6],colors[7]);
        if (!result) result=xuiTabsSetFrameColors(*out,frame[0],frame[1]);
    } else {
        xui_accordion_section_desc_t items[UID_MAX_ACCORDION_SECTIONS];
        for (int i=0; i<sections.count; ++i) {
            const uid_section *section=&sections.items[i];
            items[i]=(xui_accordion_section_desc_t){.iId=section->value,.sTitle=section->title,
                .bExpanded=section->expanded,.bDisabled=!section->enabled};
        }
        xui_accordion_desc_t desc={.iSize=sizeof(desc),.arrSections=items,.iSectionCount=sections.count,.pFont=font};
        result=xuiAccordionCreate(xui,out,&desc);
        if (!result) result=xuiAccordionSetMode(*out,(int)uid_num(d,id,"behavior.mode",0));
        const uint32_t colors[]={UID_ACCORDION_COLORS(COLOR)};
        if (!result) result=xuiAccordionSetColors(*out,colors[0],colors[1],colors[2],colors[3],colors[4],
                                                colors[5],colors[6],colors[7],colors[8]);
    }
#undef COLOR
    for (int i=0; !result && i<sections.count; ++i) {
        xui_widget client=kind==UID_SECTION_TABS ? xuiTabsGetPageWidget(*out,i) : xuiAccordionGetClientWidget(*out,i);
        result=xuiWidgetSetLayoutType(client,XUI_LAYOUT_MANUAL);
        if (!result) xuiWidgetSetUserData(client,(void *)(intptr_t)sections.items[i].id);
    }
    uidSectionsClear(&sections);
    return result;
}

static int load_property_grid(uid_instance *item,const uid_document *doc,float zoom)
{
    uid_grid_data *data;
    int result=uidGridDataGet(doc,item->id,&data);
    uid_grid_layout layout=uidGridLayout(doc,item->id,zoom);
    xui_widget widget=item->widget;
    if (!result) result=uidGridApply(widget,data,&layout);
    uidGridDataDestroy(data);
    return result;
}

static int load_timeline(uid_instance *item,const uid_document *document,float zoom)
{
    uid_timeline_data data;
    int result=uidTimelineReadData(document,item->id,&data);
    uid_timeline_layout layout=uidTimelineLayout(document,item->id,zoom);
    xui_widget widget=item->widget;
    if (!result) result=uidTimelineApply(widget,&data,&layout,0);
    uidTimelineDataClear(&data);
    return result;
}

static int load_messages(uid_instance *item,const uid_document *document,float zoom,int design)
{
    const uid_runtime_host *host=&item->scene->host;
    xui_widget widget=item->widget;
    uid_id id=item->id;
    int result=uidMessageStyle(widget,document,id,zoom);
    if (result) return result;
    int mode=(int)uid_num(document,id,"data.sourceMode",UID_MESSAGE_ROWS);
    if (mode==UID_MESSAGE_ROWS) {
        uid_messages rows;
        result=uidMessagesGet(document,id,&rows);
        if (!result) result=xuiMessageListSetNodes(widget,rows.rows,rows.count);
        uidMessagesClear(&rows);
    } else {
        const char *source=uid_text(document,id,mode==UID_MESSAGE_TEXT ? "data.importText" : "data.sourcePath","");
        xerror *previous=xrtTakeError();
        if (*source && mode==UID_MESSAGE_TEXT) result=xuiMessageListImportText(widget,source);
        if (*source && mode==UID_MESSAGE_FILE) {
            char *path=host->asset_path ? host->asset_path(source,host->user) : uid_dup(source);
            result=path ? uidMessageImportFile(widget,path) : XUI_ERROR_OUT_OF_MEMORY;
            free(path);
        }
        if (result==XUI_ERROR_FILE_NOT_FOUND || (design && result && result!=XUI_ERROR_OUT_OF_MEMORY)) {
            xrtErrorFree(xrtTakeError());
            result=XUI_OK;
        }
        xerror *error=xrtTakeError();
        if (!error) xrtSetErrorTake(previous);
        else { xrtErrorFree(previous); xrtSetErrorTake(error); }
    }
    if (result) return result;
    int selected=(int)uid_num(document,id,"data.selected",1);
    result=xuiMessageListSetSelected(widget,selected<xuiMessageListGetNodeCount(widget) ? selected : -1);
    if (!result) result=xuiMessageListSetAutoScroll(widget,uid_num(document,id,"behavior.autoScroll",1)!=0);
    return result;
}

static xui_surface load_artwork(xui_proxy_t *proxy, const char *source, uid_canvas_asset_path resolve, void *user) {
    char *path=resolve ? resolve(source,user) : uid_dup(source);
    xui_surface surface=NULL;
    xerror *previous=xrtTakeError();
    if (path && proxy->surfaceLoadFile(proxy,&surface,path,XUI_SURFACE_ALPHA_PREMULTIPLIED)!=XUI_OK && surface) {
        proxy->surfaceDestroy(proxy,surface);
        surface=NULL;
    }
    xrtErrorFree(xrtTakeError());
    xrtSetErrorTake(previous);
    free(path);
    return surface;
}

static xui_surface load_form_icon(uid_preview *scene, xui_proxy_t *proxy, const char *source) {
    return load_artwork(proxy,source,scene->host.asset_path,scene->host.user);
}

static xui_rect_t canvas_command_rect(const double *p, float zoom) {
    return (xui_rect_t){lroundf((float)(p[UID_CANVAS_X]*zoom)),lroundf((float)(p[UID_CANVAS_Y]*zoom)),
        lround(p[UID_CANVAS_W]*zoom),lround(p[UID_CANVAS_H]*zoom)};
}

int uidCanvasViewportPoint(xui_widget canvas, float x, float y, float zoom, xui_vec2_t *point) {
    if (!canvas || zoom<=0) return 0;
    xui_widget viewport=xuiCanvasGetViewportWidget(canvas);
    if (!viewport) return 0;
    xui_rect_t bounds=xuiWidgetGetWorldRect(viewport), content=xuiWidgetGetContentRect(viewport);
    x-=bounds.fX+content.fX;
    y-=bounds.fY+content.fY;
    if (x<0 || y<0 || x>=content.fW || y>=content.fH) return 0;
    float offsetX,offsetY,width,height;
    if (xuiCanvasGetOffset(canvas,&offsetX,&offsetY)!=XUI_OK ||
        xuiCanvasGetCanvasSize(canvas,&width,&height)!=XUI_OK) return 0;
    x+=floorf(offsetX+0.5f);
    y+=floorf(offsetY+0.5f);
    if (x<0 || y<0 || x>=width || y>=height) return 0;
    *point=(xui_vec2_t){x/zoom,y/zoom};
    return 1;
}

static int canvas_in_rect(xui_rect_t rect, xui_vec2_t p, float outset) {
    return p.fX>=rect.fX-outset && p.fX<rect.fX+rect.fW+outset &&
        p.fY>=rect.fY-outset && p.fY<rect.fY+rect.fH+outset;
}

static int canvas_near_segment(xui_vec2_t a, xui_vec2_t b, xui_vec2_t p, float radius) {
    float dx=b.fX-a.fX, dy=b.fY-a.fY;
    float length=dx*dx+dy*dy;
    float t=length>0 ? ((p.fX-a.fX)*dx+(p.fY-a.fY)*dy)/length : 0;
    t=fmaxf(0,fminf(1,t));
    float x=p.fX-(a.fX+t*dx), y=p.fY-(a.fY+t*dy);
    return x*x+y*y<=radius*radius;
}

static float canvas_triangle_side(xui_vec2_t a, xui_vec2_t b, xui_vec2_t p) {
    return (b.fX-a.fX)*(p.fY-a.fY)-(b.fY-a.fY)*(p.fX-a.fX);
}

static int canvas_command_bounds_hit(const uid_canvas_command *cmd, xui_vec2_t point, float width, float zoom) {
    const double *p=cmd->coordinate;
    xui_vec2_t a={p[UID_CANVAS_X]*zoom,p[UID_CANVAS_Y]*zoom};
    xui_vec2_t b={p[UID_CANVAS_X2]*zoom,p[UID_CANVAS_Y2]*zoom};
    xui_vec2_t c={p[UID_CANVAS_X3]*zoom,p[UID_CANVAS_Y3]*zoom};
    float stroke=fmaxf(2,width*zoom/2);
    switch (cmd->kind) {
    case UID_CANVAS_POINT: {
        float radius=(float)p[UID_CANVAS_SIZE]*zoom/2;
        return radius>0 && fabsf(point.fX-a.fX)<=radius && fabsf(point.fY-a.fY)<=radius;
    }
    case UID_CANVAS_LINE:
        return width>0 && canvas_near_segment(a,b,point,stroke);
    case UID_CANVAS_CIRCLE:
    case UID_CANVAS_CIRCLE_FILL: {
        float radius=(float)p[UID_CANVAS_RADIUS]*zoom;
        if (radius<=0) return 0;
        float distance=hypotf(point.fX-a.fX,point.fY-a.fY);
        return cmd->kind==UID_CANVAS_CIRCLE_FILL ? distance<=radius :
            width>0 && fabsf(distance-radius)<=stroke;
    }
    case UID_CANVAS_TRIANGLE:
        return width>0 && (canvas_near_segment(a,b,point,stroke) || canvas_near_segment(b,c,point,stroke) ||
            canvas_near_segment(c,a,point,stroke));
    case UID_CANVAS_TRIANGLE_FILL: {
        float area=canvas_triangle_side(a,b,c);
        if (area==0) return 0;
        float sign=area>0 ? 1 : -1;
        return sign*canvas_triangle_side(a,b,point)>=0 && sign*canvas_triangle_side(b,c,point)>=0 &&
            sign*canvas_triangle_side(c,a,point)>=0;
    }
    case UID_CANVAS_TEXT:
        if (!cmd->text || !*cmd->text) return 0;
        /* Text and images use their authored placement frames. */
        /* fall through */
    case UID_CANVAS_CLEAR_RECT:
    case UID_CANVAS_IMAGE:
    case UID_CANVAS_RECT_FILL:
    case UID_CANVAS_RECT: {
        xui_rect_t rect=canvas_command_rect(p,zoom);
        if (rect.fW<=0 || rect.fH<=0) return 0;
        if (cmd->kind!=UID_CANVAS_RECT) return canvas_in_rect(rect,point,0);
        return width>0 && canvas_in_rect(rect,point,stroke) && !canvas_in_rect(rect,point,-stroke);
    }
    default: return 0;
    }
}

int uidCanvasHitCommand(xui_widget canvas, const uid_document *document, uid_id node,
                       const uid_canvas_commands *commands, xui_vec2_t point, float zoom,
                       uid_canvas_asset_path resolve, void *user) {
    point.fX*=zoom;
    point.fY*=zoom;
    for (int i=commands->count-1;i>=0;--i) {
        const uid_canvas_command *command=&commands->items[i];
        if (command->kind==UID_CANVAS_CLEAR) break;
        if (command->kind!=UID_CANVAS_CLEAR_RECT && !(uidCanvasCommandColor(document,node,command)&0xffu))
            continue;
        if (!canvas_command_bounds_hit(command,point,uidCanvasCommandWidth(document,node,command),zoom)) continue;
        if (command->kind==UID_CANVAS_IMAGE) {
            xui_proxy_t proxy={0};
            if (!command->source || xuiGetProxy(xuiWidgetGetContext(canvas),&proxy)!=XUI_OK ||
                !proxy.surfaceLoadFile || !proxy.surfaceDestroy) continue;
            xui_surface image=load_artwork(&proxy,command->source,resolve,user);
            if (!image) continue;
            proxy.surfaceDestroy(&proxy,image);
        }
        return i;
    }
    return -1;
}

static int draw_canvas_command(xui_widget canvas, const uid_document *d, uid_id id, const uid_canvas_command *command,
                               float zoom, xui_font font, xui_proxy_t *proxy, uid_canvas_asset_path resolve, void *user) {
    const double *p=command->coordinate;
    xui_vec2_t a={p[UID_CANVAS_X]*zoom,p[UID_CANVAS_Y]*zoom};
    xui_vec2_t b={p[UID_CANVAS_X2]*zoom,p[UID_CANVAS_Y2]*zoom};
    xui_vec2_t c={p[UID_CANVAS_X3]*zoom,p[UID_CANVAS_Y3]*zoom};
    xui_rect_t rect=canvas_command_rect(p,zoom);
    float width=uidCanvasCommandWidth(d,id,command)*zoom, radius=(float)(p[UID_CANVAS_RADIUS]*zoom);
    uint32_t color=uidCanvasCommandColor(d,id,command);
    switch (command->kind) {
    case UID_CANVAS_CLEAR: return xuiCanvasClear(canvas,color);
    case UID_CANVAS_CLEAR_RECT: return xuiCanvasClearRect(canvas,rect,color);
    case UID_CANVAS_POINT: return xuiCanvasDrawPoint(canvas,a.fX,a.fY,(float)(p[UID_CANVAS_SIZE]*zoom),color);
    case UID_CANVAS_LINE: return xuiCanvasDrawLine(canvas,a.fX,a.fY,b.fX,b.fY,width,color);
    case UID_CANVAS_RECT: return xuiCanvasDrawRectStroke(canvas,rect,width,color);
    case UID_CANVAS_RECT_FILL: return xuiCanvasDrawRectFill(canvas,rect,color);
    case UID_CANVAS_CIRCLE: return xuiCanvasDrawCircleStroke(canvas,a.fX,a.fY,radius,width,color);
    case UID_CANVAS_CIRCLE_FILL: return xuiCanvasDrawCircleFill(canvas,a.fX,a.fY,radius,color);
    case UID_CANVAS_TRIANGLE: return xuiCanvasDrawTriangleStroke(canvas,a,b,c,width,color);
    case UID_CANVAS_TRIANGLE_FILL: return xuiCanvasDrawTriangleFill(canvas,a,b,c,color);
    case UID_CANVAS_TEXT: return font && command->text ?
        xuiCanvasDrawText(canvas,font,command->text,rect,color,uidCanvasCommandFlags(command)) : XUI_OK;
    case UID_CANVAS_IMAGE: {
        if (!command->source || !proxy->surfaceLoadFile || !proxy->surfaceDestroy) return XUI_OK;
        xui_surface image=load_artwork(proxy,command->source,resolve,user);
        if (!image) return XUI_OK;
        xui_rect_t crop={lround(p[UID_CANVAS_SRC_X]),lround(p[UID_CANVAS_SRC_Y]),
            lround(p[UID_CANVAS_SRC_W]),lround(p[UID_CANVAS_SRC_H])};
        int result=XUI_OK;
        if (!crop.fW || !crop.fH) {
            xui_surface_desc_t size={0};
            result=proxy->surfaceGetDesc ? proxy->surfaceGetDesc(proxy,image,&size) : XUI_ERROR_NOT_INITIALIZED;
            crop=(xui_rect_t){0,0,size.iWidth,size.iHeight};
        }
        if (!result) result=xuiCanvasDrawSurface(canvas,image,crop,rect,color,uidCanvasCommandFlags(command));
        proxy->surfaceDestroy(proxy,image);
        return result;
    }
    default: return UID_INVALID;
    }
}

int uidCanvasReplay(xui_widget canvas, const uid_document *document, uid_id node,
                    const uid_canvas_commands *commands, float zoom, xui_font font,
                    uid_canvas_asset_path resolve, void *user) {
    xui_proxy_t proxy={0};
    if (xuiGetProxy(xuiWidgetGetContext(canvas),&proxy)!=XUI_OK || !proxy.surfaceCreate || !proxy.drawBegin)
        return UID_OK;
    int result=xuiCanvasClear(canvas,(uint32_t)uid_num(document,node,"appearance.clearColor",0xFFFFFFFFu));
    for (int i=0;!result && i<commands->count;++i)
        result=draw_canvas_command(canvas,document,node,&commands->items[i],zoom,font,&proxy,resolve,user);
    return result;
}

static int load_tab_icons(uid_instance *item, const uid_document *d) {
    uid_sections sections;
    int result=uidSectionsGet(d,item->id,UID_SECTION_TABS,&sections);
    if (result!=UID_OK) return result;
    xui_rect_t rects[UID_MAX_TABS_PAGES]={0};
    xui_proxy_t proxy={0};
    if (xuiGetProxy(item->scene->xui,&proxy)==XUI_OK && proxy.surfaceLoadFile && proxy.surfaceDestroy) {
        for (int i=0; i<sections.count; ++i) {
            uid_section *page=&sections.items[i];
            if (!page->icon || !*page->icon) continue;
            if (!item->tab_icons) {
                item->tab_icons=calloc(UID_MAX_TABS_PAGES,sizeof(*item->tab_icons));
                if (!item->tab_icons) { result=UID_ERROR; break; }
            }
            item->tab_icons[i]=load_form_icon(item->scene,&proxy,page->icon);
            if (item->tab_icons[i]) rects[i]=uidTabIconSource(page);
        }
        if (result==UID_OK && item->tab_icons)
            result=xuiTabsSetIcons(item->widget,item->tab_icons,rects,sections.count);
    }
    uidSectionsClear(&sections);
    return result;
}

static int create_window(xui_context xui, xui_font font, const uid_document *d, uid_id id, xui_widget *out) {
    xui_window_desc_t desc={.iSize=sizeof(desc),.sTitle=uid_text(d,id,"text.title","Window"),.pFont=font,.bClosed=1};
    int result=xuiWindowCreate(xui,out,&desc);
#define FLAG(KEY,LABEL,DEFAULT,SETTER) if (!result) result=xuiWindowSet##SETTER(*out,uid_num(d,id,KEY,DEFAULT)!=0);
    UID_WINDOW_FLAGS(FLAG)
#undef FLAG
    if (!result) result=xuiWindowSetResizeEdges(*out,(uint32_t)uid_num(d,id,"behavior.resizeEdges",15));
#define COLOR(KEY,LABEL,STYLE,DEFAULT) (uint32_t)uid_num(d,id,KEY,DEFAULT),
    const uint32_t colors[]={UID_WINDOW_COLORS(COLOR)};
    const uint32_t states[]={UID_WINDOW_STATE_COLORS(COLOR)};
#undef COLOR
    if (!result) result=xuiWindowSetColors(*out,colors[0],colors[1],colors[2],colors[3],colors[4],colors[5],colors[6],colors[7]);
    if (!result) result=xuiWindowSetStateColors(*out,states[0],states[1],states[2],states[3],states[4]);
    if (!result) result=xuiWidgetSetLayoutType(xuiWindowGetClientWidget(*out),XUI_LAYOUT_MANUAL);
    return result;
}

static int load_window_icon(uid_instance *item, const uid_document *d) {
    const char *source=uid_text(d,item->id,"data.iconSource","");
    xui_proxy_t proxy={0};
    if (!*source || xuiGetProxy(item->scene->xui,&proxy)!=XUI_OK || !proxy.surfaceLoadFile || !proxy.surfaceDestroy)
        return UID_OK;
    item->artwork[0]=load_form_icon(item->scene,&proxy,source);
    if (!item->artwork[0]) return UID_OK;
#define CROP(KEY,LABEL,FIELD) .FIELD=(int)lround(uid_num(d,item->id,KEY,0)),
    xui_rect_t rect={UID_WINDOW_ICON_CROP(CROP)};
#undef CROP
    if (!rect.fW || !rect.fH) rect=(xui_rect_t){0};
    return xuiWindowSetIcon(item->widget,item->artwork[0],rect);
}

static int layout_msgtip_preview(xui_widget anchor, xui_rect_t content, void *user) {
    xui_msgtip tip=user;
    xui_rect_t size=xuiMsgTipGetTipRect(tip);
    return xuiLayoutArrangeChild(anchor,xuiMsgTipGetWidget(tip),(xui_rect_t){content.fX,content.fY,size.fW,size.fH});
}

static int load_msgtip(uid_instance *item, const uid_document *d, xui_font font, float zoom, int design) {
    uid_id id=item->id;
    const char *text=uid_text(d,id,"text.text",UID_MSGTIP_TEXT);
    int type=(int)uid_num(d,id,"behavior.type",0);
    float duration=(float)uid_num(d,id,"behavior.duration",UID_MSGTIP_DURATION);
    xui_msgtip_desc_t desc={.iSize=sizeof(desc),.pFont=font,.sText=text,.iType=type,.fDuration=duration};
    int result=xuiMsgTipCreate(item->scene->xui,&item->msgtip,&desc);
    if (result) return result;
#define NUM(FIELD,KEY,LABEL,GROUP,DEFAULT,MIN,MAX) .FIELD=(float)uid_num(d,id,KEY,DEFAULT)*zoom,
#define COLOR(FIELD,KEY,LABEL,STYLE,DEFAULT) .FIELD=(uint32_t)uid_num(d,id,KEY,DEFAULT),
    xui_msgtip_metrics_t metrics={.iSize=sizeof(metrics),UID_MSGTIP_METRICS(NUM)};
    const xui_msgtip_colors_t colors={.iSize=sizeof(colors),UID_MSGTIP_COLORS(COLOR)};
#undef COLOR
#undef NUM
    metrics.fMinWidth=fmaxf(32,metrics.fMinWidth);
    metrics.fMaxWidth=fmaxf(metrics.fMinWidth,metrics.fMaxWidth);
    metrics.fMinHeight=fmaxf(24,metrics.fMinHeight);
    result=xuiMsgTipSetMetrics(item->msgtip,&metrics);
    if (!result) result=xuiMsgTipSetColors(item->msgtip,&colors);
    const char *source=uid_text(d,id,"data.iconSource","");
    xui_proxy_t proxy={0};
    if (!result && *source && xuiGetProxy(item->scene->xui,&proxy)==XUI_OK && proxy.surfaceLoadFile && proxy.surfaceDestroy) {
        item->artwork[0]=load_form_icon(item->scene,&proxy,source);
        if (item->artwork[0]) {
#define CROP(KEY,LABEL,FIELD) .FIELD=(int)lround(uid_num(d,id,KEY,0)),
            xui_rect_t rect={UID_WINDOW_ICON_CROP(CROP)};
#undef CROP
            if (!rect.fW || !rect.fH) rect=(xui_rect_t){0};
            result=xuiMsgTipSetIconSurface(item->msgtip,item->artwork[0],rect);
        }
    }
    if (result || !design) return result;
    if (!uid_num(d,id,"behavior.open",1)) return UID_OK;
    xui_widget native=xuiMsgTipGetWidget(item->msgtip);
#define STYLE_COLOR(FIELD,KEY,LABEL,STYLE,DEFAULT) {.iSize=sizeof(xui_style_property_t),.sName=STYLE, \
    .tValue={.iSize=sizeof(xui_style_value_t),.iType=XUI_STYLE_VALUE_COLOR,.iColor=colors.FIELD}},
    const xui_style_property_t style[]={UID_MSGTIP_COLORS(STYLE_COLOR)};
#undef STYLE_COLOR
    result=xuiWidgetSetInlineStyle(native,style,sizeof(style)/sizeof(*style));
    if (!result) result=xuiMsgTipShow(item->msgtip,type,text,0);
    if (!result) result=xuiOverlayDetach(native);
    if (!result) result=xuiWidgetSetLayer(native,XUI_LAYER_NORMAL,0);
    if (!result) result=xuiWidgetSetHitTestVisible(native,0);
    if (!result) result=xuiWidgetSetVisible(native,1);
    if (!result) result=xuiWidgetAddChild(item->widget,native);
    if (!result) result=xuiWidgetSetLayoutChildrenCallback(item->widget,layout_msgtip_preview,item->msgtip);
    return result;
}

int uidMsgBoxApplyButtons(xui_msgbox box,int mode,const uid_msgbox_buttons *buttons) {
    int result=UID_OK;
    for (int i=0;!result && i<UID_MSGBOX_TITLES;++i)
        result=xuiMsgBoxSetPresetButtonTitle(box,i+1,buttons->titles[i]);
    if (result) return result;
    if (mode!=XUI_MSGBOX_BUTTON_CUSTOM) return xuiMsgBoxSetButtons(box,mode);
    xui_msgbox_button_t rows[XUI_MSGBOX_BUTTON_CAPACITY];
    int count=uidMsgBoxEffectiveRows(buttons,rows);
    return xuiMsgBoxSetCustomButtons(box,rows,count);
}

static int msgbox_contains(xui_rect_t rect,float x,float y) {
    return rect.fW>0 && rect.fH>0 && x>=rect.fX && x<rect.fX+rect.fW && y>=rect.fY && y<rect.fY+rect.fH;
}

int uidMsgBoxHit(xui_msgbox box,float x,float y) {
    if (!box) return UID_MSGBOX_HIT_NONE;
    xui_widget client=xuiMsgBoxGetContentWidget(box);
    if (!client || !xuiWidgetGetEffectiveVisible(client)) return UID_MSGBOX_HIT_NONE;
    xui_rect_t bounds=xuiWidgetGetWorldRect(client);
    if (!msgbox_contains(bounds,x,y)) return UID_MSGBOX_HIT_NONE;
    for (int i=0;i<xuiMsgBoxGetButtonCount(box);++i) {
        xui_widget button=xuiMsgBoxGetButtonWidget(box,i);
        if (button && xuiWidgetGetEffectiveVisible(button) && msgbox_contains(xuiWidgetGetWorldRect(button),x,y)) return i;
    }
    x-=bounds.fX;
    y-=bounds.fY;
    if (msgbox_contains(xuiMsgBoxGetIconRect(box),x,y)) return UID_MSGBOX_HIT_ICON;
    if (msgbox_contains(xuiMsgBoxGetMessageRect(box),x,y)) return UID_MSGBOX_HIT_MESSAGE;
    return UID_MSGBOX_HIT_NONE;
}

int uidMsgBoxButtonRow(int mode,int button) {
    static const int preset[][3]={{0,-1,-1},{0,1,-1},{2,3,-1},{2,3,1}};
    if (mode==XUI_MSGBOX_BUTTON_CUSTOM) return button;
    if (mode<XUI_MSGBOX_BUTTON_OK || mode>XUI_MSGBOX_BUTTON_YES_NO_CANCEL || button<0 || button>=3) return -1;
    return preset[mode][button];
}

int uidMsgBoxCreate(const uid_document *document,uid_id id,xui_context xui,xui_font font,float zoom,xui_msgbox *out) {
#define NUM(FIELD,KEY,LABEL,GROUP,DEFAULT,MIN,MAX) .FIELD=(float)uid_num(document,id,KEY,DEFAULT)*zoom,
#define RATIO(FIELD,KEY,LABEL,GROUP,DEFAULT,MIN,MAX) .FIELD=(float)uid_num(document,id,KEY,DEFAULT),
#define COLOR(FIELD,KEY,LABEL,STYLE,DEFAULT) .FIELD=(uint32_t)uid_num(document,id,KEY,DEFAULT),
    xui_msgbox_desc_t desc={.iSize=sizeof(desc),.pFont=font,
        .sTitle=uid_text(document,id,"text.title",UID_MSGBOX_TITLE),
        .sMessage=uid_text(document,id,"text.message",UID_MSGBOX_MESSAGE),
        .iType=(int)uid_num(document,id,"behavior.type",0),
        .iButtons=XUI_MSGBOX_BUTTON_OK,.bHasMetrics=1,.bHasColors=1,.bHasModal=1,
        .bModal=uid_num(document,id,"behavior.modal",1)!=0,
        .tMetrics={.iSize=sizeof(xui_msgbox_metrics_t),UID_MSGBOX_METRICS(NUM) UID_MSGBOX_RATIO(RATIO)},
        .tColors={.iSize=sizeof(xui_msgbox_colors_t),UID_MSGBOX_COLORS(COLOR)}};
#undef COLOR
#undef RATIO
#undef NUM
    desc.tMetrics.fMaxWidth=fmaxf(desc.tMetrics.fMinWidth,desc.tMetrics.fMaxWidth);
    desc.tMetrics.fFooterHeight=fmaxf(desc.tMetrics.fButtonHeight,desc.tMetrics.fFooterHeight);
    int result=xuiMsgBoxCreate(xui,out,&desc);
    if (result) return result;
    uid_msgbox_buttons buttons;
    result=uidMsgBoxButtonsGet(document,id,&buttons);
    if (!result) result=uidMsgBoxApplyButtons(*out,(int)uid_num(document,id,"behavior.buttons",0),&buttons);
    uidMsgBoxButtonsClear(&buttons);
    xui_widget widget=xuiMsgBoxGetWindowWidget(*out);
    uint32_t border=(uint32_t)uid_num(document,id,"appearance.borderColor",0x9EB6D1FFu);
    uint32_t background, client, title, text, button, hover, active, inactiveTitle, inactiveText, closeHover, closeActive;
    if (!result) result=xuiWindowGetColors(widget,&background,&client,&title,&text,NULL,&button,&hover,&active);
    if (!result) result=xuiWindowSetColors(widget,background,client,title,text,border,button,hover,active);
    if (!result) result=xuiWindowGetStateColors(widget,&inactiveTitle,&inactiveText,NULL,&closeHover,&closeActive);
    if (!result) result=xuiWindowSetStateColors(widget,inactiveTitle,inactiveText,border,closeHover,closeActive);
    if (result) return result;
#define STYLE(KEY,COLOR) {.iSize=sizeof(xui_style_property_t),.sName=KEY, \
    .tValue={.iSize=sizeof(xui_style_value_t),.iType=XUI_STYLE_VALUE_COLOR,.iColor=COLOR}}
    const xui_style_property_t style[]={
        STYLE("window.border.color",border),STYLE("window.border.active_color",border),
        STYLE("window.client.color",desc.tColors.iClientColor),STYLE("msgbox.client.color",desc.tColors.iClientColor),
        STYLE("msgbox.backdrop.color",desc.tColors.iBackdropColor),STYLE("msgbox.text.color",desc.tColors.iMessageColor),
        STYLE("msgbox.text.muted_color",desc.tColors.iMutedTextColor),STYLE("msgbox.icon.color",desc.tColors.iIconColor)};
#undef STYLE
    return xuiWidgetSetInlineStyle(widget,style,sizeof(style)/sizeof(*style));
}

static int layout_msgbox_preview(xui_widget host,xui_rect_t content,void *user) {
    xui_widget window=user;
    xui_rect_t size=xuiWidgetGetRect(window);
    return xuiLayoutArrangeChild(host,window,(xui_rect_t){content.fX,content.fY,size.fW,size.fH});
}

int uidMsgBoxPreviewButtons(xui_msgbox box) {
    xui_msgbox_colors_t colors={.iSize=sizeof(colors)};
    int result=xuiMsgBoxGetColors(box,&colors);
    static const uint32_t states[]={0,XUI_WIDGET_STATE_HOVER,XUI_WIDGET_STATE_ACTIVE,XUI_WIDGET_STATE_DISABLED};
    for (int i=0;!result && i<xuiMsgBoxGetButtonCount(box);++i) {
        xui_widget button=xuiMsgBoxGetButtonWidget(box,i);
        int semantic=xuiButtonGetSemantic(button);
        uint32_t fill[]={colors.iButtonColor,colors.iButtonHoverColor,colors.iButtonActiveColor,colors.iButtonDisabledColor};
        uint32_t text=xuiButtonGetTextColor(button);
        if (semantic!=XUI_BUTTON_SEMANTIC_DEFAULT) {
            result=xuiButtonSetSemantic(button,semantic);
            for (int state=0;!result && state<4;++state)
                result=xuiButtonGetStateVisual(button,states[state],&fill[state],NULL,NULL);
            text=xuiButtonGetTextColor(button);
        }
#define STYLE(KEY,COLOR) {.iSize=sizeof(xui_style_property_t),.sName=KEY, \
    .tValue={.iSize=sizeof(xui_style_value_t),.iType=XUI_STYLE_VALUE_COLOR,.iColor=COLOR}}
        const xui_style_property_t style[]={
            STYLE("button.normal_color",fill[0]),STYLE("button.hover_color",fill[1]),
            STYLE("button.active_color",fill[2]),STYLE("button.disabled_color",fill[3]),
            STYLE("button.focus_color",colors.iButtonFocusColor),STYLE("text.color",text),
            STYLE("text.disabled_color",colors.iMutedTextColor)};
#undef STYLE
        if (!result) result=xuiWidgetSetInlineStyle(button,style,sizeof(style)/sizeof(*style));
        if (!result) result=xuiWidgetSetHitTestVisible(button,0);
        if (!result) result=xuiWidgetSetFocusable(button,0);
    }
    return result;
}

static int draw_msgbox_backdrop(xui_widget host,xui_draw_context draw,uint32_t state,void *user) {
    (void)state;
    xui_proxy_t proxy={0};
    xui_msgbox_colors_t colors={.iSize=sizeof(colors)};
    if (xuiMsgBoxGetColors(user,&colors)!=XUI_OK || !(colors.iBackdropColor&0xffu) ||
        xuiGetProxy(xuiWidgetGetContext(host),&proxy)!=XUI_OK || !proxy.drawRectFill) return XUI_OK;
    return proxy.drawRectFill(&proxy,draw,xuiWidgetGetContentRect(host),colors.iBackdropColor);
}

int uidMsgBoxEmbed(xui_msgbox box,xui_widget host) {
    /* The manager stays closed so no modal capture or automatic centering enters the editor. */
    xui_widget window=xuiMsgBoxGetWindowWidget(box);
    int result=uidMsgBoxPreviewButtons(box);
    if (!result) result=xuiWidgetSetHitTestVisible(window,0);
    if (!result) result=xuiWidgetSetVisible(window,1);
    if (!result) result=xuiWidgetAddChild(host,window);
    if (!result) result=xuiWidgetSetLayoutChildrenCallback(host,layout_msgbox_preview,window);
    if (!result && xuiMsgBoxIsModal(box))
        result=xuiWidgetSetCacheRenderCallback(host,draw_msgbox_backdrop,box);
    return result;
}

int uidMsgBoxSetIcon(xui_msgbox box,const uid_document *document,uid_id id,xui_surface icon) {
#define CROP(KEY,LABEL,FIELD) .FIELD=(int)lround(uid_num(document,id,KEY,0)),
    xui_rect_t rect={UID_WINDOW_ICON_CROP(CROP)};
#undef CROP
    if (!rect.fW || !rect.fH) rect=(xui_rect_t){0};
    return xuiMsgBoxSetIconSurface(box,icon,rect);
}

static int load_msgbox(uid_instance *item,const uid_document *document,xui_font font,float zoom,int design) {
    uid_id id=item->id;
    int result=uidMsgBoxCreate(document,id,item->scene->xui,font,zoom,&item->msgbox);
    const char *source=uid_text(document,id,"data.iconSource","");
    xui_proxy_t proxy={0};
    if (!result && *source && xuiGetProxy(item->scene->xui,&proxy)==XUI_OK && proxy.surfaceLoadFile && proxy.surfaceDestroy) {
        item->artwork[0]=load_form_icon(item->scene,&proxy,source);
        if (item->artwork[0]) result=uidMsgBoxSetIcon(item->msgbox,document,id,item->artwork[0]);
    }
    if (!result && design && uid_num(document,id,"behavior.open",1))
        result=uidMsgBoxEmbed(item->msgbox,item->widget);
    return result;
}

static int paint_file_dialog(xui_widget widget,xui_draw_context draw,uint32_t state,void *user) {
    (void)state;
    uid_instance *item=user;
    const uid_document *d=item->scene->document;
    if (!uid_num(d,item->id,"behavior.open",1)) return UID_OK;
    uid_file_dialog_style style=uidFileDialogStyle(d,item->id);
    return uidFileDialogPaint(widget,draw,item->scene->font,&style,item->file_data);
}

static int load_file_dialog(uid_instance *item,const uid_document *document,xui_font font,int design) {
    uid_file_data *data=calloc(1,sizeof(*data));
    if (!data) return UID_ERROR;
    item->file_data=data;
    int result=uidFileDataGet(document,item->id,data);
    if (result) return result;
    if (design) {
        if (!uid_num(document,item->id,"behavior.open",1)) return xuiWidgetSetVisible(item->widget,0);
        const xui_cache_policy_t cache={.iSize=sizeof(cache),.iPolicy=XUI_CACHE_POLICY_SELF,.iFlags=XUI_CACHE_CLEAR_ON_UPDATE};
        result=xuiWidgetSetCachePolicy(item->widget,&cache);
        if (!result) result=xuiWidgetSetAccessibleName(item->widget,"FileDialog 设计预览");
        if (!result) result=xuiWidgetSetCacheRenderCallback(item->widget,paint_file_dialog,item);
        return result;
    }
    uid_file_dialog_style style=uidFileDialogStyle(document,item->id);
    char *spec=uidFileDialogFilterSpec(&data->parts[UID_FILE_FILTERS],style.selectedFilter);
    if (!spec) return UID_ERROR;
    xui_file_dialog_desc_t desc={.iSize=sizeof(desc),.pFont=font,.sTitle=style.title,
        .sInitialDir=style.directory,.sFileName=style.name,.sFilter=spec,.iMode=style.mode,
        .bModal=style.modal,.fWidth=style.width,.fHeight=style.height};
    xui_context xui=item->scene->xui;
    result=xuiFileDialogCreate(xui,&item->file_dialog,&desc);
    free(spec);
    if (result) return result;
    xui_widget window=xuiFileDialogGetWindowWidget(item->file_dialog);
    xui_size_t viewport=xuiGetViewportSize(xui);
    xui_rect_t frame=xuiWidgetGetRect(window);
    frame.fW=lroundf(style.width);
    frame.fH=lroundf(style.height);
    if (viewport.iW>=244) {
        frame.fW=(int)fminf(frame.fW,viewport.iW-24);
        frame.fX=(viewport.iW-frame.fW)/2;
    }
    if (viewport.iH>=184) {
        frame.fH=(int)fminf(frame.fH,viewport.iH-24);
        frame.fY=(viewport.iH-frame.fH)/2;
    }
    result=xuiWindowSetMinSize(window,220,160);
    if (!result) result=xuiWidgetSetRect(window,frame);
    return result;
}

static int toast_rects(xui_rect_t region, const uid_toast_style *style, const uid_toast_queue *queue,
                       xui_rect_t rects[XUI_TOAST_VISIBLE_CAPACITY]) {
    const xui_toast_metrics_t *m=&style->metrics;
    float aw=region.fW-2*m->fMargin, ah=region.fH-2*m->fMargin;
    if (aw<32) aw=fmaxf(1,region.fW-8);
    if (ah<32) ah=fmaxf(1,region.fH-8);
    float width=fminf(aw,m->fWidth), height=fminf(ah,m->fMinHeight);
    if (region.fW<=0 || region.fH<=0 || width<=0 || height<=0) return 0;
    int left=style->placement==XUI_TOAST_PLACEMENT_TOP_LEFT || style->placement==XUI_TOAST_PLACEMENT_BOTTOM_LEFT;
    int center=style->placement==XUI_TOAST_PLACEMENT_TOP_CENTER || style->placement==XUI_TOAST_PLACEMENT_BOTTOM_CENTER;
    int bottom=style->placement==XUI_TOAST_PLACEMENT_BOTTOM_LEFT || style->placement==XUI_TOAST_PLACEMENT_BOTTOM_RIGHT ||
        style->placement==XUI_TOAST_PLACEMENT_BOTTOM_CENTER;
    int up=style->direction==XUI_TOAST_DIRECTION_UP || (style->direction==XUI_TOAST_DIRECTION_AUTO && bottom);
    float x=left ? m->fMargin : center ? (region.fW-width)*0.5f : region.fW-width-m->fMargin;
    float y=up ? region.fH-height-m->fMargin : m->fMargin;
    x=fmaxf(0,fminf(region.fW-width,x));
    y=fmaxf(0,fminf(region.fH-height,y));
    int count=(int)fminf(XUI_TOAST_VISIBLE_CAPACITY,fmaxf(1,floorf((ah+m->fGap)/(height+m->fGap))));
    if (m->iMaxVisible && count>m->iMaxVisible) count=m->iMaxVisible;
    int rows=queue->count ? queue->count : 1;
    if (count>rows) count=rows;
    float delta=(up ? -1 : 1)*(height+m->fGap);
    for (int i=0;i<count;++i)
        rects[i]=(xui_rect_t){lroundf(region.fX+x),lroundf(region.fY+y+i*delta),lroundf(width),lroundf(height)};
    return count;
}

static xui_rect_t toast_close_rect(xui_rect_t rect, const xui_toast_metrics_t *m) {
    int size=(int)fminf(m->fCloseSize,fminf(rect.fW,rect.fH));
    return (xui_rect_t){rect.fX+rect.fW-(int)m->fPaddingX-size,rect.fY+(int)m->fPaddingY,size,size};
}

static int toast_contains(xui_rect_t rect, float x, float y) {
    return rect.fW>0 && rect.fH>0 && x>=rect.fX && y>=rect.fY && x<rect.fX+rect.fW && y<rect.fY+rect.fH;
}

static int toast_first_visible(int selected,int count) {
    return count>0 && selected>=count ? selected-count+1 : 0;
}

int uidToastHit(xui_rect_t region, const uid_toast_style *style, const uid_toast_queue *queue,
                int selected, float x,float y, int *close) {
    *close=0;
    if (!toast_contains(region,x,y)) return -1;
    xui_rect_t rects[XUI_TOAST_VISIBLE_CAPACITY];
    int count=toast_rects(region,style,queue,rects);
    int first=toast_first_visible(selected,count);
    for (int i=count-1;i>=0;--i) if (toast_contains(rects[i],x,y)) {
        *close=toast_contains(toast_close_rect(rects[i],&style->metrics),x,y);
        return first+i;
    }
    return -1;
}

static int toast_text(xui_proxy proxy, xui_draw_context draw, xui_font font, const char *text, xui_rect_t rect,
                      uint32_t color, uint32_t flags) {
    if (rect.fW<=0 || rect.fH<=0) return UID_OK;
    const xui_text_item_t value={.iSize=sizeof(value),.pFont=font,.sText=text,.iTextSize=-1,.iFlags=XUI_TEXT_SHAPE_DEFAULT};
    return proxy->drawText(proxy,draw,&value,rect,color,flags|XUI_TEXT_CLIP);
}

static int toast_body(xui_context context,xui_proxy proxy,xui_draw_context draw,xui_font font,
                      const char *text,xui_rect_t rect,uint32_t color) {
    if (!*text || !font || rect.fW<=0 || rect.fH<=0) return UID_OK;
    const xui_text_layout_desc_t desc={.iSize=sizeof(desc),.sText=text,.iTextSize=-1,.pFont=font,
        .fMaxWidth=rect.fW,.fMaxHeight=rect.fH,.iWrapMode=XUI_TEXT_WRAP_WORD,
        .iFlags=XUI_TEXT_ALIGN_LEFT|XUI_TEXT_ALIGN_TOP|XUI_TEXT_CLIP,.fLineGap=2};
    xui_text_layout layout=NULL;
    int result=xuiTextLayoutCreate(context,&layout,&desc);
    if (result) return result;
    const char *source=xuiTextLayoutGetText(layout);
    int count=xuiTextLayoutGetLineCount(layout);
    for (int i=0;!result && source && i<count;++i) {
        xui_text_line_t line={0};
        result=xuiTextLayoutGetLine(layout,i,&line);
        if (result || line.iTextSize<=0) continue;
        const xui_text_item_t item={.iSize=sizeof(item),.pFont=font,.sText=source+line.iTextOffset,
            .iTextSize=line.iTextSize,.iFlags=XUI_TEXT_SHAPE_DEFAULT};
        result=proxy->drawText(proxy,draw,&item,
            (xui_rect_t){rect.fX+lroundf(line.fX),rect.fY+lroundf(line.fY),rect.fW,lroundf(line.fH)},
            color,XUI_TEXT_ALIGN_LEFT|XUI_TEXT_ALIGN_TOP|XUI_TEXT_CLIP);
    }
    xuiTextLayoutDestroy(layout);
    return result;
}

static uint32_t toast_style_color(xui_widget widget, const char *name, uint32_t fallback) {
    xui_style_property_t property={.iSize=sizeof(property)};
    if (xuiWidgetGetResolvedStyleProperty(widget,name,&property)==XUI_OK &&
        property.tValue.iType==XUI_STYLE_VALUE_COLOR) return property.tValue.iColor;
    return fallback;
}

int uidToastPaint(xui_widget widget, xui_draw_context draw, xui_font font, const uid_toast_style *style,
                  const uid_toast_queue *queue, int selected, int hover) {
    xui_proxy_t proxy={0};
    if (xuiGetProxy(xuiWidgetGetContext(widget),&proxy)!=XUI_OK || !proxy.drawText || !proxy.drawRectFill || !proxy.drawRectStroke)
        return UID_OK;
    const xui_toast_metrics_t *m=&style->metrics;
    xui_toast_colors_t colors=style->colors;
#define COLOR(FIELD,KEY) colors.FIELD=toast_style_color(widget,KEY,colors.FIELD)
    COLOR(iBackgroundColor,"toast.background.color");
    COLOR(iBorderColor,"toast.border.color");
    COLOR(iTextColor,"toast.text.color");
    COLOR(iMutedTextColor,"toast.text.muted_color");
    COLOR(iShadowColor,"toast.shadow.color");
    COLOR(iInfoColor,"toast.info.color");
    COLOR(iSuccessColor,"toast.success.color");
    COLOR(iWarningColor,"toast.warning.color");
    COLOR(iErrorColor,"toast.error.color");
    COLOR(iCloseColor,"toast.close.color");
    COLOR(iCloseHoverColor,"toast.close.hover_color");
#undef COLOR
    const xui_toast_colors_t *c=&colors;
    const uint32_t accent[]={c->iInfoColor,c->iSuccessColor,c->iWarningColor,c->iErrorColor};
    const char *const icons[]={"i","✓","!","×"};
    xui_rect_t rects[XUI_TOAST_VISIBLE_CAPACITY];
    int count=toast_rects(xuiWidgetGetContentRect(widget),style,queue,rects);
    int first=toast_first_visible(selected,count);
    int result=UID_OK;
    for (int i=0;!result && i<count;++i) {
        int index=first+i;
        uid_toast_row row=uidToastResolvedRow(style,queue,index);
        xui_rect_t box=rects[i];
        xui_rect_t shadow=box;
        shadow.fX+=2;
        shadow.fY+=2;
        if (c->iShadowColor&0xffu) result=proxy.drawRectFill(&proxy,draw,shadow,c->iShadowColor);
        if (!result) result=proxy.drawRectFill(&proxy,draw,box,c->iBackgroundColor);
        if (!result) result=proxy.drawRectStroke(&proxy,draw,box,1,index==selected ? accent[row.type] : c->iBorderColor);
        if (!result) result=proxy.drawRectFill(&proxy,draw,(xui_rect_t){box.fX,box.fY,box.fW<4 ? box.fW : 4,box.fH},
                                                accent[row.type]);
        int px=(int)m->fPaddingX,py=(int)m->fPaddingY;
        int icon=(int)fmaxf(0,fminf(m->fIconSize,fminf(box.fW-2*px,box.fH-2*py)));
        xui_rect_t mark={box.fX+px,box.fY+py,icon,icon};
        uint32_t iconColor=toast_style_color(widget,"toast.icon.background.color",(accent[row.type]&0xFFFFFF00u)|32u);
        if (!result && icon>0 && (iconColor&0xFFu))
            result=proxy.drawRectFill(&proxy,draw,mark,iconColor);
        if (!result) result=toast_text(&proxy,draw,font,icons[row.type],mark,accent[row.type],
            XUI_TEXT_ALIGN_CENTER|XUI_TEXT_ALIGN_MIDDLE);
        xui_rect_t close=toast_close_rect(box,m);
        uint32_t closeColor=index==hover ? c->iCloseHoverColor : c->iCloseColor;
        if (!result) result=toast_text(&proxy,draw,font,"×",close,closeColor,XUI_TEXT_ALIGN_CENTER|XUI_TEXT_ALIGN_MIDDLE);
        int left=mark.fX+icon+(int)m->fIconGap;
        int textW=close.fX-left-4;
        xui_rect_t title={left,box.fY+py,textW,20};
        if (!result) result=toast_text(&proxy,draw,font,row.title,title,c->iTextColor,XUI_TEXT_ALIGN_LEFT|XUI_TEXT_ALIGN_MIDDLE);
        xui_rect_t body={left,title.fY+title.fH,textW,box.fH-(title.fY+title.fH-box.fY)-(int)m->fProgressHeight};
        if (!result) result=toast_body(xuiWidgetGetContext(widget),&proxy,draw,font,row.message,body,c->iMutedTextColor);
        int progress=(int)m->fProgressHeight;
        if (!result && progress>0 && row.progress>0) {
            xui_rect_t bar={box.fX,box.fY+box.fH-progress,(int)lround(box.fW*row.progress),progress};
            result=proxy.drawRectFill(&proxy,draw,bar,toast_style_color(widget,"toast.progress.color",accent[row.type]));
        }
    }
    return result;
}

static int toast_scene_paint(xui_widget widget,xui_draw_context draw,uint32_t state,void *user) {
    (void)state;
    uid_instance *item=user;
    uid_preview *scene=item->scene;
    if (!uid_num(scene->document,item->id,"behavior.open",1)) return UID_OK;
    uid_toast_style style=uidToastStyle(scene->document,item->id,scene->zoom);
    return uidToastPaint(widget,draw,item->designed_font ? item->designed_font : scene->font,&style,item->toast_queue,-1,-1);
}

static int load_toast(uid_instance *item, const uid_document *d, xui_font font, int design) {
    if (design) {
        item->toast_queue=calloc(1,sizeof(*item->toast_queue));
        if (!item->toast_queue) return UID_ERROR;
        uid_value value;
        int result=uidGetProperty(d,item->id,"data.toasts",&value);
        if (!result) result=uidToastQueueRead(value.text,item->toast_queue);
        xui_cache_policy_t cache={.iSize=sizeof(cache),.iPolicy=XUI_CACHE_POLICY_SELF,
            .iFlags=XUI_CACHE_CLEAR_ON_UPDATE|XUI_CACHE_UPDATE_ALL_STATES};
        if (!result) result=xuiWidgetSetCachePolicy(item->widget,&cache);
        if (!result) result=xuiWidgetSetCacheRenderCallback(item->widget,toast_scene_paint,item);
        return result;
    }
    uid_toast_style style=uidToastStyle(d,item->id,1);
    xui_toast_desc_t desc={.iSize=sizeof(desc),.pFont=font,.iPlacement=style.placement,.iDirection=style.direction};
    int result=xuiToastCreate(item->scene->xui,&item->toast,&desc);
    if (!result) result=xuiToastSetMetrics(item->toast,&style.metrics);
    if (!result) result=xuiToastSetColors(item->toast,&style.colors);
    if (uidCommonUses(d,item->id)) {
        /* Native Toast reuses these slots when pending items become visible. */
        for (int i=0;!result && i<XUI_TOAST_VISIBLE_CAPACITY;++i)
            result=uidCommonApply(xuiToastGetItemWidget(item->toast,i),d,item->id,1,0,NULL,0);
    }
    return result;
}

static int load_selection_artwork(uid_instance *item,const uid_document *document,int kind,float zoom,xui_font font)
{
    if (kind==UID_SELECTION_CARD) return UID_OK;
    if (kind==UID_SELECTION_GROUP && uidSelectionHasChildren(document,item->id)) return UID_OK;
    const char *source=uid_text(document,item->id,"data.indicatorSource","");
    xui_proxy_t proxy={0};
    if (*source && xuiGetProxy(item->scene->xui,&proxy)==XUI_OK && proxy.surfaceLoadFile && proxy.surfaceDestroy)
        item->artwork[0]=load_form_icon(item->scene,&proxy,source);
    if (kind==UID_SELECTION_GROUP)
        return uidSelectionAddOptions(item->widget,font,document,item->id,zoom,item->artwork[0]);
    if (!item->artwork[0]) return UID_OK;
    xui_rect_t crops[2];
    uidSelectionReadCrops(document,item->id,crops);
    return uidSelectionSetImage(item->widget,kind,item->artwork[0],crops);
}

static int load_joystick_artwork(uid_instance *item,const uid_document *doc)
{
    xui_proxy_t proxy={0};
    if (xuiGetProxy(item->scene->xui,&proxy)!=XUI_OK || !proxy.surfaceLoadFile || !proxy.surfaceDestroy) return UID_OK;
    for (int part=XUI_VIRTUAL_JOYSTICK_PART_BASE;part<=XUI_VIRTUAL_JOYSTICK_PART_RIPPLE;++part) {
        const uid_artwork_fields *fields=uidArtworkFields(UID_ARTWORK_JOYSTICK_BASE+part);
        const char *source=uid_text(doc,item->id,fields->source,"");
        if (!*source) continue;
        if (!item->extra_artwork) {
            item->extra_artwork_count=XUI_VIRTUAL_JOYSTICK_PART_RIPPLE+1;
            item->extra_artwork=calloc((size_t)item->extra_artwork_count,sizeof(*item->extra_artwork));
            if (!item->extra_artwork) return UID_ERROR;
        }
        xui_surface image=load_form_icon(item->scene,&proxy,source);
        if (!image) continue;
        item->extra_artwork[part]=image;
        int crop[4];
        for (int i=0;i<4;++i) crop[i]=(int)lround(uid_num(doc,item->id,fields->crop[i],0));
        xui_rect_t rect=crop[2] && crop[3] ? (xui_rect_t){crop[0],crop[1],crop[2],crop[3]} : (xui_rect_t){0};
        int result=xuiVirtualJoystickSetSurface(item->widget,part,image,rect);
        if (result) return result;
    }
    return UID_OK;
}

static int load_inventory(uid_instance *item,const uid_document *doc,float zoom)
{
    uid_inventory_rows rows={0};
    uid_inventory_selected selected={0};
    int result=uidInventoryLoad(doc,item->id,&rows,&selected);
    xui_proxy_t proxy={0};
    if (!result && xuiGetProxy(item->scene->xui,&proxy)==XUI_OK && proxy.surfaceLoadFile && proxy.surfaceDestroy) {
        for (int i=0;i<rows.count;++i) {
            if (!rows.items[i].icon) continue;
            if (!item->extra_artwork) {
                item->extra_artwork_count=rows.count;
                item->extra_artwork=calloc((size_t)rows.count,sizeof(*item->extra_artwork));
                if (!item->extra_artwork) { result=UID_ERROR; break; }
            }
            item->extra_artwork[i]=load_form_icon(item->scene,&proxy,rows.items[i].icon);
        }
    }
    const uid_inventory_settings settings=uidInventorySettings(doc,item->id,zoom);
    if (!result) result=uidInventoryApply(item->widget,&settings,&rows,&selected,item->extra_artwork);
    uidInventoryClear(&rows);
    uidInventoryClearSelected(&selected);
    return result;
}

static int load_input_decorations(uid_instance *item,const uid_document *doc,float zoom)
{
    if (!uidLayoutHas(doc,item->id,"data.decorations")) return UID_OK;
    uid_input_decorations decorations;
    int result=uidInputDecorationsGet(doc,item->id,&decorations);
    xui_proxy_t proxy={0};
    if (!result && xuiGetProxy(item->scene->xui,&proxy)==XUI_OK && proxy.surfaceLoadFile && proxy.surfaceDestroy) {
        for (int i=0;i<decorations.count;++i) {
            const char *source=decorations.rows[i].source;
            if (!source || !*source) continue;
            if (!item->extra_artwork) {
                item->extra_artwork=calloc((size_t)decorations.count,sizeof(*item->extra_artwork));
                if (!item->extra_artwork) { result=UID_ERROR; break; }
                item->extra_artwork_count=decorations.count;
            }
            item->extra_artwork[i]=load_form_icon(item->scene,&proxy,source);
        }
    }
    if (!result) result=uidInputDecorationsApply(item->widget,&decorations,item->extra_artwork,zoom);
    uidInputDecorationsClear(&decorations);
    return result;
}

static int load_button_artwork(uid_instance *item,const uid_document *doc,float zoom)
{
    int result=uidButtonApply(item->widget,doc,item->id,zoom);
    if (result) return result;
    xui_proxy_t proxy={0};
    if (xuiGetProxy(item->scene->xui,&proxy)!=XUI_OK || !proxy.surfaceLoadFile || !proxy.surfaceDestroy) return UID_OK;
    const char *const sources[]={"data.iconSource","data.badgeSource"};
    const char *const keys[][4]={{"icon.x","icon.y","icon.w","icon.h"},
                                {"badge.sourceX","badge.sourceY","badge.sourceW","badge.sourceH"}};
    for (int i=0;i<2;++i) {
        const char *source=uid_text(doc,item->id,sources[i],"");
        if (!*source) continue;
        xui_surface surface=load_form_icon(item->scene,&proxy,source);
        if (!surface) continue;
        item->artwork[i]=surface;
        double crop[4];
        for (int j=0;j<4;++j) crop[j]=uid_num(doc,item->id,keys[i][j],0);
        xui_rect_t rect=uidButtonSourceRect(crop);
        result=i ? xuiButtonSetBadgeSurface(item->widget,surface,rect) : xuiButtonSetIcon(item->widget,surface,rect);
        if (result) return result;
    }
    if (!uidLayoutHas(doc,item->id,"data.statePatches")) return UID_OK;
    uid_button_patches patches;
    result=uidButtonPatchesGet(doc,item->id,&patches);
    for (int i=0;!result && i<UID_BUTTON_STATES;++i) {
        const uid_button_patch *row=&patches.items[i];
        if (!row->source || !*row->source) continue;
        if (!item->extra_artwork) {
            item->extra_artwork=calloc(UID_BUTTON_STATES,sizeof(*item->extra_artwork));
            if (!item->extra_artwork) { result=UID_ERROR; break; }
            item->extra_artwork_count=UID_BUTTON_STATES;
        }
        xui_surface surface=load_form_icon(item->scene,&proxy,row->source);
        if (!surface) continue;
        item->extra_artwork[i]=surface;
        xui_nine_patch_t patch=uidButtonNativePatch(row,surface);
        result=xuiButtonSetPatch(item->widget,uidButtonVisuals()[i].state,&patch);
    }
    uidButtonPatchesClear(&patches);
    return result;
}

static int load_display_artwork(uid_instance *item, const uid_document *d, int kind, float zoom) {
    const uid_artwork_fields *fields=uidArtworkFields(kind);
    const char *source=uid_text(d,item->id,fields->source,"");
    if (kind==UID_ARTWORK_IMAGE) {
        float src[4], dest[4];
        for (int i=0;i<4;++i) {
            src[i]=(float)uid_num(d,item->id,fields->crop[i],0);
            dest[i]=(float)uid_num(d,item->id,fields->slice[i],0)*zoom;
        }
        int r=src[2]>0 && src[3]>0 ?
            xuiImageSetSourceRect(item->widget,src[0],src[1],src[0]+src[2],src[1]+src[3]) : XUI_OK;
        if (!r && dest[2]>0 && dest[3]>0)
            r=xuiImageSetCustomRect(item->widget,dest[0],dest[1],dest[0]+dest[2],dest[1]+dest[3]);
        if (!r) r=xuiImageSetMode(item->widget,(int)uid_num(d,item->id,fields->mode,2));
        if (r) return r;
    }
    xui_proxy_t proxy={0};
    if (!*source || xuiGetProxy(item->scene->xui,&proxy)!=XUI_OK || !proxy.surfaceLoadFile || !proxy.surfaceDestroy)
        return UID_OK;
    int slot=kind==UID_ARTWORK_FILL;
    item->artwork[slot]=load_form_icon(item->scene,&proxy,source);
    if (!item->artwork[slot]) return UID_OK;
    if (kind==UID_ARTWORK_IMAGE) return xuiImageSetSurface(item->widget,item->artwork[slot]);
    int crop[4];
    for (int i=0;i<4;++i) crop[i]=(int)lround(uid_num(d,item->id,fields->crop[i],0));
    xui_rect_t rect=crop[2] && crop[3] ? (xui_rect_t){crop[0],crop[1],crop[2],crop[3]} : (xui_rect_t){0};
    if (kind==UID_ARTWORK_BREADCRUMB)
        return xuiBreadcrumbSetSeparatorIcon(item->widget,item->artwork[slot],rect,
            (float)uid_num(d,item->id,"metrics.separatorIconSize",12)*zoom);
    if (kind==UID_ARTWORK_PANEL_ICON) return xuiPanelSetIcon(item->widget,item->artwork[slot],rect);
    if (kind==UID_ARTWORK_ICON) {
        float size=(float)uid_num(d,item->id,"metrics.iconSize",0)*zoom;
        return xuiQrCodeSetIcon(item->widget,item->artwork[slot],rect,size);
    }
    int slice[4];
    for (int i=0;i<4;++i) slice[i]=(int)lround(uid_num(d,item->id,fields->slice[i],4));
    xui_nine_patch_t patch={.iSize=sizeof(patch),.pSurface=item->artwork[slot],.tSrc=rect,
        .tSlice={.fLeft=slice[0],.fTop=slice[1],.fRight=slice[2],.fBottom=slice[3]},
        .iMode=(int)uid_num(d,item->id,fields->mode,0),.iColor=(uint32_t)uid_num(d,item->id,fields->tint,0xFFFFFFFFu)};
    return kind==UID_ARTWORK_FILL ? xuiProgressSetFillPatch(item->widget,&patch) : xuiProgressSetTrackPatch(item->widget,&patch);
}

#define DISPLAY_NUM(FIELD,KEY,LABEL,GROUP,DEFAULT,MIN,MAX) .FIELD=uid_num(d,id,KEY,DEFAULT),
#define DISPLAY_COLOR(FIELD,KEY,LABEL,DEFAULT) .FIELD=(uint32_t)uid_num(d,id,KEY,DEFAULT),
#define DISPLAY_CHOICE(FIELD,KEY,LABEL,DEFAULT,CHOICES) .FIELD=(int)uid_num(d,id,KEY,DEFAULT),
static int create_progress(xui_context context, xui_font font, const uid_document *d, uid_id id, xui_widget *out, void *user) {
    (void)user;
    xui_progress_desc_t desc={.iSize=sizeof(desc),.pFont=font,.sText=uid_text(d,id,"text.template","{value}%"),
        UID_PROGRESS_NUMBERS(DISPLAY_NUM) UID_PROGRESS_COLORS(DISPLAY_COLOR) UID_PROGRESS_CHOICES(DISPLAY_CHOICE)};
    int result=xuiProgressCreate(context,out,&desc);
    if (!result) result=xuiProgressSetColors(*out,desc.iTrackColor,desc.iFillColor);
    if (!result) result=xuiProgressSetTextColor(*out,desc.iTextColor);
    if (!result) result=xuiProgressSetFillTextColor(*out,desc.iFillTextColor);
    return result;
}

static xui_step_bar_desc_t step_appearance(const uid_document *d, uid_id id) {
    return (xui_step_bar_desc_t){.iSize=sizeof(xui_step_bar_desc_t),
        .iStyle=(int)uid_num(d,id,"behavior.style",1),
        UID_STEP_NUMBERS(DISPLAY_NUM) UID_STEP_COLORS(DISPLAY_COLOR)};
}

static int step_colors(xui_widget widget, const xui_step_bar_desc_t *desc) {
    int result=xuiStepBarSetColors(widget,desc->iDoneColor,desc->iActiveColor,desc->iPendingColor,desc->iLineColor);
    if (!result) result=xuiStepBarSetTextColors(widget,desc->iTextColor,desc->iActiveTextColor,desc->iPendingTextColor);
    if (!result) result=xuiStepBarSetBackgroundColor(widget,desc->iBackgroundColor);
    return result;
}

int uidStepPreviewStyle(xui_widget widget, const uid_document *d, uid_id id) {
    xui_step_bar_desc_t desc=step_appearance(d,id);
    int result=xuiStepBarSetStyle(widget,desc.iStyle);
    if (!result) result=xuiStepBarSetMetrics(widget,desc.fBarHeight,desc.fDotRadius,desc.fLineWidth);
    if (!result) result=step_colors(widget,&desc);
    return result;
}

static int create_step_bar(xui_context context, xui_font font, const uid_document *d, uid_id id, xui_widget *out, void *user) {
    (void)user;
    uid_list_rows rows;
    uid_value value;
    if (uidGetProperty(d,id,"data.steps",&value)!=UID_OK) return UID_INVALID;
    int result=uidListRowsRead(value.text,&rows);
    if (result!=UID_OK) return result;
    const char *titles[UID_STEP_MAX_STEPS];
    if (rows.count>UID_STEP_MAX_STEPS) { uidListRowsClear(&rows); return UID_LIMIT; }
    for (int i=0;i<rows.count;++i) titles[i]=rows.items[i].text;
    xui_step_bar_desc_t desc=step_appearance(d,id);
    desc.pFont=font;
    desc.ppTitles=titles;
    desc.iStepCount=rows.count;
    desc.iCurrent=uidStepCurrent((int)uid_num(d,id,"data.current",1),rows.count);
    result=xuiStepBarCreate(context,out,&desc);
    if (!result) result=step_colors(*out,&desc);
    uidListRowsClear(&rows);
    return result;
}

static int create_qr(xui_context context, xui_font font, const uid_document *d, uid_id id, xui_widget *out, void *user) {
    (void)font;
    (void)user;
    xui_qrcode_desc_t desc={.iSize=sizeof(desc),.sValue=uid_text(d,id,"data.value",UID_QR_DEFAULT_VALUE),
        UID_QR_NUMBERS(DISPLAY_NUM) UID_QR_COLORS(DISPLAY_COLOR)};
    int result=xuiQrCodeCreate(context,out,&desc);
    if (!result) result=xuiQrCodeSetColors(*out,desc.iForegroundColor,desc.iBackgroundColor);
    return result;
}

static int create_image(xui_context context, xui_font font, const uid_document *d, uid_id id, xui_widget *out, void *user) {
    (void)font;
    (void)user;
    xui_image_desc_t desc={.iSize=sizeof(desc),UID_IMAGE_CHOICES(DISPLAY_CHOICE) UID_IMAGE_COLORS(DISPLAY_COLOR)};
    int result=xuiImageCreate(context,out,&desc);
    return result ? result : xuiImageSetColor(*out,desc.iColor);
}

#define CHART_TRY(call) do { int status_=(call); if (status_!=XUI_OK) return status_; } while (0)
static int populate_chart_series(xui_widget chart, const uid_chart_style *style, const uid_chart_data *data,
                                 const uid_chart_series *series, float zoom) {
    int type=series->type ? series->type : style->seriesType;
    int index=-1;
    CHART_TRY(xuiChartAddSeries(chart,type,series->name ? series->name : "",&index));
    uint32_t color=uidChartSeriesColor(style,series);
    xui_chart_point_t points[UID_CHART_POINT_LIMIT];
    int count=0;
    for (int i=0;i<data->point_count;++i) {
        const uid_chart_point *p=&data->points[i];
        if (p->series==series->id) points[count++]=uidChartNativePoint(p,color);
    }
    CHART_TRY(xuiChartSetSeriesData(chart,index,points,count));
    CHART_TRY(xuiChartSetSeriesColor(chart,index,color));
    CHART_TRY(xuiChartSetSeriesVisible(chart,index,series->visible));
    if (series->symbol)
        CHART_TRY(xuiChartSetSeriesSymbol(chart,index,series->symbol==UID_CHART_SYMBOL_HIDDEN ? 0 : series->symbol));
    if (series->symbol_size>0) CHART_TRY(xuiChartSetSeriesSymbolSize(chart,index,(float)series->symbol_size*zoom));
    if (type==XUI_CHART_SERIES_LINE) {
        CHART_TRY(xuiChartSetSeriesAreaFill(chart,index,series->fill,series->has_fill_color ? series->fill_color : color));
        CHART_TRY(xuiChartSetSeriesSmooth(chart,index,series->smooth));
        if (series->dash_count) {
            float dash[UID_CHART_DASH_LIMIT];
            for (int i=0;i<series->dash_count;++i) dash[i]=(float)series->dash[i]*zoom;
            CHART_TRY(xuiChartSetSeriesDash(chart,index,dash,series->dash_count));
        }
    } else if (type==XUI_CHART_SERIES_SCATTER) {
        if (series->radius_min>0 && series->radius_max>=series->radius_min)
            CHART_TRY(xuiChartSetSeriesValueRadius(chart,index,(float)series->radius_min*zoom,(float)series->radius_max*zoom));
        if (series->has_value_min_color || series->has_value_max_color)
            CHART_TRY(xuiChartSetSeriesValueColor(chart,index,series->has_value_min_color ? series->value_min_color : color,
                series->has_value_max_color ? series->value_max_color : color));
    }
    return XUI_OK;
}

int uidChartPopulate(xui_widget chart, const uid_document *document, uid_id node,
                     const uid_chart_data *data, float zoom, int animate) {
    uid_chart_style s=uidChartStyle(document,node);
    CHART_TRY(xuiChartSetTitle(chart,uid_text(document,node,"text","Chart")));
    CHART_TRY(xuiChartSetColors(chart,s.backgroundColor,s.plotColor,s.gridColor,s.axisColor,s.textColor,s.tooltipColor,s.tooltipTextColor));
    CHART_TRY(xuiChartSetXAxis(chart,s.xAxis));
    CHART_TRY(xuiChartSetYAxis(chart,s.yAxis));
    CHART_TRY(xuiChartSetBarMode(chart,s.barMode));
    CHART_TRY(xuiChartSetBarDirection(chart,s.barDirection));
    CHART_TRY(xuiChartSetPieMode(chart,s.pieMode));
    CHART_TRY(xuiChartSetPieInnerRadius(chart,(float)s.pieInnerRadius));
    CHART_TRY(xuiChartSetLegendVisible(chart,s.legendVisible));
    CHART_TRY(xuiChartSetTooltipVisible(chart,s.tooltipVisible));
    CHART_TRY(xuiChartSetLodThreshold(chart,s.lodThreshold));
    CHART_TRY(xuiChartSetPadding(chart,((xui_thickness_t){
        lroundf(s.padding.fLeft*zoom),lroundf(s.padding.fTop*zoom),lroundf(s.padding.fRight*zoom),lroundf(s.padding.fBottom*zoom)})));
    if (s.useViewRange && uidChartRangeValid(0,(double[]){s.minX,s.maxX,s.minY,s.maxY}))
        CHART_TRY(xuiChartSetViewRange(chart,s.minX,s.maxX,s.minY,s.maxY));
    else CHART_TRY(xuiChartResetViewRange(chart));
    if (s.useBrushRange && uidChartRangeValid(1,(double[]){s.brushMinX,s.brushMaxX,s.brushMinY,s.brushMaxY}))
        CHART_TRY(xuiChartSetBrushRange(chart,s.brushMinX,s.brushMaxX,s.brushMinY,s.brushMaxY));
    else CHART_TRY(xuiChartClearBrushRange(chart));
    CHART_TRY(xuiChartClearSeries(chart));
    for (int i=0;i<data->series_count;++i)
        CHART_TRY(populate_chart_series(chart,&s,data,&data->series[i],zoom));
    return xuiChartSetAnimation(chart,animate && s.animation,(float)s.animationDuration);
}
#undef CHART_TRY

static int create_chart(xui_context context, xui_font font, const uid_document *d, uid_id id, xui_widget *out, void *user) {
    (void)d;
    (void)id;
    (void)user;
    xui_chart_desc_t desc={.iSize=sizeof(desc),.pFont=font};
    return xuiChartCreate(context,out,&desc);
}

static int load_chart(xui_widget widget, const uid_document *document, uid_id node, float zoom, int animate) {
    uid_chart_data data;
    int result=uidChartDataGet(document,node,&data);
    if (result==UID_OK) result=uidChartPopulate(widget,document,node,&data,zoom,animate);
    uidChartDataClear(&data);
    return result;
}

void uidBarReleaseIcons(xui_context context, xui_surface *icons) {
    xui_proxy_t proxy={0};
    if (!icons || xuiGetProxy(context,&proxy)!=XUI_OK || !proxy.surfaceDestroy) return;
    for (int i=0;i<XUI_TOOLBAR_ITEM_CAPACITY;++i) {
        if (icons[i]) proxy.surfaceDestroy(&proxy,icons[i]);
        icons[i]=NULL;
    }
}

static int populate_toolbar(xui_widget widget, const uid_document *d, uid_id id, const uid_bar_items *items,
                            float zoom, xui_surface *icons, uid_bar_asset_path resolve, void *user) {
    xui_toolbar_item_t native[XUI_TOOLBAR_ITEM_CAPACITY]={0};
    for (int i=0;i<items->count;++i) {
        const uid_bar_item *item=&items->items[i];
        native[i]=(xui_toolbar_item_t){.sText=item->text,.sTooltip=item->tooltip,.iType=item->type,
            .iState=(item->enabled ? XUI_TOOLBAR_ITEM_ENABLED : 0)|(item->flag ? XUI_TOOLBAR_ITEM_CHECKED : 0),
            .iValue=item->value,.iGroup=item->group};
    }
    int result=xuiToolbarSetItems(widget,native,items->count);
    if (result) return result;
    xui_context context=xuiWidgetGetContext(widget);
    uidBarReleaseIcons(context,icons);
    xui_proxy_t proxy={0};
    if (icons && xuiGetProxy(context,&proxy)==XUI_OK && proxy.surfaceLoadFile && proxy.surfaceDestroy) {
        for (int i=0;i<items->count;++i) {
            const uid_bar_item *item=&items->items[i];
            if (!item->icon) continue;
            icons[i]=load_artwork(&proxy,item->icon,resolve,user);
            if (!icons[i]) continue;
            xui_rect_t source=item->w>0 && item->h>0 ?
                (xui_rect_t){lround(item->x),lround(item->y),lround(item->w),lround(item->h)} : (xui_rect_t){0};
            result=xuiToolbarSetItemIcon(widget,i,icons[i],source);
            if (result) return result;
        }
    }
#define BAR_METRIC(FIELD,KEY,LABEL,STYLE,DEFAULT,MIN) .FIELD=(float)uid_num(d,id,KEY,DEFAULT)*zoom,
#define BAR_COLOR(FIELD,KEY,LABEL,STYLE,DEFAULT) .FIELD=(uint32_t)uid_num(d,id,KEY,DEFAULT),
    xui_toolbar_metrics_t metrics={.iSize=sizeof(metrics),.iOrientation=(int)uid_num(d,id,"behavior.orientation",0),
        UID_TOOLBAR_METRICS(BAR_METRIC)};
    xui_toolbar_colors_t colors={.iSize=sizeof(colors),UID_TOOLBAR_COLORS(BAR_COLOR)};
    result=xuiToolbarSetMetrics(widget,&metrics);
    if (!result) result=xuiToolbarSetColors(widget,&colors);
    if (!result) result=xuiToolbarSetOverflow(widget,uid_num(d,id,"behavior.overflow",1)!=0,metrics.fOverflowSize,NULL,NULL);
    return result;
}

static int populate_statusbar(xui_widget widget, const uid_document *d, uid_id id, const uid_bar_items *items, float zoom) {
    xui_statusbar_item_t native[XUI_STATUSBAR_ITEM_CAPACITY]={0};
    for (int i=0;i<items->count;++i) {
        const uid_bar_item *item=&items->items[i];
        native[i]=(xui_statusbar_item_t){.sText=item->text,.iType=item->type,.iSection=item->section,.iValue=item->value,
            .iState=(item->enabled ? XUI_STATUSBAR_ITEM_ENABLED : 0)|(item->flag ? XUI_STATUSBAR_ITEM_CLICKABLE : 0),
            .fWidth=(float)item->width*zoom,.fFlex=(float)item->flex,
            .fMin=(float)item->minimum,.fMax=(float)item->maximum,.fValue=(float)item->progress};
    }
    xui_statusbar_metrics_t metrics={.iSize=sizeof(metrics),UID_STATUSBAR_METRICS(BAR_METRIC)};
    xui_statusbar_colors_t colors={.iSize=sizeof(colors),UID_STATUSBAR_COLORS(BAR_COLOR)};
    int result=xuiStatusBarSetItems(widget,native,items->count);
    if (!result) result=xuiStatusBarSetMetrics(widget,&metrics);
    if (!result) result=xuiStatusBarSetColors(widget,&colors);
    return result;
}
#undef BAR_COLOR
#undef BAR_METRIC

static int preview_bar_style(xui_widget widget, const uid_document *document, uid_id id, int kind, float zoom) {
    xui_style_property_t properties[23];
    size_t count=0;
    const char *prefix=kind==UID_BAR_TOOLBAR ? "toolbar" : "statusbar";
    char keys[23][56];
#define BAR_STYLE(NAME,TYPE,MEMBER,VALUE) \
    snprintf(keys[count],sizeof(keys[count]),"%s.%s",prefix,NAME); \
    properties[count]=(xui_style_property_t){.iSize=sizeof(xui_style_property_t),.sName=keys[count], \
        .tValue={.iSize=sizeof(xui_style_value_t),.iType=TYPE,.MEMBER=VALUE}}; \
    ++count;
#define BAR_METRIC(FIELD,KEY,LABEL,STYLE,DEFAULT,MIN) \
    BAR_STYLE(STYLE,XUI_STYLE_VALUE_FLOAT,fFloat,(float)uid_num(document,id,KEY,DEFAULT)*zoom)
#define BAR_COLOR(FIELD,KEY,LABEL,STYLE,DEFAULT) \
    BAR_STYLE(STYLE,XUI_STYLE_VALUE_COLOR,iColor,(uint32_t)uid_num(document,id,KEY,DEFAULT))
    if (kind==UID_BAR_TOOLBAR) {
        BAR_STYLE("orientation",XUI_STYLE_VALUE_INT,iInt,(int)uid_num(document,id,"behavior.orientation",0))
        UID_TOOLBAR_METRICS(BAR_METRIC) UID_TOOLBAR_COLORS(BAR_COLOR)
    } else {
        UID_STATUSBAR_METRICS(BAR_METRIC) UID_STATUSBAR_COLORS(BAR_COLOR)
    }
#undef BAR_COLOR
#undef BAR_METRIC
#undef BAR_STYLE
    return xuiWidgetSetInlineStyle(widget,properties,count);
}

int uidBarPopulate(xui_widget widget, const uid_document *document, uid_id node, int kind, const uid_bar_items *items,
                   float zoom, int design, xui_surface *icons, uid_bar_asset_path resolve, void *user) {
    int result=kind==UID_BAR_TOOLBAR ? populate_toolbar(widget,document,node,items,zoom,icons,resolve,user) :
        kind==UID_BAR_STATUS ? populate_statusbar(widget,document,node,items,zoom) : UID_INVALID;
    if (!result && design) result=preview_bar_style(widget,document,node,kind,zoom);
    if (!result) {
        int hover=(int)uid_num(document,node,"data.hoverIndex",-1);
        result=kind==UID_BAR_TOOLBAR ? xuiToolbarSetHoverIndex(widget,hover) : xuiStatusBarSetHoverIndex(widget,hover);
    }
    return result;
}

int uidBarVisualItemAt(xui_widget widget, int kind, float x, float y)
{
    if (!widget || !kind) return -1;
    xui_rect_t bounds=xuiWidgetGetWorldRect(widget);
    x-=bounds.fX;
    y-=bounds.fY;
    int toolbar=kind==UID_BAR_TOOLBAR;
    int count=toolbar ? xuiToolbarGetItemCount(widget) : xuiStatusBarGetItemCount(widget);
    for (int i=0;i<count;++i) {
        xui_rect_t rect=toolbar ? xuiToolbarGetItemRect(widget,i) : xuiStatusBarGetItemRect(widget,i);
        if (rect.fW>0 && rect.fH>0 && x>=rect.fX && x<rect.fX+rect.fW && y>=rect.fY && y<rect.fY+rect.fH)
            return i;
    }
    return -1;
}

static int create_bar(xui_context context, xui_font font, const uid_document *d, uid_id id, xui_widget *out, void *user) {
    (void)d;
    (void)id;
    if ((int)(intptr_t)user==UID_BAR_TOOLBAR) {
        xui_toolbar_desc_t desc={.iSize=sizeof(desc),.pFont=font};
        return xuiToolbarCreate(context,out,&desc);
    }
    xui_statusbar_desc_t desc={.iSize=sizeof(desc),.pFont=font};
    return xuiStatusBarCreate(context,out,&desc);
}

static int load_bar(uid_instance *item, const uid_document *document, uid_id id, int kind, float zoom, int design) {
    uid_value value;
    if (uidGetProperty(document,id,"data.items",&value)!=UID_OK) return UID_INVALID;
    uid_bar_items rows;
    int result=uidBarItemsRead(value.text,kind,&rows);
    for (int i=0;!result && kind==UID_BAR_TOOLBAR && i<rows.count;++i) {
        if (!rows.items[i].icon) continue;
        item->toolbar_icons=calloc(XUI_TOOLBAR_ITEM_CAPACITY,sizeof(*item->toolbar_icons));
        if (!item->toolbar_icons) result=UID_ERROR;
        break;
    }
    uid_runtime_host *host=&item->scene->host;
    if (!result) result=uidBarPopulate(item->widget,document,id,kind,&rows,zoom,design,item->toolbar_icons,host->asset_path,host->user);
    uidBarItemsClear(&rows);
    return result;
}

void uidMenuPopupsClear(uid_menu_popups *popups) {
    while (popups->count) xuiWidgetDestroy(popups->menus[--popups->count]);
}

#define MENU_STYLE_VALUE(KEY,TYPE,FIELD,VALUE) {.iSize=sizeof(xui_style_property_t),.sName=KEY, \
    .tValue={.iSize=sizeof(xui_style_value_t),.iType=TYPE,.FIELD=VALUE}},

static int menu_bar_style(xui_widget widget, const uid_document *d, uid_id id, float zoom, int design) {
#define METRIC(FIELD,KEY,LABEL,STYLE,DEFAULT,MIN) .FIELD=(float)uid_num(d,id,KEY,DEFAULT)*zoom,
#define COLOR(FIELD,KEY,LABEL,STYLE,DEFAULT) .FIELD=(uint32_t)uid_num(d,id,KEY,DEFAULT),
    const xui_menubar_metrics_t metrics={.iSize=sizeof(metrics),UID_MENUBAR_METRICS(METRIC)};
    const xui_menubar_colors_t colors={.iSize=sizeof(colors),UID_MENUBAR_COLORS(COLOR)};
#undef COLOR
#undef METRIC
    int result=xuiMenuBarSetMetrics(widget,&metrics);
    if (!result) result=xuiMenuBarSetColors(widget,&colors);
    if (result || !design) return result;
#define METRIC(FIELD,KEY,LABEL,STYLE,DEFAULT,MIN) \
    MENU_STYLE_VALUE(STYLE,XUI_STYLE_VALUE_FLOAT,fFloat,metrics.FIELD)
#define COLOR(FIELD,KEY,LABEL,STYLE,DEFAULT) \
    MENU_STYLE_VALUE(STYLE,XUI_STYLE_VALUE_COLOR,iColor,colors.FIELD)
    const xui_style_property_t style[]={UID_MENUBAR_METRICS(METRIC) UID_MENUBAR_COLORS(COLOR)};
#undef COLOR
#undef METRIC
    return xuiWidgetSetInlineStyle(widget,style,sizeof(style)/sizeof(*style));
}

static xui_menu_desc_t menu_popup_desc(const uid_document *d, uid_id id, int kind, xui_font font, float zoom) {
#define METRIC(FIELD,KEY,LABEL,STYLE,DEFAULT,MIN) .FIELD=(float)uidMenuPopupValue(d,id,kind,KEY,DEFAULT)*zoom,
#define COLOR(FIELD,KEY,LABEL,STYLE,DEFAULT) .FIELD=(uint32_t)uidMenuPopupValue(d,id,kind,KEY,DEFAULT),
    return (xui_menu_desc_t){.iSize=sizeof(xui_menu_desc_t),.pFont=font,.bHasMetrics=1,.bHasColors=1,
        .tMetrics={.iSize=sizeof(xui_menu_metrics_t),UID_MENU_METRICS(METRIC)},
        .tColors={.iSize=sizeof(xui_menu_colors_t),UID_MENU_COLORS(COLOR)}};
#undef COLOR
#undef METRIC
}

static int build_menu(xui_context context, xui_widget embedded_owner, const xui_menu_desc_t *desc,
                      const uid_menu_data *data, int parent, int design, uid_menu_popups *popups, xui_widget *out) {
    xui_menu_item_t rows[XUI_MENU_ITEM_CAPACITY];
    int count=0;
    for (int i=0;i<data->count;++i) {
        const uid_menu_item *row=&data->items[i];
        if (row->parent!=parent) continue;
        xui_widget child=NULL;
        if (row->type==XUI_MENU_ITEM_SUBMENU && uidMenuChildren(data,row->id)) {
            int result=build_menu(context,NULL,desc,data,row->id,design,popups,&child);
            if (result) return result;
        }
        rows[count++]=(xui_menu_item_t){.sText=row->text,.sShortcut=row->shortcut,.iType=row->type,
            .iState=uidMenuState(row),.iValue=row->value,.iIcon=row->icon,.pSubmenu=child};
    }
    xui_widget widget=NULL;
    int result=embedded_owner ? xuiWidgetCreateTyped(context,xuiMenuGetType(context),&widget,desc) :
        xuiMenuCreate(context,&widget,desc);
    if (result) return result;
    if (!embedded_owner) popups->menus[popups->count++]=widget;
    if (design) {
#define COLOR(FIELD,KEY,LABEL,STYLE,DEFAULT) MENU_STYLE_VALUE(STYLE,XUI_STYLE_VALUE_COLOR,iColor,desc->tColors.FIELD)
        const xui_style_property_t style[]={UID_MENU_COLORS(COLOR)};
#undef COLOR
        result=xuiWidgetSetInlineStyle(widget,style,sizeof(style)/sizeof(*style));
    }
    if (!result) result=xuiMenuSetItems(widget,rows,count);
    if (!result && embedded_owner) result=xuiWidgetAddChild(embedded_owner,widget);
    if (result && embedded_owner) xuiWidgetDestroy(widget);
    if (!result) *out=widget;
    return result;
}
#undef MENU_STYLE_VALUE

static int layout_menu_dropdown(xui_widget bar, xui_rect_t content, void *user) {
    (void)content;
    xui_widget menu=xuiWidgetGetFirstChild(bar);
    if (!menu) return UID_OK;
    xui_rect_t anchor=xuiMenuBarGetItemRect(bar,(int)(intptr_t)user);
    float width,height;
    int result=xuiMenuMeasure(menu,&width,&height);
    return result ? result : xuiLayoutArrangeChild(bar,menu,(xui_rect_t){anchor.fX,anchor.fY+anchor.fH,width,height});
}

int uidMenuPopulate(xui_widget bar, xui_widget owner, xui_font font, const uid_document *d, uid_id id,
                    const uid_menu_data *data, float zoom, int design, uid_menu_popups *popups, xui_widget *root) {
    xui_context context=xuiWidgetGetContext(bar ? bar : owner);
    *root=NULL;
    int hover=(int)uid_num(d,id,"data.hoverIndex",-1);
    xui_menu_desc_t popup=menu_popup_desc(d,id,bar ? UID_MENU_BAR : UID_MENU_POPUP,font,zoom);
    if (bar) {
        xui_menubar_item_t rows[XUI_MENUBAR_ITEM_CAPACITY];
        int count=0;
        for (int i=0;i<data->count;++i) {
            const uid_menu_item *row=&data->items[i];
            if (row->parent) continue;
            xui_widget child=NULL;
            if (uidMenuChildren(data,row->id)) {
                int result=build_menu(context,NULL,&popup,data,row->id,design,popups,&child);
                if (result) return result;
            }
            rows[count++]=(xui_menubar_item_t){.sText=row->text,.iState=row->enabled ? XUI_MENUBAR_ITEM_ENABLED : 0,
                .iValue=row->value,.iMnemonic=row->mnemonic,.pMenu=child};
        }
        int result=menu_bar_style(bar,d,id,zoom,design);
        if (!result) result=xuiMenuBarSetItems(bar,rows,count);
        if (!result && hover<count) result=xuiMenuBarSetHoverIndex(bar,hover);
        int open=(int)uid_num(d,id,"data.openIndex",-1);
        if (!result && design==UID_MENU_PREVIEW_INLINE && open>=0 && open<count &&
            rows[open].pMenu && (rows[open].iState&XUI_MENUBAR_ITEM_ENABLED)) {
            int index=0;
            for (int i=0;i<data->count;++i) {
                const uid_menu_item *entry=&data->items[i];
                if (entry->parent || index++!=open) continue;
                xui_widget dropdown=NULL;
                result=build_menu(context,bar,&popup,data,entry->id,design,popups,&dropdown);
                if (!result) result=xuiMenuSetHoverIndex(dropdown,-1);
                if (!result) result=xuiWidgetSetLayoutChildrenCallback(bar,layout_menu_dropdown,(void*)(intptr_t)open);
                if (!result && hover<0) result=xuiMenuBarSetHoverIndex(bar,open);
                break;
            }
        }
        return result;
    }
    int result=build_menu(context,design==UID_MENU_PREVIEW_INLINE ? owner : NULL,&popup,data,0,design,popups,root);
    if (!result && hover<uidMenuChildren(data,0)) result=xuiMenuSetHoverIndex(*root,hover);
    return result;
}

static int create_menubar(xui_context context, xui_font font, const uid_document *d, uid_id id, xui_widget *out, void *user) {
    (void)d;
    (void)id;
    (void)user;
    const xui_menubar_desc_t desc={.iSize=sizeof(desc),.pFont=font};
    return xuiMenuBarCreate(context,out,&desc);
}

static int load_menu(uid_instance *item, const uid_document *d, int kind, xui_font font, float zoom, int design) {
    uid_menu_data data;
    int result=uidMenuDataGet(d,item->id,kind,&data);
    if (!result && !(item->menu_popups=calloc(1,sizeof(*item->menu_popups)))) result=UID_ERROR;
    if (!result) result=uidMenuPopulate(kind==UID_MENU_BAR ? item->widget : NULL,item->widget,font,d,item->id,
                                        &data,zoom,design ? UID_MENU_PREVIEW_INLINE : UID_MENU_RUNTIME,item->menu_popups,&item->menu);
    if (!result && kind==UID_MENU_POPUP) {
        if (design) result=xuiWidgetSetVisible(item->menu,uid_num(d,item->id,"behavior.previewOpen",1)!=0);
        else {
            result=xuiWidgetSetHitTestVisible(item->widget,0);
            if (!result) result=xuiWidgetSetEnabled(item->menu,uid_num(d,item->id,"enabled",1)!=0);
            if (!result) result=xuiWidgetSetVisible(item->menu,uid_num(d,item->id,"visible",1)!=0);
        }
    }
    uidMenuDataClear(&data);
    return result;
}

int uidPopupConfigure(xui_widget popup, const uid_document *document, uid_id id, float zoom, int embedded) {
#define NUM(FIELD,KEY,LABEL,GROUP,DEFAULT,MIN,MAX) .FIELD=(float)uid_num(document,id,KEY,DEFAULT)*zoom,
#define CHOICE(FIELD,KEY,LABEL,DEFAULT,LIST) .FIELD=(int)uid_num(document,id,KEY,DEFAULT),
#define FLAG(FIELD,KEY,LABEL,DEFAULT) .FIELD=uid_num(document,id,KEY,DEFAULT)!=0,
#define COLOR(FIELD,KEY,LABEL,STYLE,DEFAULT) .FIELD=(uint32_t)uid_num(document,id,KEY,DEFAULT),
    const xui_popup_desc_t value={.iSize=sizeof(value), UID_POPUP_METRICS(NUM) UID_POPUP_CHOICES(CHOICE)
        UID_POPUP_FLAGS(FLAG) UID_POPUP_PANEL_COLORS(COLOR) UID_POPUP_SCROLL_COLORS(COLOR)};
#undef COLOR
#undef FLAG
#undef CHOICE
#undef NUM
    int result=xuiPopupSetContentSize(popup,value.fContentWidth,value.fContentHeight);
    if (!result) result=xuiPopupSetMaxSize(popup,value.fMaxWidth,value.fMaxHeight);
    if (!result) result=xuiPopupSetGap(popup,embedded ? 0 : value.fGap);
    if (!result) result=xuiPopupSetOffset(popup,embedded ? 0 : value.fOffsetX,embedded ? 0 : value.fOffsetY);
    if (!result) result=xuiPopupSetMargin(popup,value.fMargin);
    if (!result) result=xuiPopupSetAnchor(popup,embedded ? XUI_POPUP_ANCHOR_FIXED : value.iAnchor);
    if (!result) result=xuiPopupSetDirection(popup,embedded ? XUI_POPUP_DIRECTION_RIGHT_DOWN : value.iDirection);
    if (!result) result=xuiPopupSetClosePolicy(popup,embedded ? XUI_POPUP_OUTSIDE_IGNORE : value.iOutsidePolicy,
        embedded ? XUI_POPUP_OWNER_PASSTHROUGH : value.iOwnerPolicy,embedded ? XUI_POPUP_ESCAPE_IGNORE : value.iEscapePolicy);
    if (!result) result=xuiPopupSetModal(popup,!embedded && value.bModal);
    if (!result) result=xuiPopupSetConsumeInside(popup,!embedded && value.bConsumeInside);
    if (!result) result=xuiPopupSetMatchOwnerWidth(popup,value.bMatchOwnerWidth);
    if (!result) result=xuiPopupSetFocusPolicy(popup,embedded ? XUI_POPUP_FOCUS_NONE : value.iFocusPolicy,NULL);
    if (!result) result=xuiPopupSetMetrics(popup,value.fPadding,value.fBorderWidth,value.fShadowSize);
    float scrollbar=fmaxf(1,value.fScrollbarSize);
    if (value.iScrollbarMode==XUI_SCROLLBAR_MODE_COMPACT) scrollbar=fminf(8,scrollbar);
    if (!result) result=xuiPopupSetScrollbarStyle(popup,value.iScrollbarMode,scrollbar);
    if (!result) result=xuiPopupSetColors(popup,value.iPanelColor,value.iBorderColor,value.iShadowColor,embedded ? 0 : value.iBackdropColor);
    xui_widget scroll=xuiPopupGetScrollViewWidget(popup);
    if (!result) result=xuiScrollViewSetColors(scroll,value.iTrackColor,value.iThumbColor,value.iHoverColor,
        value.iActiveColor,value.iFocusColor,value.iDisabledColor);
    if (result || !embedded) return result;
#define STYLE_VALUE(KEY,COLOR) {.iSize=sizeof(xui_style_property_t),.sName=KEY, \
    .tValue={.iSize=sizeof(xui_style_value_t),.iType=XUI_STYLE_VALUE_COLOR,.iColor=COLOR}}
#define STYLE_COLOR(FIELD,KEY,LABEL,STYLE,DEFAULT) STYLE_VALUE(STYLE,value.FIELD),
    xui_style_property_t style[]={UID_POPUP_PANEL_COLORS(STYLE_COLOR) UID_POPUP_SCROLL_COLORS(STYLE_COLOR)};
#undef STYLE_COLOR
    style[3].tValue.iColor=0;
    result=xuiWidgetSetInlineStyle(popup,style,sizeof(style)/sizeof(*style));
    const xui_style_property_t clear_background=STYLE_VALUE("scrollview.background.color",0);
    if (!result) result=xuiWidgetSetInlineStyle(scroll,&clear_background,1);
    const xui_style_property_t bars[]={
        STYLE_VALUE("scrollbar.track.color",value.iTrackColor),
        STYLE_VALUE("scrollbar.thumb.color",value.iThumbColor),
        STYLE_VALUE("scrollbar.thumb.hover_color",value.iHoverColor),
        STYLE_VALUE("scrollbar.thumb.active_color",value.iActiveColor),
        STYLE_VALUE("scrollbar.focus.color",value.iFocusColor),
        STYLE_VALUE("scrollbar.disabled.color",value.iDisabledColor)
    };
#undef STYLE_VALUE
    xui_widget frame=xuiPopupGetFrameWidget(popup);
    if (!result) result=xuiWidgetSetInlineStyle(xuiScrollFrameGetHScrollBarWidget(frame),bars,sizeof(bars)/sizeof(*bars));
    if (!result) result=xuiWidgetSetInlineStyle(xuiScrollFrameGetVScrollBarWidget(frame),bars,sizeof(bars)/sizeof(*bars));
    return result;
}

int uidPopupPreviewLayout(xui_widget popup, xui_rect_t origin) {
    int result=xuiPopupSetAnchorRect(popup,(xui_rect_t){0,0,origin.fW,origin.fH});
    if (!result) result=xuiPopupApplyPlacement(popup);
    if (!result) {
        xui_rect_t rect=xuiPopupGetPopupRect(popup);
        result=xuiWidgetSetRect(popup,(xui_rect_t){origin.fX,origin.fY,rect.fW,rect.fH});
    }
    return result;
}

int uidPopupPopulate(xui_widget popup, xui_font font, const uid_popup_labels *labels, float zoom) {
    xui_widget content=xuiPopupGetContentWidget(popup);
    int result=xuiWidgetSetLayoutType(content,XUI_LAYOUT_MANUAL);
    for (int i=0;!result && i<labels->count;++i) {
        const uid_popup_label *label=&labels->items[i];
        xui_label_desc_t desc={.iSize=sizeof(desc),.pFont=font,.sText=label->text,.iTextColor=label->color,
            .iTextFlags=uidPopupLabelFlags(label->align)};
        xui_widget widget=NULL;
        result=xuiLabelCreate(xuiWidgetGetContext(popup),&widget,&desc);
        if (!result) result=xuiLabelSetTextColor(widget,label->color);
        if (!result) result=xuiWidgetSetRect(widget,(xui_rect_t){lround(label->x*zoom),lround(label->y*zoom),
            lround(label->width*zoom),lround(label->height*zoom)});
        if (!result) result=xuiWidgetAddChild(content,widget);
        if (result && widget) xuiWidgetDestroy(widget);
    }
    return result;
}

static int popup_contains(xui_rect_t rect,float x,float y) {
    return rect.fW>0 && rect.fH>0 && x>=rect.fX && x<rect.fX+rect.fW && y>=rect.fY && y<rect.fY+rect.fH;
}

int uidPopupLabelAt(xui_widget popup,float x,float y,xui_widget *label) {
    if (label) *label=NULL;
    if (!popup) return -1;
    xui_widget viewport=xuiPopupGetViewportWidget(popup);
    if (!viewport || !xuiWidgetGetEffectiveVisible(viewport) ||
        !popup_contains(xuiWidgetGetWorldRect(viewport),x,y)) return -1;
    xui_widget content=xuiPopupGetContentWidget(popup);
    if (!content) return -1;
    int index=0,hit=-1;
    for (xui_widget child=xuiWidgetGetFirstChild(content);child;child=xuiWidgetGetNextSibling(child),++index) {
        if (!xuiWidgetGetEffectiveVisible(child) || !popup_contains(xuiWidgetGetWorldRect(child),x,y)) continue;
        if (label) *label=child;
        hit=index;
    }
    return hit;
}

static int create_popup(xui_context xui, xui_font font, const uid_document *d, uid_id id, xui_widget *out, void *user) {
    (void)font;
    (void)d;
    (void)id;
    (void)user;
    int result=xuiPopupCreate(xui,out,NULL);
    if (!result) result=xuiWidgetSetLayoutType(xuiPopupGetContentWidget(*out),XUI_LAYOUT_MANUAL);
    return result;
}

static xui_widget popup_child(xui_widget popup, const char *slot, void *user) {
    (void)user;
    return slot && !strcmp(slot,"content") ? xuiPopupGetContentWidget(popup) : NULL;
}

static int load_popup(uid_instance *item, const uid_document *d, xui_widget parent, xui_font font, float zoom, int design) {
    xui_widget popup=item->widget;
    xui_rect_t origin=xuiWidgetGetRect(popup);
    int result=uidPopupConfigure(popup,d,item->id,zoom,design);
    if (!result && !uidPopupHasChildren(d,item->id)) {
        uid_value value;
        uid_popup_labels labels={0};
        result=uidGetProperty(d,item->id,"data.content",&value);
        if (!result) result=uidPopupLabelsRead(value.text,&labels);
        if (!result) result=uidPopupPopulate(popup,font,&labels,zoom);
        uidPopupLabelsClear(&labels);
    }
    if (result) return result;
    if (design) {
        result=xuiWidgetSetLayer(popup,XUI_LAYER_NORMAL,0);
        if (!result) result=uidPopupPreviewLayout(popup,origin);
        if (!result) result=xuiWidgetSetVisible(popup,uid_num(d,item->id,"behavior.open",1)!=0);
        if (!result) result=xuiPopupSetScroll(popup,(float)uid_num(d,item->id,"value.scrollX",0)*zoom,
                                             (float)uid_num(d,item->id,"value.scrollY",0)*zoom);
        return result;
    }
    xui_widget anchor=NULL;
    result=xuiWidgetCreate(item->scene->xui,&anchor);
    if (!result) result=xuiWidgetSetRect(anchor,origin);
    if (!result) result=xuiWidgetSetHitTestVisible(anchor,0);
    if (!result) result=xuiWidgetSetVisible(anchor,uid_num(d,item->id,"visible",1)!=0);
    if (!result) result=xuiWidgetSetEnabled(anchor,uid_num(d,item->id,"enabled",1)!=0);
    if (!result) result=xuiPopupSetOwner(popup,anchor);
    if (!result) result=xuiWidgetInsertBefore(parent,anchor,popup);
    if (!result) result=xuiWidgetRemoveFromParent(popup);
    if (result) {
        if (anchor) xuiWidgetDestroy(anchor);
        return result;
    }
    item->popup_anchor=anchor;
    return UID_OK;
}

static int create_canvas(xui_context context, xui_font font, const uid_document *d, uid_id id, xui_widget *out, void *user) {
    (void)font;
    (void)user;
#define CANVAS_BOOL(FIELD,KEY,LABEL,DEFAULT) .FIELD=uid_num(d,id,KEY,DEFAULT)!=0,
    xui_canvas_desc_t desc={.iSize=sizeof(desc),
        UID_CANVAS_FIELDS(DISPLAY_NUM,DISPLAY_COLOR,DISPLAY_CHOICE,CANVAS_BOOL)};
#undef CANVAS_BOOL
    int result=xuiCanvasCreate(context,out,&desc);
    if (result) return result;
    xui_widget frame=xuiCanvasGetFrameWidget(*out);
    result=xuiCanvasSetColors(*out,desc.iBackgroundColor,desc.iBorderColor,desc.iPenColor);
    if (!result) result=xuiScrollFrameSetMetrics(frame,desc.fScrollbarSize,desc.fMinThumbSize,desc.fButtonSize);
    if (!result) result=xuiScrollFrameSetColors(frame,desc.iTrackColor,desc.iThumbColor,desc.iHoverColor,desc.iActiveColor,
                                              desc.iFocusColor,desc.iDisabledColor);
    if (!result) result=xuiScrollFrameSetButtonColors(frame,desc.iButtonColor,desc.iButtonIconColor);
    if (!result) result=xuiScrollFrameSetCornerColors(frame,desc.iCornerColor,desc.iGripColor);
    return result;
}

static int load_canvas(uid_instance *item, const uid_document *d, float zoom, xui_font font) {
    uid_value value;
    if (uidGetProperty(d,item->id,"data.commands",&value)!=UID_OK) return UID_INVALID;
    uid_canvas_commands commands;
    int result=uidCanvasCommandsRead(value.text,&commands);
    if (result) return result;
    xui_widget canvas=item->widget, frame=xuiCanvasGetFrameWidget(canvas);
    uid_id id=item->id;
    xui_proxy_t proxy={0};
    if (zoom!=1 && xuiGetProxy(item->scene->xui,&proxy)==XUI_OK && proxy.surfaceCreate) {
        result=xuiCanvasSetCanvasSize(canvas,
            fminf((float)uid_num(d,id,"metrics.canvasWidth",520)*zoom,32767),
            fminf((float)uid_num(d,id,"metrics.canvasHeight",360)*zoom,32767));
        if (!result) result=xuiScrollFrameSetMetrics(frame,(float)uid_num(d,id,"metrics.scrollbarSize",14)*zoom,
            (float)uid_num(d,id,"metrics.minThumbSize",24)*zoom,(float)uid_num(d,id,"metrics.buttonSize",0)*zoom);
        if (!result) result=xuiScrollFrameSetWheelStep(frame,(float)uid_num(d,id,"metrics.wheelStep",48)*zoom);
    }
    if (!result) result=uidCanvasReplay(canvas,d,id,&commands,zoom,font,item->scene->host.asset_path,item->scene->host.user);
    if (!result) result=xuiCanvasSetOffset(canvas,(float)uid_num(d,id,"value.offsetX",0)*zoom,
                                         (float)uid_num(d,id,"value.offsetY",0)*zoom);
    uidCanvasCommandsClear(&commands);
    return result;
}
#undef DISPLAY_CHOICE
#undef DISPLAY_COLOR
#undef DISPLAY_NUM

static int set_window_state(xui_widget widget, const uid_document *d, uid_id id) {
    int result=xuiWindowSetMaximized(widget,uid_num(d,id,"behavior.maximized",0)!=0);
    if (!result) result=xuiWindowSetCollapsed(widget,uid_num(d,id,"behavior.collapsed",0)!=0);
    return result;
}

static int window_preview_style(xui_widget widget, const uid_document *d, uid_id id, float zoom) {
#define COLOR(KEY,LABEL,STYLE,DEFAULT) {.iSize=sizeof(xui_style_property_t),.sName=STYLE, \
    .tValue={.iSize=sizeof(xui_style_value_t),.iType=XUI_STYLE_VALUE_COLOR,.iColor=(uint32_t)uid_num(d,id,KEY,DEFAULT)}},
#define METRIC(KEY,LABEL,STYLE,DEFAULT,MIN,MAX) {.iSize=sizeof(xui_style_property_t),.sName=STYLE, \
    .tValue={.iSize=sizeof(xui_style_value_t),.iType=XUI_STYLE_VALUE_FLOAT, \
             .fFloat=(float)uidWindowMetric(uid_num(d,id,KEY,DEFAULT),DEFAULT,MIN)*zoom}},
    const xui_style_property_t properties[]={UID_WINDOW_COLORS(COLOR) UID_WINDOW_STATE_COLORS(COLOR)
        UID_WINDOW_CHROME(METRIC) UID_WINDOW_ICON_SIZE(METRIC) UID_WINDOW_MINIMUM(METRIC)};
#undef COLOR
#undef METRIC
    return xuiWidgetSetInlineStyle(widget,properties,sizeof(properties)/sizeof(*properties));
}

static int section_preview_style(xui_widget widget, const uid_document *d, uid_id id, int kind, float zoom) {
    static const char *const tab_colors[]={
        "tabs.background.color","tabs.tab.color","tabs.tab.hover_color","tabs.tab.active_color",
        "tabs.tab.focus_color","tabs.tab.disabled_color","tabs.text.color","tabs.text.active_color",
        "tabs.border.color","tabs.client.color"
    };
    static const char *const accordion_colors[]={
        "accordion.background.color","accordion.header.color","accordion.header.hover_color",
        "accordion.header.expanded_color","accordion.content.color","accordion.border.color",
        "accordion.text.color","accordion.text.active_color","accordion.text.disabled_color"
    };
    static const char *const tab_metrics[]={"tabs.tab.width","tabs.tab.height"};
    static const char *const accordion_metrics[]={"accordion.header.height","accordion.spacing","accordion.content.padding"};
#define COLOR(KEY,LABEL,DEFAULT) (uint32_t)uid_num(d,id,KEY,DEFAULT),
    const uint32_t tab_values[]={UID_TABS_COLORS(COLOR) UID_TABS_FRAME_COLORS(COLOR)};
    const uint32_t accordion_values[]={UID_ACCORDION_COLORS(COLOR)};
#undef COLOR
#define METRIC(KEY,LABEL,DEFAULT,MIN,MAX) (float)uid_num(d,id,KEY,DEFAULT)*zoom,
    const float tab_sizes[]={UID_TABS_METRICS(METRIC)};
    const float accordion_sizes[]={UID_ACCORDION_METRICS(METRIC)};
#undef METRIC
    _Static_assert(sizeof(tab_colors)/sizeof(*tab_colors)==sizeof(tab_values)/sizeof(*tab_values),"tab colors");
    _Static_assert(sizeof(accordion_colors)/sizeof(*accordion_colors)==sizeof(accordion_values)/sizeof(*accordion_values),"accordion colors");
    int tabs=kind==UID_SECTION_TABS;
    const char *const *color_names=tabs ? tab_colors : accordion_colors;
    const char *const *metric_names=tabs ? tab_metrics : accordion_metrics;
    const uint32_t *colors=tabs ? tab_values : accordion_values;
    const float *metrics=tabs ? tab_sizes : accordion_sizes;
    size_t color_count=tabs ? sizeof(tab_values)/sizeof(*tab_values) : sizeof(accordion_values)/sizeof(*accordion_values);
    size_t metric_count=tabs ? sizeof(tab_sizes)/sizeof(*tab_sizes) : sizeof(accordion_sizes)/sizeof(*accordion_sizes);
    xui_style_property_t properties[sizeof(tab_colors)/sizeof(*tab_colors)+sizeof(accordion_metrics)/sizeof(*accordion_metrics)];
    for (size_t i=0; i<color_count; ++i)
        properties[i]=(xui_style_property_t){.iSize=sizeof(*properties),.sName=color_names[i],
            .tValue={.iSize=sizeof(xui_style_value_t),.iType=XUI_STYLE_VALUE_COLOR,.iColor=colors[i]}};
    for (size_t i=0; i<metric_count; ++i)
        properties[color_count+i]=(xui_style_property_t){.iSize=sizeof(*properties),.sName=metric_names[i],
            .tValue={.iSize=sizeof(xui_style_value_t),.iType=XUI_STYLE_VALUE_FLOAT,.fFloat=metrics[i]}};
    return xuiWidgetSetInlineStyle(widget,properties,(int)(color_count+metric_count));
}

static int apply_scroll(xui_widget widget, const uid_document *document, uid_id id, float zoom, void *user);
static int builtin_create(xui_context xui, xui_font font, const uid_document *d, uid_id id,
                          xui_widget *out, void *user) {
    int kind = (int)(intptr_t)user, r;
    const char *text = uid_text(d, id, "text", "");
    uint32_t color = (uint32_t)uid_num(d, id, "textColor", 0x233246FFu);
    if (kind == 0) {
        xui_cache_policy_t policy = {0};
        r = xuiWidgetCreate(xui, out);
        if (r)
            return r;
        policy.iSize = sizeof(policy);
        policy.iPolicy = XUI_CACHE_POLICY_SELF;
        policy.iFlags = XUI_CACHE_CLEAR_ON_UPDATE;
        xuiWidgetSetCachePolicy(*out, &policy);
        xuiWidgetSetCacheRenderCallback(*out, box_paint, (void *)(uintptr_t)0xFFFFFFFFu);
        xuiWidgetSetLayoutType(*out, XUI_LAYOUT_MANUAL);
        return XUI_OK;
    }
    if (kind == 1) {
        xui_panel_desc_t panel = {.iSize = sizeof(panel), .sTitle = text, .pFont = font, .iTitleColor = color, .bClipClient=1};
        r = xuiPanelCreate(xui, out, &panel);
        return r ? r : xuiWidgetSetLayoutType(xuiPanelGetClientWidget(*out), XUI_LAYOUT_MANUAL);
    }
    if (kind == 2) {
        xui_label_desc_t a = {0};
        a.iSize = sizeof(a);
        a.pFont = font;
        a.sText = text;
        a.iTextColor = color;
        a.iTextFlags = UID_LABEL_DEFAULT_FLAGS;
        return xuiLabelCreate(xui, out, &a);
    }
    if (kind == 3) {
        xui_input_desc_t a = {0};
        a.iSize = sizeof(a);
        a.pFont = font;
        a.sText = text;
        a.sPlaceholder = "Type here";
        a.iTextColor = color;
        a.iBackgroundColor = 0xFFFFFFFFu;
        return xuiInputCreate(xui, out, &a);
    }
    if (kind == 4) {
        xui_button_desc_t a = {0};
        a.iSize = sizeof(a);
        a.pFont = font;
        a.sText = text;
        a.iTextColor = color;
        return xuiButtonCreate(xui, out, &a);
    }
    if (kind == 5) {
        xui_checkbox_desc_t a = {0};
        a.iSize = sizeof(a);
        a.pFont = font;
        a.sText = text;
        a.iTextColor = color;
        a.bChecked = (int)uid_num(d, id, "checked", 0);
        return xuiCheckBoxCreate(xui, out, &a);
    }
    if (kind == 6) {
        uid_split_panes panes;
        if (uidSplitPanesGet(d, id, &panes, NULL) != UID_OK) return UID_INVALID;
        int side_by_side = (int)uid_num(d, id, "sideBySide", 1);
        xui_split_layout_desc_t a = {.iSize=sizeof(a),.iPaneCount=panes.count,
            .iOrientation=side_by_side ? XUI_ORIENTATION_VERTICAL : XUI_ORIENTATION_HORIZONTAL};
        r = xuiSplitLayoutCreate(xui, out, &a);
        for (int i = 0; !r && i < panes.count; ++i) {
            xui_widget client = xuiSplitLayoutGetPaneWidget(*out, i);
            xuiWidgetSetUserData(client, (void *)(intptr_t)panes.items[i].id);
            r = xuiWidgetSetLayoutType(client, XUI_LAYOUT_MANUAL);
        }
        uidSplitPanesClear(&panes);
        return r;
    }
    if (kind == 7) return create_list(xui,font,d,id,out);
    if (kind == 8 || kind == 11) {
        int grid = kind == 8;
        r = grid ? xuiTableGridCreate(xui,out,NULL) : xuiTableViewCreate(xui,out,NULL);
        if (!r && font) r = grid ? xuiTableGridSetFont(*out,font) : xuiTableViewSetFont(*out,font);
        return r;
    }
    if (kind == 9) {
        r = xuiDockPanelCreate(xui, out, NULL);
        if (!r && font) r = xuiDockPanelSetFont(*out, font);
        return r;
    }
    if (kind == 10) {
        xui_hyperlink_desc_t link = {.iSize=sizeof(link),.sText=text,.pFont=font};
#define LINK_COLOR(FIELD, SETTER, KEY, LABEL, DEFAULT) link.FIELD = (uint32_t)uid_num(d,id,KEY,DEFAULT);
#define LINK_CHOICE(FIELD, SETTER, KEY, LABEL, DEFAULT, CHOICES) link.FIELD = (int)uid_num(d,id,KEY,DEFAULT);
#define LINK_BOOL(FIELD, KEY, LABEL) link.FIELD = uid_num(d,id,KEY,1) != 0;
#define LINK_SPACING(FIELD, SETTER, KEY, LABEL) link.FIELD = (float)uid_num(d,id,KEY,0);
        UID_HYPERLINK_COLORS(LINK_COLOR)
        UID_HYPERLINK_FLAGS(LINK_CHOICE)
        UID_HYPERLINK_UNDERLINES(LINK_BOOL)
        UID_HYPERLINK_SPACING(LINK_SPACING)
#undef LINK_SPACING
#undef LINK_BOOL
#undef LINK_CHOICE
#undef LINK_COLOR
        return xuiHyperlinkCreate(xui,out,&link);
    }
    if (kind == 12) return create_tree(xui,font,d,id,out);
    if (kind == 13 || kind == 14) return create_sections(xui,font,d,id,kind==13 ? UID_SECTION_TABS : UID_SECTION_ACCORDION,out);
    if (kind == 15) return create_window(xui,font,d,id,out);
    return UID_UNSUPPORTED;
}
void uidXuiReadSplitSizes(xui_widget widget, uid_split_panes *panes, int divider, float scale) {
    if (divider<0 || divider+1>=panes->count) return;
    double largest=1000000;
    for (int i=divider;i<=divider+1;++i) {
        uid_split_pane *pane=&panes->items[i];
        if (pane->mode==UID_SPLIT_FIXED) {
            float size=xuiSplitLayoutGetPaneFixedSize(widget,i);
            if (size==(float)(pane->fixed*scale)) continue;
            if (size==(float)(pane->minimum*scale)) pane->fixed=pane->minimum;
            else if (pane->maximum>0 && size==(float)(pane->maximum*scale)) pane->fixed=pane->maximum;
            else pane->fixed=fmin(8192,size/(double)scale);
        } else {
            float weight=xuiSplitLayoutGetPaneWeight(widget,i);
            if (weight!=(float)pane->weight) pane->weight=weight;
            largest=fmax(largest,pane->weight);
        }
    }
    if (largest>1000000) {
        /* Keep the layout ratios when a native weight exceeds the model limit. */
        for (int i=0;i<panes->count;++i) panes->items[i].weight*=1000000/largest;
    }
}

static int apply_split_panes(xui_widget w, const uid_document *d, uid_id id, float zoom) {
    uid_split_panes panes;
    int explicit_panes;
    int result = uidSplitPanesGet(d, id, &panes, &explicit_panes);
    if (result != UID_OK) return result;
    for (int i = 0; !result && i < panes.count; ++i) {
        const uid_split_pane *pane = &panes.items[i];
        result = xuiSplitLayoutSetPaneWeight(w, i, (float)pane->weight);
        if (!result && (explicit_panes || zoom!=1))
            result = xuiSplitLayoutSetPaneMinSize(w, i, (float)(pane->minimum * zoom));
        if (!result && explicit_panes) {
            result = xuiSplitLayoutSetPaneMaxSize(w, i, (float)(pane->maximum * zoom));
            if (!result && pane->mode == UID_SPLIT_FIXED) {
                result = xuiSplitLayoutSetPaneMode(w, i, XUI_SPLIT_PANE_FIXED);
                if (!result) result = xuiSplitLayoutSetPaneFixedSize(w, i, (float)(pane->fixed * zoom));
            }
        }
    }
    uidSplitPanesClear(&panes);
    double layout=uid_num(d,id,"metrics.dividerSize",3), visual=uid_num(d,id,"metrics.dividerVisualSize",3);
    double hit=uid_num(d,id,"metrics.dividerHitSize",12);
    if (!result && (layout!=3 || visual!=3 || hit!=12))
        result=xuiSplitLayoutSetDividerMetrics(w,(float)(layout*zoom),(float)(visual*zoom),(float)(hit*zoom));
    uint32_t normal=(uint32_t)uid_num(d,id,"appearance.dividerColor",0xCAD6E4FFu);
    uint32_t hover=(uint32_t)uid_num(d,id,"appearance.hoverColor",0x8EA6C0FFu);
    uint32_t active=(uint32_t)uid_num(d,id,"appearance.activeColor",0x317ED6FFu);
    uint32_t shadow=(uint32_t)uid_num(d,id,"appearance.shadowColor",0x317ED633u);
    if (!result && (normal!=0xCAD6E4FFu || hover!=0x8EA6C0FFu || active!=0x317ED6FFu || shadow!=0x317ED633u))
        result=xuiSplitLayoutSetColors(w,normal,hover,active,shadow);
    return result;
}

static int builtin_apply(xui_widget w, const uid_document *d, uid_id id, float zoom, void *u) {
    int result = xuiWidgetSetRect(w, (xui_rect_t){(int)lround(uid_num(d, id, "x", 0) * zoom),
                                            (int)lround(uid_num(d, id, "y", 0) * zoom),
                                            (int)lround(uid_num(d, id, "width", 160) * zoom),
                                            (int)lround(uid_num(d, id, "height", 36) * zoom)});
    if (!result && (intptr_t)u == 6) return apply_split_panes(w,d,id,zoom);
    if (!result && (intptr_t)u == 7) return apply_list(w,d,id,zoom);
    if (!result && ((intptr_t)u==8 || (intptr_t)u==11))
        return apply_table_columns(w,d,id,(intptr_t)u==8,zoom);
    if (!result && (intptr_t)u == 9) {
        uid_value value;
        uid_dock_windows windows;
        result=uidGetProperty(d,id,"windows",&value);
        if (!result) result=uidDockWindowsRead(value.text,&windows);
        if (!result) {
            result=apply_dock_settings(w,d,id,zoom);
            if (!result) result=uidXuiDockAddWindows(w,xuiDockPanelGetFont(w),d,id,&windows,zoom,0);
            uidDockWindowsClear(&windows);
        }
        return result;
    }
    if (!result && (intptr_t)u == 12) {
#define METRIC(KEY, LABEL, DEFAULT, MIN, MAX) (float)uid_num(d,id,KEY,DEFAULT) * zoom,
        const float metrics[] = {UID_TREE_METRICS(METRIC)};
#undef METRIC
        result = xuiTreeViewSetMetrics(w,metrics[0],metrics[1],metrics[2],metrics[3]);
        if (!result) result = xuiTreeViewSetSelected(w,(int)uid_num(d,id,"data.selected",1));
        if (!result && uid_num(d,id,"value.scrollY",0)<=0) result = xuiTreeViewSetScroll(w,0);
    }
    if (!result && (intptr_t)u==13) {
#define METRIC(KEY,LABEL,DEFAULT,MIN,MAX) (float)uid_num(d,id,KEY,DEFAULT)*zoom,
        const float metrics[]={UID_TABS_METRICS(METRIC)};
        result=xuiTabsSetTabSize(w,metrics[0],metrics[1]);
    }
    if (!result && (intptr_t)u==14) {
        const float metrics[]={UID_ACCORDION_METRICS(METRIC)};
#undef METRIC
        result=xuiAccordionSetMetrics(w,metrics[0],metrics[1],metrics[2]);
    }
    if (!result && (intptr_t)u==15) {
#define METRIC(KEY,LABEL,STYLE,DEFAULT,MIN,MAX) (float)uidWindowMetric(uid_num(d,id,KEY,DEFAULT),DEFAULT,MIN),
        const float chrome[]={UID_WINDOW_CHROME(METRIC)};
        const float icon[]={UID_WINDOW_ICON_SIZE(METRIC)};
        const float minimum[]={UID_WINDOW_MINIMUM(METRIC)};
#undef METRIC
        result=xuiWindowSetChrome(w,chrome[0],chrome[1],chrome[2],chrome[3]);
        if (!result) result=xuiWindowSetIconSize(w,icon[0]);
        if (!result) result=xuiWindowSetMinSize(w,minimum[0],minimum[1]);
    }
    return result;
}
static int dock_window_index(xui_widget dock,int id) {
    for (int i=0;id && i<xuiDockPanelGetWindowCount(dock);++i)
        if ((intptr_t)xuiDockPanelGetWindowUserData(dock,i)==id) return i;
    return -1;
}

static xui_widget builtin_child(xui_widget w, const char *slot, void *u) {
    if ((intptr_t)u == 1)
        return slot && !strcmp(slot, "content") ? xuiPanelGetClientWidget(w) : NULL;
    if ((intptr_t)u == 15)
        return slot && !strcmp(slot, "content") ? xuiWindowGetClientWidget(w) : NULL;
    if ((intptr_t)u == 6) {
        int id = uidSplitPaneId(slot);
        for (int i = 0; id && i < xuiSplitLayoutGetPaneCount(w); ++i) {
            xui_widget client = xuiSplitLayoutGetPaneWidget(w, i);
            if ((intptr_t)xuiWidgetGetUserData(client) == id) return client;
        }
        return NULL;
    }
    if ((intptr_t)u == 9) {
        int index=dock_window_index(w,uidDockSlotId(slot));
        return index<0 ? NULL : xuiDockPanelGetWindowClient(w,index);
    }
    if ((intptr_t)u==UID_NAV_CAROUSEL && xuiWidgetGetType(w)==xuiCarouselGetType(xuiWidgetGetContext(w))) {
        int id=uidSectionSlotId(slot);
        for (int i=0;id && i<xuiCarouselGetPageCount(w);++i) {
            xui_widget page=xuiCarouselGetPageWidget(w,i);
            if ((intptr_t)xuiWidgetGetUserData(page)==id) return page;
        }
        return NULL;
    }
    if ((intptr_t)u==13 || (intptr_t)u==14) {
        int tabs=(intptr_t)u==13, id=uidSectionSlotId(slot);
        int count=tabs ? xuiTabsGetItemCount(w) : xuiAccordionGetSectionCount(w);
        for (int i=0; id && i<count; ++i) {
            xui_widget client=tabs ? xuiTabsGetPageWidget(w,i) : xuiAccordionGetClientWidget(w,i);
            if ((intptr_t)xuiWidgetGetUserData(client)==id) return client;
        }
        return NULL;
    }
    return slot && !strcmp(slot, "content") ? w : NULL;
}

#define SCALAR_NUMBER(FIELD, ID, NAME, GROUP, DEFAULT, MIN, MAX) \
    .FIELD = (float)uid_num(document, id, ID, DEFAULT),
#define SCALAR_COLOR(FIELD, ID, NAME, DEFAULT) \
    .FIELD = (uint32_t)uid_num(document, id, ID, DEFAULT),
#define SCALAR_CHOICE(FIELD, ID, NAME, DEFAULT, CHOICES) \
    .FIELD = (int)uid_num(document, id, ID, DEFAULT),
#define CONTROL(TYPE, ID, LEGACY, LABEL, PREFIX, WIDTH, HEIGHT, XL_DESC, C_DESC, XL_CREATE, C_CREATE, FIELDS, CHANGE) \
    static int create##TYPE(xui_context xui, xui_font font, const uid_document *document, uid_id id, \
                            xui_widget *out, void *user) { \
        (void)font; (void)user; \
        C_DESC desc = {.iSize=sizeof(desc), FIELDS(SCALAR_NUMBER, SCALAR_COLOR, SCALAR_CHOICE)}; \
        return C_CREATE(xui, out, &desc); \
    }
UID_SCALAR_CONTROLS(CONTROL)
#undef CONTROL
#define SCALAR_BOOL(FIELD, ID, NAME, DEFAULT) .FIELD = uid_num(document, id, ID, DEFAULT) != 0,
#define CONTROL(TYPE, ID, LEGACY, NAME, DESC, CREATE, HOST, XL_HOST) \
    static int create##TYPE(xui_context xui, xui_font font, const uid_document *document, uid_id id, \
                            xui_widget *out, void *user) { \
        (void)font; (void)user; \
        DESC desc = {.iSize=sizeof(desc), UID_SCROLL_FIELDS(SCALAR_NUMBER,SCALAR_COLOR,SCALAR_CHOICE,SCALAR_BOOL)}; \
        int result = CREATE(xui,out,&desc); \
        xui_widget frame = result == XUI_OK ? uid_scroll_frame(*out) : NULL; \
        if (result == XUI_OK && (desc.fScrollbarSize == 0 || desc.fMinThumbSize == 0)) \
            result = xuiScrollFrameSetMetrics(frame,desc.fScrollbarSize,desc.fMinThumbSize,desc.fButtonSize); \
        if (result == XUI_OK && (!desc.iTrackColor || !desc.iThumbColor || !desc.iHoverColor || \
            !desc.iActiveColor || !desc.iFocusColor || !desc.iDisabledColor)) \
            result = xuiScrollFrameSetColors(frame,desc.iTrackColor,desc.iThumbColor,desc.iHoverColor, \
                                             desc.iActiveColor,desc.iFocusColor,desc.iDisabledColor); \
        if (result == XUI_OK && (!desc.iButtonColor || !desc.iButtonIconColor)) \
            result = xuiScrollFrameSetButtonColors(frame,desc.iButtonColor,desc.iButtonIconColor); \
        if (result == XUI_OK && (!desc.iCornerColor || !desc.iGripColor)) \
            result = xuiScrollFrameSetCornerColors(frame,desc.iCornerColor,desc.iGripColor); \
        return result == XUI_OK ? xuiWidgetSetLayoutType(HOST(*out),XUI_LAYOUT_MANUAL) : result; \
    } \
    static xui_widget host##TYPE(xui_widget widget, const char *slot, void *user) { \
        (void)user; \
        return slot && !strcmp(slot,"content") ? HOST(widget) : NULL; \
    }
UID_SCROLL_CONTROLS(CONTROL)
#undef CONTROL
#undef SCALAR_BOOL
#undef SCALAR_CHOICE
#undef SCALAR_COLOR
#undef SCALAR_NUMBER

static int apply_scroll(xui_widget widget, const uid_document *document, uid_id id, float zoom, void *user) {
    int result = builtin_apply(widget,document,id,zoom,user);
    xui_widget frame = uid_scroll_frame(widget);
    if (result != XUI_OK || !frame) return result != XUI_OK ? result : UID_INVALID;
    if (zoom != 1.0f) {
        result = xuiScrollFrameSetContentSize(frame, (float)uid_num(document,id,"metrics.contentWidth",520)*zoom,
                                             (float)uid_num(document,id,"metrics.contentHeight",360)*zoom);
        if (result == XUI_OK) result = xuiScrollFrameSetMetrics(frame,
            (float)uid_num(document,id,"metrics.scrollbarSize",14)*zoom,
            (float)uid_num(document,id,"metrics.minThumbSize",24)*zoom,
            (float)uid_num(document,id,"metrics.buttonSize",16)*zoom);
        if (result == XUI_OK) result = xuiScrollFrameSetWheelStep(frame,(float)uid_num(document,id,"metrics.wheelStep",48)*zoom);
        if (result == XUI_OK) result = xuiScrollFrameSetOffset(frame,
            (float)uid_num(document,id,"value.offsetX",0)*zoom,(float)uid_num(document,id,"value.offsetY",0)*zoom);
    }
    return result;
}

int uidXuiRegisterBuiltins(uid_context *c) {
    int i, r;
    uid_xui_adapter a;
    static const char *types[] = {"xui.form",  "xui.panel",  "xui.label",
                                  "xui.input", "xui.button", "xui.checkbox", "xui.splitLayout", "xui.listView", "xui.tableGrid", "xui.dockPanel", "xui.hyperlink", "xui.tableView", "xui.treeView","xui.tabs","xui.accordion","xui.window"};
    if (!uidFindControl(c, types[0]) && (r = uidRegisterBuiltins(c)))
        return r;
    for (i = 0; i < (int)(sizeof(types) / sizeof(types[0])); ++i) {
        a = (uid_xui_adapter){sizeof(a),
                              types[i],
                              builtin_create,
                              builtin_apply,
                              i <= 1 || i == 6 || i == 9 || i >= 13 ? builtin_child : NULL,
                              (void *)(intptr_t)i,
                              types[i],
                              NULL};
        if ((r = uidXuiRegisterAdapter(c, &a)))
            return r;
    }
#define CONTROL(TYPE, ID, LEGACY, LABEL, PREFIX, WIDTH, HEIGHT, XL_DESC, C_DESC, XL_CREATE, C_CREATE, FIELDS, CHANGE) \
    a = (uid_xui_adapter){sizeof(a), ID, create##TYPE, builtin_apply, NULL, NULL, "", NULL}; \
    if ((r = uidXuiRegisterAdapter(c, &a))) return r;
    UID_SCALAR_CONTROLS(CONTROL)
#undef CONTROL
#define CONTROL(TYPE, ID, LEGACY, NAME, DESC, CREATE, HOST, XL_HOST) \
    a = (uid_xui_adapter){sizeof(a), ID, create##TYPE, apply_scroll, host##TYPE, NULL, ID, NULL}; \
    if ((r = uidXuiRegisterAdapter(c, &a))) return r;
    UID_SCROLL_CONTROLS(CONTROL)
#undef CONTROL
    const uid_xui_adapter displays[]={
        {sizeof(a),"xui.progress",create_progress,builtin_apply,NULL,NULL,"",NULL},
        {sizeof(a),"xui.stepBar",create_step_bar,builtin_apply,NULL,NULL,"",NULL},
        {sizeof(a),"xui.qrCode",create_qr,builtin_apply,NULL,NULL,"",NULL},
        {sizeof(a),"xui.image",create_image,builtin_apply,NULL,NULL,"",NULL},
        {sizeof(a),"xui.canvas",create_canvas,builtin_apply,NULL,NULL,"",NULL},
        {sizeof(a),"xui.chart",create_chart,builtin_apply,NULL,NULL,"",NULL},
        {.size=sizeof(a),.type="xui.toolbar",.create=create_bar,.apply=builtin_apply,
         .user=(void*)(intptr_t)UID_BAR_TOOLBAR,.c_runtime_type="xui.toolbar"},
        {.size=sizeof(a),.type="xui.statusBar",.create=create_bar,.apply=builtin_apply,
         .user=(void*)(intptr_t)UID_BAR_STATUS,.c_runtime_type="xui.statusBar"},
        {.size=sizeof(a),.type="xui.menuBar",.create=create_menubar,.apply=builtin_apply,.c_runtime_type="xui.menuBar"},
        {.size=sizeof(a),.type="xui.menu",.create=create_widget,.apply=builtin_apply,.c_runtime_type="xui.menu"},
        {.size=sizeof(a),.type="xui.popup",.create=create_popup,.apply=builtin_apply,.child_host=popup_child,.c_runtime_type="xui.popup"},
        {.size=sizeof(a),.type="xui.msgTip",.create=create_widget,.apply=builtin_apply,.c_runtime_type="xui.msgTip"},
        {.size=sizeof(a),.type="xui.toast",.create=create_toast_widget,.apply=builtin_apply,.c_runtime_type="xui.toast"},
        {.size=sizeof(a),.type="xui.msgBox",.create=create_widget,.apply=builtin_apply,.c_runtime_type="xui.msgBox"},
        {.size=sizeof(a),.type="xui.fileDialog",.create=create_widget,.apply=builtin_apply,.c_runtime_type="xui.fileDialog"},
        {.size=sizeof(a),.type="xui.datePicker",.create=create_date_picker,.apply=builtin_apply,.c_runtime_type="xui.datePicker"},
        {.size=sizeof(a),.type="xui.radio",.create=create_selection,.apply=builtin_apply,
         .user=(void*)(intptr_t)UID_SELECTION_RADIO,.c_runtime_type="xui.radio"},
        {.size=sizeof(a),.type="xui.toggle",.create=create_selection,.apply=builtin_apply,
         .user=(void*)(intptr_t)UID_SELECTION_TOGGLE,.c_runtime_type="xui.toggle"},
        {.size=sizeof(a),.type="xui.checkCard",.create=create_selection,.apply=builtin_apply,.child_host=selection_host,
         .user=(void*)(intptr_t)UID_SELECTION_CARD,.c_runtime_type="xui.checkCard"},
        {.size=sizeof(a),.type="xui.radioGroup",.create=create_selection,.apply=builtin_apply,.child_host=selection_host,
         .user=(void*)(intptr_t)UID_SELECTION_GROUP,.c_runtime_type="xui.radioGroup"},
        {.size=sizeof(a),.type="xui.comboBox",.create=create_combo,.apply=builtin_apply,.c_runtime_type="xui.comboBox"},
        {.size=sizeof(a),.type="xui.propertyGrid",.create=create_property_grid,.apply=builtin_apply,.c_runtime_type="xui.propertyGrid"},
        {.size=sizeof(a),.type="xui.terminal",.create=create_terminal,.apply=builtin_apply,.c_runtime_type="xui.terminal"},
        {.size=sizeof(a),.type="xui.codeEdit",.create=create_code_edit,.apply=builtin_apply,.c_runtime_type="xui.codeEdit"},
        {.size=sizeof(a),.type="xui.virtualJoystick",.create=create_joystick,.apply=builtin_apply,.c_runtime_type="xui.virtualJoystick"},
        {.size=sizeof(a),.type="xui.inventoryGrid",.create=create_inventory,.apply=builtin_apply,.c_runtime_type="xui.inventoryGrid"},
        {.size=sizeof(a),.type="xui.flowGraph",.create=create_flow_graph,.apply=builtin_apply,.c_runtime_type="xui.flowGraph"},
        {.size=sizeof(a),.type="xui.workflow",.create=create_flow_graph,.apply=builtin_apply,.c_runtime_type="xui.workflow"},
        {.size=sizeof(a),.type="xui.documentView",.create=create_markdown,.apply=builtin_apply,
         .user=(void*)(intptr_t)UID_MARKDOWN_VIEW,.c_runtime_type="xui.documentView"},
        {.size=sizeof(a),.type="xui.documentEditor",.create=create_markdown,.apply=builtin_apply,
         .user=(void*)(intptr_t)UID_MARKDOWN_EDITOR,.c_runtime_type="xui.documentEditor"},
        {.size=sizeof(a),.type="xui.timeLineView",.create=create_timeline,.apply=builtin_apply,.c_runtime_type="xui.timeLineView"},
        {.size=sizeof(a),.type="xui.messageList",.create=create_message,.apply=builtin_apply,.c_runtime_type="xui.messageList"},
        {.size=sizeof(a),.type="xui.cascader",.create=create_cascader,.apply=builtin_apply,.c_runtime_type="xui.cascader"},
        {.size=sizeof(a),.type="xui.colorPicker",.create=create_color_picker,.apply=builtin_apply,.c_runtime_type="xui.colorPicker"},
        {.size=sizeof(a),.type="xui.page",.create=create_navigation,.apply=builtin_apply,
         .user=(void*)(intptr_t)UID_NAV_PAGE,.c_runtime_type="xui.page"},
        {.size=sizeof(a),.type="xui.carousel",.create=create_navigation,.apply=builtin_apply,
         .child_host=builtin_child,.user=(void*)(intptr_t)UID_NAV_CAROUSEL,.c_runtime_type="xui.carousel"},
        {.size=sizeof(a),.type="xui.breadcrumb",.create=create_navigation,.apply=builtin_apply,
         .user=(void*)(intptr_t)UID_NAV_BREADCRUMB,.c_runtime_type="xui.breadcrumb"},
        {.size=sizeof(a),.type="xui.tagInput",.create=create_advanced_input,.apply=builtin_apply,
         .user=(void*)(intptr_t)UID_INPUT_TAGS,.c_runtime_type="xui.tagInput"},
        {.size=sizeof(a),.type="xui.numericInput",.create=create_advanced_input,.apply=builtin_apply,
         .user=(void*)(intptr_t)UID_INPUT_NUMBER,.c_runtime_type="xui.numericInput"},
        {.size=sizeof(a),.type="xui.textEdit",.create=create_advanced_input,.apply=builtin_apply,
         .user=(void*)(intptr_t)UID_INPUT_MULTILINE,.c_runtime_type="xui.textEdit"}
    };
    for (i=0;i<(int)(sizeof(displays)/sizeof(*displays));++i)
        if ((r=uidXuiRegisterAdapter(c,&displays[i]))) return r;
    a = (uid_xui_adapter){sizeof(a), "xui.widget", create_widget, builtin_apply, builtin_child, NULL, "xui.widget", NULL};
    return uidXuiRegisterAdapter(c, &a);
}
static void dispatch_values(uid_instance *i, const char *event, const uid_value *values, int count) {
    if (!i || count < 0 || count > UID_MAX_EVENT_ARGS) return;
    uid_binding binding;
    uid_node_info node;
    uid_preview *p = i->scene;
    if (!p || p->design || !p->host.dispatch ||
        uidGetBinding(p->document, i->id, event, &binding) || uidNodeGet(p->document, i->id, &node))
        return;
    const uid_event_desc *schema = uidFindEvent(p->context,node.type,event);
    if (!schema || uidEventArgumentKind(schema,count)) return;
    for (int arg = 0; arg < count; ++arg)
        if (values[arg].kind != uidEventArgumentKind(schema,arg)) return;
    uid_runtime_event e = {.node=i->id,.name=node.name,.event_id=event,.handler=binding.handler,
        .sender=i->widget,.value_count=count};
    if (count) e.value = values[0];
    for (int arg = 1; arg < count; ++arg) e.additional_values[arg-1] = values[arg];
    p->host.dispatch(&e, p->host.user);
}

static void dispatch(uid_instance *i, const char *event, uid_value value) {
    dispatch_values(i,event,&value,value.kind != 0);
}

static void custom_emit(const char *event, uid_value value, void *u) {
    dispatch(u,event,value);
}
static void click(xui_widget w, void *u) {
    (void)w;
    uid_instance *item=u;
    uid_binding binding;
    if (uidGetBinding(item->scene->document,item->id,"click",&binding)==UID_OK && binding.handler[0])
        dispatch(item,"click",(uid_value){0});
    else {
        const char *message=uid_text(item->scene->document,item->id,"event.onClick","");
        if (*message) puts(message);
    }
}
static void window_closed(xui_widget w, void *u) {
    (void)w;
    dispatch(u,"close",(uid_value){0});
}
static void input(xui_widget w, const char *s, void *u) {
    (void)w;
    dispatch(u, "textChanged", uidString(s));
}
static void picker_date_changed(xui_widget widget,xtime start,xtime end,int mode,void *user)
{
    (void)widget;
    const uid_value values[]={uidNumber((double)start),uidNumber((double)end),uidNumber(mode)};
    dispatch_values(user,"valueChanged",values,3);
}

static void combo_selected(xui_widget widget,int index,int value,void *user)
{
    (void)widget;
    const uid_value values[]={uidNumber(index),uidNumber(value)};
    dispatch_values(user,"selectionChanged",values,2);
}

static void grid_cell_changed(xui_widget widget,int index,const char *id,const char *value,int type,void *user)
{
    (void)widget;
    const uid_value values[]={uidNumber(index),uidString(id),uidString(value),uidNumber(type)};
    dispatch_values(user,"valueChanged",values,4);
}

static void grid_cell_selected(xui_widget widget,int index,const char *id,void *user)
{
    (void)widget;
    const uid_value values[]={uidNumber(index),uidString(id)};
    dispatch_values(user,"selectionChanged",values,2);
}

static void document_activated(xui_widget widget,xui_doc_node_id node,const xstrview *resource,void *user)
{
    (void)widget;
    size_t size=resource && resource->Data ? resource->Size : 0;
    if (size==SIZE_MAX) return;
    char *text=malloc(size+1);
    if (!text) return;
    if (size) memcpy(text,resource->Data,size);
    text[size]=0;
    const uid_value values[]={uidNumber((double)node),uidString(text)};
    dispatch_values(user,"activated",values,2);
    free(text);
}

static void code_document_changed(xui_code_document document,xui_code_range_t range,uint32_t version,void *user)
{
    (void)document;
    const uid_value values[]={uidNumber(range.iStart),uidNumber(range.iEnd),uidNumber(version)};
    dispatch_values(user,"textChanged",values,3);
}

static void terminal_resize(xui_widget widget,int columns,int rows,void *user)
{
    (void)widget;
    const uid_value values[]={uidNumber(columns),uidNumber(rows)};
    dispatch_values(user,"resized",values,2);
}

static void joystick_changed(xui_widget widget,const xui_virtual_joystick_state_t *state,void *user)
{
    (void)widget;
    const uid_value values[]={uidNumber(state->fX),uidNumber(state->fY)};
    dispatch_values(user,"valueChanged",values,2);
}

static void inventory_selected(xui_widget widget,int index,void *user)
{
    (void)widget;
    dispatch(user,"selectionChanged",uidNumber(index));
}

static void inventory_activated(xui_widget widget,int index,int source,void *user)
{
    (void)widget;
    const uid_value values[]={uidNumber(index),uidNumber(source)};
    dispatch_values(user,"activated",values,2);
}

static void terminal_title(xui_widget widget,const char *title,void *user)
{
    (void)widget;
    const uid_value value=uidString(title);
    dispatch_values(user,"titleChanged",&value,1);
}

static void terminal_link(xui_widget widget,const char *url,void *user)
{
    (void)widget;
    const uid_value value=uidString(url);
    dispatch_values(user,"linkClicked",&value,1);
}

static void timeline_playhead(xui_widget widget,int old_frame,int new_frame,void *user)
{
    (void)widget;
    const uid_value values[]={uidNumber(old_frame),uidNumber(new_frame)};
    dispatch_values(user,"currentFrameChanged",values,2);
}

static void timeline_frame_click(xui_widget widget,int layer,int frame,int button,int modifiers,void *user)
{
    (void)widget;
    const uid_value values[]={uidNumber(layer),uidNumber(frame),uidNumber(button),uidNumber(modifiers)};
    dispatch_values(user,"frameClicked",values,4);
}

static void timeline_selection(xui_widget widget,void *user)
{
    (void)widget;
    dispatch_values(user,"selectionChanged",NULL,0);
}

static void message_event(xui_widget widget,const xui_message_list_event_t *event,void *user)
{
    (void)widget;
    const uid_value values[]={uidNumber(event->iEvent),uidNumber(event->iIndex)};
    dispatch_values(user,"messageEvent",values,2);
}

static void cascader_changed(xui_widget widget,int index,const int *path,int depth,void *user)
{
    (void)widget;
    if (depth<0 || depth>XUI_CASCADER_PATH_CAPACITY) return;
    char json[XUI_CASCADER_PATH_CAPACITY*12+3];
    size_t used=1;
    json[0]='[';
    for (int i=0;i<depth;++i) {
        int wrote=snprintf(json+used,sizeof(json)-used,i ? ",%d" : "%d",path[i]);
        if (wrote<0 || (size_t)wrote>=sizeof(json)-used-1) return;
        used+=(size_t)wrote;
    }
    json[used++]=']';
    json[used]=0;
    const uid_value values[]={uidNumber(index),uidArray(json),uidNumber(depth)};
    dispatch_values(user,"selectionChanged",values,3);
}

static void picker_color_changed(xui_widget widget,uint32_t color,void *user)
{
    (void)widget;
    dispatch(user,"colorChanged",uidColor(color));
}

static void page_changed(xui_widget widget,int oldPage,int newPage,void *user)
{
    (void)widget;
    const uid_value values[]={uidNumber(oldPage),uidNumber(newPage)};
    dispatch_values(user,"pageChanged",values,2);
}

static void breadcrumb_clicked(xui_widget widget,int index,int value,void *user)
{
    (void)widget;
    const uid_value values[]={uidNumber(index),uidNumber(value)};
    dispatch_values(user,"itemClicked",values,2);
}

static void tags_changed(xui_widget widget,int count,void *user) {
    (void)widget;
    dispatch(user,"tagsChanged",uidNumber(count));
}

static void checked(xui_widget w, int b, void *u) {
    (void)w;
    dispatch(u, "checkedChanged", uidBool(b));
}
static void radio_group_changed(xui_widget widget,xui_widget option,int index,void *user)
{
    (void)widget;
    (void)option;
    dispatch(user,"selectionChanged",uidNumber(index));
}

static int finish_scene_selection(uid_preview *scene)
{
    const uid_document *doc=scene->document;
    for (int i=0;i<scene->count;++i) {
        uid_instance *item=&scene->items[i];
        const uid_node_i *node=uid_node(doc,item->id);
        if (uidSelectionKind(node->type)!=UID_SELECTION_GROUP) continue;
        if (uidSelectionHasChildren(doc,item->id)) {
            int result=uidSelectionSelectMember(item->widget,(int)uid_num(doc,item->id,"data.selected",0));
            if (result) return result;
        }
        if (uidLayoutHas(doc,item->id,"common.tabIndex")) {
            int rank=(int)uid_num(doc,item->id,"common.tabIndex",0);
            for (xui_widget option=NULL;(option=uidSelectionNextMember(item->widget,option));) {
                int result=xuiWidgetSetTabIndex(option,rank);
                if (result) return result;
            }
        }
    }
    if (scene->design) return UID_OK;
    for (int i=0;i<scene->count;++i) {
        uid_instance *item=&scene->items[i];
        const uid_node_i *node=uid_node(doc,item->id);
        int kind=uidSelectionKind(node->type),result=UID_OK;
        if (kind==UID_SELECTION_RADIO) result=xuiRadioSetChange(item->widget,checked,item);
        else if (kind==UID_SELECTION_TOGGLE) result=xuiToggleSetChange(item->widget,checked,item);
        else if (kind==UID_SELECTION_CARD) result=xuiCheckCardSetChange(item->widget,checked,item);
        else if (kind==UID_SELECTION_GROUP) result=xuiRadioGroupSetChange(item->widget,radio_group_changed,item);
        if (result) return result;
    }
    return UID_OK;
}

static void list_selected(xui_widget w, int index, void *u) {
    (void)w;
    dispatch(u, "selectionChanged", uidNumber(index));
}

static void bar_selected(xui_widget widget, int index, int value, void *user) {
    (void)widget;
    const uid_value arguments[]={uidNumber(index),uidNumber(value)};
    dispatch_values(user,"itemSelected",arguments,2);
}

static void popup_changed(xui_widget widget, int open, void *user) {
    uid_instance *item=user;
    if (open) {
        const uid_document *d=item->scene->document;
        (void)xuiPopupSetScroll(widget,(float)uid_num(d,item->id,"value.scrollX",0),
                               (float)uid_num(d,item->id,"value.scrollY",0));
    }
    dispatch(item,"openChanged",uidBool(open));
}

static void tip_dismissed(xui_msgtip tip, int expired, void *user) {
    (void)tip;
    dispatch(user,"dismissed",uidBool(expired));
}

static void file_dialog_result(xui_file_dialog dialog,int result,const char *path,void *user) {
    (void)dialog;
    const uid_value arguments[]={uidNumber(result),uidString(path ? path : "")};
    dispatch_values(user,"result",arguments,2);
}

static void msgbox_result(xui_msgbox box,int result,void *user) {
    (void)box;
    dispatch(user,"result",uidNumber(result));
}

static void toast_dismissed(xui_toast toast,int id,int reason, void *user) {
    (void)toast;
    uid_value values[]={uidNumber(id),uidNumber(reason)};
    dispatch_values(user,"dismissed",values,2);
}

static void section_selected(xui_widget widget, int index, int id, void *user) {
    (void)widget;
    uid_value values[]={uidNumber(index),uidNumber(id)};
    dispatch_values(user,"sectionChanged",values,2);
}

static float embedded_window_metric(xui_widget widget, const char *name, float fallback) {
    xui_style_property_t property={.iSize=sizeof(property)};
    return xuiWidgetGetResolvedStyleProperty(widget,name,&property)==XUI_OK && property.tValue.iType==XUI_STYLE_VALUE_FLOAT
        ? property.tValue.fFloat : fallback;
}

static int prepare_embedded_window(xui_widget widget, void *user) {
    (void)user;
    /* Native preparation of a maximized window uses the app viewport. The
       designer uses the same chrome and visibility within the authored host. */
    float title, border;
    int result=xuiWindowGetChrome(widget,&title,&border,NULL,NULL);
    if (result) return result;
    title=embedded_window_metric(widget,"window.titlebar.height",title);
    border=embedded_window_metric(widget,"window.border.width",border);
    int title_bar=xuiWindowGetShowTitleBar(widget);
    int leading=(int)floorf(border+0.5f);
    int trailing=-(int)floorf(0.5f-border);
    int top=(int)floorf(border+(title_bar ? title : 0)+0.5f);
    result=xuiWidgetSetPadding(widget,(xui_thickness_t){leading,top,trailing,trailing});
    if (!result) result=xuiWidgetSetVisible(xuiWindowGetClientWidget(widget),!xuiWindowIsCollapsed(widget));
    if (!result) result=xuiWidgetSetVisible(xuiWindowGetCollapseButtonWidget(widget),title_bar && xuiWindowGetShowCollapse(widget));
    if (!result) result=xuiWidgetSetVisible(xuiWindowGetMaximizeButtonWidget(widget),title_bar && xuiWindowGetShowMaximize(widget));
    if (!result) result=xuiWidgetSetVisible(xuiWindowGetCloseButtonWidget(widget),title_bar && xuiWindowGetShowClose(widget));
    return result;
}

static int size_embedded_window(xui_widget widget, xui_rect_t content, void *user) {
    (void)content;
    (void)user;
    xui_rect_t area=xuiWidgetGetContentRect(xuiWidgetGetParent(widget));
    if (area.fW<=0 || area.fH<=0) return XUI_OK;
    int height=area.fH;
    if (xuiWindowIsCollapsed(widget)) {
        xui_thickness_t padding=xuiWidgetGetPadding(widget);
        int chrome=padding.fTop+padding.fBottom+(xuiWindowGetShowTitleBar(widget) ? 0 : 24);
        height=(int)fminf(height,fmaxf(24,chrome));
    }
    xui_rect_t current=xuiWidgetGetRect(widget);
    /* Manual layout adds the content inset to authored coordinates. Accept
       the authored origin during preparation and the arranged origin after it. */
    if (current.fW==area.fW && current.fH==height &&
        ((current.fX==0 && current.fY==0) || (current.fX==area.fX && current.fY==area.fY)))
        return XUI_OK;
    return xuiWidgetSetRect(widget,(xui_rect_t){0,0,area.fW,height});
}

static xui_widget window_origin_client(xui_widget owner,int kind,int index) {
    if (kind==UID_SECTION_ACCORDION) return xuiAccordionGetClientWidget(owner,index);
    if (kind==UID_SECTION_CAROUSEL) return xuiCarouselGetPageWidget(owner,index);
    return xuiTabsGetPageWidget(owner,index);
}

static int layout_window_origin(uid_preview *scene,uid_id window) {
    const uid_document *document=scene->document;
    /* Restart manual placement from authored coordinates before each layout of this branch. */
    for (const uid_node_i *node=uid_node(document,window);node && node->parent;node=uid_node(document,node->parent)) {
        xui_widget widget=uidPreviewNodeWidget(scene,node->id);
        xui_widget parent=xuiWidgetGetParent(widget);
        if (!parent || xuiWidgetGetLayoutType(parent)!=XUI_LAYOUT_MANUAL) continue;
        xui_rect_t rect=xuiWidgetGetRect(widget);
        rect.fX=(int)lround(uid_num(document,node->id,"x",0));
        rect.fY=(int)lround(uid_num(document,node->id,"y",0));
        int result=xuiWidgetSetRect(widget,rect);
        if (result) return result;
    }
    return xuiLayout(scene->xui);
}

static void normalize_dock_window_origin(uid_preview *scene,uid_id window,xui_rect_t *origin) {
    const uid_document *document=scene->document;
    /* A legacy layout pass can add the same client inset more than once. */
    for (const uid_node_i *node=uid_node(document,window);node && node->parent;node=uid_node(document,node->parent)) {
        xui_widget widget=uidPreviewNodeWidget(scene,node->id);
        xui_widget parent=xuiWidgetGetParent(widget);
        if (!parent || xuiWidgetGetLayoutType(parent)!=XUI_LAYOUT_MANUAL) continue;
        xui_rect_t actual=xuiWidgetGetRect(widget),content=xuiWidgetGetContentRect(parent);
        xui_thickness_t margin=xuiWidgetGetMargin(widget);
        origin->fX+=(int)lround(uid_num(document,node->id,"x",0))+content.fX+margin.fLeft-actual.fX;
        origin->fY+=(int)lround(uid_num(document,node->id,"y",0))+content.fY+margin.fTop-actual.fY;
    }
}

static int restore_dock_expansion(xui_widget dock,int index) {
    return index<0 ? xuiDockPanelCollapseAutoHide(dock) : xuiDockPanelExpandAutoHideWindow(dock,index);
}

typedef struct dock_origin_change {
    int changed, state, pane, previous;
    xvalue *layout;
} dock_origin_change;

static int reveal_dock_origin(xui_widget dock,int id,dock_origin_change *change) {
    int index=dock_window_index(dock,id);
    xui_dock_window_info_t info={.iSize=sizeof(info)};
    int result=xuiDockPanelGetWindowInfo(dock,index,&info);
    if (result) return result;
    change->state=info.iState;
    change->pane=info.iPane;
    if (info.iState==XUI_DOCK_PANEL_WINDOW_DOCKED) {
        change->previous=xuiDockPanelGetPaneActiveWindow(dock,info.iPane);
        if (change->previous==index) return XUI_OK;
        change->changed=1;
        return xuiDockPanelSetPaneActiveWindow(dock,info.iPane,index);
    }
    change->previous=xuiDockPanelGetAutoHideExpandedWindow(dock);
    if (info.iState==XUI_DOCK_PANEL_WINDOW_AUTO_HIDE && change->previous!=index) {
        change->changed=1;
        return xuiDockPanelExpandAutoHideWindow(dock,index);
    }
    if (info.iState==XUI_DOCK_PANEL_WINDOW_HIDDEN) {
        result=xuiDockPanelSaveState(dock,&change->layout);
        if (result) return result;
        change->changed=1;
        /* Match the design canvas when revealing a hidden client. */
        if (!info.bDockable) result=xuiDockPanelSetWindowFlags(dock,index,info.bClosable,1);
        if (!result)
            result=xuiDockPanelDockWindow(dock,index,info.iLastRegion,XUI_DOCK_PANEL_SIDE_FILL,0,&info.iPane);
        if (!result) result=xuiDockPanelSetPaneActiveWindow(dock,info.iPane,index);
        if (!result && !info.bDockable)
            result=xuiDockPanelSetWindowFlags(dock,index,info.bClosable,0);
    }
    return result;
}

static int restore_dock_origin(xui_widget dock,dock_origin_change *change) {
    if (change->state==XUI_DOCK_PANEL_WINDOW_DOCKED)
        return xuiDockPanelSetPaneActiveWindow(dock,change->pane,change->previous);
    if (change->layout) {
        int result=xuiDockPanelLoadState(dock,change->layout);
        xuiDockPanelStateFree(change->layout);
        if (result) return result;
    }
    return restore_dock_expansion(dock,change->previous);
}

static int capture_window_origin(uid_preview *scene,const uid_instance *item,xui_rect_t *out) {
    uid_window_host path[UID_MAX_NODES];
    uint64_t changed[UID_MAX_NODES]={0};
    dock_origin_change dock_changes[UID_MAX_NODES]={0};
    xui_widget focus=xuiGetFocusWidget(scene->xui);
    int count,changed_any=0,changed_dock=0,has_dock=0;
    int result=uidWindowHostPath(scene->document,item->id,path,&count);
    /* Reveal the branch temporarily so native containers can arrange its clients. */
    for (int i=count-1;!result && i>=0;--i) {
        const uid_window_host *host=&path[i];
        xui_widget owner=uidPreviewNodeWidget(scene,host->owner);
        if (host->dock_id) {
            has_dock=1;
            result=reveal_dock_origin(owner,host->dock_id,&dock_changes[i]);
            changed_dock|=dock_changes[i].changed;
            changed_any|=dock_changes[i].changed;
            continue;
        }
        for (int slot=host->first;!result && slot<host->limit;++slot) {
            xui_widget page=window_origin_client(owner,host->kind,slot);
            if (!page) { result=UID_INVALID; break; }
            int visible=slot==host->index;
            if (xuiWidgetGetVisible(page)!=visible) {
                changed[i]|=UINT64_C(1)<<slot;
                changed_any=1;
                result=xuiWidgetSetVisible(page,visible);
            }
        }
    }
    if (!result && count) result=layout_window_origin(scene,item->id);
    if (!result) {
        *out=xuiWidgetGetWorldRect(item->widget);
        if (has_dock) normalize_dock_window_origin(scene,item->id,out);
    }
    if (changed_any) {
        for (int i=0;i<count;++i) {
            if (!changed[i] && !dock_changes[i].changed) continue;
            const uid_window_host *host=&path[i];
            xui_widget owner=uidPreviewNodeWidget(scene,host->owner);
            if (dock_changes[i].changed) {
                int restored=restore_dock_origin(owner,&dock_changes[i]);
                if (!result) result=restored;
                continue;
            }
            for (int slot=host->limit-1;slot>=host->first;--slot) {
                if (!(changed[i]&(UINT64_C(1)<<slot))) continue;
                xui_widget page=window_origin_client(owner,host->kind,slot);
                int restored=xuiWidgetSetVisible(page,slot!=host->index);
                if (!result) result=restored;
            }
        }
        if (!result) result=layout_window_origin(scene,item->id);
        if (changed_dock && xuiGetFocusWidget(scene->xui)!=focus) {
            int restored=xuiSetFocusWidget(scene->xui,focus);
            if (!result) result=restored;
        }
    }
    return result;
}

static int finish_scene_windows(uid_preview *scene,int show_hidden) {
    const uid_document *d=scene->document;
    int windows[UID_MAX_NODES], count=0;
    for (int i=0; i<scene->count; ++i) {
        const uid_node_i *node=uid_node(d,scene->items[i].id);
        if (node && !strcmp(node->type,"xui.window")) windows[count++]=i;
    }
    if (!count) return UID_OK;
    if (scene->design) {
        for (int i=0; i<count; ++i) {
            uid_instance *item=&scene->items[windows[i]];
            xui_rect_t authored=xuiWidgetGetRect(item->widget);
            int result=set_window_state(item->widget,d,item->id);
            int maximized=xuiWindowIsMaximized(item->widget);
            if (!result && xuiWindowIsCollapsed(item->widget) && !maximized) {
                authored.fH=xuiWidgetGetRect(item->widget).fH;
                result=xuiWidgetSetRect(item->widget,authored);
            }
            if (!result && maximized)
                result=xuiWidgetSetLayoutPrepareCallback(item->widget,prepare_embedded_window,NULL);
            if (!result && maximized)
                result=xuiWidgetSetLayoutCompleteCallback(item->widget,size_embedded_window,NULL);
            if (!result) result=xuiWidgetSetVisible(item->widget,uid_num(d,item->id,"behavior.open",1)!=0 &&
                (show_hidden || uid_num(d,item->id,"visible",1)!=0));
            if (result) return result;
        }
        return UID_OK;
    }
    int result=xuiLayout(scene->xui);
    if (result) return result;
    xui_rect_t origins[UID_MAX_NODES];
    for (int i=0; i<count; ++i) {
        result=capture_window_origin(scene,&scene->items[windows[i]],&origins[i]);
        if (result) return result;
    }
    for (int i=0; i<count; ++i) {
        uid_instance *item=&scene->items[windows[i]];
        int layer, z;
        result=xuiWidgetGetLayer(item->widget,&layer,&z);
        if (!result) result=xuiOverlayAttach(scene->xui,NULL,item->widget,layer,z);
        if (result) return result;
        item->floating_window=1;
        result=xuiWidgetSetRect(item->widget,origins[i]);
        int open=uid_num(d,item->id,"behavior.open",1)!=0 && uid_num(d,item->id,"visible",1)!=0;
        if (!result && open) result=xuiWindowSetOpen(item->widget,1);
        if (!result) result=set_window_state(item->widget,d,item->id);
        if (!result) result=xuiWidgetSetVisible(item->widget,open);
        if (result) return result;
    }
    return UID_OK;
}
static int apply_text_startup(xui_widget widget,const uid_document *document,uid_id id) {
    int start=(int)uid_num(document,id,"value.selectionStart",0);
    int end=(int)uid_num(document,id,"value.selectionEnd",0);
    int result=xuiTextEditSetSelection(widget,start,end);
    int mode=(int)uid_num(document,id,"find.previewMode",0);
    if (result || !mode) return result;
    xui_find_options_t options=uidTextFindOptions(document,id);
    (void)xuiTextEditGetSelection(widget,&start,&end);
    uidTextFindScope(&options,start,end);
    /* A partially authored search expression can be saved and reopened. */
    xerror *prior=xrtTakeError();
    (void)uidTextFindPreview(widget,&options,mode);
    xrtErrorFree(xrtTakeError());
    xrtSetErrorTake(prior);
    return UID_OK;
}

static int finish_scene_initial_viewports(uid_preview *scene) {
    const uid_document *document=scene->document;
    int arranged=0;
    for (int i=0; i<scene->count; ++i) {
        const uid_instance *item=&scene->items[i];
        const uid_node_i *node=uid_node(document,item->id);
        if (!node) continue;
        int tabs=!strcmp(node->type,"xui.tabs");
        int code=!strcmp(node->type,"xui.codeEdit");
        int text=uidInputKind(node->type)==UID_INPUT_MULTILINE;
        int timeline=!strcmp(node->type,"xui.timeLineView");
        int tableGrid=!strcmp(node->type,"xui.tableGrid");
        int table=tableGrid || !strcmp(node->type,"xui.tableView");
        int message=!strcmp(node->type,"xui.messageList");
        int grid=!strcmp(node->type,"xui.propertyGrid");
        int terminal=!strcmp(node->type,"xui.terminal") && uid_num(document,item->id,"behavior.useScroll",0);
        int (*set_offset)(xui_widget,float,float)=code ? xuiCodeEditSetScroll : text ? xuiTextEditSetScroll :
            timeline ? xuiTimeLineViewSetOffset : table ? xuiTableViewSetOffset : terminal ? uidTerminalSetScrollPosition : NULL;
        int (*set_scroll)(xui_widget,float)=tabs ? xuiTabsSetScroll :
            !strcmp(node->type,"xui.listView") ? xuiListViewSetScroll :
            !strcmp(node->type,"xui.treeView") ? xuiTreeViewSetScroll :
            grid ? xuiPropertyGridSetScroll :
            message ? xuiMessageListSetScroll : NULL;
        if (!set_scroll && !set_offset) continue;
        const char *xKey=timeline || table ? "value.offsetX" : "value.scrollX";
        const char *yKey=timeline || table ? "value.offsetY" : "value.scrollY";
        float x=tabs || set_offset ? (float)uid_num(document,item->id,xKey,0)*scene->zoom : 0;
        float y=tabs ? 0 : (float)uid_num(document,item->id,yKey,0)*scene->zoom;
        if (timeline || table) x=fminf(x,XUI_LAYOUT_UNBOUNDED);
        if (timeline || table || message || grid) y=fminf(y,XUI_LAYOUT_UNBOUNDED);
        int authored=terminal || x>0 || y>0 || ((text || timeline || table || message || grid) && uidLayoutHas(document,item->id,yKey)) ||
            ((text || timeline || table) && uidLayoutHas(document,item->id,xKey));
        if (!text && !authored) continue;
        if (!arranged) {
            /* The editor's canvas cannot arrange the new root until this scene is returned. */
            int result=scene->design || !xuiGetRootWidget(scene->xui)
                ? xuiWidgetArrangeChild(xuiWidgetGetParent(scene->root),scene->root,xuiWidgetGetRect(scene->root))
                : xuiLayout(scene->xui);
            if (result) return result;
            arranged=1;
        }
        int result=text ? apply_text_startup(item->widget,document,item->id) : UID_OK;
        xui_widget widget=tableGrid ? xuiTableGridGetTableView(item->widget) : item->widget;
        if (!result && authored)
            result=set_offset ? set_offset(widget,x,y) : set_scroll(widget,tabs ? x : y);
        if (result) return result;
    }
    return UID_OK;
}
static void scalar_changed(xui_widget w, float value, void *u) {
    (void)w;
    dispatch(u, "valueChanged", uidNumber(value));
}
static void range_changed(xui_widget widget, float start, float end, void *user) {
    (void)widget;
    const uid_value values[] = {uidNumber(start),uidNumber(end)};
    dispatch_values(user,"valueChanged",values,2);
}
static void scroll_changed(xui_widget widget, float x, float y, void *user) {
    (void)widget;
    const uid_value values[] = {uidNumber(x),uidNumber(y)};
    dispatch_values(user,"offsetChanged",values,2);
}
static void divider_changed(xui_widget widget, int divider, void *user) {
    (void)widget;
    dispatch(user,"dividerChanged",uidNumber(divider));
}
int uid_scene_open_pickers(uid_preview *scene)
{
    const uid_document *document=scene->document;
    int arranged=0;
    for (int i=0;i<scene->count;++i) {
        const uid_instance *item=&scene->items[i];
        const uid_node_i *node=uid_node(document,item->id);
        if (!node) continue;
        int color=!strcmp(node->type,"xui.colorPicker");
        int date=!strcmp(node->type,"xui.datePicker");
        int cascader=!strcmp(node->type,"xui.cascader");
        int combo=!strcmp(node->type,"xui.comboBox");
        int inventory=!scene->design && !strcmp(node->type,"xui.inventoryGrid");
        int code=!scene->design && !strcmp(node->type,"xui.codeEdit");
        const char *open=code ? "behavior.findWindow" : inventory ? "behavior.previewSplitOpen" : "behavior.open";
        if ((!color && !date && !cascader && !combo && !inventory && !code) ||
            !uid_num(document,item->id,open,0) ||
            !uid_num(document,item->id,"visible",1) ||
            !xuiWidgetGetEffectiveVisible(item->widget) ||
            !xuiWidgetGetEffectiveEnabled(item->widget)) continue;
        if (!arranged) {
            int result=xuiLayout(scene->xui);
            if (result) return result;
            arranged=1;
        }
        xui_widget widget=item->widget;
        if (code) {
            uid_code_settings settings=uidCodeSettings(document,item->id,scene->zoom);
            int result=xuiCodeEditOpenFindWithOptions(widget,settings.find_window==2,&settings.find);
            if (result) return result;
            continue;
        }
        if (inventory) {
            uid_inventory_settings settings=uidInventorySettings(document,item->id,scene->zoom);
            int result=uidInventoryOpenSplit(widget,&settings);
            if (result) return result;
            continue;
        }
        int result=color ? (scene->design ? uidColorPickerOpenPreview(widget) : xuiColorPickerOpen(widget)) :
            date ? (scene->design ? uidDatePickerOpenPreview(widget) : xuiDatePickerOpen(widget)) :
            cascader ? (scene->design ? uidCascaderOpenPreview(widget) : xuiCascaderOpen(widget)) :
            (scene->design ? uidComboOpenPreview(widget) : xuiComboBoxOpen(widget));
        if (result) return result;
    }
    return UID_OK;
}

static const uid_instance *preview_instance(const uid_preview *p, uid_id id) {
    for (int i = 0; p && i < p->count; ++i)
        if (p->items[i].id == id)
            return &p->items[i];
    return NULL;
}

xui_widget uidPreviewNodeWidget(const uid_preview *p, uid_id id) {
    const uid_instance *item=preview_instance(p,id);
    if (!item) return NULL;
    return !p->design && item->menu ? item->menu : item->widget;
}
xui_widget uidPreviewRoot(const uid_preview *p) {
    return p ? p->root : NULL;
}
uid_layout_hosts uidXuiLayoutHosts(xui_widget widget,const char *type)
{
    if (!widget) return (uid_layout_hosts){0};
    if (!strcmp(type,"xui.splitLayout"))
        return (uid_layout_hosts){widget,NULL,xuiSplitLayoutGetPaneWidget,xuiSplitLayoutGetPaneCount(widget)};
    if (!strcmp(type,"xui.dockPanel"))
        return (uid_layout_hosts){widget,NULL,xuiDockPanelGetWindowClient,xuiDockPanelGetWindowCount(widget)};
    if (!strcmp(type,"xui.tabs"))
        return (uid_layout_hosts){widget,NULL,xuiTabsGetPageWidget,xuiTabsGetItemCount(widget)};
    if (!strcmp(type,"xui.accordion"))
        return (uid_layout_hosts){widget,NULL,xuiAccordionGetClientWidget,xuiAccordionGetSectionCount(widget)};
    if (!strcmp(type,"xui.carousel"))
        return (uid_layout_hosts){widget,NULL,xuiCarouselGetPageWidget,xuiCarouselGetPageCount(widget)};

    xui_widget content=widget;
    if (!strcmp(type,"xui.panel")) content=xuiPanelGetClientWidget(widget);
    else if (!strcmp(type,"xui.window")) content=xuiWindowGetClientWidget(widget);
    else if (!strcmp(type,"xui.popup")) content=xuiPopupGetContentWidget(widget);
    else if (!strcmp(type,"xui.scrollFrame")) content=xuiScrollFrameGetViewportWidget(widget);
    else if (!strcmp(type,"xui.scrollView")) content=xuiScrollViewGetContentWidget(widget);
    return (uid_layout_hosts){.content=content,.count=1};
}

xui_widget uidXuiLayoutHostAt(const uid_layout_hosts *hosts,int index)
{
    return hosts->child_at ? hosts->child_at(hosts->owner,index) : hosts->content;
}

static int apply_scene_layout(const uid_instance *item,const uid_document *d,const uid_node_info *node,float zoom)
{
    uid_layout_settings settings;
    int result=uidLayoutLoad(d,node->id,&settings);
    if (result) {
        uidLayoutClear(&settings);
        return result;
    }
    xui_widget placement=item->popup_anchor ? item->popup_anchor : item->widget;
    result=uidLayoutApply(placement,&settings,zoom,UID_LAYOUT_PLACE);
    if (!result && (settings.content || settings.table)) {
        uid_layout_hosts hosts=uidXuiLayoutHosts(item->widget,node->type);
        for (int i=0;i<hosts.count && !result;++i)
            result=uidLayoutApply(uidXuiLayoutHostAt(&hosts,i),&settings,zoom,UID_LAYOUT_CONTENT);
    }
    uidLayoutClear(&settings);
    return result;
}

xui_font uidXuiResolveAuthoredFont(xui_context context,const uid_document *doc,uid_id id,float zoom,
                                 const uid_runtime_host *host,xui_font fallback,xui_font *owned)
{
    *owned=NULL;
    const char *asset=uid_text(doc,id,"font.path","");
    if (!*asset) {
        const char *name=uid_text(doc,id,"font.name","");
        xui_font found=*name ? xuiFindFont(context,name) : NULL;
        return found ? found : fallback;
    }
    xui_proxy_t proxy={0};
    if (xuiGetProxy(context,&proxy)!=XUI_OK || !proxy.fontLoadFile || !proxy.fontDestroy) return fallback;
    char *path=host && host->asset_path ? host->asset_path(asset,host->user) : uid_dup(asset);
    if (path) {
        xerror *prior=xrtTakeError();
        int result=proxy.fontLoadFile(&proxy,owned,path,(float)(uid_num(doc,id,"font.size",13)*zoom),
                                      uidCommonFontFormat(doc,id));
        free(path);
        if (result && *owned) { proxy.fontDestroy(&proxy,*owned); *owned=NULL; }
        xrtErrorFree(xrtTakeError());
        xrtSetErrorTake(prior);
    }
    return *owned ? *owned : fallback;
}

static void release_authored_font(xui_context context,xui_font font)
{
    xui_proxy_t proxy={0};
    if (font && xuiGetProxy(context,&proxy)==XUI_OK && proxy.fontDestroy) proxy.fontDestroy(&proxy,font);
}

static xui_widget common_widget(const uid_instance *item)
{
    if (item->msgtip) return xuiMsgTipGetWidget(item->msgtip);
    if (item->msgbox) return xuiMsgBoxGetWindowWidget(item->msgbox);
    if (item->file_dialog) return xuiFileDialogGetWindowWidget(item->file_dialog);
    return item->menu ? item->menu : item->widget;
}

xui_widget uid_scene_common_widget(const uid_preview *scene,uid_id id)
{
    for (int i=0;scene && i<scene->count;++i)
        if (scene->items[i].id==id) return common_widget(&scene->items[i]);
    return NULL;
}

xui_msgbox uid_scene_msgbox(const uid_preview *scene,uid_id id)
{
    for (int i=0;scene && i<scene->count;++i)
        if (scene->items[i].id==id) return scene->items[i].msgbox;
    return NULL;
}

int uid_scene_create(uid_context *c, const uid_document *d, xui_context xui, xui_widget parent,
                     xui_font font, const uid_runtime_host *host, int mode, float zoom,
                     uid_preview **out) {
    const int design=(mode&UID_SCENE_DESIGN)!=0;
    const int show_hidden=(mode&UID_SCENE_SHOW_HIDDEN)!=0;
    const int enable_disabled=(mode&UID_SCENE_ENABLE_DISABLED)!=0;
    uid_preview *p;
    uid_node_info n, pn;
    const uid_xui_adapter *a, *pa;
    uid_instance *item;
    xui_widget target, w;
    xui_font f;
    unsigned char done[UID_MAX_NODES] = {0};
    int i, pass, progress, r;
    if (!c || !d || d->context != c || !xui || !parent || !out || !d->count ||
        (host && host->size != sizeof(*host)))
        return UID_INVALID;
    *out = NULL;
    p = calloc(1, sizeof(*p));
    if (!p)
        return UID_ERROR;
    p->context = c;
    p->document = d;
    p->xui = xui;
    p->font = font;
    p->design = design;
    p->zoom = zoom;
    if (host)
        p->host = *host;
    for (pass = 0; pass < d->count; ++pass) {
        progress = 0;
        for (i = 0; i < d->count; ++i) {
            if (done[i])
                continue;
            uidNodeAt(d, i, &n);
            target = parent;
            if (n.parent) {
                target = uidPreviewNodeWidget(p, n.parent);
                if (!target)
                    continue;
                uidNodeGet(d, n.parent, &pn);
                pa = uid_adapter(c, pn.type);
                if ((!pa || !pa->child_host) && !design) {
                    r = uid_fail(c, UID_UNSUPPORTED,
                                 "Container has no registered child-slot adapter");
                    goto fail;
                }
                if (pa && pa->child_host)
                    target = pa->child_host(target, n.slot, pa->user);
                if (!target) {
                    r = uid_fail(c, UID_UNSUPPORTED, "Unknown container slot");
                    goto fail;
                }
            }
            w = NULL;
            a = uid_adapter(c, n.type);
            f = host && host->font
                    ? host->font((float)(uid_num(d, n.id, "fontSize", 18) * zoom), host->user)
                    : font;
            if (!f)
                f = font;
            xui_font owned=NULL,designed_font=NULL;
            if (uidCommonFontAuthored(d,n.id)) {
                f=uidXuiResolveAuthoredFont(xui,d,n.id,p->zoom,&p->host,f,&owned);
                designed_font=f;
            }
            if (!a) {
                if (!design) {
                    r = uid_fail(c, UID_UNSUPPORTED,
                                 "Preview needs a registered adapter for every control");
                    goto fail;
                }
                xui_label_desc_t desc = {0};
                desc.iSize = sizeof(desc);
                desc.pFont = f;
                desc.sText = "[Missing control extension]";
                desc.iTextColor = 0xBB3333FFu;
                r = xuiLabelCreate(xui, &w, &desc);
                if (!r)
                    r = builtin_apply(w, d, n.id, zoom, NULL);
            } else {
                r = a->create(xui, f, d, n.id, &w, a->user);
                if (!r)
                    r = a->apply(w, d, n.id, zoom, a->user);
            }
            if (r) {
                if (w)
                    xuiWidgetDestroy(w);
                release_authored_font(xui,owned);
                goto fail;
            }
            int groupChild=n.parent && uidSelectionKind(pn.type)==UID_SELECTION_GROUP;
            int selectionKind=uidSelectionKind(n.type);
            if (groupChild) {
                r=xuiWidgetSetSizeMode(w,XUI_SIZE_FIXED,XUI_SIZE_FIXED);
                if (!r) r=xuiWidgetSetPreferredSize(w,(xui_vec2_t){(float)uid_num(d,n.id,"width",160)*zoom,
                    (float)uid_num(d,n.id,"height",36)*zoom});
            }
            if (!r) {
                if (groupChild && selectionKind==UID_SELECTION_RADIO) r=xuiRadioGroupAddRadio(target,w);
                else if (groupChild && selectionKind==UID_SELECTION_CARD) r=xuiRadioGroupAddCheckCard(target,w);
                else {
                    /* A parent may occur after a child in imported or reparented form data. */
                    xui_widget following=NULL;
                    for (int j=i+1;pass>0 && j<d->count;++j) {
                        if (!done[j] || d->nodes[j].parent!=n.parent) continue;
                        const uid_instance *sibling=preview_instance(p,d->nodes[j].id);
                        if (!sibling) continue;
                        xui_widget child=sibling->popup_anchor ? sibling->popup_anchor : sibling->widget;
                        if (xuiWidgetGetParent(child)==target) { following=child; break; }
                    }
                    r=following ? xuiWidgetInsertBefore(target,w,following) : xuiWidgetAddChild(target,w);
                }
            }
            if (r) {
                xuiWidgetDestroy(w);
                release_authored_font(xui,owned);
                goto fail;
            }
            item = &p->items[p->count++];
            *item = (uid_instance){.scene=p,.id=n.id,.widget=w,.designed_font=designed_font,.owned_font=owned};
            if (!n.parent)
                p->root = w;
            if (selectionKind) {
                r=uidSelectionApply(w,d,n.id,selectionKind,zoom);
                if (!r) r=load_selection_artwork(item,d,selectionKind,zoom,f);
                if (r) goto fail;
            }
            int popup=!strcmp(n.type,"xui.popup");
            if (!popup || design) {
                r=apply_scene_layout(item,d,&n,zoom);
                if (r) goto fail;
            }
            if (design && !strcmp(n.type,"xui.dockPanel")) {
                r=dock_preview_style(w,d,n.id);
                if (r) goto fail;
            }
            if (!strcmp(n.type,"xui.listView")) {
                if (design) r=list_preview_style(w,d,n.id,zoom);
                if (r) goto fail;
            }
            int window=!strcmp(n.type,"xui.window");
            if (window) {
                r=xuiWidgetSetVisible(w,1);
                if (!r) r=load_window_icon(item,d);
                if (!r && design) r=window_preview_style(w,d,n.id,zoom);
                if (r) goto fail;
            }
            int panel=!strcmp(n.type,"xui.panel");
            int label=!strcmp(n.type,"xui.label");
            if (panel) {
                r=uidPanelApply(w,d,n.id,zoom);
                if (!r) r=load_display_artwork(item,d,UID_ARTWORK_PANEL_ICON,zoom);
                if (r) goto fail;
            } else if (label) {
                r=uidLabelApply(w,d,n.id,zoom);
                if (r) goto fail;
            } else if (!strcmp(n.type,"xui.button")) {
                r=load_button_artwork(item,d,zoom);
                if (r) goto fail;
            } else if (!strcmp(n.type,"xui.progress")) {
                r=load_display_artwork(item,d,UID_ARTWORK_TRACK,zoom);
                if (!r) r=load_display_artwork(item,d,UID_ARTWORK_FILL,zoom);
                if (r) goto fail;
            } else if (!strcmp(n.type,"xui.stepBar")) {
                r=xuiStepBarSetMetrics(w,(float)uid_num(d,n.id,"metrics.barHeight",4)*zoom,
                    (float)uid_num(d,n.id,"metrics.dotRadius",8)*zoom,(float)uid_num(d,n.id,"metrics.lineWidth",2)*zoom);
                if (r) goto fail;
            } else if (!strcmp(n.type,"xui.qrCode")) {
                r=xuiQrCodeSetPadding(w,(float)uid_num(d,n.id,"metrics.padding",8)*zoom);
                if (!r) r=load_display_artwork(item,d,UID_ARTWORK_ICON,zoom);
                if (r) goto fail;
            } else if (!strcmp(n.type,"xui.image")) {
                r=load_display_artwork(item,d,UID_ARTWORK_IMAGE,zoom);
                if (r) goto fail;
            } else if (!strcmp(n.type,"xui.canvas")) {
                r=load_canvas(item,d,zoom,f);
                if (r) goto fail;
            } else if (!strcmp(n.type,"xui.chart")) {
                r=load_chart(w,d,n.id,zoom,!design);
                if (r) goto fail;
            } else if (uidBarKind(n.type)) {
                r=load_bar(item,d,n.id,uidBarKind(n.type),zoom,design);
                if (r) goto fail;
            } else if (uidMenuKind(n.type)) {
                r=load_menu(item,d,uidMenuKind(n.type),f,zoom,design);
                if (r) goto fail;
            } else if (popup) {
                r=load_popup(item,d,target,f,zoom,design);
                if (r) goto fail;
                if (!design) {
                    r=apply_scene_layout(item,d,&n,zoom);
                    if (!r) r=xuiPopupSetChange(w,popup_changed,item);
                    if (r) goto fail;
                }
            } else if (!strcmp(n.type,"xui.msgTip")) {
                r=load_msgtip(item,d,f,zoom,design);
                if (!r && !design) r=xuiMsgTipSetClose(item->msgtip,tip_dismissed,item);
                if (r) goto fail;
            } else if (!strcmp(n.type,"xui.fileDialog")) {
                r=load_file_dialog(item,d,f,design);
                if (!r && !design) r=xuiFileDialogSetResult(item->file_dialog,file_dialog_result,item);
                if (r) goto fail;
            } else if (!strcmp(n.type,"xui.msgBox")) {
                r=load_msgbox(item,d,f,zoom,design);
                if (!r && !design) r=xuiMsgBoxSetResult(item->msgbox,msgbox_result,item);
                if (r) goto fail;
            } else if (!strcmp(n.type,"xui.toast")) {
                r=load_toast(item,d,f,design);
                if (!r && !design) r=xuiToastSetClose(item->toast,toast_dismissed,item);
                if (r) goto fail;
            }
            int section_kind=uidSectionKind(n.type);
            if (section_kind && section_kind!=UID_SECTION_CAROUSEL && design) {
                r=section_preview_style(w,d,n.id,section_kind,zoom);
                if (r!=UID_OK) goto fail;
            }
            if (!strcmp(n.type,"xui.tabs")) {
                r=load_tab_icons(item,d);
                float offset=(float)uid_num(d,n.id,"value.scrollX",0)*zoom;
                if (r==UID_OK && offset<=0) r=xuiTabsSetScroll(w,offset);
                if (r!=UID_OK) goto fail;
            }
            if (!strcmp(n.type,"xui.accordion")) {
                float padding=(float)uid_num(d,n.id,"metrics.contentPadding",8)*zoom;
                for (int j=0; j<xuiAccordionGetSectionCount(w); ++j) {
                    xui_widget client=xuiAccordionGetClientWidget(w,j);
                    int id=(int)(intptr_t)xuiWidgetGetUserData(client);
                    float height=(float)uidSectionContentHeight(d,n.id,id)*zoom;
                    r=xuiWidgetSetMinSize(client,(xui_vec2_t){0,fmaxf(design ? 42*zoom : 0,height)+2*padding});
                    if (r!=XUI_OK) goto fail;
                }
            }
            if (!strcmp(n.type,"xui.widget")) {
                xui_cache_policy_t policy = {.iSize=sizeof(policy),.iPolicy=XUI_CACHE_POLICY_SELF,
                    .iFlags=XUI_CACHE_CLEAR_ON_UPDATE};
                r = xuiWidgetSetCachePolicy(w,&policy);
                if (r == XUI_OK) r = xuiWidgetSetCacheRenderCallback(w,widget_paint,item);
                if (r != XUI_OK) goto fail;
            }
            int colorPicker=!strcmp(n.type,"xui.colorPicker"), datePicker=!strcmp(n.type,"xui.datePicker");
            int cascader=!strcmp(n.type,"xui.cascader");
            int combo=!strcmp(n.type,"xui.comboBox");
            int message=!strcmp(n.type,"xui.messageList");
            int timeline=!strcmp(n.type,"xui.timeLineView");
            int propertyGrid=!strcmp(n.type,"xui.propertyGrid");
            int terminal=!strcmp(n.type,"xui.terminal");
            int codeEdit=!strcmp(n.type,"xui.codeEdit");
            int joystick=!strcmp(n.type,"xui.virtualJoystick");
            int inventory=!strcmp(n.type,"xui.inventoryGrid");
            int markdown=uidMarkdownKind(n.type);
            if (joystick) {
                r=uidJoystickConfigure(w,d,n.id,zoom);
                if (!r) r=load_joystick_artwork(item,d);
                if (r) goto fail;
            }
            if (inventory) {
                r=load_inventory(item,d,zoom);
                if (r) goto fail;
            }
            if (!strcmp(n.type,"xui.flowGraph") || uidGraphIsWorkflow(n.type)) {
                r=uidGraphUpdateWidget(d,n.id,NULL,w,zoom);
                if (r) goto fail;
            }
            if (codeEdit && zoom!=1) {
                uid_code_settings settings=uidCodeSettings(d,n.id,zoom);
                uid_code_rows margins={0};
                r=uidCodeReadPart(d,n.id,UID_CODE_MARGINS,&margins);
                if (!r) r=uidCodeApplyRows(w,UID_CODE_MARGINS,&margins,&settings,zoom);
                uidCodeRowsClear(&margins,UID_CODE_MARGINS);
                if (r) goto fail;
            }
            if (markdown && zoom!=1) {
                double scale=uidMarkdownGet(d,n.id,markdown).zoom*zoom;
                r=xuiDocumentViewSetZoom(w,(float)fmin(UID_MARKDOWN_ZOOM_MAX,fmax(UID_MARKDOWN_ZOOM_MIN,scale)));
                if (r) goto fail;
            }
            if (terminal) {
                uid_terminal_style style=uidTerminalStyle(d,n.id,zoom);
                uid_terminal_edit data;
                style.useScroll=0;
                r=uidTerminalLoad(d,n.id,&data);
                if (!r) r=uidTerminalApply(w,&style,&data);
                if (r) goto fail;
            }
            if (propertyGrid) {
                r=load_property_grid(item,d,zoom);
                if (r) goto fail;
            }
            if (timeline) {
                r=load_timeline(item,d,zoom);
                if (r) goto fail;
            }
            if (message) {
                r=load_messages(item,d,zoom,design);
                if (r) goto fail;
            }
            if (combo) {
                r=uidComboStyle(w,d,n.id,zoom,design);
                if (!r) r=uidComboApply(w,d,n.id);
                if (r) goto fail;
            }
            if (cascader) {
                r=uidCascaderStyle(w,d,n.id,zoom,design);
                if (!r) r=uidCascaderApply(w,d,n.id);
                if (r) goto fail;
            }
            if (datePicker) {
                r=uidDatePickerStyle(w,d,n.id,zoom,design);
                if (r) goto fail;
            }
            if (colorPicker) {
                r=uidColorPickerStyle(w,d,n.id,zoom,design);
                if (r) goto fail;
            }
            int navigationKind=uidNavigationKind(n.type);
            if (navigationKind) {
                r=uidNavigationStyle(w,d,n.id,navigationKind,zoom,design);
                if (!r && navigationKind==UID_NAV_BREADCRUMB)
                    r=load_display_artwork(item,d,UID_ARTWORK_BREADCRUMB,zoom);
                if (r) goto fail;
            }
            int inputKind=uidInputKind(n.type);
            if (inputKind) {
                r=uidInputStyle(w,d,n.id,inputKind,zoom,design);
                if (!r && inputKind==UID_INPUT_SINGLE) r=load_input_decorations(item,d,zoom);
                if (r) goto fail;
            }
            int grid = !strcmp(n.type,"xui.tableGrid");
            if (grid || !strcmp(n.type,"xui.tableView")) {
                r = preview_table_init(item,d,grid,design);
                if (r == UID_OK) r = apply_table_style(w,d,n.id,grid,zoom);
                if (r != UID_OK) goto fail;
            }
            xui_widget styled=common_widget(item);
            if (designed_font) {
                r=uidCommonSetFont(styled,n.type,designed_font);
                if (r) goto fail;
            }
            xui_style_property_t previewStyles[
                UID_PANEL_INLINE_LIMIT > UID_LABEL_INLINE_LIMIT ? UID_PANEL_INLINE_LIMIT : UID_LABEL_INLINE_LIMIT];
            int previewCount=0;
            if (panel) previewCount=uidPanelInlineStyles(d,n.id,zoom,previewStyles);
            else if (label && design) previewCount=uidLabelPreviewStyles(d,n.id,zoom,previewStyles);
            r=item->toast ? UID_OK : uidCommonApply(styled,d,n.id,zoom,design,previewStyles,previewCount);
            if (!r && panel) r=uidPanelTitlePreview(w,d,n.id);
            if (r) goto fail;
            if (design) {
                r=xuiWidgetSetHitTestVisible(w,0);
                if (!r && !enable_disabled && uid_num(d,n.id,"enabled",1)==0)
                    r=xuiWidgetSetEnabled(w,0);
                if (!r && !show_hidden && uid_num(d,n.id,"visible",1)==0)
                    r=xuiWidgetSetVisible(w,0);
                if (r) goto fail;
            } else {
                if (!window && !item->popup_anchor) xuiWidgetSetVisible(w, (int)uid_num(d, n.id, "visible", 1));
                xuiWidgetSetEnabled(w, (int)uid_num(d, n.id, "enabled", 1));
                if (a && a->bind_events) {
                    r = a->bind_events(w, custom_emit, item, a->user);
                    if (r)
                        goto fail;
                } else if (a) {
                    const char *runtime =
                        a->c_runtime_type && *a->c_runtime_type ? a->c_runtime_type : n.type;
                    if (!strcmp(runtime, "xui.button"))
                        xuiButtonSetClick(w, click, item);
                    else if (!strcmp(runtime, "xui.hyperlink"))
                        xuiHyperlinkSetClick(w, click, item);
                    else if (!strcmp(runtime, "xui.input"))
                        xuiInputSetChange(w, input, item);
                    else if (combo) {
                        xuiComboBoxSetSelect(w,combo_selected,item);
                        xuiComboBoxSetTextChange(w,input,item);
                    } else if (propertyGrid) {
                        r=xuiPropertyGridSetSelect(w,grid_cell_selected,item);
                        if (!r) r=xuiPropertyGridSetChange(w,grid_cell_changed,item);
                        if (r) goto fail;
                    } else if (markdown) {
                        r=xuiDocumentViewSetActivateOwned(w,document_activated,item,NULL);
                        if (r) goto fail;
                    } else if (codeEdit) {
                        r=xuiCodeDocumentSetChangeCallback(xuiCodeEditGetDocument(w),code_document_changed,item);
                        if (r) goto fail;
                    } else if (joystick) {
                        r=xuiVirtualJoystickSetChange(w,joystick_changed,item);
                        if (r) goto fail;
                    } else if (inventory) {
                        r=xuiInventoryGridSetSelectCallback(w,inventory_selected,item);
                        if (!r) r=xuiInventoryGridSetActivateCallback(w,inventory_activated,item);
                        if (r) goto fail;
                    } else if (terminal) {
                        r=xuiTerminalSetResizeCallback(w,terminal_resize,item);
                        if (!r) r=xuiTerminalSetTitleCallback(w,terminal_title,item);
                        if (!r) r=xuiTerminalSetLinkCallback(w,terminal_link,item);
                        if (r) goto fail;
                    } else if (timeline) {
                        r=xuiTimeLineViewSetCurrentFrameCallbacks(w,NULL,timeline_playhead,item);
                        if (!r) r=xuiTimeLineViewSetFrameClick(w,timeline_frame_click,NULL,item);
                        if (!r) r=xuiTimeLineViewSetSelectionChange(w,timeline_selection,item);
                        if (r) goto fail;
                    } else if (message) {
                        r=xuiMessageListSetEvent(w,message_event,item);
                        if (r) goto fail;
                    } else if (cascader)
                        xuiCascaderSetChange(w,cascader_changed,item);
                    else if (datePicker)
                        xuiDatePickerSetChange(w,picker_date_changed,item);
                    else if (colorPicker)
                        xuiColorPickerSetChange(w,picker_color_changed,item);
                    else if (navigationKind==UID_NAV_PAGE)
                        xuiPageSetChange(w,page_changed,item);
                    else if (navigationKind==UID_NAV_CAROUSEL)
                        xuiCarouselSetChange(w,page_changed,item);
                    else if (navigationKind==UID_NAV_BREADCRUMB)
                        xuiBreadcrumbSetClick(w,breadcrumb_clicked,item);
                    else if (inputKind==UID_INPUT_TAGS)
                        xuiTagInputSetChange(w,tags_changed,item);
                    else if (inputKind==UID_INPUT_NUMBER)
                        xuiNumericInputSetChange(w,scalar_changed,item);
                    else if (inputKind==UID_INPUT_MULTILINE)
                        xuiTextEditSetChange(w,input,item);
                    else if (!strcmp(runtime, "xui.checkbox"))
                        xuiCheckBoxSetChange(w, checked, item);
                    else if (!strcmp(runtime, "xui.listView"))
                        xuiListViewSetSelect(w, list_selected, item);
                    else if (!strcmp(runtime,"xui.toolbar"))
                        xuiToolbarSetSelect(w,bar_selected,item);
                    else if (!strcmp(runtime,"xui.statusBar"))
                        xuiStatusBarSetSelect(w,bar_selected,item);
                    else if (!strcmp(runtime,"xui.menuBar"))
                        xuiMenuBarSetSelect(w,bar_selected,item);
                    else if (!strcmp(runtime,"xui.menu"))
                        xuiMenuSetSelect(item->menu,bar_selected,item);
                    else if (!strcmp(runtime, "xui.treeView"))
                        xuiTreeViewSetSelect(w, list_selected, item);
                    else if (!strcmp(runtime,"xui.tabs"))
                        xuiTabsSetSelect(w,list_selected,item);
                    else if (!strcmp(runtime,"xui.accordion"))
                        xuiAccordionSetSelect(w,section_selected,item);
                    else if (window)
                        xuiWindowSetClose(w,window_closed,item);
                    else if (!strcmp(runtime, "xui.slider"))
                        xuiSliderSetChange(w, scalar_changed, item);
                    else if (!strcmp(runtime, "xui.scrollBar"))
                        xuiScrollBarSetChange(w, scalar_changed, item);
                    else if (!strcmp(runtime,"xui.rangeSlider"))
                        xuiRangeSliderSetChange(w,range_changed,item);
                    else if (!strcmp(runtime,"xui.scrollFrame"))
                        xuiScrollFrameSetChange(w,scroll_changed,item);
                    else if (!strcmp(runtime,"xui.scrollView"))
                        xuiScrollViewSetChange(w,scroll_changed,item);
                    else if (!strcmp(runtime,"xui.splitLayout"))
                        xuiSplitLayoutSetChange(w,divider_changed,item);
                }
            }
            done[i] = 1;
            ++progress;
        }
        if (p->count == d->count) {
            r=finish_scene_selection(p);
            if (!r) r=finish_scene_windows(p,show_hidden);
            if (!r) r=finish_scene_initial_viewports(p);
            if (!r && !design) r=uid_scene_open_pickers(p);
            if (r!=UID_OK) goto fail;
            *out = p;
            return UID_OK;
        }
        if (!progress)
            break;
    }
    r = UID_INVALID;
fail:
    uid_scene_destroy(p);
    return r;
}
void uid_scene_destroy(uid_preview *p) {
    if (!p)
        return;
    for (int i=p->count-1; i>=0; --i) {
        if (p->items[i].msgtip) xuiMsgTipDestroy(p->items[i].msgtip);
        if (p->items[i].file_dialog) xuiFileDialogDestroy(p->items[i].file_dialog);
        if (p->items[i].file_data) {
            if (p->design) (void)xuiWidgetSetCacheRenderCallback(p->items[i].widget,NULL,NULL);
            uidFileDataClear(p->items[i].file_data);
            free(p->items[i].file_data);
        }
        if (p->items[i].msgbox) {
            if (p->design) {
                (void)xuiWidgetSetCacheRenderCallback(p->items[i].widget,NULL,NULL);
                (void)xuiWidgetSetLayoutChildrenCallback(p->items[i].widget,NULL,NULL);
            }
            xuiMsgBoxDestroy(p->items[i].msgbox);
        }
        if (p->items[i].toast) xuiToastDestroy(p->items[i].toast);
        if (p->items[i].floating_window || p->items[i].popup_anchor) xuiWidgetDestroy(p->items[i].widget);
    }
    if (p->root)
        xuiWidgetDestroy(p->root);
    xui_proxy_t proxy={0};
    (void)xuiGetProxy(p->xui,&proxy);
    for (int i = 0; i < p->count; ++i) {
        if (p->items[i].owned_font && proxy.fontDestroy) proxy.fontDestroy(&proxy,p->items[i].owned_font);
        for (int j=0;j<2;++j)
            if (p->items[i].artwork[j]) proxy.surfaceDestroy(&proxy,p->items[i].artwork[j]);
        if (p->items[i].extra_artwork) {
            for (int j=0;j<p->items[i].extra_artwork_count;++j)
                if (p->items[i].extra_artwork[j]) proxy.surfaceDestroy(&proxy,p->items[i].extra_artwork[j]);
            free(p->items[i].extra_artwork);
        }
        xui_surface *icons=p->items[i].tab_icons;
        if (icons) {
            for (int j=0; j<UID_MAX_TABS_PAGES; ++j)
                if (icons[j]) proxy.surfaceDestroy(&proxy,icons[j]);
            free(icons);
        }
        uidBarReleaseIcons(p->xui,p->items[i].toolbar_icons);
        free(p->items[i].toolbar_icons);
        if (p->items[i].menu_popups) uidMenuPopupsClear(p->items[i].menu_popups);
        free(p->items[i].menu_popups);
        if (p->items[i].toast_queue) uidToastQueueClear(p->items[i].toast_queue);
        free(p->items[i].toast_queue);
        uid_table_preview *table = p->items[i].table;
        if (!table) continue;
        uidTableRowsClear(&table->rows);
        uidTableStylesClear(&table->cell_styles);
        if (table->editors) uidTableEditorRulesClear(table->editors);
        free(table->editors);
        free(table);
    }
    free(p);
}
int uidPreviewCreate(uid_context *c, const uid_snapshot *s, xui_context xui, xui_widget parent,
                     xui_font font, const uid_runtime_host *host, uid_preview **out) {
    uid_snapshot *copy;
    int r;
    if (!s || !out || s->data.context != c)
        return UID_INVALID;
    *out = NULL;
    r = uidSnapshotCreate(&s->data, &copy);
    if (r)
        return r;
    r = uid_scene_create(c, &copy->data, xui, parent, font, host, 0, 1, out);
    if (r) {
        uidSnapshotDestroy(copy);
        return r;
    }
    (*out)->snapshot = copy;
    ++c->views;
    return UID_OK;
}
void uidPreviewDestroy(uid_preview *p) {
    uid_snapshot *s;
    uid_context *c;
    if (!p)
        return;
    s = p->snapshot;
    c = p->context;
    uid_scene_destroy(p);
    if (s) {
        uidSnapshotDestroy(s);
        --c->views;
    }
}
