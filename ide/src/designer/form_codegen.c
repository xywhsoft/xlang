#include "designer/form_codegen.h"
#include "designer/form_events.h"
#include "designer/form_types.h"
#include "designer/uid/uid_scalar_controls.h"
#include "designer/uid/uid_hyperlink_fields.h"
#include "designer/uid/uid_scroll_controls.h"
#include "designer/uid/uid_table_fields.h"
#include "designer/uid/uid_table_edit.h"
#include "designer/uid/uid_tree_fields.h"
#include "designer/uid/uid_section_fields.h"
#include "designer/uid/uid_window_fields.h"
#include "designer/uid/uid_list_fields.h"
#include "designer/uid/uid_dock_fields.h"
#include "designer/uid/uid_display_fields.h"
#include "designer/uid/uid_canvas.h"
#include "designer/uid/uid_chart.h"
#include "designer/uid/uid_bar.h"
#include "designer/uid/uid_menu.h"
#include "designer/uid/uid_popup.h"
#include "designer/uid/uid_msgtip.h"
#include "designer/uid/uid_toast.h"
#include "designer/uid/uid_msgbox.h"
#include "designer/uid/uid_file_dialog.h"
#include "designer/uid/uid_input_fields.h"
#include "designer/uid/uid_navigation.h"
#include "designer/uid/uid_picker.h"
#include "designer/uid/uid_cascader.h"
#include "designer/uid/uid_combo.h"
#include "designer/uid/uid_selection.h"
#include "designer/uid/uid_panel.h"
#include "designer/uid/uid_label.h"
#include "designer/uid/uid_dock_layout.h"
#include "designer/uid/uid_message.h"
#include "designer/uid/uid_timeline.h"
#include "designer/uid/uid_property_grid.h"
#include "designer/uid/uid_terminal.h"
#include "designer/uid/uid_markdown.h"
#include "designer/uid/uid_code_edit.h"
#include "designer/uid/uid_game.h"
#include "designer/uid/uid_graph.h"
#include "designer/uid/uid_layout.h"
#include "designer/uid/uid_common.h"
#include "designer/uid/uid_button.h"
#include "designer/uid/uid_workflow.h"
#include "app_xrt.h"
#include <limits.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct source_buffer {
    xbuffer bytes;
    int failed;
    int version;
} source_buffer;

enum { FORM_CURRENT, FORM_BEFORE_SPLIT_FOCUSABLE, FORM_BEFORE_GROUP_ORDER, FORM_BEFORE_SPLIT_FOCUS, FORM_BEFORE_TABLE_FOCUS };

static void appendBytes(source_buffer* source, const char* text, size_t size)
{
    if (!source->failed && !xrtBufferAppend(&source->bytes, (xbytesview){(cbytes)text, size}))
        source->failed = 1;
}

static void append(source_buffer* source, const char* format, ...)
{
    if (source->failed) return;
    char line[512];
    va_list args,copy;
    va_start(args, format);
    va_copy(copy,args);
    int length = vsnprintf(line, sizeof(line), format, args);
    va_end(args);
    if (length < 0) source->failed = 1;
    else if ((size_t)length < sizeof(line)) appendBytes(source, line, (size_t)length);
    else {
        char *expanded=malloc((size_t)length+1);
        if (!expanded || vsnprintf(expanded,(size_t)length+1,format,copy)!=length) source->failed=1;
        else appendBytes(source,expanded,(size_t)length);
        free(expanded);
    }
    va_end(copy);
}

static void stringLiteral(source_buffer* source, const char* text)
{
    appendBytes(source, "\"", 1);
    for (const unsigned char* p = (const unsigned char*)text; *p; ++p) {
        switch (*p) {
        case '"': appendBytes(source, "\\\"", 2); break;
        case '\\': appendBytes(source, "\\\\", 2); break;
        case '\r': appendBytes(source, "\\r", 2); break;
        case '\n': appendBytes(source, "\\n", 2); break;
        case '\t': appendBytes(source, "\\t", 2); break;
        default:
            if (*p < 32) append(source, "\\u%04x", (unsigned)*p);
            else appendBytes(source, (const char*)p, 1);
            break;
        }
    }
    appendBytes(source, "\"", 1);
}

static char* sourceTake(source_buffer* source)
{
    if (source->failed) return NULL;
    xbytesview view = xrtBufferView(&source->bytes);
    char* text = malloc(view.Size + 1);
    if (text) {
        memcpy(text, view.Data, view.Size);
        text[view.Size] = 0;
    }
    return text;
}

static const char* textValue(const uid_document* document, uid_id node, const char* property)
{
    uid_value value;
    return uidGetProperty(document, node, property, &value) == UID_OK && value.kind == UID_STRING ? value.text : "";
}

static double numberValue(const uid_document* document, uid_id node, const char* property, double fallback)
{
    uid_value value;
    return uidGetProperty(document, node, property, &value) == UID_OK && value.kind != UID_STRING && value.kind != UID_ARRAY ? value.number : fallback;
}

static void emitScrollExplicitStyles(source_buffer* source, const uid_document* document, const uid_node_info* node)
{
    static const struct {
        const char* setter;
        int count;
        struct { const char *property, *field; } fields[6];
    } groups[] = {
        {"setMetrics",3,{{"metrics.scrollbarSize","fScrollbarSize"},{"metrics.minThumbSize","fMinThumbSize"},
            {"metrics.buttonSize","fButtonSize"}}},
        {"setColors",6,{{"appearance.trackColor","iTrackColor"},{"appearance.thumbColor","iThumbColor"},
            {"appearance.hoverColor","iHoverColor"},{"appearance.activeColor","iActiveColor"},
            {"appearance.focusColor","iFocusColor"},{"appearance.disabledColor","iDisabledColor"}}},
        {"setButtonColors",2,{{"appearance.buttonColor","iButtonColor"},{"appearance.buttonIconColor","iButtonIconColor"}}},
        {"setCornerColors",2,{{"appearance.cornerColor","iCornerColor"},{"appearance.gripColor","iGripColor"}}}
    };
    int canvas=!strcmp(node->type,"xui.canvas"), frameUsed=0;
    /* Constructors interpret zero in these fields as an SDK default. */
    for (size_t i = 0; i < sizeof(groups)/sizeof(groups[0]); ++i) {
        int field = 0;
        while (field < groups[i].count && numberValue(document,node->id,groups[i].fields[field].property,1) != 0) ++field;
        if (field == groups[i].count) continue;
        if (canvas && !frameUsed) {
            append(source,"  auto scroll_frame_%s=formCanvasFrame(self.control_%s)\n",node->name,node->name);
            frameUsed=1;
        }
        append(source,canvas ? "  scroll_frame_%s.%s(" : "  self.control_%s.%s(",node->name,groups[i].setter);
        for (int j = 0; j < groups[i].count; ++j)
            append(source,"%ssettings_%s.%s",j ? ", " : "",node->name,groups[i].fields[j].field);
        append(source,")\n");
    }
}

static int emitScalarControl(source_buffer* source, const uid_document* document, const uid_node_info* node)
{
#define SCALAR_NUMBER(FIELD, ID, NAME, GROUP, DEFAULT, MIN, MAX) \
    append(source, "  settings_%s.%s=c_float(%.9g)\n", node->name, #FIELD, numberValue(document, node->id, ID, DEFAULT));
#define SCALAR_COLOR(FIELD, ID, NAME, DEFAULT) \
    append(source, "  settings_%s.%s=c_uint(0x%08X)\n", node->name, #FIELD, (unsigned)numberValue(document, node->id, ID, DEFAULT));
#define SCALAR_CHOICE(FIELD, ID, NAME, DEFAULT, CHOICES) \
    append(source, "  settings_%s.%s=c_int(%d)\n", node->name, #FIELD, (int)numberValue(document, node->id, ID, DEFAULT));
#define CONTROL(TYPE, ID, LEGACY, LABEL, PREFIX, WIDTH, HEIGHT, XL_DESC, C_DESC, XL_CREATE, C_CREATE, FIELDS, CHANGE) \
    if (!strcmp(node->type, ID)) { \
        append(source, "  auto settings_%s=xui.%s()\n", node->name, #XL_DESC); \
        FIELDS(SCALAR_NUMBER, SCALAR_COLOR, SCALAR_CHOICE) \
        append(source, "  self.control_%s=ui.%s(settings_%s)\n", node->name, #XL_CREATE, node->name); \
        return 1; \
    }
    UID_SCALAR_CONTROLS(CONTROL)
#undef CONTROL
#define SCALAR_BOOL(FIELD, ID, NAME, DEFAULT) \
    append(source, "  settings_%s.%s=c_int(%d)\n", node->name, #FIELD, numberValue(document,node->id,ID,DEFAULT)!=0);
#define CONTROL(TYPE, ID, LEGACY, NAME, DESC, CREATE, HOST, XL_HOST) \
    if (!strcmp(node->type, ID)) { \
        append(source, "  auto settings_%s=xui.%sDesc()\n", node->name, #TYPE); \
        UID_SCROLL_FIELDS(SCALAR_NUMBER,SCALAR_COLOR,SCALAR_CHOICE,SCALAR_BOOL) \
        append(source, "  self.control_%s=ui.%s(settings_%s)\n", node->name, #NAME, node->name); \
        emitScrollExplicitStyles(source,document,node); \
        return 1; \
    }
    UID_SCROLL_CONTROLS(CONTROL)
#undef CONTROL
    if (!strcmp(node->type,"xui.canvas")) {
        append(source,"  auto settings_%s=xui.CanvasDesc()\n",node->name);
        UID_CANVAS_FIELDS(SCALAR_NUMBER,SCALAR_COLOR,SCALAR_CHOICE,SCALAR_BOOL)
        append(source,"  settings_%s.fViewportWidth=c_float(%.9g)\n  settings_%s.fViewportHeight=c_float(%.9g)\n",
            node->name,numberValue(document,node->id,"width",260),node->name,numberValue(document,node->id,"height",170));
        append(source,"  self.control_%s=ui.canvas(settings_%s)\n",node->name,node->name);
        append(source,"  self.control_%s.setColors(settings_%s.iBackgroundColor,settings_%s.iBorderColor,settings_%s.iPenColor)\n",
            node->name,node->name,node->name,node->name);
        emitScrollExplicitStyles(source,document,node);
        return 1;
    }
#undef SCALAR_BOOL
#undef SCALAR_CHOICE
#undef SCALAR_COLOR
#undef SCALAR_NUMBER
    return 0;
}

static const char* scrollHost(const char* type)
{
#define CONTROL(TYPE, ID, LEGACY, NAME, DESC, CREATE, HOST, XL_HOST) if (!strcmp(type,ID)) return #XL_HOST;
    UID_SCROLL_CONTROLS(CONTROL)
#undef CONTROL
    return NULL;
}

static void emitWidgetStyle(source_buffer* source, const uid_document* document, const uid_node_info* node)
{
    const char* name = node->name;
    append(source,"  self.control_%s.setLayoutType(xui.XUI_LAYOUT_MANUAL)\n",name);
    append(source,"  auto cache_%s=xui.CachePolicy()\n",name);
    append(source,"  cache_%s.iPolicy=xui.XUI_CACHE_POLICY_SELF\n  cache_%s.iFlags=c_uint(xui.XUI_CACHE_CLEAR_ON_UPDATE)\n",name,name);
    append(source,"  self.control_%s.setCachePolicy(cache_%s)\n",name,name);
    append(source,"  self.control_%s.setCacheRenderCallback(func(xui.Widget sender, xui.CallbackDrawContext draw, c_uint state) as c_int\n",name);
    append(source,"   auto context=sender.getContext() as Context\n   auto proxy=context.proxy()\n   auto area=sender.getContentRect()\n   try\n");
    append(source,"    proxy.fillRect(draw,area,c_uint(0x%08X))\n",
           (unsigned)numberValue(document,node->id,"appearance.backgroundColor",0xF7FBFFFFu));
    append(source,"    proxy.strokeRect(draw,area,c_float(1),c_uint(0x%08X))\n",
           (unsigned)numberValue(document,node->id,"appearance.borderColor",0x6F87A4FFu));
    append(source,"   finally\n    proxy.close()\n   end\n   return 0\n  end)\n");
}

static void geometry(source_buffer* source, const uid_document* document, const uid_node_info* node, const char* instance)
{
    static const char* const properties[] = {"x", "y", "width", "height"};
    static const char* const fields[] = {"fX", "fY", "fW", "fH"};
    append(source, "  auto bounds_%s=xui.Rect()\n", node->name);
    for (int i = 0; i < 4; ++i) {
        long number = lround(numberValue(document, node->id, properties[i], 0));
        append(source, "  bounds_%s.%s=c_int(%ld)\n", node->name, fields[i], number);
    }
    append(source, "  assert %s%s.setRect(bounds_%s)==0\n", instance, node->name, node->name);
}

static void emitListItems(source_buffer* source, const uid_document* document, const uid_node_info* node)
{
    const char* name=node->name;
    uid_value value;
    uid_list_rows rows;
    if (uidGetProperty(document, node->id, "items", &value) != UID_OK || uidListRowsRead(value.text, &rows) != UID_OK) {
        source->failed = 1;
        return;
    }
    if (rows.count) {
        append(source, "  self.control_%s.setItems([", node->name);
        for (int i = 0; i < rows.count; ++i) {
            if (i) append(source, ", ");
            stringLiteral(source, rows.items[i].text);
        }
        append(source, "])\n  self.control_%s.setEnabledItems([", node->name);
        for (int i = 0; i < rows.count; ++i)
            append(source, "%sc_int(%d)", i ? ", " : "", rows.items[i].enabled);
        append(source, "])\n");
    }
    int mode=(int)numberValue(document,node->id,"behavior.selectionMode",0);
    if (mode) append(source,"  self.control_%s.setSelectionMode(c_int(%d))\n",name,mode);
    if (numberValue(document,node->id,"behavior.repeatSelect",0)!=0)
        append(source,"  self.control_%s.setNotifyRepeatSelect(c_int(1))\n",name);
    if (numberValue(document,node->id,"behavior.scrollbarMode",0)!=0)
        append(source,"  self.control_%s.setScrollbarMode(xui.XUI_SCROLLBAR_MODE_COMPACT)\n",name);
    int indices[UID_MAX_LIST_ROWS];
    int count=uidListInitialSelection(&rows,(int)numberValue(document,node->id,"data.selected",-1),mode!=0,indices);
    for (int i=0; i<count; ++i)
        append(source,"  self.control_%s.setItemSelected(c_int(%d),c_int(1))\n",name,indices[i]);
    unsigned groups=uidListStyleGroups(document,node->id);
    const char* separator;
#define METRIC(KEY,LABEL,STYLE,DEFAULT,MIN,MAX) \
    append(source,"%sc_float(%.9g)",separator,numberValue(document,node->id,KEY,DEFAULT)); separator=", ";
#define COLOR(KEY,LABEL,STYLE,DEFAULT) \
    append(source,"%sc_uint(0x%08X)",separator,(unsigned)numberValue(document,node->id,KEY,DEFAULT)); separator=", ";
    if (groups&UID_LIST_SIZE) {
        separator="";
        append(source,"  self.control_%s.setMetrics(",name);
        UID_LIST_METRICS(METRIC)
        append(source,")\n");
    }
    if (groups&UID_LIST_PALETTE) {
        separator="";
        append(source,"  self.control_%s.setColors(",name);
        UID_LIST_COLORS(COLOR)
        append(source,")\n");
    }
    if (groups&UID_LIST_SCROLL_PALETTE) {
        separator="";
        append(source,"  self.control_%s.setScrollbarColors(",name);
        UID_LIST_SCROLL_COLORS(COLOR)
        append(source,")\n");
    }
#undef COLOR
#undef METRIC
    uidListRowsClear(&rows);
}

static void emitTree(source_buffer* source, const uid_document* document, const uid_node_info* node)
{
    const char* name = node->name;
    uid_value value;
    uid_tree_items tree;
    if (uidGetProperty(document,node->id,"nodes",&value) != UID_OK || uidTreeItemsRead(value.text,&tree) != UID_OK) {
        source->failed = 1;
        return;
    }
    for (int i = 0; i < tree.count; ++i) {
        const uid_tree_item* item = &tree.items[i];
        append(source,"  auto node_%s_%d=xui.TreeNodeState()\n",name,i);
#define FIELD(KEY, VALUE) append(source,"  node_%s_%d." #KEY "=c_int(%d)\n",name,i,VALUE)
        FIELD(iId,item->id);
        FIELD(iParent,item->parent);
        FIELD(iDepth,uidTreeDepth(&tree,i));
        FIELD(bExpanded,item->expanded);
        FIELD(bEnabled,item->enabled);
        FIELD(bHasChildren,uidTreeHasChildren(&tree,item->id));
        FIELD(bIconReserved,item->icon);
        FIELD(bCheckReserved,item->checkbox);
        FIELD(bChecked,item->checked);
#undef FIELD
    }
    if (tree.count) {
        append(source,"  self.control_%s.setNodes([\n",name);
        for (int i = 0; i < tree.count; ++i) append(source,"   node_%s_%d%s\n",name,i,i+1 < tree.count ? "," : "");
        append(source,"  ], [\n");
        for (int i = 0; i < tree.count; ++i) {
            append(source,"   ");
            stringLiteral(source,tree.items[i].text);
            append(source,"%s\n",i+1 < tree.count ? "," : "");
        }
        append(source,"  ])\n");
    }
    uidTreeItemsClear(&tree);
    append(source,"  self.control_%s.setMetrics(",name);
    const char* separator = "";
#define NUMBER(KEY, LABEL, DEFAULT, MIN, MAX) \
    append(source,"%sc_float(%.9g)",separator,numberValue(document,node->id,KEY,DEFAULT)); separator = ", ";
    UID_TREE_METRICS(NUMBER)
#undef NUMBER
    append(source,")\n");
    append(source,"  self.control_%s.setColors(",name);
#define COLOR(FIELD, KEY, LABEL, DEFAULT) \
    append(source,"%sc_uint(0x%08X)",separator,(unsigned)numberValue(document,node->id,KEY,DEFAULT)); separator = ", ";
    separator = "";
    UID_TREE_BODY_COLORS(COLOR)
    append(source,")\n  self.control_%s.setDecorationColors(",name);
    separator = "";
    UID_TREE_DECORATION_COLORS(COLOR)
    append(source,")\n  self.control_%s.setScrollbarColors(",name);
    separator = "";
    UID_TABLE_SCROLL_COLORS(COLOR)
#undef COLOR
    append(source,")\n  self.control_%s.setScrollbarMode(c_int(%d))\n",
           name,(int)numberValue(document,node->id,"behavior.scrollbarMode",0));
}

#define TABLE_TYPE(ID, CONSTANT, LABEL, LEGACY) [ID]=#CONSTANT,
static const char* const tableKinds[UID_COLUMN_TYPES] = {UID_TABLE_COLUMN_TYPES(TABLE_TYPE)};
#undef TABLE_TYPE

static void emitCellStyle(source_buffer* source, const uid_table_style* style)
{
    if (style->type >= 0) append(source,"     cell.iType=xui.XUI_TABLE_CELL_TYPE_%s\n",tableKinds[style->type]);
    if (style->tooltip) {
        append(source,"     cell.setTooltip(");
        stringLiteral(source,style->tooltip);
        append(source,")\n");
    }
    if (style->row_span > 1) append(source,"     cell.iRowSpan=c_int(%d)\n",style->row_span);
    if (style->column_span > 1) append(source,"     cell.iColSpan=c_int(%d)\n",style->column_span);
    if (style->disabled) append(source,"     cell.bDisabled=c_int(1)\n");
    if (style->editing) append(source,"     cell.bEditing=c_int(1)\n");
    if (style->invalid) append(source,"     cell.bInvalid=c_int(1)\n");
    if (style->dirty) append(source,"     cell.bDirty=c_int(1)\n");
    if (style->has_colors) {
        append(source,"     cell.bHasStyle=c_int(1)\n");
        append(source,"     cell.iBackgroundColor=c_uint(0x%08X)\n",style->background);
        append(source,"     cell.iTextColor=c_uint(0x%08X)\n",style->text_color);
        append(source,"     cell.iGridColor=c_uint(0x%08X)\n",style->grid_color);
    }
}

static void emitTableRowStyles(source_buffer* source, const char* name, const uid_table_rows* rows,
                               const uid_table_styles* styles)
{
    if (!styles->count || !rows->count) return;
    append(source,"  array<xui.TableViewRow> row_styles_%s=[",name);
    for (int row=0; row<rows->count; ++row) append(source,"%sxui.TableViewRow()",row ? ", " : "");
    append(source,"]\n");
    for (int row=0; row<rows->count; ++row) {
        const uid_table_style* style = uidTableStyleFind(styles,rows->items[row].id,0);
        if (!style) continue;
        append(source,"  auto row_style_%s_%d=row_styles_%s[%d]\n",name,row,name,row);
        if (style->height) append(source,"  row_style_%s_%d.fHeight=c_float(%.9g)\n",name,row,style->height);
        if (style->selected) append(source,"  row_style_%s_%d.bSelected=c_int(1)\n",name,row);
        if (style->disabled) append(source,"  row_style_%s_%d.bDisabled=c_int(1)\n",name,row);
        if (style->has_colors) {
            append(source,"  row_style_%s_%d.bHasStyle=c_int(1)\n",name,row);
            append(source,"  row_style_%s_%d.iBackgroundColor=c_uint(0x%08X)\n",name,row,style->background);
            append(source,"  row_style_%s_%d.iTextColor=c_uint(0x%08X)\n",name,row,style->text_color);
            append(source,"  row_style_%s_%d.iGridColor=c_uint(0x%08X)\n",name,row,style->grid_color);
        }
        append(source,"  row_styles_%s[%d]=row_style_%s_%d\n",name,row,name,row);
    }
    append(source,"  assert self.control_%s.setRows(row_styles_%s)==0\n",name,name);
}

static int tableGridHasEditorHandler(const uid_document* document,const uid_node_info* node)
{
    uid_binding binding;
    return !strcmp(node->type,"xui.tableGrid") &&
        uidGetBinding(document,node->id,"editorRequested",&binding)==UID_OK && binding.handler[0];
}

static void emitTableRows(source_buffer* source, const uid_document* document, const uid_node_info* node,
                          const uid_table_columns* columns, int grid)
{
    const char *name=node->name;
    uid_table_rows rows={0};
    uid_table_merges merges;
    uid_table_styles rowStyles={0}, cellStyles={0};
    uid_value rowsValue, mergesValue, rowsAppearance, cellsAppearance;
    if (uidGetProperty(document,node->id,"merges",&mergesValue) != UID_OK ||
        uidTableMergesRead(mergesValue.text,&merges) != UID_OK ||
        uidGetProperty(document,node->id,"rows",&rowsValue) != UID_OK || uidTableRowsRead(rowsValue.text,&rows) != UID_OK ||
        uidGetProperty(document,node->id,"rowStyles",&rowsAppearance) != UID_OK ||
        uidTableStylesRead(rowsAppearance.text,0,&rowStyles) != UID_OK ||
        uidGetProperty(document,node->id,"cellStyles",&cellsAppearance) != UID_OK ||
        uidTableStylesRead(cellsAppearance.text,1,&cellStyles) != UID_OK) {
        source->failed = 1;
        goto done;
    }
    if (rows.count && columns->count) {
        append(source,"  array<array<string>> rows_%s=[\n",name);
        for (int i = 0; i < rows.count; ++i) {
            append(source,"   [");
            for (int j = 0; j < columns->count; ++j) {
                if (j) append(source,", ");
                stringLiteral(source,uidTableRowText(&rows.items[i],columns->items[j].id));
            }
            append(source,"]%s\n",i+1 < rows.count ? "," : "");
        }
        append(source,"  ]\n");
        if (tableGridHasEditorHandler(document,node))
            append(source,"  self.editorRows_%s=rows_%s\n",name,name);
        append(source,"  array<c_int> types_%s=[",name);
        for (int i = 0; i < columns->count; ++i)
            append(source,"%sxui.XUI_TABLE_CELL_TYPE_%s",i ? ", " : "",tableKinds[columns->items[i].type]);
        append(source,"]\n  self.control_%s.setAdapter(func(xui.Widget sender) as c_int\n",name);
        append(source,"   return c_int(rows_%s.length)\n",name);
        append(source,"  end, func(xui.Widget sender, c_int row, c_int column, xui.CallbackTableViewCellOutput cell) as c_int\n");
        append(source,"   cell.iType=types_%s[int(column)]\n",name);
        for (int row = 0; cellStyles.count && row < rows.count; ++row) {
            int emitted = 0;
            for (int column = 0; column < columns->count; ++column) {
                const uid_table_style* style = uidTableStyleFind(&cellStyles,rows.items[row].id,columns->items[column].id);
                if (!style || (style->type < 0 && !style->tooltip && style->row_span == 1 && style->column_span == 1 &&
                    !style->disabled && !style->editing && !style->invalid && !style->dirty && !style->has_colors)) continue;
                if (!emitted++) append(source,"   if row==c_int(%d) then\n",row);
                append(source,"    if column==c_int(%d) then\n",column);
                emitCellStyle(source,style);
                append(source,"    end\n");
            }
            if (emitted) append(source,"   end\n");
        }
        for (int i = 0; i < merges.count; ++i) {
            const uid_table_merge* merge = &merges.items[i];
            if (!merge->enabled && (!cellStyles.count || merge->row >= rows.count || merge->column >= columns->count ||
                !uidTableStyleFind(&cellStyles,rows.items[merge->row].id,columns->items[merge->column].id))) continue;
            append(source,"   if row==c_int(%d) and column==c_int(%d) then\n",merge->row,merge->column);
            append(source,"    cell.iRowSpan=c_int(%d)\n    cell.iColSpan=c_int(%d)\n   end\n",
                   merge->enabled ? merge->rows : 1,merge->enabled ? merge->columns : 1);
        }
        append(source,"   cell.setText(rows_%s[int(row)][int(column)])\n   return 0\n",name);
        if (grid) {
            append(source,"  end, func(xui.Widget sender, c_int row, c_int column, xui.CString value, c_int type)\n");
            append(source,"   rows_%s[int(row)][int(column)]=value.copy()\n  end)\n",name);
        } else append(source,"  end)\n");
    } else if (tableGridHasEditorHandler(document,node))
        append(source,"  array<array<string>> rows_%s=[]\n  self.editorRows_%s=rows_%s\n",name,name,name);
    emitTableRowStyles(source,node->name,&rows,&rowStyles);
done:
    uidTableStylesClear(&cellStyles);
    uidTableStylesClear(&rowStyles);
    uidTableRowsClear(&rows);
}

static void emitTableSelection(source_buffer* source,const uid_document* document,const uid_node_info* node,int grid)
{
    const char* name=node->name;
    const char* body=grid ? "table_body_" : "self.control_";
    int mode=(int)numberValue(document,node->id,"behavior.selectionMode",1);
    int row=(int)numberValue(document,node->id,"data.selectedRow",0);
    int column=(int)numberValue(document,node->id,"data.selectedColumn",-1);
    append(source,"  self.control_%s.setSelectionMode(c_int(%d))\n",name,mode);
    if (mode) append(source,"  %s%s.setSelectedRow(c_int(%d))\n",body,name,row);
    else {
        if (row<0 || column<0) row=column=-1;
        append(source,"  %s%s.setSelectedCell(c_int(%d),c_int(%d))\n",body,name,row,column);
    }
}

static void emitTableStyle(source_buffer* source, const uid_document* document, const uid_node_info* node, int grid)
{
    const char* name=node->name;
    int styled=uidTableHasStyle(document,node->id,grid);
    if (grid) {
        append(source,"  auto table_body_%s=formGridTableView(self.control_%s)\n",name,name);
        if (styled || uidLayoutHas(document,node->id,"behavior.editMode"))
            append(source,"  self.control_%s.setEditMode(c_int(%d))\n",name,(int)numberValue(document,node->id,"behavior.editMode",1));
    }
    if (!styled) {
        emitTableSelection(source,document,node,grid);
        return;
    }
#define TABLE_NUM(KEY, DEFAULT) numberValue(document,node->id,KEY,DEFAULT)
    append(source,"  auto table_colors_%s=xui.TableViewColors()\n",name);
#define TABLE_COLOR(FIELD, KEY, LABEL, DEFAULT) \
    append(source,"  table_colors_%s." #FIELD "=c_uint(0x%08X)\n",name,(unsigned)TABLE_NUM(KEY,DEFAULT));
    UID_TABLE_BODY_COLORS(TABLE_COLOR)
    TABLE_COLOR(iBarColor,"appearance.trackColor","",0xE4EBF3FFu)
    TABLE_COLOR(iThumbColor,"appearance.thumbColor","",0xAAB8C8FFu)
#undef TABLE_COLOR
    append(source,"  self.control_%s.setColorStyle(table_colors_%s)\n",name,name);
    append(source,"  self.control_%s.setDefaultMetrics(c_float(%.9g),c_float(%.9g),c_float(%.9g))\n",
        name,TABLE_NUM("metrics.columnWidth",100),TABLE_NUM("metrics.rowHeight",24),TABLE_NUM("metrics.headerHeight",26));
    append(source,"  self.control_%s.setScrollbarMode(c_int(%d))\n",name,(int)TABLE_NUM("behavior.scrollbarMode",0));
    const char* body=grid ? "table_body_" : "self.control_";
#define TABLE_COLOR(FIELD, KEY, LABEL, DEFAULT) (unsigned)TABLE_NUM(KEY,DEFAULT),
    const unsigned colors[]={UID_TABLE_SCROLL_COLORS(TABLE_COLOR)};
#undef TABLE_COLOR
    append(source,"  %s%s.setScrollbarColors(c_uint(0x%08X),c_uint(0x%08X),c_uint(0x%08X),c_uint(0x%08X),c_uint(0x%08X),c_uint(0x%08X))\n",
        body,name,colors[0],colors[1],colors[2],colors[3],colors[4],colors[5]);
    emitTableSelection(source,document,node,grid);
    if (!uidLayoutHas(document,node->id,"value.offsetX") && !uidLayoutHas(document,node->id,"value.offsetY"))
        append(source,"  %s%s.setOffset(c_float(0),c_float(0))\n",body,name);
#undef TABLE_NUM
}

static void emitEditorNumbers(source_buffer* source, const uid_table_editor_numbers* n, int column)
{
    unsigned numeric=n->present & (UID_EDIT_MIN|UID_EDIT_MAX|UID_EDIT_STEP|UID_EDIT_PRECISION);
    if (numeric) {
        append(source,"    if kind==xui.XUI_TABLE_CELL_TYPE_INT or kind==xui.XUI_TABLE_CELL_TYPE_FLOAT then\n");
        if (numeric & (UID_EDIT_MIN|UID_EDIT_MAX)) {
            if (numeric & UID_EDIT_MIN) append(source,"     editor.fMin=c_float(%.9g)\n",n->minimum);
            else append(source,"     if kind==xui.XUI_TABLE_CELL_TYPE_INT then\n"
                               "      editor.fMin=c_float(%d)\n     else\n      editor.fMin=c_float(-1e9)\n     end\n",INT_MIN);
            if (numeric & UID_EDIT_MAX) append(source,"     editor.fMax=c_float(%.9g)\n",n->maximum);
            else append(source,"     if kind==xui.XUI_TABLE_CELL_TYPE_INT then\n"
                               "      editor.fMax=c_float(%d)\n     else\n      editor.fMax=c_float(1e9)\n     end\n",INT_MAX);
        }
        if (numeric & UID_EDIT_STEP) append(source,"     editor.fStep=c_float(%.9g)\n",n->step);
        if (numeric & UID_EDIT_PRECISION) {
            if (column) append(source,"     if kind==xui.XUI_TABLE_CELL_TYPE_FLOAT then\n      editor.iPrecision=c_int(%d)\n     end\n",n->precision);
            else append(source,"     editor.iPrecision=c_int(%d)\n",n->precision);
        }
        append(source,"    end\n");
    }
    if (n->present & UID_EDIT_NULLABLE) append(source,"    editor.bNullable=c_int(%d)\n",n->nullable!=0);
}

static void emitEditorText(source_buffer* source, const char* setter, const char* value)
{
    if (!value) return;
    append(source,"     editor.%s(",setter);
    stringLiteral(source,value);
    append(source,")\n");
}

static void emitEditorRule(source_buffer* source, const uid_table_editor_rule* rule)
{
    emitEditorNumbers(source,&rule->numbers,0);
#define EDIT_SET(BIT, MEMBER, FIELD) if (rule->present & BIT) append(source,"     editor." #FIELD "=c_int(%d)\n",rule->MEMBER);
    if (rule->choice_count || (rule->present & (UID_EDIT_SELECTED|UID_EDIT_USE_VALUE|UID_EDIT_SELECTED_VALUE))) {
        append(source,"    if kind==xui.XUI_TABLE_CELL_TYPE_ENUM then\n");
        if (rule->choice_count) {
            append(source,"     editor.setEnumCount(c_int(%d))\n     editor.iEnumSelected=c_int(-1)\n",rule->choice_count);
            for (int i=0;i<rule->choice_count;++i) {
                const uid_table_editor_choice* choice=&rule->choices[i];
                append(source,"     editor.setEnumItem(c_int(%d),",i);
                stringLiteral(source,choice->text);
                append(source,",c_int(%d),c_int(%d),c_int(0),c_int(0))\n",choice->value,choice->enabled!=0);
            }
        }
        EDIT_SET(UID_EDIT_SELECTED,selected,iEnumSelected)
        EDIT_SET(UID_EDIT_USE_VALUE,use_value,bEnumUseValue)
        EDIT_SET(UID_EDIT_SELECTED_VALUE,selected_value,iEnumSelectedValue)
        append(source,"    end\n");
    }
    if (rule->palette_count || (rule->present & UID_EDIT_ALPHA)) {
        append(source,"    if kind==xui.XUI_TABLE_CELL_TYPE_COLOR then\n");
        EDIT_SET(UID_EDIT_ALPHA,alpha,bAlphaEnabled)
        if (rule->palette_count) {
            append(source,"     editor.setPaletteCount(c_int(%d))\n",rule->palette_count);
            for (int i=0;i<rule->palette_count;++i)
                append(source,"     editor.setPaletteItem(c_int(%d),c_uint(0x%08X))\n",i,rule->palette[i]);
        }
        append(source,"    end\n");
    }
    if (rule->present & (UID_EDIT_DATE_MODE|UID_EDIT_SECONDS|UID_EDIT_DATE_MIN|UID_EDIT_DATE_MAX|UID_EDIT_SPAN) ||
        rule->format || rule->separator) {
        append(source,"    if kind==xui.XUI_TABLE_CELL_TYPE_DATE or kind==xui.XUI_TABLE_CELL_TYPE_TIME or kind==xui.XUI_TABLE_CELL_TYPE_DATETIME then\n");
        EDIT_SET(UID_EDIT_DATE_MODE,date_mode,iDateMode)
        if (rule->present & UID_EDIT_DATE_MODE) append(source,"     editor.bDateModeSet=c_int(1)\n");
        EDIT_SET(UID_EDIT_SECONDS,seconds,bShowSecond)
        if (rule->present & UID_EDIT_DATE_MIN) append(source,"     editor.tDateMin=time(%lld)\n     editor.bDateHasMin=c_int(1)\n",(long long)rule->date_minimum);
        if (rule->present & UID_EDIT_DATE_MAX) append(source,"     editor.tDateMax=time(%lld)\n     editor.bDateHasMax=c_int(1)\n",(long long)rule->date_maximum);
        if (rule->present & UID_EDIT_SPAN) append(source,"     editor.tDefaultRangeSpan=time(%lld)\n",(long long)rule->span);
        emitEditorText(source,"setDateFormat",rule->format);
        emitEditorText(source,"setRangeSeparator",rule->separator);
        append(source,"    end\n");
    }
#undef EDIT_SET
    if (rule->action || rule->filter) {
        append(source,"    if kind==xui.XUI_TABLE_CELL_TYPE_FILE or kind==xui.XUI_TABLE_CELL_TYPE_IMAGE or kind==xui.XUI_TABLE_CELL_TYPE_PICKER or kind==xui.XUI_TABLE_CELL_TYPE_CUSTOM then\n");
        emitEditorText(source,"setActionText",rule->action);
        emitEditorText(source,"setFileFilter",rule->filter);
        append(source,"    end\n");
    }
}

static void emitTableEditors(source_buffer* source, const uid_document* document, const uid_node_info* node,
                             const uid_table_columns* columns)
{
    uid_value value;
    if (uidGetProperty(document,node->id,"editorConfigs",&value)!=UID_OK) { source->failed=1; return; }
    int hasColumns=0;
    for (int i=0; i<columns->count; ++i) hasColumns |= columns->items[i].editor.present!=0;
    if (!hasColumns && !strcmp(value.text,"[]")) return;
    uid_table_editor_rules* rules=malloc(sizeof(*rules));
    if (!rules) { source->failed=1; return; }
    uid_table_rows rows={0};
    if (uidTableEditorRulesRead(value.text,rules)!=UID_OK || uidGetProperty(document,node->id,"rows",&value)!=UID_OK ||
        uidTableRowsRead(value.text,&rows)!=UID_OK) { source->failed=1; goto done; }
    append(source,"  self.control_%s.setEditorConfig(func(xui.Widget sender,c_int row,c_int column,c_int kind,xui.CallbackTableGridEditorConfigOutput editor) as c_int\n",node->name);
    for (int i=0; i<rules->count; ++i) {
        const uid_table_editor_rule* rule=&rules->items[i];
        if (!(rule->numbers.present || rule->present || rule->choice_count || rule->palette_count ||
              rule->action || rule->filter || rule->format || rule->separator)) continue;
        int row=0, column=0;
        while (row<rows.count && rows.items[row].id!=rule->row) ++row;
        while (column<columns->count && columns->items[column].id!=rule->column) ++column;
        if ((rule->row && row==rows.count) || (rule->column && column==columns->count)) continue;
        const char* join="";
        append(source,"   if ");
        if (rule->row) { append(source,"row==c_int(%d)",row); join=" and "; }
        if (rule->column) { append(source,"%scolumn==c_int(%d)",join,column); join=" and "; }
        if (rule->type>=0) append(source,"%skind==xui.XUI_TABLE_CELL_TYPE_%s",join,tableKinds[rule->type]);
        else if (!*join) append(source,"true");
        append(source," then\n");
        emitEditorRule(source,rule);
        append(source,"   end\n");
    }
    if (hasColumns) append(source,"   // Column settings override matching rules.\n");
    for (int i=0; i<columns->count; ++i) {
        if (!columns->items[i].editor.present) continue;
        append(source,"   if column==c_int(%d) then\n",i);
        emitEditorNumbers(source,&columns->items[i].editor,1);
        append(source,"   end\n");
    }
    append(source,"   return c_int(0)\n  end)\n");
done:
    uidTableRowsClear(&rows);
    uidTableEditorRulesClear(rules);
    free(rules);
}

static void emitTableColumns(source_buffer* source, const uid_document* document, const uid_node_info* node, int grid)
{
    uid_value value;
    uid_table_columns columns;
    if (uidGetProperty(document, node->id, "columns", &value) != UID_OK ||
        uidTableColumnsRead(value.text, &columns) != UID_OK) {
        source->failed = 1;
        return;
    }
    if (columns.count) {
        for (int i = 0; i < columns.count; ++i) {
            const uid_table_column* column = &columns.items[i];
            const char* name = node->name;
            append(source, "  auto column_%s_%d=xui.TableColumnSettings()\n", name, column->id);
            append(source, "  column_%s_%d.iId=c_int(%d)\n", name, column->id, column->id);
            append(source, "  column_%s_%d.fWidth=c_float(%.9g)\n", name, column->id,
                   column->width ? column->width : numberValue(document,node->id,"metrics.columnWidth",100));
            append(source, "  column_%s_%d.fMinWidth=c_float(%.9g)\n  column_%s_%d.fMaxWidth=c_float(%.9g)\n",
                   name,column->id,column->has_limits ? column->minimum : 24,
                   name,column->id,column->has_limits ? column->maximum : 2048);
            append(source, "  column_%s_%d.bResizableSet=c_int(1)\n  column_%s_%d.bResizable=c_int(%d)\n",
                   name, column->id, name, column->id, column->resizable);
            append(source, "  column_%s_%d.iType=xui.XUI_TABLE_CELL_TYPE_%s\n", name, column->id, tableKinds[column->type]);
            if (column->hidden)
                append(source,"  column_%s_%d.bVisibleSet=c_int(1)\n  column_%s_%d.bVisible=c_int(0)\n",name,column->id,name,column->id);
            if (column->align) append(source,"  column_%s_%d.iAlign=c_int(%d)\n",name,column->id,column->align);
            if (column->has_style) {
                append(source,"  column_%s_%d.bHasStyle=c_int(1)\n",name,column->id);
                append(source,"  column_%s_%d.iBackgroundColor=c_uint(0x%08X)\n",name,column->id,column->background);
                append(source,"  column_%s_%d.iTextColor=c_uint(0x%08X)\n",name,column->id,column->text_color);
                append(source,"  column_%s_%d.iGridColor=c_uint(0x%08X)\n",name,column->id,column->grid_color);
            }
        }
        append(source, "  array<string?> column_ids_%s=[", node->name);
        for (int i = 0; i < columns.count; ++i) {
            if (i) append(source,", ");
            if (columns.items[i].key) stringLiteral(source,columns.items[i].key);
            else append(source,"\"column_%d\"",columns.items[i].id);
        }
        append(source, "]\n  array<string?> column_titles_%s=[", node->name);
        for (int i = 0; i < columns.count; ++i) {
            if (i) append(source, ", ");
            stringLiteral(source, columns.items[i].title);
        }
        append(source, "]\n  self.control_%s.setColumnsDetailed([", node->name);
        for (int i = 0; i < columns.count; ++i) append(source, "%scolumn_%s_%d", i ? ", " : "", node->name, columns.items[i].id);
        append(source, "],column_ids_%s,column_titles_%s)\n", node->name, node->name);
    }
    emitTableRows(source,document,node,&columns,grid);
    if (grid) emitTableEditors(source,document,node,&columns);
    emitTableStyle(source,document,node,grid);
    uidTableColumnsClear(&columns);
}

static void emitDockSettings(source_buffer* source, const uid_document* document, const uid_node_info* node,
                             const char* const regionNames[UID_DOCK_REGIONS])
{
    const char* name=node->name;
    unsigned groups=uidDockStyleGroups(document,node->id);
    if (groups&UID_DOCK_METRICS_SET) {
        append(source,"  auto dock_metrics_%s=self.control_%s.getMetrics()\n",name,name);
#define METRIC(FIELD,KEY,LABEL,DEFAULT) append(source,"  dock_metrics_%s." #FIELD "=c_float(%.9g)\n",name, \
            !strcmp(KEY,"metrics.tabMaxWidth") ? uidDockTabMaxWidth(document,node->id) : numberValue(document,node->id,KEY,DEFAULT));
        UID_DOCK_METRICS(METRIC)
#undef METRIC
        append(source,"  self.control_%s.setMetrics(dock_metrics_%s)\n",name,name);
    }
    if (groups&UID_DOCK_COLORS_SET) {
        append(source,"  auto dock_colors_%s=xui.DockPanelColors()\n",name);
#define COLOR(FIELD,KEY,LABEL,STYLE,DEFAULT) append(source,"  dock_colors_%s." #FIELD "=c_uint(0x%08X)\n", \
            name,(unsigned)numberValue(document,node->id,KEY,DEFAULT));
        UID_DOCK_COLORS(COLOR)
#undef COLOR
        append(source,"  self.control_%s.setColors(dock_colors_%s)\n",name,name);
    }
    uid_dock_region regions[UID_DOCK_REGIONS];
    if (uidDockRegionsGet(document,node->id,regions)!=UID_OK) { source->failed=1; return; }
    for (int i=0; i<UID_DOCK_REGIONS; ++i) {
        uid_dock_region rule=uidDockEffectiveRegion(document,node->id,i,regions[i]);
        if (rule.mode==UID_DOCK_REGION_DEFAULT) continue;
        append(source,"  self.control_%s.setRegionSize(xui.XUI_DOCK_PANEL_REGION_%s,xui.XUI_DOCK_PANEL_SIZE_%s,c_float(%.8f))\n",
               name,regionNames[i],rule.mode==UID_DOCK_REGION_PIXEL ? "PIXEL" : "PORTION",rule.size);
    }
    static const char* const keys[]={"data.menuTitles","data.tooltips"};
    static const char* const setters[]={"setMenuTitle","setTooltipText"};
    for (int k=0; k<2; ++k) {
        uid_dock_text text;
        if (uidDockTextGet(document,node->id,keys[k],&text)!=UID_OK) { source->failed=1; return; }
        for (int i=0; i<UID_DOCK_TEXT_COUNT; ++i) {
            if (!*text.items[i]) continue;
            append(source,"  self.control_%s.%s(c_int(%d),",name,setters[k],i+1);
            stringLiteral(source,text.items[i]);
            append(source,")\n");
        }
    }
}

static void emitDockWindowLayout(source_buffer* source, const uid_document* document, const uid_node_info* node,
                                 const uid_dock_windows* windows, const char* const regions[UID_DOCK_REGIONS])
{
    static const char* const sides[]={"FILL","LEFT","RIGHT","TOP","BOTTOM"};
    const char* name=node->name;
    uid_dock_plan plan;
    uidDockPlan(windows,&plan);
    int saved=uidDockHasLayout(document,node->id);
    if (!saved) emitDockSettings(source,document,node,regions);
    for (int i=0; i<windows->count; ++i) {
        const uid_dock_window* window=&windows->items[i];
        int id=window->id;
        append(source,"  auto dock_client_%s_%d=ui.widget()\n",name,id);
        append(source,"  dock_client_%s_%d.setLayoutType(xui.XUI_LAYOUT_MANUAL)\n",name,id);
        if (window->content && !uidDockWindowHasChildren(document,node->id,id)) {
            append(source,"  auto dock_sample_%s_%d=ui.labelNative()\n  dock_sample_%s_%d.setText(",name,id,name,id);
            stringLiteral(source,window->content);
            append(source,")\n  dock_sample_%s_%d.setTextColor(c_uint(0x36445AFF))\n",name,id);
            append(source,"  auto dock_sample_bounds_%s_%d=xui.Rect()\n",name,id);
            append(source,"  dock_sample_bounds_%s_%d.fX=c_int(8)\n  dock_sample_bounds_%s_%d.fY=c_int(8)\n",name,id,name,id);
            append(source,"  dock_sample_bounds_%s_%d.fW=c_int(340)\n  dock_sample_bounds_%s_%d.fH=c_int(24)\n",name,id,name,id);
            append(source,"  dock_sample_%s_%d.setRect(dock_sample_bounds_%s_%d)\n",name,id,name,id);
            append(source,"  assert dock_client_%s_%d.addChild(dock_sample_%s_%d)==0\n",name,id,name,id);
        }
        append(source,"  auto dock_window_%s_%d=self.control_%s.addWindow(",name,id,name);
        stringLiteral(source,window->title);
        append(source,",dock_client_%s_%d)\n",name,id);
    }
    if (saved) {
        xvalue *state=NULL;
        if (uidDockStateForWindows(document,node->id,windows,1,&state)!=UID_OK) { source->failed=1; return; }
        char *json=xrtJsonStringify(state,true,NULL);
        if (json) {
            append(source,"  self.control_%s.loadState(json.parse(r\"\"\"\n",name);
            for (const char *line=json; *line;) {
                const char *end=strchr(line,'\n');
                appendBytes(source,"   ",3);
                appendBytes(source,line,end ? (size_t)(end-line) : strlen(line));
                appendBytes(source,"\n",1);
                if (!end) break;
                line=end+1;
            }
            append(source,"   \"\"\"))\n");
            emitDockSettings(source,document,node,regions);
        } else source->failed=1;
        xrtFree(json);
        xrtValueRelease(state);
        return;
    }
    for (int step=0; step<windows->count; ++step) {
        int i=plan.order[step], pane=plan.pane[i];
        const uid_dock_window* window=&windows->items[i];
        if (pane!=i) {
            append(source,"  assert self.control_%s.dockWindowToPane(dock_window_%s_%d,dock_pane_%s_%d)==0\n",
                   name,name,window->id,name,windows->items[pane].id);
        } else {
            append(source,"  auto dock_pane_%s_%d=self.control_%s.dockWindow(dock_window_%s_%d,xui.XUI_DOCK_PANEL_REGION_%s,xui.XUI_DOCK_PANEL_SIDE_%s,c_float(%.9g))\n",
                   name,window->id,name,name,window->id,regions[window->region],sides[plan.side[i]],window->ratio);
        }
    }
    for (int i=0; i<windows->count; ++i) {
        const uid_dock_window* window=&windows->items[i];
        if (window->active)
            append(source,"  assert self.control_%s.setPaneActiveWindow(dock_pane_%s_%d,dock_window_%s_%d)==0\n",
                   name,name,windows->items[plan.pane[i]].id,name,window->id);
    }
    for (int i=0; i<windows->count; ++i) {
        const uid_dock_window* window=&windows->items[i];
        int id=window->id;
        if (window->state==UID_DOCK_AUTO_HIDE)
            append(source,"  assert self.control_%s.autoHideWindow(dock_window_%s_%d)==0\n",name,name,id);
        if (window->state==UID_DOCK_FLOATING) {
            uid_dock_bounds rect=uidDockFloatBounds(window);
            append(source,"  auto dock_float_%s_%d=xui.Rect()\n",name,id);
            append(source,"  dock_float_%s_%d.fX=c_int(%ld)\n  dock_float_%s_%d.fY=c_int(%ld)\n",name,id,lround(rect.x),name,id,lround(rect.y));
            append(source,"  dock_float_%s_%d.fW=c_int(%ld)\n  dock_float_%s_%d.fH=c_int(%ld)\n",name,id,lround(rect.width),name,id,lround(rect.height));
            append(source,"  assert self.control_%s.floatWindow(dock_window_%s_%d,dock_float_%s_%d)==0\n",name,name,id,name,id);
        }
        if (window->state==UID_DOCK_HIDDEN)
            append(source,"  assert self.control_%s.hideWindow(dock_window_%s_%d)==0\n",name,name,id);
        append(source,"  self.control_%s.setWindowFlags(dock_window_%s_%d,c_int(%d),c_int(%d))\n",name,name,id,window->closable,!window->locked);
    }
}

static void emitDockWindows(source_buffer* source, const uid_document* document, const uid_node_info* node)
{
    static const char* const regions[] = {"DOCUMENT", "LEFT", "RIGHT", "TOP", "BOTTOM"};
    uid_value value;
    uid_dock_windows windows;
    if (uidGetProperty(document, node->id, "windows", &value) != UID_OK ||
        uidDockWindowsRead(value.text, &windows) != UID_OK) {
        source->failed = 1;
        return;
    }
    if (uidDockHasLayout(document,node->id)) {
        emitDockWindowLayout(source,document,node,&windows,regions);
        uidDockWindowsClear(&windows);
        return;
    }
    for (int i=0; i<windows.count; ++i) {
        const uid_dock_window* window=&windows.items[i];
        if (window->side || window->ratio || window->state || window->locked || window->pane || window->content || window->has_bounds) {
            emitDockWindowLayout(source,document,node,&windows,regions);
            uidDockWindowsClear(&windows);
            return;
        }
    }
    unsigned seen = 0;
    const char* name = node->name;
    for (int i = 0; i < windows.count; ++i) {
        const uid_dock_window* window = &windows.items[i];
        int id = window->id;
        const char* region = regions[window->region];
        unsigned bit = 1u << (unsigned)window->region;
        append(source, "  auto dock_client_%s_%d=ui.widget()\n", name, id);
        append(source, "  dock_client_%s_%d.setLayoutType(xui.XUI_LAYOUT_MANUAL)\n", name, id);
        append(source, "  auto dock_window_%s_%d=self.control_%s.addWindow(", name, id, name);
        stringLiteral(source, window->title);
        append(source, ",dock_client_%s_%d)\n", name, id);
        append(source, "  self.control_%s.setWindowFlags(dock_window_%s_%d,c_int(%d),c_int(1))\n", name, name, id, window->closable);
        if (seen & bit) {
            append(source, "  assert self.control_%s.dockWindowToPane(dock_window_%s_%d,dock_pane_%s_%s)==0\n",
                   name, name, id, name, region);
        } else {
            append(source, "  auto dock_pane_%s_%s=self.control_%s.dockWindow(dock_window_%s_%d,xui.XUI_DOCK_PANEL_REGION_%s,xui.XUI_DOCK_PANEL_SIDE_FILL)\n",
                   name, region, name, name, id, region);
            seen |= bit;
        }
    }
    for (int i = 0; i < windows.count; ++i) {
        const uid_dock_window* window = &windows.items[i];
        if (window->active)
            append(source, "  assert self.control_%s.setPaneActiveWindow(dock_pane_%s_%s,dock_window_%s_%d)==0\n",
                   name, name, regions[window->region], name, window->id);
    }
    uidDockWindowsClear(&windows);
    emitDockSettings(source,document,node,regions);
}

static int splitPaneIndex(const uid_document* document, uid_id parent, const char* slot)
{
    uid_split_panes panes;
    if (uidSplitPanesGet(document, parent, &panes, NULL) != UID_OK) return -1;
    int index = uidSplitPaneIndex(&panes, uidSplitPaneId(slot));
    uidSplitPanesClear(&panes);
    return index;
}

static void emitSplitPanes(source_buffer* source, const uid_document* document, const uid_node_info* node)
{
    uid_split_panes panes;
    int explicitPanes;
    if (uidSplitPanesGet(document, node->id, &panes, &explicitPanes) != UID_OK) {
        source->failed=1;
        return;
    }
    const char* name=node->name;
    append(source,"  self.control_%s.setOrientation(xui.XUI_ORIENTATION_%s)\n",name,
           numberValue(document,node->id,"sideBySide",1)!=0 ? "VERTICAL" : "HORIZONTAL");
    append(source,"  assert self.control_%s.setPaneCount(c_int(%d))==0\n",name,panes.count);
    double legacyPercent=(double)lround(panes.items[0].weight);
    for (int i=0;i<panes.count;++i) {
        const uid_split_pane* pane=&panes.items[i];
        double weight=explicitPanes ? pane->weight : (i == 0 ? legacyPercent : 100-legacyPercent);
        append(source,"  self.control_%s.setPaneWeight(c_int(%d),c_float(%.9g))\n",name,i,weight);
        if (explicitPanes) {
            append(source,"  self.control_%s.setPaneMinSize(c_int(%d),c_float(%.9g))\n",name,i,pane->minimum);
            append(source,"  self.control_%s.setPaneMaxSize(c_int(%d),c_float(%.9g))\n",name,i,pane->maximum);
            if (pane->mode==UID_SPLIT_FIXED) {
                append(source,"  self.control_%s.setPaneMode(c_int(%d),xui.XUI_SPLIT_PANE_FIXED)\n",name,i);
                append(source,"  self.control_%s.setPaneFixedSize(c_int(%d),c_float(%.9g))\n",name,i,pane->fixed);
            }
        }
        append(source,"  auto pane%d_%s=self.control_%s.getPaneWidget(c_int(%d)) as Widget\n",i,name,name,i);
        append(source,"  pane%d_%s.setLayoutType(xui.XUI_LAYOUT_MANUAL)\n",i,name);
    }
    uidSplitPanesClear(&panes);
    double layout=numberValue(document,node->id,"metrics.dividerSize",3);
    double visual=numberValue(document,node->id,"metrics.dividerVisualSize",3);
    double hit=numberValue(document,node->id,"metrics.dividerHitSize",12);
    if (layout!=3 || visual!=3 || hit!=12)
        append(source,"  self.control_%s.setDividerMetrics(c_float(%.9g),c_float(%.9g),c_float(%.9g))\n",name,layout,visual,hit);
    unsigned normal=(unsigned)numberValue(document,node->id,"appearance.dividerColor",0xCAD6E4FFu);
    unsigned hover=(unsigned)numberValue(document,node->id,"appearance.hoverColor",0x8EA6C0FFu);
    unsigned active=(unsigned)numberValue(document,node->id,"appearance.activeColor",0x317ED6FFu);
    unsigned shadow=(unsigned)numberValue(document,node->id,"appearance.shadowColor",0x317ED633u);
    if (normal!=0xCAD6E4FFu || hover!=0x8EA6C0FFu || active!=0x317ED6FFu || shadow!=0x317ED633u)
        append(source,"  self.control_%s.setColors(c_uint(0x%08X),c_uint(0x%08X),c_uint(0x%08X),c_uint(0x%08X))\n",
               name,normal,hover,active,shadow);
}

static void emitTabIcons(source_buffer* source, const uid_node_info* node, const uid_sections* pages)
{
    int hasIcons=0;
    for (int i=0; i<pages->count; ++i) hasIcons|=pages->items[i].icon!=NULL;
    if (!hasIcons) return;
    const char* name=node->name;
    append(source,"  array<Surface?> icons_%s=[",name);
    for (int i=0; i<pages->count; ++i) append(source,"%snull",i ? ", " : "");
    append(source,"]\n  auto icon_proxy_%s=ui.proxy()\n  try\n",name);
    for (int i=0; i<pages->count; ++i) {
        const uid_section* page=&pages->items[i];
        append(source,"   auto crop_%s_%d=xui.Rect()\n",name,i);
        if (!page->icon) continue;
        xui_rect_t crop=uidTabIconSource(page);
        if (crop.fW>0) {
            append(source,"   crop_%s_%d.fX=c_int(%d)\n   crop_%s_%d.fY=c_int(%d)\n",name,i,crop.fX,name,i,crop.fY);
            append(source,"   crop_%s_%d.fW=c_int(%d)\n   crop_%s_%d.fH=c_int(%d)\n",name,i,crop.fW,name,i,crop.fH);
        }
        append(source,"   icons_%s[%d]=loadFormTabIcon(icon_proxy_%s,assetDirectory,",name,i,name);
        stringLiteral(source,page->icon);
        append(source,")\n");
    }
    append(source,"   self.control_%s.setIcons(icons_%s,[",name,name);
    for (int i=0; i<pages->count; ++i) append(source,"%scrop_%s_%d",i ? ", " : "",name,i);
    append(source,"])\n  finally\n");
    for (int i=0; i<pages->count; ++i) {
        if (!pages->items[i].icon) continue;
        append(source,"   if icons_%s[%d]!=null then\n    auto loaded=icons_%s[%d] as Surface\n"
                      "    loaded.close()\n   end\n",name,i,name,i);
    }
    append(source,"   icon_proxy_%s.close()\n  end\n",name);
}

static void emitSections(source_buffer* source, const uid_document* document, const uid_node_info* node, int kind)
{
    uid_sections sections;
    if (uidSectionsGet(document,node->id,kind,&sections)!=UID_OK) { source->failed=1; return; }
    const char* name=node->name;
#define VALUE(KEY, DEFAULT) numberValue(document,node->id,KEY,DEFAULT)
    const char* separator="";
#define METRIC(KEY,LABEL,DEFAULT,MIN,MAX) append(source,"%sc_float(%.9g)",separator,VALUE(KEY,DEFAULT)); separator=", ";
#define COLOR(KEY,LABEL,DEFAULT) append(source,"%sc_uint(0x%08X)",separator,(unsigned)VALUE(KEY,DEFAULT)); separator=", ";
    if (kind==UID_SECTION_TABS) {
        if (sections.count) {
            append(source,"  self.control_%s.setItems([",name);
            for (int i=0; i<sections.count; ++i) {
                if (i) append(source,", ");
                stringLiteral(source,sections.items[i].title);
            }
            append(source,"])\n  formTabEnabled(self.control_%s,[",name);
            for (int i=0; i<sections.count; ++i) append(source,"%sc_int(%d)",i ? ", " : "",sections.items[i].enabled);
            append(source,"])\n  formTabDirty(self.control_%s,[",name);
            for (int i=0; i<sections.count; ++i) append(source,"%sc_int(%d)",i ? ", " : "",sections.items[i].dirty);
            append(source,"])\n");
        }
        append(source,"  self.control_%s.setPlacement(c_int(%d))\n  self.control_%s.setScrollable(c_int(%d))\n",
               name,(int)VALUE("behavior.placement",0),name,VALUE("behavior.scrollable",1)!=0);
        if (VALUE("behavior.closeButtons",1)!=0)
            append(source,"  self.control_%s.setClose(true,func(xui.CallbackWidget sender,c_int index)\n   return\n  end)\n",name);
        append(source,"  self.control_%s.setTabSize(",name);
        UID_TABS_METRICS(METRIC)
        append(source,")\n  self.control_%s.setColors(",name);
        separator="";
        UID_TABS_COLORS(COLOR)
        append(source,")\n  self.control_%s.setFrameColors(",name);
        separator="";
        UID_TABS_FRAME_COLORS(COLOR)
        append(source,")\n");
        int selected=(int)VALUE("data.selected",0);
        if (selected>=0 && selected<sections.count)
            append(source,"  self.control_%s.setSelected(c_int(%d))\n",name,selected);
        emitTabIcons(source,node,&sections);
    } else {
        for (int i=0; i<sections.count; ++i) {
            const uid_section* item=&sections.items[i];
            append(source,"  self.control_%s.addSection(",name);
            stringLiteral(source,item->title);
            append(source,",c_int(%d),c_int(%d))\n",item->value,item->expanded);
            if (!item->enabled) append(source,"  self.control_%s.setSectionEnabled(c_int(%d),c_int(0))\n",name,i);
        }
        append(source,"  self.control_%s.setMode(c_int(%d))\n  self.control_%s.setMetrics(",name,(int)VALUE("behavior.mode",0),name);
        UID_ACCORDION_METRICS(METRIC)
        append(source,")\n  self.control_%s.setColors(",name);
        separator="";
        UID_ACCORDION_COLORS(COLOR)
        append(source,")\n");
    }
#undef COLOR
#undef METRIC
    for (int i=0; i<sections.count; ++i) {
        int id=sections.items[i].id;
        append(source,"  auto section_%s_%d=self.control_%s.%s(c_int(%d)) as Widget\n",
               name,id,name,kind==UID_SECTION_TABS ? "getPageWidget" : "getClientWidget",i);
        append(source,"  section_%s_%d.setLayoutType(xui.XUI_LAYOUT_MANUAL)\n",name,id);
        if (kind==UID_SECTION_ACCORDION) {
            double height=uidSectionContentHeight(document,node->id,id)+2*VALUE("metrics.contentPadding",8);
            append(source,"  auto minimum_%s_%d=xui.Vec2()\n  minimum_%s_%d.fY=c_float(%.9g)\n",name,id,name,id,height);
            append(source,"  section_%s_%d.setMinSize(minimum_%s_%d)\n",name,id,name,id);
        }
    }
#undef VALUE
    uidSectionsClear(&sections);
}

static void emitWindow(source_buffer* source, const uid_document* document, const uid_node_info* node)
{
    const char* name=node->name;
#define VALUE(KEY,DEFAULT) numberValue(document,node->id,KEY,DEFAULT)
    append(source,"  self.control_%s.setTitle(",name);
    stringLiteral(source,textValue(document,node->id,"text.title"));
    append(source,")\n");
#define FLAG(KEY,LABEL,DEFAULT,SETTER) append(source,"  self.control_%s.set" #SETTER "(c_int(%d))\n",name,VALUE(KEY,DEFAULT)!=0);
    UID_WINDOW_FLAGS(FLAG)
#undef FLAG
    append(source,"  self.control_%s.setResizeEdges(c_uint(%u))\n",name,(unsigned)VALUE("behavior.resizeEdges",15));
    const char* separator="";
#define METRIC(KEY,LABEL,STYLE,DEFAULT,MIN,MAX) \
    append(source,"%sc_float(%.9g)",separator,uidWindowMetric(VALUE(KEY,DEFAULT),DEFAULT,MIN)); separator=", ";
#define COLOR(KEY,LABEL,STYLE,DEFAULT) append(source,"%sc_uint(0x%08X)",separator,(unsigned)VALUE(KEY,DEFAULT)); separator=", ";
    append(source,"  self.control_%s.setChrome(",name);
    UID_WINDOW_CHROME(METRIC)
    append(source,")\n  self.control_%s.setIconSize(",name);
    separator="";
    UID_WINDOW_ICON_SIZE(METRIC)
    append(source,")\n  self.control_%s.setMinSize(",name);
    separator="";
    UID_WINDOW_MINIMUM(METRIC)
    append(source,")\n  self.control_%s.setColors(",name);
    separator="";
    UID_WINDOW_COLORS(COLOR)
    append(source,")\n  self.control_%s.setStateColors(",name);
    separator="";
    UID_WINDOW_STATE_COLORS(COLOR)
    append(source,")\n");
#undef COLOR
#undef METRIC
    const char* icon=textValue(document,node->id,"data.iconSource");
    if (*icon) {
        append(source,"  auto icon_crop_%s=xui.Rect()\n",name);
        if (lround(VALUE("icon.w",0))>0 && lround(VALUE("icon.h",0))>0) {
#define CROP(KEY,LABEL,FIELD) append(source,"  icon_crop_%s." #FIELD "=c_int(%ld)\n",name,lround(VALUE(KEY,0)));
            UID_WINDOW_ICON_CROP(CROP)
#undef CROP
        }
        append(source,"  setFormWindowIcon(ui,self.control_%s,assetDirectory,",name);
        stringLiteral(source,icon);
        append(source,",icon_crop_%s)\n",name);
    }
    append(source,"  auto window_client_%s=self.control_%s.getClientWidget() as Widget\n"
                  "  window_client_%s.setLayoutType(xui.XUI_LAYOUT_MANUAL)\n",name,name,name);
#undef VALUE
}

static void emitWindowOriginLayout(source_buffer* source,const uid_document* document,const uid_node_info* window)
{
    uid_node_info node=*window;
    while (node.parent) {
        append(source,"  positionFormWindowAnchor(self.control_%s,c_int(%ld),c_int(%ld))\n",node.name,
               lround(numberValue(document,node.id,"x",0)),lround(numberValue(document,node.id,"y",0)));
        if (uidNodeGet(document,node.parent,&node)!=UID_OK) { source->failed=1; return; }
    }
    append(source,"  assert ui.layout()==0\n");
}

static void emitWindowOriginHost(source_buffer* source,const uid_document* document,
                                 const uid_window_host* host,const char* name,int i,int restore)
{
    uid_node_info owner;
    if (uidNodeGet(document,host->owner,&owner)!=UID_OK) { source->failed=1; return; }
    if (host->dock_id) {
        if (restore)
            append(source,"  restoreFormDockWindow(self.control_%s,c_int(%d),"
                          "origin_state_%s_%d,origin_pane_%s_%d,origin_previous_%s_%d,origin_saved_%s_%d)\n",
                   owner.name,host->index,name,i,name,i,name,i,name,i);
        else
            append(source,"  auto origin_state_%s_%d,origin_pane_%s_%d,origin_previous_%s_%d,origin_saved_%s_%d="
                          "revealFormDockWindow(self.control_%s,c_int(%d))\n",
                   name,i,name,i,name,i,name,i,owner.name,host->index);
        return;
    }
    if (restore) {
        append(source,"  for i in range(0,origin_clients_%s_%d.length)\n"
                      "   auto slot=origin_clients_%s_%d.length-1-i\n"
                      "   assert origin_clients_%s_%d[slot].setVisible(origin_visible_%s_%d[slot])==0\n"
                      "  end\n",name,i,name,i,name,i,name,i);
        return;
    }
    const char* getter=host->kind==UID_SECTION_ACCORDION ? "getClientWidget" : "getPageWidget";
    append(source,"  array<Widget> origin_clients_%s_%d=[",name,i);
    for (int slot=host->first;slot<host->limit;++slot)
        append(source,"%sself.control_%s.%s(c_int(%d)) as Widget",slot==host->first ? "" : ", ",owner.name,getter,slot);
    append(source,"]\n  array<c_int> origin_layout_%s_%d=[",name,i);
    for (int slot=host->first;slot<host->limit;++slot)
        append(source,"%sc_int(%d)",slot==host->first ? "" : ", ",slot==host->index);
    append(source,"]\n  array<c_int> origin_visible_%s_%d=[]\n"
                  "  for i in range(0,origin_clients_%s_%d.length)\n"
                  "   auto client=origin_clients_%s_%d[i]\n"
                  "   origin_visible_%s_%d.push(client.getVisible())\n"
                  "   assert client.setVisible(origin_layout_%s_%d[i])==0\n"
                  "  end\n",name,i,name,i,name,i,name,i,name,i);
}

static void emitWindowOrigin(source_buffer* source,const uid_document* document,const uid_node_info* window)
{
    uid_window_host path[UID_MAX_NODES];
    int count,hasDock=0;
    if (uidWindowHostPath(document,window->id,path,&count)!=UID_OK) { source->failed=1; return; }
    const char* name=window->name;
    for (int i=0;i<count;++i) hasDock|=path[i].dock_id!=0;
    if (hasDock) append(source,"  auto origin_focus_%s=ui.getFocusWidget()\n",name);
    for (int i=count-1;i>=0;--i) emitWindowOriginHost(source,document,&path[i],name,i,0);
    if (count) emitWindowOriginLayout(source,document,window);
    append(source,"  auto origin_%s=self.control_%s.getWorldRect()\n",name,name);
    if (hasDock) {
        uid_node_info node=*window;
        while (node.parent) {
            append(source,"  origin_%s=normalizeFormDockAnchor(origin_%s,self.control_%s,c_int(%ld),c_int(%ld))\n",
                   name,name,node.name,lround(numberValue(document,node.id,"x",0)),lround(numberValue(document,node.id,"y",0)));
            if (uidNodeGet(document,node.parent,&node)!=UID_OK) { source->failed=1; return; }
        }
    }
    for (int i=0;i<count;++i) emitWindowOriginHost(source,document,&path[i],name,i,1);
    if (count) emitWindowOriginLayout(source,document,window);
    if (hasDock)
        append(source,"  if ui.getFocusWidget()!=origin_focus_%s then\n"
                      "   assert restoreFormWindowFocus(ui,origin_focus_%s)==0\n  end\n",name,name);
}

static void emitDockWindowOriginHelpers(source_buffer* source)
{
    append(source,
        "extern \"xuiSetFocusWidget\" @header(\"xge3_runtime.h\") @no_raise "
        "func restoreFormWindowFocus(Context ui,Widget? widget) as c_int\n"
        "// Use the authored manual offsets even if the native layout ran more than once.\n"
        "func normalizeFormDockAnchor(Rect origin,Widget widget,c_int x,c_int y) as Rect\n"
        " auto parent=widget.getParent()\n"
        " if parent!=null and (parent as Widget).getLayoutType()==xui.XUI_LAYOUT_MANUAL then\n"
        "  auto actual=widget.getRect()\n  auto content=(parent as Widget).getContentRect()\n"
        "  auto margin=widget.getMargin()\n"
        "  origin.fX=origin.fX+x+content.fX+margin.fLeft-actual.fX\n"
        "  origin.fY=origin.fY+y+content.fY+margin.fTop-actual.fY\n"
        " end\n return origin\nend\n"
        "func revealFormDockWindow(xui.DockPanel dock,c_int window) as (c_int,c_int,c_int,var)\n"
        " auto _,pane,state,_,region,_,_,closable,dockable,_,_,_,_,_,_,_,_,_,_=dock.getWindowInfo(window)\n"
        " if state==xui.XUI_DOCK_PANEL_WINDOW_DOCKED then\n"
        "  auto previous=dock.getPaneActiveWindow(pane)\n"
        "  if previous!=window then\n   assert dock.setPaneActiveWindow(pane,window)==0\n  end\n"
        "  return state,pane,previous,null\n end\n"
        " auto expanded=dock.getAutoHideExpandedWindow()\n"
        " if state==xui.XUI_DOCK_PANEL_WINDOW_AUTO_HIDE and expanded!=window then\n"
        "  dock.expandAutoHideWindow(window)\n"
        " elseif state==xui.XUI_DOCK_PANEL_WINDOW_HIDDEN then\n"
        "  auto saved=dock.saveState()\n"
        "  if dockable==0 then\n   dock.setWindowFlags(window,closable,c_int(1))\n  end\n"
        "  auto reopened=dock.dockWindow(window,region,xui.XUI_DOCK_PANEL_SIDE_FILL)\n"
        "  assert dock.setPaneActiveWindow(reopened,window)==0\n"
        "  if dockable==0 then\n   dock.setWindowFlags(window,closable,c_int(0))\n  end\n"
        "  return state,pane,expanded,saved\n end\n"
        " return state,pane,expanded,null\nend\n"
        "func restoreFormDockWindow(xui.DockPanel dock,c_int window,c_int state,c_int pane,c_int previous,var saved)\n"
        " if state==xui.XUI_DOCK_PANEL_WINDOW_DOCKED and previous!=window then\n"
        "  assert dock.setPaneActiveWindow(pane,previous)==0\n"
        " elseif state==xui.XUI_DOCK_PANEL_WINDOW_HIDDEN then\n"
        "  dock.loadState(saved)\n"
        "  if previous>=0 then\n   dock.expandAutoHideWindow(previous)\n  end\n"
        " elseif state==xui.XUI_DOCK_PANEL_WINDOW_AUTO_HIDE and previous!=window then\n"
        "  if previous>=0 then\n   dock.expandAutoHideWindow(previous)\n"
        "  else\n   dock.collapseAutoHide()\n  end\n end\nend\n");
}

static void emitWindowStartup(source_buffer* source, const uid_document* document)
{
    append(source,"  assert ui.layout()==0\n");
    /* Capture every origin before promoting an ancestor into the overlay. */
    for (int i=0; i<uidNodeCount(document); ++i) {
        uid_node_info node;
        if (uidNodeAt(document,i,&node)==UID_OK && !strcmp(node.type,"xui.window"))
            emitWindowOrigin(source,document,&node);
    }
    for (int i=0; i<uidNodeCount(document); ++i) {
        uid_node_info node;
        if (uidNodeAt(document,i,&node)!=UID_OK || strcmp(node.type,"xui.window")) continue;
        const char* name=node.name;
        int open=numberValue(document,node.id,"behavior.open",1)!=0 &&
            numberValue(document,node.id,"visible",1)!=0;
        append(source,"  placeFormWindow(ui,self.control_%s,origin_%s)\n",name,name);
        if (open) append(source,"  assert self.control_%s.setOpen(c_int(1))==0\n",name);
        if (numberValue(document,node.id,"behavior.maximized",0)!=0)
            append(source,"  self.control_%s.setMaximized(c_int(1))\n",name);
        if (numberValue(document,node.id,"behavior.collapsed",0)!=0)
            append(source,"  self.control_%s.setCollapsed(c_int(1))\n",name);
        append(source,"  assert self.control_%s.setVisible(c_int(%d))==0\n",
               name,open);
    }
}

static void emitDisplayArtwork(source_buffer* source, const uid_document* document, const uid_node_info* node,
                               int kind, const char* loadImage)
{
    const uid_artwork_fields* fields=uidArtworkFields(kind);
    const char* path=textValue(document,node->id,fields->source);
    if (!*path) return;
    const char* name=node->name;
    static const char* const rectKeys[]={"fX","fY","fW","fH"};
    static const char* const sliceKeys[]={"fLeft","fTop","fRight","fBottom"};
    long crop[4];
    for (int i=0;i<4;++i) crop[i]=lround(numberValue(document,node->id,fields->crop[i],0));
    append(source,"  auto artwork_proxy_%s_%d=ui.proxy()\n  try\n",name,kind);
    append(source,"   auto artwork_%s_%d=%s(artwork_proxy_%s_%d,assetDirectory,",name,kind,loadImage,name,kind);
    stringLiteral(source,path);
    append(source,")\n   if artwork_%s_%d!=null then\n    auto image=artwork_%s_%d as Surface\n    try\n",name,kind,name,kind);
    if (kind!=UID_ARTWORK_IMAGE) {
        append(source,"     auto crop=xui.Rect()\n");
        if (crop[2] && crop[3])
            for (int i=0;i<4;++i) append(source,"     crop.%s=c_int(%ld)\n",rectKeys[i],crop[i]);
    }
    if (kind==UID_ARTWORK_ICON) {
        append(source,"     self.control_%s.setIcon(image,crop,c_float(%.9g))\n",name,numberValue(document,node->id,"metrics.iconSize",0));
    } else if (kind==UID_ARTWORK_PANEL_ICON) {
        append(source,"     self.control_%s.setIcon(image,crop)\n",name);
    } else if (kind==UID_ARTWORK_BREADCRUMB) {
        append(source,"     self.control_%s.setSeparatorIcon(image,crop,c_float(%.9g))\n",
            name,numberValue(document,node->id,"metrics.separatorIconSize",12));
    } else if (kind>=UID_ARTWORK_JOYSTICK_BASE && kind<=UID_ARTWORK_JOYSTICK_RIPPLE) {
        append(source,"     self.control_%s.setSurface(c_int(%d),image,crop)\n",name,kind-UID_ARTWORK_JOYSTICK_BASE);
    } else if (kind==UID_ARTWORK_IMAGE) {
        append(source,"     self.control_%s.setSurface(image)\n",name);
    } else {
        append(source,"     auto edges=xui.Thickness()\n");
        for (int i=0;i<4;++i)
            append(source,"     edges.%s=c_int(%ld)\n",sliceKeys[i],lround(numberValue(document,node->id,fields->slice[i],4)));
        append(source,"     self.control_%s.set%sPatch(image,crop,edges,c_uint(0x%08X),c_int(%ld))\n",name,
            kind==UID_ARTWORK_TRACK ? "Track" : "Fill",(unsigned)numberValue(document,node->id,fields->tint,0xFFFFFFFFu),
            lround(numberValue(document,node->id,fields->mode,0)));
    }
    append(source,"    finally\n     image.close()\n    end\n   end\n  finally\n   artwork_proxy_%s_%d.close()\n  end\n",name,kind);
}

static void emitCanvasRect(source_buffer* source, const char* indent, const char* name, int index,
                           const char* part, const double* values)
{
    static const char* const fields[]={"fX","fY","fW","fH"};
    append(source,"%sauto %s_%s_%d=xui.Rect()\n",indent,part,name,index);
    for (int i=0;i<4;++i)
        append(source,"%s%s_%s_%d.%s=c_int(%ld)\n",indent,part,name,index,fields[i],lround(values[i]));
}

static void emitLabelFields(source_buffer *source,const uid_document *doc,const uid_node_info *node)
{
    const char *name=node->name;
    uid_id id=node->id;
    if (uidLayoutHas(doc,id,"appearance.disabledTextColor"))
        append(source,"  self.control_%s.setDisabledTextColor(c_uint(0x%08X))\n",name,
            (unsigned)numberValue(doc,id,"appearance.disabledTextColor",0x8C9AAFFFu));
#define CHOICE(METHOD,KEY,LABEL,STYLE,DEFAULT,OPTIONS,TYPE) \
    if (uidLayoutHas(doc,id,KEY)) \
        append(source,"  self.control_%s.set" #METHOD "(c_" #TYPE "(%d))\n",name,(int)numberValue(doc,id,KEY,DEFAULT));
#define GAP(METHOD,KEY,LABEL,STYLE) \
    if (uidLayoutHas(doc,id,KEY)) \
        append(source,"  self.control_%s.set" #METHOD "(c_float(%.9g))\n",name,numberValue(doc,id,KEY,0));
    UID_LABEL_CHOICES(CHOICE)
    if (uidLayoutHas(doc,id,"text.underline"))
        append(source,"  self.control_%s.setUnderline(c_int(%d))\n",name,numberValue(doc,id,"text.underline",0)!=0);
    UID_LABEL_GAPS(GAP)
#undef GAP
#undef CHOICE
}

static void emitPanelFields(source_buffer *source,const uid_document *doc,const uid_node_info *node,const char *loadImage)
{
    const char *name=node->name;
    uid_id id=node->id;
#define HAS(KEY) uidLayoutHas(doc,id,KEY)
#define NUM(KEY,INITIAL) numberValue(doc,id,KEY,INITIAL)
#define COLOR(METHOD,KEY,LABEL,STYLE,INITIAL,LEGACY) \
    if (HAS(KEY)) append(source,"  self.control_%s.set" #METHOD "(c_uint(0x%08X))\n",name,(unsigned)NUM(KEY,INITIAL));
    UID_PANEL_COLORS(COLOR)
#undef COLOR
#define METRIC(METHOD,KEY,LABEL,STYLE,INITIAL,LEGACY) \
    if (HAS(KEY)) append(source,"  self.control_%s.set" #METHOD "(c_float(%.9g))\n",name,NUM(KEY,INITIAL));
    UID_PANEL_METRICS(METRIC)
#undef METRIC
    if (HAS("appearance.borderWidth") || HAS("appearance.borderColor"))
        append(source,"  self.control_%s.setBorder(c_float(%.9g),c_uint(0x%08X))\n",name,
            NUM("appearance.borderWidth",1),(unsigned)NUM("appearance.borderColor",0x9EB6D1FFu));
    if (HAS("text.flags"))
        append(source,"  assert self.control_%s.setTitleAlign(c_uint(%u))==0\n",name,(unsigned)NUM("text.flags",UID_PANEL_TITLE_FLAGS));
    if (HAS("behavior.clientClip"))
        append(source,"  assert self.control_%s.setClientClip(c_int(%d))==0\n",name,NUM("behavior.clientClip",1)!=0);
    emitDisplayArtwork(source,doc,node,UID_ARTWORK_PANEL_ICON,loadImage);
#undef NUM
#undef HAS
}

static void emitCanvasCommand(source_buffer* source, const uid_document* document, const uid_node_info* node,
                              const uid_canvas_command* command, int index, const char* loadImage)
{
    const double* p=command->coordinate;
    const char* name=node->name;
    unsigned color=uidCanvasCommandColor(document,node->id,command), flags=uidCanvasCommandFlags(command);
    double width=uidCanvasCommandWidth(document,node->id,command);
    switch (command->kind) {
    case UID_CANVAS_CLEAR:
        append(source,"  assert self.control_%s.clear(c_uint(0x%08X))==0\n",name,color);
        break;
    case UID_CANVAS_POINT:
        append(source,"  assert self.control_%s.drawPoint(c_float(%.9g),c_float(%.9g),c_float(%.9g),c_uint(0x%08X))==0\n",
            name,p[UID_CANVAS_X],p[UID_CANVAS_Y],p[UID_CANVAS_SIZE],color);
        break;
    case UID_CANVAS_LINE:
        append(source,"  assert self.control_%s.drawLine(c_float(%.9g),c_float(%.9g),c_float(%.9g),c_float(%.9g),c_float(%.9g),c_uint(0x%08X))==0\n",
            name,p[UID_CANVAS_X],p[UID_CANVAS_Y],p[UID_CANVAS_X2],p[UID_CANVAS_Y2],width,color);
        break;
    case UID_CANVAS_CLEAR_RECT:
    case UID_CANVAS_RECT:
    case UID_CANVAS_RECT_FILL: {
        const char* method=command->kind==UID_CANVAS_CLEAR_RECT ? "clearRect" : command->kind==UID_CANVAS_RECT ? "drawRectStroke" : "drawRectFill";
        emitCanvasRect(source,"  ",name,index,"draw_bounds",p);
        append(source,"  assert self.control_%s.%s(draw_bounds_%s_%d,",name,method,name,index);
        if (command->kind==UID_CANVAS_RECT) append(source,"c_float(%.9g),",width);
        append(source,"c_uint(0x%08X))==0\n",color);
        break;
    }
    case UID_CANVAS_CIRCLE:
    case UID_CANVAS_CIRCLE_FILL:
        append(source,"  assert self.control_%s.drawCircle%s(c_float(%.9g),c_float(%.9g),c_float(%.9g),",
            name,command->kind==UID_CANVAS_CIRCLE ? "Stroke" : "Fill",p[UID_CANVAS_X],p[UID_CANVAS_Y],p[UID_CANVAS_RADIUS]);
        if (command->kind==UID_CANVAS_CIRCLE) append(source,"c_float(%.9g),",width);
        append(source,"c_uint(0x%08X))==0\n",color);
        break;
    case UID_CANVAS_TRIANGLE:
    case UID_CANVAS_TRIANGLE_FILL: {
        const int vertices[]={UID_CANVAS_X,UID_CANVAS_X2,UID_CANVAS_X3};
        for (int i=0;i<3;++i)
            append(source,"  auto vertex_%s_%d_%d=xui.Vec2()\n  vertex_%s_%d_%d.fX=c_float(%.9g)\n  vertex_%s_%d_%d.fY=c_float(%.9g)\n",
                name,index,i,name,index,i,p[vertices[i]],name,index,i,p[vertices[i]+1]);
        append(source,"  assert self.control_%s.drawTriangle%s(vertex_%s_%d_0,vertex_%s_%d_1,vertex_%s_%d_2,",
            name,command->kind==UID_CANVAS_TRIANGLE ? "Stroke" : "Fill",name,index,name,index,name,index);
        if (command->kind==UID_CANVAS_TRIANGLE) append(source,"c_float(%.9g),",width);
        append(source,"c_uint(0x%08X))==0\n",color);
        break;
    }
    case UID_CANVAS_TEXT:
        if (!command->text) break;
        append(source,"  auto draw_font_%s_%d=ui.getDefaultFont()\n  if draw_font_%s_%d!=null then\n"
            "   auto text_font=draw_font_%s_%d as Font\n   try\n",name,index,name,index,name,index);
        emitCanvasRect(source,"    ",name,index,"draw_bounds",p);
        append(source,"    assert self.control_%s.drawText(text_font,",name);
        stringLiteral(source,command->text);
        append(source,",draw_bounds_%s_%d,c_uint(0x%08X),c_uint(%u))==0\n   finally\n    text_font.close()\n   end\n  end\n",
            name,index,color,flags);
        break;
    case UID_CANVAS_IMAGE:
        if (!command->source) break;
        append(source,"  auto draw_proxy_%s_%d=ui.proxy()\n  try\n   auto draw_asset=%s(draw_proxy_%s_%d,assetDirectory,",
            name,index,loadImage,name,index);
        stringLiteral(source,command->source);
        append(source,")\n   if draw_asset!=null then\n    auto picture=draw_asset as Surface\n    try\n");
        emitCanvasRect(source,"     ",name,index,"draw_bounds",p);
        emitCanvasRect(source,"     ",name,index,"draw_crop",p+UID_CANVAS_SRC_X);
        if (lround(p[UID_CANVAS_SRC_W])==0 || lround(p[UID_CANVAS_SRC_H])==0)
            append(source,"     auto dimensions=draw_proxy_%s_%d.surfaceDesc(picture)\n"
                "     draw_crop_%s_%d.fX=c_int(0)\n     draw_crop_%s_%d.fY=c_int(0)\n"
                "     draw_crop_%s_%d.fW=dimensions.iWidth\n     draw_crop_%s_%d.fH=dimensions.iHeight\n",
                name,index,name,index,name,index,name,index,name,index);
        append(source,"     assert self.control_%s.drawSurface(picture,draw_crop_%s_%d,draw_bounds_%s_%d,c_uint(0x%08X),c_uint(%u))==0\n"
            "    finally\n     picture.close()\n    end\n   end\n  finally\n   draw_proxy_%s_%d.close()\n  end\n",
            name,name,index,name,index,color,flags,name,index);
        break;
    default: source->failed=1; break;
    }
}

static int canvasCommands(const uid_document* document, uid_id id, uid_canvas_commands* commands)
{
    uid_value value;
    int result=uidGetProperty(document,id,"data.commands",&value);
    return result==UID_OK ? uidCanvasCommandsRead(value.text,commands) : result;
}

static void emitChartPoints(source_buffer* source, const uid_chart_data* data, const uid_chart_series* series,
                            const char* name, int index, uint32_t color)
{
    static const char* const names[]={"xs","ys","values","labels","colors"};
    static const char* const types[]={"c_double","c_double","c_double","string?","c_uint"};
    int count=0;
    for (int i=0;i<data->point_count;++i) count+=data->points[i].series==series->id;
    if (!count) return;
    for (int col=0;col<5;++col) {
        append(source,"  array<%s> %s_%s_%d=[",types[col],names[col],name,index);
        int wrote=0;
        for (int i=0;i<data->point_count;++i) {
            const uid_chart_point* point=&data->points[i];
            if (point->series!=series->id) continue;
            if (wrote++) append(source,", ");
            if (col<3) {
                double value=col==0 ? point->x : col==1 || !point->has_value ? point->y : point->value;
                append(source,"c_double(%.17g)",value);
            } else if (col==3) {
                if (point->label) stringLiteral(source,point->label);
                else append(source,"null");
            } else append(source,"c_uint(0x%08X)",(unsigned)(point->has_color ? point->color : color));
        }
        append(source,"]\n");
    }
    append(source,"  setFormChartPoints(self.control_%s,series_%s_%d",name,name,index);
    for (int col=0;col<5;++col) append(source,",%s_%s_%d",names[col],name,index);
    append(source,")\n");
}

static void emitChartSeries(source_buffer* source, const uid_chart_data* data, const uid_chart_style* style,
                            const char* name, int index)
{
    const uid_chart_series* series=&data->series[index];
    int type=series->type ? series->type : style->seriesType;
    uint32_t color=uidChartSeriesColor(style,series);
    append(source,"  auto series_%s_%d=self.control_%s.addSeries(c_int(%d),",name,index,name,type);
    stringLiteral(source,series->name ? series->name : "");
    append(source,")\n");
    emitChartPoints(source,data,series,name,index,color);
    append(source,"  self.control_%s.setSeriesColor(series_%s_%d,c_uint(0x%08X))\n",name,name,index,(unsigned)color);
    append(source,"  self.control_%s.setSeriesVisible(series_%s_%d,c_int(%d))\n",name,name,index,series->visible);
    if (series->symbol==UID_CHART_SYMBOL_HIDDEN)
        append(source,"  self.control_%s.setSeriesSymbol(series_%s_%d,xui.XUI_CHART_SYMBOL_NONE)\n",
            name,name,index);
    else if (series->symbol)
        append(source,"  self.control_%s.setSeriesSymbol(series_%s_%d,c_int(%d))\n",name,name,index,series->symbol);
    if (series->symbol_size>0)
        append(source,"  self.control_%s.setSeriesSymbolSize(series_%s_%d,c_float(%.9g))\n",name,name,index,series->symbol_size);
    if (type==XUI_CHART_SERIES_LINE) {
        append(source,"  self.control_%s.setSeriesAreaFill(series_%s_%d,c_int(%d),c_uint(0x%08X))\n",
            name,name,index,series->fill,(unsigned)(series->has_fill_color ? series->fill_color : color));
        append(source,"  self.control_%s.setSeriesSmooth(series_%s_%d,c_int(%d))\n",name,name,index,series->smooth);
        if (series->dash_count) {
            append(source,"  array<c_float> dash_%s_%d=[",name,index);
            for (int i=0;i<series->dash_count;++i) append(source,"%sc_float(%.9g)",i ? ", " : "",series->dash[i]);
            append(source,"]\n  setFormChartDash(self.control_%s,series_%s_%d,dash_%s_%d)\n",name,name,index,name,index);
        }
    } else if (type==XUI_CHART_SERIES_SCATTER) {
        if (series->radius_min>0 && series->radius_max>=series->radius_min)
            append(source,"  self.control_%s.setSeriesValueRadius(series_%s_%d,c_float(%.9g),c_float(%.9g))\n",
                name,name,index,series->radius_min,series->radius_max);
        if (series->has_value_min_color || series->has_value_max_color)
            append(source,"  self.control_%s.setSeriesValueColor(series_%s_%d,c_uint(0x%08X),c_uint(0x%08X))\n",
                name,name,index,(unsigned)(series->has_value_min_color ? series->value_min_color : color),
                (unsigned)(series->has_value_max_color ? series->value_max_color : color));
    }
}

static void emitChart(source_buffer* source, const uid_document* document, const uid_node_info* node)
{
    uid_chart_data data;
    if (uidChartDataGet(document,node->id,&data)!=UID_OK) { source->failed=1; return; }
    uid_chart_style s=uidChartStyle(document,node->id);
    const char* name=node->name;
    append(source,"  self.control_%s.setColors(c_uint(0x%08X),c_uint(0x%08X),c_uint(0x%08X),c_uint(0x%08X),c_uint(0x%08X),c_uint(0x%08X),c_uint(0x%08X))\n",
        name,s.backgroundColor,s.plotColor,s.gridColor,s.axisColor,s.textColor,s.tooltipColor,s.tooltipTextColor);
#define SET(NAME,FIELD) append(source,"  self.control_%s.set" #NAME "(c_int(%d))\n",name,s.FIELD);
    SET(XAxis,xAxis) SET(YAxis,yAxis) SET(BarMode,barMode) SET(BarDirection,barDirection)
    SET(PieMode,pieMode) SET(LegendVisible,legendVisible) SET(TooltipVisible,tooltipVisible) SET(LodThreshold,lodThreshold)
#undef SET
    append(source,"  self.control_%s.setPieInnerRadius(c_float(%.9g))\n  auto padding_%s=xui.Thickness()\n",name,s.pieInnerRadius,name);
#define PAD(FIELD,...) append(source,"  padding_%s." #FIELD "=c_int(%ld)\n",name,lround(s.padding.FIELD));
    UID_CHART_PADDING(PAD)
#undef PAD
    append(source,"  self.control_%s.setPadding(padding_%s)\n",name,name);
    if (s.useViewRange && uidChartRangeValid(0,(double[]){s.minX,s.maxX,s.minY,s.maxY}))
        append(source,"  self.control_%s.setViewRange(c_double(%.17g),c_double(%.17g),c_double(%.17g),c_double(%.17g))\n",
            name,s.minX,s.maxX,s.minY,s.maxY);
    if (s.useBrushRange && uidChartRangeValid(1,(double[]){s.brushMinX,s.brushMaxX,s.brushMinY,s.brushMaxY}))
        append(source,"  self.control_%s.setBrushRange(c_double(%.17g),c_double(%.17g),c_double(%.17g),c_double(%.17g))\n",
            name,s.brushMinX,s.brushMaxX,s.brushMinY,s.brushMaxY);
    for (int i=0;i<data.series_count;++i) emitChartSeries(source,&data,&s,name,i);
    append(source,"  self.control_%s.setAnimation(c_int(%d),c_float(%.9g))\n",name,s.animation,s.animationDuration);
    uidChartDataClear(&data);
}

static const char* const barColumns[]={"texts","types","states","values","tooltips","groups","icons","crops",
                                     "sections","widths","flex","minimum","maximum","progress"};
enum { BAR_TEXT, BAR_TYPE, BAR_STATE, BAR_VALUE, BAR_TOOLTIP, BAR_GROUP, BAR_ICON, BAR_CROP, BAR_SECTION,
       BAR_WIDTH, BAR_FLEX, BAR_MIN, BAR_MAX, BAR_PROGRESS };

static int barItems(const uid_document* document, const uid_node_info* node, int kind, uid_bar_items* items)
{
    uid_value value;
    int result=uidGetProperty(document,node->id,"data.items",&value);
    return result ? result : uidBarItemsRead(value.text,kind,items);
}

static void emitBarColumn(source_buffer* source, const uid_bar_items* items, const char* name, int column)
{
    const char* type=column==BAR_TEXT || column==BAR_TOOLTIP ? "string?" : column==BAR_STATE ? "c_uint" :
        column==BAR_ICON ? "Surface?" : column==BAR_CROP ? "xui.Rect" :
        column>=BAR_WIDTH ? "c_float" : "c_int";
    append(source,"  array<%s> %s_%s=[",type,barColumns[column],name);
    for (int i=0;i<items->count;++i) {
        const uid_bar_item* item=&items->items[i];
        if (i) append(source,", ");
        switch (column) {
        case BAR_TEXT:
        case BAR_TOOLTIP: {
            const char* text=column==BAR_TEXT ? item->text : item->tooltip;
            if (text) stringLiteral(source,text);
            else append(source,"null");
            break;
        }
        case BAR_ICON: append(source,"null"); break;
        case BAR_CROP: append(source,"xui.Rect()"); break;
        case BAR_STATE: append(source,"c_uint(%d)",(item->enabled ? 1 : 0)|(item->flag ? 2 : 0)); break;
        case BAR_TYPE: append(source,"c_int(%d)",item->type); break;
        case BAR_VALUE: append(source,"c_int(%d)",item->value); break;
        case BAR_GROUP: append(source,"c_int(%d)",item->group); break;
        case BAR_SECTION: append(source,"c_int(%d)",item->section); break;
        case BAR_WIDTH: append(source,"c_float(%.9g)",item->width); break;
        case BAR_FLEX: append(source,"c_float(%.9g)",item->flex); break;
        case BAR_MIN: append(source,"c_float(%.9g)",item->minimum); break;
        case BAR_MAX: append(source,"c_float(%.9g)",item->maximum); break;
        case BAR_PROGRESS: append(source,"c_float(%.9g)",item->progress); break;
        }
    }
    append(source,"]\n");
}

static void emitToolbarIcon(source_buffer* source, const uid_bar_item* item, const char* name, int index, const char* loadImage)
{
    append(source,"  auto icon_proxy_%s_%d=ui.proxy()\n  try\n   auto loaded=%s(icon_proxy_%s_%d,assetDirectory,",
        name,index,loadImage,name,index);
    stringLiteral(source,item->icon);
    append(source,")\n   if loaded!=null then\n    auto icon=loaded as Surface\n    try\n     auto sourceRect=xui.Rect()\n");
    if (item->w>0 && item->h>0)
        append(source,"     sourceRect.fX=c_int(%ld)\n     sourceRect.fY=c_int(%ld)\n     sourceRect.fW=c_int(%ld)\n     sourceRect.fH=c_int(%ld)\n",
            lround(item->x),lround(item->y),lround(item->w),lround(item->h));
    append(source,"     self.control_%s.setItemIcon(c_int(%d),icon,sourceRect)\n"
        "    finally\n     icon.close()\n    end\n   end\n  finally\n   icon_proxy_%s_%d.close()\n  end\n",name,index,name,index);
}

static void emitBar(source_buffer* source, const uid_document* document, const uid_node_info* node, int kind,
                    const char* loadImage)
{
    uid_bar_items items;
    if (barItems(document,node,kind,&items)!=UID_OK) { source->failed=1; return; }
    const char* name=node->name;
    const int toolbar[]={BAR_TEXT,BAR_TOOLTIP,BAR_TYPE,BAR_STATE,BAR_VALUE,BAR_GROUP,BAR_ICON,BAR_CROP};
    const int status[]={BAR_TEXT,BAR_TYPE,BAR_SECTION,BAR_STATE,BAR_VALUE,BAR_WIDTH,BAR_FLEX,BAR_MIN,BAR_MAX,BAR_PROGRESS};
    int tool=kind==UID_BAR_TOOLBAR;
    const int* columns=tool ? toolbar : status;
    int count=tool ? 8 : 10;
    if (items.count) {
        for (int i=0;i<count;++i) emitBarColumn(source,&items,name,columns[i]);
        append(source,"  self.control_%s.setItemsColumns(",name);
        for (int i=0;i<count;++i) append(source,"%s%s_%s",i ? ", " : "",barColumns[columns[i]],name);
        append(source,")\n");
        for (int i=0;tool && i<items.count;++i)
            if (items.items[i].icon) emitToolbarIcon(source,&items.items[i],name,i,loadImage);
    }
    uidBarItemsClear(&items);
    const char* record=tool ? "Toolbar" : "Statusbar";
    append(source,"  auto metrics_%s=xui.%sMetrics()\n  auto colors_%s=xui.%sColors()\n",name,record,name,record);
#define BAR_METRIC(FIELD,KEY,LABEL,STYLE,DEFAULT,MIN) \
    append(source,"  metrics_%s." #FIELD "=c_float(%.9g)\n",name,numberValue(document,node->id,KEY,DEFAULT));
#define BAR_COLOR(FIELD,KEY,LABEL,STYLE,DEFAULT) \
    append(source,"  colors_%s." #FIELD "=c_uint(0x%08X)\n",name,(unsigned)numberValue(document,node->id,KEY,DEFAULT));
    if (tool) {
        append(source,"  metrics_%s.iOrientation=c_int(%d)\n",name,(int)numberValue(document,node->id,"behavior.orientation",0));
        UID_TOOLBAR_METRICS(BAR_METRIC) UID_TOOLBAR_COLORS(BAR_COLOR)
    } else {
        UID_STATUSBAR_METRICS(BAR_METRIC) UID_STATUSBAR_COLORS(BAR_COLOR)
    }
#undef BAR_COLOR
#undef BAR_METRIC
    append(source,"  self.control_%s.setMetrics(metrics_%s)\n  self.control_%s.setColors(colors_%s)\n",name,name,name,name);
    if (tool)
        append(source,"  self.control_%s.setOverflow(c_int(%d),metrics_%s.fOverflowSize)\n",
            name,numberValue(document,node->id,"behavior.overflow",1)!=0,name);
    if (numberValue(document,node->id,"data.hoverIndex",-1)>=0)
        append(source,"  assert self.control_%s.setHoverIndex(c_int(%ld))==0\n",name,lround(numberValue(document,node->id,"data.hoverIndex",-1)));
}

static void emitMenuBranch(source_buffer* source, const uid_menu_data* data, const char* name, int parent)
{
    for (int i=0;i<data->count;++i) {
        const uid_menu_item* item=&data->items[i];
        if (item->parent==parent && item->type==XUI_MENU_ITEM_SUBMENU && uidMenuChildren(data,item->id))
            emitMenuBranch(source,data,name,item->id);
    }
    char target[UID_ID_CAPACITY+40];
    if (parent) {
        snprintf(target,sizeof(target),"menu_%s_%d",name,parent);
        append(source,"  auto %s=ui.menuNative()\n",target);
    } else snprintf(target,sizeof(target),"self.control_%s",name);
    for (int i=0;i<data->count;++i) {
        const uid_menu_item* item=&data->items[i];
        if (item->parent!=parent) continue;
        append(source,"  %s.addItem(",target);
        stringLiteral(source,item->text ? item->text : "");
        append(source,", ");
        if (item->shortcut) stringLiteral(source,item->shortcut);
        else append(source,"null");
        append(source,", c_int(%d), c_uint(%u), c_int(%d), c_int(%d)",
            item->type,uidMenuState(item),item->value,item->icon);
        if (item->type==XUI_MENU_ITEM_SUBMENU && uidMenuChildren(data,item->id))
            append(source,", menu_%s_%d",name,item->id);
        append(source,")\n");
    }
}

static int emitMenuBarItems(source_buffer* source, const uid_menu_data* data, const char* name)
{
    int count=uidMenuChildren(data,0);
    if (!count) return 0;
    int hasDropdown=0;
    for (int i=0;i<data->count;++i) {
        const uid_menu_item* item=&data->items[i];
        if (!item->parent && uidMenuChildren(data,item->id)) {
            emitMenuBranch(source,data,name,item->id);
            hasDropdown=1;
        }
    }
    append(source,"  self.control_%s.setItemsColumns(",name);
    for (int field=0;field<5;++field) {
        append(source,field ? ", [" : "[");
        int row=0;
        for (int i=0;i<data->count;++i) {
            const uid_menu_item* item=&data->items[i];
            if (item->parent) continue;
            if (row++) append(source,", ");
            if (field==0) stringLiteral(source,item->text ? item->text : "");
            else if (field==1) append(source,"c_int(%d)",item->enabled);
            else if (field==2) append(source,"c_int(%d)",item->value);
            else if (field==3) append(source,"c_int(%d)",item->mnemonic);
            else if (uidMenuChildren(data,item->id)) append(source,"menu_%s_%d",name,item->id);
            else append(source,"null");
        }
        append(source,"]");
    }
    append(source,")\n");
    return hasDropdown;
}

static int emitAuthoredFont(source_buffer *,const uid_document *,const uid_node_info *,const char *);

static void emitMenuPopupStyle(source_buffer* source,const uid_document* document,const uid_node_info* node,
                               int kind,const char* metrics,const char* colors)
{
    append(source,"  auto %s_%s=xui.MenuMetrics()\n  auto %s_%s=xui.MenuColors()\n",metrics,node->name,colors,node->name);
#define METRIC(FIELD,KEY,LABEL,STYLE,DEFAULT,MIN) \
    append(source,"  %s_%s." #FIELD "=c_float(%.9g)\n",metrics,node->name,uidMenuPopupValue(document,node->id,kind,KEY,DEFAULT));
#define COLOR(FIELD,KEY,LABEL,STYLE,DEFAULT) \
    append(source,"  %s_%s." #FIELD "=c_uint(0x%08X)\n",colors,node->name,(unsigned)uidMenuPopupValue(document,node->id,kind,KEY,DEFAULT));
    UID_MENU_METRICS(METRIC) UID_MENU_COLORS(COLOR)
#undef COLOR
#undef METRIC
}

static int generatedMenuBranch(const uid_menu_data* data,const uid_menu_item* item,int kind)
{
    return (item->type==XUI_MENU_ITEM_SUBMENU || (kind==UID_MENU_BAR && !item->parent)) &&
        uidMenuChildren(data,item->id);
}

static void emitMenu(source_buffer* source, const uid_document* document, const uid_node_info* node, int kind)
{
    uid_menu_data data;
    if (uidMenuDataGet(document,node->id,kind,&data)!=UID_OK) { source->failed=1; return; }
    const char* name=node->name;
    int hasSubmenus=1;
    if (kind==UID_MENU_BAR) hasSubmenus=emitMenuBarItems(source,&data,name);
    else emitMenuBranch(source,&data,name,0);
    if (kind==UID_MENU_BAR) {
        append(source,"  auto metrics_%s=xui.MenubarMetrics()\n  auto colors_%s=xui.MenubarColors()\n",name,name);
#define MENU_METRIC(FIELD,KEY,LABEL,STYLE,DEFAULT,MIN) \
        append(source,"  metrics_%s." #FIELD "=c_float(%.9g)\n",name,numberValue(document,node->id,KEY,DEFAULT));
#define MENU_COLOR(FIELD,KEY,LABEL,STYLE,DEFAULT) \
        append(source,"  colors_%s." #FIELD "=c_uint(0x%08X)\n",name,(unsigned)numberValue(document,node->id,KEY,DEFAULT));
        UID_MENUBAR_METRICS(MENU_METRIC) UID_MENUBAR_COLORS(MENU_COLOR)
#undef MENU_COLOR
#undef MENU_METRIC
    } else {
        emitMenuPopupStyle(source,document,node,kind,"metrics","colors");
    }
    append(source,"  self.control_%s.setMetrics(metrics_%s)\n  self.control_%s.setColors(colors_%s)\n",name,name,name,name);
    append(source,"  assert self.control_%s.setHoverIndex(c_int(%d))==0\n",name,
        (int)numberValue(document,node->id,"data.hoverIndex",-1));
    if (hasSubmenus) {
        const char* metrics="metrics";
        const char* colors="colors";
        if (kind==UID_MENU_BAR) {
            metrics="dropdownMetrics";
            colors="dropdownColors";
            emitMenuPopupStyle(source,document,node,kind,metrics,colors);
        }
        for (int i=0;i<data.count;++i) {
            const uid_menu_item *item=&data.items[i];
            if (!generatedMenuBranch(&data,item,kind)) continue;
            append(source,"  menu_%s_%d.setMetrics(%s_%s)\n  menu_%s_%d.setColors(%s_%s)\n",
                   name,item->id,metrics,name,name,item->id,colors,name);
        }
    }
    if (emitAuthoredFont(source,document,node,"authoredFont_")) {
        append(source,"  if authoredFont_%s!=null then\n   auto fileFont=authoredFont_%s as Font\n"
                      "   try\n    self.control_%s.setFont(fileFont)\n",name,name,name);
        for (int i=0;i<data.count;++i) {
            const uid_menu_item *item=&data.items[i];
            if (generatedMenuBranch(&data,item,kind))
                append(source,"    menu_%s_%d.setFont(fileFont)\n",name,item->id);
        }
        append(source,"   finally\n    fileFont.close()\n   end\n  end\n");
    }
    uidMenuDataClear(&data);
}

static int emitAuthoredFont(source_buffer *source,const uid_document *doc,const uid_node_info *node,const char *prefix)
{
    if (!uidCommonFontAuthored(doc,node->id)) return 0;
    const char *file=textValue(doc,node->id,"font.path");
    append(source,"  auto %s%s=loadFormControlFont(ui,%s,",prefix,node->name,*file ? "assetDirectory" : "\".\"");
    stringLiteral(source,file);
    append(source,",");
    stringLiteral(source,textValue(doc,node->id,"font.name"));
    append(source,",c_float(%.9g),c_uint(%u))\n",numberValue(doc,node->id,"font.size",13),uidCommonFontFormat(doc,node->id));
    return 1;
}

static void emitFontClose(source_buffer *source,const char *prefix,const char *name,int inFinally)
{
    const char *indent=inFinally ? " " : "";
    append(source,"  %sif %s%s!=null then\n   %sauto usedFont=%s%s as Font\n   %susedFont.close()\n  %send\n",
        indent,prefix,name,indent,prefix,name,indent,indent);
}

static void emitCommonInline(source_buffer *source,const char *widget,const char *name,
                             const uid_common_rows *rows,const char *indent)
{
    const char *const types[]={"c_uint","string?","c_uint","c_int","c_int","c_float","c_uint","string?"};
    const char *const fields[]={"ids","names","dirty","types","ints","numbers","colors","texts"};
    for (int field=0;field<8;++field) {
        append(source,"%sarray<%s> style_%s_%s=[",indent,types[field],fields[field],name);
        for (int i=0;i<rows->count;++i) {
            const uid_common_row *row=&rows->items[i];
            if (i) append(source,", ");
            switch (field) {
            case 0: append(source,"c_uint(0)"); break;
            case 1: stringLiteral(source,row->name); break;
            case 2: append(source,"c_uint(%u)",(unsigned)row->flags); break;
            case 3: append(source,"c_int(%d)",row->type); break;
            case 4: append(source,"c_int(%d)",(row->type==XUI_STYLE_VALUE_INT || row->type==XUI_STYLE_VALUE_BOOL) ?
                (int)row->number : 0); break;
            case 5: append(source,"c_float(%.9g)",row->type==XUI_STYLE_VALUE_FLOAT ? row->number : 0); break;
            case 6: append(source,"c_uint(0x%08X)",row->type==XUI_STYLE_VALUE_COLOR ? (unsigned)row->number : 0); break;
            default:
                if (row->text) stringLiteral(source,row->text);
                else append(source,"null");
            }
        }
        append(source,"]\n");
    }
    append(source,"%s%s.setInlineStyle(",indent,widget);
    for (int i=0;i<8;++i) append(source,"%sstyle_%s_%s",i ? ", " : "",fields[i],name);
    append(source,")\n");
}

static void emitCacheStateHelper(source_buffer *source)
{
    append(source,
        "\nfunc formHasCacheState(array<c_uint> ids,c_uint id) as bool\n"
        " for i in range(0,ids.length)\n"
        "  if ids[i]==id then\n   return true\n  end\n"
        " end\n return false\nend\n"
        "\nfunc applyFormCacheStates(Widget widget,array<int> slots,array<c_uint> ids,int minimumCount,bool keepNativeCount=true)\n"
        " int nativeCount=int(widget.getCacheStateCount())\n"
        " int count=minimumCount\n"
        " if keepNativeCount and nativeCount>count then\n  count=nativeCount\n end\n"
        " if count!=nativeCount then\n  assert widget.setCacheStateCount(c_int(count))==0\n end\n"
        " array<c_uint> before=[]\n array<c_uint> wanted=[]\n"
        " for slot in range(0,count)\n"
        "  auto id=widget.getCacheStateId(c_int(slot))\n"
        "  before.push(id)\n  wanted.push(id)\n end\n"
        " for row in range(0,slots.length)\n  wanted[slots[row]]=ids[row]\n end\n"
        " // Authored IDs take precedence when an inherited slot would collide.\n"
        " auto available=c_uint(count)\n"
        " for row in range(0,slots.length)\n"
        "  for slot in range(0,count)\n"
        "   if slot!=slots[row] and wanted[slot]==ids[row] then\n"
        "    while formHasCacheState(wanted,available)\n     available=c_uint(available+1)\n    end\n"
        "    wanted[slot]=available\n    available=c_uint(available+1)\n   end\n"
        "  end\n end\n"
        " // Use unused IDs temporarily so two slots can swap values.\n"
        " auto spare=c_uint(0xFFFFFFFF)\n"
        " for slot in range(0,count)\n"
        "  if before[slot]!=wanted[slot] then\n"
        "   while formHasCacheState(before,spare) or formHasCacheState(wanted,spare)\n"
        "    spare=c_uint(spare-1)\n   end\n"
        "   widget.setCacheStateId(c_int(slot),spare)\n   spare=c_uint(spare-1)\n  end\n"
        " end\n"
        " for slot in range(0,count)\n"
        "  if before[slot]!=wanted[slot] then\n"
        "   widget.setCacheStateId(c_int(slot),wanted[slot])\n  end\n"
        " end\nend\n");
}

static void emitCommonInput(source_buffer *source,const uid_document *doc,uid_id id,
                            const char *widget,const char *focus,const char *indent,int legacySplitFocus)
{
#define INPUT(KEY,LABEL,KIND,DEF,MIN,MAX,METHOD,STATUS,FOCUS) \
    { \
        const char *target=FOCUS && !(legacySplitFocus && !strcmp(KEY,"common.focusable")) ? focus : widget; \
        if (target && uidLayoutHas(doc,id,KEY)) \
            append(source,STATUS ? "%sassert %s.set" #METHOD "(c_int(%d))==0\n" : \
                "%s%s.set" #METHOD "(c_int(%d))\n",indent,target,(int)numberValue(doc,id,KEY,DEF)); \
    }
    UID_COMMON_INPUT(INPUT)
#undef INPUT
    if (focus && uidLayoutHas(doc,id,"common.imeMode"))
        append(source,"%s%s.setImeMode(c_int(%d))\n",indent,focus,(int)numberValue(doc,id,"common.imeMode",2));
}

static void emitCommonProperties(source_buffer *source,const uid_document *doc,uid_id id,
                                 const char *widget,const char *focus,const char *name,const char *indent)
{
    if (!uidCommonUses(doc,id)) return;
#define HAS(KEY) uidLayoutHas(doc,id,KEY)
#define N(KEY,DEF) numberValue(doc,id,KEY,DEF)
    emitCommonInput(source,doc,id,widget,focus,indent,!focus && source->version>=FORM_BEFORE_SPLIT_FOCUSABLE);
    if (uidCommonHasTooltip(doc,id)) {
        const char *text=textValue(doc,id,"common.tooltipText");
        if (*text) {
            xui_tooltip_desc_t t=uidCommonTooltip(doc,id,1);
            append(source,"%sauto tip_%s=xui.TooltipPlacement()\n",indent,name);
            append(source,"%stip_%s.iAnchor=c_int(%d)\n%stip_%s.bCustomAnchorRect=c_int(%d)\n",
                indent,name,t.iAnchor,indent,name,t.bCustomAnchorRect);
            append(source,"%stip_%s.fOffsetX=c_float(%.9g)\n%stip_%s.fOffsetY=c_float(%.9g)\n"
                "%stip_%s.fDelay=c_float(%.9g)\n%stip_%s.bFollowCursor=c_int(%d)\n",
                indent,name,t.fOffsetX,indent,name,t.fOffsetY,indent,name,t.fDelay,indent,name,t.bFollowCursor);
            if (t.bCustomAnchorRect) {
                append(source,"%sauto tip_rect_%s=xui.Rect()\n",indent,name);
                append(source,"%stip_rect_%s.fX=c_int(%d)\n%stip_rect_%s.fY=c_int(%d)\n"
                    "%stip_rect_%s.fW=c_int(%d)\n%stip_rect_%s.fH=c_int(%d)\n%stip_%s.tAnchorRect=tip_rect_%s\n",
                    indent,name,t.tAnchorRect.fX,indent,name,t.tAnchorRect.fY,
                    indent,name,t.tAnchorRect.fW,indent,name,t.tAnchorRect.fH,indent,name,name);
            }
            append(source,"%s%s.setTooltipText(",indent,widget);
            stringLiteral(source,text);
            append(source,",tip_%s)\n",name);
        } else append(source,"%sassert %s.clearTooltip()==0\n",indent,widget);
    }
    if (HAS("style.name")) {
        append(source,"%s%s.setStyleName(",indent,widget);
        stringLiteral(source,textValue(doc,id,"style.name"));
        append(source,")\n");
    }
    static const char *const groups[]={"style.classes","style.inlineProperties","cache.stateIds"};
    for (int kind=0;kind<3;++kind) {
        if (!HAS(groups[kind]) && (kind!=UID_COMMON_CACHE || !HAS("cache.stateCount"))) continue;
        uid_value value;
        uid_common_rows rows;
        if (uidGetProperty(doc,id,groups[kind],&value)!=UID_OK || uidCommonRowsRead(value.text,kind,&rows)!=UID_OK) {
            source->failed=1; return;
        }
        if (kind==UID_COMMON_CLASSES) {
            append(source,"%s%s.clearStyleClasses()\n",indent,widget);
            for (int i=0;i<rows.count;++i) {
                append(source,"%s%s.addStyleClass(",indent,widget);
                stringLiteral(source,rows.items[i].name);
                append(source,")\n");
            }
        } else if (kind==UID_COMMON_STYLES) emitCommonInline(source,widget,name,&rows,indent);
        else {
            int count=uidCommonCacheCount(doc,id,&rows,0);
            if (rows.count) {
                append(source,"%sapplyFormCacheStates(%s,[",indent,widget);
                for (int i=0;i<rows.count;++i)
                    append(source,"%s%d",i ? ", " : "",rows.items[i].index);
                append(source,"],[");
                for (int i=0;i<rows.count;++i)
                    append(source,"%sc_uint(%.0f)",i ? ", " : "",rows.items[i].number);
                append(source,"],minimumCount=%d%s)\n",count,
                    N("cache.stateCount",0)>0 ? ",keepNativeCount=false" : "");
            } else if (count) append(source,"%sassert %s.setCacheStateCount(c_int(%d))==0\n",indent,widget,count);
        }
        uidCommonRowsClear(&rows);
    }
    if (uidCommonHasCache(doc,id)) {
        append(source,"%sauto cache_%s=%s.getCachePolicy()\n",indent,name,widget);
#define FIELD(KEY,MEMBER,CTYPE,XLTYPE,VALUE) \
        if (HAS(KEY)) append(source,"%scache_%s." #MEMBER "=" #XLTYPE "(%.0f)\n",indent,name,N(KEY,0));
        UID_CACHE_FIELDS(FIELD)
#undef FIELD
        uid_cache_flag_overrides flags=uidCommonCacheFlags(doc,id);
        if (flags.mask) append(source,"%scache_%s.iFlags=(cache_%s.iFlags & c_uint(0x%08X)) | c_uint(0x%08X)\n",
            indent,name,name,(unsigned)~flags.mask,(unsigned)flags.values);
        append(source,"%s%s.setCachePolicy(cache_%s)\n",indent,widget,name);
    }
    if (HAS("style.stateId")) append(source,"%s%s.setStateId(c_uint(%.0f))\n",indent,widget,N("style.stateId",0));
#undef HAS
#undef N
}

static void emitSplitFocus(source_buffer *source,const uid_document *doc,const uid_node_info *node)
{
    int legacy=source->version>=FORM_BEFORE_SPLIT_FOCUSABLE;
    if (!uidLayoutHas(doc,node->id,"common.tabStop") && !uidLayoutHas(doc,node->id,"common.tabIndex") &&
        !uidLayoutHas(doc,node->id,"common.imeMode") && (legacy || !uidLayoutHas(doc,node->id,"common.focusable"))) return;
    const char *name=node->name;
    char divider[UID_ID_CAPACITY+16];
    snprintf(divider,sizeof(divider),"divider_%s",name);
    append(source,"  auto part_%s=self.control_%s.getFirstChild()\n  while part_%s!=null\n",name,name,name);
    append(source,"   auto %s=part_%s as Widget\n   bool isPane_%s=false\n",divider,name,name);
    append(source,"   for i in range(0,int(self.control_%s.getPaneCount()))\n",name);
    append(source,"    if (self.control_%s.getPaneWidget(c_int(i)) as Widget)==%s then\n     isPane_%s=true\n     break\n    end\n   end\n",
           name,divider,name);
    append(source,"   if !isPane_%s then\n",name);
    emitCommonInput(source,doc,node->id,NULL,divider,"    ",legacy);
    append(source,"   end\n   part_%s=%s.getNextSibling()\n  end\n",name,divider);
}

static void emitManagedCommon(source_buffer *source,const uid_document *doc,const uid_node_info *node,const char *accessor)
{
    if (!uidCommonUses(doc,node->id)) return;
    char widget[UID_ID_CAPACITY+24],suffix[UID_ID_CAPACITY+16],input[UID_ID_CAPACITY+24];
    snprintf(widget,sizeof(widget),"common_widget_%s",node->name);
    snprintf(suffix,sizeof(suffix),"control_%s",node->name);
    if (accessor)
        append(source,"  auto %s=self.control_%s.%s() as Widget\n",widget,node->name,accessor);
    else
        append(source,"  Widget %s=self.control_%s\n",widget,node->name);
    const char *focus=widget;
    const char *part=uidCommonFocusAccessor(doc,node->id);
    int tablePart=part && !strcmp(part,"getTableView");
    int split=source->version<FORM_BEFORE_SPLIT_FOCUS && uidCommonUsesSplitDividers(doc,node->id);
    if (part && !(tablePart && source->version>=FORM_BEFORE_TABLE_FOCUS) && uidCommonHasFocus(doc,node->id)) {
        snprintf(input,sizeof(input),"focus_%s_%s",tablePart ? "view" : "input",node->name);
        append(source,"  auto %s=self.control_%s.%s() as Widget\n",input,node->name,part);
        focus=input;
    }
    emitCommonProperties(source,doc,node->id,widget,split ? NULL : focus,suffix,"  ");
    if (split) emitSplitFocus(source,doc,node);
}


static void emitToast(source_buffer* source, const uid_document* document, const uid_node_info* node)
{
    const char* name=node->name;
    uid_toast_style style=uidToastStyle(document,node->id,1);
    int font=emitAuthoredFont(source,document,node,"authoredFont_");
    if (font) append(source,"  try\n   self.control_%s=xui.createToast(ui,c_int(%d),c_int(%d),authoredFont_%s)\n",
                     name,style.placement,style.direction,name);
    else append(source,"  self.control_%s=xui.createToast(ui,c_int(%d),c_int(%d))\n",name,style.placement,style.direction);
    if (font) { append(source,"  finally\n"); emitFontClose(source,"authoredFont_",name,1); append(source,"  end\n"); }
    append(source,"  auto metrics_%s=xui.ToastMetrics()\n  auto colors_%s=xui.ToastColors()\n",name,name);
#define NUM(FIELD,KEY,LABEL,GROUP,DEFAULT,MIN,MAX) \
    append(source,"  metrics_%s." #FIELD "=c_float(%.9g)\n",name,style.metrics.FIELD);
#define COLOR(FIELD,KEY,LABEL,DEFAULT) \
    append(source,"  colors_%s." #FIELD "=c_uint(0x%08X)\n",name,style.colors.FIELD);
    UID_TOAST_METRICS(NUM)
    UID_TOAST_COLORS(COLOR)
#undef COLOR
#undef NUM
    append(source,"  metrics_%s.iMaxVisible=c_int(%d)\n",name,style.metrics.iMaxVisible);
    append(source,"  self.control_%s.setMetrics(metrics_%s)\n  self.control_%s.setColors(colors_%s)\n",name,name,name,name);
    if (uidCommonUses(document,node->id)) {
        char slot[UID_ID_CAPACITY+24];
        snprintf(slot,sizeof(slot),"toast_card_%s",name);
        append(source,"  c_int toast_slot_%s=0\n"
            "  while toast_slot_%s<xui.XUI_TOAST_VISIBLE_CAPACITY\n"
            "   auto %s=self.control_%s.itemWidget(toast_slot_%s) as Widget\n",
            name,name,slot,name,name);
        emitCommonProperties(source,document,node->id,slot,slot,slot,"   ");
        append(source,"   toast_slot_%s=toast_slot_%s+c_int(1)\n  end\n",name,name);
    }
}

static void emitToastQueue(source_buffer* source, const uid_document* document, const uid_node_info* node)
{
    uid_value value;
    uid_toast_queue queue;
    if (uidGetProperty(document,node->id,"data.toasts",&value)!=UID_OK ||
        uidToastQueueRead(value.text,&queue)!=UID_OK) {
        source->failed=1;
        return;
    }
    uid_toast_style style=uidToastStyle(document,node->id,1);
    int count=queue.count ? queue.count : 1;
    for (int i=0;i<count;++i) {
        uid_toast_row row=uidToastResolvedRow(&style,&queue,i);
        append(source,"  self.control_%s.show(c_int(%d),",node->name,row.type);
        stringLiteral(source,row.title);
        append(source,",");
        stringLiteral(source,row.message);
        if (row.clickable) {
            append(source,",c_float(%.9g),onClick)\n",row.duration);
        } else append(source,",c_float(%.9g))\n",row.duration);
    }
    uidToastQueueClear(&queue);
}

static void emitMessageIcon(source_buffer* source,const uid_document* document,const uid_node_info* node,const char* loadImage)
{
    const char* name=node->name;
    const char* path=textValue(document,node->id,"data.iconSource");
    if (!*path) return;
    append(source,"  auto iconRect_%s=xui.Rect()\n",name);
    if (numberValue(document,node->id,"icon.w",0)>0 && numberValue(document,node->id,"icon.h",0)>0) {
#define CROP(KEY,LABEL,FIELD) append(source,"  iconRect_%s." #FIELD "=c_int(%ld)\n",name,lround(numberValue(document,node->id,KEY,0)));
        UID_WINDOW_ICON_CROP(CROP)
#undef CROP
    }
    append(source,"  auto proxy_%s=ui.proxy()\n  try\n   auto icon=%s(proxy_%s,assetDirectory,",name,loadImage,name);
    stringLiteral(source,path);
    append(source,")\n   if icon!=null then\n    auto loaded=icon as Surface\n    try\n"
                  "     self.control_%s.setIcon(loaded,iconRect_%s)\n    finally\n     loaded.close()\n    end\n"
                  "   end\n  finally\n   proxy_%s.close()\n  end\n",name,name,name);
}

static void emitMsgTip(source_buffer* source, const uid_document* document, const uid_node_info* node, const char* loadImage)
{
    const char* name=node->name;
    int font=emitAuthoredFont(source,document,node,"authoredFont_");
    if (font) append(source,"  try\n ");
    append(source,"  self.control_%s=xui.createMsgTip(ui,",name);
    stringLiteral(source,textValue(document,node->id,"text.text"));
    append(source,",c_int(%d),c_float(%.9g)",
        (int)numberValue(document,node->id,"behavior.type",0),
        numberValue(document,node->id,"behavior.duration",UID_MSGTIP_DURATION));
    if (font) append(source,",authoredFont_%s",name);
    append(source,")\n");
    if (font) { append(source,"  finally\n"); emitFontClose(source,"authoredFont_",name,1); append(source,"  end\n"); }
    append(source,"  auto metrics_%s=xui.MsgtipMetrics()\n  auto colors_%s=xui.MsgtipColors()\n",name,name);
#define NUM(FIELD,KEY,LABEL,GROUP,DEFAULT,MIN,MAX) \
    append(source,"  metrics_%s." #FIELD "=c_float(%.9g)\n",name,numberValue(document,node->id,KEY,DEFAULT));
#define COLOR(FIELD,KEY,LABEL,STYLE,DEFAULT) \
    append(source,"  colors_%s." #FIELD "=c_uint(0x%08X)\n",name,(unsigned)numberValue(document,node->id,KEY,DEFAULT));
    UID_MSGTIP_METRICS(NUM)
    UID_MSGTIP_COLORS(COLOR)
#undef COLOR
#undef NUM
    double minWidth=numberValue(document,node->id,"metrics.minWidth",92);
    if (numberValue(document,node->id,"metrics.maxWidth",360)<minWidth)
        append(source,"  metrics_%s.fMaxWidth=c_float(%.9g)\n",name,minWidth);
    append(source,"  self.control_%s.setMetrics(metrics_%s)\n  self.control_%s.setColors(colors_%s)\n",name,name,name,name);
    emitMessageIcon(source,document,node,loadImage);
}

static void emitFilePalette(source_buffer *source,const char *widget,const char *name,
                            const char *const *keys,const uint32_t *colors,int count)
{
    append(source,"  setFormFileDialogColors(%s_%s,[",widget,name);
    for (int i=0;i<count;++i) {
        if (i) append(source,", ");
        stringLiteral(source,keys[i]);
    }
    append(source,"],[");
    for (int i=0;i<count;++i)
        append(source,i ? ", c_uint(0x%08X)" : "c_uint(0x%08X)",(unsigned)colors[i]);
    append(source,"])\n");
}

static void emitFileDialog(source_buffer *source,const uid_document *document,const uid_node_info *node)
{
    const char *name=node->name;
    uid_file_dialog_style style=uidFileDialogStyle(document,node->id);
    uid_file_data data;
    if (uidFileDataGet(document,node->id,&data)!=UID_OK) { source->failed=1; return; }
    char *filters=uidFileDialogFilterSpec(&data.parts[UID_FILE_FILTERS],style.selectedFilter);
    if (!filters) {
        uidFileDataClear(&data);
        source->failed=1;
        return;
    }
    int font=emitAuthoredFont(source,document,node,"authoredFont_");
    if (font) append(source,"  try\n ");
    append(source,"  self.control_%s=xui.createFileDialog(ui,",name);
    stringLiteral(source,style.directory);
    append(source,",");
    stringLiteral(source,style.title);
    append(source,",");
    stringLiteral(source,style.name);
    append(source,",");
    stringLiteral(source,filters);
    free(filters);
    append(source,",c_int(%d),c_int(%d),",style.mode,style.modal);
    if (font) append(source,"authoredFont_%s",name);
    else append(source,"null");
    append(source,",c_float(%.9g),c_float(%.9g))\n",style.width,style.height);
    if (font) { append(source,"  finally\n"); emitFontClose(source,"authoredFont_",name,1); append(source,"  end\n"); }
    append(source,"  auto dialog_%s=self.control_%s\n  auto fileWindow_%s=formFileWindow(dialog_%s)\n",name,name,name,name);
    append(source,"  sizeFormFileDialog(ui,fileWindow_%s,c_int(%ld),c_int(%ld))\n",
        name,lround(style.width),lround(style.height));
    append(source,"  auto fileList_%s=dialog_%s.fileList() as Widget\n  auto rootList_%s=dialog_%s.rootList() as Widget\n",
        name,name,name,name);
    append(source,"  auto pathInput_%s=dialog_%s.pathInput() as Widget\n  auto nameInput_%s=dialog_%s.nameInput() as Widget\n",
        name,name,name,name);
    append(source,"  auto filter_%s=formFileCombo(dialog_%s)\n  auto pathBar_%s=pathInput_%s.getParent() as Widget\n",
        name,name,name,name);
    const uid_file_rows *rows=&data.parts[UID_FILE_FILTERS];
    int restoreLabels=0;
    for (int i=0;i<rows->count;++i) restoreLabels|=strchr(rows->items[i].text,'|')!=NULL;
    if (restoreLabels) {
        int selected=style.selectedFilter<rows->count ? style.selectedFilter : 0;
        append(source,"  filter_%s.setItems([",name);
        for (int i=0;i<rows->count;++i) {
            int index=i==0 ? selected : i<=selected ? i-1 : i;
            if (i) append(source,", ");
            stringLiteral(source,rows->items[index].text);
        }
        append(source,"])\n  filter_%s.setSelected(c_int(0))\n",name);
    }
    append(source,"  auto up_%s=dialog_%s.upButton() as Widget\n  auto refresh_%s=dialog_%s.refreshButton() as Widget\n",
        name,name,name,name);
    append(source,"  auto ok_%s=dialog_%s.okButton() as Widget\n  auto cancel_%s=dialog_%s.cancelButton() as Widget\n",
        name,name,name,name);
    append(source,"  layoutFormFileDialog(dialog_%s,c_float(%.9g),c_float(%.9g),c_float(%.9g),c_float(%.9g),",
        name,style.padding,style.sidebar,style.toolbar,style.footer);
    append(source,"c_float(%.9g),c_float(%.9g),c_float(%.9g),c_float(%.9g),c_int(%d))\n",
        style.row,style.buttonWidth,style.buttonHeight,style.buttonGap,style.showRoots);
    static const char *const windowKeys[]={"window.background.color","window.client.color","window.titlebar.color",
        "window.titlebar.inactive_color","window.title.text_color","window.title.inactive_text_color",
        "window.border.color","window.border.active_color"};
    const uint32_t windowColors[]={style.colors.background,style.colors.client,style.colors.header,style.colors.header,
        style.colors.text,style.colors.muted,style.colors.border,style.colors.border};
    emitFilePalette(source,"fileWindow",name,windowKeys,windowColors,8);
    static const char *const fileKeys[]={"listview.background.color","file_dialog.row.color","file_dialog.text.color",
        "file_dialog.text.disabled_color","file_dialog.text.selected_color","file_dialog.row.hover_color",
        "file_dialog.row.selected_color","file_dialog.focus.color"};
    const uint32_t fileColors[]={style.colors.list,style.colors.list,style.colors.text,style.colors.disabledText,
        style.colors.text,style.colors.hover,style.colors.selected,style.colors.buttonFocus};
    emitFilePalette(source,"fileList",name,fileKeys,fileColors,8);
    static const char *const rootKeys[]={"treeview.background.color","treeview.row.color","treeview.text.color",
        "treeview.text.disabled_color","treeview.text.selected_color","treeview.row.hover_color","treeview.row.selected_color","treeview.focus.color"};
    const uint32_t rootColors[]={style.colors.sidebar,style.colors.sidebar,style.colors.text,style.colors.disabledText,
        style.colors.text,style.colors.hover,style.colors.selected,style.colors.buttonFocus};
    emitFilePalette(source,"rootList",name,rootKeys,rootColors,8);
    static const char *const inputKeys[]={"input.background.color","input.border.color","input.text.color"};
    const uint32_t inputColors[]={style.colors.input,style.colors.border,style.colors.text};
    emitFilePalette(source,"pathInput",name,inputKeys,inputColors,3);
    emitFilePalette(source,"nameInput",name,inputKeys,inputColors,3);
    static const char *const pathKeys[]={"file_dialog.path.background.color","file_dialog.path.border.color","text.color"};
    const uint32_t pathColors[]={style.colors.header,style.colors.border,style.colors.muted};
    emitFilePalette(source,"pathBar",name,pathKeys,pathColors,3);
    static const char *const comboKeys[]={"combobox.background.color","combobox.border.color","combobox.text.color"};
    const uint32_t comboColors[]={style.colors.input,style.colors.border,style.colors.text};
    emitFilePalette(source,"filter",name,comboKeys,comboColors,3);
    static const char *const buttonKeys[]={"button.normal_color","button.hover_color","button.active_color",
        "button.focus_color","button.disabled_color","button.border_color","text.color","text.disabled_color"};
    const uint32_t buttonColors[]={style.colors.button,style.colors.buttonHover,style.colors.buttonActive,
        style.colors.buttonFocus,style.colors.buttonDisabled,style.colors.border,style.colors.text,style.colors.disabledText};
    const char *const buttonWidgets[]={"ok","cancel","up","refresh"};
    for (int i=0;i<4;++i) {
        emitFilePalette(source,buttonWidgets[i],name,buttonKeys,buttonColors,8);
        const char *caption=data.parts[UID_FILE_CAPTIONS].items[i].text;
        if (!caption) continue;
        append(source,"  setFormFileButtonText(%s_%s,",buttonWidgets[i],name);
        stringLiteral(source,caption);
        append(source,")\n");
    }
    int label=style.mode==XUI_FILE_DIALOG_MODE_SELECT_FOLDER ? UID_FILE_FOLDER : UID_FILE_NAME;
    const char *pathCaption=data.parts[UID_FILE_CAPTIONS].items[UID_FILE_PATH].text;
    const char *nameCaption=data.parts[UID_FILE_CAPTIONS].items[label].text;
    const char *typeCaption=data.parts[UID_FILE_CAPTIONS].items[UID_FILE_TYPE].text;
    if (pathCaption) {
        append(source,"  setFormFileLabel((pathBar_%s.getParent() as Widget).getFirstChild() as Widget,",name);
        stringLiteral(source,pathCaption);
        append(source,")\n");
    }
    if (nameCaption) {
        append(source,"  setFormFileLabel((nameInput_%s.getParent() as Widget).getFirstChild() as Widget,",name);
        stringLiteral(source,nameCaption);
        append(source,")\n");
    }
    if (typeCaption && style.mode!=XUI_FILE_DIALOG_MODE_SELECT_FOLDER) {
        append(source,"  formFileTypeCaption(ui,filter_%s,",name);
        stringLiteral(source,typeCaption);
        append(source,")\n");
    }
    if (style.pathEdit) append(source,"  setupFormFilePathEditor(dialog_%s)\n",name);
    uidFileDataClear(&data);
}

static void emitInlineColorHelper(source_buffer *source,const char *name)
{
    append(source,"\nfunc %s(Widget widget,array<string?> names,array<c_uint> colors)\n",name);
    static const char body[]=
        " array<c_uint> ids=[]\n array<c_uint> flags=[]\n array<c_int> types=[]\n array<c_int> integers=[]\n"
        " array<c_float> numbers=[]\n array<string?> texts=[]\n"
        " for i in range(0,colors.length)\n  ids.push(c_uint(0))\n  flags.push(c_uint(0))\n  types.push(xui.XUI_STYLE_VALUE_COLOR)\n"
        "  integers.push(c_int(0))\n  numbers.push(c_float(0))\n  texts.push(null)\n end\n"
        " widget.setInlineStyle(ids,names,flags,types,integers,numbers,colors,texts)\nend\n";
    appendBytes(source,body,sizeof(body)-1);
}

static void emitFileDialogHelpers(source_buffer *source,int pathEditor)
{
    static const char layout[]=
        "\nextern \"xuiFileDialogGetWindowWidget\" @header(\"xge3_runtime.h\") @no_raise @c_result(\"owner_view\",0) "
        "func formFileWindow(xui.FileDialog dialog) as Widget\n"
        "extern \"xuiFileDialogGetFilterComboWidget\" @header(\"xge3_runtime.h\") @no_raise @c_result(\"owner_view\",0) "
        "func formFileCombo(xui.FileDialog dialog) as xui.ComboBox\n"
        "extern \"xuiWindowSetMinSize\" @header(\"xge3_runtime.h\") @no_raise "
        "func setFormFileWindowMin(Widget window,c_float width,c_float height) as c_int\n"
        "extern \"xuiWindowGetClientWidget\" @header(\"xge3_runtime.h\") @no_raise @c_result(\"owner_view\",0) "
        "func formFileClient(Widget window) as Widget\n"
        "extern \"xuiButtonSetText\" @header(\"xge3_runtime.h\") @no_raise @c_cstr(1) "
        "func setFormFileButtonText(Widget button,string caption) as c_int\n"
        "extern \"xuiLabelSetText\" @header(\"xge3_runtime.h\") @no_raise @c_cstr(1) "
        "func setFormFileLabel(Widget label,string caption) as c_int\n"
        "extern \"xuiListViewSetMetrics\" @header(\"xge3_runtime.h\") @no_raise "
        "func setFormFileListMetrics(Widget list,c_float row,c_float padding,c_float border) as c_int\n"
        "extern \"xuiTreeViewSetMetrics\" @header(\"xge3_runtime.h\") @no_raise "
        "func setFormFileTreeMetrics(Widget tree,c_float row,c_float indent,c_float padding,c_float border) as c_int\n";
    appendBytes(source,layout,sizeof(layout)-1);
    emitInlineColorHelper(source,"setFormFileDialogColors");
    static const char size[]=
        "\nfunc sizeFormFileDialog(xui.Context ui,Widget window,c_int width,c_int height)\n"
        " auto viewport=ui.getViewportSize()\n auto frame=window.getRect()\n"
        " if viewport.iW>=244 then\n  if width>viewport.iW-24 then\n   width=c_int(viewport.iW-24)\n  end\n"
        "  frame.fX=c_int((viewport.iW-width)/2)\n end\n"
        " if viewport.iH>=184 then\n  if height>viewport.iH-24 then\n   height=c_int(viewport.iH-24)\n  end\n"
        "  frame.fY=c_int((viewport.iH-height)/2)\n end\n"
        " frame.fW=width\n frame.fH=height\n"
        " assert setFormFileWindowMin(window,c_float(220),c_float(160))==0\n"
        " assert window.setRect(frame)==0\nend\n"
        "\nfunc formFileSize(c_float width,c_float height) as xui.Vec2\n"
        " auto size=xui.Vec2()\n size.fX=width\n size.fY=height\n return size\nend\n"
        "\nfunc formFileTypeCaption(xui.Context ui,Widget combo,string caption)\n"
        " combo.setAccessibleName(caption)\n"
        " auto parent=combo.getParent() as Widget\n auto label=ui.labelNative()\n label.setText(caption)\n"
        " if parent.insertBefore(label,combo)!=0 then\n  label.close()\n end\nend\n"
        "\nfunc layoutFormFileDialog(xui.FileDialog dialog,c_float padding,c_float sidebar,c_float toolbar,"
        "c_float footer,c_float row,c_float buttonWidth,c_float buttonHeight,c_float gap,c_int showRoots)\n"
        " auto client=formFileClient(formFileWindow(dialog))\n auto inset=xui.Thickness()\n"
        " inset.fLeft=c_int(padding)\n inset.fTop=c_int(padding)\n inset.fRight=c_int(padding)\n inset.fBottom=c_int(padding)\n client.setPadding(inset)\n"
        " auto roots=dialog.rootList() as Widget\n roots.setPreferredSize(formFileSize(sidebar,c_float(0)))\n"
        " assert roots.setVisible(showRoots)==0\n"
        " setFormFileTreeMetrics(roots,row,c_float(17),c_float(5),c_float(1))\n"
        " setFormFileListMetrics(dialog.fileList() as Widget,row,c_float(6),c_float(1))\n"
        " auto up=dialog.upButton() as Widget\n auto refresh=dialog.refreshButton() as Widget\n"
        " auto toolbarRow=up.getParent() as Widget\n toolbarRow.setPreferredSize(formFileSize(c_float(0),toolbar))\n"
        " up.setPreferredSize(formFileSize(buttonWidth,toolbar))\n"
        " refresh.setPreferredSize(formFileSize(buttonWidth,toolbar))\n toolbarRow.setGap(gap)\n"
        " auto ok=dialog.okButton() as Widget\n auto cancel=dialog.cancelButton() as Widget\n"
        " auto buttonRow=ok.getParent() as Widget\n auto name=dialog.nameInput() as Widget\n"
        " auto nameRow=name.getParent() as Widget\n auto fieldHeight=footer-buttonHeight-c_float(8)\n"
        " if fieldHeight<c_float(1) then\n  fieldHeight=c_float(1)\n end\n"
        " nameRow.setPreferredSize(formFileSize(c_float(0),fieldHeight))\n"
        " buttonRow.setMinSize(formFileSize(c_float(0),buttonHeight))\n buttonRow.setGap(gap)\n"
        " ok.setSizeMode(xui.XUI_SIZE_FIXED,xui.XUI_SIZE_FIXED)\n"
        " cancel.setSizeMode(xui.XUI_SIZE_FIXED,xui.XUI_SIZE_FIXED)\n"
        " ok.setPreferredSize(formFileSize(buttonWidth,buttonHeight))\n"
        " cancel.setPreferredSize(formFileSize(buttonWidth,buttonHeight))\nend\n";
    appendBytes(source,size,sizeof(size)-1);
    if (!pathEditor) return;
    /* Keep the authored input active without triggering the path bar's transient edit mode. */
    static const char path[]=
        "\nextern \"xuiInputGetText\" @header(\"xge3_runtime.h\") @no_raise @c_result(\"cstring\") "
        "func formFilePathText(Widget input) as string?\n"
        "extern \"xuiInputSetError\" @header(\"xge3_runtime.h\") @no_raise "
        "func setFormFilePathError(Widget input,c_int errorState) as c_int\n"
        "extern \"xuiFileDialogSetDirectory\" @header(\"xge3_runtime.h\") @no_raise @c_cstr(1) "
        "func changeFormFileDirectory(xui.FileDialog dialog,string directory) as c_int\n"
        "\nfunc applyFormFilePath(xui.FileDialog dialog,Widget input)\n"
        " if dialog.isOpen()==0 then\n  return\n end\n"
        " auto text=formFilePathText(input) as string\n auto current=dialog.directory() as string\n"
        " if text==current then\n  setFormFilePathError(input,c_int(0))\n  return\n end\n"
        " if text!=\"\" and not path.isAbs(text) then\n  text=path.join(current,text)\n end\n"
        " auto status=changeFormFileDirectory(dialog,text)\n"
        " if status==0 then\n  setFormFilePathError(input,c_int(0))\n"
        " else\n  setFormFilePathError(input,c_int(1))\n end\nend\n"
        "\nfunc setupFormFilePathEditor(xui.FileDialog dialog)\n"
        " auto input=dialog.pathInput() as Widget\n auto breadcrumb=dialog.pathBreadcrumb() as Widget\n"
        " auto pathBar=input.getParent() as Widget\n pathBar.setEventCallback(null)\n"
        " assert breadcrumb.setVisible(c_int(0))==0\n assert input.setVisible(c_int(1))==0\n"
        " input.setDefaultAction(func(Widget sender)\n  applyFormFilePath(dialog,sender)\n end)\n"
        " input.setEventHandler(xui.XUI_EVENT_BLUR,func(Widget sender,xui.CallbackConstEvent event) as c_int\n"
        "  applyFormFilePath(dialog,sender)\n  return c_int(0)\n end)\nend\n";
    appendBytes(source,path,sizeof(path)-1);
}

static void emitMsgBox(source_buffer* source,const uid_document* document,const uid_node_info* node,const char* loadImage)
{
    const char* name=node->name;
    uid_id id=node->id;
    int font=emitAuthoredFont(source,document,node,"authoredFont_");
    if (font) append(source,"  try\n ");
    append(source,"  self.control_%s=xui.createMsgBox(ui,",name);
    stringLiteral(source,textValue(document,id,"text.title"));
    append(source,",");
    stringLiteral(source,textValue(document,id,"text.message"));
    append(source,",c_int(%d)",(int)numberValue(document,id,"behavior.type",0));
    if (font) append(source,",c_int(0),authoredFont_%s",name);
    append(source,")\n");
    if (font) { append(source,"  finally\n"); emitFontClose(source,"authoredFont_",name,1); append(source,"  end\n"); }
    uid_msgbox_buttons buttons;
    if (uidMsgBoxButtonsGet(document,id,&buttons)!=UID_OK) { source->failed=1; return; }
    for (int i=0;i<UID_MSGBOX_TITLES;++i) {
        if (!buttons.titles[i]) continue;
        append(source,"  self.control_%s.setPresetButtonTitle(c_int(%d),",name,i+1);
        stringLiteral(source,buttons.titles[i]);
        append(source,")\n");
    }
    int mode=(int)numberValue(document,id,"behavior.buttons",0);
    if (mode==XUI_MSGBOX_BUTTON_CUSTOM) {
        xui_msgbox_button_t rows[XUI_MSGBOX_BUTTON_CAPACITY];
        int count=uidMsgBoxEffectiveRows(&buttons,rows);
        append(source,"  self.control_%s.setCustomButtonsColumns(",name);
        for (int field=0;field<3;++field) {
            append(source,field ? ", [" : "[");
            for (int i=0;i<count;++i) {
                if (i) append(source,", ");
                if (!field) stringLiteral(source,rows[i].sText);
                else append(source,"c_int(%d)",field==1 ? rows[i].iResult : rows[i].iSemantic);
            }
            append(source,"]");
        }
        append(source,")\n");
    } else append(source,"  self.control_%s.setButtons(c_int(%d))\n",name,mode);
    uidMsgBoxButtonsClear(&buttons);
    append(source,"  auto metrics_%s=xui.MsgboxMetrics()\n  auto colors_%s=xui.MsgboxColors()\n",name,name);
#define NUM(FIELD,KEY,LABEL,GROUP,DEFAULT,MIN,MAX) \
    append(source,"  metrics_%s." #FIELD "=c_float(%.9g)\n",name,numberValue(document,id,KEY,DEFAULT));
#define COLOR(FIELD,KEY,LABEL,STYLE,DEFAULT) \
    append(source,"  colors_%s." #FIELD "=c_uint(0x%08X)\n",name,(unsigned)numberValue(document,id,KEY,DEFAULT));
    UID_MSGBOX_METRICS(NUM) UID_MSGBOX_RATIO(NUM) UID_MSGBOX_COLORS(COLOR)
#undef COLOR
#undef NUM
    double minWidth=numberValue(document,id,"metrics.minWidth",320);
    double buttonHeight=numberValue(document,id,"metrics.buttonHeight",28);
    if (numberValue(document,id,"metrics.maxWidth",680)<minWidth)
        append(source,"  metrics_%s.fMaxWidth=c_float(%.9g)\n",name,minWidth);
    if (numberValue(document,id,"metrics.footerHeight",50)<buttonHeight)
        append(source,"  metrics_%s.fFooterHeight=c_float(%.9g)\n",name,buttonHeight);
    append(source,"  self.control_%s.setMetrics(metrics_%s)\n  self.control_%s.setColors(colors_%s)\n",
        name,name,name,name);
    append(source,"  self.control_%s.setModal(c_int(%d))\n",name,numberValue(document,id,"behavior.modal",1)!=0);
    append(source,"  applyFormMsgBoxBorder(self.control_%s,c_uint(0x%08X))\n",name,
        (unsigned)numberValue(document,id,"appearance.borderColor",0x9EB6D1FFu));
    emitMessageIcon(source,document,node,loadImage);
}

static void emitPopup(source_buffer* source, const uid_document* document, const uid_node_info* node)
{
    const char* name=node->name;
#define N(KEY,DEFAULT) numberValue(document,node->id,KEY,DEFAULT)
    append(source,"  self.control_%s.setContentSize(c_float(%.9g),c_float(%.9g))\n",
        name,N("metrics.contentWidth",260),N("metrics.contentHeight",180));
    append(source,"  assert self.control_%s.setMaxSize(c_float(%.9g),c_float(%.9g))==0\n",
        name,N("metrics.maxWidth",0),N("metrics.maxHeight",0));
    append(source,"  assert self.control_%s.setGap(c_float(%.9g))==0\n",name,N("metrics.gap",4));
    append(source,"  assert self.control_%s.setOffset(c_float(%.9g),c_float(%.9g))==0\n",
        name,N("metrics.offsetX",0),N("metrics.offsetY",0));
    append(source,"  assert self.control_%s.setMargin(c_float(%.9g))==0\n",name,N("metrics.margin",6));
    append(source,"  assert self.control_%s.setAnchor(c_int(%d))==0\n",name,(int)N("behavior.anchor",0));
    append(source,"  assert self.control_%s.setDirection(c_int(%d))==0\n",name,(int)N("behavior.direction",0));
    append(source,"  self.control_%s.setClosePolicy(c_int(%d),c_int(%d),c_int(%d))\n",name,
        (int)N("behavior.outsidePolicy",0),(int)N("behavior.ownerPolicy",0),(int)N("behavior.escapePolicy",0));
    append(source,"  self.control_%s.setModal(c_int(%d))\n",name,N("behavior.modal",0)!=0);
    append(source,"  self.control_%s.setConsumeInside(c_int(%d))\n",name,N("behavior.consumeInside",0)!=0);
    append(source,"  assert self.control_%s.setMatchOwnerWidth(c_int(%d))==0\n",name,N("behavior.matchOwnerWidth",0)!=0);
    append(source,"  assert setFormPopupFocus(self.control_%s,c_int(%d),null)==0\n",name,(int)N("behavior.focusPolicy",0));
    append(source,"  self.control_%s.setMetrics(c_float(%.9g),c_float(%.9g),c_float(%.9g))\n",name,
        N("metrics.padding",5),N("metrics.borderWidth",1),N("metrics.shadowSize",4));
    int mode=(int)N("behavior.scrollbarMode",1);
    double size=fmax(1,N("metrics.scrollbarSize",8));
    if (mode==XUI_SCROLLBAR_MODE_COMPACT) size=fmin(8,size);
    append(source,"  self.control_%s.setScrollbarStyle(c_int(%d),c_float(%.9g))\n",name,mode,size);
    append(source,"  self.control_%s.setColors(",name);
    const char* separator="";
#define COLOR(FIELD,KEY,LABEL,STYLE,DEFAULT) append(source,"%sc_uint(0x%08X)",separator,(unsigned)N(KEY,DEFAULT)); separator=", ";
    UID_POPUP_PANEL_COLORS(COLOR)
    append(source,")\n  assert formPopupScroll(self.control_%s).setColors(",name);
    separator="";
    UID_POPUP_SCROLL_COLORS(COLOR)
#undef COLOR
#undef N
    append(source,")==0\n");
    append(source,"  auto popup_content_%s=self.control_%s.getContentWidget() as Widget\n"
                  "  popup_content_%s.setLayoutType(xui.XUI_LAYOUT_MANUAL)\n",name,name,name);
    if (uidPopupHasChildren(document,node->id)) return;
    uid_value value;
    uid_popup_labels labels;
    if (uidGetProperty(document,node->id,"data.content",&value)!=UID_OK ||
        uidPopupLabelsRead(value.text,&labels)!=UID_OK) {
        source->failed=1;
        return;
    }
    for (int i=0;i<labels.count;++i) {
        const uid_popup_label* label=&labels.items[i];
        append(source,"  addFormPopupLabel(ui,popup_content_%s,",name);
        stringLiteral(source,label->text ? label->text : "");
        append(source,",c_int(%ld),c_int(%ld),c_int(%ld),c_int(%ld),c_uint(0x%08X),c_uint(%u))\n",
            lround(label->x),lround(label->y),lround(label->width),lround(label->height),
            (unsigned)label->color,uidPopupLabelFlags(label->align));
    }
    uidPopupLabelsClear(&labels);
}

static void emitDisplay(source_buffer* source, const uid_document* document, const uid_node_info* node, const char* loadImage)
{
    const char* name=node->name;
#define NUM(FIELD,KEY,LABEL,GROUP,DEFAULT,MIN,MAX) double FIELD=numberValue(document,node->id,KEY,DEFAULT);
#define COLOR(FIELD,KEY,LABEL,DEFAULT) unsigned FIELD=(unsigned)numberValue(document,node->id,KEY,DEFAULT);
    if (!strcmp(node->type,"xui.progress")) {
        UID_PROGRESS_NUMBERS(NUM)
        UID_PROGRESS_COLORS(COLOR)
        append(source,"  self.control_%s.setRange(c_float(%.9g),c_float(%.9g))\n  self.control_%s.setValue(c_float(%.9g))\n",
               name,fMin,fMax,name,fValue);
        append(source,"  self.control_%s.setTextTemplate(",name);
        stringLiteral(source,textValue(document,node->id,"text.template"));
        append(source,")\n  self.control_%s.setColors(c_uint(0x%08X),c_uint(0x%08X))\n",name,iTrackColor,iFillColor);
        append(source,"  self.control_%s.setTextColor(c_uint(0x%08X))\n  self.control_%s.setFillTextColor(c_uint(0x%08X))\n",
            name,iTextColor,name,iFillTextColor);
        append(source,"  self.control_%s.setTextFlags(c_uint(%ld))\n",name,lround(numberValue(document,node->id,"text.flags",272)));
        append(source,"  self.control_%s.setFillDirection(c_int(%ld))\n  self.control_%s.setFillPatchMode(c_int(%ld))\n",name,
            lround(numberValue(document,node->id,"behavior.fillDirection",0)),name,lround(numberValue(document,node->id,"behavior.fillPatchMode",0)));
        emitDisplayArtwork(source,document,node,UID_ARTWORK_TRACK,loadImage);
        emitDisplayArtwork(source,document,node,UID_ARTWORK_FILL,loadImage);
    } else if (!strcmp(node->type,"xui.stepBar")) {
        uid_value value;
        uid_list_rows rows;
        if (uidGetProperty(document,node->id,"data.steps",&value)!=UID_OK || uidListRowsRead(value.text,&rows)!=UID_OK) {
            source->failed=1;
            return;
        }
        append(source,"  array<string> steps_%s=[",name);
        for (int i=0;i<rows.count;++i) {
            if (i) append(source,", ");
            stringLiteral(source,rows.items[i].text);
        }
        append(source,"]\n  self.control_%s.setSteps(steps_%s)\n",name,name);
        int current=uidStepCurrent((int)numberValue(document,node->id,"data.current",1),rows.count);
        uidListRowsClear(&rows);
        UID_STEP_NUMBERS(NUM)
        UID_STEP_COLORS(COLOR)
        append(source,"  self.control_%s.setCurrent(c_int(%d))\n  self.control_%s.setStyle(c_int(%ld))\n",name,current,
            name,lround(numberValue(document,node->id,"behavior.style",1)));
        append(source,"  self.control_%s.setMetrics(c_float(%.9g),c_float(%.9g),c_float(%.9g))\n",name,fBarHeight,fDotRadius,fLineWidth);
        append(source,"  self.control_%s.setColors(c_uint(0x%08X),c_uint(0x%08X),c_uint(0x%08X),c_uint(0x%08X))\n",
            name,iDoneColor,iActiveColor,iPendingColor,iLineColor);
        append(source,"  self.control_%s.setTextColors(c_uint(0x%08X),c_uint(0x%08X),c_uint(0x%08X))\n",
            name,iTextColor,iActiveTextColor,iPendingTextColor);
        append(source,"  self.control_%s.setBackgroundColor(c_uint(0x%08X))\n",name,iBackgroundColor);
    } else if (!strcmp(node->type,"xui.qrCode")) {
        UID_QR_COLORS(COLOR)
        append(source,"  self.control_%s.setValue(",name);
        stringLiteral(source,textValue(document,node->id,"data.value"));
        append(source,")\n  self.control_%s.setVersionRange(c_int(%ld),c_int(%ld))\n",name,
            lround(numberValue(document,node->id,"behavior.minVersion",1)),lround(numberValue(document,node->id,"behavior.maxVersion",10)));
        append(source,"  self.control_%s.setPadding(c_float(%.9g))\n  self.control_%s.setColors(c_uint(0x%08X),c_uint(0x%08X))\n",name,
            numberValue(document,node->id,"metrics.padding",8),name,iForegroundColor,iBackgroundColor);
        emitDisplayArtwork(source,document,node,UID_ARTWORK_ICON,loadImage);
    } else if (!strcmp(node->type,"xui.image")) {
        const uid_artwork_fields* fields=uidArtworkFields(UID_ARTWORK_IMAGE);
        for (int i=0;i<2;++i) {
            const char* const* keys=i ? fields->slice : fields->crop;
            double x=numberValue(document,node->id,keys[0],0), y=numberValue(document,node->id,keys[1],0);
            double w=numberValue(document,node->id,keys[2],0), h=numberValue(document,node->id,keys[3],0);
            if (w>0 && h>0)
                append(source,"  %sself.control_%s.set%sRect(c_float(%.9g),c_float(%.9g),c_float(%.9g),c_float(%.9g))%s\n",
                    i ? "" : "assert ",name,i ? "Custom" : "Source",x,y,x+w,y+h,i ? "" : "==0");
        }
        append(source,"  self.control_%s.setMode(c_int(%ld))\n  self.control_%s.setAlign(c_int(%ld),c_int(%ld))\n"
            "  self.control_%s.setColor(c_uint(0x%08X))\n",name,lround(numberValue(document,node->id,fields->mode,2)),
            name,lround(numberValue(document,node->id,"behavior.alignX",1)),lround(numberValue(document,node->id,"behavior.alignY",1)),
            name,(unsigned)numberValue(document,node->id,fields->tint,0xFFFFFFFFu));
        emitDisplayArtwork(source,document,node,UID_ARTWORK_IMAGE,loadImage);
    } else if (!strcmp(node->type,"xui.canvas")) {
        uid_canvas_commands commands;
        if (canvasCommands(document,node->id,&commands)!=UID_OK) { source->failed=1; return; }
        append(source,"  assert self.control_%s.clear(c_uint(0x%08X))==0\n",name,
            (unsigned)numberValue(document,node->id,"appearance.clearColor",0xFFFFFFFFu));
        for (int i=0;i<commands.count;++i)
            emitCanvasCommand(source,document,node,&commands.items[i],i,loadImage);
        uidCanvasCommandsClear(&commands);
    } else if (!strcmp(node->type,"xui.chart")) {
        emitChart(source,document,node);
    } else if (uidBarKind(node->type)) {
        emitBar(source,document,node,uidBarKind(node->type),loadImage);
    }
#undef COLOR
#undef NUM
}

static void emitInputColors(source_buffer *source,const char *name,const char *setter,const uint32_t *colors,size_t count)
{
    append(source,"  self.control_%s.%s(",name,setter);
    for (size_t i=0;i<count;++i)
        append(source,i ? ",c_uint(0x%08X)" : "c_uint(0x%08X)",(unsigned)colors[i]);
    append(source,")\n");
}

static void emitDatePicker(source_buffer *source,const uid_document *document,const uid_node_info *node)
{
    const char *name=node->name;
    uid_id id=node->id;
    uid_date_picker_state state;
    uidDatePickerReadState(document,id,&state);
#define N(KEY,DEFAULT) numberValue(document,id,KEY,DEFAULT)
#define C(KEY,LABEL,STYLE,DEFAULT) (uint32_t)N(KEY,DEFAULT),
    append(source,"  self.control_%s.setMode(c_int(%d))\n",name,state.mode);
    append(source,"  self.control_%s.setNullable(c_int(%d))\n",name,state.nullable);
    append(source,"  self.control_%s.setFormat(",name);
    stringLiteral(source,textValue(document,id,"text.format"));
    append(source,")\n  self.control_%s.setRangeSeparator(",name);
    stringLiteral(source,textValue(document,id,"text.rangeSeparator"));
    append(source,")\n");
    append(source,"  self.control_%s.setShowSecond(c_int(%d))\n",name,(int)N("behavior.showSecond",0));
    append(source,"  self.control_%s.setFirstDayOfWeek(c_int(%d))\n",name,(int)N("behavior.firstDayOfWeek",1));
    append(source,"  self.control_%s.setLimitRange(c_int(%d),time(%lld),c_int(%d),time(%lld))\n",
        name,state.hasMin,(long long)state.minimum,state.hasMax,(long long)state.maximum);
    append(source,"  self.control_%s.setDefaultRangeSpan(time(%lld))\n",name,(long long)state.span);
    if (state.hasValue) {
        if (uidDatePickerIsRange(state.mode))
            append(source,"  self.control_%s.setRangeValue(time(%lld),time(%lld))\n",name,(long long)state.start,(long long)state.end);
        else append(source,"  self.control_%s.setValue(time(%lld))\n",name,(long long)state.value);
    } else if (state.nullable) append(source,"  self.control_%s.clearValue()\n",name);
    float width,height;
    uidPickerPopupSize(document,id,&state,1,&width,&height);
    append(source,"  self.control_%s.setPopupSize(c_float(%.9g),c_float(%.9g))\n",name,width,height);
    append(source,"  self.control_%s.setPopupPlacement(c_int(%d))\n",name,(int)N("behavior.popupPlacement",0));
    append(source,"  self.control_%s.setMetrics(c_float(%.9g))\n",name,N("metrics.borderWidth",1));
    const uint32_t base[]={UID_PICKER_COLORS(C,"datepicker")}, border[]={UID_PICKER_BORDER(C,"datepicker")};
    const uint32_t arrows[]={UID_PICKER_ARROWS(C,"datepicker",0x3C5268FFu,0x96A2AEFFu)};
    const uint32_t popup[]={UID_PICKER_POPUP_COLORS(C,"datepicker") UID_DATE_POPUP_STATUS(C) UID_PICKER_SEPARATOR(C,"datepicker")};
#undef C
#undef N
    emitInputColors(source,name,"setColors",base,sizeof(base)/sizeof(*base));
    emitInputColors(source,name,"setBorderColors",border,sizeof(border)/sizeof(*border));
    emitInputColors(source,name,"setArrowColors",arrows,sizeof(arrows)/sizeof(*arrows));
    emitInputColors(source,name,"setPopupColors",popup,sizeof(popup)/sizeof(*popup));
}

static void emitColorPicker(source_buffer *source,const uid_document *document,const uid_node_info *node)
{
    const char *name=node->name;
    uid_id id=node->id;
#define N(KEY,DEFAULT) numberValue(document,id,KEY,DEFAULT)
#define C(KEY,LABEL,STYLE,DEFAULT) (uint32_t)N(KEY,DEFAULT),
    append(source,"  self.control_%s.setAlphaEnabled(c_int(%d))\n",name,(int)N("behavior.alphaEnabled",1));
    const char *hex=textValue(document,id,"value.hex");
    uint32_t parsed;
    if (N("value.useHex",0) && uidColorPickerHex(hex,&parsed)) {
        append(source,"  assert self.control_%s.setHex(",name);
        stringLiteral(source,hex);
        append(source,")==0\n");
    } else append(source,"  assert self.control_%s.setColor(c_uint(0x%08X))==0\n",name,(unsigned)N("value.color",UID_COLOR_DEFAULT));
    uid_color_palette palette;
    if (uidColorPaletteGet(document,id,&palette)!=UID_OK) { source->failed=1; return; }
    append(source,"  array<c_uint> palette_%s=[",name);
    for (int i=0;i<palette.count;++i)
        append(source,i ? ", c_uint(0x%08X)" : "c_uint(0x%08X)",(unsigned)palette.colors[i]);
    append(source,"]\n  assert setFormColorPalette(self.control_%s,palette_%s)==0\n",name,name);
    float width,height;
    uidPickerPopupSize(document,id,NULL,1,&width,&height);
    append(source,"  self.control_%s.setPopupSize(c_float(%.9g),c_float(%.9g))\n",name,width,height);
    append(source,"  self.control_%s.setPopupPlacement(c_int(%d))\n",name,(int)N("behavior.popupPlacement",0));
    append(source,"  self.control_%s.setMetrics(c_float(%.9g))\n",name,N("metrics.borderWidth",1));
    const uint32_t base[]={UID_PICKER_COLORS(C,"colorpicker")}, border[]={UID_PICKER_BORDER(C,"colorpicker")};
    const uint32_t arrows[]={UID_PICKER_ARROWS(C,"colorpicker",0x2A5C88FFu,0x8694A4B4u)}, buttons[]={UID_COLOR_BUTTONS(C)};
    const uint32_t popup[]={UID_PICKER_POPUP_COLORS(C,"colorpicker") UID_PICKER_SEPARATOR(C,"colorpicker")};
#undef C
#undef N
    emitInputColors(source,name,"setColors",base,sizeof(base)/sizeof(*base));
    emitInputColors(source,name,"setBorderColors",border,sizeof(border)/sizeof(*border));
    emitInputColors(source,name,"setArrowColors",arrows,sizeof(arrows)/sizeof(*arrows));
    emitInputColors(source,name,"setButtonColors",buttons,sizeof(buttons)/sizeof(*buttons));
    emitInputColors(source,name,"setPopupColors",popup,sizeof(popup)/sizeof(*popup));
}

static void emitRadioProperties(source_buffer *source,const uid_document *document,uid_id id,
                                const char *widget,int group)
{
#define N(KEY,DEFAULT) numberValue(document,id,KEY,DEFAULT)
#define C(KEY,LABEL,DEFAULT) (uint32_t)N(KEY,DEFAULT),
    const uint32_t colors[]={UID_RADIO_COLORS(C)}, text[]={UID_SELECTION_TEXT_COLORS(C)};
    double size=N("metrics.indicatorSize",16);
    append(source,"  %s.setTextColor(c_uint(0x%08X))\n  %s.setDisabledTextColor(c_uint(0x%08X))\n",widget,text[0],widget,text[1]);
    append(source,"  %s.setTextFlags(c_uint(%u))\n  %s.setIndicatorSize(c_float(%.9g))\n",
           widget,(unsigned)N("text.flags",272),widget,size>0 ? size : UID_RADIO_NATIVE_SIZE);
    append(source,"  %s.setGap(c_float(%.9g))\n  %s.setColors(c_uint(0x%08X),c_uint(0x%08X),c_uint(0x%08X),c_uint(0x%08X))\n",
           widget,N(group ? "metrics.indicatorTextGap" : "metrics.gap",7),widget,colors[0],colors[1],colors[2],colors[3]);
    append(source,"  %s.useBuiltinAtlas(c_int(%d))\n",widget,(int)N("behavior.useBuiltinAtlas",1));
#undef C
#undef N
}

static void emitIndicator(source_buffer *source,const uid_document *document,const uid_node_info *node,
                          const char *loadImage,int groupCount)
{
    const char *path=textValue(document,node->id,"data.indicatorSource");
    if (!*path || groupCount==0) return;
    const char *name=node->name;
    xui_rect_t crops[2];
    uidSelectionReadCrops(document,node->id,crops);
    append(source,"  auto indicatorProxy_%s=ui.proxy()\n  try\n",name);
    append(source,"   auto indicator_%s=%s(indicatorProxy_%s,assetDirectory,",name,loadImage,name);
    stringLiteral(source,path);
    append(source,")\n   if indicator_%s!=null then\n    auto image=indicator_%s as Surface\n    try\n",name,name);
    append(source,"     auto unchecked=xui.Rect()\n     auto checked=xui.Rect()\n");
    const char *const keys[]={"unchecked","checked"};
    for (int i=0;i<2;++i) {
        const xui_rect_t *r=&crops[i];
        if (!r->fW || !r->fH) continue;
        append(source,"     %s.fX=c_int(%d)\n     %s.fY=c_int(%d)\n     %s.fW=c_int(%d)\n     %s.fH=c_int(%d)\n",
            keys[i],r->fX,keys[i],r->fY,keys[i],r->fW,keys[i],r->fH);
    }
    if (groupCount<0) append(source,"     self.control_%s.setIndicatorSurface(image,unchecked,image,checked)\n",name);
    else for (int i=0;i<groupCount;++i)
        append(source,"     option_%s_%d.setIndicatorSurface(image,unchecked,image,checked)\n",name,i);
    append(source,"    finally\n     image.close()\n    end\n   end\n  finally\n   indicatorProxy_%s.close()\n  end\n",name);
}

static void emitCheckboxFields(source_buffer *source,const uid_document *document,const uid_node_info *node,const char *loadImage)
{
    uid_id id=node->id;
    const char *name=node->name;
#define HAS(KEY) uidLayoutHas(document,id,KEY)
#define N(KEY,DEFAULT) numberValue(document,id,KEY,DEFAULT)
#define C(KEY,LABEL,DEFAULT) (uint32_t)N(KEY,DEFAULT),
    if (HAS("appearance.disabledTextColor"))
        append(source,"  self.control_%s.setDisabledTextColor(c_uint(0x%08X))\n",name,(unsigned)N("appearance.disabledTextColor",0x8C9AAFFFu));
    if (HAS("text.flags"))
        append(source,"  self.control_%s.setTextFlags(c_uint(%u))\n",name,(unsigned)N("text.flags",272));
    if (HAS("metrics.indicatorSize")) {
        double size=N("metrics.indicatorSize",16);
        append(source,"  self.control_%s.setIndicatorSize(c_float(%.9g))\n",name,size>0 ? size : 18);
    }
    if (HAS("metrics.gap"))
        append(source,"  self.control_%s.setGap(c_float(%.9g))\n",name,N("metrics.gap",7));
    if (uidCheckboxColorsAuthored(document,id)) {
        const uint32_t colors[]={UID_RADIO_COLORS(C)};
        emitInputColors(source,name,"setColors",colors,sizeof(colors)/sizeof(*colors));
    }
    emitIndicator(source,document,node,loadImage,-1);
    if (HAS("behavior.useBuiltinAtlas"))
        append(source,"  self.control_%s.useBuiltinAtlas(c_int(%d))\n",name,(int)N("behavior.useBuiltinAtlas",0));
#undef C
#undef N
#undef HAS
}

static void emitRadioGroupTabIndex(source_buffer *source,const uid_document *doc,uid_id group,const char *option)
{
    if (source->version<FORM_BEFORE_GROUP_ORDER && uidLayoutHas(doc,group,"common.tabIndex"))
        append(source,"  assert %s.setTabIndex(c_int(%d))==0\n",option,
               (int)numberValue(doc,group,"common.tabIndex",0));
}

static void emitSelection(source_buffer *source,const uid_document *document,const uid_node_info *node,int kind,const char *loadImage)
{
    uid_id id=node->id;
    const char *name=node->name;
#define N(KEY,DEFAULT) numberValue(document,id,KEY,DEFAULT)
#define C(KEY,LABEL,DEFAULT) (uint32_t)N(KEY,DEFAULT),
#define SIZE(KEY,LABEL,DEFAULT) N(KEY,DEFAULT),
    char widget[UID_ID_CAPACITY+20];
    snprintf(widget,sizeof(widget),"self.control_%s",name);
    if (kind==UID_SELECTION_RADIO || kind==UID_SELECTION_TOGGLE) {
        append(source,"  %s.setText(",widget);
        stringLiteral(source,textValue(document,id,"text"));
        append(source,")\n");
    }
    if (kind!=UID_SELECTION_GROUP)
        append(source,"  assert %s.setChecked(c_int(%d))==0\n",widget,(int)N("checked",0));
    if (kind==UID_SELECTION_RADIO) {
        emitRadioProperties(source,document,id,widget,0);
        emitIndicator(source,document,node,loadImage,-1);
    } else if (kind==UID_SELECTION_TOGGLE) {
        const uint32_t text[]={UID_SELECTION_TEXT_COLORS(C)},inner[]={UID_TOGGLE_INNER(C)},colors[]={UID_TOGGLE_COLORS(C)};
        const double metrics[]={UID_TOGGLE_METRICS(SIZE)};
        append(source,"  %s.setTextColor(c_uint(0x%08X))\n  %s.setDisabledTextColor(c_uint(0x%08X))\n",
               widget,text[0],widget,text[1]);
        append(source,"  %s.setInnerText(",widget);
        stringLiteral(source,textValue(document,id,"text.uncheckedText"));
        append(source,",");
        stringLiteral(source,textValue(document,id,"text.checkedText"));
        append(source,")\n");
        emitInputColors(source,name,"setInnerTextColor",inner,sizeof(inner)/sizeof(*inner));
        emitInputColors(source,name,"setColors",colors,sizeof(colors)/sizeof(*colors));
        append(source,"  %s.setTrackSize(c_float(%.9g),c_float(%.9g))\n  %s.setThumbSize(c_float(%.9g))\n",
               widget,metrics[0]>0 ? metrics[0] : UID_TOGGLE_NATIVE_WIDTH,
               metrics[1]>0 ? metrics[1] : UID_TOGGLE_NATIVE_HEIGHT,
               widget,metrics[2]>0 ? metrics[2] : UID_TOGGLE_NATIVE_THUMB);
        append(source,"  %s.setGap(c_float(%.9g))\n  %s.setInnerTextMetrics(c_float(%.9g),c_float(%.9g))\n",
               widget,metrics[3],widget,metrics[4],metrics[5]);
        append(source,"  %s.useBuiltinAtlas(c_int(%d))\n",widget,(int)N("behavior.useBuiltinAtlas",1));
        emitIndicator(source,document,node,loadImage,-1);
    } else if (kind==UID_SELECTION_CARD) {
        const uint32_t colors[]={UID_CARD_COLORS(C)},states[]={UID_CARD_STATE_COLORS(C)};
        const double minimum[]={UID_CARD_MINIMUM(SIZE)},padding[]={UID_CARD_PADDING(SIZE)},metrics[]={UID_CARD_METRICS(SIZE)};
        append(source,"  %s.setLayoutType(c_int(%d))\n",widget,XUI_LAYOUT_MANUAL);
        append(source,"  auto minimum_%s=xui.Vec2()\n  minimum_%s.fX=c_float(%.9g)\n  minimum_%s.fY=c_float(%.9g)\n  %s.setMinSize(minimum_%s)\n",
               name,name,minimum[0],name,minimum[1],widget,name);
        append(source,"  auto padding_%s=xui.Thickness()\n",name);
        const char *const sides[]={"fLeft","fTop","fRight","fBottom"};
        for (int i=0;i<4;++i) append(source,"  padding_%s.%s=c_int(%ld)\n",name,sides[i],lround(padding[i]));
        append(source,"  %s.setPadding(padding_%s)\n  %s.setMetrics(c_float(%.9g),c_float(%.9g),c_float(%.9g),c_float(%.9g))\n",
               widget,name,widget,metrics[0],metrics[1],metrics[2],metrics[3]);
        emitInputColors(source,name,"setColors",colors,sizeof(colors)/sizeof(*colors));
        emitInputColors(source,name,"setStateColors",states,sizeof(states)/sizeof(*states));
    } else {
        append(source,"  %s.setOrientation(c_int(%d))\n  %s.setGap(c_float(%.9g))\n",
               widget,N("behavior.orientation",XUI_ORIENTATION_VERTICAL)==XUI_ORIENTATION_HORIZONTAL ?
                   XUI_RADIO_GROUP_HORIZONTAL : XUI_RADIO_GROUP_VERTICAL,widget,N("metrics.gap",8));
        if (uidSelectionHasChildren(document,id)) return;
        uid_list_rows rows;
        if (uidSelectionOptionsGet(document,id,&rows)!=UID_OK) { source->failed=1; return; }
        long size=lround(N("fontSize",18));
        int authored=rows.count && emitAuthoredFont(source,document,node,"optionFont_");
        if (rows.count && !authored && size!=18)
            append(source,"  auto optionFont_%s=sizedFormFont(ui,c_float(%ld))\n",name,size);
        for (int i=0;i<rows.count;++i) {
            char option[UID_ID_CAPACITY+24];
            snprintf(option,sizeof(option),"option_%s_%d",name,i);
            append(source,"  auto %s=%s.addOption(",option,widget);
            stringLiteral(source,rows.items[i].text);
            if (authored || size!=18) append(source,",optionFont_%s",name);
            append(source,")\n");
            emitRadioProperties(source,document,id,option,1);
            append(source,"  assert %s.setEnabled(c_int(%d))==0\n",option,rows.items[i].enabled);
            emitRadioGroupTabIndex(source,document,id,option);
        }
        if (rows.count && (authored || size!=18))
            append(source,"  if optionFont_%s!=null then\n   auto sized=optionFont_%s as Font\n   sized.close()\n  end\n",name,name);
        emitIndicator(source,document,node,loadImage,rows.count);
        append(source,"  assert %s.setSelectedIndex(c_int(%d))==0\n",
               widget,uidSelectionOptionsIndex(document,id,&rows));
        uidListRowsClear(&rows);
    }
#undef SIZE
#undef C
#undef N
}

static void emitCombo(source_buffer *source,const uid_document *document,const uid_node_info *node)
{
    const char *name=node->name;
    uid_id id=node->id;
#define N(KEY,DEFAULT) numberValue(document,id,KEY,DEFAULT)
    uid_combo_items rows;
    if (uidComboItemsGet(document,id,&rows)!=UID_OK) { source->failed=1; return; }
    if (rows.count) {
        append(source,"  array<string?> options_%s=[",name);
        for (int i=0;i<rows.count;++i) {
            if (i) append(source,", ");
            stringLiteral(source,rows.items[i].sText);
        }
        const char *const labels[]={"values","enabled","separators","icons"};
        for (int column=0;column<4;++column) {
            append(source,"]\n  array<c_int> %s_%s=[",labels[column],name);
            for (int i=0;i<rows.count;++i) {
                const xui_combobox_item_t *item=&rows.items[i];
                const int fields[]={item->iValue,item->bEnabled,item->bSeparator,item->iIcon};
                append(source,i ? ", c_int(%d)" : "c_int(%d)",fields[column]);
            }
        }
        append(source,"]\n  self.control_%s.setItemData(options_%s,values_%s,enabled_%s,separators_%s,icons_%s)\n",
            name,name,name,name,name,name);
    }
    int selected=uidComboInitial(document,id,&rows);
    uidComboItemsClear(&rows);
    append(source,"  assert self.control_%s.setSelected(c_int(%d))==0\n",name,selected);
    int mode=(int)N("behavior.mode",0);
    append(source,"  self.control_%s.setMode(c_int(%d))\n",name,mode);
    if (mode==XUI_COMBOBOX_MODE_EDIT) {
        append(source,"  self.control_%s.setText(",name);
        stringLiteral(source,textValue(document,id,"text.inputText"));
        append(source,")\n");
    }
    append(source,"  assert self.control_%s.setPlaceholder(",name);
    stringLiteral(source,textValue(document,id,"text.placeholder"));
    append(source,")==0\n  self.control_%s.setMaxLength(c_int(%d))\n",name,(int)N("text.maxLength",0));
    append(source,"  self.control_%s.setPopupPlacement(c_int(%d))\n",name,(int)N("behavior.popupPlacement",0));
    append(source,"  self.control_%s.setPopupHeight(c_float(%.9g))\n",name,N("metrics.popupHeight",0));
    append(source,"  self.control_%s.setPopupMaxHeight(c_float(%.9g))\n",name,N("metrics.popupMaxHeight",240));
    append(source,"  self.control_%s.setMetrics(c_float(%.9g),c_float(%.9g))\n",name,
        uidComboRowHeight(document,id,1),N("metrics.borderWidth",1));
#define C(KEY,LABEL,STYLE,DEFAULT) (uint32_t)N(KEY,DEFAULT),
    const uint32_t base[]={UID_PICKER_COLORS(C,"combobox")},border[]={UID_PICKER_BORDER(C,"combobox")};
    const uint32_t arrows[]={UID_PICKER_ARROWS(C,"combobox",0x34475DFFu,0x9AA8BAFFu)};
    const uint32_t buttons[]={UID_COMBO_BUTTONS(C)},popup[]={UID_COMBO_POPUP(C)};
#undef C
    emitInputColors(source,name,"setColors",base,sizeof(base)/sizeof(*base));
    emitInputColors(source,name,"setBorderColors",border,sizeof(border)/sizeof(*border));
    emitInputColors(source,name,"setArrowColors",arrows,sizeof(arrows)/sizeof(*arrows));
    emitInputColors(source,name,"setButtonColors",buttons,sizeof(buttons)/sizeof(*buttons));
    emitInputColors(source,name,"setPopupColors",popup,sizeof(popup)/sizeof(*popup));
    uid_input_titles titles;
    if (uidInputTitlesGet(document,id,&titles)!=UID_OK) { source->failed=1; return; }
    for (int i=0;i<XUI_INPUT_MENU_COUNT;++i) {
        if (!titles.text[i]) continue;
        append(source,"  assert self.control_%s.setInputMenuTitle(c_int(%d),",name,i);
        stringLiteral(source,titles.text[i]);
        append(source,")==0\n");
    }
    uidInputTitlesClear(&titles);
#undef N
}

static void emitGridConfig(source_buffer *source,const uid_grid_property *p,const char *name,int index)
{
    xui_table_grid_editor_config_t config;
    xui_combobox_item_t choices[UID_MAX_TABLE_EDITOR_ITEMS];
    if (!uidGridEditorConfig(p,&config,choices)) return;
    append(source,"  grid_%s.setEditorConfig(gridProperty_%s_%d",name,name,index);
#define NUM(ARG,FIELD,BASE) if (config.FIELD!=(BASE)) append(source,", " #ARG "=c_float(%.9g)",(double)config.FIELD);
#define INT(ARG,FIELD,BASE) if (config.FIELD!=(BASE)) append(source,", " #ARG "=c_int(%d)",config.FIELD);
#define TIME(ARG,FIELD) if (config.FIELD) append(source,", " #ARG "=int64(%lld)",(long long)config.FIELD);
#define STR(ARG,FIELD) if (config.FIELD) { append(source,", " #ARG "="); stringLiteral(source,config.FIELD); }
    NUM(minimum,fMin,0)
    NUM(maximum,fMax,0)
    NUM(step,fStep,0)
    INT(precision,iPrecision,-1)
    INT(nullable,bNullable,0)
    INT(selectedOption,iEnumSelected,-1)
    INT(useOptionValue,bEnumUseValue,0)
    INT(selectedValue,iEnumSelectedValue,0)
    if (config.iEnumItemCount) {
        append(source,", optionLabels=[");
        for (int i=0;i<config.iEnumItemCount;++i) {
            if (i) append(source,", ");
            stringLiteral(source,choices[i].sText);
        }
        append(source,"], optionValues=[");
        for (int i=0;i<config.iEnumItemCount;++i) append(source,i ? ", c_int(%d)" : "c_int(%d)",choices[i].iValue);
        append(source,"], optionEnabled=[");
        for (int i=0;i<config.iEnumItemCount;++i) append(source,i ? ", c_int(%d)" : "c_int(%d)",choices[i].bEnabled!=0);
        append(source,"], optionSeparators=[");
        for (int i=0;i<config.iEnumItemCount;++i) append(source,i ? ", c_int(0)" : "c_int(0)");
        append(source,"], optionIcons=[");
        for (int i=0;i<config.iEnumItemCount;++i) append(source,i ? ", c_int(0)" : "c_int(0)");
        append(source,"]");
    }
    if (config.iPaletteCount) {
        append(source,", palette=b\"");
        for (int i=0;i<config.iPaletteCount;++i) {
            uint32_t color=config.arrPalette[i];
            append(source,"\\x%02X\\x%02X\\x%02X\\x%02X",color&255u,(color>>8)&255u,(color>>16)&255u,color>>24);
        }
        append(source,"\"");
    }
    INT(alphaEnabled,bAlphaEnabled,0)
    INT(dateMode,iDateMode,0)
    INT(useDateMode,bDateModeSet,0)
    if (p->type==UID_COLUMN_DATE || p->type==UID_COLUMN_TIME || p->type==UID_COLUMN_DATETIME) {
        INT(showSeconds,bShowSecond,1)
    }
    STR(dateFormat,sDateFormat)
    TIME(dateMinimumMilliseconds,tDateMin)
    TIME(dateMaximumMilliseconds,tDateMax)
    INT(useDateMinimum,bDateHasMin,0)
    INT(useDateMaximum,bDateHasMax,0)
    TIME(defaultRangeMilliseconds,tDefaultRangeSpan)
    STR(actionText,sActionText)
    STR(fileFilter,sFileFilter)
    STR(rangeSeparator,sRangeSeparator)
#undef STR
#undef TIME
#undef INT
#undef NUM
    append(source,")\n");
}

static void emitFlowGraph(source_buffer *source,const uid_document *doc,const uid_node_info *node)
{
    xui_flow_graph graph=NULL;
    if (uidGraphBuild(doc,node->id,NULL,1,&graph)) { source->failed=1; return; }
    const char *name=node->name;
    xui_flow_viewport_t viewport={.iSize=sizeof(viewport)};
    if (xuiFlowGraphGetViewport(graph,&viewport)) source->failed=1;
    append(source,"  auto flow_%s=xui.createFlowGraph()\n  try\n"
        "   flow_%s.setHistoryLimit(c_int(%d))\n"
        "   flow_%s.setViewport(c_float(%.9g),c_float(%.9g),c_float(%.9g),c_float(%.9g),c_float(%.9g))\n",
        name,name,xuiFlowGraphGetCommandHistoryLimit(graph),name,viewport.fPanX,viewport.fPanY,viewport.fZoom,viewport.fWidth,viewport.fHeight);
    for (int i=0;i<xuiFlowGraphGetNodeCount(graph) && !source->failed;++i) {
        xui_flow_node_info_t info={.iSize=sizeof(info)};
        if (xuiFlowGraphGetNode(graph,i,&info)) { source->failed=1; break; }
        append(source,"   auto flow_node_%s_%d=flow_%s.addNode(",name,i,name);
        const char *identity[]={info.sId,info.sType,info.sTitle};
        for (int j=0;j<3;++j) {
            stringLiteral(source,identity[j] ? identity[j] : "");
            append(source,", ");
        }
        append(source,"c_float(%.9g),c_float(%.9g),c_float(%.9g),c_float(%.9g), ",info.fX,info.fY,info.fW,info.fH);
        stringLiteral(source,info.sSummary ? info.sSummary : "");
        append(source,")\n");
        if (info.iRunState || (info.sRunPreview && *info.sRunPreview)) {
            append(source,"   flow_%s.setNodeRunState(",name);
            stringLiteral(source,info.sId);
            append(source,",c_int(%d),",info.iRunState);
            stringLiteral(source,info.sRunPreview ? info.sRunPreview : "");
            append(source,")\n");
        }
        xvalue *config=NULL;
        if (xuiFlowGraphGetNodeConfig(graph,info.sId,&config)) source->failed=1;
        if (config && xrtValueCount(config)) {
            char *json=xrtJsonStringify(config,false,NULL);
            if (!json) source->failed=1;
            else {
                append(source,"   flow_%s.setNodeConfig(",name);
                stringLiteral(source,info.sId);
                append(source,",json.parse(");
                stringLiteral(source,json);
                append(source,"))\n");
            }
            xrtFree(json);
        }
        xrtValueRelease(config);
        for (int j=0;j<xuiFlowGraphGetNodePortCount(graph,i) && !source->failed;++j) {
            xui_flow_port_info_t port={.iSize=sizeof(port)};
            if (xuiFlowGraphGetPort(graph,i,j,&port)) { source->failed=1; break; }
            append(source,"   flow_%s.addPort(flow_node_%s_%d,",name,name,i);
            stringLiteral(source,port.sId);
            append(source,",");
            stringLiteral(source,port.sTitle ? port.sTitle : "");
            append(source,",");
            stringLiteral(source,port.sDataType ? port.sDataType : "");
            append(source,",c_int(%d),c_int(%d),c_int(%d),c_int(%d),c_int(%d))\n",
                port.iDirection,port.iKind,port.bRequired,port.bMulti,port.bDynamic);
        }
    }
    for (int i=0;i<xuiFlowGraphGetEdgeCount(graph) && !source->failed;++i) {
        xui_flow_edge_info_t edge={.iSize=sizeof(edge)};
        if (xuiFlowGraphGetEdge(graph,i,&edge)) { source->failed=1; break; }
        append(source,"   flow_%s.%s(",name,edge.bInvalid ? "addEdgePreserveInvalid" : "addEdge");
        stringLiteral(source,edge.sId);
        append(source,",c_int(%d),",edge.iKind);
        const char *endpoints[]={edge.sFromNode,edge.sFromPort,edge.sToNode,edge.sToPort};
        for (int j=0;j<4;++j) {
            stringLiteral(source,endpoints[j]);
            append(source,",");
        }
        append(source,"c_int(%d),c_float(%.9g),c_float(%.9g),c_float(%.9g))\n",
            edge.iRouteStyle,edge.fRouteBias,edge.fRouteSourceOffset,edge.fRouteTargetOffset);
        if (edge.iRunState || (edge.sRunPreview && *edge.sRunPreview)) {
            append(source,"   flow_%s.setEdgeRunState(",name);
            stringLiteral(source,edge.sId);
            append(source,",c_int(%d),",edge.iRunState);
            stringLiteral(source,edge.sRunPreview ? edge.sRunPreview : "");
            append(source,")\n");
        }
    }
    for (int i=0;i<xuiFlowGraphGetDiagnosticCount(graph) && !source->failed;++i) {
        xui_flow_diagnostic_desc_t diag={.iSize=sizeof(diag)};
        if (xuiFlowGraphGetDiagnostic(graph,i,&diag)) { source->failed=1; break; }
        append(source,"   flow_%s.addDiagnostic(c_int(%d)",name,diag.iSeverity);
        const char *fields[]={diag.sCode,diag.sMessage,diag.sNode,diag.sEdge,diag.sPath};
        for (int j=0;j<5;++j) {
            append(source,", ");
            stringLiteral(source,fields[j] ? fields[j] : "");
        }
        append(source,")\n");
    }
    const char *selection[]={textValue(doc,node->id,"data.selectedNode"),textValue(doc,node->id,"data.selectedEdge")};
    if (*selection[0] && xuiFlowGraphFindNode(graph,selection[0])>=0) {
        append(source,"   flow_%s.selectNode(",name);
        stringLiteral(source,selection[0]);
        append(source,")\n");
    }
    if (*selection[1] && xuiFlowGraphFindEdge(graph,selection[1])>=0) {
        append(source,"   flow_%s.selectEdge(",name);
        stringLiteral(source,selection[1]);
        append(source,")\n");
    }
    xui_flow_graph_desc_t style=uidGraphStyle(doc,node->id,0);
    append(source,"   flow_%s.markClean()\n   self.control_%s=ui.flowGraphWidget(flow_%s)\n"
        "  finally\n   flow_%s.close()\n  end\n  setFormFlowColors(self.control_%s,[",name,name,name,name,name);
    const char *comma="";
#define COLOR(FIELD,KEY,LABEL,STYLE,FLOW,WORKFLOW) append(source,"%s",comma); stringLiteral(source,STYLE); comma=", ";
    UID_GRAPH_COLORS(COLOR)
#undef COLOR
    append(source,"],[");
    comma="";
#define COLOR(FIELD,KEY,LABEL,STYLE,FLOW,WORKFLOW) append(source,"%sc_uint(0x%08X)",comma,style.FIELD); comma=", ";
    UID_GRAPH_COLORS(COLOR)
#undef COLOR
    append(source,"])\n");
    xuiFlowGraphDestroy(graph);
}

static void workflowString(source_buffer *source,const char *value)
{
    if (value) stringLiteral(source,value);
    else append(source,"null");
}

static void workflowValue(source_buffer *source,const xvalue *value)
{
    if (!value) { append(source,"null"); return; }
    char *json=xrtJsonStringify(value,false,NULL);
    if (!json) { source->failed=1; return; }
    append(source,"json.parse(");
    stringLiteral(source,json);
    append(source,")");
    xrtFree(json);
}

static const char *const workflow_port_fields[]={"Ids","Titles","DataTypes","Directions","Kinds","Required","Multi","Dynamic"};

static void emitWorkflowPorts(source_buffer *source,const char *name,size_t type_index,const char *direction,
                              const xui_flow_port_desc_t *ports,int count)
{
    for (int field=0;field<8;++field) {
        const char *kind=field==0 ? "string" : field<3 ? "string?" : "c_int";
        append(source,"    array<%s> type_%s_%zu_%s%s=[",kind,name,type_index,direction,workflow_port_fields[field]);
        for (int i=0;i<count;++i) {
            if (i) append(source,",");
            const xui_flow_port_desc_t *port=&ports[i];
            const char *text[]={port->sId,port->sTitle,port->sDataType};
            const int values[]={port->iDirection,port->iKind,port->bRequired,port->bMulti,port->bDynamic};
            if (field<3) workflowString(source,text[field]);
            else append(source,"c_int(%d)",values[field-3]);
        }
        append(source,"]\n");
    }
}

static void emitWorkflowPortArguments(source_buffer *source,const char *name,size_t type_index,const char *direction,int count)
{
    for (int field=0;field<8;++field)
        append(source,"type_%s_%zu_%s%s,",name,type_index,direction,workflow_port_fields[field]);
    append(source,"%d",count);
}

static int emitWorkflowFields(source_buffer *source,const char *name,size_t type_index,const char *id,const xvalue *rows)
{
    int created=0;
    for (size_t i=0;i<xrtValueCount(rows);++i) {
        const xvalue *row=xrtValueArrayAt(rows,i);
        if (strcmp(uidGraphText(row,"type",""),id)) continue;
        if (!created++) append(source,"    var schema_%s_%zu=xui.createWorkflowSchema()\n",name,type_index);
        const xui_workflow_config_field_desc_t field=uidWorkflowField(row);
        append(source,"    xui.addWorkflowSchemaField(schema_%s_%zu,",name,type_index);
        workflowString(source,field.sId);
        append(source,", ");
        workflowString(source,field.sTitle);
        append(source,",c_int(%d),c_int(%d),c_int(%d),",field.iKind,field.bRequired,field.bHasDefault);
        workflowValue(source,field.pDefaultValue);
        append(source,",c_int(%d),c_double(%.17g),c_int(%d),c_double(%.17g),",
            field.bHasMin,field.fMin,field.bHasMax,field.fMax);
        workflowString(source,field.sExpressionLanguage);
        append(source,",");
        workflowValue(source,field.pOptions);
        append(source,",");
        workflowValue(source,field.pChildren);
        const char *details[]={field.sRefScope,field.sRefType,field.sGroup,field.sTab};
        for (int j=0;j<4;++j) {
            append(source,",");
            workflowString(source,details[j]);
        }
        append(source,")\n");
    }
    return created!=0;
}

static void emitWorkflowTypes(source_buffer *source,const char *name,xvalue *const rows[UID_GRAPH_PART_COUNT])
{
    const xvalue *types=rows[UID_GRAPH_TYPES];
    for (size_t i=0;i<xrtValueCount(types) && !source->failed;++i) {
        xui_workflow_node_type_desc_t type;
        int result=uidWorkflowType(xrtValueArrayAt(types,i),rows[UID_GRAPH_TYPE_PORTS],&type);
        if (!result) {
            int schema=emitWorkflowFields(source,name,i,type.sId,rows[UID_GRAPH_CONFIG_FIELDS]);
            emitWorkflowPorts(source,name,i,"input",type.pInputs,type.iInputCount);
            emitWorkflowPorts(source,name,i,"output",type.pOutputs,type.iOutputCount);
            append(source,"    work_%s.registerNodeType(",name);
            workflowString(source,type.sId);
            append(source,",c_int(%d)",type.iVersion);
            const char *fields[]={type.sTitle,type.sCategory,type.sDescription,type.sIcon};
            for (int j=0;j<4;++j) {
                append(source,", ");
                workflowString(source,fields[j]);
            }
            append(source,",\n     ");
            emitWorkflowPortArguments(source,name,i,"input",type.iInputCount);
            append(source,",\n     ");
            emitWorkflowPortArguments(source,name,i,"output",type.iOutputCount);
            if (schema) append(source,",schema_%s_%zu)\n",name,i);
            else append(source,",null)\n");
        } else source->failed=1;
        uidWorkflowClearType(&type);
    }
}

static void emitWorkflowNodes(source_buffer *source,const char *name,xui_workflow workflow,xui_flow_graph graph)
{
    for (int i=0;i<xuiFlowGraphGetNodeCount(graph) && !source->failed;++i) {
        xui_flow_node_info_t info={.iSize=sizeof(info)};
        if (xuiFlowGraphGetNode(graph,i,&info)) { source->failed=1; break; }
        append(source,"    work_%s.addTitledNode(",name);
        workflowString(source,info.sType);
        append(source,", ");
        workflowString(source,info.sId);
        append(source,", ");
        stringLiteral(source,info.sTitle ? info.sTitle : info.sId);
        append(source,",c_float(%.9g),c_float(%.9g))\n    graph_%s.setNodeBounds(",info.fX,info.fY,name);
        workflowString(source,info.sId);
        append(source,",c_float(%.9g),c_float(%.9g),c_float(%.9g),c_float(%.9g))\n",info.fX,info.fY,info.fW,info.fH);
        xvalue *config=NULL;
        if (xuiWorkflowGetNodeConfig(workflow,info.sId,&config)) source->failed=1;
        if (config && xrtValueCount(config)) {
            int diagnostics=0;
            if (xuiWorkflowValidateConfig(workflow,info.sType,config,&diagnostics)) source->failed=1;
            append(source,"    %s_%s.setNodeConfig(",diagnostics ? "graph" : "work",name);
            workflowString(source,info.sId);
            append(source,",");
            workflowValue(source,config);
            append(source,")\n");
        }
        xrtValueRelease(config);
        if (info.sSummary) {
            append(source,"    graph_%s.setNodeSummary(",name);
            workflowString(source,info.sId);
            append(source,", ");
            workflowString(source,info.sSummary);
            append(source,")\n");
        }
        if (info.iRunState || (info.sRunPreview && *info.sRunPreview)) {
            append(source,"    work_%s.setNodeRunState(",name);
            workflowString(source,info.sId);
            append(source,",c_int(%d),",info.iRunState);
            workflowString(source,info.sRunPreview);
            append(source,")\n");
        }
    }
}

static void emitWorkflowEdges(source_buffer *source,const char *name,xui_flow_graph graph)
{
    for (int i=0;i<xuiFlowGraphGetEdgeCount(graph) && !source->failed;++i) {
        xui_flow_edge_info_t edge={.iSize=sizeof(edge)};
        if (xuiFlowGraphGetEdge(graph,i,&edge)) { source->failed=1; break; }
        if (edge.bInvalid) append(source,"    graph_%s.addEdgePreserveInvalid(",name);
        else append(source,"    work_%s.connect(",name);
        workflowString(source,edge.sId);
        if (edge.bInvalid) append(source,",c_int(%d)",edge.iKind);
        const char *ports[]={edge.sFromNode,edge.sFromPort,edge.sToNode,edge.sToPort};
        for (int j=0;j<4;++j) {
            append(source,",");
            workflowString(source,ports[j]);
        }
        append(source,")\n    graph_%s.setEdgeRoute(",name);
        workflowString(source,edge.sId);
        append(source,",c_int(%d),c_float(%.9g),c_float(%.9g),c_float(%.9g))\n",
            edge.iRouteStyle,edge.fRouteBias,edge.fRouteSourceOffset,edge.fRouteTargetOffset);
        if (edge.iRunState || (edge.sRunPreview && *edge.sRunPreview)) {
            append(source,"    work_%s.setEdgeRunState(",name);
            workflowString(source,edge.sId);
            append(source,",c_int(%d),",edge.iRunState);
            workflowString(source,edge.sRunPreview);
            append(source,")\n");
        }
    }
}

static void emitWorkflow(source_buffer *source,const uid_document *doc,const uid_node_info *node)
{
    xvalue *rows[UID_GRAPH_PART_COUNT];
    if (uidGraphReadAll(doc,node->id,rows)) { source->failed=1; return; }
    xui_workflow workflow=NULL;
    if (uidWorkflowBuild(doc,node->id,rows,1,&workflow)) source->failed=1;
    xui_flow_graph graph=workflow ? xuiWorkflowGetGraph(workflow) : NULL;
    const char *name=node->name;
    xui_flow_viewport_t viewport={.iSize=sizeof(viewport)};
    if (!graph || xuiFlowGraphGetViewport(graph,&viewport)) source->failed=1;
    if (source->failed) goto cleanup;
    append(source,"  auto work_%s=xui.createWorkflow()\n  try\n   auto graph_%s=work_%s.graph()\n"
        "   try\n    graph_%s.setHistoryLimit(c_int(%d))\n"
        "    graph_%s.setViewport(c_float(%.9g),c_float(%.9g),c_float(%.9g),c_float(%.9g),c_float(%.9g))\n",
        name,name,name,name,xuiFlowGraphGetCommandHistoryLimit(graph),name,viewport.fPanX,viewport.fPanY,
        viewport.fZoom,viewport.fWidth,viewport.fHeight);
    emitWorkflowTypes(source,name,rows);
    emitWorkflowNodes(source,name,workflow,graph);
    emitWorkflowEdges(source,name,graph);
    for (int i=0;i<xuiWorkflowGetVariableCount(workflow) && !source->failed;++i) {
        xui_workflow_variable_desc_t variable={.iSize=sizeof(variable)};
        if (xuiWorkflowGetVariable(workflow,i,&variable)) { source->failed=1; break; }
        append(source,"    work_%s.addVariable(",name);
        const char *fields[]={variable.sId,variable.sTitle,variable.sType,variable.sScope};
        for (int j=0;j<4;++j) {
            workflowString(source,fields[j]);
            append(source,", ");
        }
        workflowValue(source,variable.pDefaultValue);
        append(source,")\n");
    }
    const char *node_id=textValue(doc,node->id,"data.selectedNode"),*edge_id=textValue(doc,node->id,"data.selectedEdge");
    if (*node_id && xuiFlowGraphFindNode(graph,node_id)>=0) {
        append(source,"    work_%s.selectNode(",name);
        workflowString(source,node_id);
        append(source,",c_int(1))\n");
    }
    if (*edge_id && xuiFlowGraphFindEdge(graph,edge_id)>=0) {
        append(source,"    graph_%s.selectEdge(",name);
        workflowString(source,edge_id);
        append(source,")\n");
    }
    append(source,"    work_%s.validateGraph()\n",name);
    const xvalue *diagnostics=rows[UID_GRAPH_DIAGNOSTICS];
    for (size_t i=0;i<xrtValueCount(diagnostics) && !source->failed;++i) {
        const xvalue *row=xrtValueArrayAt(diagnostics,i);
        if (!*uidGraphText(row,"message","")) continue;
        append(source,"    graph_%s.addDiagnostic(c_int(%d)",name,(int)fmax(1,uidGraphNumber(row,"severity",1)));
        const char *keys[]={"code","message","node","edge","path"};
        for (int j=0;j<5;++j) {
            append(source,",");
            workflowString(source,uidGraphText(row,keys[j],""));
        }
        append(source,")\n");
    }
    append(source,"    graph_%s.markClean()\n    self.control_%s=ui.workflowWidget(work_%s)\n"
        "   finally\n    graph_%s.close()\n   end\n  finally\n   work_%s.close()\n  end\n"
        "  setFormFlowColors(self.control_%s.getCanvas() as Widget,[",name,name,name,name,name,name);
    const xui_flow_graph_desc_t style=uidGraphStyle(doc,node->id,1);
    const char *comma="";
#define COLOR(FIELD,KEY,LABEL,STYLE,FLOW,WORKFLOW) append(source,"%s",comma); stringLiteral(source,STYLE); comma=", ";
    UID_GRAPH_COLORS(COLOR)
#undef COLOR
    append(source,"],[");
    comma="";
#define COLOR(FIELD,KEY,LABEL,STYLE,FLOW,WORKFLOW) append(source,"%sc_uint(0x%08X)",comma,style.FIELD); comma=", ";
    UID_GRAPH_COLORS(COLOR)
#undef COLOR
    append(source,"])\n");
cleanup:
    if (workflow) xuiWorkflowDestroy(workflow);
    for (int i=0;i<UID_GRAPH_PART_COUNT;++i) xrtValueRelease(rows[i]);
}

static void emitJoystick(source_buffer *source,const uid_document *doc,const uid_node_info *node,const char *loadImage)
{
    uid_joystick_input input;
    if (uidJoystickInput(doc,node->id,&input)) { source->failed=1; return; }
    const char *name=node->name;
    const xui_virtual_joystick_desc_t style=uidJoystickStyle(doc,node->id,1);
    append(source,"  auto stick_%s=self.control_%s\n  stick_%s.setMetrics(c_float(%.9g),c_float(%.9g),c_float(%.9g))\n"
        "  stick_%s.useBuiltinAtlas(c_int(%d))\n  stick_%s.setColors(",
        name,name,name,style.fRadius,style.fKnobSize,style.fDeadZone,name,style.bUseBuiltinAtlas,name);
    const char *comma="";
#define COLOR(FIELD,KEY,LABEL,DEFAULT) append(source,"%sc_uint(0x%08X)",comma,style.FIELD); comma=", ";
    UID_JOYSTICK_COLORS(COLOR)
#undef COLOR
    append(source,")\n");
    if (!input.present)
        append(source,"  assert stick_%s.setValue(c_float(%.9g),c_float(%.9g),c_int(0))==0\n",name,input.x,input.y);
    else for (int i=0;i<XUI_VIRTUAL_JOYSTICK_CHANNEL_COUNT;++i) if (input.present&(1u<<i))
        append(source,"  stick_%s.setChannel(c_int(%d),c_int(%d),c_float(%.9g),c_int(0))\n",
            name,i,(input.pressed&(1u<<i))!=0,input.values[i]);
    for (int part=UID_ARTWORK_JOYSTICK_BASE;part<=UID_ARTWORK_JOYSTICK_RIPPLE;++part)
        emitDisplayArtwork(source,doc,node,part,loadImage);
}

static void emitInventorySlot(source_buffer *source,const char *name,const uid_inventory_row *row,const char *loadImage)
{
    const int index=row->index;
    const xui_inventory_slot_t *slot=&row->slot;
    unsigned flags=slot->iFlags;
    if (slot->iAnimationFlags || slot->fAnimationScale!=1 || slot->iAnimationTint!=0xFFFFFFFFu)
        flags|=XUI_INVENTORY_SLOT_ANIMATION;
    append(source,"  auto slot_%s_%d=xui.InventorySlotSettings()\n",name,index);
#define INTEGER(FIELD,KEY,LABEL) append(source,"  slot_%s_%d." #FIELD "=c_int(%d)\n",name,index,slot->FIELD);
    UID_INVENTORY_SLOT_INTS(INTEGER)
#undef INTEGER
    append(source,"  slot_%s_%d.iFlags=c_uint(%u)\n  slot_%s_%d.iQualityColor=c_uint(0x%08X)\n"
        "  slot_%s_%d.fCooldownRate=c_float(%.9g)\n  slot_%s_%d.fDurabilityRate=c_float(%.9g)\n"
        "  inventory_%s.setSlot(c_int(%d),slot_%s_%d,",
        name,index,flags,name,index,slot->iQualityColor,name,index,slot->fCooldownRate,
        name,index,slot->fDurabilityRate,name,index,name,index);
    stringLiteral(source,slot->sText);
    append(source,", ");
    stringLiteral(source,slot->sHotkey);
    append(source,",iconTint=c_uint(0x%08X),animationFlags=c_uint(%u),animationScale=c_float(%.9g),animationTint=c_uint(0x%08X))\n",
        slot->iIconTint,slot->iAnimationFlags,slot->fAnimationScale,slot->iAnimationTint);
    if (!row->icon) return;
    append(source,"  auto slot_proxy_%s_%d=ui.proxy()\n  try\n   auto slot_image_%s_%d=%s(slot_proxy_%s_%d,assetDirectory,",
        name,index,name,index,loadImage,name,index);
    stringLiteral(source,row->icon);
    append(source,")\n   if slot_image_%s_%d!=null then\n    auto image=slot_image_%s_%d as Surface\n    try\n     auto crop=xui.Rect()\n",
        name,index,name,index);
    const xui_rect_t crop=slot->tIconSrc;
    if (crop.fW>0 && crop.fH>0)
        append(source,"     crop.fX=c_int(%d)\n     crop.fY=c_int(%d)\n     crop.fW=c_int(%d)\n     crop.fH=c_int(%d)\n",
            crop.fX,crop.fY,crop.fW,crop.fH);
    append(source,"     inventory_%s.setSlotIcon(c_int(%d),image,crop,c_uint(0x%08X))\n"
        "    finally\n     image.close()\n    end\n   end\n  finally\n   slot_proxy_%s_%d.close()\n  end\n",
        name,index,slot->iIconTint,name,index);
}

static void emitInventory(source_buffer *source,const uid_document *doc,const uid_node_info *node,const char *loadImage)
{
    uid_inventory_rows rows={0};
    uid_inventory_selected selected={0};
    if (uidInventoryLoad(doc,node->id,&rows,&selected)) { source->failed=1; return; }
    const char *name=node->name;
    const uid_inventory_settings s=uidInventorySettings(doc,node->id,1);
    const int count=uidInventoryCount(&s,&rows);
    append(source,"  auto inventory_%s=self.control_%s\n  auto inventory_layout_%s=xui.InventoryGridLayout()\n"
        "  inventory_layout_%s.iSize=c_uint(%u)\n  inventory_layout_%s.iColumns=c_int(%d)\n"
        "  inventory_layout_%s.iSelectionMode=c_int(%d)\n",name,name,name,name,(unsigned)sizeof(s.layout),
        name,s.layout.iColumns,name,s.layout.iSelectionMode);
#define METRIC(FIELD,KEY,LABEL,GROUP,DEFAULT,MIN,MAX) \
    append(source,"  inventory_layout_%s." #FIELD "=c_float(%.9g)\n",name,s.layout.FIELD);
    UID_INVENTORY_METRICS(METRIC)
#undef METRIC
    append(source,"  inventory_%s.setLayout(inventory_layout_%s)\n  auto inventory_colors_%s=xui.InventoryGridColors()\n"
        "  inventory_colors_%s.iSize=c_uint(%u)\n",name,name,name,name,(unsigned)sizeof(s.colors));
#define COLOR(FIELD,KEY,LABEL,DEFAULT) append(source,"  inventory_colors_%s." #FIELD "=c_uint(0x%08X)\n",name,s.colors.FIELD);
    UID_INVENTORY_COLORS(COLOR)
#undef COLOR
    append(source,"  inventory_%s.setColors(inventory_colors_%s)\n  assert inventory_%s.setSlotCount(c_int(%d))==0\n",
        name,name,name,count);
    for (int i=0;i<rows.count;++i) emitInventorySlot(source,name,&rows.items[i],loadImage);
    append(source,"  inventory_%s.clearSelection()\n",name);
    if (s.layout.iSelectionMode!=XUI_INVENTORY_SELECTION_NONE) {
        if (selected.count) {
            for (int i=0;i<selected.count;++i) if (selected.items[i].index<count)
                append(source,"  inventory_%s.setSelected(c_int(%d),c_int(%d),c_int(0))\n",
                    name,selected.items[i].index,selected.items[i].selected);
        } else if (s.current>=0 && s.current<count) {
            append(source,"  inventory_%s.setSelected(c_int(%d),c_int(1),c_int(0))\n",name,s.current);
        }
    }
    append(source,"  inventory_%s.setCurrent(c_int(%d),c_int(0))\n  inventory_%s.setTooltipVisible(c_int(%d))\n"
        "  auto gamepad_%s=xui.InventoryGamepadProfile()\n  gamepad_%s.iSize=c_uint(%u)\n  gamepad_%s.iFlags=c_uint(%u)\n",
        name,s.current<count ? s.current : -1,name,s.tooltip,name,name,(unsigned)sizeof(s.gamepad),name,s.gamepad.iFlags);
#define BUTTON(FIELD,KEY,LABEL,DEFAULT) append(source,"  gamepad_%s." #FIELD "=c_int(%d)\n",name,s.gamepad.FIELD);
    UID_INVENTORY_BUTTONS(BUTTON)
#undef BUTTON
    append(source,"  inventory_%s.setGamepadProfile(gamepad_%s)\n",name,name);
    uidInventoryClear(&rows);
    uidInventoryClearSelected(&selected);
}

static void emitInventorySplitStartup(source_buffer *source,const uid_document *doc,const uid_node_info *node)
{
    const uid_inventory_settings settings=uidInventorySettings(doc,node->id,1);
    if (!settings.split_open) return;
    uid_value value;
    uid_inventory_rows rows={0};
    if (uidGetProperty(doc,node->id,"data.slots",&value) || uidInventoryRead(value.text,&rows)) {
        source->failed=1;
        return;
    }
    const int index=uidInventoryFind(&rows,settings.split_slot);
    if (index>=0 && uidInventoryCanSplit(&rows.items[index].slot)) {
        append(source,"  if self.control_%s.getEffectiveVisible()!=0 and self.control_%s.getEffectiveEnabled()!=0 then\n"
            "   assert self.control_%s.openSplitPopup(c_int(%d),c_float(%.9g),c_float(%.9g))==0\n  end\n",
            node->name,node->name,node->name,settings.split_slot,settings.split_x,settings.split_y);
    }
    uidInventoryClear(&rows);
}

static void emitCodeStyle(source_buffer *source,const char *name,int index,xui_code_style_t style)
{
    append(source,"  code_style_%s.iForeground=c_uint(0x%08X)\n  code_style_%s.iBackground=c_uint(0x%08X)\n"
        "  code_style_%s.iFlags=c_uint(%u)\n  assert code_%s.setStyle(c_int(%d),code_style_%s)==0\n",
        name,style.iForeground,name,style.iBackground,name,style.iFlags,name,index,name);
}

static void emitCodeDiagnostics(source_buffer *source,const char *name,const uid_code_rows *rows,const char *text)
{
    if (!rows->count) return;
    append(source,"  array<xui.CodeRange> code_ranges_%s=[]\n  array<c_int> code_severity_%s=[]\n"
        "  array<string?> code_ids_%s=[]\n  array<string?> code_messages_%s=[]\n  array<string?> code_sources_%s=[]\n"
        "  array<c_uintptr> code_user_%s=[]\n",name,name,name,name,name,name);
    for (int i=0;i<rows->count;++i) {
        const uid_code_cell *cell=rows->items[i].cells;
        int start=uidCodeOffset(text,(int)cell[1].number),end=uidCodeOffset(text,(int)cell[2].number);
        if (end<=start) continue;
        append(source,"  auto code_range_%s_%d=xui.CodeRange()\n  code_range_%s_%d.iStart=c_int(%d)\n"
            "  code_range_%s_%d.iEnd=c_int(%d)\n  code_ranges_%s.push(code_range_%s_%d)\n"
            "  code_severity_%s.push(c_int(%d))\n  code_ids_%s.push(",
            name,i,name,i,start,name,i,end,name,name,i,name,(int)cell[0].number,name);
        stringLiteral(source,cell[3].text ? cell[3].text : "");
        append(source,")\n  code_messages_%s.push(",name);
        stringLiteral(source,cell[4].text ? cell[4].text : "");
        append(source,")\n  code_sources_%s.push(",name);
        stringLiteral(source,cell[5].text ? cell[5].text : "");
        append(source,")\n  code_user_%s.push(c_uintptr(0))\n",name);
    }
    append(source,"  code_annotations_%s.setDiagnosticsColumns(code_ranges_%s,code_severity_%s,code_ids_%s,"
        "code_messages_%s,code_sources_%s,code_user_%s)\n",name,name,name,name,name,name,name);
}

static void emitCodeRows(source_buffer *source,const char *name,int part,const uid_code_rows *rows,
                        const uid_code_settings *settings)
{
    switch (part) {
    case UID_CODE_MARKERS:
        append(source,"  auto code_annotations_%s=code_%s.annotations()\n",name,name);
        break;
    case UID_CODE_DIAGNOSTICS:
        emitCodeDiagnostics(source,name,rows,settings->text);
        return;
    case UID_CODE_MARGINS: {
        int automatic=settings->sizing==1 || (settings->sizing==0 && !rows->count);
        append(source,"  code_%s.setLineNumberLayout(c_int(%d),c_float(%.9g),c_uint(%d))\n"
            "  auto code_margins_%s=code_%s.margins()\n",name,automatic,settings->padding,settings->align,name,name);
        if (rows->count) append(source,"  code_margins_%s.clear()\n",name);
        else append(source,"  assert code_%s.setDefaultMargins(c_int(%d),c_int(%d),c_int(%d),c_int(%d))==0\n"
            "  auto code_gutter_index_%s=c_int(0)\n"
            "  while code_gutter_index_%s<code_margins_%s.getCount()\n"
            "   auto margin=code_margins_%s.getState(code_gutter_index_%s)\n"
            "   if margin.iKind==c_int(%d) then\n    code_margins_%s.setVisible(margin.iId,c_int(%d))\n   end\n"
            "   code_gutter_index_%s=code_gutter_index_%s+c_int(1)\n  end\n",
            name,settings->numbers,settings->markers,settings->folds,settings->diagnostics,name,name,name,name,name,
            XUI_CODE_MARGIN_CHANGE,name,settings->changes,name,name);
        break;
    }
    case UID_CODE_SELECTIONS:
        append(source,"  auto code_selection_%s=code_%s.selection()\n  auto code_document_%s=code_%s.document()\n"
            "  auto code_range_selection_%s=xui.CodeSelection()\n",name,name,name,name,name);
        if (!rows->count) append(source,"  code_selection_%s.setRange(code_document_%s,c_int(0),c_int(0))\n",name,name);
        break;
    case UID_CODE_FOLDS:
        append(source,"  array<xui.CodeFoldRange> code_folds_%s=[]\n",name);
        break;
    case UID_CODE_TOKENS:
        append(source,"  auto code_theme_%s=code_%s.theme()\n",name,name);
        break;
    default: break;
    }
    int lines=uidCodeLineCount(settings->text);
    for (int i=0;i<rows->count;++i) {
        const uid_code_row *row=&rows->items[i];
        const uid_code_cell *cell=row->cells;
        int a=(int)cell[0].number,b=(int)cell[1].number;
        switch (part) {
        case UID_CODE_MARKERS:
            append(source,"  code_annotations_%s.setMarker(c_int(%d),c_int(%d),c_uint(%u),",name,a-1,b,(uint32_t)cell[2].number);
            stringLiteral(source,cell[3].text ? cell[3].text : "");
            append(source,")\n");
            break;
        case UID_CODE_INDICATORS: {
            int start=uidCodeOffset(settings->text,(int)cell[2].number),end=uidCodeOffset(settings->text,(int)cell[3].number);
            if (end>start) append(source,"  code_annotations_%s.setIndicator(c_int(%d),c_int(%d),c_int(%d),c_int(%d),c_uint(%u))\n",
                name,a,b,start,end,(uint32_t)cell[4].number);
            break;
        }
        case UID_CODE_MARGINS: {
            unsigned flags=(cell[3].number ? XUI_CODE_MARGIN_VISIBLE : 0)|(cell[4].number ? XUI_CODE_MARGIN_CLICKABLE : 0)|
                (cell[5].number ? XUI_CODE_MARGIN_RESIZABLE : 0);
            append(source,"  code_margins_%s.add(c_int(%d),c_int(%d),c_float(%.9g),c_uint(%u))\n",name,a,b,cell[2].number,flags);
            break;
        }
        case UID_CODE_SELECTIONS:
            append(source,"  code_range_selection_%s.iAnchorOffset=c_int(%d)\n  code_range_selection_%s.iCaretOffset=c_int(%d)\n"
                "  code_range_selection_%s.iPreferredColumn=c_int(%d)\n  code_range_selection_%s.iFlags=c_uint(%u)\n",
                name,uidCodeOffset(settings->text,a),name,uidCodeOffset(settings->text,b),name,(int)cell[2].number,name,(uint32_t)cell[3].number);
            if (i) append(source,"  code_selection_%s.add(code_range_selection_%s)\n",name,name);
            else append(source,"  code_selection_%s.setState(code_document_%s,code_range_selection_%s)\n",name,name,name);
            break;
        case UID_CODE_FOLDS: {
            int start=a<lines ? a-1 : lines-1,end=b<lines ? b-1 : lines-1;
            if (end<=start) break;
            append(source,"  auto code_fold_%s_%d=xui.CodeFoldRange()\n  code_fold_%s_%d.iStartLine=c_int(%d)\n"
                "  code_fold_%s_%d.iEndLine=c_int(%d)\n  code_fold_%s_%d.iLevel=c_int(%d)\n"
                "  code_fold_%s_%d.iFlags=c_uint(%u)\n  code_folds_%s.push(code_fold_%s_%d)\n",
                name,i,name,i,start,name,i,end,name,i,(int)cell[2].number,name,i,(uint32_t)cell[3].number,name,name,i);
            break;
        }
        case UID_CODE_MENUS:
            append(source,"  code_%s.setMenuTitle(c_int(%d),",name,a);
            stringLiteral(source,cell[1].text ? cell[1].text : "");
            append(source,")\n");
            break;
        case UID_CODE_STYLES: emitCodeStyle(source,name,a,uidCodeStyleRow(row)); break;
        case UID_CODE_TOKENS:
            append(source,"  code_theme_%s.mapTokenKind(c_int(%d),c_int(%d))\n",name,a,b);
            break;
        default: break;
        }
    }
    if (part==UID_CODE_FOLDS) append(source,"  code_%s.foldState().setRanges(code_folds_%s)\n",name,name);
}

static void emitCodeFindOptions(source_buffer *source,const xui_find_options_t *find)
{
    stringLiteral(source,find->sPattern);
    append(source,",");
    stringLiteral(source,find->sReplacement);
    append(source,",c_uint(%u),c_int(%d),c_int(%d),c_int(%d))",
        find->iFlags,find->iStartOffset,find->iRangeStart,find->iRangeEnd);
}

static void emitCodeEdit(source_buffer *source,const uid_document *doc,const uid_node_info *node)
{
    const char *name=node->name;
    uid_code_settings s=uidCodeSettings(doc,node->id,1);
    append(source,"  auto code_%s=self.control_%s\n  assert code_%s.setText(",name,name,name);
    stringLiteral(source,s.text);
    append(source,")==0\n  assert code_%s.setLanguage(",name);
    stringLiteral(source,s.language);
    append(source,")==0\n  code_%s.setReadonly(c_int(%d))\n  code_%s.setWordWrap(c_int(%d))\n"
        "  code_%s.setEolMode(c_int(%d))\n  assert code_%s.setTabColumns(c_int(%d))==0\n"
        "  assert code_%s.setIndentColumns(c_int(%d))==0\n  assert code_%s.setDisplayOptions(c_uint(%u))==0\n",
        name,s.read_only,name,s.wrap,name,s.eol,name,s.tab_columns,name,s.indent_columns,name,s.display);
    xui_code_style_t styles[XUI_CODE_STYLE_COUNT];
    uidCodeBaseStyles(doc,node->id,styles);
    append(source,"  auto code_style_%s=xui.CodeStyle()\n  code_style_%s.iSize=c_uint(%u)\n",
        name,name,(unsigned)sizeof(xui_code_style_t));
    for (int i=0;i<XUI_CODE_STYLE_COUNT;++i) emitCodeStyle(source,name,i,styles[i]);
    const int order[]={UID_CODE_MARGINS,UID_CODE_MARKERS,UID_CODE_INDICATORS,UID_CODE_DIAGNOSTICS,
        UID_CODE_FOLDS,UID_CODE_SELECTIONS,UID_CODE_MENUS,UID_CODE_STYLES,UID_CODE_TOKENS};
    for (size_t i=0;i<sizeof(order)/sizeof(*order);++i) {
        int part=order[i];
        uid_code_rows rows={0};
        if (uidCodeReadPart(doc,node->id,part,&rows)) { source->failed=1; return; }
        emitCodeRows(source,name,part,&rows,&s);
        uidCodeRowsClear(&rows,part);
    }
    if (s.find_mode && *s.find.sPattern) {
        const char *find=s.find_mode==3 ? "formCodeFindAll" :
            (s.find_mode==2 || (s.find.iFlags&XUI_FIND_BACKWARD)) ? "formCodeFindPrevious" : "formCodeFindNext";
        append(source,"  %s(code_%s,",find,name);
        emitCodeFindOptions(source,&s.find);
        append(source,"\n");
    }
}

static void emitCodeFindHelpers(source_buffer *source,int needsFindWindow)
{
    static const char signature[]="(xui.CodeEdit code,string pattern,string replacement,c_uint flags,c_int start,c_int fromOffset,c_int endOffset) as c_int\n";
    static const char pack[]="@no_raise @c_pack(1,\"xui_find_options_t\",1,6) @c_pack_size(1,\"iSize\",\"uint32_t\") "
        "@c_pack_field(1,\"sPattern\",1,\"c_string\") @c_pack_field(1,\"sReplacement\",2,\"c_string\") "
        "@c_pack_field(1,\"iFlags\",3,\"value\") @c_pack_field(1,\"iStartOffset\",4,\"value\") "
        "@c_pack_field(1,\"iRangeStart\",5,\"value\") @c_pack_field(1,\"iRangeEnd\",6,\"value\")";
    append(source,"\nextern \"xuiCodeEditFindNext\" @header(\"xge3_runtime.h\") %s func formCodeFindNext%s",pack,signature);
    append(source,"extern \"xuiCodeEditFindPrevious\" @header(\"xge3_runtime.h\") %s func formCodeFindPrevious%s",pack,signature);
    append(source,"extern \"xuiCodeEditFindAll\" @header(\"xge3_runtime.h\") %s @c_output(2,0) func formCodeFindAll%s",pack,signature);
    if (needsFindWindow)
        append(source,"extern \"xuiCodeEditOpenFindWithOptions\" @header(\"xge3_runtime.h\") @no_raise "
            "@c_pack(2,\"xui_find_options_t\",2,6) @c_pack_size(2,\"iSize\",\"uint32_t\") "
            "@c_pack_field(2,\"sPattern\",2,\"c_string\") @c_pack_field(2,\"sReplacement\",3,\"c_string\") "
            "@c_pack_field(2,\"iFlags\",4,\"value\") @c_pack_field(2,\"iStartOffset\",5,\"value\") "
            "@c_pack_field(2,\"iRangeStart\",6,\"value\") @c_pack_field(2,\"iRangeEnd\",7,\"value\") "
            "func openFormCodeFind(xui.CodeEdit code,c_int replace,string pattern,string replacement,c_uint flags,c_int start,c_int fromOffset,c_int endOffset) as c_int\n");
}

static void emitMarkdown(source_buffer *source,const uid_document *doc,const uid_node_info *node,int kind)
{
    uid_markdown settings=uidMarkdownGet(doc,node->id,kind);
    const char *name=node->name;
    append(source,"  auto document_%s=xui.createDocument(c_uint(xui.XUI_DOCUMENT_MARKDOWN))\n  try\n",name);
    append(source,"   document_%s.loadMarkdown(",name);
    stringLiteral(source,settings.text);
    append(source,")\n");
    if (kind==UID_MARKDOWN_EDITOR)
        append(source,"   self.control_%s=xui.createDocumentEditor(ui,document_%s,zoom=c_float(%.9g),mode=c_uint(%u),readOnly=c_int(%d))\n",
            name,name,settings.zoom,(unsigned)settings.mode,settings.read_only);
    else {
        append(source,"   self.control_%s=xui.createDocumentView(ui,document_%s,zoom=c_float(%.9g))\n",name,name,settings.zoom);
        if (settings.mode!=XUI_DOC_VISUAL)
            append(source,"   self.control_%s.setMode(c_uint(%u))\n",name,(unsigned)settings.mode);
    }
    append(source,"  finally\n   document_%s.close()\n  end\n",name);
}

static void emitTerminal(source_buffer *source,const uid_document *doc,const uid_node_info *node)
{
    uid_terminal_edit data;
    if (uidTerminalLoad(doc,node->id,&data)) { source->failed=1; return; }
    uid_terminal_style style=uidTerminalStyle(doc,node->id,1);
    const char *name=node->name;
    append(source,"  auto terminal_%s=self.control_%s\n",name,name);
    append(source,"  terminal_%s.setLayoutCompleteCallback(keepFormTerminalGrid)\n",name);
    append(source,"  terminal_%s.setEventHandler(xui.XUI_EVENT_BOUNDS_CHANGED,keepFormTerminalGridOnBounds)\n",name);
    append(source,"  terminal_%s.setMetrics(c_float(%.9g),c_float(%.9g),c_float(%.9g))\n",
        name,style.width,style.height,style.padding);
    append(source,"  terminal_%s.resize(c_int(%d),c_int(%d))\n",name,(int)style.columns,(int)style.rows);
    append(source,"  terminal_%s.setScrollbackLimit(c_int(%d))\n",name,(int)style.scrollback);
    append(source,"  terminal_%s.setParseBudget(c_int(%d))\n",name,(int)style.budget);
    append(source,"  terminal_%s.setNewlineMode(xui.XUI_TERMINAL_NEWLINE_TEXT)\n",name);
    append(source,"  setFormTerminalColors(terminal_%s,[\n",name);
#define COLOR(FIELD,KEY,LABEL,TOKEN,DEFAULT) append(source,"   \"%s\",\n",TOKEN);
    UID_TERMINAL_COLORS(COLOR)
#undef COLOR
    for (int i=0;i<16;++i) append(source,"   \"terminal.palette.%d\"%s\n",i,i==15 ? "" : ",");
    append(source,"  ],[\n");
#define COLOR(FIELD,KEY,LABEL,TOKEN,DEFAULT) append(source,"   c_uint(0x%08X),\n",(unsigned)style.FIELD);
    UID_TERMINAL_COLORS(COLOR)
#undef COLOR
    for (int i=0;i<16;++i)
        append(source,"   c_uint(0x%08X)%s\n",(unsigned)(data.custom[i] ? data.colors[i] : uidTerminalAnsi[i]),i==15 ? "" : ",");
    append(source,"  ])\n");
    for (int i=16;i<UID_TERMINAL_COLORS_COUNT;++i)
        if (data.custom[i]) append(source,"  terminal_%s.setPalette(c_int(%d),c_uint(0x%08X))\n",name,i,(unsigned)data.colors[i]);
    for (int i=0;i<UID_TERMINAL_COMMANDS;++i) if (data.titles[i][0]) {
        append(source,"  terminal_%s.setMenuTitle(c_int(%d),",name,i+1);
        stringLiteral(source,data.titles[i]);
        append(source,")\n");
    }
    if (*style.text) {
        append(source,"  assert terminal_%s.writeText(",name);
        stringLiteral(source,style.text);
        append(source,")>=0\n  assert terminal_%s.flush()==0\n",name);
    }
    append(source,"  terminal_%s.setBracketedPaste(c_int(%d))\n",name,style.bracketed);
    append(source,"  terminal_%s.setLigaturesEnabled(c_int(%d))\n",name,style.ligatures);
    if (data.selected) append(source,"  terminal_%s.setSelectionRange(c_int(%d),c_int(%d),c_int(%d),c_int(%d))\n",
        name,data.points[0],data.points[1],data.points[2],data.points[3]);
    if (*style.pattern) {
        append(source,"  terminal_%s.%s(",name,style.backward ? "findPrevious" : "findText");
        stringLiteral(source,style.pattern);
        append(source,",c_uint(%u))\n",style.caseSensitive ? XUI_TERMINAL_SEARCH_CASE_SENSITIVE : 0);
    }
}

static void emitPropertyGrid(source_buffer *source,const uid_document *doc,const uid_node_info *node)
{
    const char *name=node->name;
    uid_grid_data *data;
    if (uidGridDataGet(doc,node->id,&data)) { source->failed=1; return; }
    uid_grid_layout layout=uidGridLayout(doc,node->id,1);
    append(source,"  auto grid_%s=self.control_%s\n",name,name);
    append(source,"  grid_%s.setMetrics(c_float(%.9g),c_float(%.9g),c_float(%.9g))\n",
        name,layout.name_width,layout.row_height,layout.category_height);
    append(source,"  grid_%s.setDescriptionMode(c_int(%d),c_float(%.9g))\n",name,layout.description,layout.description_height);
    append(source,"  grid_%s.setEditMode(c_int(%d))\n  grid_%s.setScrollbarMode(c_int(%d))\n",name,layout.edit_mode,name,layout.scrollbar);
    append(source,"  auto gridStyle_%s=xui.PropertyGridStyle()\n",name);
#define C(FIELD,KEY,LABEL,TOKEN,DEFAULT) append(source,"  gridStyle_%s." #FIELD "=c_uint(0x%08X)\n",name,(unsigned)layout.colors.FIELD);
    UID_GRID_COLORS(C)
#undef C
    append(source,"  grid_%s.setStyle(gridStyle_%s)\n",name,name);
    append(source,"  setFormPropertyGridColors(grid_%s,[",name);
#define TOKEN(FIELD,KEY,LABEL,TOKEN,DEFAULT) TOKEN,
    const char *const keys[]={UID_GRID_COLORS(TOKEN)};
#undef TOKEN
#define MEMBER(FIELD,KEY,LABEL,TOKEN,DEFAULT) #FIELD,
    const char *const fields[]={UID_GRID_COLORS(MEMBER)};
#undef MEMBER
    for (size_t i=0;i<sizeof(keys)/sizeof(*keys);++i) {
        if (i) append(source,", ");
        stringLiteral(source,keys[i]);
    }
    append(source,"],[");
    for (size_t i=0;i<sizeof(fields)/sizeof(*fields);++i) append(source,i ? ", gridStyle_%s.%s" : "gridStyle_%s.%s",name,fields[i]);
    append(source,"])\n");
    const uint32_t *scroll=layout.scroll_colors;
    append(source,"  auto gridTable_%s=grid_%s.getTableView() as Widget\n",name,name);
    append(source,"  assert setFormPropertyScrollbarColors(gridTable_%s,c_uint(0x%08X),c_uint(0x%08X),c_uint(0x%08X),c_uint(0x%08X),c_uint(0x%08X),c_uint(0x%08X))==0\n",
        name,(unsigned)scroll[0],(unsigned)scroll[1],(unsigned)scroll[2],(unsigned)scroll[3],(unsigned)scroll[4],(unsigned)scroll[5]);
#define SCROLL(KEY,LABEL,TOKEN,DEFAULT) TOKEN,
    const char *const scrollKeys[]={UID_GRID_SCROLL_COLORS(SCROLL)};
#undef SCROLL
    append(source,"  setFormPropertyGridColors(gridTable_%s,[",name);
    for (int i=0;i<6;++i) {
        if (i) append(source,", ");
        stringLiteral(source,scrollKeys[i]);
    }
    append(source,"],[");
    for (int i=0;i<6;++i) append(source,i ? ", c_uint(0x%08X)" : "c_uint(0x%08X)",(unsigned)scroll[i]);
    append(source,"])\n");
    for (int i=0;i<data->category_count;++i) {
        const uid_grid_category *c=&data->categories[i];
        append(source,"  auto gridCategory_%s_%d=grid_%s.addCategory(",name,i,name);
        stringLiteral(source,c->id);
        append(source,",");
        stringLiteral(source,c->name);
        append(source,",c_int(%d))\n",c->expanded);
        append(source,"  assert gridCategory_%s_%d>=0\n",name,i);
    }
    for (int i=0;i<data->property_count;++i) {
        const uid_grid_property *p=&data->properties[i];
        append(source,"  auto gridProperty_%s_%d=grid_%s.addProperty(gridCategory_%s_%d,",name,i,name,name,p->category);
        stringLiteral(source,p->id);
        append(source,",");
        stringLiteral(source,p->name);
        append(source,",");
        stringLiteral(source,p->description);
        append(source,",c_int(%d),",uidGridNativeType(p->type));
        stringLiteral(source,p->value);
        append(source,",");
        stringLiteral(source,p->initial);
        append(source,",c_int(%d))\n  assert gridProperty_%s_%d>=0\n",p->flags,name,i);
        emitGridConfig(source,p,name,i);
    }
    append(source,"  assert grid_%s.setSelected(c_int(%d))==0\n",name,layout.selection<data->property_count ? layout.selection : -1);
    uidGridDataDestroy(data);
}

static void emitTimeline(source_buffer *source,const uid_document *document,const uid_node_info *node)
{
    const char *name=node->name;
    uid_timeline_data data;
    if (uidTimelineReadData(document,node->id,&data)) { source->failed=1; return; }
    uid_timeline_layout layout=uidTimelineLayout(document,node->id,1);
    append(source,"  auto timeline_%s=self.control_%s\n",name,name);
    append(source,"  assert timeline_%s.setFrameCount(c_int(1))==0\n",name);
    append(source,"  timeline_%s.setFrameWidthRange(c_float(%.9g),c_float(%.9g))\n",name,layout.min_frame,layout.max_frame);
    append(source,"  timeline_%s.setMetrics(c_float(%.9g),c_float(%.9g),c_float(%.9g),c_float(%.9g))\n",
        name,layout.header,layout.frame,layout.row,layout.ruler);
    append(source,"  assert timeline_%s.setFrameCount(c_int(%d))==0\n",name,layout.frame_count);
    append(source,"  timeline_%s.setFrameRate(c_float(%.9g))\n",name,layout.rate);
    append(source,"  assert timeline_%s.setCurrentFrame(c_int(%d))==0\n",name,layout.current);
    append(source,"  timeline_%s.setFeatureFlags(c_int(%d),c_int(%d))\n",name,layout.visibility,layout.lock);
    append(source,"  timeline_%s.setScrollbarMode(c_int(%d))\n",name,layout.scrollbar);
    append(source,"  auto timelineColors_%s=xui.TimelineViewColors()\n",name);
#define COLOR(FIELD,KEY,LABEL,STYLE,DEFAULT) \
    append(source,"  timelineColors_%s." #FIELD "=c_uint(0x%08X)\n",name,(unsigned)layout.colors.FIELD);
    UID_TIMELINE_COLORS(COLOR)
#undef COLOR
    append(source,"  timeline_%s.setColors(timelineColors_%s)\n",name,name);
    append(source,"  setFormTimelineColors(timeline_%s,[",name);
#define COLOR(FIELD,KEY,LABEL,STYLE,DEFAULT) STYLE,
    const char *const keys[]={UID_TIMELINE_COLORS(COLOR)};
#undef COLOR
#define COLOR(FIELD,KEY,LABEL,STYLE,DEFAULT) #FIELD,
    const char *const fields[]={UID_TIMELINE_COLORS(COLOR)};
#undef COLOR
    for (size_t i=0;i<sizeof(keys)/sizeof(*keys);++i) {
        if (i) append(source,", ");
        stringLiteral(source,keys[i]);
    }
    append(source,"],[");
    for (size_t i=0;i<sizeof(fields)/sizeof(*fields);++i)
        append(source,i ? ", timelineColors_%s.%s" : "timelineColors_%s.%s",name,fields[i]);
    append(source,"])\n");
    const uid_timeline_rows *layers=&data.parts[UID_TIMELINE_LAYERS];
    for (int i=0;i<layers->count;++i) {
        const uid_timeline_row *row=&layers->items[i];
        append(source,"  auto timelineLayer_%s_%d=timeline_%s.addLayer(",name,i,name);
        stringLiteral(source,row->text);
        append(source,")\n");
        append(source,"  timeline_%s.setLayerHeight(timelineLayer_%s_%d,c_float(%.9g))\n",
            name,name,i,uidTimelineLayerHeight(row,&layout));
        if (!row->visible) append(source,"  timeline_%s.setLayerVisible(timelineLayer_%s_%d,c_int(0))\n",name,name,i);
        if (row->locked) append(source,"  timeline_%s.setLayerLocked(timelineLayer_%s_%d,c_int(1))\n",name,name,i);
        if (row->has_color) append(source,"  timeline_%s.setLayerColor(timelineLayer_%s_%d,c_uint(0x%08X))\n",
            name,name,i,(unsigned)row->color);
    }
    const uid_timeline_rows *frames=&data.parts[UID_TIMELINE_FRAMES];
    for (int i=0;i<frames->count;++i) {
        const uid_timeline_row *row=&frames->items[i];
        int layer=uidTimelineLayerIndex(&data,row->layer);
        if (layer>=0 && row->start<layout.frame_count)
            append(source,"  timeline_%s.setFrame(timelineLayer_%s_%d,c_int(%d),c_int(%d))\n",
                name,name,layer,row->start,row->type);
    }
    const uid_timeline_rows *spans=&data.parts[UID_TIMELINE_SPANS];
    for (int i=0;i<spans->count;++i) {
        const uid_timeline_row *row=&spans->items[i];
        int layer=uidTimelineLayerIndex(&data,row->layer);
        if (layer<0) continue;
        append(source,"  auto timelineSpan_%s_%d=timeline_%s.addSpan(timelineLayer_%s_%d,c_int(%d),c_int(%d),c_int(%d),",
            name,i,name,name,layer,row->start,row->end,row->type);
        stringLiteral(source,row->text);
        append(source,")\n");
        if (row->has_color) append(source,"  timeline_%s.setSpanColor(timelineSpan_%s_%d,c_uint(0x%08X))\n",
            name,name,i,(unsigned)row->color);
        if (*row->custom) {
            append(source,"  timeline_%s.setSpanCustomType(timelineSpan_%s_%d,",name,name,i);
            stringLiteral(source,row->custom);
            append(source,")\n");
        }
    }
    const uid_timeline_rows *selection=&data.parts[UID_TIMELINE_SELECTION];
    for (int i=0;i<selection->count;++i) {
        const uid_timeline_row *row=&selection->items[i];
        int layer=uidTimelineLayerIndex(&data,row->layer),last=uidTimelineLayerIndex(&data,row->end_layer);
        if (layer>=0 && last>=0)
            append(source,"  selectFormTimelineRange(timeline_%s,timelineLayer_%s_%d,c_int(%d),timelineLayer_%s_%d,c_int(%d),c_int(%d))\n",
                name,name,layer,row->start,name,last,row->end,row->selected);
    }
    const uid_timeline_rows *menus=&data.parts[UID_TIMELINE_MENUS];
    for (int i=0;i<menus->count;++i) {
        if (!*menus->items[i].text) continue;
        append(source,"  timeline_%s.setMenuTitle(c_int(%d),",name,menus->items[i].id);
        stringLiteral(source,menus->items[i].text);
        append(source,")\n");
    }
    uidTimelineDataClear(&data);
}

static void emitMessages(source_buffer *source,const uid_document *document,const uid_node_info *node)
{
    const char *name=node->name;
    uid_id id=node->id;
    append(source,"  auto messages_%s=self.control_%s\n  messages_%s.setAutoScroll(c_int(0))\n",name,name,name);
    append(source,"  auto messageMetrics_%s=xui.MessageListMetrics()\n",name);
#define METRIC(FIELD,KEY,LABEL,DEFAULT) \
    append(source,"  messageMetrics_%s." #FIELD "=c_float(%.9g)\n",name,numberValue(document,id,KEY,DEFAULT));
    UID_MESSAGE_METRICS(METRIC)
#undef METRIC
    append(source,"  messages_%s.setMetrics(messageMetrics_%s)\n",name,name);
    append(source,"  auto messageColors_%s=xui.MessageListColors()\n",name);
#define COLOR(FIELD,KEY,LABEL,STYLE,DEFAULT) \
    append(source,"  messageColors_%s." #FIELD "=c_uint(0x%08X)\n",name,(unsigned)numberValue(document,id,KEY,DEFAULT));
    UID_MESSAGE_COLORS(COLOR)
#undef COLOR
    append(source,"  messages_%s.setColors(messageColors_%s)\n",name,name);
    append(source,"  setFormMessageColors(messages_%s,[",name);
#define COLOR(FIELD,KEY,LABEL,STYLE,DEFAULT) STYLE,
    const char *const keys[]={UID_MESSAGE_COLORS(COLOR)};
#undef COLOR
#define COLOR(FIELD,KEY,LABEL,STYLE,DEFAULT) #FIELD,
    const char *const fields[]={UID_MESSAGE_COLORS(COLOR)};
#undef COLOR
    for (size_t i=0;i<sizeof(keys)/sizeof(*keys);++i) {
        if (i) append(source,", ");
        stringLiteral(source,keys[i]);
    }
    append(source,"],[");
    for (size_t i=0;i<sizeof(fields)/sizeof(*fields);++i)
        append(source,i ? ", messageColors_%s.%s" : "messageColors_%s.%s",name,fields[i]);
    append(source,"])\n");
    int mode=(int)numberValue(document,id,"data.sourceMode",UID_MESSAGE_ROWS);
    if (mode==UID_MESSAGE_ROWS) {
        uid_messages rows;
        if (uidMessagesGet(document,id,&rows)) { source->failed=1; return; }
        for (int i=0;i<rows.count;++i) {
            const xui_message_node_t *row=&rows.rows[i];
            append(source,"  messages_%s.addNode(",name);
            stringLiteral(source,row->sId);
            append(source,",");
            stringLiteral(source,row->sText);
            append(source,",");
            stringLiteral(source,row->sSender);
            append(source,",");
            stringLiteral(source,row->sTime);
            append(source,",null,null,c_int(%d),c_int(%d))\n",row->iType,row->iFlags);
        }
        uidMessagesClear(&rows);
    } else if (mode==UID_MESSAGE_TEXT) {
        const char *text=textValue(document,id,"data.importText");
        if (*text) {
            append(source,"  assert messages_%s.importText(",name);
            stringLiteral(source,text);
            append(source,")==0\n");
        }
    } else {
        const char *path=textValue(document,id,"data.sourcePath");
        if (*path) {
            append(source,"  auto messagePath_%s=",name);
            stringLiteral(source,path);
            append(source,"\n  if not path.isAbs(messagePath_%s) then\n"
                "   messagePath_%s=path.join(assetDirectory,messagePath_%s)\n  end\n",name,name,name);
            append(source,"  if file.exists(messagePath_%s) then\n"
                "   assert messages_%s.importText(file.readText(messagePath_%s))==0\n  end\n",name,name,name);
        }
    }
    int selected=(int)numberValue(document,id,"data.selected",1);
    if (selected>=0)
        append(source,"  if messages_%s.getNodeCount()>%d then\n   messages_%s.setSelected(c_int(%d))\n  end\n",
            name,selected,name,selected);
    append(source,"  messages_%s.setAutoScroll(c_int(%d))\n",name,numberValue(document,id,"behavior.autoScroll",1)!=0);
}

static void emitCascader(source_buffer *source,const uid_document *document,const uid_node_info *node)
{
    const char *name=node->name;
    uid_id id=node->id;
#define N(KEY,DEFAULT) numberValue(document,id,KEY,DEFAULT)
    const char *const textKeys[]={"text.placeholder","text.separator"};
    const char *const textSetters[]={"setPlaceholder","setSeparator"};
    for (int i=0;i<2;++i) {
        append(source,"  self.control_%s.%s(",name,textSetters[i]);
        stringLiteral(source,textValue(document,id,textKeys[i]));
        append(source,")\n");
    }
    const char *const keys[]={"behavior.showAllLevels","behavior.clearable","behavior.selectAnyLevel",
                             "behavior.expandTrigger","behavior.popupPlacement"};
    const char *const setters[]={"setShowAllLevels","setClearable","setSelectAnyLevel","setExpandTrigger","setPopupPlacement"};
    for (int i=0;i<5;++i)
        append(source,"  self.control_%s.%s(c_int(%d))\n",name,setters[i],(int)N(keys[i],i<2));
    uid_cascader_metrics metrics=uidCascaderMetrics(document,id,1);
    append(source,"  self.control_%s.setPopupSize(c_float(%.9g),c_float(%.9g),c_float(%.9g))\n",name,
        metrics.columnWidth,metrics.popupHeight,metrics.popupMaxHeight);
    append(source,"  self.control_%s.setMetrics(c_float(%.9g),c_float(%.9g))\n",name,
        metrics.itemHeight,metrics.borderWidth);
#define C(KEY,LABEL,STYLE,DEFAULT) (uint32_t)N(KEY,DEFAULT),
    const uint32_t placeholder[]={UID_CASCADER_PLACEHOLDER(C)},base[]={UID_PICKER_COLORS(C,"cascader")};
    const uint32_t colors[]={base[0],placeholder[0],base[1],base[2],base[3],base[4],base[5]};
    const uint32_t border[]={UID_PICKER_BORDER(C,"cascader")};
    const uint32_t arrows[]={UID_PICKER_ARROWS(C,"cascader",0x8C9AAFFFu,0x8C9AAFFFu)};
    const uint32_t buttons[]={UID_CASCADER_BUTTONS(C)},popup[]={UID_CASCADER_POPUP(C)};
#undef C
    emitInputColors(source,name,"setColors",colors,sizeof(colors)/sizeof(*colors));
    emitInputColors(source,name,"setBorderColors",border,sizeof(border)/sizeof(*border));
    emitInputColors(source,name,"setArrowColors",arrows,sizeof(arrows)/sizeof(*arrows));
    emitInputColors(source,name,"setButtonColors",buttons,sizeof(buttons)/sizeof(*buttons));
    emitInputColors(source,name,"setPopupColors",popup,sizeof(popup)/sizeof(*popup));

    uid_tree_items tree;
    if (uidCascaderItemsGet(document,id,&tree)!=UID_OK) { source->failed=1; return; }
    if (tree.count) {
        append(source,"  array<string> titles_%s=[",name);
        for (int i=0;i<tree.count;++i) {
            if (i) append(source,", ");
            stringLiteral(source,tree.items[i].text);
        }
        append(source,"]\n  array<c_int> values_%s=[",name);
        for (int i=0;i<tree.count;++i)
            append(source,i ? ", c_int(%d)" : "c_int(%d)",tree.items[i].value);
        append(source,"]\n  array<c_int> parents_%s=[",name);
        for (int i=0;i<tree.count;++i)
            append(source,i ? ", c_int(%d)" : "c_int(%d)",uidTreeFind(&tree,tree.items[i].parent));
        append(source,"]\n  array<c_uint> flags_%s=[",name);
        for (int i=0;i<tree.count;++i) {
            const uid_tree_item *item=&tree.items[i];
            unsigned flags=(item->enabled ? 0u : XUI_CASCADER_ITEM_DISABLED)|(item->leaf ? XUI_CASCADER_ITEM_LEAF : 0u);
            append(source,i ? ", c_uint(%u)" : "c_uint(%u)",flags);
        }
        append(source,"]\n  self.control_%s.setItems(titles_%s,values_%s,parents_%s,flags_%s)\n",name,name,name,name,name);
    }
    int values[XUI_CASCADER_PATH_CAPACITY];
    int depth=uidCascaderPath(&tree,(int)N("data.selectedPath",3),(int)N("behavior.selectAnyLevel",0),values);
    if (depth) {
        append(source,"  array<c_int> initialPath_%s=[",name);
        for (int i=0;i<depth;++i) append(source,i ? ", c_int(%d)" : "c_int(%d)",values[i]);
        append(source,"]\n  self.control_%s.setSelectedPath(initialPath_%s)\n",name,name);
    }
    uidTreeItemsClear(&tree);
#undef N
}

static void emitNavigation(source_buffer *source,const uid_document *document,const uid_node_info *node,int kind,const char *loadImage)
{
    uid_id id=node->id;
    const char *name=node->name;
#define N(KEY,DEFAULT) numberValue(document,id,KEY,DEFAULT)
#define C(KEY,LABEL,STYLE,DEFAULT) (uint32_t)N(KEY,DEFAULT),
#define M(KEY,LABEL,STYLE,DEFAULT,MIN,MAX) N(KEY,DEFAULT),
#define INT(method,key,initial) append(source,"  self.control_%s." method "(c_int(%d))\n",name,(int)N(key,initial))
#define COLOR(method,key,initial) append(source,"  self.control_%s." method "(c_uint(0x%08X))\n",name,(unsigned)N(key,initial))
    if (kind==UID_NAV_PAGE) {
        if (N("behavior.useTotal",0))
            append(source,"  self.control_%s.setTotal(c_int(%d),c_int(%d))\n",name,(int)N("data.totalCount",120),(int)N("data.pageSize",10));
        else INT("setPageCount","data.pageCount",12);
        append(source,"  self.control_%s.setCurrent(c_int(%d),c_int(0))\n",name,(int)N("data.current",1));
        INT("setWindowSize","data.windowSize",5);
        const char *const labels[]={"text.first","text.last","text.prev","text.next"};
        append(source,"  self.control_%s.setText(",name);
        for (int i=0;i<4;++i) {
            if (i) append(source,",");
            stringLiteral(source,textValue(document,id,labels[i]));
        }
        append(source,")\n");
        const double metrics[]={UID_PAGE_METRICS(M)};
        append(source,"  self.control_%s.setMetrics(c_float(%.9g),c_float(%.9g),c_float(%.9g),c_float(%.9g),c_float(%.9g))\n",
            name,metrics[0],metrics[1],metrics[2],metrics[3],metrics[4]);
        const uint32_t colors[]={UID_PAGE_COLORS(C)};
        emitInputColors(source,name,"setColors",colors,sizeof(colors)/sizeof(*colors));
        COLOR("setFocusColor","appearance.focusColor",0x5B9BE8FFu);
    } else if (kind==UID_NAV_CAROUSEL) {
        uid_sections pages;
        if (uidSectionsGet(document,id,UID_SECTION_CAROUSEL,&pages)!=UID_OK) { source->failed=1; return; }
        append(source,"  assert self.control_%s.setPageCount(c_int(%d))==0\n",name,pages.count);
        for (int i=0;i<pages.count;++i) {
            int page=pages.items[i].id;
            append(source,"  auto section_%s_%d=self.control_%s.getPageWidget(c_int(%d)) as Widget\n",name,page,name,i);
            append(source,"  section_%s_%d.setLayoutType(xui.XUI_LAYOUT_MANUAL)\n",name,page);
        }
        int current=(int)fmin(pages.count-1,N("data.current",0));
        uidSectionsClear(&pages);
        append(source,"  self.control_%s.setCurrent(c_int(%d),c_int(0))\n",name,current);
        INT("setLoop","behavior.loop",1);
        append(source,"  self.control_%s.setAutoPlay(c_int(%d),c_float(%.9g))\n",
            name,(int)N("behavior.autoPlay",0),N("behavior.autoInterval",3));
        INT("setIndicatorsVisible","behavior.showIndicators",1);
        INT("setArrowsOnHover","behavior.arrowsOnHover",1);
        const double metrics[]={UID_CAROUSEL_METRICS(M)};
        append(source,"  self.control_%s.setMetrics(c_float(%.9g),c_float(%.9g),c_float(%.9g),c_float(%.9g))\n",
            name,metrics[0],metrics[1],metrics[2],metrics[3]);
        const uint32_t colors[]={UID_CAROUSEL_COLORS(C)};
        emitInputColors(source,name,"setColors",colors,sizeof(colors)/sizeof(*colors));
        COLOR("setFocusColor","appearance.focusColor",0x5B9BE8FFu);
    } else {
        uid_breadcrumb_items items;
        if (uidBreadcrumbItemsGet(document,id,&items)!=UID_OK) { source->failed=1; return; }
        for (int i=0;i<items.count;++i) {
            const xui_breadcrumb_item_t *item=&items.items[i];
            append(source,"  self.control_%s.addItem(",name);
            stringLiteral(source,item->sText);
            append(source,",c_int(%d),c_int(%d))\n",item->bClickable,item->iValue);
        }
        uidBreadcrumbItemsClear(&items);
        append(source,"  self.control_%s.setSeparator(",name);
        stringLiteral(source,textValue(document,id,"text.separator"));
        append(source,")\n");
        const double metrics[]={UID_BREADCRUMB_METRICS(M)};
        append(source,"  self.control_%s.setMetrics(c_float(%.9g),c_float(%.9g),c_float(%.9g))\n",name,metrics[0],metrics[1],metrics[2]);
        const uint32_t colors[]={UID_BREADCRUMB_TEXT_COLORS(C)};
        emitInputColors(source,name,"setTextColors",colors,sizeof(colors)/sizeof(*colors));
        COLOR("setSeparatorColor","appearance.separatorColor",0x6B7F95FFu);
        COLOR("setBackgroundColor","appearance.backgroundColor",0);
        emitDisplayArtwork(source,document,node,UID_ARTWORK_BREADCRUMB,loadImage);
    }
#undef COLOR
#undef INT
#undef M
#undef C
#undef N
}

static int inputDecorationAssets(const uid_input_decorations *decorations)
{
    for (int i=0;i<decorations->count;++i)
        if (decorations->rows[i].source && *decorations->rows[i].source) return 1;
    return 0;
}

static void emitInputDecorationRows(source_buffer *source,const uid_document *document,const uid_node_info *node,
                                    const char *loadImage)
{
    if (!uidLayoutHas(document,node->id,"data.decorations")) return;
    uid_input_decorations decorations;
    if (uidInputDecorationsGet(document,node->id,&decorations)!=UID_OK) { source->failed=1; return; }
    int images=inputDecorationAssets(&decorations);
    const char *name=node->name;
    if (images) append(source,"  auto inputProxy_%s=ui.proxy()\n  try\n",name);
    for (int i=0;i<decorations.count;++i) {
        const uid_input_decoration_row *row=&decorations.rows[i];
        int image=row->source && *row->source;
        if (image) {
            append(source,"   auto inputImage_%s_%d=%s(inputProxy_%s,assetDirectory,",name,i,loadImage,name);
            stringLiteral(source,row->source);
            append(source,")\n   try\n");
            const double empty[]={0,0,0,0};
            const double *crop=lround(row->crop[2])>0 && lround(row->crop[3])>0 ? row->crop : empty;
            emitCanvasRect(source,"    ",name,i,"input_crop",crop);
        }
        append(source,"%s self.control_%s.decorationAdd(c_int(%d),c_int(%d),",
            image ? "   " : images ? "  " : " ",name,row->side,row->kind);
        if (row->text && *row->text) stringLiteral(source,row->text);
        else append(source,"null");
        append(source,",c_float(%.9g),null,null,c_int(%d),",row->width,row->icon);
        if (image) append(source,"inputImage_%s_%d",name,i);
        else append(source,"null");
        append(source,",c_int(%d),c_float(%.9g)",row->visibility,row->padding);
        for (int j=0;j<UID_INPUT_DECORATION_COLORS;++j)
            append(source,",c_uint(0x%08X)",(unsigned)row->colors[j]);
        if (image) {
            append(source,",input_crop_%s_%d)\n   finally\n    if inputImage_%s_%d!=null then\n",
                name,i,name,i);
            append(source,"     (inputImage_%s_%d as Surface).close()\n    end\n   end\n",name,i);
        } else append(source,")\n");
    }
    if (images) append(source,"  finally\n   inputProxy_%s.close()\n  end\n",name);
    uidInputDecorationsClear(&decorations);
}

static void emitInputControl(source_buffer *source,const uid_document *document,const uid_node_info *node,int kind)
{
    const char *name=node->name;
    uid_id id=node->id;
#define N(KEY,DEFAULT) numberValue(document,id,KEY,DEFAULT)
#define C(FIELD,KEY,NAME,STYLE,DEFAULT) (uint32_t)N(KEY,DEFAULT),
#define VAR(method) append(source,"  self.control_%s." method "(",name)
#define STRING(method,key) do { VAR(method); stringLiteral(source,textValue(document,id,key)); append(source,")\n"); } while (0)
#define INT(method,key,initial) append(source,"  self.control_%s." method "(c_int(%d))\n",name,(int)N(key,initial))
#define FLOAT(method,key,initial) append(source,"  self.control_%s." method "(c_float(%.9g))\n",name,N(key,initial))
    if (kind==UID_INPUT_SINGLE) {
#define HAS(KEY) uidLayoutHas(document,id,KEY)
        if (HAS("text.placeholder")) STRING("setPlaceholder","text.placeholder");
        if (HAS("text.maxLength")) INT("setMaxLength","text.maxLength",0);
        if (HAS("text.align")) INT("setTextAlign","text.align",0);
        if (HAS("behavior.password")) INT("setPassword","behavior.password",0);
        if (HAS("behavior.readonly")) INT("setReadonly","behavior.readonly",0);
        if (HAS("behavior.error")) INT("setError","behavior.error",0);
        if (HAS("metrics.borderWidth")) FLOAT("setBorderWidth","metrics.borderWidth",1);
        if (HAS("value.selectionStart") || HAS("value.selectionEnd"))
            append(source,"  self.control_%s.setSelection(c_int(%d),c_int(%d))\n",
                name,(int)N("value.selectionStart",0),(int)N("value.selectionEnd",0));
        if (uidSingleInputBaseColorsAuthored(document,id)) {
            const uint32_t colors[]={(uint32_t)N("appearance.backgroundColor",0xFFFFFFFFu),
                (uint32_t)N("appearance.textColor",0x233246FFu),
                HAS("appearance.borderColor") ? (uint32_t)N("appearance.borderColor",0x9EB6D1FFu) : 0xB9C7D8FFu,
                HAS("appearance.focusBorderColor") ? (uint32_t)N("appearance.focusBorderColor",0x317ED6FFu) : 0x4178BCFFu};
            emitInputColors(source,name,"setColors",colors,sizeof(colors)/sizeof(*colors));
        }
#define AUTHORED(FIELD,KEY,LABEL,STYLE,INITIAL) || HAS(KEY)
        if (0 UID_SINGLE_INPUT_EXTENDED_COLORS(AUTHORED)) {
            const uint32_t colors[]={UID_SINGLE_INPUT_EXTENDED_COLORS(C)};
            emitInputColors(source,name,"setExtendedColors",colors,sizeof(colors)/sizeof(*colors));
        }
        if (0 UID_SINGLE_INPUT_ERROR_COLORS(AUTHORED)) {
            const uint32_t colors[]={UID_SINGLE_INPUT_ERROR_COLORS(C)};
            emitInputColors(source,name,"setErrorColors",colors,sizeof(colors)/sizeof(*colors));
        }
#undef AUTHORED
#undef HAS
    } else if (kind==UID_INPUT_TAGS) {
        STRING("setPlaceholder","text.placeholder");
        STRING("setText","text.inputText");
        INT("setMaxTags","behavior.maxTags",0);
        INT("setMaxLength","text.maxLength",0);
        uid_tag_items tags;
        if (uidTagItemsGet(document,id,&tags)!=UID_OK) { source->failed=1; return; }
        int limit=(int)N("behavior.maxTags",0);
        int capped=limit>0 && tags.count>limit;
        if (tags.count) {
            if (capped) append(source,"  for initialTag in ");
            else VAR("setTags");
            append(source,"[");
            for (int i=0;i<tags.count;++i) {
                if (i) append(source,", ");
                stringLiteral(source,tags.items[i]);
            }
            if (capped) {
                append(source,"]\n    if self.control_%s.getTagCount()>=%d then\n      break\n    end\n",name,limit);
                append(source,"    self.control_%s.addTag(initialTag)\n  end\n",name);
            } else append(source,"])\n");
        }
        uidTagItemsClear(&tags);
        const uint32_t base[]={UID_TAG_BASE_COLORS(C)}, extra[]={UID_TAG_EXTENDED_COLORS(C)};
        emitInputColors(source,name,"setColors",base,sizeof(base)/sizeof(*base));
        emitInputColors(source,name,"setExtendedColors",extra,sizeof(extra)/sizeof(*extra));
        append(source,"  self.control_%s.setVisualMetrics(c_float(%.9g),c_float(%.9g))\n",
            name,N("metrics.borderWidth",1),N("metrics.tagHeight",22));
    } else if (kind==UID_INPUT_NUMBER) {
        double low,high;
        uidNumericRange(document,id,&low,&high);
        append(source,"  self.control_%s.setRange(c_float(%.9g),c_float(%.9g))\n",name,low,high);
        FLOAT("setStep","value.step",1);
        INT("setInteger","value.integer",0);
        INT("setPrecision","value.precision",2);
        INT("setReadonly","behavior.readonly",0);
        INT("setSpinnerVisible","behavior.spinnerVisible",1);
        FLOAT("setSpinnerWidth","metrics.spinnerWidth",22);
        append(source,"  setFormInputPlaceholder(self.control_%s.getInputWidget() as Widget,",name);
        stringLiteral(source,textValue(document,id,"text.placeholder"));
        append(source,")\n");
        FLOAT("setValue","value.value",25);
        if (N("behavior.textOverride",0)) STRING("setText","text.rawText");
        const uint32_t base[]={UID_NUMERIC_BASE_COLORS(C)}, extra[]={UID_NUMERIC_EXTENDED_COLORS(C)}, spinner[]={UID_NUMERIC_SPINNER_COLORS(C)};
        emitInputColors(source,name,"setColors",base,sizeof(base)/sizeof(*base));
        emitInputColors(source,name,"setExtendedColors",extra,sizeof(extra)/sizeof(*extra));
        emitInputColors(source,name,"setSpinnerColors",spinner,sizeof(spinner)/sizeof(*spinner));
        FLOAT("setBorderWidth","metrics.borderWidth",1);
    } else {
        STRING("setText","data.text");
        INT("setMaxLength","text.maxLength",0);
        STRING("setPlaceholder","text.placeholder");
        INT("setReadonly","behavior.readonly",0);
        INT("setWordWrap","behavior.wordWrap",1);
        append(source,"  self.control_%s.setLineNumbers(c_int(%d),c_float(%.9g))\n",
            name,(int)N("behavior.lineNumbers",1),N("metrics.lineNumberWidth",42));
        append(source,"  self.control_%s.setVisualMetrics(c_float(%.9g),c_float(%.9g))\n",
            name,N("metrics.borderWidth",1),N("metrics.lineGap",2));
        const uint32_t base[]={UID_TEXT_BASE_COLORS(C)}, extra[]={UID_TEXT_EXTENDED_COLORS(C)}, gutter[]={UID_TEXT_GUTTER_COLORS(C)};
        emitInputColors(source,name,"setColors",base,sizeof(base)/sizeof(*base));
        emitInputColors(source,name,"setExtendedColors",extra,sizeof(extra)/sizeof(*extra));
        emitInputColors(source,name,"setLineNumberColors",gutter,sizeof(gutter)/sizeof(*gutter));
    }
#undef FLOAT
#undef INT
#undef STRING
#undef VAR
#undef C
#undef N
    if (kind==UID_INPUT_SINGLE && !uidLayoutHas(document,id,"data.menuTitles")) return;
    uid_input_titles titles;
    if (uidInputTitlesGet(document,id,&titles)!=UID_OK) { source->failed=1; return; }
    for (int i=0;i<XUI_INPUT_MENU_COUNT;++i) {
        if (!titles.text[i]) continue;
        if (kind==UID_INPUT_TAGS) append(source,"  setFormInputMenu(self.control_%s.getInputWidget() as Widget,c_int(%d),",name,i);
        else append(source,"  self.control_%s.setMenuTitle(c_int(%d),",name,i);
        stringLiteral(source,titles.text[i]);
        append(source,")\n");
    }
    uidInputTitlesClear(&titles);
}

static void emitTextFind(source_buffer *source,const uid_document *document,const uid_node_info *node,int mode,int forWindow)
{
    xui_find_options_t options=uidTextFindOptions(document,node->id);
    if (!*options.sPattern) return;
    if (forWindow && uidTextFindHasRange(&options)) options.iFlags|=XUI_FIND_SELECTION;
    int backward=mode==2 || (options.iFlags&XUI_FIND_BACKWARD);
    int selection=(options.iFlags&XUI_FIND_SELECTION) && options.iRangeEnd<0 && options.iRangeStart==0;
    if (selection)
        append(source,"  auto rangeStart_%s,rangeEnd_%s=self.control_%s.getSelection()\n",node->name,node->name,node->name);
    append(source,backward ? "  formTextFindPrevious(self.control_%s," : "  formTextFindNext(self.control_%s,",node->name);
    stringLiteral(source,options.sPattern);
    append(source,",");
    stringLiteral(source,options.sReplacement);
    append(source,",c_uint(%u),c_int(%d),",options.iFlags,options.iStartOffset);
    if (selection) append(source,"rangeStart_%s,rangeEnd_%s)\n",node->name,node->name);
    else append(source,"c_int(%d),c_int(%d))\n",options.iRangeStart,options.iRangeEnd);
}

static int textStartupAuthored(const uid_document *document,uid_id id)
{
    return uidLayoutHas(document,id,"value.selectionStart") || uidLayoutHas(document,id,"value.selectionEnd") ||
        uidLayoutHas(document,id,"value.scrollX") || uidLayoutHas(document,id,"value.scrollY") ||
        numberValue(document,id,"find.previewMode",0)!=0;
}

static void emitTextStartup(source_buffer *source,const uid_document *document,const uid_node_info *node)
{
    uid_id id=node->id;
    int mode=(int)numberValue(document,id,"find.previewMode",0);
    double x=numberValue(document,id,"value.scrollX",0),y=numberValue(document,id,"value.scrollY",0);
    int start=(int)numberValue(document,id,"value.selectionStart",0),end=(int)numberValue(document,id,"value.selectionEnd",0);
    if (uidLayoutHas(document,id,"value.selectionStart") || uidLayoutHas(document,id,"value.selectionEnd"))
        append(source,"  self.control_%s.setSelection(c_int(%d),c_int(%d))\n",node->name,start,end);
    if (mode) emitTextFind(source,document,node,mode,0);
    if (uidLayoutHas(document,id,"value.scrollX") || uidLayoutHas(document,id,"value.scrollY"))
        append(source,"  self.control_%s.setScroll(c_float(%.9g),c_float(%.9g))\n",node->name,x,y);
}

static void emitInputHelpers(source_buffer *source,int tags,int numeric,int find)
{
    if (tags) append(source,"\nextern \"xuiInputSetMenuTitle\" @header(\"xge3_runtime.h\") @no_raise @c_cstr(2) "
        "func setFormInputMenu(Widget widget,c_int command,string title) as c_int\n");
    if (numeric) append(source,"\nextern \"xuiInputSetPlaceholder\" @header(\"xge3_runtime.h\") @no_raise @c_cstr(1) "
        "func setFormInputPlaceholder(Widget widget,string text) as c_int\n");
    if (!find) return;
    const char *const commands[]={"Next","Previous"};
    for (int i=0;i<2;++i) {
        append(source,"\nextern \"xuiTextEditFind%s\" @header(\"xge3_runtime.h\") @no_raise",commands[i]);
        static const char fields[]=
            " @c_pack(1,\"xui_find_options_t\",1,6) @c_pack_size(1,\"iSize\",\"uint32_t\")"
            " @c_pack_field(1,\"sPattern\",1,\"c_string\") @c_pack_field(1,\"sReplacement\",2,\"c_string\")"
            " @c_pack_field(1,\"iFlags\",3,\"value\") @c_pack_field(1,\"iStartOffset\",4,\"value\")"
            " @c_pack_field(1,\"iRangeStart\",5,\"value\") @c_pack_field(1,\"iRangeEnd\",6,\"value\") ";
        appendBytes(source,fields,sizeof(fields)-1);
        append(source,"func formTextFind%s(xui.TextEdit editor,string pattern,string replacement,c_uint flags,"
            "c_int start,c_int rangeStart,c_int rangeEnd) as c_int\n",commands[i]);
    }
}

static void emitLayout(source_buffer *source,const uid_layout_settings *s,const char *target,const char *suffix,int part)
{
    if ((part==UID_LAYOUT_PLACE && !s->place) || (part==UID_LAYOUT_CONTENT && !s->content && !s->table)) return;
    const char *tag=part==UID_LAYOUT_PLACE ? "place" : "contents";
    if (part==UID_LAYOUT_PLACE ? s->place : s->content) {
        append(source,"  auto layout_%s_%s=%s.getLayout()\n",tag,suffix,target);
        int margin=0,padding=0;
#define SET_INTEGER(M,V) append(source,"  layout_%s_%s." #M "=c_int(%d)\n",tag,suffix,(int)(V))
#define SET_NUMBER(M,V) append(source,"  layout_%s_%s." #M "=c_float(%.9g)\n",tag,suffix,(V))
#define SET_FACTOR(M,V) SET_NUMBER(M,V)
#define SET_PIXEL(M,V) SET_NUMBER(M,V)
#define SET_MAXIMUM(M,V) SET_NUMBER(M,(V)>0 ? (V) : (double)XUI_LAYOUT_UNBOUNDED)
#define SET_MARGIN(M,V) do { \
    if (!margin++) append(source,"  auto margin_%s=layout_%s_%s.tMargin\n",suffix,tag,suffix); \
    append(source,"  margin_%s." #M "=c_int(%ld)\n",suffix,lround(V)); \
} while (0)
#define SET_PADDING(M,V) do { \
    if (!padding++) append(source,"  auto padding_%s=layout_%s_%s.tPadding\n",suffix,tag,suffix); \
    append(source,"  padding_%s." #M "=c_int(%ld)\n",suffix,lround(V)); \
} while (0)
#define FIELD_INDEX(KIND,MEMBER) UID_LAYOUT_FIELD_##KIND##_##MEMBER
#define ACTIVE(KIND,MEMBER) (s->active&(UINT64_C(1)<<FIELD_INDEX(KIND,MEMBER)))
#define FIELD(PART,KIND,MEMBER,KEY,LABEL,DEFAULT,MIN,MAX,OPTIONS) \
        if (part==UID_LAYOUT_##PART && ACTIVE(KIND,MEMBER)) \
            SET_##KIND(MEMBER,s->values[FIELD_INDEX(KIND,MEMBER)]);
        UID_LAYOUT_FIELDS(FIELD)
#undef FIELD
        if (part==UID_LAYOUT_CONTENT && s->host_overflow)
            SET_INTEGER(iOverflow,s->values[FIELD_INDEX(INTEGER,iOverflow)]);
#undef SET_MARGIN
#undef SET_PADDING
#undef SET_MAXIMUM
#undef SET_PIXEL
#undef SET_FACTOR
#undef SET_NUMBER
#undef SET_INTEGER
        if (margin) append(source,"  layout_%s_%s.tMargin=margin_%s\n",tag,suffix,suffix);
        if (padding) append(source,"  layout_%s_%s.tPadding=padding_%s\n",tag,suffix,suffix);
#define LIMIT(AXIS) \
        if (part==UID_LAYOUT_PLACE && (ACTIVE(PIXEL,fMin##AXIS) || ACTIVE(MAXIMUM,fMax##AXIS))) \
            append(source,"  if layout_%s_%s.fMax" #AXIS "<layout_%s_%s.fMin" #AXIS " then\n" \
                "   layout_%s_%s.fMax" #AXIS "=layout_%s_%s.fMin" #AXIS "\n  end\n", \
                tag,suffix,tag,suffix,tag,suffix,tag,suffix);
        LIMIT(Width)
        LIMIT(Height)
#undef LIMIT
#undef ACTIVE
#undef FIELD_INDEX
        append(source,"  assert %s.setLayout(layout_%s_%s)==0\n",target,tag,suffix);
    }
    if (part!=UID_LAYOUT_CONTENT || !s->table) return;
    append(source,"  %s.setTableSize(c_int(%d),c_int(%d))\n",target,s->rows,s->columns);
    int declared=0;
    for (int column=0;column<2;++column) {
        const uid_layout_axis *axis=&s->axes[column];
        int count=column ? s->columns : s->rows;
        for (int i=0;i<axis->count;++i) {
            const uid_layout_track *track=&axis->items[i];
            if (track->index>=count) continue;
            if (!declared++)
                append(source,"  auto track_%s=xui.TableTrack()\n  track_%s.fShrink=c_float(1)\n",suffix,suffix);
            append(source,"  track_%s.iSizeMode=c_int(%d)\n  track_%s.fValue=c_float(%.9g)\n"
                "  track_%s.fMin=c_float(%.9g)\n  track_%s.fMax=c_float(%.9g)\n"
                "  track_%s.fWeight=c_float(%.9g)\n",
                suffix,track->mode,suffix,track->value,suffix,track->minimum,
                suffix,track->maximum>=0 ? track->maximum : XUI_LAYOUT_UNBOUNDED,suffix,track->weight);
            append(source,"  %s.%s(c_int(%d),track_%s)\n",target,
                column ? "setTableColumn" : "setTableRow",track->index,suffix);
        }
    }
}

static void emitNodeLayout(source_buffer *source,const uid_document *doc,const uid_node_info *node,const char *instance)
{
    uid_layout_settings settings;
    int result=uidLayoutLoad(doc,node->id,&settings);
    if (result) {
        source->failed=1;
        uidLayoutClear(&settings);
        return;
    }
    char widget[UID_ID_CAPACITY+32], target[UID_ID_CAPACITY+32], suffix[UID_ID_CAPACITY+16];
    if (!node->parent) {
        emitLayout(source,&settings,"root","root",UID_LAYOUT_PLACE);
        emitLayout(source,&settings,"root","root",UID_LAYOUT_CONTENT);
    } else if (settings.place || settings.content || settings.table) {
        int split=!strcmp(node->type,"xui.splitLayout");
        int dock=!strcmp(node->type,"xui.dockPanel");
        int section=uidSectionKind(node->type);
        const char *host=NULL;
        if (!strcmp(node->type,"xui.panel")) host="panel_client";
        else if (!strcmp(node->type,"xui.window")) host="window_client";
        else if (!strcmp(node->type,"xui.popup")) host="popup_content";
        else if (scrollHost(node->type)) host="scroll_content";
        snprintf(suffix,sizeof(suffix),"control_%s",node->name);
        snprintf(widget,sizeof(widget),"layout_widget_%s",node->name);
        if (settings.place || (!host && !split && !dock && !section))
            append(source,"  Widget %s=%s%s\n",widget,instance,node->name);
        emitLayout(source,&settings,widget,suffix,UID_LAYOUT_PLACE);
        if (settings.content || settings.table) {
            if (split) {
                uid_split_panes panes;
                result=uidSplitPanesGet(doc,node->id,&panes,NULL);
                if (!result) {
                    for (int i=0;i<panes.count;++i) {
                        snprintf(target,sizeof(target),"pane%d_%s",i,node->name);
                        emitLayout(source,&settings,target,target,UID_LAYOUT_CONTENT);
                    }
                    uidSplitPanesClear(&panes);
                }
            } else if (dock) {
                uid_value value;
                uid_dock_windows windows;
                result=uidGetProperty(doc,node->id,"windows",&value);
                if (!result) result=uidDockWindowsRead(value.text,&windows);
                if (!result) {
                    for (int i=0;i<windows.count;++i) {
                        snprintf(target,sizeof(target),"dock_client_%s_%d",node->name,windows.items[i].id);
                        emitLayout(source,&settings,target,target,UID_LAYOUT_CONTENT);
                    }
                    uidDockWindowsClear(&windows);
                }
            } else if (section) {
                uid_sections sections;
                result=uidSectionsGet(doc,node->id,section,&sections);
                if (!result) {
                    for (int i=0;i<sections.count;++i) {
                        snprintf(target,sizeof(target),"section_%s_%d",node->name,sections.items[i].id);
                        emitLayout(source,&settings,target,target,UID_LAYOUT_CONTENT);
                    }
                    uidSectionsClear(&sections);
                }
            } else {
                if (host) snprintf(widget,sizeof(widget),"%s_%s",host,node->name);
                emitLayout(source,&settings,widget,suffix,UID_LAYOUT_CONTENT);
            }
        }
    }
    if (result) source->failed=1;
    uidLayoutClear(&settings);
}

static void emitButtonArtwork(source_buffer *source,const char *name,const char *loadImage,int part,
                              const char *path,const double crop[4],const uid_button_patch *patch,uint32_t state)
{
    append(source,"   auto button_asset_%s_%d=%s(button_proxy_%s,assetDirectory,",name,part,loadImage,name);
    stringLiteral(source,path);
    append(source,")\n   if button_asset_%s_%d!=null then\n    auto image=button_asset_%s_%d as Surface\n    try\n",
        name,part,name,part);
    xui_rect_t rect=uidButtonSourceRect(crop);
    const double bounds[]={rect.fX,rect.fY,rect.fW,rect.fH};
    emitCanvasRect(source,"     ",name,part,"button_crop",bounds);
    if (patch) {
        append(source,"     auto edges=xui.Thickness()\n");
        static const char *const sides[]={"fLeft","fTop","fRight","fBottom"};
        for (int i=0;i<4;++i) append(source,"     edges.%s=c_int(%ld)\n",sides[i],lround(patch->slice[i]));
        append(source,"     self.control_%s.setPatch(c_uint(%u),image,button_crop_%s_%d,edges,c_uint(0x%08X),c_int(%d))\n",
            name,(unsigned)state,name,part,(unsigned)patch->color,patch->mode);
    } else append(source,"     self.control_%s.%s(image,button_crop_%s_%d)\n",
        name,part==0 ? "setIcon" : "setBadgeSurface",name,part);
    append(source,"    finally\n     image.close()\n    end\n   end\n");
}

static int buttonAssetPaths(const uid_document *doc,uid_id node,uid_button_patches *patches)
{
    if (uidButtonPatchesGet(doc,node,patches)!=UID_OK) return -1;
    int used=*textValue(doc,node,"data.iconSource") || *textValue(doc,node,"data.badgeSource");
    for (int i=0;i<UID_BUTTON_STATES;++i)
        used|=patches->items[i].source && *patches->items[i].source;
    return used;
}

static void emitButtonFields(source_buffer *source,const uid_document *doc,const uid_node_info *node,const char *loadImage)
{
    const char *name=node->name;
#define N(KEY,DEF) numberValue(doc,node->id,KEY,DEF)
#define HAS(KEY) uidLayoutHas(doc,node->id,KEY)
    int selectable,selected;
    if (uidButtonSelection(doc,node->id,&selectable,&selected)) {
        append(source,"  self.control_%s.setSelectable(c_int(%d))\n",name,selectable);
        if (selectable) append(source,"  self.control_%s.setSelected(c_int(%d))\n",name,selected);
    }
    if (HAS("appearance.disabledTextColor"))
        append(source,"  self.control_%s.setDisabledTextColor(c_uint(0x%08X))\n",name,(unsigned)N("appearance.disabledTextColor",0x8C9AAFFFu));
    if (HAS("text.flags")) append(source,"  self.control_%s.setTextFlags(c_uint(%u))\n",name,(unsigned)N("text.flags",273));
    for (int i=0;i<UID_BUTTON_STATES;++i) {
        const uid_button_visual *v=&uidButtonVisuals()[i];
        if (!uidButtonVisualAuthored(doc,node->id,v)) continue;
        append(source,"  auto fill_%s_%d,edge_%s_%d,border_%s_%d=self.control_%s.getStateVisual(c_uint(%u))\n",
            name,i,name,i,name,i,name,(unsigned)v->state);
        append(source,"  self.control_%s.setStateVisual(c_uint(%u),",name,(unsigned)v->state);
        if (HAS(v->fill)) append(source,"c_uint(0x%08X)",(unsigned)N(v->fill,0));
        else append(source,"fill_%s_%d",name,i);
        if (HAS(v->width)) append(source,",c_float(%.9g)",N(v->width,0));
        else append(source,",edge_%s_%d",name,i);
        if (HAS(v->border)) append(source,",c_uint(0x%08X)",(unsigned)N(v->border,0));
        else append(source,",border_%s_%d",name,i);
        append(source,")\n");
    }
    if (HAS("appearance.iconColor")) append(source,"  self.control_%s.setIconColor(c_uint(0x%08X))\n",name,(unsigned)N("appearance.iconColor",0x233246FFu));
    if (HAS("behavior.iconPlacement") || HAS("metrics.iconSize") || HAS("metrics.iconGap"))
        append(source,"  self.control_%s.setIconLayout(c_int(%d),c_float(%.9g),c_float(%.9g))\n",
            name,(int)N("behavior.iconPlacement",0),N("metrics.iconSize",16),N("metrics.iconGap",6));
    if (HAS("badge.visible")) append(source,"  self.control_%s.setBadgeVisible(c_int(%d))\n",name,N("badge.visible",0)!=0);
    if (HAS("badge.anchor")) append(source,"  self.control_%s.setBadgeAnchor(c_int(%d))\n",name,(int)N("badge.anchor",0));
    if (HAS("badge.offsetX") || HAS("badge.offsetY"))
        append(source,"  self.control_%s.setBadgeOffset(c_float(%.9g),c_float(%.9g))\n",name,N("badge.offsetX",0),N("badge.offsetY",0));
    if (HAS("metrics.badgeSize")) append(source,"  self.control_%s.setBadgeSize(c_float(%.9g))\n",name,N("metrics.badgeSize",12));
    uid_button_patches patches;
    int assets=buttonAssetPaths(doc,node->id,&patches);
    if (assets<0) source->failed=1;
    if (assets>0) {
        append(source,"  auto button_proxy_%s=ui.proxy()\n  try\n",name);
        const char *const files[]={"data.iconSource","data.badgeSource"};
        const char *const keys[][4]={{"icon.x","icon.y","icon.w","icon.h"},{"badge.sourceX","badge.sourceY","badge.sourceW","badge.sourceH"}};
        for (int i=0;i<2;++i) {
            const char *file=textValue(doc,node->id,files[i]);
            if (!*file) continue;
            double crop[4];
            for (int j=0;j<4;++j) crop[j]=N(keys[i][j],0);
            emitButtonArtwork(source,name,loadImage,i,file,crop,NULL,0);
        }
        for (int i=0;i<UID_BUTTON_STATES;++i) {
            const uid_button_patch *row=&patches.items[i];
            if (row->source && *row->source)
                emitButtonArtwork(source,name,loadImage,i+2,row->source,row->crop,row,uidButtonVisuals()[i].state);
        }
        append(source,"  finally\n   button_proxy_%s.close()\n  end\n",name);
    }
    uidButtonPatchesClear(&patches);
#undef HAS
#undef N
}

static int pickerOpensAtStartup(const uid_document* document,const uid_node_info* node)
{
    return (!strcmp(node->type,"xui.colorPicker") || !strcmp(node->type,"xui.datePicker") ||
        !strcmp(node->type,"xui.cascader") || !strcmp(node->type,"xui.comboBox")) &&
        numberValue(document,node->id,"behavior.open",0) &&
        numberValue(document,node->id,"visible",1) && numberValue(document,node->id,"enabled",1);
}

static void emitControls(source_buffer* source, const uid_document* document, const uid_node_info* parent, const char* loadImage,uid_id onlyChild)
{
    uid_node_info node;
    int root = parent->id == uidDocumentRoot(document);
    for (int i = 0; i < uidNodeCount(document); ++i) {
        if (uidNodeAt(document, i, &node) != UID_OK || node.parent != parent->id || (onlyChild && node.id!=onlyChild)) continue;
        const xide_form_control* control = xideFormControl(node.type);
        if (!strcmp(node.type,"xui.msgTip")) {
            emitMsgTip(source,document,&node,loadImage);
            emitManagedCommon(source,document,&node,"widget");
            continue;
        }
        if (!strcmp(node.type,"xui.fileDialog")) {
            emitFileDialog(source,document,&node);
            emitManagedCommon(source,document,&node,"window");
            continue;
        }
        if (!strcmp(node.type,"xui.msgBox")) {
            emitMsgBox(source,document,&node,loadImage);
            emitManagedCommon(source,document,&node,"window");
            continue;
        }
        if (!strcmp(node.type,"xui.toast")) {
            emitToast(source,document,&node);
            continue;
        }
        int window=!strcmp(node.type,"xui.window");
        int list=!strcmp(node.type,"xui.listView");
        int visible=numberValue(document,node.id,"visible",1)!=0;
        int menu=uidMenuKind(node.type);
        int menuPopup=menu==UID_MENU_POPUP;
        int popup=!strcmp(node.type,"xui.popup");
        int markdown=uidMarkdownKind(node.type);
        const char* instance=popup ? "self.popupAnchor_" : menuPopup ? "self.menuAnchor_" : "self.control_";
        if (window) append(source,"  self.control_%s=createFormWindow(ui,c_int(1))\n",node.name);
        else if (markdown) emitMarkdown(source,document,&node,markdown);
        else if (!strcmp(node.type,"xui.flowGraph")) emitFlowGraph(source,document,&node);
        else if (uidGraphIsWorkflow(node.type)) emitWorkflow(source,document,&node);
        else if (!emitScalarControl(source, document, &node))
            append(source, "  self.control_%s=ui.%s()\n", node.name, control->factory);
        if (popup || menuPopup) {
            append(source,"  %s%s=ui.widget()\n",instance,node.name);
            append(source,"  assert %s%s.setHitTestVisible(c_int(0))==0\n",instance,node.name);
        }
        int enabled=numberValue(document,node.id,"enabled",1)!=0;
        if (menuPopup) {
            if (!visible) append(source,"  assert %s%s.setVisible(c_int(0))==0\n",instance,node.name);
            if (!enabled) append(source,"  assert %s%s.setEnabled(c_int(0))==0\n",instance,node.name);
        }
        geometry(source, document, &node, instance);
        if (menu) emitMenu(source,document,&node,menu);
        if (popup) emitPopup(source,document,&node);
        emitDisplay(source,document,&node,loadImage);
        int inputKind=uidInputKind(node.type);
        int navigation=uidNavigationKind(node.type);
        int colorPicker=!strcmp(node.type,"xui.colorPicker"), datePicker=!strcmp(node.type,"xui.datePicker");
        int cascader=!strcmp(node.type,"xui.cascader");
        int combo=!strcmp(node.type,"xui.comboBox");
        int message=!strcmp(node.type,"xui.messageList");
        int timeline=!strcmp(node.type,"xui.timeLineView");
        int propertyGrid=!strcmp(node.type,"xui.propertyGrid");
        int terminal=!strcmp(node.type,"xui.terminal");
        int selection=uidSelectionKind(node.type);
        if (selection && selection!=UID_SELECTION_CHECKBOX) emitSelection(source,document,&node,selection,loadImage);
        if (combo) emitCombo(source,document,&node);
        if (!strcmp(node.type,"xui.codeEdit")) emitCodeEdit(source,document,&node);
        if (cascader) emitCascader(source,document,&node);
        if (datePicker) emitDatePicker(source,document,&node);
        if (colorPicker) emitColorPicker(source,document,&node);
        if (navigation) emitNavigation(source,document,&node,navigation,loadImage);
        if (inputKind && inputKind!=UID_INPUT_SINGLE) emitInputControl(source,document,&node,inputKind);
        int button=!strcmp(node.type,"xui.button");
        if (button && uidLayoutHas(document,node.id,"behavior.semantic"))
            append(source,"  assert self.control_%s.setSemantic(c_int(%d))==0\n",node.name,
                (int)numberValue(document,node.id,"behavior.semantic",0));
        if (control->textSetter) {
            append(source, "  self.control_%s.%s(", node.name, control->textSetter);
            stringLiteral(source, textValue(document, node.id, "text"));
            append(source, ")\n");
            unsigned color = (unsigned)numberValue(document, node.id, "textColor", 0x233246FFu);
            if (control->colorSetter)
                append(source, "  self.control_%s.%s(c_uint(0x%08X))\n", node.name, control->colorSetter, color);
            else if (inputKind==UID_INPUT_SINGLE && !uidSingleInputBaseColorsAuthored(document,node.id))
                append(source, "  assert self.control_%s.setColors(c_uint(0xFFFFFFFF),c_uint(0x%08X),c_uint(0xB9C7D8FF),c_uint(0x4178BCFF))==0\n", node.name, color);
        }
        if (inputKind==UID_INPUT_SINGLE) {
            emitInputControl(source,document,&node,inputKind);
            emitInputDecorationRows(source,document,&node,loadImage);
        }
        if (button) emitButtonFields(source,document,&node,loadImage);
        if (control->textSetter || uidBarKind(node.type) || inputKind || navigation || colorPicker || datePicker || cascader || combo || message || timeline || propertyGrid || terminal ||
            !strcmp(node.type,"xui.inventoryGrid") ||
            selection==UID_SELECTION_RADIO || selection==UID_SELECTION_TOGGLE) {
            long fontSize = lround(numberValue(document, node.id, "fontSize", 18));
            if (fontSize != 18) {
                append(source, "  auto font_%s=sizedFormFont(ui,c_float(%ld))\n", node.name, fontSize);
                append(source, "  if font_%s!=null then\n   auto sized=font_%s as Font\n", node.name, node.name);
                append(source, "   try\n    self.control_%s.setFont(sized)\n   finally\n    sized.close()\n   end\n  end\n", node.name);
            }
        }
        if (uidCommonFontSupported(node.type) && selection!=UID_SELECTION_GROUP && !menu &&
            emitAuthoredFont(source,document,&node,"authoredFont_")) {
            append(source,"  if authoredFont_%s!=null then\n   auto fileFont=authoredFont_%s as Font\n"
                          "   try\n    self.control_%s.setFont(fileFont)\n   finally\n    fileFont.close()\n   end\n  end\n",
                          node.name,node.name,node.name);
        }
        if (!strcmp(node.type,"xui.label")) emitLabelFields(source,document,&node);
        if (!strcmp(node.type,"xui.hyperlink")) {
#define LINK_COLOR(FIELD, SETTER, KEY, LABEL, DEFAULT) \
            append(source,"  assert self.control_%s.set" #SETTER "(c_uint(0x%08X))==0\n", \
                node.name,(unsigned)numberValue(document,node.id,KEY,DEFAULT));
#define LINK_SPACING(FIELD, SETTER, KEY, LABEL) \
            append(source,"  self.control_%s.set" #SETTER "(c_float(%.9g))\n",node.name,numberValue(document,node.id,KEY,0));
            UID_HYPERLINK_COLORS(LINK_COLOR)
            UID_HYPERLINK_SPACING(LINK_SPACING)
#undef LINK_SPACING
#undef LINK_COLOR
            append(source,"  self.control_%s.setTextFlags(c_uint(%u))\n",node.name,(unsigned)numberValue(document,node.id,"text.flags",272));
            append(source,"  self.control_%s.setWrapMode(c_int(%d))\n",node.name,(int)numberValue(document,node.id,"text.wrapMode",0));
            append(source,"  self.control_%s.setUnderline(c_int(%d),c_int(%d),c_int(%d))\n",node.name,
                numberValue(document,node.id,"text.underline",1)!=0,numberValue(document,node.id,"text.hoverUnderline",1)!=0,
                numberValue(document,node.id,"text.activeUnderline",1)!=0);
        }
        if (!strcmp(node.type,"xui.splitLayout")) emitSplitPanes(source,document,&node);
        if (!strcmp(node.type,"xui.widget")) emitWidgetStyle(source,document,&node);
        const char* scrollChildHost = scrollHost(node.type);
        if (scrollChildHost) {
            append(source,"  auto scroll_content_%s=self.control_%s.%s() as Widget\n",node.name,node.name,scrollChildHost);
            append(source,"  scroll_content_%s.setLayoutType(xui.XUI_LAYOUT_MANUAL)\n",node.name);
        }
        if (selection==UID_SELECTION_CHECKBOX) {
            append(source, "  assert self.control_%s.setChecked(c_int(%d))==0\n", node.name, numberValue(document, node.id, "checked", 0) != 0);
            emitCheckboxFields(source,document,&node,loadImage);
        }
        if (!strcmp(node.type, "xui.panel")) {
            emitPanelFields(source,document,&node,loadImage);
            append(source, "  auto panel_client_%s=self.control_%s.getClientWidget() as Widget\n", node.name, node.name);
            append(source, "  panel_client_%s.setLayoutType(xui.XUI_LAYOUT_MANUAL)\n", node.name);
        }
        if (list) emitListItems(source, document, &node);
        if (!strcmp(node.type,"xui.treeView")) emitTree(source,document,&node);
        if (window) emitWindow(source,document,&node);
        int kind=uidSectionKind(node.type);
        if (kind && kind!=UID_SECTION_CAROUSEL) emitSections(source,document,&node,kind);
        if (!strcmp(node.type,"xui.tableGrid")) emitTableColumns(source,document,&node,1);
        else if (!strcmp(node.type,"xui.tableView")) emitTableColumns(source,document,&node,0);
        if (!strcmp(node.type, "xui.dockPanel")) emitDockWindows(source, document, &node);
        const char* state=popup ? instance : "self.control_";
        append(source, "  assert %s%s.setVisible(c_int(%d))==0\n  assert %s%s.setEnabled(c_int(%d))==0\n",
               state,node.name, window || visible, state,node.name, enabled);
        if (root)
            append(source, "  assert root.addChild(%s%s)==0\n", instance,node.name);
        else if (!strcmp(parent->type, "xui.splitLayout"))
            append(source, "  assert self.control_%s.addPaneChild(c_int(%d),%s%s)==0\n",
                   parent->name, splitPaneIndex(document,parent->id,node.slot), instance,node.name);
        else if (uidSelectionKind(parent->type)==UID_SELECTION_GROUP) {
            append(source,"  auto optionSize_%s=xui.Vec2()\n  optionSize_%s.fX=c_float(bounds_%s.fW)\n"
                          "  optionSize_%s.fY=c_float(bounds_%s.fH)\n  %s%s.setPreferredSize(optionSize_%s)\n"
                          "  %s%s.setSizeMode(c_int(%d),c_int(%d))\n",
                   node.name,node.name,node.name,node.name,node.name,instance,node.name,node.name,
                   instance,node.name,XUI_SIZE_FIXED,XUI_SIZE_FIXED);
            if (selection==UID_SELECTION_RADIO)
                append(source,"  self.control_%s.addRadio(%s%s)\n",parent->name,instance,node.name);
            else if (selection==UID_SELECTION_CARD)
                append(source,"  assert self.control_%s.addCheckCard(%s%s)==0\n",parent->name,instance,node.name);
            else append(source,"  assert self.control_%s.addChild(%s%s)==0\n",parent->name,instance,node.name);
        }
        else if (!strcmp(parent->type, "xui.dockPanel"))
            append(source, "  assert dock_client_%s_%d.addChild(%s%s)==0\n",
                   parent->name, uidDockSlotId(node.slot), instance,node.name);
        else if (uidSectionKind(parent->type))
            append(source,"  assert section_%s_%d.addChild(%s%s)==0\n",parent->name,uidSectionSlotId(node.slot),instance,node.name);
        else if (!strcmp(parent->type,"xui.window"))
            append(source,"  assert window_client_%s.addChild(%s%s)==0\n",parent->name,instance,node.name);
        else if (!strcmp(parent->type,"xui.popup"))
            append(source,"  assert popup_content_%s.addChild(%s%s)==0\n",parent->name,instance,node.name);
        else if (scrollHost(parent->type))
            append(source,"  assert scroll_content_%s.addChild(%s%s)==0\n",parent->name,instance,node.name);
        else if (!strcmp(parent->type,"xui.panel") && numberValue(document,parent->id,"layout.type",0)!=XUI_LAYOUT_MANUAL)
            append(source,"  assert panel_client_%s.addChild(%s%s)==0\n",parent->name,instance,node.name);
        else
            append(source, "  assert self.control_%s.addChild(%s%s)==0\n", parent->name,instance,node.name);
        emitNodeLayout(source,document,&node,instance);
        if (popup) append(source,"  self.control_%s.setOwner(self.popupAnchor_%s)\n",node.name,node.name);
        if (!strcmp(node.type,"xui.treeView")) {
            append(source,"  self.control_%s.setSelected(c_int(%d))\n",node.name,(int)numberValue(document,node.id,"data.selected",1));
            if (numberValue(document,node.id,"value.scrollY",0)<=0)
                append(source,"  self.control_%s.setScroll(c_float(0))\n",node.name);
        }
        if (kind==UID_SECTION_TABS) {
            double offset=numberValue(document,node.id,"value.scrollX",0);
            if (offset<=0) append(source,"  self.control_%s.setScroll(c_float(%.9g))\n",node.name,offset);
        }
        if (message) emitMessages(source,document,&node);
        if (timeline) emitTimeline(source,document,&node);
        if (propertyGrid) emitPropertyGrid(source,document,&node);
        if (terminal) emitTerminal(source,document,&node);
        if (!strcmp(node.type,"xui.virtualJoystick")) emitJoystick(source,document,&node,loadImage);
        if (!strcmp(node.type,"xui.inventoryGrid")) emitInventory(source,document,&node,loadImage);
        emitManagedCommon(source,document,&node,NULL);
        if (uidSelectionKind(parent->type)==UID_SELECTION_GROUP && uidSelectionMember(node.type)) {
            char option[UID_ID_CAPACITY+24];
            snprintf(option,sizeof(option),"%s%s",instance,node.name);
            emitRadioGroupTabIndex(source,document,parent->id,option);
        }
        if (control->container) emitControls(source, document, &node,loadImage,0);
        if (selection==UID_SELECTION_GROUP && uidSelectionHasChildren(document,node.id))
            append(source,"  assert self.control_%s.setSelectedIndex(c_int(%d))==0\n",
                   node.name,uidSelectionAuthoredIndex(document,node.id));
    }
}

static int indexFactoryRoots(const uid_document *doc,uid_id root,uid_id roots[UID_MAX_NODES])
{
    for (int i=0;i<uidNodeCount(doc);++i) {
        uid_node_info node;
        if (uidNodeAt(doc,i,&node)!=UID_OK) return 0;
        if (node.id==root) { roots[i]=0; continue; }
        int depth=0;
        while (node.parent!=root) {
            if (++depth==UID_MAX_NODES) return 0;
            if (!node.parent || uidNodeGet(doc,node.parent,&node)!=UID_OK) return 0;
        }
        roots[i]=node.id;
    }
    return 1;
}

typedef struct form_factory_field {
    const char *type,*prefix,*name;
    int delayed, native;
} form_factory_field;

static int collectFactoryFields(const uid_document *doc,const uid_id roots[UID_MAX_NODES],uid_id root,
                                form_factory_field fields[2*UID_MAX_NODES])
{
    int count=0;
    for (int i=0;i<uidNodeCount(doc);++i) {
        uid_node_info node;
        if (roots[i]!=root) continue;
        if (uidNodeAt(doc,i,&node)!=UID_OK) return 0;
        const xide_form_control *control=xideFormControl(node.type);
        fields[count++]=(form_factory_field){control->type,"control_",node.name,-1,1};
        if (uidMenuKind(node.type)==UID_MENU_POPUP)
            fields[count++]=(form_factory_field){"Widget","menuAnchor_",node.name,-1,1};
        if (!strcmp(node.type,"xui.popup"))
            fields[count++]=(form_factory_field){"Widget","popupAnchor_",node.name,-1,1};
        if (tableGridHasEditorHandler(doc,&node))
            fields[count++]=(form_factory_field){"array<array<string>>","editorRows_",node.name,-1,0};
    }
    return count;
}

static int formIdentifierChar(char c)
{
    return (c>='0' && c<='9') || (c>='A' && c<='Z') || (c>='a' && c<='z') || c=='_';
}

static int factoryFieldIndex(const form_factory_field *fields,int count,const char *name,size_t length)
{
    for (int j=0;j<count;++j) {
        size_t prefix=strlen(fields[j].prefix), suffix=strlen(fields[j].name);
        if (length==prefix+suffix && !memcmp(name,fields[j].prefix,prefix) &&
            !memcmp(name+prefix,fields[j].name,suffix)) return j;
    }
    return -1;
}

/* Only rewrite generated member references. Quoted design values and comments pass through intact. */
static int emitFactoryBody(source_buffer *out,const source_buffer *body,form_factory_field *fields,int count)
{
    if (body->failed) return 0;
    xbytesview view=xrtBufferView(&body->bytes);
    const char *text=(const char*)view.Data;
    int quoted=0;
    size_t from=0;
    for (size_t i=0;i<view.Size;++i) {
        if (quoted) {
            if (text[i]=='\\' && i+1<view.Size) ++i;
            else if (text[i]=='"') quoted=0;
        } else if (text[i]=='r' && i+3<view.Size && !memcmp(text+i+1,"\"\"\"",3)) {
            i+=4;
            while (i+2<view.Size && memcmp(text+i,"\"\"\"",3)) ++i;
            if (i+2>=view.Size) return 0;
            i+=2;
        } else if (text[i]=='"') quoted=1;
        else if (text[i]=='/' && i+1<view.Size && text[i+1]=='/') {
            while (i+1<view.Size && text[i+1]!='\n') ++i;
        } else if (i+5<view.Size && (!i || !formIdentifierChar(text[i-1])) && !memcmp(text+i,"self.",5)) {
            size_t end=i+5;
            while (end<view.Size && formIdentifierChar(text[end])) ++end;
            int found=factoryFieldIndex(fields,count,text+i+5,end-i-5);
            if (found<0) return 0;
            form_factory_field *field=&fields[found];
            size_t next=end;
            while (next<view.Size && text[next]==' ') ++next;
            int write=next<view.Size && text[next]=='=' && (next+1==view.Size || text[next+1]!='=');
            if (!out && write) {
                size_t line=i;
                while (line && text[line-1]==' ') --line;
                if (field->delayed>=0 || (line && text[line-1]!='\n')) return 0;
                field->delayed=i-line!=2;
            }
            if (out) {
                appendBytes(out,text+from,i-from);
                if (write && !field->delayed) append(out,"auto ");
                if (!write && field->delayed) append(out,"(");
                appendBytes(out,text+i+5,end-i-5);
                if (!write && field->delayed) append(out," as %s)",field->type);
            }
            from=end;
            i=from-1;
        }
    }
    if (quoted) return 0;
    if (out && from<view.Size) appendBytes(out,text+from,view.Size-from);
    for (int j=0;j<count;++j) if (fields[j].delayed<0) return 0;
    return !out || !out->failed;
}

typedef struct form_factory_imports {
    const char *types[UID_MAX_NODES];
    int count;
} form_factory_imports;

static void addFactoryImport(form_factory_imports *imports,const char *type)
{
    for (int i=0;i<imports->count;++i)
        if (!strcmp(imports->types[i],type)) return;
    imports->types[imports->count++]=type;
}

/* Finish native ownership inside each factory before assigning the handles to FormControls. */
static void emitRootFactories(source_buffer *out,const uid_document *doc,const uid_node_info *root,
                              const uid_id roots[UID_MAX_NODES],const char *loadImage,int assets,
                              form_factory_imports *imports)
{
    for (int i=0;i<uidNodeCount(doc);++i) {
        uid_node_info node;
        if (uidNodeAt(doc,i,&node)!=UID_OK || node.parent!=root->id) continue;
        form_factory_field fields[2*UID_MAX_NODES];
        int count=collectFactoryFields(doc,roots,node.id,fields);
        if (!count) { out->failed=1; return; }
        if (!imports) {
            append(out,"  ");
            for (int j=0;j<count;++j)
                append(out,"%sself.%s%s",j ? "," : "",fields[j].prefix,fields[j].name);
            append(out,"=createFormControl_%s(ui,root%s)\n",node.name,assets ? ",assetDirectory" : "");
            continue;
        }
        append(out,"\nfunc createFormControl_%s(xui.Context ui,xui.Widget root%s) as %s",node.name,
            assets ? ",string assetDirectory" : "",count>1 ? "(" : "");
        for (int j=0;j<count;++j)
            append(out,"%s%s%s",j ? "," : "",fields[j].native ? "xui." : "",fields[j].type);
        append(out,"%s\n",count>1 ? ")" : "");
        source_buffer body={.version=out->version};
        if (!xrtBufferInit(&body.bytes)) { out->failed=1; return; }
        emitControls(&body,doc,root,loadImage,node.id);
        if (!emitFactoryBody(NULL,&body,fields,count)) {
            xrtBufferUnit(&body.bytes);
            out->failed=1;
            return;
        }
        for (int j=0;j<count;++j) {
            if (!fields[j].delayed) continue;
            addFactoryImport(imports,fields[j].type);
            append(out,"  xui.%s? %s%s=null\n",fields[j].type,fields[j].prefix,fields[j].name);
        }
        if (!emitFactoryBody(out,&body,fields,count)) out->failed=1;
        xrtBufferUnit(&body.bytes);
        append(out,"  return ");
        for (int j=0;j<count;++j) {
            append(out,"%s%s%s",j ? "," : "",fields[j].prefix,fields[j].name);
            if (fields[j].delayed) append(out," as %s",fields[j].type);
        }
        append(out,"\nend\n");
    }
}

void xideFormSourcesClear(xide_form_sources* sources)
{
    if (!sources) return;
    free(sources->designer);
    free(sources->events);
    *sources = (xide_form_sources){0};
}

static int gridEventUsesTableView(const char* type,const char* event)
{
    return !strcmp(type,"xui.tableGrid") && (!strcmp(event,"selectionChanged") ||
           !strcmp(event,"sortChanged") || !strcmp(event,"columnResized"));
}

static int generateForm(const uid_snapshot* snapshot,const char* stem,xide_form_sources* out,int version)
{
    if (!out || !snapshot || !xideFormStemValid(stem)) return UID_INVALID;
    *out = (xide_form_sources){0};
    const uid_document* document = uidSnapshotDocument(snapshot);
    uid_id root = uidDocumentRoot(document);
    int needsWidgetImport = 0;
    int needsTableViewImport = 0;
    int needsGridTableBinding = 0;
    int needsContextImport = 0;
    int needsSizedFont = 0, needsCanvasFont = 0, needsCanvas = 0, needsChart = 0, needsToolbar = 0;
    int needsAuthoredFont=0,needsFontFile=0;
    int needsTabs = 0, needsTabIcons = 0, needsWindow = 0, needsWindowIcons = 0, needsDisplayAssets = 0;
    int needsWindowAnchorLayout=0,needsDockWindowAnchor=0;
    int needsPopup=0, needsPopupLabels=0, needsToastClick=0, needsMsgBox=0, needsFileDialog=0, needsFilePathEditor=0;
    int needsTagMenus=0, needsNumeric=0, needsTextFind=0, needsColorPicker=0, needsCodeFind=0, needsCodeFindWindow=0;
    int needsInventorySplit=0, needsInitialViewport=0, needsPickerPopup=0;
    int needsMessages=0, needsMessageFile=0, needsTimeline=0, needsPropertyGrid=0, needsTerminal=0;
    int needsFlow=0, needsCacheStateHelper=0;
    uid_node_info node;
    if (uidNodeGet(document, root, &node) != UID_OK || strcmp(node.type, "xui.form")) return UID_INVALID;
    for (int i = 0; i < uidNodeCount(document); ++i) {
        if (uidNodeAt(document, i, &node) != UID_OK) return UID_INVALID;
        if (!needsCacheStateHelper && uidLayoutHas(document,node.id,"cache.stateIds")) {
            uid_value value;
            uid_common_rows rows;
            if (uidGetProperty(document,node.id,"cache.stateIds",&value)!=UID_OK ||
                uidCommonRowsRead(value.text,UID_COMMON_CACHE,&rows)!=UID_OK) return UID_INVALID;
            needsCacheStateHelper=rows.count!=0;
            uidCommonRowsClear(&rows);
        }
        if (node.id == root) {
            if (node.binding_count) return UID_UNSUPPORTED;
            continue;
        }
        uid_layout_settings layout;
        int layout_result=uidLayoutLoad(document,node.id,&layout);
        needsWidgetImport|=layout.place || layout.content || layout.table;
        uidLayoutClear(&layout);
        if (layout_result!=UID_OK) return layout_result;
        needsWidgetImport|=uidCommonUses(document,node.id);
        needsAuthoredFont|=uidCommonFontAuthored(document,node.id);
        needsFontFile|=*textValue(document,node.id,"font.path")!=0;
        const xide_form_control* control = xideFormControl(node.type);
        if (!control) return UID_UNSUPPORTED;
        int kind=uidSectionKind(node.type);
        if (kind) needsWidgetImport=1;
        if (!strcmp(node.type,"xui.window")) {
            needsWindow=needsWidgetImport=needsContextImport=1;
            needsWindowIcons|=*textValue(document,node.id,"data.iconSource")!=0;
            if (!needsDockWindowAnchor) {
                uid_window_host path[UID_MAX_NODES];
                int count;
                int result=uidWindowHostPath(document,node.id,path,&count);
                if (result) return result;
                needsWindowAnchorLayout|=count>0;
                for (int j=0;j<count;++j) needsDockWindowAnchor|=path[j].dock_id!=0;
            }
        }
        if (!strcmp(node.type,"xui.popup")) {
            needsPopup=needsWidgetImport=1;
            needsPopupLabels|=!uidPopupHasChildren(document,node.id);
        }
        if (!strcmp(node.type,"xui.qrCode") || !strcmp(node.type,"xui.panel"))
            needsDisplayAssets|=*textValue(document,node.id,"data.iconSource")!=0;
        if (!strcmp(node.type,"xui.button")) {
            uid_button_patches patches;
            int uses=buttonAssetPaths(document,node.id,&patches);
            uidButtonPatchesClear(&patches);
            if (uses<0) return UID_INVALID;
            needsDisplayAssets|=uses;
        }
        if (uidInputKind(node.type)==UID_INPUT_SINGLE && uidLayoutHas(document,node.id,"data.decorations")) {
            uid_input_decorations decorations;
            if (uidInputDecorationsGet(document,node.id,&decorations)!=UID_OK) return UID_INVALID;
            needsDisplayAssets|=inputDecorationAssets(&decorations);
            uidInputDecorationsClear(&decorations);
        }
        if (!strcmp(node.type,"xui.msgTip") || !strcmp(node.type,"xui.msgBox"))
            needsDisplayAssets|=*textValue(document,node.id,"data.iconSource")!=0;
        if (!strcmp(node.type,"xui.msgBox")) needsMsgBox=1;
        if (!strcmp(node.type,"xui.fileDialog")) {
            needsFileDialog=needsWidgetImport=1;
            needsFilePathEditor|=numberValue(document,node.id,"behavior.pathEditMode",0)!=0;
        }
        if (!strcmp(node.type,"xui.toast") && numberValue(document,node.id,"visible",1)!=0 &&
            numberValue(document,node.id,"enabled",1)!=0) {
            uid_value value;
            uid_toast_queue queue;
            if (uidGetProperty(document,node.id,"data.toasts",&value)!=UID_OK ||
                uidToastQueueRead(value.text,&queue)!=UID_OK) return UID_INVALID;
            needsToastClick|=queue.count==0;
            for (int j=0;j<queue.count;++j) needsToastClick|=queue.rows[j].clickable;
            uidToastQueueClear(&queue);
        }
        if (!strcmp(node.type,"xui.image")) needsDisplayAssets|=*textValue(document,node.id,uidArtworkFields(UID_ARTWORK_IMAGE)->source)!=0;
        if (!strcmp(node.type,"xui.virtualJoystick")) {
            for (int part=UID_ARTWORK_JOYSTICK_BASE;part<=UID_ARTWORK_JOYSTICK_RIPPLE;++part)
                needsDisplayAssets|=*textValue(document,node.id,uidArtworkFields(part)->source)!=0;
        }
        if (!strcmp(node.type,"xui.inventoryGrid")) {
            uid_inventory_rows slots={0};
            uid_inventory_selected selected={0};
            if (uidInventoryLoad(document,node.id,&slots,&selected)) return UID_INVALID;
            for (int j=0;j<slots.count;++j) needsDisplayAssets|=slots.items[j].icon!=NULL;
            uidInventoryClear(&slots);
            uidInventoryClearSelected(&selected);
        }
        if (!strcmp(node.type,"xui.chart")) needsChart=1;
        if (uidBarKind(node.type)==UID_BAR_TOOLBAR) {
            uid_bar_items items;
            if (barItems(document,&node,UID_BAR_TOOLBAR,&items)!=UID_OK) return UID_INVALID;
            for (int j=0;j<items.count;++j) needsDisplayAssets|=items.items[j].icon!=NULL;
            uidBarItemsClear(&items);
            needsToolbar=1;
        }
        if (!strcmp(node.type,"xui.canvas")) {
            uid_canvas_commands commands;
            if (canvasCommands(document,node.id,&commands)!=UID_OK) return UID_INVALID;
            for (int j=0;j<commands.count;++j) {
                needsCanvasFont|=commands.items[j].kind==UID_CANVAS_TEXT && commands.items[j].text;
                needsDisplayAssets|=commands.items[j].kind==UID_CANVAS_IMAGE && commands.items[j].source;
            }
            uidCanvasCommandsClear(&commands);
            needsCanvas=1;
        }
        if (!strcmp(node.type,"xui.progress"))
            for (int asset=UID_ARTWORK_TRACK;asset<=UID_ARTWORK_FILL;++asset)
                needsDisplayAssets|=*textValue(document,node.id,uidArtworkFields(asset)->source)!=0;
        if (kind==UID_SECTION_TABS) {
            needsTabs=1;
            uid_sections pages;
            if (uidSectionsGet(document,node.id,kind,&pages)!=UID_OK) return UID_INVALID;
            for (int j=0; j<pages.count; ++j) needsTabIcons|=pages.items[j].icon!=NULL;
            uidSectionsClear(&pages);
        }
        if (!strcmp(node.type, "xui.splitLayout") || !strcmp(node.type, "xui.panel") || scrollHost(node.type)) needsWidgetImport = 1;
        int tabs=!strcmp(node.type,"xui.tabs");
        if ((tabs || !strcmp(node.type,"xui.listView") || !strcmp(node.type,"xui.treeView")) &&
            numberValue(document,node.id,tabs ? "value.scrollX" : "value.scrollY",0)>0)
            needsInitialViewport=needsWidgetImport=1;
        if (!strcmp(node.type,"xui.widget")) needsContextImport = 1;
        if (!strcmp(node.type,"xui.tableGrid")) needsTableViewImport = 1;
        if ((!strcmp(node.type,"xui.tableGrid") || !strcmp(node.type,"xui.tableView")) &&
            (uidLayoutHas(document,node.id,"value.offsetX") || uidLayoutHas(document,node.id,"value.offsetY")))
            needsInitialViewport=needsWidgetImport=1;
        int inputKind=uidInputKind(node.type);
        int navigation=uidNavigationKind(node.type);
        int colorPicker=!strcmp(node.type,"xui.colorPicker"), datePicker=!strcmp(node.type,"xui.datePicker");
        int cascader=!strcmp(node.type,"xui.cascader");
        int combo=!strcmp(node.type,"xui.comboBox");
        int message=!strcmp(node.type,"xui.messageList");
        int timeline=!strcmp(node.type,"xui.timeLineView");
        int propertyGrid=!strcmp(node.type,"xui.propertyGrid");
        int terminal=!strcmp(node.type,"xui.terminal");
        if (terminal) {
            needsTerminal=needsWidgetImport=1;
            needsInitialViewport|=numberValue(document,node.id,"behavior.useScroll",0)!=0;
        }
        if (!strcmp(node.type,"xui.flowGraph") || uidGraphIsWorkflow(node.type)) needsFlow=needsWidgetImport=1;
        if (timeline) {
            needsTimeline=needsWidgetImport=1;
            needsInitialViewport|=uidLayoutHas(document,node.id,"value.offsetX") || uidLayoutHas(document,node.id,"value.offsetY");
        }
        if (propertyGrid) {
            needsPropertyGrid=needsWidgetImport=1;
            needsInitialViewport|=uidLayoutHas(document,node.id,"value.scrollY");
        }
        if (message) {
            needsMessages=1;
            needsWidgetImport=1;
            needsInitialViewport|=uidLayoutHas(document,node.id,"value.scrollY");
            needsMessageFile|=numberValue(document,node.id,"data.sourceMode",UID_MESSAGE_ROWS)==UID_MESSAGE_FILE &&
                *textValue(document,node.id,"data.sourcePath")!=0;
        }
        if (colorPicker || datePicker || cascader || combo) {
            int opens=pickerOpensAtStartup(document,&node);
            needsColorPicker|=colorPicker;
            needsPickerPopup|=opens;
            needsWidgetImport|=opens;
        }
        int selection=uidSelectionKind(node.type);
        if (selection==UID_SELECTION_CHECKBOX || selection==UID_SELECTION_RADIO || selection==UID_SELECTION_TOGGLE ||
            (selection==UID_SELECTION_GROUP && !uidSelectionHasChildren(document,node.id)))
            needsDisplayAssets|=*textValue(document,node.id,"data.indicatorSource")!=0;
        if (navigation==UID_NAV_BREADCRUMB)
            needsDisplayAssets|=*textValue(document,node.id,"data.separatorIconSource")!=0;
        if (inputKind==UID_INPUT_TAGS) {
            uid_input_titles titles;
            if (uidInputTitlesGet(document,node.id,&titles)!=UID_OK) return UID_INVALID;
            for (int command=0;command<XUI_INPUT_MENU_COUNT;++command) needsTagMenus|=titles.text[command]!=NULL;
            uidInputTitlesClear(&titles);
            needsWidgetImport|=needsTagMenus;
        } else if (inputKind==UID_INPUT_NUMBER) needsNumeric=needsWidgetImport=1;
        else if (inputKind==UID_INPUT_MULTILINE) {
            needsWidgetImport=1;
            needsInitialViewport|=textStartupAuthored(document,node.id);
            needsTextFind|=*textValue(document,node.id,"find.pattern") &&
                (numberValue(document,node.id,"find.previewMode",0) || numberValue(document,node.id,"behavior.findWindow",0));
        }
        if (!strcmp(node.type,"xui.codeEdit")) {
            uid_code_settings settings=uidCodeSettings(document,node.id,1);
            needsCodeFind|=settings.find_mode && *settings.find.sPattern;
            needsCodeFindWindow|=settings.find_window!=0;
            needsInitialViewport|=settings.scroll_x || settings.scroll_y;
            needsWidgetImport|=settings.scroll_x || settings.scroll_y || settings.find_window;
        }
        if (!strcmp(node.type,"xui.inventoryGrid")) needsInventorySplit|=numberValue(document,node.id,"behavior.previewSplitOpen",0)!=0;
        if ((control->textSetter || uidBarKind(node.type) || inputKind || navigation || colorPicker || datePicker || cascader || combo || message || timeline || propertyGrid || terminal ||
             !strcmp(node.type,"xui.inventoryGrid") ||
             (selection && selection!=UID_SELECTION_CARD)) &&
            lround(numberValue(document, node.id, "fontSize", 18)) != 18) needsSizedFont = 1;
        uid_node_info parent;
        if (uidNodeGet(document, node.parent, &parent) != UID_OK) return UID_INVALID;
        if (!strcmp(parent.type, "xui.splitLayout")) {
            if (splitPaneIndex(document,parent.id,node.slot)<0) return UID_UNSUPPORTED;
        } else if (!strcmp(parent.type, "xui.dockPanel")) {
            if (!uidDockSlotId(node.slot)) return UID_UNSUPPORTED;
        } else if (uidSectionKind(parent.type)) {
            if (!uidSectionSlotId(node.slot)) return UID_UNSUPPORTED;
        } else if (strcmp(node.slot, "content")) return UID_UNSUPPORTED;
        if (node.parent != root) {
            const xide_form_control* container = xideFormControl(parent.type);
            if (!container || !container->container) return UID_UNSUPPORTED;
        }
        for (int event=0;event<node.binding_count;++event) {
            uid_binding binding;
            if (uidGetBindingAt(document,node.id,event,&binding)!=UID_OK ||
                !xideFormEventControl(node.type,binding.event_id) || !uidIdentifierValid(binding.handler)) return UID_UNSUPPORTED;
            if (gridEventUsesTableView(node.type,binding.event_id)) needsGridTableBinding=1;
        }
    }

    int needsImages=needsTabIcons || needsWindowIcons || needsDisplayAssets;
    int needsAssets=needsImages || needsMessageFile || needsFontFile;
    const char* loadImage=needsTabIcons ? "loadFormTabIcon" : "loadFormIcon";
    uid_node_info form;
    uid_id factoryRoots[UID_MAX_NODES];
    if (uidNodeGet(document,root,&form)!=UID_OK || !indexFactoryRoots(document,root,factoryRoots)) return UID_INVALID;
    source_buffer designer = {.version=version}, events = {0}, factories = {.version=version};
    if (!xrtBufferInit(&designer.bytes)) return UID_ERROR;
    if (!xrtBufferInit(&events.bytes)) { xrtBufferUnit(&designer.bytes); return UID_ERROR; }
    if (!xrtBufferInit(&factories.bytes)) {
        xrtBufferUnit(&designer.bytes);
        xrtBufferUnit(&events.bytes);
        return UID_ERROR;
    }
    form_factory_imports factoryImports={0};
    emitRootFactories(&factories,document,&form,factoryRoots,loadImage,needsAssets,&factoryImports);
    if (factories.failed) {
        xrtBufferUnit(&factories.bytes);
        xrtBufferUnit(&designer.bytes);
        xrtBufferUnit(&events.bytes);
        return UID_ERROR;
    }
    append(&designer, "// Generated by the xlang IDE form designer.\nimport xui\n");
    for (int i=0;i<factoryImports.count;++i)
        append(&designer,"from xui import %s\n",factoryImports.types[i]);
    if (needsWidgetImport || needsCacheStateHelper) append(&designer, "from xui import Widget\n");
    if (needsCanvas) append(&designer,"from xui import Canvas, ScrollFrame\n");
    if (needsChart) append(&designer,"from xui import Chart\n");
    if (needsContextImport || needsFilePathEditor) append(&designer, "from xui import Context\n");
    if (needsTableViewImport) append(&designer, "from xui import TableGrid, TableView\n");
    if (needsTabs) append(&designer,"from xui import Tabs\n");
    if (needsWindow) append(&designer,"from xui import Window, Rect\n");
    else if (needsMsgBox) append(&designer,"from xui import Window\n");
    if (needsPopup) append(&designer,"from xui import Popup, ScrollView\n");
    if (needsImages) append(&designer,"from xui import Proxy, Surface\n");
    else if (needsToolbar) append(&designer,"from xui import Surface\n");
    if (needsSizedFont || needsCanvasFont || needsAuthoredFont) append(&designer,"from xui import Font\n");
    if (needsCacheStateHelper) emitCacheStateHelper(&designer);
    if (needsFileDialog) emitFileDialogHelpers(&designer,needsFilePathEditor);
    if (needsPropertyGrid) {
        emitInlineColorHelper(&designer,"setFormPropertyGridColors");
        append(&designer,"\nextern \"xuiTableViewSetScrollbarColors\" @header(\"xge3_runtime.h\") @no_raise "
            "func setFormPropertyScrollbarColors(Widget view,c_uint track,c_uint thumb,c_uint hover,c_uint active,c_uint focus,c_uint disabled) as c_int\n");
    }
    if (needsMessages) emitInlineColorHelper(&designer,"setFormMessageColors");
    if (needsFlow) emitInlineColorHelper(&designer,"setFormFlowColors");
    if (needsTerminal) {
        emitInlineColorHelper(&designer,"setFormTerminalColors");
        append(&designer,"\n// Keep explicitly sized terminal grids when arranging their viewports.\n"
            "extern \"xuiTerminalResize\" @header(\"xge3_runtime.h\") @no_raise "
            "func resizeFormTerminalGrid(Widget terminal,c_int columns,c_int rows) as c_int\n"
            "extern \"xuiTerminalGetColumns\" @header(\"xge3_runtime.h\") @no_raise "
            "func formTerminalColumns(Widget terminal) as c_int\n"
            "extern \"xuiTerminalGetRows\" @header(\"xge3_runtime.h\") @no_raise "
            "func formTerminalRows(Widget terminal) as c_int\n"
            "func keepFormTerminalGrid(Widget terminal,xui.Rect viewport) as c_int\n"
            " return resizeFormTerminalGrid(terminal,formTerminalColumns(terminal),formTerminalRows(terminal))\nend\n"
            "func keepFormTerminalGridOnBounds(Widget terminal,xui.CallbackConstEvent event) as c_int\n"
            " if event.iPhase==xui.XUI_EVENT_PHASE_TARGET then\n  return xui.XUI_EVENT_DISPATCH_STOP\n end\n"
            " return c_int(0)\nend\n");
    }
    if (needsTimeline) {
        emitInlineColorHelper(&designer,"setFormTimelineColors");
        static const char timelineSelection[]=
            "\nextern \"xuiTimeLineViewSelectRange\" @header(\"xge3_runtime.h\") @no_raise "
            "func applyFormTimelineRange(xui.TimeLineView timeline,c_int firstLayer,c_int firstFrame,c_int lastLayer,c_int lastFrame,c_int selected) as c_int\n"
            "func selectFormTimelineRange(xui.TimeLineView timeline,c_int firstLayer,c_int firstFrame,c_int lastLayer,c_int lastFrame,c_int selected)\n"
            " auto status=applyFormTimelineRange(timeline,firstLayer,firstFrame,lastLayer,lastFrame,selected)\n"
            " assert status==0 or status==xui.XUI_ERROR_OUT_OF_MEMORY\nend\n";
        appendBytes(&designer,timelineSelection,sizeof(timelineSelection)-1);
    }
    emitInputHelpers(&designer,needsTagMenus,needsNumeric,needsTextFind);
    if (needsCodeFind || needsCodeFindWindow) emitCodeFindHelpers(&designer,needsCodeFindWindow);
    if (needsColorPicker)
        append(&designer,"\nextern \"xuiColorPickerSetPalette\" @header(\"xge3_runtime.h\") @no_raise "
            "@c_array_group(1,1,1,\"int\",2) @c_array_input(1,0,\"const uint32_t*\",\"value\") "
            "func setFormColorPalette(xui.ColorPicker picker,array<c_uint> colors,int count=-1) as c_int\n");
    if (needsMsgBox) {
        append(&designer,"\nextern \"xuiMsgBoxGetWindowWidget\" @header(\"xge3_runtime.h\") @no_raise @c_result(\"owner_view\",0) "
            "func formMsgBoxWindow(xui.MsgBox box) as Window\n");
        append(&designer,"func applyFormMsgBoxBorder(xui.MsgBox box,c_uint border)\n"
            " auto window=formMsgBoxWindow(box)\n"
            " auto background,client,title,text,_,button,hover,active=window.getColors()\n"
            " auto inactiveTitle,inactiveText,_,closeHover,closeActive=window.getStateColors()\n"
            " window.setColors(background,client,title,text,border,button,hover,active)\n"
            " window.setStateColors(inactiveTitle,inactiveText,border,closeHover,closeActive)\nend\n");
    }
    if (needsSizedFont) {
        append(&designer, "\nfunc sizedFormFont(xui.Context ui,c_float size) as xui.Font?\n"
            " auto current=ui.getDefaultFont()\n if current==null then\n  return null\n end\n"
            " auto font=current as Font\n auto proxy=font.proxy()\n try\n  return proxy.sizedFont(font,size)\n"
            " finally\n  font.close()\n  proxy.close()\n end\nend\n");
    }
    if (needsAuthoredFont)
        append(&designer,"\nfunc loadFormControlFont(xui.Context ui,string directory,string file,string name,c_float size,c_uint format) as Font?\n"
            " if file==\"\" then\n  return ui.findFont(name)\n end\n"
            " auto proxy=ui.proxy()\n try\n  if path.isAbs(file) then\n   return proxy.loadFont(file,size,format)\n  end\n"
            "  return proxy.loadFont(path.join(directory,file),size,format)\n catch error\n  return null\n finally\n  proxy.close()\n end\nend\n");
    if (needsTableViewImport) {
        append(&designer, "\n%sextern \"xuiTableGridGetTableView\" @header(\"xge3_runtime.h\") @no_raise @c_result(\"owner_view\",0) "
               "func formGridTableView(TableGrid grid) as TableView\n", needsGridTableBinding ? "export " : "");
    }
    if (needsCanvas) {
        append(&designer,"\nextern \"xuiCanvasGetFrameWidget\" @header(\"xge3_runtime.h\") @no_raise @c_result(\"owner_view\",0) "
            "func formCanvasFrame(Canvas canvas) as ScrollFrame\n");
    }
    if (needsChart) {
        static const char chartBindings[]="\nextern \"xuiChartSetSeriesData\" @header(\"xge3_runtime.h\") @no_raise @c_result(\"status\",0) "
            "@c_array_group(2,2,5,\"int\",7) @c_array_record(2,\"xui_chart_point_t\") "
            "@c_array_field(2,\"x\",0,\"value\") @c_array_field(2,\"y\",1,\"value\") @c_array_field(2,\"value\",2,\"value\") "
            "@c_array_field(2,\"label\",3,\"c_string\") @c_array_field(2,\"color\",4,\"value\") "
            "func setFormChartPoints(Chart chart,c_int series,array<c_double> xs,array<c_double> ys,array<c_double> values,array<string?> labels,array<c_uint> colors,int size=-1)\n"
            "extern \"xuiChartSetSeriesDash\" @header(\"xge3_runtime.h\") @no_raise @c_result(\"status\",0) "
            "@c_array_group(2,2,1,\"int\",3) @c_array_input(2,0,\"const float*\",\"value\") "
            "func setFormChartDash(Chart chart,c_int series,array<c_float> pattern,int size=-1)\n";
        appendBytes(&designer,chartBindings,sizeof(chartBindings)-1);
    }
    if (needsTabs) {
        append(&designer,"\nextern \"xuiTabsSetEnabledItems\" @header(\"xge3_runtime.h\") @no_raise @c_result(\"status\",0) "
            "@c_array_group(1,1,1,\"int\",2) @c_array_input(1,0,\"const int*\",\"value\") "
            "func formTabEnabled(Tabs tabs,array<c_int> enabled,int size=-1)\n"
            "extern \"xuiTabsSetDirtyItems\" @header(\"xge3_runtime.h\") @no_raise @c_result(\"status\",0) "
            "@c_array_group(1,1,1,\"int\",2) @c_array_input(1,0,\"const int*\",\"value\") "
            "func formTabDirty(Tabs tabs,array<c_int> dirty,int size=-1)\n");
    }
    if (needsImages) {
        append(&designer,"\nfunc %s(Proxy proxy,string directory,string source) as Surface?\n"
             " try\n  if path.isAbs(source) then\n   return proxy.loadSurface(source,c_uint(xui.XUI_SURFACE_ALPHA_PREMULTIPLIED))\n  end\n"
             "  return proxy.loadSurface(path.join(directory,source),c_uint(xui.XUI_SURFACE_ALPHA_PREMULTIPLIED))\n"
             " catch error\n  return null\n end\nend\n",loadImage);
    }
    if (needsWindow) {
        append(&designer,"\nextern \"xuiWidgetDestroyChecked\" @header(\"xge3_runtime.h\") @no_raise @c_result(\"status\",0) func disposeFormWindow(Window value)\n");
        append(&designer,"extern \"xuiWindowCreate\" @header(\"xge3_runtime.h\") @no_raise @c_result(\"owner_view\",0) @factory(1,0,disposeFormWindow) "
            "@c_pack(2,\"xui_window_desc_t\",1,1) @c_pack_size(2,\"iSize\",\"uint32_t\") @c_pack_field(2,\"bClosed\",1,\"value\") "
            "func createFormWindow(Context ui,c_int closed) as Window\n");
        append(&designer,"extern \"xuiOverlayAttach\" @header(\"xge3_runtime.h\") @no_raise "
            "func attachFormWindow(Context ui,Widget? owner,Window window,c_int layer,c_int order) as c_int\n"
            "func placeFormWindow(Context ui,Window window,Rect origin)\n"
            " auto layer,order=window.getLayer()\n assert attachFormWindow(ui,null,window,layer,order)==0\n"
            " assert window.setRect(origin)==0\nend\n");
        if (needsWindowAnchorLayout)
            append(&designer,"func positionFormWindowAnchor(Widget widget,c_int x,c_int y)\n"
                " auto parent=widget.getParent()\n"
                " if parent!=null and (parent as Widget).getLayoutType()==xui.XUI_LAYOUT_MANUAL then\n"
                "  auto bounds=widget.getRect()\n  bounds.fX=x\n  bounds.fY=y\n"
                "  assert widget.setRect(bounds)==0\n end\nend\n");
        if (needsDockWindowAnchor) emitDockWindowOriginHelpers(&designer);
    }
    if (needsToastClick)
        append(&designer,"\nfunc formToastClicked(xui.CallbackToast sender,c_int id)\n return\nend\n");
    if (needsPopup) {
        append(&designer,"\nextern \"xuiPopupGetScrollViewWidget\" @header(\"xge3_runtime.h\") @no_raise "
            "@c_result(\"owner_view\",0) func formPopupScroll(Popup popup) as ScrollView\n"
            "extern \"xuiPopupSetFocusPolicy\" @header(\"xge3_runtime.h\") @no_raise "
            "func setFormPopupFocus(Popup popup,c_int policy,Widget? focus) as c_int\n");
    }
    if (needsPopupLabels) {
        append(&designer,"\nfunc addFormPopupLabel(xui.Context ui,Widget content,string text,c_int x,c_int y,"
            "c_int width,c_int height,c_uint color,c_uint flags)\n"
            " auto label=ui.labelNative()\n auto bounds=xui.Rect()\n"
            " bounds.fX=x\n bounds.fY=y\n bounds.fW=width\n bounds.fH=height\n"
            " assert label.setRect(bounds)==0\n label.setText(text)\n label.setTextColor(color)\n"
            " label.setTextFlags(flags)\n assert content.addChild(label)==0\nend\n");
    }
    if (needsWindowIcons) {
        append(&designer,"\nfunc setFormWindowIcon(Context ui,Window window,string directory,string source,Rect crop)\n"
            " auto proxy=ui.proxy()\n try\n  auto icon=%s(proxy,directory,source)\n"
            "  if icon!=null then\n   auto loaded=icon as Surface\n"
            "   try\n    window.setIcon(loaded,crop)\n   finally\n    loaded.close()\n   end\n"
            "  end\n finally\n  proxy.close()\n end\nend\n",needsTabIcons ? "loadFormTabIcon" : "loadFormIcon");
    }
    append(&designer, "\nexport func formTitle() as string\n return ");
    stringLiteral(&designer, textValue(document, root, "text"));
    append(&designer, "\nend\n\nexport func formWidth() as int\n return %ld\nend\n",
           lround(numberValue(document, root, "width", 800)));
    append(&designer, "\nexport func formHeight() as int\n return %ld\nend\n",
           lround(numberValue(document, root, "height", 480)));
    xbytesview controlFactories=xrtBufferView(&factories.bytes);
    if (controlFactories.Size)
        appendBytes(&designer,(const char*)controlFactories.Data,controlFactories.Size);
    xrtBufferUnit(&factories.bytes);
    append(&designer,"\nexport class FormControls\n");
    append(&events, "// Generated by the xlang IDE form designer.\nimport xui\nfrom \"./%s.designer.xl\" import FormControls\n", stem);
    if (needsGridTableBinding) append(&events,"from \"./%s.designer.xl\" import formGridTableView\n",stem);
    char handlers[UID_MAX_NODES*UID_MAX_EVENTS][UID_ID_CAPACITY];
    int handlerCount = 0;
    for (int i = 0; i < uidNodeCount(document); ++i) {
        uidNodeAt(document, i, &node);
        if (node.id == root) continue;
        const xide_form_control* control = xideFormControl(node.type);
        append(&designer, " xui.%s control_%s\n", control->type, node.name);
        if (tableGridHasEditorHandler(document,&node))
            append(&designer," private array<array<string>> editorRows_%s=[]\n",node.name);
        if (uidMenuKind(node.type)==UID_MENU_POPUP)
            append(&designer," xui.Widget menuAnchor_%s\n",node.name);
        if (!strcmp(node.type,"xui.popup"))
            append(&designer," xui.Widget popupAnchor_%s\n",node.name);
        for (int event=0;event<node.binding_count;++event) {
            uid_binding binding;
            if (uidGetBindingAt(document,node.id,event,&binding)!=UID_OK || !binding.handler[0]) continue;
            int j=0;
            while (j<handlerCount && strcmp(handlers[j],binding.handler)) ++j;
            if (j==handlerCount) {
                memcpy(handlers[handlerCount++],binding.handler,sizeof(binding.handler));
                append(&events,"from \"./%s.xl\" import %s\n",stem,binding.handler);
            }
        }
    }
    append(&designer, "\n create(xui.Context ui,xui.Widget root%s)\n",needsAssets ? ",string assetDirectory=\".\"" : "");
    append(&designer, "  assert root.setVisible(c_int(%d))==0\n  assert root.setEnabled(c_int(%d))==0\n",
           numberValue(document, root, "visible", 1) != 0, numberValue(document, root, "enabled", 1) != 0);
    emitNodeLayout(&designer,document,&form,"root");
    emitCommonProperties(&designer,document,root,"root","root","root","  ");
    emitRootFactories(&designer,document,&form,factoryRoots,loadImage,needsAssets,NULL);
    if (needsWindow) emitWindowStartup(&designer,document);
    if (needsInitialViewport || needsCodeFindWindow || needsInventorySplit || needsPickerPopup)
        append(&designer,"  assert ui.layout()==0\n");
    if (needsInitialViewport || needsPickerPopup) {
        append(&designer,"  Widget? scroll_form_widget=root\n"
            "  if root.getParent()==null and ui.getRootWidget()!=scroll_form_widget then\n"
            "   assert root.arrange(root.getRect())==0\n  end\n");
    }
    if (needsInitialViewport) {
        for (int i=0;i<uidNodeCount(document);++i) {
            if (uidNodeAt(document,i,&node)!=UID_OK) continue;
            if (!strcmp(node.type,"xui.terminal")) {
                uid_terminal_style style=uidTerminalStyle(document,node.id,1);
                if (!style.useScroll) continue;
#ifdef XUI_TERMINAL_HAS_SCROLL_POSITION
                if (style.x!=0)
                    append(&designer,"  self.control_%s.setScrollPosition(c_float(%.9g),c_float(%.9g))\n",node.name,style.x,style.y);
                else
#endif
                    append(&designer,"  self.control_%s.setScrollOffset(c_float(%.9g))\n",node.name,style.y);
                continue;
            }
            if (uidInputKind(node.type)==UID_INPUT_MULTILINE) {
                emitTextStartup(&designer,document,&node);
                continue;
            }
            if (!strcmp(node.type,"xui.timeLineView")) {
                if (uidLayoutHas(document,node.id,"value.offsetX") || uidLayoutHas(document,node.id,"value.offsetY")) {
                    uid_timeline_layout layout=uidTimelineLayout(document,node.id,1);
                    append(&designer,"  assert self.control_%s.setOffset(c_float(%.9g),c_float(%.9g))==0\n",
                           node.name,layout.offset_x,layout.offset_y);
                }
                continue;
            }
            if (!strcmp(node.type,"xui.codeEdit")) {
                uid_code_settings settings=uidCodeSettings(document,node.id,1);
                if (settings.scroll_x || settings.scroll_y)
                    append(&designer,"  assert self.control_%s.setScroll(c_float(%.9g),c_float(%.9g))==0\n",
                           node.name,settings.scroll_x,settings.scroll_y);
                continue;
            }
            int tableGrid=!strcmp(node.type,"xui.tableGrid");
            if (tableGrid || !strcmp(node.type,"xui.tableView")) {
                if (uidLayoutHas(document,node.id,"value.offsetX") || uidLayoutHas(document,node.id,"value.offsetY")) {
                    double x=numberValue(document,node.id,"value.offsetX",0);
                    double y=numberValue(document,node.id,"value.offsetY",0);
                    if (tableGrid)
                        append(&designer,"  assert formGridTableView(self.control_%s).setOffset(c_float(%.9g),c_float(%.9g))==0\n",node.name,x,y);
                    else
                        append(&designer,"  assert self.control_%s.setOffset(c_float(%.9g),c_float(%.9g))==0\n",node.name,x,y);
                }
                continue;
            }
            int tabs=!strcmp(node.type,"xui.tabs"), list=!strcmp(node.type,"xui.listView");
            int message=!strcmp(node.type,"xui.messageList");
            int grid=!strcmp(node.type,"xui.propertyGrid");
            if (!tabs && !list && strcmp(node.type,"xui.treeView") && !message && !grid) continue;
            double offset=grid ? uidGridLayout(document,node.id,1).scroll :
                numberValue(document,node.id,tabs ? "value.scrollX" : "value.scrollY",0);
            if (offset<=0 && !((message || grid) && uidLayoutHas(document,node.id,"value.scrollY"))) continue;
            if (list || grid) append(&designer,"  assert self.control_%s.setScroll(c_float(%.9g))==0\n",node.name,offset);
            else append(&designer,"  self.control_%s.setScroll(c_float(%.9g))\n",node.name,offset);
        }
    }
    if (needsCodeFindWindow || needsInventorySplit || needsPickerPopup) {
        for (int i=0;i<uidNodeCount(document);++i) {
            if (uidNodeAt(document,i,&node)!=UID_OK) continue;
            if (pickerOpensAtStartup(document,&node)) {
                append(&designer,"  if self.control_%s.getEffectiveVisible()!=0 and self.control_%s.getEffectiveEnabled()!=0 then\n"
                    "   assert self.control_%s.open()==0\n  end\n",node.name,node.name,node.name);
                continue;
            }
            if (!strcmp(node.type,"xui.inventoryGrid")) {
                emitInventorySplitStartup(&designer,document,&node);
                continue;
            }
            if (strcmp(node.type,"xui.codeEdit")) continue;
            uid_code_settings settings=uidCodeSettings(document,node.id,1);
            if (!settings.find_window) continue;
            append(&designer,"  if self.control_%s.getEffectiveVisible()!=0 and self.control_%s.getEffectiveEnabled()!=0 then\n"
                "   assert openFormCodeFind(self.control_%s,c_int(%d),",node.name,node.name,node.name,settings.find_window==2);
            emitCodeFindOptions(&designer,&settings.find);
            append(&designer,"==0\n  end\n");
        }
    }
    for (int i=0;i<uidNodeCount(document);++i) {
        uidNodeAt(document,i,&node);
        if (tableGridHasEditorHandler(document,&node)) {
            append(&designer," end\n\n func update_%s_cell(c_int row,c_int column,string value) as c_int\n"
                "  auto rows=self.editorRows_%s\n"
                "  if row<0 or int(row)>=rows.length then\n   return xui.XUI_ERROR_INVALID_ARGUMENT\n  end\n"
                "  auto cells=rows[int(row)]\n"
                "  if column<0 or int(column)>=cells.length then\n   return xui.XUI_ERROR_INVALID_ARGUMENT\n  end\n"
                "  auto previous=cells[int(column)]\n"
                "  cells[int(column)]=value\n"
                "  auto result=formGridTableView(self.control_%s).refresh()\n"
                "  if result!=0 then\n   cells[int(column)]=previous\n  end\n"
                "  return result\n",node.name,node.name,node.name);
        }
        if (!strcmp(node.type,"xui.msgTip")) {
            append(&designer," end\n\n func show_%s()\n",node.name);
            if (numberValue(document,node.id,"visible",1)!=0 && numberValue(document,node.id,"enabled",1)!=0) {
                append(&designer,"  self.control_%s.show(c_int(%d),",node.name,(int)numberValue(document,node.id,"behavior.type",0));
                stringLiteral(&designer,textValue(document,node.id,"text.text"));
                append(&designer,",c_float(%.9g))\n",numberValue(document,node.id,"behavior.duration",UID_MSGTIP_DURATION));
            } else append(&designer,"  return\n");
            continue;
        }
        if (uidInputKind(node.type)==UID_INPUT_MULTILINE && numberValue(document,node.id,"behavior.findWindow",0)) {
            int mode=(int)numberValue(document,node.id,"behavior.findWindow",0);
            append(&designer," end\n\n func showFind_%s()\n",node.name);
            if (*textValue(document,node.id,"find.pattern")) {
                append(&designer,"  auto originalStart,originalEnd=self.control_%s.getSelection()\n",node.name);
                emitTextFind(&designer,document,&node,(int)numberValue(document,node.id,"find.previewMode",0),1);
                append(&designer,"  self.control_%s.setSelection(originalStart,originalStart)\n",node.name);
            }
            append(&designer,"  self.control_%s.%s()\n",node.name,mode==2 ? "openReplace" : "openFind");
            if (*textValue(document,node.id,"find.pattern"))
                append(&designer,"  self.control_%s.setSelection(originalStart,originalEnd)\n",node.name);
            continue;
        }
        if (!strcmp(node.type,"xui.fileDialog")) {
            append(&designer," end\n\n func show_%s()\n",node.name);
            if (numberValue(document,node.id,"visible",1)!=0 && numberValue(document,node.id,"enabled",1)!=0) {
                append(&designer,"  auto dialog=self.control_%s\n  dialog.setOpen(c_int(1))\n",node.name);
                if (numberValue(document,node.id,"behavior.pathEditMode",0)!=0)
                    append(&designer,"  if dialog.isOpen()!=0 then\n"
                        "   auto ui=dialog.context() as Context\n"
                        "   ui.setFocusWidget(dialog.pathInput() as Widget)\n  end\n");
            } else append(&designer,"  return\n");
            continue;
        }
        if (!strcmp(node.type,"xui.msgBox")) {
            append(&designer," end\n\n func show_%s()\n",node.name);
            if (numberValue(document,node.id,"visible",1)!=0 && numberValue(document,node.id,"enabled",1)!=0)
                append(&designer,"  self.control_%s.setOpen(c_int(1))\n",node.name);
            else append(&designer,"  return\n");
            continue;
        }
        if (!strcmp(node.type,"xui.toast")) {
            append(&designer," end\n\n func show_%s(xui.ToastClickProc? onClick=null)\n",node.name);
            if (numberValue(document,node.id,"visible",1)!=0 && numberValue(document,node.id,"enabled",1)!=0) {
                if (needsToastClick) append(&designer,"  if onClick==null then\n   onClick=formToastClicked\n  end\n");
                emitToastQueue(&designer,document,&node);
            } else append(&designer,"  return\n");
            continue;
        }
        if (!strcmp(node.type,"xui.popup")) {
            append(&designer," end\n\n func open_%s(Widget? owner=null,Widget? focus=null)\n"
                "  auto trigger=self.popupAnchor_%s\n"
                "  if trigger.getEffectiveVisible()==0 or trigger.getEffectiveEnabled()==0 then\n   return\n  end\n"
                "  if owner!=null then\n   trigger=owner as Widget\n"
                "   if trigger.getEffectiveVisible()==0 or trigger.getEffectiveEnabled()==0 then\n    return\n   end\n"
                "  end\n"
                "  auto popup=self.control_%s\n  popup.setOwner(trigger)\n"
                "  assert setFormPopupFocus(popup,c_int(%d),focus)==0\n  assert popup.applyPlacement()==0\n"
                "  assert popup.setScroll(c_float(%.9g),c_float(%.9g))==0\n  assert popup.setOpen(c_int(1))==0\n",
                node.name,node.name,node.name,(int)numberValue(document,node.id,"behavior.focusPolicy",0),
                numberValue(document,node.id,"value.scrollX",0),numberValue(document,node.id,"value.scrollY",0));
            continue;
        }
        if (uidMenuKind(node.type)!=UID_MENU_POPUP) continue;
        append(&designer," end\n\n func open_%s()\n"
            "  auto anchor=self.menuAnchor_%s\n  auto menu=self.control_%s\n"
            "  if anchor.getEffectiveVisible()==0 or anchor.getEffectiveEnabled()==0 or menu.getVisible()==0 or menu.getEnabled()==0 then\n"
            "   return\n  end\n"
            "  auto origin=anchor.getWorldRect()\n"
            "  menu.openAt(anchor,c_float(origin.fX),c_float(origin.fY))\n",node.name,node.name,node.name);
        long hover=lround(numberValue(document,node.id,"data.hoverIndex",-1));
        if (hover>=0) append(&designer,"  assert menu.setHoverIndex(c_int(%ld))==0\n",hover);
    }
    append(&events, "\nexport func buildForm(xui.Context ui,xui.Widget root%s) as FormControls\n auto form=FormControls(ui,root%s)\n",
           needsAssets ? ",string assetDirectory=\".\"" : "",needsAssets ? ",assetDirectory" : "");
    for (int i = 0; i < uidNodeCount(document); ++i) {
        uidNodeAt(document, i, &node);
        if (node.id == root) continue;
        if (!strcmp(node.type,"xui.button")) {
            const char *message=textValue(document,node.id,"event.onClick");
            uid_binding click;
            if (*message && (uidGetBinding(document,node.id,"click",&click)!=UID_OK || !click.handler[0])) {
                append(&events," form.control_%s.setClick(func(xui.Widget sender)\n  println(",node.name);
                stringLiteral(&events,message);
                append(&events,")\n end)\n");
            }
        }
        int boundInnerTable=0;
        for (int event=0;event<node.binding_count;++event) {
            uid_binding binding;
            if (uidGetBindingAt(document,node.id,event,&binding)!=UID_OK || !binding.handler[0]) continue;
            const xide_form_control *control=xideFormEventControl(node.type,binding.event_id);
            if (!strcmp(control->id,"xui.virtualJoystick")) {
                append(&events," form.control_%s.setChange(func(xui.Widget sender, xui.CallbackConstVirtualJoystickState state)\n"
                    "  %s(form,sender,state.fX,state.fY)\n end)\n",node.name,binding.handler);
                continue;
            }
            if (!strcmp(control->id,"xui.codeEdit")) {
                append(&events," form.control_%s.setDocumentChangeCallback(func(xui.CallbackCodeDocument document, xui.CodeRange changed, c_uint version)\n"
                    "  %s(form,form.control_%s,changed.iStart,changed.iEnd,version)\n end)\n",
                    node.name,binding.handler,node.name);
                continue;
            }
            int playhead=!strcmp(control->eventSetter,"setCurrentFrameCallbacks");
            int frameClick=!strcmp(control->eventSetter,"setFrameClick");
            int innerTable=gridEventUsesTableView(node.type,binding.event_id);
            /* The inner table publishes these events. Handlers receive the authored grid. */
            if (innerTable) {
                if (!boundInnerTable) {
                    append(&events," auto bindingTable_%s=formGridTableView(form.control_%s)\n",node.name,node.name);
                    boundInnerTable=1;
                }
                append(&events," bindingTable_%s.",node.name);
            } else append(&events," form.control_%s.",node.name);
            append(&events,"%s(%sfunc(xui.%s sender",control->eventSetter,
                playhead ? "null," : "",xideFormEventSender(control));
            const xide_form_event_argument *arguments=control->eventArguments;
            for (const xide_form_event_argument *arg=arguments;arg && arg->type;++arg)
                append(&events,", %s %s",arg->type,arg->name);
            if (!strcmp(control->eventSetter,"setEditor")) append(&events,", xui.Rect bounds");
            int hasResult=xideFormEventDefaultReturn(control)!=NULL;
            append(&events,")%s\n  %s%s(form,",hasResult ? " as c_int" : "",hasResult ? "return " : "",binding.handler);
            if (innerTable) append(&events,"form.control_%s",node.name);
            else append(&events,"sender");
            for (const xide_form_event_argument *arg=arguments;arg && arg->type;++arg)
                append(&events,",%s",arg->name);
            append(&events,")\n end%s)\n",frameClick ? ",null" : "");
        }
    }
    append(&designer, " end\nend\n");
    append(&events, " return form\nend\n");
    out->designer = sourceTake(&designer);
    out->events = sourceTake(&events);
    xrtBufferUnit(&designer.bytes);
    xrtBufferUnit(&events.bytes);
    if (out->designer && out->events) return UID_OK;
    xideFormSourcesClear(out);
    return UID_ERROR;
}

int xideFormGenerate(const uid_snapshot* snapshot,const char* stem,xide_form_sources* out)
{
    return generateForm(snapshot,stem,out,FORM_CURRENT);
}

int xideFormDesignerMatchesPrevious(const uid_snapshot* snapshot,const char* stem,const char* text)
{
    for (int version=FORM_BEFORE_SPLIT_FOCUSABLE;version<=FORM_BEFORE_TABLE_FOCUS;++version) {
        xide_form_sources previous={0};
        int matches=generateForm(snapshot,stem,&previous,version)==UID_OK && !strcmp(previous.designer,text);
        xideFormSourcesClear(&previous);
        if (matches) return 1;
    }
    return 0;
}

int xideFormSeedCreate(xide_form_seed* seed)
{
    *seed = (xide_form_seed){0};
    uid_context* context = NULL;
    uid_document* document = NULL;
    uid_snapshot* snapshot = NULL;
    int result = uidContextCreate(&context);
    if (result == UID_OK) result = uidRegisterBuiltins(context);
    if (result == UID_OK) result = uidDocumentCreate(context, "MainForm", &document);
    if (result == UID_OK) result = uidSetProperty(document, uidDocumentRoot(document), "text", uidString("xlang 窗体"));
    if (result == UID_OK) result = uidDocumentSerialize(document, &seed->document, NULL);
    if (result == UID_OK) result = uidSnapshotCreate(document, &snapshot);
    if (result == UID_OK) result = xideFormGenerate(snapshot, "MainForm", &seed->generated);
    if (snapshot) uidSnapshotDestroy(snapshot);
    if (document) uidDocumentDestroy(document);
    if (context) uidContextDestroy(context);
    if (result != UID_OK) xideFormSeedClear(seed);
    return result;
}

void xideFormSeedClear(xide_form_seed* seed)
{
    uidFree(seed->document);
    seed->document = NULL;
    xideFormSourcesClear(&seed->generated);
}

const char* xideFormSeedContent(const xide_form_seed* seed, const char* path)
{
    if (!strcmp(path, "MainForm.xform.json")) return seed->document;
    if (!strcmp(path, "MainForm.designer.xl")) return seed->generated.designer;
    if (!strcmp(path, "MainForm.events.g.xl")) return seed->generated.events;
    return NULL;
}
