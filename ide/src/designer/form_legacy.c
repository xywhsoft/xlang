#include "designer/form_legacy.h"
#include "designer/form_assets.h"
#include "designer/form_events.h"
#include "designer/form_outputs.h"
#include "designer/uid/uid_scalar_controls.h"
#include "designer/uid/uid_hyperlink_fields.h"
#include "designer/uid/uid_scroll_controls.h"
#include "designer/uid/uid_table_fields.h"
#include "designer/uid/uid_table_edit_xui.h"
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
#include "designer/uid/uid_dock_layout.h"
#include "designer/uid/uid_label.h"
#include "designer/uid/uid_message.h"
#include "designer/uid/uid_timeline.h"
#include "designer/uid/uid_property_grid.h"
#include "designer/uid/uid_terminal.h"
#include "designer/uid/uid_markdown.h"
#include "designer/uid/uid_game.h"
#include "designer/uid/uid_graph.h"
#include "designer/uid/uid_layout.h"
#include "designer/uid/uid_common.h"
#include "designer/uid/uid_button.h"
#include "designer/uid/uid_code_edit.h"
#include "lang/languages.h"
#include "platform/path.h"
#include <ctype.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Match the standalone UIDesign v1 reader and writer. Shell bundles can
 * carry a component form and a separate C source body. */
#define LEGACY_V1_DOCUMENT_BYTES (16u * 1024u * 1024u)
#define LEGACY_SHELL_CODE_BYTES (1024u * 1024u)
/* The standalone UIDesign v1 artboard and default preview use these dimensions. */
#define LEGACY_V1_ARTBOARD_WIDTH 900
#define LEGACY_V1_ARTBOARD_HEIGHT 600

typedef struct legacy_node {
    const xvalue* source;
    const struct legacy_node* previousSibling;
    const char* type;
    int id, parent;
    uid_id converted;
    int splitIds[UID_MAX_SPLIT_PANES], splitCount;
} legacy_node;

static xstrview stringView(const char* text) { return (xstrview){text, strlen(text)}; }
static xvalue* field(const xvalue* object, const char* key) { return xrtValueObjectGet(object, stringView(key)); }

static const char* text(const xvalue* value)
{
    xstrview view;
    return value && xrtValueGetString(value, &view) && !memchr(view.Data, 0, view.Size) ? view.Data : NULL;
}

static int integer(const xvalue* object, const char* key, int* out)
{
    const xvalue* value = field(object, key);
    if (value && xrtValueType(value) == XVALUE_FLOAT) {
        double number;
        if (!xrtValueGetFloat(value, &number) || !isfinite(number) || number < INT_MIN || number > INT_MAX ||
            trunc(number) != number) return 0;
        *out = (int)number;
    } else {
        int64 number;
        if (!xrtValueGetInt(value, &number) || number < INT_MIN || number > INT_MAX) return 0;
        *out = (int)number;
    }
    return 1;
}

static int nodeFlag(const xvalue* node, const char* key, int fallback)
{
    const xvalue* value = field(node, key);
    if (!value) return fallback;
    switch (xrtValueType(value)) {
    case XVALUE_BOOL: {
        bool state;
        return xrtValueGetBool(value, &state) ? state : fallback;
    }
    case XVALUE_INT: {
        int64 state;
        return xrtValueGetInt(value, &state) ? state != 0 : fallback;
    }
    case XVALUE_FLOAT: {
        double state;
        return xrtValueGetFloat(value, &state) ? state != 0.0 : fallback;
    }
    default:
        return fallback;
    }
}

static const char* property(const legacy_node* node, const char* key)
{
    xvalue* properties = field(node->source, "properties");
    for (size_t i = 0; i < xrtValueCount(properties); ++i) {
        xvalue* row = xrtValueArrayAt(properties, i);
        const char* id = text(field(row, "id"));
        if (id && !strcmp(id, key)) {
            /* UIDesign v1 treats a property row without a value as empty. */
            const xvalue* value = field(row, "value");
            return value ? text(value) : "";
        }
    }
    return NULL;
}

static double number(const char* value, double fallback)
{
    if (!value || !*value) return fallback;
    char* end;
    double result = strtod(value, &end);
    return end > value && !*end && isfinite(result) ? result : fallback;
}

static double legacyPixelValue(double value)
{
    /* UIDesign read these values as floats and assigned them to native int fields. */
    return value>=INT_MIN && value<=INT_MAX ? trunc((float)value) : value;
}

static int legacyInteger(const char* value, int fallback)
{
    if (!value || !*value) return fallback;
    long long parsed=strtoll(value,NULL,10);
    if (parsed<INT_MIN) return INT_MIN;
    if (parsed>INT_MAX) return INT_MAX;
    return (int)parsed;
}

static int boolean(const char* value, int fallback)
{
    if (!value || !*value) return fallback;
    if (!_stricmp(value,"true") || !_stricmp(value,"yes") || !_stricmp(value,"on") ||
        !_stricmp(value,"enabled") || !_stricmp(value,"checked") || !strcmp(value,"1")) return 1;
    if (!_stricmp(value,"false") || !_stricmp(value,"no") || !_stricmp(value,"off") ||
        !_stricmp(value,"disabled") || !_stricmp(value,"unchecked") || !strcmp(value,"0")) return 0;
    return fallback;
}

static const char* controlType(const xvalue* node)
{
    /* Stable UIDesign v1 typeId values from ui_design_node_type_t. */
    static const struct { const char* old; const char* current; } types[] = {
        [1] = {"widget", "xui.widget"},
        [2] = {"label", "xui.label"},
        [3] = {"hyperlink", "xui.hyperlink"},
        [4] = {"button", "xui.button"},
        [5] = {"checkbox", "xui.checkbox"},
        [6] = {"radio", "xui.radio"},
        [7] = {"toggle", "xui.toggle"},
        [8] = {"input", "xui.input"},
        [9] = {"tag_input", "xui.tagInput"},
        [10] = {"numeric_input", "xui.numericInput"},
        [11] = {"text_edit", "xui.textEdit"},
        [12] = {"panel", "xui.panel"},
        [13] = {"separator", "xui.separator"},
        [14] = {"progress", "xui.progress"},
        [15] = {"step_bar", "xui.stepBar"},
        [16] = {"chart", "xui.chart"},
        [17] = {"scrollbar", "xui.scrollBar"},
        [18] = {"slider", "xui.slider"},
        [19] = {"range_slider", "xui.rangeSlider"},
        [20] = {"page", "xui.page"},
        [21] = {"carousel", "xui.carousel"},
        [22] = {"combobox", "xui.comboBox"},
        [23] = {"listview", "xui.listView"},
        [24] = {"treeview", "xui.treeView"},
        [25] = {"tableview", "xui.tableView"},
        [26] = {"tablegrid", "xui.tableGrid"},
        [27] = {"qrcode", "xui.qrCode"},
        [28] = {"image", "xui.image"},
        [29] = {"breadcrumb", "xui.breadcrumb"},
        [30] = {"check_card", "xui.checkCard"},
        [31] = {"radio_group", "xui.radioGroup"},
        [32] = {"virtual_joystick", "xui.virtualJoystick"},
        [33] = {"inventory_grid", "xui.inventoryGrid"},
        [34] = {"terminal", "xui.terminal"},
        [35] = {"split_layout", "xui.splitLayout"},
        [36] = {"tabs", "xui.tabs"},
        [37] = {"accordion", "xui.accordion"},
        [38] = {"window", "xui.window"},
        [39] = {"scroll_frame", "xui.scrollFrame"},
        [40] = {"scroll_view", "xui.scrollView"},
        [41] = {"canvas", "xui.canvas"},
        [42] = {"message_list", "xui.messageList"},
        [43] = {"timeline_view", "xui.timeLineView"},
        [44] = {"property_grid", "xui.propertyGrid"},
        [45] = {"menubar", "xui.menuBar"},
        [46] = {"toolbar", "xui.toolbar"},
        [47] = {"statusbar", "xui.statusBar"},
        [48] = {"dock_panel", "xui.dockPanel"},
        [49] = {"popup", "xui.popup"},
        [50] = {"menu", "xui.menu"},
        [51] = {"msgbox", "xui.msgBox"},
        [52] = {"file_dialog", "xui.fileDialog"},
        [53] = {"msgtip", "xui.msgTip"},
        [54] = {"toast", "xui.toast"},
        [55] = {"cascader", "xui.cascader"},
        [56] = {"color_picker", "xui.colorPicker"},
        [57] = {"date_picker", "xui.datePicker"},
        [58] = {"code_edit", "xui.codeEdit"},
        [59] = {"flow_graph", "xui.flowGraph"},
        [60] = {"workflow", "xui.workflow"},
        [61] = {"document_view", "xui.documentView"},
        [62] = {"document_editor", "xui.documentEditor"},
    };
    const size_t count = sizeof(types) / sizeof(types[0]);
    const char* legacy = text(field(node, "type"));
    if (legacy && *legacy) {
        for (size_t i = 1; i < count; ++i)
            if (types[i].old && !strcmp(legacy, types[i].old)) return types[i].current;
        return NULL;
    }
    int id;
    return integer(node, "typeId", &id) && id > 0 && (size_t)id < count ? types[id].current : NULL;
}

static int failure(xide_model_error* error, int code, const char* message, int node)
{
    if (error) {
        error->code = code;
        if (node > 0) snprintf(error->message, sizeof(error->message), "旧设计的控件 %d：%s", node, message);
        else snprintf(error->message, sizeof(error->message), "%s", message);
    }
    return 0;
}

static legacy_node* findNode(legacy_node* nodes, int count, int id)
{
    for (int i = 0; id && i < count; ++i)
        if (nodes[i].id == id) return &nodes[i];
    return NULL;
}

/* This decoder exists only at the old file format boundary. The resulting
   form stores native arrays and the property editors work on records. */
static int nextDelimitedRow(const char** cursor, int escaped, char delimiter,
                            char* row, size_t rowCapacity, char** cells, int capacity)
{
    const char* read = *cursor;
    if (!read || !*read) return 0;
    char* write = row;
    int fields = 1;
    cells[0] = write;
    while (*read && *read != '\n') {
        if ((size_t)(write - row) + 1 >= rowCapacity) return -1;
        char ch = *read++;
        if (ch == delimiter) {
            *write++ = 0;
            if (fields < capacity) cells[fields++] = write;
            continue;
        }
        if (escaped && ch == '\\') {
            if (*read == 'n') { ch = '\n'; ++read; }
            else if (*read == 'r') { ch = '\r'; ++read; }
            else if (*read == '\\' || *read == '|') ch = *read++;
        } else if (ch == '\r' && (*read == '\n' || !*read)) continue;
        *write++ = ch;
    }
    *write = 0;
    *cursor = *read ? read + 1 : read;
    return fields;
}

static int nextRow(const char** cursor, int escaped, char row[UID_MAX_TEXT + 1], char** cells, int capacity)
{
    return nextDelimitedRow(cursor, escaped, '|', row, UID_MAX_TEXT + 1, cells, capacity);
}

/* Composite records can hold several full-sized fields. Reserve one physical
   line and let the destination model enforce the limits on individual values. */
static char* legacyRowStorage(const char* cursor, size_t* capacity)
{
    size_t longest=0;
    while (*cursor) {
        size_t length=strcspn(cursor,"\n");
        if (length>longest) longest=length;
        cursor+=length;
        if (*cursor) ++cursor;
    }
    *capacity=longest+1;
    return malloc(*capacity);
}

static int beginRows(const char** cursor)
{
    static const char marker[] = "@uidesign:cells:1\n";
    if (!*cursor || strncmp(*cursor, marker, sizeof(marker) - 1)) return 0;
    *cursor += sizeof(marker) - 1;
    return 1;
}

static int setArray(uid_document* target, uid_id id, const char* key, char* json, int result)
{
    if (result == UID_OK) result = uidSetProperty(target, id, key, uidArray(json));
    uidFree(json);
    return result;
}

static int convertScalarField(uid_document* target, const legacy_node* node, const char* key, int kind);
static char *trimLegacyField(char *value);

static void trimPlainFields(char** fields,int count,int escaped)
{
    if (!escaped)
        for (int i=0;i<count;++i) fields[i]=trimLegacyField(fields[i]);
}

static int readLegacyListRows(const char* cursor,uid_list_rows* rows)
{
    int escaped = beginRows(&cursor), fields;
    char row[UID_MAX_TEXT + 1], *cells[3];
    while ((fields = nextRow(&cursor, escaped, row, cells, 3)) > 0) {
        trimPlainFields(cells,fields,escaped);
        if (!*cells[0]) continue;
        if (rows->count == UID_MAX_LIST_ROWS) return UID_LIMIT;
        char* copy = _strdup(cells[0]);
        if (!copy) return UID_ERROR;
        int enabled=fields<2 || (_stricmp(cells[1],"disabled") && boolean(cells[1],1));
        int selection=UID_LIST_INHERIT;
        if (fields>2) {
            const char* state=cells[2];
            int selected=!_stricmp(state,"selected") || !_stricmp(state,"current") ||
                         !_stricmp(state,"active") || boolean(state,0);
            selection=selected ? UID_LIST_SELECTED : UID_LIST_UNSELECTED;
        }
        rows->items[rows->count] = (uid_list_row){rows->count + 1, enabled, copy, selection};
        ++rows->count;
    }
    return fields<0 ? UID_LIMIT : UID_OK;
}

static int convertList(uid_document* target, const legacy_node* node)
{
    static const char defaults[]="Item 1\nItem 2\nItem 3";
    const char* encoded=property(node,"data.items");
    uid_list_rows rows={0};
    int result=encoded ? readLegacyListRows(encoded,&rows) : UID_OK;
    if (!result && !rows.count && (!encoded || *encoded)) result=readLegacyListRows(defaults,&rows);
    char* json = NULL;
    if (result == UID_OK) result = uidListRowsWrite(&rows, &json);
    uidListRowsClear(&rows);
    result=setArray(target,node->converted,"items",json,result);
    if (result==UID_OK && !property(node,"data.selected"))
        result=uidSetProperty(target,node->converted,"data.selected",uidNumber(0));
#define VALUE(KEY,KIND) if (result==UID_OK) result=convertScalarField(target,node,KEY,KIND);
#define METRIC(KEY,LABEL,STYLE,DEFAULT,MIN,MAX) VALUE(KEY,UID_NUMBER)
#define COLOR(KEY,LABEL,STYLE,DEFAULT) VALUE(KEY,UID_COLOR)
    VALUE("data.selected",UID_NUMBER)
    VALUE("value.scrollY",UID_NUMBER)
    VALUE("behavior.selectionMode",UID_NUMBER)
    VALUE("behavior.repeatSelect",UID_BOOL)
    VALUE("behavior.scrollbarMode",UID_NUMBER)
    UID_LIST_METRICS(METRIC)
    UID_LIST_COLORS(COLOR)
    UID_LIST_SCROLL_COLORS(COLOR)
#undef COLOR
#undef METRIC
#undef VALUE
    return result;
}

static int treeInteger(const char* value, int* out)
{
    char* end;
    long long parsed = strtoll(value,&end,10);
    if (end == value || *end || parsed < INT_MIN || parsed > INT_MAX) return 0;
    *out = (int)parsed;
    return 1;
}

static int convertTree(uid_document* target, const legacy_node* node)
{
    const char* cursor = property(node,"data.nodes");
    if (!cursor) return convertScalarField(target,node,"data.selected",UID_NUMBER);
    uid_tree_items tree = {0};
    int parents[UID_MAX_TREE_ITEMS], levels = 0;
    int escaped = beginRows(&cursor), count, result = UID_OK;
    char row[UID_MAX_TEXT + 1], *fields[9];
    while ((count = nextRow(&cursor,escaped,row,fields,9)) > 0) {
        int spaces = 0, tabs = 0;
        for (char* p = row; *p == ' ' || *p == '\t'; ++p) {
            spaces += *p == ' ';
            tabs += *p == '\t';
        }
        for (int i = 0; i < count; ++i) {
            if (escaped && i) continue;
            fields[i] += strspn(fields[i]," \t");
            if (!escaped) {
                char* end = fields[i] + strlen(fields[i]);
                while (end > fields[i] && (end[-1] == ' ' || end[-1] == '\t')) *--end = 0;
            }
        }
        if (!*fields[0]) continue;
        if (tree.count == UID_MAX_TREE_ITEMS) { result = UID_LIMIT; break; }
        uid_tree_item item = {.id=tree.count+1,.parent=-1,.expanded=1,.enabled=1,.icon=1};
        int id, parent, depth = tabs + spaces / 2;
        int explicitDepth;
        int explicitRow = count >= 4 && treeInteger(fields[0],&id) && treeInteger(fields[1],&parent) &&
                          treeInteger(fields[2],&explicitDepth);
        const char* title = explicitRow ? fields[3] : fields[0];
        if (explicitRow) {
            item.id = id;
            item.parent = parent < 0 ? -1 : parent;
            depth = explicitDepth;
        } else {
            if (depth > levels) depth = levels;
            if (depth) item.parent = parents[depth-1];
            if (count >= 7) (void)treeInteger(fields[6],&item.id);
            if (count == 5) (void)treeInteger(fields[4],&item.id);
        }
        int flags = explicitRow ? 4 : 1;
        if (count > flags) item.expanded = boolean(fields[flags],1);
        if (count > flags+1) item.enabled = boolean(fields[flags+1],1);
        if (count >= flags+5) {
            item.icon = boolean(fields[flags+2],1);
            item.checkbox = boolean(fields[flags+3],0);
            item.checked = boolean(fields[flags+4],0);
        } else if (count > flags+2) {
            item.checkbox = 1;
            item.checked = boolean(fields[flags+2],0);
        }
        if (depth >= 0 && depth < UID_MAX_TREE_ITEMS && depth <= levels) {
            parents[depth] = item.id;
            levels = depth+1;
        }
        item.text = _strdup(title);
        if (!item.text) { result = UID_ERROR; break; }
        tree.items[tree.count++] = item;
    }
    if (result == UID_OK && count < 0) result = UID_LIMIT;
    char* json = NULL;
    if (result == UID_OK) result = uidTreeItemsWrite(&tree,&json);
    result=setArray(target,node->converted,"nodes",json,result);
    if (!result) result=convertScalarField(target,node,"data.selected",UID_NUMBER);
    uid_value initial;
    if (!result) result=uidGetProperty(target,node->converted,"data.selected",&initial);
    if (!result && initial.number>=0 && !uidTreeInitialVisible(&tree,(int)initial.number))
        result=uidSetProperty(target,node->converted,"data.selected",uidNumber(-1));
    uidTreeItemsClear(&tree);
    return result;
}

static int readLegacyTableRows(const char* cursor,const uid_table_columns* columns,uid_table_rows* rows)
{
    char* cells[UID_MAX_TABLE_COLUMNS];
    int escaped = beginRows(&cursor);
    if (!*cursor) return UID_OK;
    size_t capacity;
    char* row=legacyRowStorage(cursor,&capacity);
    if (!row) return UID_ERROR;
    int result = UID_OK;
    while (*cursor && result == UID_OK) {
        size_t length = strcspn(cursor, "\r\n");
        char delimiter = !escaped && memchr(cursor, ',', length) ? ',' : '|';
        int fields = nextDelimitedRow(&cursor, escaped, delimiter, row, capacity, cells, UID_MAX_TABLE_COLUMNS);
        if (fields<0) { result=UID_LIMIT; break; }
        trimPlainFields(cells,fields,escaped);
        if (!escaped && fields == 1 && !*cells[0]) continue;
        if (rows->count==UID_MAX_TABLE_ROWS) { result=UID_LIMIT; break; }
        uid_table_row* item = &rows->items[rows->count++];
        item->id = rows->count;
        for (int i = 0; result == UID_OK && i < fields && i < columns->count; ++i)
            result = uidTableRowSetText(item, columns->items[i].id, cells[i]);
    }
    free(row);
    return result;
}

static int convertTableRows(uid_document* target, const legacy_node* node, const uid_table_columns* columns)
{
    static const char defaults[]="Button,118,32\nInput,180,30\nTable,320,180";
    const char* encoded=property(node,"data.rows");
    uid_table_rows rows={0};
    int result=columns->count && encoded ? readLegacyTableRows(encoded,columns,&rows) : UID_OK;
    if (!result && columns->count && !rows.count && (!encoded || *encoded))
        result=readLegacyTableRows(defaults,columns,&rows);
    char* json = NULL;
    if (result == UID_OK) result = uidTableRowsWrite(&rows, &json);
    uidTableRowsClear(&rows);
    return setArray(target,node->converted,"rows",json,result);
}

static int convertTableMerges(uid_document* target, const legacy_node* node)
{
    const char* cursor = property(node,"data.merges");
    if (!cursor) return UID_OK;
    uid_table_merges merges = {0};
    char row[UID_MAX_TEXT+1], *cells[5];
    int fields, escaped = beginRows(&cursor);
    while ((fields = nextRow(&cursor,escaped,row,cells,5)) > 0) {
        if (fields == 1 && !*cells[0]) continue;
        if (fields < 4) return UID_INVALID;
        double r=number(cells[0],-1), c=number(cells[1],-1);
        double h=fmax(1,number(cells[2],1)), w=fmax(1,number(cells[3],1));
        if (r < 0 || r >= UID_MAX_TABLE_ROWS || floor(r) != r || c < 0 || c >= UID_MAX_TABLE_COLUMNS ||
            floor(c) != c || h > UID_MAX_TABLE_ROWS-r || floor(h) != h ||
            w > UID_MAX_TABLE_COLUMNS-c || floor(w) != w) return UID_INVALID;
        if (h == 1 && w == 1) continue;
        if (merges.count == UID_MAX_TABLE_MERGES) return UID_LIMIT;
        merges.items[merges.count++] = (uid_table_merge){(int)r,(int)c,(int)h,(int)w,fields<5 || boolean(cells[4],1)};
    }
    if (fields < 0) return UID_LIMIT;
    char* json = NULL;
    int result = uidTableMergesWrite(&merges,&json);
    return setArray(target,node->converted,"merges",json,result);
}

static int parseColor(const char* value, uint32_t* out)
{
    while (*value==' ' || *value=='\t') ++value;
    if (*value=='#') ++value;
    size_t length=strspn(value,"0123456789abcdefABCDEF");
    if (length!=6 && length!=8) return 0;
    const char* end=value+length;
    while (*end==' ' || *end=='\t') ++end;
    if (*end) return 0;
    uint32_t color=(uint32_t)strtoul(value,NULL,16);
    *out=length==6 ? (color<<8)|255u : color;
    return 1;
}

static int tableColumnType(const char* text, int fallback)
{
#define TYPE(ID, NATIVE, LABEL, LEGACY) if (!_stricmp(text,LEGACY)) return ID;
    UID_TABLE_COLUMN_TYPES(TYPE)
#undef TYPE
    static const struct {const char* name; int type;} aliases[] = {
        {"string",UID_COLUMN_TEXT},{"integer",UID_COLUMN_INTEGER},{"double",UID_COLUMN_NUMBER},{"number",UID_COLUMN_NUMBER},
        {"boolean",UID_COLUMN_CHECKBOX},{"check",UID_COLUMN_CHECKBOX},{"checkbox",UID_COLUMN_CHECKBOX},
        {"memo",UID_COLUMN_MULTILINE},{"multiline",UID_COLUMN_MULTILINE},{"combo",UID_COLUMN_ENUM}
    };
    for (size_t i=0;i<sizeof(aliases)/sizeof(aliases[0]);++i)
        if (!_stricmp(text,aliases[i].name)) return aliases[i].type;
    double native = number(text,-1);
    static const int types[] = {UID_COLUMN_TEXT,UID_COLUMN_INTEGER,UID_COLUMN_NUMBER,UID_COLUMN_CHECKBOX,
        UID_COLUMN_MULTILINE,UID_COLUMN_DATE,UID_COLUMN_TIME,UID_COLUMN_DATETIME,UID_COLUMN_ENUM,UID_COLUMN_COLOR,
        UID_COLUMN_PICKER,UID_COLUMN_CUSTOM,UID_COLUMN_FILE,UID_COLUMN_IMAGE};
    return native >= 0 && native < UID_COLUMN_TYPES && floor(native) == native ? types[(int)native] : fallback;
}

static int tableInteger(const char* text, int fallback)
{
    double value=number(text,fallback);
    return value>=INT_MIN && value<=INT_MAX && floor(value)==value ? (int)value : fallback;
}

static void legacyEditorNumbers(uid_table_editor_numbers* n, const char* min, const char* max,
                                const char* step, const char* precision, const char* nullable)
{
    if (*min) { n->minimum=number(min,-1000000000.0); n->present|=UID_EDIT_MIN; }
    if (*max) { n->maximum=number(max,1000000000.0); n->present|=UID_EDIT_MAX; }
    if (*step) { n->step=number(step,0); n->present|=UID_EDIT_STEP; }
    if (*precision) { n->precision=tableInteger(precision,-1); n->present|=UID_EDIT_PRECISION; }
    if (*nullable) { n->nullable=boolean(nullable,0); n->present|=UID_EDIT_NULLABLE; }
}

static int titleContains(const char* title,const char* word)
{
    size_t length=strlen(word);
    for (;*title;++title)
        if (!_strnicmp(title,word,length)) return 1;
    return 0;
}

static int inferLegacyColumnType(const char* title,int index,int grid)
{
    if (!grid) return UID_COLUMN_TEXT;
    if (titleContains(title,"color") || titleContains(title,"colour")) return UID_COLUMN_COLOR;
    if (titleContains(title,"enabled") || titleContains(title,"visible") || titleContains(title,"checked"))
        return UID_COLUMN_CHECKBOX;
    if (index && (titleContains(title,"width") || titleContains(title,"height") || titleContains(title,"size") ||
        titleContains(title,"value") || !_stricmp(title,"x") || !_stricmp(title,"y"))) return UID_COLUMN_NUMBER;
    return UID_COLUMN_TEXT;
}

static int appendLegacyColumn(uid_table_columns* columns, char** cells, int fields, int grid, double defaultWidth)
{
    if (!*cells[0]) return UID_OK;
    if (columns->count == UID_MAX_TABLE_COLUMNS) return UID_LIMIT;
    int index = columns->count++;
    uid_table_column* column = &columns->items[index];
    const char* title = cells[0];
    int inferred=inferLegacyColumnType(title,index,grid);
    column->id = index+1;
    column->title = _strdup(title);
    column->key = _strdup(fields > 3 && *cells[3] ? cells[3] : title);
    if (!column->title || !column->key) return UID_ERROR;
    double width = index ? defaultWidth : 130;
    column->width = fields > 1 ? number(cells[1],width) : width;
    column->type = fields > 2 ? tableColumnType(cells[2],inferred) : inferred;
    column->hidden = fields > 4 && !boolean(cells[4],1);
    column->resizable = fields < 6 || boolean(cells[5],1);
    if (fields > 6) {
        if (!_stricmp(cells[6],"center") || !_stricmp(cells[6],"middle")) column->align = 1;
        else if (!_stricmp(cells[6],"right")) column->align = 2;
        else {
            double align = number(cells[6],0);
            if (align >= 0 && align <= 2 && floor(align) == align) column->align = (int)align;
        }
    }
    column->has_limits = 1;
    column->minimum = fields > 7 ? number(cells[7],24) : 24;
    column->maximum = fields > 8 ? number(cells[8],0) : 0;
    uint32_t* colors[] = {&column->background,&column->text_color,&column->grid_color};
    for (int i=9;i<fields && i<12;++i) {
        if (!*cells[i]) continue;
        if (!parseColor(cells[i],colors[i-9])) return UID_INVALID;
        column->has_style = 1;
    }
    if (grid && fields>12)
        legacyEditorNumbers(&column->editor,cells[12],fields>13 ? cells[13] : "","",
                            fields>14 ? cells[14] : "",fields>15 ? cells[15] : "");
    return UID_OK;
}

static int readLegacyTableStyle(uid_table_style* style, char** fields, int count, int cells)
{
    if (cells) {
        if (count > 2 && *fields[2]) style->type = tableColumnType(fields[2],UID_COLUMN_TEXT);
        if (count > 3 && *fields[3]) {
            char* copy = _strdup(fields[3]);
            if (!copy) return UID_ERROR;
            free(style->tooltip);
            style->tooltip = copy;
        }
        int* spans[] = {&style->row_span,&style->column_span};
        for (int i=4; i<count && i<6; ++i) {
            if (!*fields[i]) continue;
            double span = number(fields[i],1);
            if (span < 1 || span > (i == 4 ? UID_MAX_TABLE_ROWS : UID_MAX_TABLE_COLUMNS) || floor(span) != span) return UID_INVALID;
            *spans[i-4] = (int)span;
        }
        int* flags[] = {&style->disabled,&style->editing,&style->invalid,&style->dirty};
        for (int i=6; i<count && i<10; ++i)
            if (*fields[i]) *flags[i-6] = boolean(fields[i],0);
    } else {
        if (count > 1 && *fields[1]) style->height = number(fields[1],0);
        if (count > 2 && *fields[2]) style->selected = boolean(fields[2],0);
        if (count > 3 && *fields[3]) style->disabled = boolean(fields[3],0);
    }
    uint32_t* colors[] = {&style->background,&style->text_color,&style->grid_color};
    int start = cells ? 10 : 4;
    for (int i=start; i<count; ++i) {
        if (!*fields[i]) continue;
        if (!parseColor(fields[i],colors[i-start])) return UID_INVALID;
        style->has_colors = 1;
    }
    return UID_OK;
}

static int convertTableStyles(uid_document* target, const legacy_node* node, const uid_table_columns* columns,
                              uid_table_rows* rows, int cells)
{
    const char* cursor = property(node,cells ? "data.cellStyles" : "data.rowStyles");
    if (!cursor || !*cursor) return UID_OK;
    uid_table_styles styles = {0};
    char* fields[13];
    int escaped = beginRows(&cursor), count;
    size_t capacity;
    char* line=legacyRowStorage(cursor,&capacity);
    if (!line) return UID_ERROR;
    int result = UID_OK;
    while (result == UID_OK && (count = nextDelimitedRow(&cursor,escaped,'|',line,capacity,fields,cells ? 13 : 7)) > 0) {
        trimPlainFields(fields,count,escaped);
        double row = number(fields[0],-1), column = cells && count > 1 ? number(fields[1],-1) : -1;
        if (row < 0 || row >= UID_MAX_TABLE_ROWS || floor(row) != row ||
            (cells && (column < 0 || column >= columns->count || floor(column) != column))) continue;
        int index = (int)row;
        while (rows->count <= index) {
            int id = rows->count+1;
            rows->items[rows->count++] = (uid_table_row){.id=id};
        }
        int rowId = rows->items[index].id, columnId = cells ? columns->items[(int)column].id : 0;
        uid_table_style* style = uidTableStyleFind(&styles,rowId,columnId);
        if (!style) {
            result = uidTableStylesAppend(&styles,uidTableStyleDefault(rowId,columnId));
            if (result != UID_OK) break;
            style = &styles.items[styles.count-1];
        }
        result = readLegacyTableStyle(style,fields,count,cells);
    }
    free(line);
    if (result == UID_OK && count < 0) result = UID_LIMIT;
    char* json = NULL;
    if (result == UID_OK) result = uidTableStylesWrite(&styles,cells,&json);
    uidTableStylesClear(&styles);
    return setArray(target,node->converted,cells ? "cellStyles" : "rowStyles",json,result);
}

static int legacyDateMode(const char* text, int fallback)
{
    static const char* const names[]={"date","time","datetime","dateRange","timeRange","datetimeRange"};
    static const char* const aliases[]={"date","time","date_time","date_range","time_range","datetime_range"};
    for (int i=0; i<6; ++i)
        if (!_stricmp(text,names[i]) || !_stricmp(text,aliases[i])) return i;
    if (!_stricmp(text,"range")) return XUI_DATE_PICKER_MODE_DATE_RANGE;
    int mode=tableInteger(text,fallback);
    return mode>=0 && mode<6 ? mode : fallback;
}

static int nextEditorItem(const char** cursor, const char* delimiters, char out[UID_MAX_TEXT+1])
{
    const char* start=*cursor;
    if (!*start) { *out=0; return 0; }
    size_t length=strcspn(start,delimiters);
    *cursor=start+length+(start[length]!=0);
    while (length && (start[0]==' ' || start[0]=='\t')) { ++start; --length; }
    while (length && (start[length-1]==' ' || start[length-1]=='\t')) --length;
    if (length>UID_MAX_TEXT) return -1;
    memcpy(out,start,length);
    out[length]=0;
    return 1;
}

static int legacyEditorItems(uid_table_editor_rule* rule, const char* list, const char* values,
                             const char* enabled, const char* palette)
{
    char title[UID_MAX_TEXT+1], value[UID_MAX_TEXT+1], state[UID_MAX_TEXT+1];
    int item;
    while ((item=nextEditorItem(&list,",",title))>0) {
        if (!*title) continue;
        int index=rule->choice_count;
        if (index==UID_MAX_TABLE_EDITOR_ITEMS) return UID_LIMIT;
        if (nextEditorItem(&values,",",value)<0 || nextEditorItem(&enabled,",",state)<0) return UID_LIMIT;
        char* copy=_strdup(title);
        if (!copy) return UID_ERROR;
        rule->choices[rule->choice_count++]=(uid_table_editor_choice){copy,tableInteger(value,index),boolean(state,1)};
    }
    if (item<0) return UID_LIMIT;
    while ((item=nextEditorItem(&palette,",;",value))>0) {
        if (!*value) continue;
        if (rule->palette_count==UID_MAX_TABLE_EDITOR_ITEMS) return UID_LIMIT;
        uint32_t color;
        if (!parseColor(value,&color)) color=0x317ED6FFu;
        rule->palette[rule->palette_count++]=color;
    }
    return item<0 ? UID_LIMIT : UID_OK;
}

static int readLegacyEditor(uid_table_editor_rule* rule, char** fields, int count)
{
#define FIELD(I) ((I)<count ? fields[I] : "")
    rule->type=tableColumnType(FIELD(2),-1);
    legacyEditorNumbers(&rule->numbers,FIELD(4),FIELD(5),FIELD(6),FIELD(7),FIELD(8));
#define FLAG(I, BIT, MEMBER) if (*FIELD(I)) { rule->present|=BIT; rule->MEMBER=boolean(FIELD(I),0); }
    FLAG(9,UID_EDIT_ALPHA,alpha)
    FLAG(13,UID_EDIT_SECONDS,seconds)
    int mode=rule->type==UID_COLUMN_TIME ? XUI_DATE_PICKER_MODE_TIME :
        rule->type==UID_COLUMN_DATETIME ? XUI_DATE_PICKER_MODE_DATETIME : XUI_DATE_PICKER_MODE_DATE;
    if (*FIELD(12)) { mode=legacyDateMode(FIELD(12),mode); rule->date_mode=mode; rule->present|=UID_EDIT_DATE_MODE; }
    if (*FIELD(15) && uidTableEditorParseDate(FIELD(15),mode,&rule->date_minimum)) rule->present|=UID_EDIT_DATE_MIN;
    if (*FIELD(16) && uidTableEditorParseDate(FIELD(16),mode,&rule->date_maximum)) rule->present|=UID_EDIT_DATE_MAX;
    if (*FIELD(17) && uidTableEditorParseSpan(FIELD(17),&rule->span)) rule->present|=UID_EDIT_SPAN;
    const char* strings[]={FIELD(10),FIELD(11),FIELD(14),FIELD(18)};
    char** destinations[]={&rule->action,&rule->filter,&rule->format,&rule->separator};
    for (int i=0; i<4; ++i)
        if (*strings[i] && !(*destinations[i]=_strdup(strings[i]))) return UID_ERROR;
    int result=legacyEditorItems(rule,FIELD(3),FIELD(20),FIELD(21),FIELD(19));
    if (result!=UID_OK) return result;
    if (rule->choice_count) {
        if (*FIELD(22)) { rule->selected=tableInteger(FIELD(22),-1); rule->present|=UID_EDIT_SELECTED; }
        FLAG(23,UID_EDIT_USE_VALUE,use_value)
        if (*FIELD(24)) { rule->selected_value=tableInteger(FIELD(24),0); rule->present|=UID_EDIT_SELECTED_VALUE; }
    }
#undef FLAG
#undef FIELD
    return UID_OK;
}

static int convertTableEditors(uid_document* target, const legacy_node* node, const uid_table_columns* columns)
{
    if (strcmp(node->type,"xui.tableGrid")) return UID_OK;
    const char* cursor=property(node,"data.editorConfigs");
    if (!cursor || !*cursor) return UID_OK;
    char* fields[25];
    int escaped=beginRows(&cursor), count, result=UID_OK;
    size_t capacity;
    char* line=legacyRowStorage(cursor,&capacity);
    if (!line) return UID_ERROR;
    uid_table_editor_rules* rules=calloc(1,sizeof(*rules));
    if (!rules) { free(line); return UID_ERROR; }
    while (result==UID_OK && (count=nextDelimitedRow(&cursor,escaped,'|',line,capacity,fields,25))>0) {
        trimPlainFields(fields,count,escaped);
        if (count<2) continue;
        int row=tableInteger(fields[0],-1), column=tableInteger(fields[1],-1);
        if (row>=UID_MAX_TABLE_ROWS || column>=columns->count) continue;
        if (rules->count==UID_MAX_TABLE_EDITORS) { result=UID_LIMIT; break; }
        uid_table_editor_rule* rule=&rules->items[rules->count++];
        *rule=(uid_table_editor_rule){.row=row<0 ? 0 : row+1,.column=column<0 ? 0 : columns->items[column].id,.type=-1,.selected=-1};
        result=readLegacyEditor(rule,fields,count);
    }
    free(line);
    if (result==UID_OK && count<0) result=UID_LIMIT;
    char* json=NULL;
    if (result==UID_OK) result=uidTableEditorRulesWrite(rules,&json);
    uidTableEditorRulesClear(rules);
    free(rules);
    return setArray(target,node->converted,"editorConfigs",json,result);
}

static int convertTableData(uid_document* target, const legacy_node* node, const uid_table_columns* columns)
{
    int result = convertTableRows(target,node,columns);
    if (result != UID_OK) return result;
    if (property(node,"data.rowStyles") || property(node,"data.cellStyles")) {
        uid_value value;
        uid_table_rows rows;
        result = uidGetProperty(target,node->converted,"rows",&value);
        if (result == UID_OK) result = uidTableRowsRead(value.text,&rows);
        if (result != UID_OK) return result;
        int rowCount = rows.count;
        result = convertTableStyles(target,node,columns,&rows,0);
        if (result == UID_OK) result = convertTableStyles(target,node,columns,&rows,1);
        if (result == UID_OK && rows.count != rowCount) {
            char* json = NULL;
            result = uidTableRowsWrite(&rows,&json);
            result = setArray(target,node->converted,"rows",json,result);
        }
        uidTableRowsClear(&rows);
    }
    if (result == UID_OK) result=convertTableMerges(target,node);
    return result == UID_OK ? convertTableEditors(target,node,columns) : result;
}

static int readLegacyTableColumns(const char* cursor,int grid,double width,uid_table_columns* columns)
{
    int escaped = beginRows(&cursor), fields;
    if (!*cursor) return UID_OK;
    char* cells[16];
    size_t capacity;
    char* row=legacyRowStorage(cursor,&capacity);
    if (!row) return UID_ERROR;
    int result = UID_OK;
    while (*cursor && result == UID_OK) {
        size_t line = strcspn(cursor,"\r\n");
        int comma = !escaped && !memchr(cursor,'|',line) && memchr(cursor,',',line);
        fields = nextDelimitedRow(&cursor,escaped,comma ? ',' : '|',row,capacity,cells,16);
        if (fields < 0) { result = UID_LIMIT; break; }
        trimPlainFields(cells,fields,escaped);
        if (comma) {
            for (int i=0;i<fields && result == UID_OK;++i)
                result = appendLegacyColumn(columns,&cells[i],1,grid,width);
        } else result = appendLegacyColumn(columns,cells,fields,grid,width);
    }
    free(row);
    return result;
}

static int convertTable(uid_document* target, const legacy_node* node)
{
    static const char defaults[]="Name,Width,Height";
    const char* encoded=property(node,"data.columns");
    int grid=!strcmp(node->type,"xui.tableGrid");
    double width=number(property(node,"metrics.columnWidth"),100);
    uid_table_columns columns={0};
    int result=encoded ? readLegacyTableColumns(encoded,grid,width,&columns) : UID_OK;
    if (!result && !columns.count && (!encoded || *encoded))
        result=readLegacyTableColumns(defaults,grid,width,&columns);
    char* json = NULL;
    if (result == UID_OK) result = uidTableColumnsWrite(&columns, &json);
    result = setArray(target, node->converted, "columns", json, result);
    if (result == UID_OK) result = convertTableData(target,node,&columns);
    uidTableColumnsClear(&columns);
    return result;
}

static int dockRegion(const char* value, int fallback)
{
    static const char* const names[] = {"document", "left", "right", "top", "bottom"};
    for (int i = 0; i < UID_DOCK_REGIONS; ++i)
        if (value && !_stricmp(value, names[i])) return i;
    if (value && (!_stricmp(value,"fill") || !_stricmp(value,"center") || !_stricmp(value,"doc"))) return UID_DOCK_DOCUMENT;
    int region;
    return value && treeInteger(value,&region) && region>=0 && region<UID_DOCK_REGIONS ? region : fallback;
}

static int legacyDockSide(const char *value)
{
    if (!_stricmp(value,"hidden") || !_stricmp(value,"none")) return XUI_DOCK_PANEL_SIDE_NONE;
    int side;
    if (treeInteger(value,&side) && side>=XUI_DOCK_PANEL_SIDE_NONE && side<=XUI_DOCK_PANEL_SIDE_FILL)
        return side;
    side=dockRegion(value,UID_DOCK_DOCUMENT);
    return side==UID_DOCK_DOCUMENT ? XUI_DOCK_PANEL_SIDE_FILL : side;
}

static double dockSplitRatio(const legacy_node* node, int side)
{
    switch (side) {
    case UID_DOCK_LEFT: return number(property(node,"metrics.leftRatio"),.22);
    case UID_DOCK_RIGHT: return number(property(node,"metrics.rightRatio"),.24);
    case UID_DOCK_TOP: return .24;
    case UID_DOCK_BOTTOM: return number(property(node,"metrics.bottomRatio"),.24);
    default: return 0;
    }
}

static int convertDockWindows(uid_document* target, const legacy_node* node, uid_dock_windows *windows,
                              int sides[UID_MAX_DOCK_WINDOWS], int floating[UID_MAX_DOCK_WINDOWS])
{
    const char* cursor = property(node, "data.windows");
    int escaped = beginRows(&cursor), fields;
    char row[UID_MAX_TEXT + 1], *cells[16];
    int result = UID_OK;
    while (cursor && *cursor && result==UID_OK) {
        fields=nextRow(&cursor,escaped,row,cells,16);
        if (fields<0) { result=UID_LIMIT; break; }
        if (!escaped && fields==1) {
            char *colon=strchr(cells[0],':');
            if (colon) {
                *colon=0;
                cells[fields++]=colon+1;
            }
        }
        trimPlainFields(cells,fields,escaped);
        if (!fields || !*cells[0]) continue;
        if (windows->count == UID_MAX_DOCK_WINDOWS) { result = UID_LIMIT; break; }
        int side=fields>1 ? legacyDockSide(cells[1]) : XUI_DOCK_PANEL_SIDE_FILL;
        int region=fields>9 ? dockRegion(cells[9],UID_DOCK_DOCUMENT) : UID_DOCK_DOCUMENT;
        double fallback=dockSplitRatio(node,side);
        double ratio=fields>2 ? number(cells[2],fallback) : fallback;
        int index=windows->count++;
        sides[index]=side;
        floating[index]=fields>11 && boolean(cells[11],0);
        uid_dock_window* window=&windows->items[index];
        *window=(uid_dock_window){.id=index+1,.region=region,
            .side=side==XUI_DOCK_PANEL_SIDE_FILL ? 0 : side,
            .ratio=fmin(1,fmax(0,ratio)),.closable=fields<4 || boolean(cells[3],1),
            .locked=fields>4 && !boolean(cells[4],1),.active=fields>7 && boolean(cells[7],0)};
        const char* sample=fields>5 && *cells[5] ? cells[5] : cells[0];
        const char* pane=fields>6 ? cells[6] : "";
        window->title=_strdup(cells[0]);
        if (*pane) window->pane=_strdup(pane);
        if (*sample) window->content=_strdup(sample);
        if (!window->title || (*pane && !window->pane) || (*sample && !window->content)) result=UID_ERROR;
        if (fields>10 && boolean(cells[10],0)) window->state=UID_DOCK_HIDDEN;
        else if (floating[index]) window->state=UID_DOCK_FLOATING;
        else if (fields>8 && boolean(cells[8],0)) window->state=UID_DOCK_AUTO_HIDE;
        if (fields>12 || floating[index]) {
            window->has_bounds=1;
            window->float_x=fields>12 ? fmax(-8192,fmin(8192,number(cells[12],80))) : 80;
            window->float_y=fields>13 ? fmax(-8192,fmin(8192,number(cells[13],70))) : 70;
            window->float_width=fields>14 ? fmax(80,fmin(8192,number(cells[14],260))) : 260;
            window->float_height=fields>15 ? fmax(60,fmin(8192,number(cells[15],180))) : 180;
        }
    }
    char* json = NULL;
    if (result == UID_OK) result = uidDockWindowsWrite(windows, &json);
    return setArray(target, node->converted, "windows", json, result);
}

static int legacyDockSeed(const uid_dock_windows *windows, const int *sides)
{
    int first=-1;
    for (int i=0;i<windows->count;++i) {
        if (windows->items[i].state>=UID_DOCK_FLOATING) continue;
        if (sides[i]==XUI_DOCK_PANEL_SIDE_FILL) return i;
        if (first<0) first=i;
    }
    return first;
}

static int legacyDockGroupPane(const uid_dock_windows *windows, const int *panes, int index)
{
    const char *name=windows->items[index].pane;
    for (int i=0;name && i<index;++i)
        if (panes[i]>=0 && windows->items[i].pane && !_stricmp(name,windows->items[i].pane))
            return panes[i];
    return -1;
}

static int captureLegacyDockDefinitions(uid_document *target, uid_id id, const uid_dock_windows *windows,
                                        const int *sides, const int *floating)
{
    uid_dock_region regions[UID_DOCK_REGIONS];
    int result=uidDockRegionsGet(target,id,regions);
    xui_context ui=NULL;
    xui_widget dock=NULL;
    if (!result) result=xuiCreate(&ui);
    if (!result) result=xuiDockPanelCreate(ui,&dock,NULL);
    int panes[UID_MAX_DOCK_WINDOWS];
    for (int i=0;!result && i<windows->count;++i) {
        panes[i]=-1;
        result=xuiDockPanelAddWindow(dock,windows->items[i].title,NULL,NULL);
    }
    /* UIDesign splits the chosen region in file order, starting with the
       first visible Fill window. Later tabs only join an earlier named pane. */
    int seed=legacyDockSeed(windows,sides);
    if (!result && seed>=0)
        result=xuiDockPanelDockWindow(dock,seed,windows->items[seed].region,XUI_DOCK_PANEL_SIDE_FILL,0,&panes[seed]);
    for (int i=0;!result && i<windows->count;++i) {
        const uid_dock_window *item=&windows->items[i];
        if (i==seed || item->state>=UID_DOCK_FLOATING || sides[i]==XUI_DOCK_PANEL_SIDE_NONE) continue;
        int pane=legacyDockGroupPane(windows,panes,i);
        if (pane>=0) {
            result=xuiDockPanelDockWindowToPane(dock,i,pane);
            if (!result) panes[i]=pane;
        } else result=xuiDockPanelDockWindow(dock,i,item->region,sides[i],(float)item->ratio,&panes[i]);
    }
    if (!result && seed>=0) result=xuiDockPanelSetPaneActiveWindow(dock,panes[seed],seed);
    for (int i=0;!result && i<windows->count;++i)
        if (panes[i]>=0 && windows->items[i].active) result=xuiDockPanelSetPaneActiveWindow(dock,panes[i],i);
    for (int i=0;!result && i<windows->count;++i) {
        const uid_dock_window *item=&windows->items[i];
        if (panes[i]>=0 && item->state==UID_DOCK_AUTO_HIDE) {
            result=xuiDockPanelAutoHideWindow(dock,i);
            /* A document tab without a split has no edge to auto-hide to. */
            if (result==XUI_ERROR_INVALID_ARGUMENT) result=XUI_OK;
        }
        if (!result && floating[i]) {
            uid_dock_bounds bounds=uidDockFloatBounds(item);
            result=xuiDockPanelFloatWindow(dock,i,(xui_rect_t){bounds.x,bounds.y,bounds.width,bounds.height});
        }
        if (!result && item->state==UID_DOCK_HIDDEN) result=xuiDockPanelHideWindow(dock,i);
        if (!result) result=xuiDockPanelSetWindowFlags(dock,i,item->closable,!item->locked);
    }
    for (int i=0;!result && i<UID_DOCK_REGIONS;++i)
        if (regions[i].mode!=UID_DOCK_REGION_DEFAULT)
            result=xuiDockPanelSetRegionSize(dock,i,regions[i].mode,(float)regions[i].size);
    if (!result) result=uidDockCaptureLayout(target,id,dock,1);
    if (ui) xuiDestroy(ui);
    return result;
}

static int convertDockRegions(uid_document* target, const legacy_node* node)
{
    const char* cursor=property(node,"data.regions");
    if (!cursor) return UID_OK;
    uid_dock_region regions[UID_DOCK_REGIONS];
    for (int i=0; i<UID_DOCK_REGIONS; ++i) regions[i]=(uid_dock_region){UID_DOCK_REGION_DEFAULT,0};
    int escaped=beginRows(&cursor), fields;
    char row[UID_MAX_TEXT+1], *cells[3];
    while ((fields=nextRow(&cursor,escaped,row,cells,3))>0) {
        trimPlainFields(cells,fields,escaped);
        if (fields<3) continue;
        int region=dockRegion(cells[0],-1);
        if (region<0) continue;
        const char* mode=cells[1];
        int fixed=!_stricmp(mode,"pixel") || !_stricmp(mode,"pixels") || !_stricmp(mode,"px") ||
                  !_stricmp(mode,"fixed") || !strcmp(mode,"1");
        double size=fmin(fixed ? 8192 : 1,fmax(0,number(cells[2],0)));
        regions[region]=(uid_dock_region){fixed ? UID_DOCK_REGION_PIXEL : UID_DOCK_REGION_PORTION,size};
    }
    char* json=NULL;
    int result=fields<0 ? UID_LIMIT : uidDockRegionsWrite(regions,&json);
    return setArray(target,node->converted,"data.regions",json,result);
}

static int dockTextId(const char* token, int tooltip)
{
    int id;
    if (treeInteger(token,&id)) return id>=1 && id<=UID_DOCK_TEXT_COUNT ? id : 0;
    char key[32];
    size_t count=0;
    for (; *token && count+1<sizeof(key); ++token)
        if (*token!='_' && *token!='-' && *token!=' ') key[count++]=*token;
    if (*token) return 0;
    key[count]=0;
    static const char* const menus[]={"float","autohide","close","closeothers","closeall"};
    static const char* const tooltips[]={"close","autohide","options","moretabs","dock"};
    const char* const* names=tooltip ? tooltips : menus;
    for (int i=0; i<UID_DOCK_TEXT_COUNT; ++i)
        if (!_stricmp(key,names[i])) return i+1;
    if (!_stricmp(key,"pin")) return 2;
    if (tooltip && (!_stricmp(key,"option") || !_stricmp(key,"menu"))) return 3;
    if (!tooltip && !_stricmp(key,"others")) return 4;
    if (tooltip && !_stricmp(key,"overflow")) return 4;
    if ((!tooltip && !_stricmp(key,"all")) || (tooltip && !_stricmp(key,"restoredock"))) return 5;
    return 0;
}

static int convertDockText(uid_document* target, const legacy_node* node, int tooltip)
{
    const char* key=tooltip ? "data.tooltips" : "data.menuTitles";
    const char* cursor=property(node,key);
    if (!cursor) return UID_OK;
    int escaped=beginRows(&cursor), fields;
    char row[UID_MAX_TEXT+1], *cells[2];
    uid_dock_text text={0};
    while ((fields=nextRow(&cursor,escaped,row,cells,2))>0) {
        if (fields<2) continue;
        int id=dockTextId(cells[0],tooltip);
        if (id) memcpy(text.items[id-1],cells[1],strlen(cells[1])+1);
    }
    char* json=NULL;
    int result=fields<0 ? UID_LIMIT : uidDockTextWrite(&text,&json);
    return setArray(target,node->converted,key,json,result);
}

static int convertDockSnapshot(uid_document *target,const legacy_node *node)
{
    const char *parts[UID_MAX_PROPERTIES];
    size_t lengths[UID_MAX_PROPERTIES],size=0;
    int count=0;
    for (;count<UID_MAX_PROPERTIES;++count) {
        char key[40];
        snprintf(key,sizeof(key),"data.dockLayout.%d",count);
        const char *part=property(node,key);
        if (!part || !*part) break;
        size_t length=strlen(part);
        if (length>UID_MAX_DOCUMENT_BYTES-size) return UID_LIMIT;
        parts[count]=part;
        lengths[count]=length;
        size+=length;
    }
    if (!count) return UID_OK;
    char *json=malloc(size+1),*out=json;
    if (!json) return UID_ERROR;
    for (int i=0;i<count;++i) {
        memcpy(out,parts[i],lengths[i]);
        out+=lengths[i];
    }
    *out=0;
    int result=uidDockImportLayout(target,node->converted,json);
    free(json);
    return result;
}

static int convertDock(uid_document* target, const legacy_node* node)
{
    uid_dock_windows windows={0};
    int sides[UID_MAX_DOCK_WINDOWS], floating[UID_MAX_DOCK_WINDOWS];
    int result=convertDockWindows(target,node,&windows,sides,floating);
    const struct { const char* key; int region; } ratios[]={
        {"metrics.leftRatio",UID_DOCK_LEFT},{"metrics.rightRatio",UID_DOCK_RIGHT},{"metrics.bottomRatio",UID_DOCK_BOTTOM}
    };
    for (size_t i=0; result==UID_OK && i<sizeof(ratios)/sizeof(*ratios); ++i) {
        const char* ratio=property(node,ratios[i].key);
        if (ratio) {
            const char* key=uidDockRegionSizeProperty(ratios[i].region);
            uid_value current;
            result=uidGetProperty(target,node->converted,key,&current);
            if (result==UID_OK) result=uidSetProperty(target,node->converted,key,
                uidNumber(fmin(100,fmax(0,100*number(ratio,current.number/100)))));
        }
    }
#define METRIC(FIELD,KEY,LABEL,DEFAULT) if (result==UID_OK) result=convertScalarField(target,node,KEY,UID_NUMBER);
#define COLOR(FIELD,KEY,LABEL,STYLE,DEFAULT) if (result==UID_OK) result=convertScalarField(target,node,KEY,UID_COLOR);
    UID_DOCK_METRICS(METRIC)
    UID_DOCK_COLORS(COLOR)
#undef COLOR
#undef METRIC
    if (result==UID_OK) result=convertDockRegions(target,node);
    if (result==UID_OK) result=convertDockSnapshot(target,node);
    if (result==UID_OK && windows.count && !uidDockHasLayout(target,node->converted))
        result=captureLegacyDockDefinitions(target,node->converted,&windows,sides,floating);
    uidDockWindowsClear(&windows);
    if (result==UID_OK) result=convertDockText(target,node,0);
    if (result==UID_OK) result=convertDockText(target,node,1);
    return result;
}


static int splitMode(const char* value)
{
    static const char* fixed[] = {"fixed", "pixel", "px", "1"};
    static const char* grow[] = {"grow", "weight", "stretch", "0"};
    for (int i = 0; i < 4; ++i) {
        if (!_stricmp(value, fixed[i])) return UID_SPLIT_FIXED;
        if (!_stricmp(value, grow[i])) return UID_SPLIT_GROW;
    }
    return -1;
}

static int convertSplit(uid_document* target, legacy_node* node)
{
    const char* cursor = property(node, "data.panes");
    char row[UID_MAX_TEXT + 1], *cells[7];
    uid_split_panes panes = {0};
    int fields, escaped = beginRows(&cursor), result = UID_OK;
    while ((fields = nextRow(&cursor, escaped, row, cells, 7)) > 0) {
        if (!*cells[0]) continue;
        if (panes.count == UID_MAX_SPLIT_PANES) { result = UID_LIMIT; break; }
        double id = fields == 7 ? number(cells[6], 0) : 0;
        int stableId = id > 0 && id <= INT_MAX && floor(id) == id && uidSplitPaneIndex(&panes, (int)id) < 0 ? (int)id : 0;
        uid_split_pane* pane = &panes.items[panes.count++];
        *pane = (uid_split_pane){.id=stableId,.mode=fields>1 ? splitMode(cells[1]) : -1,
            .weight=fields>2 ? number(cells[2],1) : 1,.fixed=fields>3 ? number(cells[3],0) : 0,
            .minimum=fields>4 ? number(cells[4],0) : 0,.maximum=fields>5 ? number(cells[5],0) : 0,
            .title=_strdup(cells[0])};
        if (!pane->title) { result = UID_ERROR; break; }
        if (pane->weight <= 0) pane->weight = 1;
    }
    if (fields < 0) result = UID_LIMIT;
    if (result == UID_OK) {
        double declared = number(property(node, "data.paneCount"), panes.count ? panes.count : 2);
        int count = (int)fmin(UID_MAX_SPLIT_PANES, fmax(panes.count, fmax(1, declared)));
        for (int i = panes.count; i < count; ++i) {
            char title[24];
            snprintf(title, sizeof(title), "Pane %d", i + 1);
            panes.items[i] = (uid_split_pane){.mode=-1,.weight=1,.title=_strdup(title)};
            if (!panes.items[i].title) result = UID_ERROR;
        }
        panes.count = node->splitCount = count;
        for (int i = 0; i < count; ++i) {
            uid_split_pane* pane = &panes.items[i];
            if (!pane->id) {
                int id = i + 1;
                while (uidSplitPaneIndex(&panes, id) >= 0) ++id;
                pane->id = id;
            }
            node->splitIds[i] = pane->id;
            if (pane->mode < 0) {
                char key[40];
                snprintf(key, sizeof(key), "behavior.pane%dMode", i);
                pane->mode = number(property(node, key), 0) == 1 ? UID_SPLIT_FIXED : UID_SPLIT_GROW;
            }
        }
    }
    char* json = NULL;
    if (result == UID_OK) result = uidSplitPanesWrite(&panes, &json);
    uidSplitPanesClear(&panes);
    result = setArray(target, node->converted, "panes", json, result);
    if (result == UID_OK) result = uidSetProperty(target, node->converted, "sideBySide",
        uidBool(number(property(node, "behavior.orientation"), 1) != 0));
    static const char* metrics[] = {"metrics.dividerSize", "metrics.dividerVisualSize", "metrics.dividerHitSize"};
    static const char* colors[] = {"appearance.dividerColor", "appearance.hoverColor", "appearance.activeColor", "appearance.shadowColor"};
    for (int i = 0; result == UID_OK && i < 3; ++i) result = convertScalarField(target,node,metrics[i],UID_NUMBER);
    for (int i = 0; result == UID_OK && i < 4; ++i) result = convertScalarField(target,node,colors[i],UID_COLOR);
    return result;
}

static int convertScalarField(uid_document* target, const legacy_node* node, const char* key, int kind)
{
    const char* value = property(node, key);
    if (!value) return UID_OK;
    if (kind==UID_STRING) return uidSetProperty(target,node->converted,key,uidString(value));
    if (kind == UID_BOOL) {
        int state = boolean(value,-1);
        return state < 0 ? UID_INVALID : uidSetProperty(target,node->converted,key,uidBool(state));
    }
    if (kind == UID_COLOR) {
        uint32_t color;
        return parseColor(value,&color) ? uidSetProperty(target,node->converted,key,uidColor(color)) : UID_INVALID;
    }
    double parsed = number(value, NAN);
    return isfinite(parsed) ? uidSetProperty(target, node->converted, key, uidNumber(parsed)) : UID_INVALID;
}

static int convertStepRows(uid_document* target, const legacy_node* node)
{
    const char* cursor=property(node,"data.steps");
    if (!cursor) return UID_OK;
    uid_list_rows rows={0};
    int escaped=beginRows(&cursor), written, result=UID_OK;
    char line[UID_MAX_TEXT+1], *cells[1];
    while ((written=nextDelimitedRow(&cursor,escaped,escaped ? '|' : '\0',line,sizeof(line),cells,1))>0) {
        if (!*cells[0]) continue;
        if (rows.count>=UID_STEP_MAX_STEPS) { result=UID_LIMIT; break; }
        char* title=_strdup(cells[0]);
        if (!title) { result=UID_ERROR; break; }
        rows.items[rows.count]=(uid_list_row){rows.count+1,1,title,UID_LIST_INHERIT};
        ++rows.count;
    }
    if (written<0) result=UID_LIMIT;
    char* json=NULL;
    if (result==UID_OK) result=uidListRowsWrite(&rows,&json);
    uidListRowsClear(&rows);
    return setArray(target,node->converted,"data.steps",json,result);
}

static const char* canvasCell(char** cells, int count, int index)
{
    return index<count ? cells[index] : "";
}

static int canvasKind(const char* text)
{
    static const struct { const char* name; enum uid_canvas_kind kind; } aliases[]={
        {"surface",UID_CANVAS_IMAGE},{"rectStroke",UID_CANVAS_RECT},{"fillRect",UID_CANVAS_RECT_FILL},
        {"circleStroke",UID_CANVAS_CIRCLE},{"fillCircle",UID_CANVAS_CIRCLE_FILL},
        {"triangleStroke",UID_CANVAS_TRIANGLE},{"fillTriangle",UID_CANVAS_TRIANGLE_FILL}
    };
    for (int i=0;i<UID_CANVAS_KIND_COUNT;++i)
        if (!_stricmp(text,uidCanvasKindInfo(i)->key)) return i;
    for (size_t i=0;i<sizeof(aliases)/sizeof(*aliases);++i)
        if (!_stricmp(text,aliases[i].name)) return aliases[i].kind;
    return -1;
}

static int convertCanvasCommand(uid_canvas_command* command, char** cells, int count, int structured)
{
    int kind=canvasKind(cells[0]);
    if (kind<0) return UID_UNSUPPORTED;
    uidCanvasCommandInit(command,kind);
    const uid_canvas_kind_info* info=uidCanvasKindInfo(kind);
    int compact=1;
    const char* source=kind==UID_CANVAS_IMAGE ? canvasCell(cells,count,compact++) : "";
    for (int i=0;i<UID_CANVAS_COORD_COUNT;++i) {
        if (!(info->coordinates&(1u<<i))) continue;
        const char* cell=canvasCell(cells,count,structured ? i+2 : compact++);
        if (!*cell) continue;
        double value=number(cell,NAN);
        if (!isfinite(value)) return UID_INVALID;
        if (i==UID_CANVAS_WIDTH) command->has_width=1;
        command->coordinate[i]=value;
    }
    if (!structured && !command->has_width &&
        (kind==UID_CANVAS_RECT || kind==UID_CANVAS_CIRCLE || kind==UID_CANVAS_TRIANGLE)) {
        command->has_width=1;
        command->coordinate[UID_CANVAS_WIDTH]=1;
    }
    const char* payload=kind==UID_CANVAS_TEXT ? canvasCell(cells,count,structured ? 17 : compact++) : "";
    const char* color=canvasCell(cells,count,structured ? 18 : compact++);
    const char* flags=canvasCell(cells,count,structured ? 19 : compact);
    if (*color) {
        if (!parseColor(color,&command->color)) return UID_INVALID;
        command->has_color=1;
    }
    if (*flags && (kind==UID_CANVAS_IMAGE || kind==UID_CANVAS_TEXT)) {
        char* end=NULL;
        unsigned long long value=strtoull(flags,&end,0);
        if (end==flags || *end || value>UINT32_MAX) return UID_INVALID;
        command->flags=(uint32_t)value;
        command->has_flags=1;
    }
    if (*source && !(command->source=_strdup(source))) return UID_ERROR;
    if (*payload && !(command->text=_strdup(payload))) return UID_ERROR;
    return UID_OK;
}

static int convertCanvasRows(uid_document* target, const legacy_node* node)
{
    const char* cursor=property(node,"data.commands");
    if (!cursor) return UID_OK;
    int escaped=beginRows(&cursor), count, result=UID_OK;
    char row[UID_MAX_TEXT+1], *cells[20];
    uid_canvas_commands commands={0};
    while (*cursor && result==UID_OK) {
        count=nextRow(&cursor,escaped,row,cells,20);
        if (count<0 || commands.count==UID_CANVAS_MAX_COMMANDS) { result=UID_LIMIT; break; }
        int structured=escaped || count>=14 || (count>=3 && !*cells[1]);
        if (count==1 && !escaped) {
            char* state=NULL;
            count=0;
            for (char* token=strtok_s(row," \t",&state);token && count<20;token=strtok_s(NULL," \t",&state))
                cells[count++]=token;
        }
        if (count>0 && *cells[0])
            result=convertCanvasCommand(&commands.items[commands.count++],cells,count,structured);
    }
    char* json=NULL;
    if (result==UID_OK) result=uidCanvasCommandsWrite(&commands,&json);
    uidCanvasCommandsClear(&commands);
    return setArray(target,node->converted,"data.commands",json,result);
}

static int chartToken(const char* value, const char* const* labels, int count, int fallback)
{
    for (int i=0;i<count;++i)
        if (!_stricmp(value,labels[i])) return i;
    double parsed=number(value,fallback);
    return parsed>=0 && parsed<count && floor(parsed)==parsed ? (int)parsed : fallback;
}

static int chartColor(const char* value, uint32_t* color)
{
    if (!*value) return 0;
    if (*value=='#') return parseColor(value,color);
    size_t length=strlen(value);
    char hex[10]="#";
    if (length!=6 && length!=8) return 0;
    memcpy(hex+1,value,length);
    return parseColor(hex,color);
}

static void chartDash(uid_chart_series* series, char* cell)
{
    for (char* p=cell;*p;++p)
        if (*p==',' || *p==';' || *p=='/') *p=' ';
    while (*cell && series->dash_count<UID_CHART_DASH_LIMIT) {
        char* end;
        double segment=strtod(cell,&end);
        if (end==cell) break;
        if (segment>=1e-6 && segment<=1e6) series->dash[series->dash_count++]=segment;
        cell=end;
    }
}

static int legacyChartSeries(const char* cursor, uid_chart_data* data, char** ids)
{
    static const char* const types[]={"","line","bar","pie","scatter"};
    static const char* const symbols[]={"none","circle","rect","triangle","diamond"};
    int escaped=beginRows(&cursor), count;
    char row[UID_MAX_TEXT+1], *cells[15];
    while ((count=nextRow(&cursor,escaped,row,cells,15))>0) {
        if (count==1 && !*cells[0]) continue;
        int index=data->series_count;
        if (index==UID_CHART_SERIES_LIMIT) return UID_LIMIT;
        uid_chart_series* series=&data->series[data->series_count++];
        uidChartSeriesInit(series,index+1);
        char fallback[16];
        snprintf(fallback,sizeof(fallback),"s%d",index+1);
        ids[index]=_strdup(*cells[0] ? cells[0] : fallback);
        if (!ids[index]) return UID_ERROR;
        series->type=chartToken(canvasCell(cells,count,1),types,5,0);
        if (!_stricmp(canvasCell(cells,count,1),"point")) series->type=4;
        const char* name=canvasCell(cells,count,2);
        if (!(series->name=_strdup(*name ? name : ids[index]))) return UID_ERROR;
        series->visible=boolean(canvasCell(cells,count,3),1);
        series->has_color=chartColor(canvasCell(cells,count,4),&series->color);
        series->fill=boolean(canvasCell(cells,count,5),0);
        series->has_fill_color=chartColor(canvasCell(cells,count,6),&series->fill_color);
        series->smooth=boolean(canvasCell(cells,count,7),0);
        if (count>8) chartDash(series,cells[8]);
        const char* symbol=canvasCell(cells,count,9);
        series->symbol=chartToken(symbol,symbols,5,1);
        if (!series->symbol || !_stricmp(symbol,"hidden")) series->symbol=UID_CHART_SYMBOL_HIDDEN;
        if (!_stricmp(symbol,"rectangle") || !_stricmp(symbol,"square")) series->symbol=2;
        series->symbol_size=number(canvasCell(cells,count,10),5);
        series->radius_min=number(canvasCell(cells,count,11),0);
        series->radius_max=number(canvasCell(cells,count,12),0);
        series->has_value_min_color=chartColor(canvasCell(cells,count,13),&series->value_min_color);
        series->has_value_max_color=chartColor(canvasCell(cells,count,14),&series->value_max_color);
    }
    return count<0 ? UID_LIMIT : UID_OK;
}

static int legacyChartPoints(const char* cursor, uid_chart_data* data, char* const* ids)
{
    int escaped=beginRows(&cursor);
    char row[UID_MAX_TEXT+1], *cells[6];
    while (*cursor) {
        const char* end=strchr(cursor,'\n'), *pipe=strchr(cursor,'|');
        int structured=escaped || (pipe && (!end || pipe<end));
        int count=nextDelimitedRow(&cursor,escaped,structured ? '|' : ',',row,sizeof(row),cells,6);
        if (count<0) return UID_LIMIT;
        if (!count || (count==1 && !*cells[0])) continue;
        int series=0, x=0, y=1, val=2, color=4;
        const char* label=canvasCell(cells,count,3);
        double initial=0;
        if (structured && count>=4) {
            while (series<data->series_count && _stricmp(ids[series],cells[0])) ++series;
            if (series==data->series_count) continue;
            label=cells[1]; x=2; y=3; val=4; color=5;
        } else if (count>=2 && !isfinite(number(cells[0],NAN))) {
            label=cells[0];
            x=count==2 ? count : 1;
            y=count==2 ? 1 : 2;
            val=3;
            initial=data->point_count;
        } else if (structured) continue;
        if (!data->series_count) continue;
        if (data->point_count==UID_CHART_POINT_LIMIT) return UID_LIMIT;
        uid_chart_point* point=&data->points[data->point_count++];
        *point=(uid_chart_point){.series=data->series[series].id,
            .x=number(canvasCell(cells,count,x),initial),.y=number(canvasCell(cells,count,y),0)};
        const char* value=canvasCell(cells,count,val);
        point->has_value=*value!=0;
        point->value=number(value,point->y);
        point->has_color=chartColor(canvasCell(cells,count,color),&point->color);
        if (*label && !(point->label=_strdup(label))) return UID_ERROR;
    }
    return UID_OK;
}

static int convertChart(uid_document* target, const legacy_node* node)
{
    int result=UID_OK;
#define CONVERT(KEY,TYPE) if (!result) result=convertScalarField(target,node,KEY,TYPE);
#define NUM(FIELD,KEY,...) CONVERT(KEY,UID_NUMBER)
#define BOOL(FIELD,KEY,...) CONVERT(KEY,UID_BOOL)
#define COLOR(FIELD,KEY,...) CONVERT(KEY,UID_COLOR)
    UID_CHART_CHOICES(NUM) UID_CHART_INTS(NUM) UID_CHART_RANGES(NUM)
    UID_CHART_NUMBERS(NUM) UID_CHART_PADDING(NUM) UID_CHART_COLORS(COLOR) UID_CHART_BOOLS(BOOL)
#undef COLOR
#undef BOOL
#undef NUM
#undef CONVERT
    if (result) return result;
    const char* series=property(node,"data.seriesList"), *points=property(node,"data.series");
    if (!series && !points) return UID_OK;
    uid_chart_data data={0};
    char* ids[UID_CHART_SERIES_LIMIT]={0};
    if (series) result=legacyChartSeries(series,&data,ids);
    else {
        result=uidChartSeriesRead(UID_CHART_INITIAL_SERIES,&data);
        if (!result && !(ids[0]=_strdup("s1"))) result=UID_ERROR;
    }
    if (!result && points) result=legacyChartPoints(points,&data,ids);
    if (!result && series) {
        char* json=NULL;
        result=uidChartSeriesWrite(&data,&json);
        result=setArray(target,node->converted,"data.seriesList",json,result);
    }
    if (!result && points) {
        char* json=NULL;
        result=uidChartPointsWrite(&data,&json);
        result=setArray(target,node->converted,"data.series",json,result);
    }
    for (int i=0;i<UID_CHART_SERIES_LIMIT;++i) free(ids[i]);
    uidChartDataClear(&data);
    return result;
}

static int barItemType(int kind, const char* value)
{
    if (kind==UID_BAR_TOOLBAR) {
        if (!_stricmp(value,"button")) return 0;
        if (!_stricmp(value,"toggle") || !_stricmp(value,"radio")) return 1;
        if (!_stricmp(value,"separator") || !strcmp(value,"-")) return 2;
    } else {
        if (!_stricmp(value,"text")) return 0;
        if (!_stricmp(value,"progress")) return 1;
        if (!_stricmp(value,"spacer")) return 2;
    }
    return -1;
}

static int barSection(const char* value)
{
    if (!_stricmp(value,"left")) return 0;
    if (!_stricmp(value,"center")) return 1;
    if (!_stricmp(value,"right")) return 2;
    return -1;
}

static int barInteger(const char* value, int fallback)
{
    double parsed=number(value,fallback);
    return parsed>=INT_MIN && parsed<=INT_MAX && floor(parsed)==parsed ? (int)parsed : fallback;
}

static int legacyToolbarItem(uid_bar_item* item, char** cells, int count, int value)
{
    int separator=!strcmp(cells[0],"-") || !_stricmp(cells[0],"separator");
    int type=barItemType(UID_BAR_TOOLBAR,canvasCell(cells,count,1));
    uidBarItemInit(item,UID_BAR_TOOLBAR,type>=0 ? type : separator ? 2 : 0,value);
    if (!separator && *cells[0] && !(item->text=_strdup(cells[0]))) return UID_ERROR;
    const char* second=canvasCell(cells,count,1);
    item->enabled=boolean(canvasCell(cells,count,2),type<0 ? boolean(second,item->enabled) : item->enabled);
    item->flag=boolean(canvasCell(cells,count,3),0);
    const char* tip=count>4 ? cells[4] : item->text;
    item->group=barInteger(canvasCell(cells,count,5),0);
    if (item->group<0) item->group=0;
    item->value=barInteger(canvasCell(cells,count,6),value);
    if (type<0) {
        for (int i=1;i<count && i<4;++i) {
            int alternative=barItemType(UID_BAR_TOOLBAR,cells[i]);
            if (alternative>=0) item->type=alternative;
            else if (!_stricmp(cells[i],"checked")) item->flag=1;
            else if (!_stricmp(cells[i],"disabled")) item->enabled=0;
            else if (!_stricmp(cells[i],"enabled")) item->enabled=1;
            else if (*cells[i] && boolean(cells[i],-1)<0 && count<=4) tip=cells[i];
        }
    }
    if (tip && *tip && !(item->tooltip=_strdup(tip))) return UID_ERROR;
    const char* icon=canvasCell(cells,count,7);
    if (*icon && !(item->icon=_strdup(icon))) return UID_ERROR;
    item->x=number(canvasCell(cells,count,8),0);
    item->y=number(canvasCell(cells,count,9),0);
    item->w=number(canvasCell(cells,count,10),0);
    item->h=number(canvasCell(cells,count,11),0);
    return UID_OK;
}

static int legacyStatusItem(uid_bar_item* item, char** cells, int count, int value)
{
    int implicit=barItemType(UID_BAR_STATUS,cells[0]);
    int explicitType=barItemType(UID_BAR_STATUS,canvasCell(cells,count,1));
    uidBarItemInit(item,UID_BAR_STATUS,explicitType>=0 ? explicitType : implicit>=0 ? implicit : 0,value);
    if (*cells[0] && !(item->type==2 && implicit>=0) && !(item->text=_strdup(cells[0]))) return UID_ERROR;
    for (int i=1;i<count;++i) {
        const char* cell=cells[i];
        int section=barSection(cell);
        if (section>=0) item->section=section;
        else if (i==3) item->enabled=boolean(cell,item->enabled);
        else if (i==4) item->flag=boolean(cell,item->flag);
        else if (i==5) item->width=number(cell,item->width);
        else if (i==6) item->flex=number(cell,item->flex);
        else if (i==7) item->minimum=number(cell,item->minimum);
        else if (i==8) item->maximum=number(cell,item->maximum);
        else if (i==9) item->progress=number(cell,item->progress);
        else if (i==10) item->value=barInteger(cell,item->value);
        if (!_stricmp(cell,"clickable")) item->flag=1;
        if (!_stricmp(cell,"disabled")) item->enabled=0;
        if (!_stricmp(cell,"enabled")) item->enabled=1;
    }
    return UID_OK;
}

static int convertBar(uid_document* target, const legacy_node* node, int kind)
{
    int result=UID_OK;
#define NUMBER(FIELD,KEY,...) if (!result) result=convertScalarField(target,node,KEY,UID_NUMBER);
#define COLOR(FIELD,KEY,...) if (!result) result=convertScalarField(target,node,KEY,UID_COLOR);
    if (kind==UID_BAR_TOOLBAR) {
        UID_TOOLBAR_METRICS(NUMBER) UID_TOOLBAR_COLORS(COLOR)
        NUMBER(orientation,"behavior.orientation")
        if (!result) result=convertScalarField(target,node,"behavior.overflow",UID_BOOL);
    } else {
        UID_STATUSBAR_METRICS(NUMBER) UID_STATUSBAR_COLORS(COLOR)
    }
    NUMBER(hover,"data.hoverIndex")
#undef COLOR
#undef NUMBER
    const char* cursor=property(node,"data.items");
    if (result || !cursor) return result;
    int escaped=beginRows(&cursor), count=0;
    char row[UID_MAX_TEXT+1], *cells[12];
    uid_bar_items items={0};
    while (!result && (count=nextRow(&cursor,escaped,row,cells,12))>0) {
        if (count==1 && !*cells[0]) continue;
        if (items.count==uidBarLimit(kind)) { result=UID_LIMIT; break; }
        uid_bar_item* item=&items.items[items.count++];
        result=kind==UID_BAR_TOOLBAR ? legacyToolbarItem(item,cells,count,items.count) :
                                      legacyStatusItem(item,cells,count,items.count);
    }
    if (!result && count<0) result=UID_LIMIT;
    char* json=NULL;
    if (!result) result=uidBarItemsWrite(&items,kind,&json);
    uidBarItemsClear(&items);
    return setArray(target,node->converted,"data.items",json,result);
}

static int menuToken(const char* text)
{
    if (!_stricmp(text,"button")) return XUI_MENU_ITEM_NORMAL;
    if (!strcmp(text,"-")) return XUI_MENU_ITEM_SEPARATOR;
    if (!_stricmp(text,"checkbox")) return XUI_MENU_ITEM_CHECK;
    const char* const names[]={"normal","separator","check","radio","submenu"};
    for (int i=0;i<5;++i) if (!_stricmp(text,names[i])) return i;
    return -1;
}

static int readLegacyMenuItem(uid_menu_item* item, char** cells, int count, int title, int value)
{
    item->value=value;
    item->enabled=1;
    const char* label=cells[0];
    if (!title && menuToken(label)==XUI_MENU_ITEM_SEPARATOR) {
        item->type=XUI_MENU_ITEM_SEPARATOR;
        item->enabled=0;
    } else if (*label && !(item->text=_strdup(label))) return UID_ERROR;
    if (title) {
        item->mnemonic=(unsigned char)label[*label=='&' && label[1] ? 1 : 0];
        for (int i=1;i<count;++i) {
            const char* cell=cells[i];
            int enabled=boolean(cell,-1);
            if (i==1 && enabled>=0) item->enabled=enabled;
            else if (i==2 && *cell) item->mnemonic=(unsigned char)*cell;
            else if (i==3) item->value=barInteger(cell,item->value);
            else if (!_stricmp(cell,"enabled")) item->enabled=1;
            else if (!_stricmp(cell,"disabled")) item->enabled=0;
            else if (*cell && !cell[1]) item->mnemonic=(unsigned char)*cell;
            else item->value=barInteger(cell,item->value);
        }
        return UID_OK;
    }
    const char* shortcut=NULL;
    int* flags[]={&item->enabled,&item->checked,&item->preferred,&item->danger};
    for (int i=1;i<count;++i) {
        const char* cell=cells[i];
        int type=i==1 ? menuToken(cell) : -1;
        int flag=boolean(cell,-1);
        if (type>=0) {
            item->type=type;
            if (type==XUI_MENU_ITEM_SEPARATOR) item->enabled=0;
        } else if (i==1 && flag>=0) item->enabled=flag;
        else if (i>=2 && i<=5 && flag>=0) *flags[i-2]=flag;
        else if (i==6) shortcut=cell;
        else if (i==7) item->value=barInteger(cell,item->value);
        else if (i==8) item->icon=barInteger(cell,item->icon);
        else if (!*cell) continue;
        else if ((type=menuToken(cell))>0) {
            item->type=type;
            if (type==XUI_MENU_ITEM_SEPARATOR) item->enabled=0;
        } else if (!_stricmp(cell,"enabled")) item->enabled=1;
        else if (!_stricmp(cell,"disabled")) item->enabled=0;
        else if (!_stricmp(cell,"checked")) item->checked=1;
        else if (!_stricmp(cell,"default")) item->preferred=1;
        else if (!_stricmp(cell,"danger")) item->danger=1;
        else if (!shortcut) shortcut=cell;
        else item->value=barInteger(cell,item->value);
    }
    if (shortcut && *shortcut && !(item->shortcut=_strdup(shortcut))) return UID_ERROR;
    return UID_OK;
}

static int matchesLegacyMenu(const uid_menu_item* item, int index, const char* path, const char* selector)
{
    if (!*selector) return 0;
    if ((item->text && !_stricmp(item->text,selector)) || (path && !_stricmp(path,selector))) return 1;
    double value=number(selector,NAN);
    return value==index || value==index+1 || value==item->value;
}

static int readLegacyMenuRows(const legacy_node* node, int kind, uid_menu_data* data, int parent, int part,
                              const uid_menu_item* title, int titleIndex, int parentIndex,
                              char* path, char* row, int depth)
{
    if (depth>=UID_MENU_DEPTH) return UID_LIMIT;
    int bar=kind==UID_MENU_BAR;
    const char* fallback=part==UID_MENU_ITEMS ?
        (bar ? "File|true|F|1\nEdit|true|E|2\nView|true|V|3" :
            "New|normal|true|false|false|false|Ctrl+N|1|0\nOpen|normal|true|false|false|false|Ctrl+O|2|0\n"
            "-|separator|false|false|false|false||0|0\nShow Grid|check|true|true|false|false||3|0\n"
            "Danger Action|normal|true|false|false|true||4|0\nMore|submenu|true|false|false|false||5|0") :
        part==UID_MENU_MENUS ?
            "File|New|normal|true|false|true|false|Ctrl+N|101|0\nFile|Open|normal|true|false|false|false|Ctrl+O|102|0\n"
            "File|Recent|submenu|true|false|false|false||103|0\nFile|-|separator|false|false|false|false||0|0\n"
            "File|Exit|normal|true|false|false|false||199|0\nEdit|Undo|normal|true|false|false|false|Ctrl+Z|201|0\n"
            "Edit|Redo|normal|true|false|false|false|Ctrl+Y|202|0\nEdit|-|separator|false|false|false|false||0|0\n"
            "Edit|Find|normal|true|false|false|false|Ctrl+F|203|0\nView|Show Grid|check|true|true|false|false||301|0" :
        bar ? "File|Recent|Project Alpha|normal|true|false|false|false|Ctrl+1|1101|0\n"
              "File|Recent|Project Beta|normal|true|false|false|false|Ctrl+2|1102|0" :
              "More|Recent Project|normal|true|false|false|false|Ctrl+R|51|0\nMore|Settings|normal|true|false|false|false||52|0";
    const char* cursor=property(node,uidMenuKeys[part]);
    if (!cursor) cursor=fallback;
    int escaped=beginRows(&cursor), cellsCount, rowIndex=0;
    int limit=bar && part==UID_MENU_ITEMS ? XUI_MENUBAR_ITEM_CAPACITY : XUI_MENU_ITEM_CAPACITY;
    int offset=part==UID_MENU_ITEMS ? 0 : bar && part==UID_MENU_SUBMENUS ? 2 : 1;
    const uid_menu_item* owner=parent ? &data->items[uidMenuFind(data,parent)] : NULL;
    char* cells[11];
    while ((cellsCount=nextRow(&cursor,escaped,row,cells,11))>0) {
        if (cellsCount<=offset || (cellsCount==1 && !*cells[0])) continue;
        if (part!=UID_MENU_ITEMS && bar && !matchesLegacyMenu(title,titleIndex,NULL,cells[0])) continue;
        if (part==UID_MENU_SUBMENUS && !matchesLegacyMenu(owner,parentIndex,path,cells[offset-1])) continue;
        if (rowIndex==limit || data->count==UID_MENU_LIMIT) return UID_LIMIT;
        uid_menu_item* item=&data->items[data->count++];
        *item=(uid_menu_item){.id=data->count,.parent=parent,.part=part};
        int isTitle=bar && !parent;
        int result=readLegacyMenuItem(item,cells+offset,cellsCount-offset,isTitle,rowIndex+1);
        if (result) return result;
        if (isTitle || item->type==XUI_MENU_ITEM_SUBMENU) {
            size_t length=strlen(path);
            if (!isTitle) {
                char label[32];
                snprintf(label,sizeof(label),"%d",rowIndex+1);
                size_t capacity=UID_MAX_TEXT+1-length;
                int added=snprintf(path+length,capacity,"%s%s",length ? "/" : "",
                    item->text && *item->text ? item->text : label);
                if (added<0 || (size_t)added>=capacity) return UID_LIMIT;
            }
            result=readLegacyMenuRows(node,kind,data,item->id,isTitle ? UID_MENU_MENUS : UID_MENU_SUBMENUS,
                isTitle ? item : title,isTitle ? rowIndex : titleIndex,rowIndex,path,row,depth+1);
            path[length]=0;
            if (result) return result;
        }
        ++rowIndex;
    }
    return cellsCount<0 ? UID_LIMIT : UID_OK;
}

static int convertMenu(uid_document* target, const legacy_node* node, int kind)
{
    int result=UID_OK;
#define FIELD(KEY,TYPE) if (!result) result=convertScalarField(target,node,KEY,TYPE);
#define NUMBER(FIELD_NAME,KEY,LABEL,STYLE,DEFAULT,MIN) FIELD(KEY,UID_NUMBER)
#define COLOR(FIELD_NAME,KEY,LABEL,STYLE,DEFAULT) FIELD(KEY,UID_COLOR)
    FIELD("data.hoverIndex",UID_NUMBER)
    if (kind==UID_MENU_BAR) {
        FIELD("data.openIndex",UID_NUMBER)
        UID_MENUBAR_METRICS(NUMBER) UID_MENUBAR_COLORS(COLOR)
    } else {
        FIELD("behavior.previewOpen",UID_BOOL)
        UID_MENU_METRICS(NUMBER) UID_MENU_COLORS(COLOR)
    }
#undef COLOR
#undef NUMBER
#undef FIELD
    if (result || (!property(node,"data.items") && !property(node,"data.menus") && !property(node,"data.submenus")))
        return result;
    uid_menu_data data={0};
    char path[UID_MAX_TEXT+1]="", row[UID_MAX_TEXT+1];
    result=readLegacyMenuRows(node,kind,&data,0,UID_MENU_ITEMS,NULL,-1,-1,path,row,0);
    if (!result) result=uidMenuDataSet(target,node->converted,kind,&data);
    uidMenuDataClear(&data);
    return result;
}

static int convertPopup(uid_document* target, const legacy_node* node)
{
    int result=UID_OK;
#define FIELD(KEY,TYPE) if (!result) result=convertScalarField(target,node,KEY,TYPE);
#define NUMBER(FIELD_NAME,KEY,LABEL,GROUP,DEFAULT,MIN,MAX) FIELD(KEY,UID_NUMBER)
#define CHOICE(FIELD_NAME,KEY,LABEL,DEFAULT,LIST) FIELD(KEY,UID_NUMBER)
#define BOOL(FIELD_NAME,KEY,LABEL,DEFAULT) FIELD(KEY,UID_BOOL)
#define COLOR(FIELD_NAME,KEY,LABEL,STYLE,DEFAULT) FIELD(KEY,UID_COLOR)
    FIELD("behavior.open",UID_BOOL)
    UID_POPUP_FLAGS(BOOL)
    UID_POPUP_CHOICES(CHOICE)
    UID_POPUP_METRICS(NUMBER)
    UID_POPUP_SCROLL(NUMBER)
    UID_POPUP_PANEL_COLORS(COLOR)
    UID_POPUP_SCROLL_COLORS(COLOR)
#undef COLOR
#undef BOOL
#undef CHOICE
#undef NUMBER
#undef FIELD
    const char* cursor=property(node,"data.content");
    if (result || !cursor) return result;
    uid_popup_labels labels={0};
    int escaped=beginRows(&cursor), count=0;
    char row[UID_MAX_TEXT+1], *cells[7];
    double y=10;
    while (!result && (count=nextRow(&cursor,escaped,row,cells,7))>0) {
        if (!*cells[0]) continue;
        if (labels.count==UID_POPUP_LABEL_LIMIT) { result=UID_LIMIT; break; }
        uid_popup_label* label=&labels.items[labels.count++];
        *label=(uid_popup_label){.text=_strdup(cells[0]),.x=number(canvasCell(cells,count,1),12),
            .y=number(canvasCell(cells,count,2),y),.width=number(canvasCell(cells,count,3),220),
            .height=number(canvasCell(cells,count,4),26),.color=UID_POPUP_DEFAULT_COLOR};
        if (!label->text) { result=UID_ERROR; break; }
        (void)chartColor(canvasCell(cells,count,5),&label->color);
        const char* align=canvasCell(cells,count,6);
        if (!_stricmp(align,"center") || !strcmp(align,"1")) label->align=1;
        else if (!_stricmp(align,"right") || !strcmp(align,"2")) label->align=2;
        y=label->y+label->height+8;
    }
    if (!result && count<0) result=UID_LIMIT;
    if (!result && !labels.count) {
        labels.items[labels.count++]=(uid_popup_label){.text=_strdup("Popup"),.x=12,.y=10,.width=220,.height=24,
            .color=UID_POPUP_DEFAULT_COLOR};
        if (!labels.items[0].text) result=UID_ERROR;
    }
    char* json=NULL;
    if (!result) result=uidPopupLabelsWrite(&labels,&json);
    uidPopupLabelsClear(&labels);
    return setArray(target,node->converted,"data.content",json,result);
}

static int convertToast(uid_document* target, const legacy_node* node)
{
    int result=UID_OK;
#define VALUE(KEY,KIND) if (!result) result=convertScalarField(target,node,KEY,KIND);
#define NUM(FIELD,KEY,LABEL,GROUP,DEFAULT,MIN,MAX) VALUE(KEY,UID_NUMBER)
#define CHOICE(FIELD,KEY,LABEL,DEFAULT,LIST) VALUE(KEY,UID_NUMBER)
#define COLOR(FIELD,KEY,LABEL,DEFAULT) VALUE(KEY,UID_COLOR)
    VALUE("text.title",UID_STRING)
    VALUE("text.message",UID_STRING)
    VALUE("behavior.open",UID_BOOL)
    VALUE("behavior.duration",UID_NUMBER)
    VALUE("metrics.maxVisible",UID_NUMBER)
    UID_TOAST_CHOICES(CHOICE)
    UID_TOAST_METRICS(NUM)
    UID_TOAST_COLORS(COLOR)
#undef COLOR
#undef CHOICE
#undef NUM
#undef VALUE
    const char* cursor=property(node,"data.toasts");
    if (result || !cursor) return result;
    uid_toast_queue queue={0};
    int escaped=beginRows(&cursor), count=0;
    char line[UID_MAX_TEXT+1], *cells[6];
    const char* const types[]={"info","success","warning","error"};
    while ((count=nextRow(&cursor,escaped,line,cells,6))>0) {
        if (count==1 && !*cells[0]) continue;
        if (queue.count==UID_TOAST_QUEUE_LIMIT) { result=UID_LIMIT; break; }
        int type=barInteger(cells[0],-1);
        for (int i=0;i<4;++i)
            if (!_stricmp(cells[0],types[i])) type=i;
        if (!_stricmp(cells[0],"warn")) type=2;
        if (!_stricmp(cells[0],"err")) type=3;
        const char *title=canvasCell(cells,count,1), *message=canvasCell(cells,count,2);
        uid_toast_row* row=&queue.rows[queue.count++];
        *row=(uid_toast_row){.type=type>=0 && type<=3 ? type : -1,
            .title=*title ? _strdup(title) : NULL,.message=*message ? _strdup(message) : NULL,
            .duration=fmin(86400,fmax(-1,number(canvasCell(cells,count,3),-1))),
            .clickable=boolean(canvasCell(cells,count,4),1),
            .progress=fmin(1,fmax(0,number(canvasCell(cells,count,5),0)))};
        if ((*title && !row->title) || (*message && !row->message)) { result=UID_ERROR; break; }
    }
    if (!result && count<0) result=UID_LIMIT;
    char* json=NULL;
    if (!result) result=uidToastQueueWrite(&queue,&json);
    uidToastQueueClear(&queue);
    return setArray(target,node->converted,"data.toasts",json,result);
}

static int convertInputMenuTitles(uid_document *target,const legacy_node *node)
{
    const char *cursor=property(node,"data.menuTitles");
    if (!cursor) return UID_OK;
    if (*cursor=='[') return uidSetProperty(target,node->converted,"data.menuTitles",uidArray(cursor));
    uid_input_titles titles={0};
    int escaped=beginRows(&cursor),count,result=UID_OK;
    char line[UID_MAX_TEXT+1],*cells[2];
    while ((count=nextRow(&cursor,escaped,line,cells,2))>0) {
        if (count<2) continue;
        int command=uidInputMenuCommand(cells[0]);
        if (command<0) {
            if (!_stricmp(cells[0],"del")) command=XUI_INPUT_MENU_DELETE;
            else if (!_stricmp(cells[0],"select_all") || !_stricmp(cells[0],"select-all") || !_stricmp(cells[0],"all"))
                command=XUI_INPUT_MENU_SELECT_ALL;
            else command=barInteger(cells[0],-1);
        }
        if (command<0 || command>=XUI_INPUT_MENU_COUNT) continue;
        char *title=*cells[1] ? _strdup(cells[1]) : NULL;
        if (*cells[1] && !title) { result=UID_ERROR; break; }
        free(titles.text[command]);
        titles.text[command]=title;
    }
    if (!result && count<0) result=UID_LIMIT;
    char *json=NULL;
    if (!result) result=uidInputTitlesWrite(&titles,&json);
    uidInputTitlesClear(&titles);
    return setArray(target,node->converted,"data.menuTitles",json,result);
}

static int convertTags(uid_document *target,const legacy_node *node)
{
    const char *cursor=property(node,"data.tags");
    if (!cursor) return UID_OK;
    uid_tag_items items={0};
    int escaped=beginRows(&cursor),count,result=UID_OK;
    char line[UID_MAX_TEXT+1],*cells[1];
    while ((count=nextDelimitedRow(&cursor,escaped,0,line,sizeof(line),cells,1))>0) {
        if (!*line) continue;
        if (items.count==XUI_TAG_INPUT_TAG_CAPACITY) { result=UID_LIMIT; break; }
        char *tag=_strdup(line);
        if (!tag) { result=UID_ERROR; break; }
        items.items[items.count++]=tag;
    }
    if (!result && count<0) result=UID_LIMIT;
    char *json=NULL;
    if (!result) result=uidTagItemsWrite(&items,&json);
    uidTagItemsClear(&items);
    return setArray(target,node->converted,"data.tags",json,result);
}

static int convertDatePicker(uid_document *target,const legacy_node *node)
{
    int result=UID_OK;
#define VALUE(KEY,KIND) if (!result) result=convertScalarField(target,node,KEY,KIND);
#define COLOR(KEY,LABEL,STYLE,INITIAL) VALUE(KEY,UID_COLOR)
    VALUE("behavior.mode",UID_NUMBER) VALUE("value.hasValue",UID_BOOL)
    VALUE("value.value",UID_STRING) VALUE("value.rangeStart",UID_STRING) VALUE("value.rangeEnd",UID_STRING)
    VALUE("value.defaultRangeSpan",UID_STRING)
    VALUE("limits.hasMin",UID_BOOL) VALUE("limits.min",UID_STRING)
    VALUE("limits.hasMax",UID_BOOL) VALUE("limits.max",UID_STRING)
    VALUE("fontSize",UID_NUMBER) VALUE("behavior.nullable",UID_BOOL) VALUE("behavior.showSecond",UID_BOOL)
    VALUE("behavior.firstDayOfWeek",UID_NUMBER) VALUE("behavior.open",UID_BOOL)
    VALUE("text.format",UID_STRING) VALUE("text.rangeSeparator",UID_STRING)
    VALUE("behavior.popupPlacement",UID_NUMBER) VALUE("metrics.popupWidth",UID_NUMBER)
    VALUE("metrics.popupHeight",UID_NUMBER) VALUE("metrics.borderWidth",UID_NUMBER)
    UID_PICKER_COLORS(COLOR,"datepicker") UID_PICKER_BORDER(COLOR,"datepicker")
    UID_PICKER_ARROWS(COLOR,"datepicker",0x3C5268FFu,0x96A2AEFFu)
    UID_PICKER_POPUP_COLORS(COLOR,"datepicker") UID_DATE_POPUP_STATUS(COLOR) UID_PICKER_SEPARATOR(COLOR,"datepicker")
#undef COLOR
#undef VALUE
    int mode=(int)number(property(node,"behavior.mode"),0);
    if (!result && (mode==XUI_DATE_PICKER_MODE_DATETIME || mode==XUI_DATE_PICKER_MODE_DATETIME_RANGE)) {
        /* Legacy clock-only datetime fields used the import day's date. Store
           that date explicitly so regeneration stays stable on future days. */
        const char *const keys[]={"value.value","value.rangeStart","value.rangeEnd","limits.min","limits.max"};
        for (size_t i=0;!result && i<sizeof(keys)/sizeof(*keys);++i) {
            const char *text=property(node,keys[i]);
            int64_t time;
            if (!text || !uidTableEditorParseDate(text,XUI_DATE_PICKER_MODE_TIME,&time)) continue;
            char full[48];
            uidTableEditorFormatDate(xrtDatePart(xrtNow())+time,mode,full,sizeof(full));
            result=uidSetProperty(target,node->converted,keys[i],uidString(full));
        }
    }
    return result;
}

static char *trimLegacyField(char *value)
{
    while (isspace((unsigned char)*value)) ++value;
    char *end=value+strlen(value);
    while (end>value && isspace((unsigned char)end[-1])) --end;
    *end=0;
    return value;
}

static int convertRadioOptions(uid_document *target,const legacy_node *node)
{
    const char *cursor=property(node,"data.options");
    int selected=barInteger(property(node,"data.selected"),0),checked=-1,result=UID_OK;
    uid_list_rows rows={0};
    if (!cursor) result=uidListRowsRead(UID_RADIO_OPTIONS,&rows);
    else {
        char line[UID_MAX_TEXT+1],*cells[3];
        int escaped=beginRows(&cursor),count;
        while ((count=nextRow(&cursor,escaped,line,cells,3))>0) {
            if (!escaped) for (int i=0;i<count;++i) cells[i]=trimLegacyField(cells[i]);
            if (!*cells[0]) continue;
            if (rows.count==UID_RADIO_OPTIONS_LIMIT) { result=UID_LIMIT; break; }
            char *text=_strdup(cells[0]);
            if (!text) { result=UID_ERROR; break; }
            int enabled=count<2 || boolean(cells[1],1);
            if (checked<0 && count>2 && boolean(cells[2],0)) checked=rows.count;
            rows.items[rows.count]=(uid_list_row){.id=rows.count+1,.enabled=enabled,.text=text,.selection=UID_LIST_INHERIT};
            ++rows.count;
        }
        if (!result && count<0) result=UID_LIMIT;
    }
    if (checked>=0 && !property(node,"data.selected")) selected=checked;
    if (selected<0 || selected>=UID_MAX_NODES) selected=-1;
    char *json=NULL;
    if (!result) result=uidListRowsWrite(&rows,&json);
    uidListRowsClear(&rows);
    if (!result) {
        const uid_change changes[]={{node->converted,"data.options",uidArray(json)},
                                    {node->converted,"data.selected",uidNumber(selected)}};
        result=uidSetProperties(target,changes,2);
    }
    uidFree(json);
    return result;
}

static int convertSelection(uid_document *target,const legacy_node *node,int kind)
{
    int result=UID_OK;
#define VALUE(KEY,KIND) if (!result) result=convertScalarField(target,node,KEY,KIND);
#define COLOR(KEY,LABEL,INITIAL) VALUE(KEY,UID_COLOR)
#define NUMBER(KEY,LABEL,INITIAL) VALUE(KEY,UID_NUMBER)
    if (kind!=UID_SELECTION_GROUP) {
        VALUE("checked",UID_BOOL)
    }
    if (kind==UID_SELECTION_CARD) {
        UID_CARD_MINIMUM(NUMBER) UID_CARD_PADDING(NUMBER) UID_CARD_METRICS(NUMBER)
        UID_CARD_COLORS(COLOR) UID_CARD_STATE_COLORS(COLOR)
        return result;
    }
    VALUE("behavior.useBuiltinAtlas",UID_BOOL) VALUE("data.indicatorSource",UID_STRING)
    VALUE("fontSize",UID_NUMBER)
    UID_INDICATOR_RECTS(NUMBER) UID_SELECTION_TEXT_COLORS(COLOR)
    if (kind==UID_SELECTION_TOGGLE) {
        VALUE("text.uncheckedText",UID_STRING) VALUE("text.checkedText",UID_STRING)
        UID_TOGGLE_COLORS(COLOR) UID_TOGGLE_INNER(COLOR) UID_TOGGLE_METRICS(NUMBER)
    } else {
        VALUE("text.flags",UID_NUMBER) VALUE("metrics.indicatorSize",UID_NUMBER) VALUE("metrics.gap",UID_NUMBER)
        UID_RADIO_COLORS(COLOR)
        if (kind==UID_SELECTION_GROUP) {
            VALUE("behavior.orientation",UID_NUMBER) VALUE("metrics.indicatorTextGap",UID_NUMBER)
            if (!result) result=convertRadioOptions(target,node);
        }
    }
#undef NUMBER
#undef COLOR
#undef VALUE
    if (kind==UID_SELECTION_RADIO || kind==UID_SELECTION_TOGGLE || kind==UID_SELECTION_CHECKBOX) {
        const char *label=text(field(node->source,"text"));
        if (!result && label) result=uidSetProperty(target,node->converted,"text",uidString(label));
    }
    return result;
}

static int convertCombo(uid_document *target,const legacy_node *node)
{
    /* Standalone UIDesign assigns the default options their zero-based row indices. */
    static const char defaults[]=
        "[{\"text\":\"Item 1\",\"value\":0},{\"text\":\"Item 2\",\"value\":1},{\"text\":\"Item 3\",\"value\":2}]";
    uid_combo_items items={0};
    const char *encoded=property(node,"data.items");
    const char *cursor=encoded;
    int selected=barInteger(property(node,"data.selected"),0);
    int value=barInteger(property(node,"data.selectedValue"),0);
    int result=UID_OK, preferred=-1;
    if (cursor) {
        char line[UID_MAX_TEXT+1],*cells[6];
        int escaped=beginRows(&cursor), count=0;
        while ((count=nextRow(&cursor,escaped,line,cells,6))>0) {
            trimPlainFields(cells,count,escaped);
            if (!*cells[0]) continue;
            if (items.count==XUI_COMBOBOX_ITEM_CAPACITY) { result=UID_LIMIT; break; }
            int separator=!strcmp(cells[0],"-") || !_stricmp(cells[0],"separator") ||
                (count>5 && boolean(cells[5],0));
            int enabled=!separator && (count<2 || boolean(cells[1],1));
            char *text=_strdup(separator ? "-" : cells[0]);
            if (!text) { result=UID_ERROR; break; }
            int index=items.count;
            xui_combobox_item_t item={.sText=text,.iValue=count>3 ? barInteger(cells[3],index) : index,
                .iIcon=count>4 ? barInteger(cells[4],0) : 0,.bEnabled=enabled,.bSeparator=separator};
            items.items[items.count++]=item;
            if (preferred<0 && enabled && count>2 &&
                (!_stricmp(cells[2],"selected") || !_stricmp(cells[2],"current") ||
                 !_stricmp(cells[2],"active") || boolean(cells[2],0)))
                preferred=index;
        }
        if (!result && count<0) result=UID_LIMIT;
    }
    if (!result && !items.count && (!encoded || *encoded))
        result=uidComboItemsRead(defaults,&items);
    if (preferred>=0) {
        selected=preferred;
        value=items.items[preferred].iValue;
    }
    if (selected<0 || selected>=XUI_COMBOBOX_ITEM_CAPACITY) selected=-1;
    char *json=NULL;
    if (!result) result=uidComboItemsWrite(&items,&json);
    uidComboItemsClear(&items);
    if (!result) {
        const uid_change changes[]={{node->converted,"data.items",uidArray(json)},
                                    {node->converted,"data.selected",uidNumber(selected)},
                                    {node->converted,"data.selectedValue",uidNumber(value)}};
        result=uidSetProperties(target,changes,3);
    }
    uidFree(json);
    if (!result) result=convertInputMenuTitles(target,node);
#define VALUE(KEY,KIND) if (!result) result=convertScalarField(target,node,KEY,KIND);
#define COLOR(KEY,LABEL,STYLE,INITIAL) VALUE(KEY,UID_COLOR)
    VALUE("behavior.useValue",UID_BOOL) VALUE("behavior.mode",UID_NUMBER)
    VALUE("behavior.open",UID_BOOL) VALUE("behavior.popupPlacement",UID_NUMBER)
    VALUE("fontSize",UID_NUMBER) VALUE("text.inputText",UID_STRING)
    VALUE("text.placeholder",UID_STRING) VALUE("text.maxLength",UID_NUMBER)
    VALUE("metrics.itemHeight",UID_NUMBER) VALUE("metrics.borderWidth",UID_NUMBER)
    VALUE("metrics.popupHeight",UID_NUMBER) VALUE("metrics.popupMaxHeight",UID_NUMBER)
    UID_COMBO_COLORS(COLOR)
#undef COLOR
#undef VALUE
    return result;
}

static int legacyCascaderAppend(uid_tree_items *tree,const char *text,int value,int parent,int leaf,int enabled)
{
    if (tree->count==XUI_CASCADER_ITEM_CAPACITY) return UID_LIMIT;
    char *copy=_strdup(text);
    if (!copy) return UID_ERROR;
    int id=tree->count+1;
    tree->items[tree->count++]=(uid_tree_item){.id=id,.parent=parent,.expanded=1,.enabled=enabled,
        .icon=1,.text=copy,.value=value ? value : id,.leaf=leaf};
    return UID_OK;
}

static int legacyCascaderPath(uid_tree_items *tree,char *text,int *selected)
{
    int parent=-1;
    char *part=text;
    while (*part) {
        char *end=part+strcspn(part,"/\\");
        char *next=*end ? end+1 : end;
        *end=0;
        while (isspace((unsigned char)*part)) ++part;
        while (end>part && isspace((unsigned char)end[-1])) *--end=0;
        if (*part) {
            int child=-1;
            for (int i=0;i<tree->count;++i)
                if (tree->items[i].parent==parent && !_stricmp(tree->items[i].text,part)) { child=tree->items[i].id; break; }
            if (child<0) {
                int result=legacyCascaderAppend(tree,part,0,parent,-1,1);
                if (result) return result;
                child=tree->count;
            }
            parent=child;
        }
        part=next;
    }
    *selected=parent;
    return UID_OK;
}

static int convertCascader(uid_document *target,const legacy_node *node)
{
    const char *cursor=property(node,"data.items");
    const char *initial=property(node,"data.selectedPath");
    uid_tree_items tree={0};
    int result=UID_OK, selected=-1;
    if (!cursor) {
        result=uidCascaderItemsRead(UID_CASCADER_DEFAULT_ITEMS,&tree);
    } else {
        char line[UID_MAX_TEXT+1],*cells[6];
        int escaped=beginRows(&cursor), count=0;
        while (!result && (count=nextRow(&cursor,escaped,line,cells,6))>0) {
            if (!*cells[0]) continue;
            if (count==1) result=legacyCascaderPath(&tree,cells[0],&selected);
            else {
                int parent=count>2 ? barInteger(cells[2],-1) : -1;
                if (parent<-1 || parent>=XUI_CASCADER_ITEM_CAPACITY) { result=UID_INVALID; break; }
                int leaf=-1, enabled=1;
                for (int i=3;i<count;++i) {
                    if (!_stricmp(cells[i],"leaf")) leaf=1;
                    else if (!_stricmp(cells[i],"disabled")) enabled=0;
                    else if (i==3) leaf=boolean(cells[i],0);
                    else if (i==4 && boolean(cells[i],0)) enabled=0;
                }
                result=legacyCascaderAppend(&tree,cells[0],barInteger(cells[1],0),parent<0 ? -1 : parent+1,leaf,enabled);
            }
        }
        if (!result && count<0) result=UID_LIMIT;
    }
    selected=-1;
    if (!result && initial && *initial) {
        char *copy=_strdup(initial);
        if (!copy) result=UID_ERROR;
        else {
            result=legacyCascaderPath(&tree,copy,&selected);
            free(copy);
        }
    }
    for (int i=0;!result && i<tree.count;++i) {
        uid_tree_item *item=&tree.items[i];
        if (item->leaf<0) item->leaf=!uidTreeHasChildren(&tree,item->id);
        if (selected<0 && item->leaf) selected=item->id;
    }
    char *json=NULL;
    if (!result) result=uidCascaderItemsWrite(&tree,&json);
    if (!result && selected>=0 && !uidCascaderPath(&tree,selected,boolean(property(node,"behavior.selectAnyLevel"),0),
                                                   (int[XUI_CASCADER_PATH_CAPACITY]){0})) selected=-1;
    uidTreeItemsClear(&tree);
    if (!result) {
        const uid_change changes[]={{node->converted,"data.items",uidArray(json)},
                                    {node->converted,"data.selectedPath",uidNumber(selected)}};
        result=uidSetProperties(target,changes,2);
    }
    uidFree(json);
#define VALUE(KEY,KIND) if (!result) result=convertScalarField(target,node,KEY,KIND);
#define COLOR(KEY,LABEL,STYLE,INITIAL) VALUE(KEY,UID_COLOR)
    VALUE("text.placeholder",UID_STRING) VALUE("text.separator",UID_STRING)
    VALUE("behavior.showAllLevels",UID_BOOL) VALUE("behavior.clearable",UID_BOOL)
    VALUE("behavior.selectAnyLevel",UID_BOOL) VALUE("behavior.expandTrigger",UID_NUMBER)
    VALUE("behavior.open",UID_BOOL) VALUE("behavior.popupPlacement",UID_NUMBER)
    VALUE("metrics.itemHeight",UID_NUMBER) VALUE("metrics.columnWidth",UID_NUMBER)
    VALUE("metrics.popupHeight",UID_NUMBER) VALUE("metrics.popupMaxHeight",UID_NUMBER)
    VALUE("metrics.borderWidth",UID_NUMBER) VALUE("fontSize",UID_NUMBER)
    UID_CASCADER_COLORS(COLOR)
#undef COLOR
#undef VALUE
    return result;
}

static int convertColorPicker(uid_document *target,const legacy_node *node)
{
    int result=UID_OK;
    const char *cursor=property(node,"data.palette");
    uid_color_palette palette={0};
    if (!cursor) {
        palette=(uid_color_palette){5,{0x317ED6FFu,0xD64856FFu,0x2D9D6EFFu,0xF5A623FFu,0x5B5BE8FFu}};
    } else {
        char line[UID_MAX_TEXT+1],*cells[1];
        int escaped=beginRows(&cursor),count;
        while ((count=nextRow(&cursor,escaped,line,cells,1))>0) {
            if (!*cells[0]) continue;
            uint32_t color=UID_COLOR_DEFAULT;
            (void)chartColor(cells[0],&color);
            if (palette.count>=XUI_COLOR_PICKER_PALETTE_CAPACITY) { result=UID_LIMIT; break; }
            palette.colors[palette.count++]=color;
        }
        if (!result && count<0) result=UID_LIMIT;
    }
    char *json=NULL;
    if (!result) result=uidColorPaletteWrite(&palette,&json);
    result=setArray(target,node->converted,"data.palette",json,result);
#define VALUE(KEY,KIND) if (!result) result=convertScalarField(target,node,KEY,KIND);
#define COLOR(KEY,LABEL,STYLE,INITIAL) VALUE(KEY,UID_COLOR)
    VALUE("value.color",UID_COLOR) VALUE("value.useHex",UID_BOOL) VALUE("value.hex",UID_STRING)
    VALUE("fontSize",UID_NUMBER) VALUE("behavior.alphaEnabled",UID_BOOL) VALUE("behavior.open",UID_BOOL)
    VALUE("behavior.popupPlacement",UID_NUMBER) VALUE("metrics.popupWidth",UID_NUMBER)
    VALUE("metrics.popupHeight",UID_NUMBER) VALUE("metrics.borderWidth",UID_NUMBER)
    UID_PICKER_COLORS(COLOR,"colorpicker") UID_PICKER_BORDER(COLOR,"colorpicker")
    UID_PICKER_ARROWS(COLOR,"colorpicker",0x2A5C88FFu,0x8694A4B4u) UID_COLOR_BUTTONS(COLOR)
    UID_PICKER_POPUP_COLORS(COLOR,"colorpicker") UID_PICKER_SEPARATOR(COLOR,"colorpicker")
#undef COLOR
#undef VALUE
    return result;
}

static int convertBreadcrumbItems(uid_document *target,const legacy_node *node)
{
    const char *cursor=property(node,"data.items");
    if (!cursor) return UID_OK;
    uid_breadcrumb_items items={0};
    int escaped=beginRows(&cursor),count,result=UID_OK;
    char line[UID_MAX_TEXT+1],*cells[3];
    while ((count=nextRow(&cursor,escaped,line,cells,3))>0) {
        if (items.count==XUI_BREADCRUMB_MAX_ITEMS) { result=UID_LIMIT; break; }
        xui_breadcrumb_item_t item={.sText=_strdup(cells[0]),
            .bClickable=count<2 || boolean(cells[1],1),.iValue=count<3 ? items.count+1 : barInteger(cells[2],items.count+1)};
        if (!item.sText) { result=UID_ERROR; break; }
        items.items[items.count++]=item;
    }
    if (!result && count<0) result=UID_LIMIT;
    char *json=NULL;
    if (!result) result=uidBreadcrumbItemsWrite(&items,&json);
    uidBreadcrumbItemsClear(&items);
    return setArray(target,node->converted,"data.items",json,result);
}

static int convertNavigation(uid_document *target,const legacy_node *node,int kind)
{
    int result=UID_OK;
#define VALUE(KEY,KIND) if (!result) result=convertScalarField(target,node,KEY,KIND);
#define NUMBER(KEY,LABEL,STYLE,INITIAL,MIN,MAX) VALUE(KEY,UID_NUMBER)
#define COLOR(KEY,LABEL,STYLE,INITIAL) VALUE(KEY,UID_COLOR)
    VALUE("fontSize",UID_NUMBER)
    if (kind==UID_NAV_PAGE) {
        VALUE("data.pageCount",UID_NUMBER)
        VALUE("data.totalCount",UID_NUMBER)
        VALUE("data.pageSize",UID_NUMBER)
        VALUE("data.current",UID_NUMBER)
        VALUE("data.windowSize",UID_NUMBER)
        VALUE("behavior.useTotal",UID_BOOL)
        VALUE("text.first",UID_STRING) VALUE("text.last",UID_STRING) VALUE("text.prev",UID_STRING) VALUE("text.next",UID_STRING)
        UID_PAGE_METRICS(NUMBER) UID_PAGE_COLORS(COLOR) UID_NAV_FOCUS(COLOR,"page")
    } else if (kind==UID_NAV_CAROUSEL) {
        VALUE("data.pageCount",UID_NUMBER)
        VALUE("data.current",UID_NUMBER)
        VALUE("behavior.loop",UID_BOOL)
        VALUE("behavior.autoPlay",UID_BOOL)
        VALUE("behavior.autoInterval",UID_NUMBER)
        VALUE("behavior.showIndicators",UID_BOOL)
        VALUE("behavior.arrowsOnHover",UID_BOOL)
        UID_CAROUSEL_METRICS(NUMBER) UID_CAROUSEL_COLORS(COLOR) UID_NAV_FOCUS(COLOR,"carousel")
    } else {
        if (!result) result=convertBreadcrumbItems(target,node);
        VALUE("text.separator",UID_STRING)
        VALUE("data.separatorIconSource",UID_STRING)
        VALUE("separatorIcon.x",UID_NUMBER) VALUE("separatorIcon.y",UID_NUMBER)
        VALUE("separatorIcon.w",UID_NUMBER) VALUE("separatorIcon.h",UID_NUMBER)
        VALUE("metrics.separatorIconSize",UID_NUMBER)
        UID_BREADCRUMB_COLORS(COLOR) UID_BREADCRUMB_METRICS(NUMBER)
    }
#undef COLOR
#undef NUMBER
#undef VALUE
    return result;
}

static int legacyInputOption(const char *value,const char *const *names,int count,int fallback)
{
    for (int i=0;i<count;++i)
        if (!_stricmp(value,names[i])) return i;
    int numeric=barInteger(value,-1);
    return numeric>=0 && numeric<count ? numeric : fallback;
}

static int convertInputDecorations(uid_document *target,const legacy_node *node)
{
    const char *cursor=property(node,"data.decorations");
    if (!cursor) return UID_OK;
    if (*cursor=='[') return uidSetProperty(target,node->converted,"data.decorations",uidArray(cursor));
    static const char *const sides[]={"leading","trailing"};
    static const char *const kinds[]={"none","icon","text","texture","clear","customPaint"};
    static const char *const visibility[]={"always","notEmpty","focused","focusedNotEmpty"};
    static const char *const icons[]={"none","search","user","lock","eye"};
    uid_input_decorations rows={0};
    int escaped=beginRows(&cursor),count,result=UID_OK;
    char line[UID_MAX_TEXT+1],*cells[16];
    while ((count=nextRow(&cursor,escaped,line,cells,16))>0) {
        const char *side=canvasCell(cells,count,0);
        if (!*side) continue;
        if (rows.count>=UID_INPUT_DECORATION_LIMIT) { result=UID_LIMIT; break; }
        uid_input_decoration_row *row=&rows.rows[rows.count++];
        row->side=legacyInputOption(side,sides,2,XUI_INPUT_DECORATION_SIDE_LEADING);
        if (!_stricmp(side,"right") || !_stricmp(side,"suffix") || !_stricmp(side,"end"))
            row->side=XUI_INPUT_DECORATION_SIDE_TRAILING;
        const char *kind=canvasCell(cells,count,1);
        row->kind=legacyInputOption(kind,kinds,6,-1);
        if (!_stricmp(kind,"label")) row->kind=XUI_INPUT_DECORATION_TEXT;
        else if (!_stricmp(kind,"image") || !_stricmp(kind,"surface")) row->kind=XUI_INPUT_DECORATION_TEXTURE;
        else if (!_stricmp(kind,"clearButton")) row->kind=XUI_INPUT_DECORATION_CLEAR;
        else if (!_stricmp(kind,"custom")) row->kind=XUI_INPUT_DECORATION_CUSTOM_PAINT;
        const char *visible=canvasCell(cells,count,2);
        row->visibility=legacyInputOption(visible,visibility,4,0);
        if (!_stricmp(visible,"not_empty") || !_stricmp(visible,"filled")) row->visibility=XUI_INPUT_DECORATION_VISIBLE_NOT_EMPTY;
        else if (!_stricmp(visible,"focus")) row->visibility=XUI_INPUT_DECORATION_VISIBLE_FOCUSED;
        else if (!_stricmp(visible,"focusNotEmpty") || !_stricmp(visible,"focused_not_empty") || !_stricmp(visible,"focus_not_empty"))
            row->visibility=XUI_INPUT_DECORATION_VISIBLE_FOCUSED_NOT_EMPTY;
        row->width=fmin(4096,fmax(0,number(canvasCell(cells,count,3),0)));
        row->padding=fmin(4096,fmax(0,number(canvasCell(cells,count,4),0)));
        row->icon=legacyInputOption(canvasCell(cells,count,5),icons,5,0);
        const char *text=canvasCell(cells,count,6),*source=canvasCell(cells,count,7);
        if ((*text && !(row->text=_strdup(text))) || (*source && !(row->source=_strdup(source)))) { result=UID_ERROR; break; }
        if (row->kind<0) row->kind=*source ? XUI_INPUT_DECORATION_TEXTURE : row->icon ? XUI_INPUT_DECORATION_ICON :
            *text ? XUI_INPUT_DECORATION_TEXT : XUI_INPUT_DECORATION_NONE;
        for (int i=0;i<4;++i) {
            row->crop[i]=fmin(32768,fmax(0,number(canvasCell(cells,count,8+i),0)));
            (void)parseColor(canvasCell(cells,count,12+i),&row->colors[i]);
        }
    }
    if (!result && count<0) result=UID_LIMIT;
    char *json=NULL;
    if (!result) result=uidInputDecorationsWrite(&rows,&json);
    uidInputDecorationsClear(&rows);
    return setArray(target,node->converted,"data.decorations",json,result);
}

static int convertInputControl(uid_document *target,const legacy_node *node,int kind)
{
    int result=convertInputMenuTitles(target,node);
#define VALUE(KEY,TYPE) if (!result) result=convertScalarField(target,node,KEY,TYPE);
#define METRIC(FIELD,KEY,LABEL,STYLE,DEFAULT,MIN,MAX) VALUE(KEY,UID_NUMBER)
#define COLOR(FIELD,KEY,LABEL,STYLE,DEFAULT) VALUE(KEY,UID_COLOR)
    VALUE("text.placeholder",UID_STRING)
    double font;
    if (!result && property(node,"fontSize")) result=convertScalarField(target,node,"fontSize",UID_NUMBER);
    else if (!result && xrtValueGetFloat(field(node->source,"fontSize"),&font) && font>0)
        result=uidSetProperty(target,node->converted,"fontSize",uidNumber(font));
    if (kind==UID_INPUT_SINGLE) {
        if (!result) result=convertInputDecorations(target,node);
        int count;
        const uid_property_desc *properties=uidSingleInputProperties(&count);
        for (int i=0;!result && i<count;++i) {
            const char *key=properties[i].id;
            if (properties[i].initial.kind==UID_ARRAY || !strcmp(key,"text.placeholder")) continue;
            if (!strcmp(key,"text.align")) {
                const char *value=property(node,key);
                const char *const choices[]={"left","center","right"};
                if (value) result=uidSetProperty(target,node->converted,key,uidNumber(legacyInputOption(value,choices,3,0)));
            } else result=convertScalarField(target,node,key,properties[i].initial.kind);
        }
    } else if (kind==UID_INPUT_TAGS) {
        if (!result) result=convertTags(target,node);
        VALUE("text.inputText",UID_STRING)
        VALUE("text.maxLength",UID_NUMBER)
        VALUE("behavior.maxTags",UID_NUMBER)
        UID_TAG_METRICS(METRIC)
        UID_TAG_BASE_COLORS(COLOR) UID_TAG_EXTENDED_COLORS(COLOR)
    } else if (kind==UID_INPUT_NUMBER) {
        VALUE("text.rawText",UID_STRING)
        VALUE("value.min",UID_NUMBER)
        VALUE("value.max",UID_NUMBER)
        VALUE("value.value",UID_NUMBER)
        VALUE("value.step",UID_NUMBER)
        VALUE("value.integer",UID_BOOL)
        VALUE("value.precision",UID_NUMBER)
        VALUE("behavior.readonly",UID_BOOL)
        VALUE("behavior.spinnerVisible",UID_BOOL)
        VALUE("behavior.textOverride",UID_BOOL)
        UID_NUMERIC_METRICS(METRIC)
        UID_NUMERIC_BASE_COLORS(COLOR) UID_NUMERIC_EXTENDED_COLORS(COLOR) UID_NUMERIC_SPINNER_COLORS(COLOR)
    } else {
        VALUE("data.text",UID_STRING)
        VALUE("text.maxLength",UID_NUMBER)
        VALUE("find.pattern",UID_STRING)
        VALUE("find.replacement",UID_STRING)
        VALUE("find.previewMode",UID_NUMBER)
#define FIND_FLAG(KEY,NAME,FLAG,DEFAULT) VALUE(KEY,UID_BOOL)
        UID_TEXT_FIND_FLAGS(FIND_FLAG)
#undef FIND_FLAG
        VALUE("find.startOffset",UID_NUMBER)
        VALUE("find.rangeStart",UID_NUMBER)
        VALUE("find.rangeEnd",UID_NUMBER)
        VALUE("behavior.readonly",UID_BOOL)
        VALUE("behavior.wordWrap",UID_BOOL)
        VALUE("behavior.lineNumbers",UID_BOOL)
        VALUE("behavior.findWindow",UID_NUMBER)
        VALUE("value.selectionStart",UID_NUMBER)
        VALUE("value.selectionEnd",UID_NUMBER)
        VALUE("value.scrollX",UID_NUMBER)
        VALUE("value.scrollY",UID_NUMBER)
        UID_TEXT_METRICS(METRIC)
        UID_TEXT_BASE_COLORS(COLOR) UID_TEXT_EXTENDED_COLORS(COLOR) UID_TEXT_GUTTER_COLORS(COLOR)
    }
#undef COLOR
#undef METRIC
#undef VALUE
    return result;
}

static int legacyFileCaption(const char *text)
{
    static const char *const aliases[UID_FILE_CAPTION_COUNT][5]={
        {"open","save","select","accept","confirm"},{"dismiss","abort"},{"parent","upButton"},
        {"reload","refreshButton"},{"location","address"},{"name","filename"},{"directory","dir"},{"filter","filetype"}};
    int index=uidFileDialogCaptionIndex(text);
    if (index>=0) return index;
    for (int i=0;i<UID_FILE_CAPTION_COUNT;++i)
        for (int j=0;j<5 && aliases[i][j];++j)
            if (!_stricmp(text,aliases[i][j])) return i;
    return -1;
}

static int convertFileRows(uid_document *target,const legacy_node *node,int part)
{
    const char *cursor=property(node,uidFileDialogKeys[part]);
    if (!cursor) return UID_OK;
    uid_file_rows rows={0};
    if (part==UID_FILE_CAPTIONS) rows.count=UID_FILE_CAPTION_COUNT;
    int escaped=beginRows(&cursor), count, result=UID_OK;
    char line[UID_MAX_TEXT+1], *cells[6];
    while ((count=nextRow(&cursor,escaped,line,cells,6))>0) {
        if (!*cells[0]) continue;
        const char *detail=canvasCell(cells,count,1);
        if (part==UID_FILE_CAPTIONS) {
            int index=legacyFileCaption(cells[0]);
            if (index<0 || !*detail || rows.items[index].text) continue;
            rows.items[index].text=_strdup(detail);
            if (!rows.items[index].text) { result=UID_ERROR; break; }
            continue;
        }
        if (rows.count==UID_FILE_DIALOG_LIMIT) { result=UID_LIMIT; break; }
        uid_file_row *row=&rows.items[rows.count++];
        row->text=_strdup(cells[0]);
        if (part==UID_FILE_FILTERS && !*detail) detail="*.*";
        row->detail=*detail ? _strdup(detail) : NULL;
        if (!row->text || (*detail && !row->detail)) { result=UID_ERROR; break; }
        if (part==UID_FILE_ROOTS || part==UID_FILE_ENTRIES) {
            const int entry=part==UID_FILE_ENTRIES;
            row->selected=boolean(canvasCell(cells,count,entry ? 4 : 2),0);
            row->enabled=boolean(canvasCell(cells,count,entry ? 5 : 3),1);
        }
        if (part==UID_FILE_ENTRIES) {
            const char *size=canvasCell(cells,count,2), *modified=canvasCell(cells,count,3);
            row->size=*size ? _strdup(size) : NULL;
            row->modified=*modified ? _strdup(modified) : NULL;
            if ((*size && !row->size) || (*modified && !row->modified)) { result=UID_ERROR; break; }
        }
    }
    if (!result && count<0) result=UID_LIMIT;
    char *json=NULL;
    if (!result) result=uidFileRowsWrite(&rows,part,&json);
    uidFileRowsClear(&rows);
    return setArray(target,node->converted,uidFileDialogKeys[part],json,result);
}

static int convertFileDialog(uid_document *target,const legacy_node *node)
{
    int result=UID_OK;
#define VALUE(KEY,KIND) if (!result) result=convertScalarField(target,node,KEY,KIND);
#define METRIC(FIELD,KEY,NAME,DEFAULT,MIN,MAX) VALUE(KEY,UID_NUMBER)
#define COLOR(FIELD,KEY,NAME,DEFAULT) VALUE(KEY,UID_COLOR)
    VALUE("text.title",UID_STRING)
    VALUE("text.initialDir",UID_STRING)
    VALUE("text.fileName",UID_STRING)
    VALUE("data.selectedFilter",UID_NUMBER)
    VALUE("data.hoverEntry",UID_NUMBER)
    VALUE("behavior.open",UID_BOOL)
    VALUE("behavior.mode",UID_NUMBER)
    VALUE("behavior.modal",UID_BOOL)
    VALUE("behavior.pathEditMode",UID_BOOL)
    VALUE("behavior.showRoots",UID_BOOL)
    UID_FILE_DIALOG_METRICS(METRIC)
    UID_FILE_DIALOG_COLORS(COLOR)
#undef COLOR
#undef METRIC
#undef VALUE
    for (int part=0;!result && part<UID_FILE_PARTS;++part)
        result=convertFileRows(target,node,part);
    return result;
}

static int convertMsgBoxButtons(uid_document *target,const legacy_node *node,int custom) {
    const char *cursor=property(node,uidMsgBoxKeys[custom]);
    if (!cursor) return UID_OK;
    uid_msgbox_buttons buttons={0};
    int escaped=beginRows(&cursor), count, result=UID_OK;
    char line[UID_MAX_TEXT+1], *cells[3];
    static const char *const aliases[]={"accept","abort","confirm","decline"};
    while ((count=nextRow(&cursor,escaped,line,cells,3))>0) {
        if (!*cells[0]) continue;
        const char *second=canvasCell(cells,count,1);
        if (custom) {
            if (buttons.count==XUI_MSGBOX_BUTTON_CAPACITY) { result=UID_LIMIT; break; }
            const char *role=canvasCell(cells,count,2);
            int semantic=barInteger(role,0);
            if (!_stricmp(role,"primary") || !_stricmp(role,"ok") || !_stricmp(role,"accept")) semantic=1;
            if (!_stricmp(role,"danger") || !_stricmp(role,"destructive")) semantic=2;
            uid_msgbox_row *row=&buttons.rows[buttons.count];
            *row=(uid_msgbox_row){_strdup(cells[0]),barInteger(second,buttons.count),
                semantic>=0 && semantic<=2 ? semantic : 0};
            ++buttons.count;
            if (!row->text) { result=UID_ERROR; break; }
        } else {
            int id=barInteger(cells[0],0);
            for (int i=0;i<UID_MSGBOX_TITLES;++i)
                if (!_stricmp(cells[0],uidMsgBoxDefaultTitles[i]) || !_stricmp(cells[0],aliases[i])) id=i+1;
            if (id<1 || id>UID_MSGBOX_TITLES || !*second || buttons.titles[id-1]) continue;
            buttons.titles[id-1]=_strdup(second);
            if (!buttons.titles[id-1]) { result=UID_ERROR; break; }
        }
    }
    if (!result && count<0) result=UID_LIMIT;
    char *json=NULL;
    if (!result) result=uidMsgBoxPartWrite(&buttons,custom,&json);
    uidMsgBoxButtonsClear(&buttons);
    return setArray(target,node->converted,uidMsgBoxKeys[custom],json,result);
}

static int convertMsgBox(uid_document *target,const legacy_node *node) {
    int result=UID_OK;
#define VALUE(KEY,KIND) if (!result) result=convertScalarField(target,node,KEY,KIND);
#define NUM(FIELD,KEY,LABEL,GROUP,DEFAULT,MIN,MAX) VALUE(KEY,UID_NUMBER)
#define COLOR(FIELD,KEY,LABEL,STYLE,DEFAULT) VALUE(KEY,UID_COLOR)
#define CROP(KEY,LABEL,FIELD) VALUE(KEY,UID_NUMBER)
    VALUE("text.title",UID_STRING)
    VALUE("text.message",UID_STRING)
    VALUE("behavior.open",UID_BOOL)
    VALUE("behavior.modal",UID_BOOL)
    VALUE("behavior.type",UID_NUMBER)
    VALUE("behavior.buttons",UID_NUMBER)
    VALUE("data.iconSource",UID_STRING)
    UID_WINDOW_ICON_CROP(CROP)
    UID_MSGBOX_METRICS(NUM) UID_MSGBOX_RATIO(NUM)
    UID_MSGBOX_COLORS(COLOR) UID_MSGBOX_BORDER(COLOR)
#undef CROP
#undef COLOR
#undef NUM
#undef VALUE
    if (!result) result=convertMsgBoxButtons(target,node,0);
    if (!result) result=convertMsgBoxButtons(target,node,1);
    return result;
}

static int convertMsgTip(uid_document* target, const legacy_node* node)
{
    int result=UID_OK;
#define VALUE(KEY,KIND) if (!result) result=convertScalarField(target,node,KEY,KIND);
#define NUM(FIELD,KEY,LABEL,GROUP,DEFAULT,MIN,MAX) VALUE(KEY,UID_NUMBER)
#define COLOR(FIELD,KEY,LABEL,STYLE,DEFAULT) VALUE(KEY,UID_COLOR)
#define CROP(KEY,LABEL,FIELD) VALUE(KEY,UID_NUMBER)
    VALUE("text.text",UID_STRING)
    VALUE("behavior.open",UID_BOOL)
    VALUE("behavior.type",UID_NUMBER)
    VALUE("behavior.duration",UID_NUMBER)
    VALUE("data.iconSource",UID_STRING)
    UID_WINDOW_ICON_CROP(CROP)
    UID_MSGTIP_METRICS(NUM)
    UID_MSGTIP_COLORS(COLOR)
#undef CROP
#undef COLOR
#undef NUM
#undef VALUE
    return result;
}

static int convertDisplay(uid_document* target, const legacy_node* node)
{
    int result=UID_OK;
#define VALUE(KEY,KIND) if (result==UID_OK) result=convertScalarField(target,node,KEY,KIND);
#define NUM(FIELD,KEY,LABEL,GROUP,DEFAULT,MIN,MAX) VALUE(KEY,UID_NUMBER)
#define COLOR(FIELD,KEY,LABEL,DEFAULT) VALUE(KEY,UID_COLOR)
#define CHOICE(FIELD,KEY,LABEL,DEFAULT,CHOICES) VALUE(KEY,UID_NUMBER)
#define BOOL(FIELD,KEY,LABEL,DEFAULT) VALUE(KEY,UID_BOOL)
    if (!strcmp(node->type,"xui.progress")) {
        UID_PROGRESS_NUMBERS(NUM)
        UID_PROGRESS_COLORS(COLOR)
        UID_PROGRESS_CHOICES(CHOICE)
        VALUE("text.template",UID_STRING)
        for (int kind=UID_ARTWORK_TRACK;result==UID_OK && kind<=UID_ARTWORK_FILL;++kind) {
            const uid_artwork_fields* fields=uidArtworkFields(kind);
            VALUE(fields->source,UID_STRING)
            for (int i=0;i<4;++i) { VALUE(fields->crop[i],UID_NUMBER) VALUE(fields->slice[i],UID_NUMBER) }
            VALUE(fields->tint,UID_COLOR)
            VALUE(fields->mode,UID_NUMBER)
        }
    } else if (!strcmp(node->type,"xui.stepBar")) {
        result=convertStepRows(target,node);
        VALUE("data.current",UID_NUMBER)
        VALUE("behavior.style",UID_NUMBER)
        UID_STEP_NUMBERS(NUM)
        UID_STEP_COLORS(COLOR)
    } else if (!strcmp(node->type,"xui.image")) {
        VALUE("data.source",UID_STRING)
        UID_IMAGE_CROP(NUM)
        UID_IMAGE_DEST(NUM)
        UID_IMAGE_CHOICES(CHOICE)
        UID_IMAGE_COLORS(COLOR)
    } else if (!strcmp(node->type,"xui.canvas")) {
        UID_CANVAS_FIELDS(NUM,COLOR,CHOICE,BOOL)
        if (result==UID_OK) result=convertCanvasRows(target,node);
    } else {
        VALUE("data.value",UID_STRING)
        VALUE("data.iconSource",UID_STRING)
        VALUE("metrics.padding",UID_NUMBER)
        VALUE("metrics.iconSize",UID_NUMBER)
        static const char* const versions[]={"behavior.minVersion","behavior.maxVersion"};
        for (int i=0;result==UID_OK && i<2;++i) {
            const char* version=property(node,versions[i]);
            if (!version) continue;
            double parsed=number(version,NAN);
            if (parsed==0) parsed=i ? 10 : 1;
            result=uidSetProperty(target,node->converted,versions[i],uidNumber(parsed));
        }
        UID_ARTWORK_CROP(NUM,"icon")
        UID_QR_COLORS(COLOR)
    }
#undef BOOL
#undef CHOICE
#undef COLOR
#undef NUM
#undef VALUE
    return result;
}

static int legacySectionDefaults(uid_sections* sections, int tabs)
{
    static const char* const tabTitles[]={"Design","Preview","Code"};
    static const char* const accordionTitles[]={"General","Appearance","Layout"};
    const char* const* titles=tabs ? tabTitles : accordionTitles;
    for (int index=0;index<3;++index) {
        int id=index+1;
        uid_section* section=&sections->items[sections->count++];
        *section=(uid_section){.id=id,.enabled=1,.value=id,.title=_strdup(titles[index]),
            .dirty=tabs && index==1,.expanded=!tabs && index==0};
        if (!section->title) return UID_ERROR;
    }
    return UID_OK;
}

static int convertSections(uid_document* target, const legacy_node* node, int kind)
{
    int tabs=kind==UID_SECTION_TABS;
    const char* source=property(node,tabs ? "data.items" : "data.sections");
    const char* cursor=source;
    uid_sections sections={0};
    int escaped=beginRows(&cursor), count;
    int result=UID_OK;
    char row[UID_MAX_TEXT+1], *fields[8];
    while ((count=nextRow(&cursor,escaped,row,fields,tabs ? 8 : 4))>0) {
        trimPlainFields(fields,count,escaped);
        if (!*fields[0]) continue;
        if (sections.count>=uidSectionLimit(kind)) { result=UID_LIMIT; break; }
        int id=sections.count+1;
        uid_section item={.id=id,.enabled=1,.value=id,.title=_strdup(fields[0])};
        if (!item.title) { result=UID_ERROR; break; }
        if (tabs) {
            if (count>1) {
                item.enabled=boolean(fields[1],1);
                item.dirty=!_stricmp(fields[1],"dirty");
            }
            if (count>2)
                item.dirty=!_stricmp(fields[2],"dirty") || boolean(fields[2],escaped && item.dirty);
            if (count>3 && *fields[3]) {
                item.icon=_strdup(fields[3]);
                if (!item.icon) result=UID_ERROR;
            }
            if (count==8) {
                double* dimensions[]={&item.icon_x,&item.icon_y,&item.icon_width,&item.icon_height};
                for (int i=0; i<4; ++i)
                    *dimensions[i]=fmin(INT32_MAX,fmax(i<2 ? INT32_MIN : 0,number(fields[4+i],0)));
            }
        } else {
            item.expanded=count>1 ? boolean(fields[1],id==1) : id==1;
            item.enabled=count<=2 || !boolean(fields[2],0);
            if (count>3) {
                if (escaped) (void)treeInteger(fields[3],&item.value);
                else item.value=legacyInteger(fields[3],id);
            }
        }
        sections.items[sections.count++]=item;
        if (result!=UID_OK) break;
    }
    if (result==UID_OK && count<0) result=UID_LIMIT;
    if (result==UID_OK && !sections.count && !escaped && (!source || *source))
        result=legacySectionDefaults(&sections,tabs);
    char* json=NULL;
    if (result==UID_OK) result=uidSectionsWrite(&sections,kind,&json);
    uidSectionsClear(&sections);
    result=setArray(target,node->converted,uidSectionProperty(kind),json,result);
#define VALUE(KEY,KIND) if (result==UID_OK) result=convertScalarField(target,node,KEY,KIND);
#define METRIC(KEY,LABEL,DEFAULT,MIN,MAX) VALUE(KEY,UID_NUMBER)
#define COLOR(KEY,LABEL,DEFAULT) VALUE(KEY,UID_COLOR)
    if (tabs) {
        VALUE("data.selected",UID_NUMBER)
        VALUE("value.scrollX",UID_NUMBER)
        VALUE("behavior.placement",UID_NUMBER)
        VALUE("behavior.scrollable",UID_BOOL)
        VALUE("behavior.closeButtons",UID_BOOL)
        UID_TABS_METRICS(METRIC)
        UID_TABS_COLORS(COLOR)
        UID_TABS_FRAME_COLORS(COLOR)
    } else {
        VALUE("behavior.mode",UID_NUMBER)
        UID_ACCORDION_METRICS(METRIC)
        UID_ACCORDION_COLORS(COLOR)
    }
#undef COLOR
#undef METRIC
#undef VALUE
    return result;
}

static int convertWindow(uid_document* target, const legacy_node* node)
{
    const char* title=property(node,"text.title");
    if (!title) title=text(field(node->source,"text"));
    int result=title ? uidSetProperty(target,node->converted,"text.title",uidString(title)) : UID_OK;
    const char* icon=property(node,"data.iconSource");
    if (result==UID_OK && icon) result=uidSetProperty(target,node->converted,"data.iconSource",uidString(icon));
#define VALUE(KEY,KIND) if (result==UID_OK) result=convertScalarField(target,node,KEY,KIND);
#define FLAG(KEY,LABEL,DEFAULT,SETTER) VALUE(KEY,UID_BOOL)
#define METRIC(KEY,LABEL,STYLE,DEFAULT,MIN,MAX) VALUE(KEY,UID_NUMBER)
#define COLOR(KEY,LABEL,STYLE,DEFAULT) VALUE(KEY,UID_COLOR)
#define CROP(KEY,LABEL,FIELD) VALUE(KEY,UID_NUMBER)
    VALUE("behavior.open",UID_BOOL)
    VALUE("behavior.maximized",UID_BOOL)
    VALUE("behavior.collapsed",UID_BOOL)
    VALUE("behavior.resizeEdges",UID_NUMBER)
    UID_WINDOW_FLAGS(FLAG)
    UID_WINDOW_ICON_CROP(CROP)
    UID_WINDOW_CHROME(METRIC)
    UID_WINDOW_ICON_SIZE(METRIC)
    UID_WINDOW_MINIMUM(METRIC)
    UID_WINDOW_COLORS(COLOR)
    UID_WINDOW_STATE_COLORS(COLOR)
#undef CROP
#undef COLOR
#undef METRIC
#undef FLAG
#undef VALUE
    return result;
}

static int convertScalarFields(uid_document* target, const legacy_node* node, int* result)
{
#define SCALAR_NUMBER(FIELD, ID, NAME, GROUP, DEFAULT, MIN, MAX) \
    if (*result == UID_OK) *result = convertScalarField(target, node, ID, UID_NUMBER);
#define SCALAR_COLOR(FIELD, ID, NAME, DEFAULT) \
    if (*result == UID_OK) *result = convertScalarField(target, node, ID, UID_COLOR);
#define SCALAR_CHOICE(FIELD, ID, NAME, DEFAULT, CHOICES) \
    if (*result == UID_OK) *result = convertScalarField(target, node, ID, UID_NUMBER);
#define CONTROL(TYPE, ID, LEGACY, LABEL, PREFIX, WIDTH, HEIGHT, XL_DESC, C_DESC, XL_CREATE, C_CREATE, FIELDS, CHANGE) \
    if (!strcmp(node->type, ID)) { \
        FIELDS(SCALAR_NUMBER, SCALAR_COLOR, SCALAR_CHOICE) \
        return 1; \
    }
    UID_SCALAR_CONTROLS(CONTROL)
#undef CONTROL
#define SCALAR_BOOL(FIELD, ID, NAME, DEFAULT) \
    if (*result == UID_OK) *result = convertScalarField(target, node, ID, UID_BOOL);
#define CONTROL(TYPE, ID, LEGACY, NAME, DESC, CREATE, HOST, XL_HOST) \
    if (!strcmp(node->type, ID)) { \
        UID_SCROLL_FIELDS(SCALAR_NUMBER,SCALAR_COLOR,SCALAR_CHOICE,SCALAR_BOOL) \
        return 1; \
    }
    UID_SCROLL_CONTROLS(CONTROL)
#undef CONTROL
#undef SCALAR_BOOL
#undef SCALAR_CHOICE
#undef SCALAR_COLOR
#undef SCALAR_NUMBER
    return 0;
}

static int messageType(const char *text,int fallback)
{
    static const struct { const char *name; int type; } names[]={
        {"self",XUI_MESSAGE_NODE_SELF},{"me",XUI_MESSAGE_NODE_SELF},{"you",XUI_MESSAGE_NODE_SELF},
        {"other",XUI_MESSAGE_NODE_OTHER},{"user",XUI_MESSAGE_NODE_OTHER},
        {"system",XUI_MESSAGE_NODE_SYSTEM},{"notice",XUI_MESSAGE_NODE_SYSTEM}
    };
    for (size_t i=0;i<sizeof(names)/sizeof(*names);++i)
        if (!_stricmp(text,names[i].name)) return names[i].type;
    int type=barInteger(text,fallback);
    return type>=XUI_MESSAGE_NODE_SELF && type<=XUI_MESSAGE_NODE_AUXILIARY ? type : XUI_MESSAGE_NODE_OTHER;
}

static void copyTimelineText(char *out,size_t capacity,const char *text);

static void gridLegacyId(char *out,size_t capacity,const char *text)
{
    size_t n=0;
    while (*text && n+1<capacity) {
        unsigned char ch=(unsigned char)*text++;
        if (ch>='A' && ch<='Z') ch=(unsigned char)(ch-'A'+'a');
        if ((ch>='a' && ch<='z') || (ch>='0' && ch<='9') || ch=='_' || ch=='.' || ch=='-') out[n++]=(char)ch;
        else if (ch==' ' || ch=='\t') out[n++]='_';
    }
    if (!n) out[n++]='x';
    out[n]=0;
}

static int gridLegacyCategory(uid_grid_data *data,const char *name,int expanded)
{
    char id[XUI_PROPERTY_GRID_ID_CAPACITY];
    gridLegacyId(id,sizeof(id),name);
    int index=uidGridCategoryIndex(data,id);
    if (index<0) {
        if (data->category_count>=XUI_PROPERTY_GRID_CATEGORY_CAPACITY) return -1;
        index=data->category_count++;
        uid_grid_category *c=&data->categories[index];
        copyTimelineText(c->id,sizeof(c->id),id);
        copyTimelineText(c->name,sizeof(c->name),*name ? name : id);
    }
    data->categories[index].expanded=expanded;
    return index;
}

static int gridLegacyFlags(char *text)
{
    if (!*text) return 0;
    int numeric=tableInteger(text,INT_MIN);
    if (numeric!=INT_MIN) return numeric;
    static const struct { const char *name; int flag; } flags[]={
        {"readonly",XUI_PROPERTY_FLAG_READONLY},{"ro",XUI_PROPERTY_FLAG_READONLY},{"disabled",XUI_PROPERTY_FLAG_DISABLED},
        {"dirty",XUI_PROPERTY_FLAG_DIRTY},{"modified",XUI_PROPERTY_FLAG_DIRTY},{"invalid",XUI_PROPERTY_FLAG_INVALID},
        {"error",XUI_PROPERTY_FLAG_INVALID},{"hidden",XUI_PROPERTY_FLAG_HIDDEN}
    };
    int value=0;
    const char *separators=",+; \t";
    while (*(text+=strspn(text,separators))) {
        char *token=text;
        text+=strcspn(text,separators);
        if (*text) *text++=0;
        value|=tableInteger(token,0);
        for (size_t i=0;i<sizeof(flags)/sizeof(*flags);++i)
            if (!_stricmp(token,flags[i].name)) value|=flags[i].flag;
    }
    return value;
}

static int gridLegacyEditor(uid_grid_property *p,char **cells,int fields,int equal)
{
    uid_table_editor_rule *rule=&p->editor;
#define FIELD(I) ((I)-2*equal<fields ? cells[(I)-2*equal] : "")
    int date=p->type==UID_COLUMN_DATE || p->type==UID_COLUMN_TIME || p->type==UID_COLUMN_DATETIME;
    int numeric=p->type==UID_COLUMN_INTEGER || p->type==UID_COLUMN_NUMBER;
    legacyEditorNumbers(&rule->numbers,numeric ? FIELD(10) : "",numeric ? FIELD(11) : "",
        numeric ? FIELD(12) : "",numeric ? FIELD(13) : "",(date || numeric) ? FIELD(14) : "");
    if (p->type==UID_COLUMN_COLOR && *FIELD(15)) { rule->alpha=boolean(FIELD(15),1); rule->present|=UID_EDIT_ALPHA; }
    int actions=p->type==UID_COLUMN_FILE || p->type==UID_COLUMN_IMAGE || p->type==UID_COLUMN_PICKER || p->type==UID_COLUMN_CUSTOM;
    int mode=p->type==UID_COLUMN_TIME ? XUI_DATE_PICKER_MODE_TIME :
        p->type==UID_COLUMN_DATETIME ? XUI_DATE_PICKER_MODE_DATETIME : XUI_DATE_PICKER_MODE_DATE;
    if (date) {
        if (*FIELD(18)) { mode=legacyDateMode(FIELD(18),mode); rule->date_mode=mode; rule->present|=UID_EDIT_DATE_MODE; }
        if (*FIELD(19)) { rule->seconds=boolean(FIELD(19),1); rule->present|=UID_EDIT_SECONDS; }
        if (*FIELD(21) && uidTableEditorParseDate(FIELD(21),mode,&rule->date_minimum)) rule->present|=UID_EDIT_DATE_MIN;
        if (*FIELD(22) && uidTableEditorParseDate(FIELD(22),mode,&rule->date_maximum)) rule->present|=UID_EDIT_DATE_MAX;
        if (*FIELD(23) && uidTableEditorParseSpan(FIELD(23),&rule->span)) rule->present|=UID_EDIT_SPAN;
    }
    const char *strings[]={actions ? FIELD(16) : "",actions ? FIELD(17) : "",date ? FIELD(20) : "",date ? FIELD(24) : ""};
    char **outputs[]={&rule->action,&rule->filter,&rule->format,&rule->separator};
    for (int i=0;i<4;++i) if (*strings[i] && !(*outputs[i]=_strdup(strings[i]))) return UID_ERROR;
    int enumeration=p->type==UID_COLUMN_ENUM;
    int result=legacyEditorItems(rule,enumeration ? FIELD(9) : "",FIELD(26),FIELD(27),p->type==UID_COLUMN_COLOR ? FIELD(25) : "");
    if (result || !rule->choice_count) return result;
    rule->use_value=boolean(FIELD(29),0);
    if (*FIELD(29)) rule->present|=UID_EDIT_USE_VALUE;
    int current=tableInteger(p->value,INT_MIN),selected=0;
    for (int i=0;i<rule->choice_count;++i) {
        if ((!rule->use_value && !_stricmp(p->value,rule->choices[i].text)) ||
            (rule->use_value && current==rule->choices[i].value)) { selected=i; break; }
    }
    selected=tableInteger(FIELD(28),selected);
    if (selected<0 || selected>=rule->choice_count) selected=0;
    rule->selected=selected;
    rule->selected_value=tableInteger(FIELD(30),rule->choices[selected].value);
    rule->present|=UID_EDIT_SELECTED|UID_EDIT_SELECTED_VALUE;
    return UID_OK;
#undef FIELD
}

static int addLegacyGridProperty(uid_grid_data *data,char **cells,int fields)
{
    if (!*cells[0]) return UID_OK;
    if (*cells[0]=='[') {
        char *name=cells[0]+1;
        char *field=fields>1 ? cells[1] : name;
        char *close=strrchr(field,']');
        if (close) *close=0;
        if (!*name) return UID_OK;
        return gridLegacyCategory(data,name,fields<2 || boolean(cells[1],1))<0 ? UID_LIMIT : UID_OK;
    }
    char *separator=strchr(cells[0],'=');
    int equal=separator!=NULL;
    if (equal) *separator=0;
    const char *category="General", *name=cells[0], *value=equal ? separator+1 : "";
    if (!equal && fields>=3) { category=cells[0]; name=cells[1]; value=cells[2]; }
    else {
        char *dot=strrchr(cells[0],'.');
        if (dot) { *dot=0; category=cells[0]; name=dot+1; }
    }
    if (!*name) return UID_OK;
#define FIELD(I) ((I)-2*equal<fields ? cells[(I)-2*equal] : "")
    int group=gridLegacyCategory(data,category,boolean(FIELD(8),1));
    if (group<0) return UID_LIMIT;
    char defaultId[2*XUI_PROPERTY_GRID_NAME_CAPACITY],id[XUI_PROPERTY_GRID_ID_CAPACITY];
    snprintf(defaultId,sizeof(defaultId),"%.*s.%.*s",XUI_PROPERTY_GRID_NAME_CAPACITY-1,category,XUI_PROPERTY_GRID_NAME_CAPACITY-1,name);
    gridLegacyId(id,sizeof(id),*FIELD(7) ? FIELD(7) : defaultId);
    if (uidGridPropertyIndex(data,id)>=0) return UID_OK;
    if (data->property_count>=XUI_PROPERTY_GRID_PROPERTY_CAPACITY) return UID_LIMIT;
    uid_grid_property *p=&data->properties[data->property_count++];
    p->category=group;
    p->type=tableColumnType(FIELD(3),UID_COLUMN_TEXT);
    p->editor=(uid_table_editor_rule){.type=-1,.selected=-1};
    p->flags=*FIELD(6) ? gridLegacyFlags(cells[6-2*equal]) : 0;
    copyTimelineText(p->id,sizeof(p->id),id);
    copyTimelineText(p->name,sizeof(p->name),name);
    copyTimelineText(p->value,sizeof(p->value),value);
    copyTimelineText(p->initial,sizeof(p->initial),FIELD(5));
    copyTimelineText(p->description,sizeof(p->description),FIELD(4));
    return gridLegacyEditor(p,cells,fields,equal);
#undef FIELD
}

static int legacyJoystickChannel(const char *text)
{
    static const char *const names[]={"left","right","up","down"};
    for (int i=0;i<XUI_VIRTUAL_JOYSTICK_CHANNEL_COUNT;++i)
        if (!_stricmp(text,names[i]) || (text[0] && !text[1] && tolower((unsigned char)text[0])==names[i][0])) return i;
    return barInteger(text,-1);
}

static int convertJoystick(uid_document *target,const legacy_node *node)
{
    int result=UID_OK;
#define KEY(ID,KIND) if (!result) result=convertScalarField(target,node,ID,KIND);
#define NUMBER(FIELD,ID,LABEL,GROUP,DEFAULT,MIN,MAX) KEY(ID,UID_NUMBER)
#define COLOR(FIELD,ID,LABEL,DEFAULT) KEY(ID,UID_COLOR)
#define IMAGE(PART,SOURCE,LABEL,PREFIX) KEY(SOURCE,UID_STRING) UID_ARTWORK_CROP(NUMBER,PREFIX)
    UID_JOYSTICK_NUMBERS(NUMBER)
    UID_JOYSTICK_COLORS(COLOR)
    UID_JOYSTICK_IMAGES(IMAGE)
    KEY("behavior.useBuiltinAtlas",UID_BOOL)
#undef IMAGE
#undef COLOR
#undef NUMBER
#undef KEY
    const char *cursor=property(node,"data.channels");
    if (result || !cursor) return result;
    uid_joystick_input input={0};
    int escaped=beginRows(&cursor),fields=0;
    char line[UID_MAX_TEXT+1],*cells[3];
    while ((fields=nextRow(&cursor,escaped,line,cells,3))>0) {
        int channel=legacyJoystickChannel(cells[0]);
        if (channel<0 || channel>=XUI_VIRTUAL_JOYSTICK_CHANNEL_COUNT) continue;
        unsigned bit=1u<<channel;
        input.present|=bit;
        int pressed=1;
        if (fields>1) pressed=boolean(cells[1],1);
        if (pressed) input.pressed|=bit;
        else input.pressed&=~bit;
        double value=1;
        if (fields>2) value=number(cells[2],1);
        input.values[channel]=(float)fmax(0,fmin(1,value));
    }
    if (fields<0) return UID_LIMIT;
    char *json=NULL;
    result=uidJoystickWrite(&input,&json);
    if (!result) result=uidSetProperty(target,node->converted,"data.channels",uidArray(json));
    uidFree(json);
    return result;
}

static uint32_t legacyInventoryFlags(const char *text)
{
    if (!*text) return 0;
    char *end;
    unsigned long flags=strtoul(text,&end,0);
    if (end!=text && !*end) return (uint32_t)flags;
    flags=0;
    while (*text) {
        char key[32];
        size_t length=strcspn(text,",+ ");
        if (length && length<sizeof(key)) {
            memcpy(key,text,length);
            key[length]=0;
#define FLAG(BIT,NAME,LABEL) if (!_stricmp(key,NAME)) flags|=XUI_INVENTORY_SLOT_##BIT;
            UID_INVENTORY_SLOT_FLAGS(FLAG)
#undef FLAG
            if (!_stricmp(key,"highlighted")) flags|=XUI_INVENTORY_SLOT_HIGHLIGHT;
            if (!_stricmp(key,"cooldown_radial")) flags|=XUI_INVENTORY_SLOT_COOLDOWN_RADIAL;
        }
        text+=length;
        if (*text) ++text;
    }
    return (uint32_t)flags;
}

static int legacyInventoryRows(const char *cursor,uid_inventory_rows *rows)
{
    int escaped=beginRows(&cursor),fields=0;
    char line[UID_MAX_TEXT+1],*cells[21];
    while ((fields=nextRow(&cursor,escaped,line,cells,21))>0) {
        uid_inventory_row row=uidInventoryDefaultRow(rows->count);
        xui_inventory_slot_t *slot=&row.slot;
#define CELL(I) ((I)<fields ? cells[I] : "")
#define INT(I,FIELD) if (*CELL(I)) slot->FIELD=(int)fmax(0,barInteger(CELL(I),slot->FIELD));
#define RATE(I,FIELD,MIN,MAX) slot->FIELD=fmax(MIN,fmin(MAX,number(CELL(I),slot->FIELD)))
        copyTimelineText(slot->sText,sizeof(slot->sText),CELL(0));
        INT(1,iCount)
        copyTimelineText(slot->sHotkey,sizeof(slot->sHotkey),CELL(2));
        slot->iFlags=legacyInventoryFlags(CELL(3));
        (void)parseColor(CELL(4),&slot->iQualityColor);
        INT(5,iItemId)
        slot->iMaxCount=slot->iCount>0 ? slot->iCount : 1;
        INT(6,iMaxCount)
        INT(7,iSlotId)
        RATE(8,fCooldownRate,0,1);
        RATE(9,fDurabilityRate,0,1);
        INT(10,iSlotType)
        INT(11,iItemType)
        (void)parseColor(CELL(12),&slot->iIconTint);
        RATE(14,tIconSrc.fX,0,32768);
        RATE(15,tIconSrc.fY,0,32768);
        RATE(16,tIconSrc.fW,0,32768);
        RATE(17,tIconSrc.fH,0,32768);
        slot->iAnimationFlags=(uint32_t)barInteger(CELL(18),0);
        RATE(19,fAnimationScale,0,4096);
        (void)parseColor(CELL(20),&slot->iAnimationTint);
        if (*CELL(13) && !(row.icon=strdup(CELL(13)))) return UID_ERROR;
        int result=uidInventoryAppend(rows,row);
        if (result) { free(row.icon); return result; }
#undef RATE
#undef INT
#undef CELL
    }
    return fields<0 ? UID_LIMIT : UID_OK;
}

static int graphEnum(const char *property,const char *token,int fallback,int edge)
{
    struct alias { const char *field,*name; int value; };
    static const struct alias common[]={
        {"direction","input",0},{"direction","in",0},{"direction","output",1},{"direction","out",1},
        {"kind","control",0},{"kind","flow",0},{"kind","data",1},{"kind","value",1},
        {"route","auto",0},{"route","straight",1},{"route","line",1},{"route","orthogonal",2},
        {"route","ortho",2},{"route","bezier",3},{"route","curve",3},
        {"severity","error",1},{"severity","warning",2},{"severity","warn",2},{"severity","info",3},{"severity","hint",4}
    };
    const char *const node_states[]={"idle|none","queued|queue","running|active","success|ok",
        "failed|error","skipped|skip","warning|warn"};
    const char *const edge_states[]={"idle|none","active|running","taken|success","skipped|skip","invalid|error"};
    if (!strcmp(property,"state")) {
        const char *const *states=edge ? edge_states : node_states;
        for (int i=0;i<(edge ? 5 : 7);++i) {
            const char *separator=strchr(states[i],'|');
            if ((strlen(token)==(size_t)(separator-states[i]) && !_strnicmp(token,states[i],separator-states[i])) ||
                !_stricmp(token,separator+1)) return i;
        }
    }
    for (size_t i=0;i<sizeof(common)/sizeof(*common);++i)
        if (!strcmp(property,common[i].field) && !_stricmp(token,common[i].name)) return common[i].value;
    return barInteger(token,fallback);
}

static xvalue *graphLegacyText(const char *value)
{
    return xrtValueString((xstrview){value,strlen(value)});
}

static xvalue *graphLegacyValue(const char *type,const char *value)
{
    if (!_stricmp(type,"null")) return xrtValueRetain(xrtValueNull());
    if (!_stricmp(type,"bool") || !_stricmp(type,"boolean")) return xrtValueBool(boolean(value,0)!=0);
    if (!_stricmp(type,"int") || !_stricmp(type,"integer")) return xrtValueInt(barInteger(value,0));
    if (!_stricmp(type,"float") || !_stricmp(type,"number") || !_stricmp(type,"double"))
        return xrtValueFloat(number(value,0));
    if (!_stricmp(type,"object") || !_stricmp(type,"table") || !_stricmp(type,"group") || !_stricmp(type,"tabs"))
        return xrtValueObject();
    if (_stricmp(type,"array") && _stricmp(type,"csv") && _stricmp(type,"list") && _stricmp(type,"multiSelect"))
        return graphLegacyText(value);
    xvalue *array=xrtValueArray();
    if (!array) return NULL;
    while (*value) {
        const char *end=strchr(value,',');
        if (!end) end=value+strlen(value);
        const char *next=*end ? end+1 : end;
        while (value<end && isspace((unsigned char)*value)) ++value;
        while (end>value && isspace((unsigned char)end[-1])) --end;
        if (end>value && !xrtValueArrayAppendNew(array,xrtValueString((xstrview){value,(size_t)(end-value)}))) {
            xrtValueRelease(array);
            return NULL;
        }
        value=next;
    }
    return array;
}

static int workflowFieldKind(const char *text)
{
    static const char *const choices[]={
        "", "string|text","textarea|memo","int|integer","float|number|double","bool|boolean",
        "expression|expr","select|enum|combo","multiSelect|multi_select","variableRef|variable_ref|var",
        "nodeOutputRef|node_output_ref|outputRef","object","array|list","group","tabs|tab",
        "conditionBuilder|condition_builder|condition","mappingBuilder|mapping_builder|mapping"
    };
    for (int kind=1;kind<=XUI_WORKFLOW_CONFIG_FIELD_MAPPING_BUILDER;++kind) {
        const char *name=choices[kind];
        for (;;) {
            size_t length=strcspn(name,"|");
            if (strlen(text)==length && !_strnicmp(text,name,length)) return kind;
            if (!name[length]) break;
            name+=length+1;
        }
    }
    int value=barInteger(text,XUI_WORKFLOW_CONFIG_FIELD_STRING);
    return value>=1 && value<=XUI_WORKFLOW_CONFIG_FIELD_MAPPING_BUILDER ? value : XUI_WORKFLOW_CONFIG_FIELD_STRING;
}

static xvalue *legacyWorkflowDefault(int kind,const char *text)
{
    switch (kind) {
    case XUI_WORKFLOW_CONFIG_FIELD_INT: return graphLegacyValue("int",text);
    case XUI_WORKFLOW_CONFIG_FIELD_FLOAT: return graphLegacyValue("float",text);
    case XUI_WORKFLOW_CONFIG_FIELD_BOOL: return graphLegacyValue("bool",text);
    case XUI_WORKFLOW_CONFIG_FIELD_ARRAY:
    case XUI_WORKFLOW_CONFIG_FIELD_MULTI_SELECT: return graphLegacyValue("array",text);
    case XUI_WORKFLOW_CONFIG_FIELD_OBJECT:
    case XUI_WORKFLOW_CONFIG_FIELD_GROUP:
    case XUI_WORKFLOW_CONFIG_FIELD_TABS:
    case XUI_WORKFLOW_CONFIG_FIELD_CONDITION_BUILDER:
    case XUI_WORKFLOW_CONFIG_FIELD_MAPPING_BUILDER: return xrtValueObject();
    default: return graphLegacyText(text);
    }
}

static int workflowLegacyColumn(int part,int field)
{
    static const int type_order[]={0,1,2,5,6,7,3,4};
    if (part==UID_GRAPH_NODES && field<2) return 1-field;
    if (part==UID_GRAPH_TYPES) return type_order[field];
    return field;
}

static int convertGraphRows(uid_document *target,uid_id node,int part,const char *cursor,int workflow)
{
    xvalue *array=xrtValueArray();
    if (!array) return UID_ERROR;
    const uid_graph_part *schema=uidGraphPart(part);
    char line[UID_MAX_TEXT+1],*cells[15];
    int escaped=beginRows(&cursor),count=0,result=UID_OK;
    while (!result && (count=nextRow(&cursor,escaped,line,cells,15))>0) {
        int identity=workflow ? workflowLegacyColumn(part,schema->identity) : schema->identity;
        if (identity>=count || !*cells[identity] ||
            ((part==UID_GRAPH_PORTS || part==UID_GRAPH_CONFIGS || part==UID_GRAPH_TYPE_PORTS ||
              part==UID_GRAPH_CONFIG_FIELDS || (workflow && part==UID_GRAPH_NODES)) && !*cells[0])) continue;
        xvalue *row=xrtValueObject();
        if (!row) { result=UID_ERROR; break; }
        for (int i=0;!result && i<schema->count;++i) {
            const uid_graph_field *field=&schema->fields[i];
            int column=workflow ? workflowLegacyColumn(part,i) : i;
            if (column>=count) continue;
            const char *cell=cells[column];
            if (!*cell && (field->kind!=UID_GRAPH_VALUE || part!=UID_GRAPH_CONFIGS)) continue;
            xvalue *value;
            switch (field->kind) {
            case UID_GRAPH_OPTIONAL_NUMBER:
            case UID_GRAPH_NUMBER: value=xrtValueFloat(number(cell,number(field->initial,0))); break;
            case UID_GRAPH_BOOLEAN: value=xrtValueBool(boolean(cell,0)!=0); break;
            case UID_GRAPH_ENUM: {
                int fallback=atoi(field->initial);
                int choice=part==UID_GRAPH_CONFIG_FIELDS && !strcmp(field->id,"kind") ? workflowFieldKind(cell)
                    : graphEnum(field->id,cell,fallback,part==UID_GRAPH_EDGES);
                value=xrtValueInt(choice>=0 && choice<field->choice_count ? choice : fallback);
                break;
            }
            case UID_GRAPH_LIST: value=graphLegacyValue("array",cell); break;
            case UID_GRAPH_VALUE:
                if (part==UID_GRAPH_CONFIG_FIELDS) value=legacyWorkflowDefault(workflowFieldKind(cells[3]),cell);
                else if (part==UID_GRAPH_VARIABLES) value=graphLegacyValue(cells[2],cell);
                else value=graphLegacyValue(cell,count>column+1 ? cells[column+1] : "");
                break;
            default: value=graphLegacyText(cell); break;
            }
            result=uidGraphSetField(row,field->id,value);
        }
        if (!result && !xrtValueArrayAppend(array,row)) result=UID_ERROR;
        xrtValueRelease(row);
    }
    if (!result && count<0) result=UID_LIMIT;
    char *json=NULL;
    if (!result) result=uidGraphWrite(array,&json);
    if (!result) result=uidSetProperty(target,node,schema->key,uidArray(json));
    uidFree(json);
    xrtValueRelease(array);
    return result;
}

static int convertGraph(uid_document *target,const legacy_node *node,int workflow)
{
    int result=UID_OK;
    const char *nodes=property(node,"data.nodes");
    for (int part=0;!result && part<UID_GRAPH_PART_COUNT;++part) {
        if (!uidGraphHasPart(workflow,part)) continue;
        const char *rows=property(node,uidGraphPart(part)->key);
        /* Retain the implicit type catalog used by imports that supply workflow nodes alone. */
        if (workflow && part==UID_GRAPH_TYPES && !rows && nodes && *nodes) continue;
        /* XGE builds missing collections as empty. */
        result=convertGraphRows(target,node->converted,part,rows ? rows : "",workflow);
    }
#define KEY(ID,KIND) if (!result) result=convertScalarField(target,node,ID,KIND);
#define COLOR(FIELD,ID,LABEL,STYLE,FLOW,WORKFLOW) KEY(ID,UID_COLOR)
    UID_GRAPH_COLORS(COLOR)
    KEY("data.selectedNode",UID_STRING)
    KEY("data.selectedEdge",UID_STRING)
    KEY("value.panX",UID_NUMBER)
    KEY("value.panY",UID_NUMBER)
    KEY("value.zoom",UID_NUMBER)
    KEY("behavior.commandHistoryLimit",UID_NUMBER)
#undef COLOR
#undef KEY
    const char *route=property(node,"behavior.defaultRoute");
    if (!result && route)
        result=uidSetProperty(target,node->converted,"behavior.defaultRoute",uidNumber(graphEnum("route",route,0,0)));
    return result;
}

static int convertInventory(uid_document *target,const legacy_node *node)
{
    int result=UID_OK;
#define KEY(ID,KIND) if (!result) result=convertScalarField(target,node,ID,KIND);
#define NUMBER(FIELD,ID,LABEL,GROUP,DEFAULT,MIN,MAX) KEY(ID,UID_NUMBER)
#define COLOR(FIELD,ID,LABEL,DEFAULT) KEY(ID,UID_COLOR)
#define FLAG(BIT,ID,LABEL,DEFAULT) KEY(ID,UID_BOOL)
#define BUTTON(FIELD,ID,LABEL,DEFAULT) KEY(ID,UID_NUMBER)
    UID_INVENTORY_METRICS(NUMBER)
    UID_INVENTORY_COLORS(COLOR)
    UID_INVENTORY_GAMEPAD_FLAGS(FLAG)
    UID_INVENTORY_BUTTONS(BUTTON)
    KEY("data.slotCount",UID_NUMBER)
    KEY("data.current",UID_NUMBER)
    KEY("metrics.columns",UID_NUMBER)
    KEY("behavior.selectionMode",UID_NUMBER)
    KEY("behavior.tooltipVisible",UID_BOOL)
    KEY("behavior.previewSplitOpen",UID_BOOL)
    KEY("value.previewSplitSlot",UID_NUMBER)
    KEY("value.previewSplitX",UID_NUMBER)
    KEY("value.previewSplitY",UID_NUMBER)
#undef BUTTON
#undef FLAG
#undef COLOR
#undef NUMBER
#undef KEY
    const char *cursor=property(node,"data.slots");
    if (!result && cursor) {
        uid_inventory_rows rows={0};
        char *json=NULL;
        result=legacyInventoryRows(cursor,&rows);
        if (!result) result=uidInventoryWrite(&rows,&json);
        if (!result) result=uidSetProperty(target,node->converted,"data.slots",uidArray(json));
        uidInventoryClear(&rows);
        uidFree(json);
    }
    cursor=property(node,"data.selectedSlots");
    if (!result && cursor) {
        uid_inventory_selected selected={0};
        int escaped=beginRows(&cursor),fields=0;
        char line[UID_MAX_TEXT+1],*cells[2],*json=NULL;
        while (!result && (fields=nextRow(&cursor,escaped,line,cells,2))>0) {
            int index=barInteger(cells[0],-1),checked=1;
            if (index<0 || index>=UID_INVENTORY_MAX_SLOTS) continue;
            if (fields>1) checked=boolean(cells[1],1);
            result=uidInventorySelect(&selected,index,checked);
        }
        if (!result && fields<0) result=UID_LIMIT;
        if (!result) result=uidInventoryWriteSelected(&selected,&json);
        if (!result) result=uidSetProperty(target,node->converted,"data.selectedSlots",uidArray(json));
        uidInventoryClearSelected(&selected);
        uidFree(json);
    }
    return result;
}

static int convertMarkdown(uid_document *target,const legacy_node *node,int kind)
{
    int result=convertScalarField(target,node,"data.markdown",UID_STRING);
    if (!result) result=convertScalarField(target,node,"behavior.displayMode",UID_NUMBER);
    if (!result) result=convertScalarField(target,node,"value.documentZoom",UID_NUMBER);
    if (!result && kind==UID_MARKDOWN_EDITOR) result=convertScalarField(target,node,"behavior.readonly",UID_BOOL);
    return result;
}

static int convertCodeEdit(uid_document *target,const legacy_node *node)
{
    int result=UID_OK;
#define FIELD(KEY,KIND) if (!result) result=convertScalarField(target,node,KEY,KIND);
#define NUMBER(NAME,KEY,LABEL,GROUP,DEFAULT,MIN,MAX) FIELD(KEY,UID_NUMBER)
#define FLAG(NAME,KEY,LABEL,DEFAULT) FIELD(KEY,UID_BOOL)
#define FIND(KEY,LABEL,MASK,DEFAULT) FIELD(KEY,UID_BOOL)
#define COLOR(KEY,LABEL,DEFAULT) FIELD(KEY,UID_COLOR)
    FIELD("data.text",UID_STRING)
    FIELD("text.language",UID_STRING)
    FIELD("find.pattern",UID_STRING)
    FIELD("find.replacement",UID_STRING)
    FIELD("find.previewMode",UID_NUMBER)
    FIELD("behavior.findWindow",UID_NUMBER)
    FIELD("behavior.eolMode",UID_NUMBER)
    FIELD("metrics.lineNumberSizing",UID_NUMBER)
    FIELD("metrics.lineNumberAlign",UID_NUMBER)
    UID_CODE_BOOL_FIELDS(FLAG)
    UID_CODE_NUMBER_FIELDS(NUMBER)
    UID_CODE_FIND_NUMBERS(NUMBER)
    UID_TEXT_FIND_FLAGS(FIND)
    UID_CODE_COLORS(COLOR)
#undef COLOR
#undef FIND
#undef FLAG
#undef NUMBER
#undef FIELD
    for (int part=UID_CODE_MARKERS;!result && part<UID_CODE_PART_COUNT;++part) {
        const uid_code_part_desc *desc=&uidCodeParts[part];
        const char *cursor=property(node,desc->key);
        if (!cursor) continue;
        int escaped=beginRows(&cursor),count=0;
        uid_code_rows rows={0};
        char line[UID_MAX_TEXT+1],*cells[UID_CODE_MAX_FIELDS];
        while (!result && (count=nextRow(&cursor,escaped,line,cells,desc->count))>0) {
            if (!*cells[0]) continue;
            result=uidCodeRowsAppend(&rows,part);
            for (int i=0;!result && i<count;++i)
                result=uidCodeFieldFromLegacy(&desc->fields[i],cells[i],&rows.items[rows.count-1].cells[i]);
        }
        if (!result && count<0) result=UID_LIMIT;
        char *json=NULL;
        if (!result) result=uidCodeRowsWrite(&rows,part,&json);
        if (!result) result=uidSetProperty(target,node->converted,desc->key,uidArray(json));
        uidFree(json);
        uidCodeRowsClear(&rows,part);
    }
    return result;
}

static int terminalMenuCommand(const char *key)
{
    for (int i=0;i<UID_TERMINAL_COMMANDS;++i)
        if (!_stricmp(key,uidTerminalMenuKeys[i])) return i;
    if (!_stricmp(key,"select_all") || !_stricmp(key,"select-all") || !_stricmp(key,"all")) return 2;
    if (!_stricmp(key,"clear_screen") || !_stricmp(key,"screen")) return 3;
    if (!_stricmp(key,"clear_scrollback") || !_stricmp(key,"scrollback")) return 4;
    return barInteger(key,0)-1;
}

static int convertTerminal(uid_document *target,const legacy_node *node)
{
    int result=UID_OK;
#define FIELD(KEY,KIND) if (!result) result=convertScalarField(target,node,KEY,KIND);
#define METRIC(FIELD_NAME,KEY,LABEL,DEFAULT,MIN,MAX) FIELD(KEY,UID_NUMBER)
#define COLOR(FIELD_NAME,KEY,LABEL,TOKEN,DEFAULT) FIELD(KEY,UID_COLOR)
#define FLAG(FIELD_NAME,KEY,LABEL) FIELD(KEY,UID_BOOL)
    UID_TERMINAL_METRICS(METRIC)
    UID_TERMINAL_COLORS(COLOR)
    UID_TERMINAL_FLAGS(FLAG)
    FIELD("data.text",UID_STRING)
    FIELD("data.findText",UID_STRING)
    FIELD("value.scrollX",UID_NUMBER)
    FIELD("value.scrollY",UID_NUMBER)
#undef FLAG
#undef COLOR
#undef METRIC
#undef FIELD
    uid_terminal_edit data={0};
    for (int part=0;!result && part<UID_TERMINAL_PARTS;++part) {
        const char *cursor=property(node,uidTerminalKeys[part]);
        if (!cursor) continue;
        int escaped=beginRows(&cursor),fields=0,sequence=0;
        char line[UID_MAX_TEXT+1],*cells[4];
        while ((fields=nextRow(&cursor,escaped,line,cells,4))>0) {
            if (!*cells[0]) continue;
            if (part==UID_TERMINAL_PALETTE) {
                int index=fields>1 ? barInteger(cells[0],-1) : sequence;
                if (index>=0 && index<UID_TERMINAL_COLORS_COUNT) {
                    uint32_t color=0;
                    (void)parseColor(cells[fields>1],&color);
                    data.custom[index]=1;
                    data.colors[index]=color;
                }
                if (index>=sequence && index<INT32_MAX) sequence=index+1;
                else if (sequence<INT32_MAX) ++sequence;
            } else if (part==UID_TERMINAL_SELECTION) {
                if (fields==4) {
                    data.selected=1;
                    for (int i=0;i<4;++i) {
                        int point=barInteger(cells[i],i>=2 ? data.points[i-2]+1 : 1);
                        if (point<1) point=1;
                        if (point>UID_TERMINAL_COORD_LIMIT) point=UID_TERMINAL_COORD_LIMIT;
                        data.points[i]=point-1;
                    }
                }
                break;
            } else if (fields>=2) {
                int command=terminalMenuCommand(cells[0]);
                if (command>=0 && command<UID_TERMINAL_COMMANDS) strcpy(data.titles[command],cells[1]);
            }
        }
        if (fields<0) return UID_LIMIT;
        char *json=NULL;
        result=uidTerminalWrite(&data,part,&json);
        result=setArray(target,node->converted,uidTerminalKeys[part],json,result);
    }
    return result;
}

static int convertPropertyGrid(uid_document *target,const legacy_node *node)
{
    int result=UID_OK;
#define FIELD(KEY,KIND) if (!result) result=convertScalarField(target,node,KEY,KIND);
#define NUMBER(KEY,LABEL,GROUP,DEFAULT,MIN,MAX) FIELD(KEY,UID_NUMBER)
#define COLOR(FIELD_NAME,KEY,LABEL,TOKEN,DEFAULT) FIELD(KEY,UID_COLOR)
#define SCROLL(KEY,LABEL,TOKEN,DEFAULT) FIELD(KEY,UID_COLOR)
    UID_GRID_NUMBERS(NUMBER)
    UID_GRID_COLORS(COLOR)
    UID_GRID_SCROLL_COLORS(SCROLL)
    FIELD("data.selected",UID_NUMBER)
    FIELD("behavior.descriptionMode",UID_NUMBER)
    FIELD("behavior.editMode",UID_NUMBER)
    FIELD("behavior.scrollbarMode",UID_NUMBER)
    FIELD("appearance.rowColor",UID_COLOR)
    FIELD("appearance.textColor",UID_COLOR)
#undef SCROLL
#undef COLOR
#undef NUMBER
#undef FIELD
    const char *cursor=property(node,"data.properties");
    if (result || !cursor) return result;
    uid_grid_data *data=calloc(1,sizeof(*data));
    if (!data) return UID_ERROR;
    int escaped=beginRows(&cursor),fields=0;
    char line[UID_MAX_TEXT+1],*cells[31];
    while (!result && (fields=nextRow(&cursor,escaped,line,cells,31))>0) {
        if (!escaped) for (int i=0;i<fields;++i) cells[i]=trimLegacyField(cells[i]);
        result=addLegacyGridProperty(data,cells,fields);
    }
    if (!result && fields<0) result=UID_LIMIT;
    char *json=NULL;
    if (!result) result=uidGridDataWrite(data,&json);
    uidGridDataDestroy(data);
    return setArray(target,node->converted,"data.properties",json,result);
}

static void copyTimelineText(char *out,size_t capacity,const char *text)
{
    size_t bytes=strlen(text);
    if (bytes>=capacity) {
        bytes=capacity-1;
        while (bytes && ((unsigned char)text[bytes]&0xc0)==0x80) --bytes;
    }
    memcpy(out,text,bytes);
    out[bytes]=0;
}

static int lookupTimelineLayer(const uid_timeline_rows *layers,const char *text)
{
    int position=barInteger(text,-1);
    if (position>=0 && position<layers->count) return position;
    for (int i=0;i<layers->count;++i)
        if (!_stricmp(layers->items[i].text,text)) return i;
    return -1;
}

static int timelineLegacyType(const char *text,int part)
{
    static const char *const frames[]={"empty","normal","key","blank"};
    static const char *const spans[]={"custom","motion","shape","event","audio","hold"};
    const char *const *names=part==UID_TIMELINE_FRAMES ? frames : spans;
    int count=part==UID_TIMELINE_FRAMES ? 4 : 6;
    int fallback=part==UID_TIMELINE_FRAMES ? XUI_TIMELINE_FRAME_KEY : XUI_TIMELINE_SPAN_CUSTOM;
    if (part==UID_TIMELINE_FRAMES) {
        if (!_stricmp(text,"keyframe")) return XUI_TIMELINE_FRAME_KEY;
        if (!_stricmp(text,"blank_key")) return XUI_TIMELINE_FRAME_BLANK_KEY;
    }
    for (int i=0;i<count;++i) if (!_stricmp(text,names[i])) return i;
    int value=barInteger(text,fallback);
    return value>=0 && value<count ? value : fallback;
}

static int timelineLegacyMenu(const char *text)
{
    static const struct { const char *alias; int command; } aliases[]={
        {"layerRename",100},{"showHide",101},{"layerVisible",101},{"lock",102},{"lockUnlock",102},
        {"layerLocked",102},{"add",103},{"delete",104},{"frame",200},{"keyframe",201},
        {"blankKeyframe",202},{"spanCreate",300},{"spanClear",301},{"spanCreateFromSelection",302},{"selectionSpan",302}
    };
    char key[64];
    size_t size=0;
    for (;*text && size+1<sizeof(key);++text) if (*text!='_') key[size++]=*text;
    key[size]=0;
    for (size_t i=0;i<sizeof(aliases)/sizeof(*aliases);++i)
        if (!_stricmp(key,aliases[i].alias)) return aliases[i].command;
    int command=barInteger(key,-1);
    for (int i=0;i<UID_TIMELINE_MENU_COUNT;++i)
        if (command==uidTimelineMenu[i].command || !_stricmp(key,uidTimelineMenu[i].key))
            return uidTimelineMenu[i].command;
    return -1;
}

static int addLegacyTimelineRow(uid_timeline_data *data,int part,char **cells,int count,double oldRowHeight)
{
    uid_timeline_rows *layers=&data->parts[UID_TIMELINE_LAYERS], *rows=&data->parts[part];
    uid_timeline_row row=uidTimelineDefaultRow(part);
#define CELL(I) canvasCell(cells,count,I)
    if (!*CELL(0)) return UID_OK;
    if (part==UID_TIMELINE_MENUS) {
        if (count<2) return UID_OK;
        row.id=timelineLegacyMenu(CELL(0));
        if (row.id<0) return UID_OK;
        copyTimelineText(row.text,sizeof(row.text),CELL(1));
        for (int i=0;i<rows->count;++i) {
            if (rows->items[i].id==row.id) { rows->items[i]=row; return UID_OK; }
        }
        return uidTimelineRowAppend(rows,part,row);
    }
    int minimum=part==UID_TIMELINE_LAYERS ? 1 : part==UID_TIMELINE_SPANS ? 4 : 2;
    if (count<minimum) return UID_OK;
    int index=lookupTimelineLayer(layers,CELL(0));
    if (index<0 && part!=UID_TIMELINE_SELECTION) {
        uid_timeline_row layer=uidTimelineDefaultRow(UID_TIMELINE_LAYERS);
        index=layers->count;
        layer.id=index+1;
        copyTimelineText(layer.text,XUI_TIMELINE_NAME_CAPACITY,CELL(0));
        int result=uidTimelineRowAppend(layers,UID_TIMELINE_LAYERS,layer);
        if (result) return result;
    }
    if (index<0) return UID_OK;
    uid_timeline_row *layer=&layers->items[index];
    if (part==UID_TIMELINE_LAYERS) {
        if (count>1) layer->visible=boolean(CELL(1),1);
        if (count>2) layer->locked=boolean(CELL(2),0);
        if (count>3) {
            double value=number(CELL(3),oldRowHeight);
            if (value>=0 && value<=XUI_LAYOUT_UNBOUNDED) layer->height=(float)value;
        }
        if (count>4) {
            layer->has_color=1;
            layer->color=parseColor(CELL(4),&row.color) ? row.color : 0x4A90E2FFu;
        }
        return UID_OK;
    }
    row.layer=layer->id;
    row.start=barInteger(CELL(1),0);
    if (part==UID_TIMELINE_FRAMES) {
        if (row.start<0) return UID_OK;
        row.type=timelineLegacyType(CELL(2),part);
        for (int i=0;i<rows->count;++i) {
            if (rows->items[i].layer==row.layer && rows->items[i].start==row.start) {
                rows->items[i]=row;
                return UID_OK;
            }
        }
    } else if (part==UID_TIMELINE_SPANS) {
        row.end=barInteger(CELL(2),1);
        row.type=timelineLegacyType(CELL(3),part);
        copyTimelineText(row.text,XUI_TIMELINE_LABEL_CAPACITY,CELL(4));
        row.has_color=*CELL(5)!=0;
        if (row.has_color && !parseColor(CELL(5),&row.color)) row.color=0x317ED6FFu;
        copyTimelineText(row.custom,sizeof(row.custom),CELL(6));
    } else {
        int last=lookupTimelineLayer(layers,CELL(2));
        row.end_layer=last<0 ? row.layer : layers->items[last].id;
        row.end=barInteger(CELL(3),row.start);
        row.selected=boolean(CELL(4),1);
    }
    if (row.start<0) row.start=0;
    if (row.end<0) row.end=0;
    return uidTimelineRowAppend(rows,part,row);
#undef CELL
}

static int convertTimelineRows(uid_timeline_data *data,int part,const char *cursor,double height)
{
    if (!cursor) return UID_OK;
    int escaped=beginRows(&cursor),fields,result=UID_OK;
    char line[UID_MAX_TEXT+1],*cells[8];
    while (!result && (fields=nextRow(&cursor,escaped,line,cells,8))>0) {
        if (!escaped) for (int j=0;j<fields;++j) cells[j]=trimLegacyField(cells[j]);
        if (!*cells[0]) continue;
        int actual=part,first=0;
        if (part<0) {
            actual=UID_TIMELINE_LAYERS;
            if (!_stricmp(cells[0],"frame")) { actual=UID_TIMELINE_FRAMES; first=1; }
            else if (!_stricmp(cells[0],"span")) { actual=UID_TIMELINE_SPANS; first=1; }
            else if (!_stricmp(cells[0],"layer")) first=1;
        }
        if (fields>first) result=addLegacyTimelineRow(data,actual,cells+first,fields-first,height);
    }
    return result ? result : fields<0 ? UID_LIMIT : UID_OK;
}

static int convertTimeline(uid_document *target,const legacy_node *node)
{
    int result=UID_OK;
#define FIELD(KEY,KIND) if (!result) result=convertScalarField(target,node,KEY,KIND);
#define NUMBER(KEY,LABEL,GROUP,DEFAULT,MIN,MAX) FIELD(KEY,UID_NUMBER)
#define COLOR(FIELD_NAME,KEY,LABEL,STYLE,DEFAULT) FIELD(KEY,UID_COLOR)
    UID_TIMELINE_NUMBERS(NUMBER)
    UID_TIMELINE_COLORS(COLOR)
    FIELD("behavior.scrollbarMode",UID_NUMBER)
    FIELD("behavior.visibilityFeature",UID_BOOL)
    FIELD("behavior.lockFeature",UID_BOOL)
#undef COLOR
#undef NUMBER
#undef FIELD
    if (result) return result;
    const char *combined=property(node,"data.layers");
    const char *sources[UID_TIMELINE_PART_COUNT];
    for (int part=0;part<UID_TIMELINE_PART_COUNT;++part) sources[part]=property(node,uidTimelineKeys[part]);
    double height=number(property(node,"metrics.rowHeight"),24);
    uid_timeline_data data={0};
    if (sources[0] || sources[1] || sources[2]) {
        for (int part=UID_TIMELINE_LAYERS;!result && part<=UID_TIMELINE_SPANS;++part)
            result=convertTimelineRows(&data,part,sources[part],height);
    } else {
        result=convertTimelineRows(&data,-1,combined,height);
        if (!result && !data.parts[UID_TIMELINE_LAYERS].count && (!combined || (*combined && strncmp(combined,"@uidesign:cells:1",17)))) {
            const char *const samples[]={UID_TIMELINE_LAYER_ROWS,UID_TIMELINE_FRAME_ROWS,UID_TIMELINE_SPAN_ROWS};
            for (int part=UID_TIMELINE_LAYERS;!result && part<=UID_TIMELINE_SPANS;++part)
                result=uidTimelineRead(samples[part],part,&data.parts[part]);
            if (!result) {
                for (int i=0;i<data.parts[UID_TIMELINE_LAYERS].count;++i) {
                    data.parts[UID_TIMELINE_LAYERS].items[i].height=0;
                    data.parts[UID_TIMELINE_LAYERS].items[i].has_color=0;
                }
                for (int i=0;i<data.parts[UID_TIMELINE_SPANS].count;++i) data.parts[UID_TIMELINE_SPANS].items[i].has_color=0;
            }
        }
    }
    if (!result) result=convertTimelineRows(&data,UID_TIMELINE_SELECTION,sources[UID_TIMELINE_SELECTION],height);
    if (!result) result=convertTimelineRows(&data,UID_TIMELINE_MENUS,sources[UID_TIMELINE_MENUS],height);
    if (!result) result=uidTimelineStoreParts(target,node->converted,&data,(1u<<UID_TIMELINE_PART_COUNT)-1);
    uidTimelineDataClear(&data);
    return result;
}

static int convertMessages(uid_document *target,const legacy_node *node)
{
    int result=UID_OK;
#define FIELD(KEY,KIND) if (!result) result=convertScalarField(target,node,KEY,KIND);
#define METRIC(FIELD_NAME,KEY,LABEL,DEFAULT) FIELD(KEY,UID_NUMBER)
#define COLOR(FIELD_NAME,KEY,LABEL,STYLE,DEFAULT) FIELD(KEY,UID_COLOR)
    FIELD("data.sourceMode",UID_NUMBER)
    FIELD("data.importText",UID_STRING)
    FIELD("data.sourcePath",UID_STRING)
    FIELD("behavior.autoScroll",UID_BOOL)
    FIELD("data.selected",UID_NUMBER)
    FIELD("value.scrollY",UID_NUMBER)
    UID_MESSAGE_METRICS(METRIC)
    UID_MESSAGE_COLORS(COLOR)
#undef COLOR
#undef METRIC
#undef FIELD
    const char *cursor=property(node,"data.messages");
    if (result || !cursor) return result;
    uid_messages messages={0};
    int escaped=beginRows(&cursor),fields=0;
    int explicitEmpty=escaped || !*cursor;
    char line[UID_MAX_TEXT+1],*cells[6];
    while (!result && (fields=nextRow(&cursor,escaped,line,cells,6))>0) {
        if (!escaped)
            for (int i=0;i<fields;++i) cells[i]=trimLegacyField(cells[i]);
        if (!*cells[0] && fields==1) continue;
        if (messages.count==UID_MESSAGE_LIMIT) { result=UID_LIMIT; break; }
        char id[24];
        snprintf(id,sizeof(id),"m%d",messages.count+1);
        const char *sender=cells[0],*time=fields>1 ? cells[1] : "",*body=fields>2 ? cells[2] : "";
        if (fields==1) {
            char *colon=strchr(cells[0],':');
            if (colon) {
                *colon=0;
                sender=trimLegacyField(cells[0]);
                body=trimLegacyField(colon+1);
            } else {
                sender="Message";
                body=cells[0];
            }
        }
        int inferred=XUI_MESSAGE_NODE_OTHER;
        if (!_stricmp(sender,"you") || !_stricmp(sender,"self") || !_stricmp(sender,"me")) inferred=XUI_MESSAGE_NODE_SELF;
        else if (!_stricmp(sender,"system")) inferred=XUI_MESSAGE_NODE_SYSTEM;
        xui_message_node_t row={
            .iType=messageType(fields>3 ? trimLegacyField(cells[3]) : "",inferred),
            .iFlags=fields>5 ? barInteger(cells[5],0) : 0
        };
        result=uidMessageRowSet(&row,fields>4 && *cells[4] ? cells[4] : id,sender,time,body);
        if (!result) messages.rows[messages.count++]=row;
    }
    if (!result && fields<0) result=UID_LIMIT;
    if (!result && !messages.count && !explicitEmpty) return UID_OK;
    char *json=NULL;
    if (!result) result=uidMessagesWrite(&messages,&json);
    uidMessagesClear(&messages);
    return setArray(target,node->converted,"data.messages",json,result);
}

static int legacyLayoutSizeMode(const char *text,int fallback)
{
    if (!_stricmp(text,"fixed") || !_stricmp(text,"pixel") || !_stricmp(text,"pixels") || !_stricmp(text,"px"))
        return XUI_SIZE_FIXED;
    if (!_stricmp(text,"content") || !_stricmp(text,"auto")) return XUI_SIZE_CONTENT;
    if (!_stricmp(text,"fill") || !_stricmp(text,"stretch") || !_stricmp(text,"star") || !_stricmp(text,"grow"))
        return XUI_SIZE_FILL;
    int mode=barInteger(text,fallback);
    return mode>=XUI_SIZE_FIXED && mode<=XUI_SIZE_FILL ? mode : fallback;
}

static int convertLayoutTracks(uid_document *target,uid_id node,const char *key,const char *cursor)
{
    if (*cursor=='[') return uidSetProperty(target,node,key,uidArray(cursor));
    uid_layout_track tracks[UID_LAYOUT_TRACK_LIMIT];
    int positions[UID_LAYOUT_TRACK_LIMIT]={0};
    uid_layout_axis axis={.items=tracks};
    char line[UID_MAX_TEXT+1],*cells[6];
    int escaped=beginRows(&cursor),count;
    while ((count=nextRow(&cursor,escaped,line,cells,6))>0) {
        int index=barInteger(cells[0],-1);
        if (count<2 || index<0 || index>=UID_LAYOUT_TRACK_LIMIT) continue;
        uid_layout_track track=uidLayoutTrackDefault(index);
        track.mode=legacyLayoutSizeMode(cells[1],XUI_SIZE_CONTENT);
        double value=fmin(262144,fmax(0,number(canvasCell(cells,count,2),0)));
        track.minimum=fmin(262144,fmax(0,number(canvasCell(cells,count,3),0)));
        const char *maximum=canvasCell(cells,count,4);
        if (*maximum) track.maximum=fmin(262144,fmax(track.minimum,number(maximum,0)));
        const char *weight=canvasCell(cells,count,5);
        if (*weight) track.weight=number(weight,1);
        else if (track.mode==XUI_SIZE_FILL && value>0) track.weight=value;
        if (track.weight<=0) track.weight=1;
        if (track.weight>262144) track.weight=262144;
        if (track.mode==XUI_SIZE_FIXED) track.value=value;
        if (!positions[index]) positions[index]=++axis.count;
        tracks[positions[index]-1]=track;
    }
    if (count<0) return UID_INVALID;
    char *json=NULL;
    int result=uidLayoutTracksWrite(&axis,&json);
    return setArray(target,node,key,json,result);
}

static int convertClientTrackIndices(uid_document *target,const legacy_node *node)
{
    static const char *const containers[]={"xui.panel","xui.window","xui.tabs","xui.dockPanel",
        "xui.scrollFrame","xui.scrollView","xui.popup"};
    int hasClient=0;
    for (size_t i=0;i<sizeof(containers)/sizeof(containers[0]);++i)
        if (!strcmp(node->type,containers[i])) { hasClient=1; break; }
    if (!hasClient) return UID_OK;

    /* The standalone designer defaulted a client track to zero. The outer
       widget's table cell selects a track only for generic widget layout. */
    static const struct { const char *index,*mode,*value; } axes[]={
        {"layout.tableTrackRow","layout.tableRowSizeMode","layout.tableRowValue"},
        {"layout.tableTrackColumn","layout.tableColumnSizeMode","layout.tableColumnValue"}
    };
    for (size_t i=0;i<sizeof(axes)/sizeof(axes[0]);++i) {
        if (property(node,axes[i].index) || (!property(node,axes[i].mode) && !property(node,axes[i].value))) continue;
        int result=uidSetProperty(target,node->converted,axes[i].index,uidNumber(0));
        if (result!=UID_OK) return result;
    }
    return UID_OK;
}

static int convertLayout(uid_document *target,const legacy_node *node)
{
    if (!uidLayoutCanPlace(node->type)) return UID_OK;
    /* UIDesign v1 cleared unspecified padding and gap on these content hosts. */
    int zeroClientSpacing=!strcmp(node->type,"xui.panel") || !strcmp(node->type,"xui.window") ||
        !strcmp(node->type,"xui.tabs");
    /* The standalone widget layout also cleared the four controls' own padding. */
    int zeroPadding=zeroClientSpacing || !strcmp(node->type,"xui.button") || !strcmp(node->type,"xui.checkbox") ||
        !strcmp(node->type,"xui.radio") || !strcmp(node->type,"xui.toggle");
    int count;
    const uid_property_desc *all=uidLayoutProperties(&count);
    for (int i=0;i<count;++i) {
        const uid_property_desc *field=&all[i];
        const char *key=field->id;
        if (uidLayoutIsSlot(key)) continue;
        const char *text=property(node,key);
        if (!text && ((zeroPadding && !strncmp(key,"layout.padding",14)) ||
            (zeroClientSpacing && !strcmp(key,"layout.gap")))) text="0";
        if (!text) continue;
        int result;
        if (field->initial.kind==UID_ARRAY) result=convertLayoutTracks(target,node->converted,key,text);
        else {
            double value=number(text,field->initial.number);
            if (!strcmp(key,"layout.widthMode") || !strcmp(key,"layout.heightMode") ||
                !strcmp(key,"layout.tableRowSizeMode") || !strcmp(key,"layout.tableColumnSizeMode"))
                value=legacyLayoutSizeMode(text,(int)field->initial.number);
            else if (!strncmp(key,"layout.margin",13) || !strncmp(key,"layout.padding",14))
                value=legacyPixelValue(value);
            result=uidSetProperty(target,node->converted,key,uidNumber(value));
        }
        if (result!=UID_OK) return result;
    }
    return convertClientTrackIndices(target,node);
}

static uint32_t legacyStyleDirty(const char *text)
{
    char *end;
    unsigned long number=strtoul(text,&end,0);
    if (end!=text && !*end) return (uint32_t)number&XUI_WIDGET_DIRTY_ALL;
    char copy[128];
    snprintf(copy,sizeof(copy),"%s",text);
    uint32_t result=0;
    char *context=NULL;
    for (char *token=strtok_s(copy,",;+|\t ",&context);token;token=strtok_s(NULL,",;+|\t ",&context)) {
        if (!_stricmp(token,"layout")) result|=XUI_WIDGET_DIRTY_LAYOUT;
        else if (!_stricmp(token,"style")) result|=XUI_WIDGET_DIRTY_STYLE;
        else if (!_stricmp(token,"render") || !_stricmp(token,"paint")) result|=XUI_WIDGET_DIRTY_RENDER;
        else if (!_stricmp(token,"cache")) result|=XUI_WIDGET_DIRTY_CACHE;
        else if (!_stricmp(token,"tree")) result|=XUI_WIDGET_DIRTY_TREE;
        else if (!_stricmp(token,"all")) result|=XUI_WIDGET_DIRTY_ALL;
    }
    return result;
}

static int legacyStyleKind(const char *type,const char *value)
{
    static const char *const names[]={"none","int","float","color","bool","string","token"};
    for (int i=0;i<7;++i) if (!_stricmp(type,names[i])) return i;
    if (!_stricmp(type,"integer")) return XUI_STYLE_VALUE_INT;
    if (!_stricmp(type,"number") || !_stricmp(type,"double")) return XUI_STYLE_VALUE_FLOAT;
    if (!_stricmp(type,"boolean")) return XUI_STYLE_VALUE_BOOL;
    if (!_stricmp(type,"text")) return XUI_STYLE_VALUE_STRING;
    int code=barInteger(type,-1);
    if (code>=0 && code<=XUI_STYLE_VALUE_TOKEN) return code;
    uint32_t color;
    if (*value=='#' && parseColor(value,&color)) return XUI_STYLE_VALUE_COLOR;
    if (boolean(value,-1)>=0 && !isfinite(number(value,NAN))) return XUI_STYLE_VALUE_BOOL;
    double n=number(value,NAN);
    if (!isfinite(n)) return XUI_STYLE_VALUE_STRING;
    return floor(n)==n && n>=INT_MIN && n<=INT_MAX ? XUI_STYLE_VALUE_INT : XUI_STYLE_VALUE_FLOAT;
}

static int convertCommonRows(uid_document *target,uid_id id,const char *key,const char *value,int kind)
{
    if (*value=='[') return uidSetProperty(target,id,key,uidArray(value));
    uid_common_rows rows={0};
    int result=UID_OK;
    if (kind==UID_COMMON_CLASSES) {
        const char *delimiters=",; \r\n\t";
        while (*value && !result) {
            value+=strspn(value,delimiters);
            size_t len=strcspn(value,delimiters);
            if (!len) break;
            if (rows.count>=UID_COMMON_ROW_LIMIT || len>63) { result=UID_LIMIT; break; }
            char label[64];
            memcpy(label,value,len);
            label[len]=0;
            rows.items[rows.count].name=_strdup(label);
            if (!rows.items[rows.count++].name) result=UID_ERROR;
            value+=len;
        }
    } else {
        int escaped=beginRows(&value),count=0;
        char scratch[UID_MAX_TEXT+1],*cells[4];
        size_t capacity=sizeof(scratch);
        char *line=scratch;
        if (kind==UID_COMMON_STYLES) {
            /* The legacy record also contains the name, type and flags. The model limits the value itself. */
            line=legacyRowStorage(value,&capacity);
            if (!line) return UID_ERROR;
        }
        while (!result && (count=nextDelimitedRow(&value,escaped,'|',line,capacity,cells,4))>0) {
            if (!*cells[0]) continue;
            if (rows.count>=UID_COMMON_ROW_LIMIT) { result=UID_LIMIT; break; }
            uid_common_row *row=&rows.items[rows.count++];
            if (kind==UID_COMMON_CACHE) {
                row->index=barInteger(cells[0],-1);
                double n=number(canvasCell(cells,count,1),NAN);
                if (!isfinite(n) || n<INT_MIN || n>UINT32_MAX || floor(n)!=n) { result=UID_INVALID; break; }
                row->number=n<0 ? (double)(uint32_t)(int32_t)n : n;
                continue;
            }
            const char *input=canvasCell(cells,count,2);
            row->type=legacyStyleKind(canvasCell(cells,count,1),input);
            row->name=_strdup(cells[0]);
            if (!row->name) { result=UID_ERROR; break; }
            row->flags=legacyStyleDirty(canvasCell(cells,count,3));
            if (row->type==XUI_STYLE_VALUE_STRING || row->type==XUI_STYLE_VALUE_TOKEN) {
                row->text=_strdup(input);
                if (!row->text) result=UID_ERROR;
            } else if (row->type==XUI_STYLE_VALUE_COLOR) {
                uint32_t color=0;
                (void)parseColor(input,&color);
                row->number=color;
            } else if (row->type==XUI_STYLE_VALUE_BOOL) row->number=boolean(input,0);
            else row->number=number(input,0);
        }
        if (line!=scratch) free(line);
        if (count<0) result=UID_LIMIT;
    }
    char *json=NULL;
    if (!result) result=uidCommonRowsWrite(&rows,kind,&json);
    uidCommonRowsClear(&rows);
    return setArray(target,id,key,json,result);
}

static int convertCommon(uid_document *target,const legacy_node *node)
{
    int count;
    const uid_property_desc *all=uidCommonProperties(&count);
    for (int i=0;i<count;++i) {
        const char *key=all[i].id;
        if (uidCommonIsFont(key) && !uidCommonFontSupported(node->type)) continue;
        const char *value=property(node,key);
        if (!value) continue;
        int result;
        if (all[i].initial.kind==UID_ARRAY) result=convertCommonRows(target,node->converted,key,value,uidCommonRowsKind(key));
        else if (!strcmp(key,"font.format")) {
            double format=!_stricmp(value,"ttf") ? XUI_FONT_FORMAT_TTF :
                !_stricmp(value,"xrf") ? XUI_FONT_FORMAT_XRF : number(value,0);
            result=uidSetProperty(target,node->converted,key,uidNumber(format));
        } else if (!strcmp(key,"font.size")) {
            double size=number(value,13);
            result=uidSetProperty(target,node->converted,key,uidNumber(size>0 ? size : 13));
        } else if (!strcmp(key,"common.tooltipAnchorX") || !strcmp(key,"common.tooltipAnchorY") ||
                   !strcmp(key,"common.tooltipAnchorW") || !strcmp(key,"common.tooltipAnchorH")) {
            result=uidSetProperty(target,node->converted,key,uidNumber(legacyPixelValue(number(value,0))));
        } else if (!strcmp(key,"style.stateId")) {
            double state=number(value,0);
            if (state<0 && state>=INT_MIN && floor(state)==state) state=(double)(uint32_t)(int32_t)state;
            result=uidSetProperty(target,node->converted,key,uidNumber(state));
        } else result=convertScalarField(target,node,key,all[i].initial.kind);
        if (result) return result;
    }
    return UID_OK;
}

static int legacyButtonState(const char *value)
{
    static const char *const names[]={"normal","hover","active","focus","disabled","checked"};
    for (int i=0;i<UID_BUTTON_STATES;++i)
        if (!_stricmp(value,names[i])) return i;
    if (!_stricmp(value,"default")) return UID_BUTTON_NORMAL;
    if (!_stricmp(value,"pressed") || !_stricmp(value,"down")) return UID_BUTTON_ACTIVE;
    if (!_stricmp(value,"focused")) return UID_BUTTON_FOCUS;
    if (!_stricmp(value,"selected")) return UID_BUTTON_CHECKED;
    int mask=barInteger(value,-1);
    if (mask==3) return UID_BUTTON_FOCUS;
    if (mask==5) return UID_BUTTON_CHECKED;
    return mask>=0 ? uidButtonPatchIndex((uint32_t)mask) : -1;
}

static int convertButtonPatches(uid_document *doc,uid_id node,const char *cursor)
{
    if (*cursor=='[') return uidSetProperty(doc,node,"data.statePatches",uidArray(cursor));
    uid_button_patches patches={0};
    char line[UID_MAX_TEXT+1],*cells[12];
    int escaped=beginRows(&cursor),count,result=UID_OK;
    while (!result && (count=nextRow(&cursor,escaped,line,cells,12))>0) {
        int state=legacyButtonState(cells[0]);
        const char *source=canvasCell(cells,count,1);
        if (state<0 || !*source) continue;
        uid_button_patch row=uidButtonPatchDefault();
        if (!(row.source=_strdup(source))) { result=UID_ERROR; break; }
        for (int i=0;i<4;++i) {
            row.crop[i]=fmin(32768,fmax(0,number(canvasCell(cells,count,2+i),0)));
            row.slice[i]=fmin(32768,fmax(0,number(canvasCell(cells,count,6+i),4)));
        }
        uint32_t color;
        if (parseColor(canvasCell(cells,count,10),&color)) row.color=color;
        const char *mode=canvasCell(cells,count,11);
        row.mode=!_stricmp(mode,"tile") || !_stricmp(mode,"tiled") ||
            barInteger(mode,0)==XUI_NINE_PATCH_TILE ? XUI_NINE_PATCH_TILE : XUI_NINE_PATCH_STRETCH;
        free(patches.items[state].source);
        patches.items[state]=row;
    }
    if (count<0) result=UID_LIMIT;
    char *json=NULL;
    if (!result) result=uidButtonPatchesWrite(&patches,&json);
    uidButtonPatchesClear(&patches);
    return setArray(doc,node,"data.statePatches",json,result);
}

static int convertButton(uid_document *target,const legacy_node *node)
{
    int count;
    const uid_property_desc *properties=uidButtonProperties(&count);
    for (int i=0;i<count;++i) {
        const uid_property_desc *field=&properties[i];
        const char *value=property(node,field->id);
        if (!value) continue;
        int result=field->initial.kind==UID_ARRAY ? convertButtonPatches(target,node->converted,value) :
            convertScalarField(target,node,field->id,field->initial.kind);
        if (result) return result;
    }
    return UID_OK;
}

static int convertProperties(uid_document* target, legacy_node* node, int* formWidth, int* formHeight)
{
    static const char* const legacy[] = {"x", "y", "w", "h"};
    static const char* const current[] = {"x", "y", "width", "height"};
    xvalue* geometry = field(node->source, "rect");
    int coordinates[4];
    for (int i = 0; i < 4; ++i)
        if (!integer(geometry, legacy[i], &coordinates[i])) return UID_INVALID;
    int result = UID_OK;
    for (int i = 0; result == UID_OK && i < 4; ++i)
        result = uidSetProperty(target, node->converted, current[i], uidNumber(coordinates[i]));
    const struct { const char* key; int fallback; } flags[] = {{"visible", 1}, {"enabled", 1}, {"checked", 0}};
    int selection=uidSelectionKind(node->type);
    int count=selection && selection!=UID_SELECTION_GROUP ? 3 : 2;
    for (int i = 0; result == UID_OK && i < count; ++i) {
        int state = nodeFlag(node->source, flags[i].key, flags[i].fallback);
        result = uidSetProperty(target, node->converted, flags[i].key, uidBool(state));
    }
    if (result==UID_OK) result=convertLayout(target,node);
    if (!node->parent && result == UID_OK) {
        uid_value mode;
        int fillWidth = uidGetProperty(target,node->converted,"layout.widthMode",&mode)==UID_OK &&
            mode.kind==UID_NUMBER && mode.number==XUI_SIZE_FILL;
        int fillHeight = uidGetProperty(target,node->converted,"layout.heightMode",&mode)==UID_OK &&
            mode.kind==UID_NUMBER && mode.number==XUI_SIZE_FILL;
        if (!fillWidth && coordinates[0] + coordinates[2] > *formWidth) *formWidth = coordinates[0] + coordinates[2];
        if (!fillHeight && coordinates[1] + coordinates[3] > *formHeight) *formHeight = coordinates[1] + coordinates[3];
        if (fillWidth || fillHeight)
            result=uidSetProperty(target,uidDocumentRoot(target),"layout.type",uidNumber(XUI_LAYOUT_MANUAL_FILL));
    }
    if (result==UID_OK) result=convertCommon(target,node);
    if (result==UID_OK && !strcmp(node->type,"xui.button")) result=convertButton(target,node);
    if (result==UID_OK) {
        int fieldCount=0;
        const uid_property_desc *fields=NULL;
        if (!strcmp(node->type,"xui.panel")) fields=uidPanelProperties(&fieldCount);
        else if (!strcmp(node->type,"xui.label")) fields=uidLabelProperties(&fieldCount);
        for (int i=0;result==UID_OK && i<fieldCount;++i)
            result=convertScalarField(target,node,fields[i].id,fields[i].initial.kind);
    }
    if (result != UID_OK) return result;
    if (!strcmp(node->type, "xui.splitLayout")) return convertSplit(target, node);
    if (!strcmp(node->type, "xui.listView")) return convertList(target, node);
    if (!strcmp(node->type,"xui.window")) return convertWindow(target,node);
    if (!strcmp(node->type,"xui.popup")) return convertPopup(target,node);
    if (!strcmp(node->type,"xui.msgTip")) return convertMsgTip(target,node);
    if (!strcmp(node->type,"xui.toast")) return convertToast(target,node);
    if (!strcmp(node->type,"xui.msgBox")) return convertMsgBox(target,node);
    if (!strcmp(node->type,"xui.fileDialog")) return convertFileDialog(target,node);
    if (selection) return convertSelection(target,node,selection);
    if (!strcmp(node->type,"xui.comboBox")) return convertCombo(target,node);
    if (!strcmp(node->type,"xui.cascader")) return convertCascader(target,node);
    if (!strcmp(node->type,"xui.messageList")) return convertMessages(target,node);
    if (!strcmp(node->type,"xui.timeLineView")) return convertTimeline(target,node);
    if (!strcmp(node->type,"xui.propertyGrid")) return convertPropertyGrid(target,node);
    if (!strcmp(node->type,"xui.terminal")) return convertTerminal(target,node);
    if (!strcmp(node->type,"xui.codeEdit")) return convertCodeEdit(target,node);
    if (!strcmp(node->type,"xui.virtualJoystick")) return convertJoystick(target,node);
    if (!strcmp(node->type,"xui.inventoryGrid")) return convertInventory(target,node);
    if (!strcmp(node->type,"xui.flowGraph") || uidGraphIsWorkflow(node->type))
        return convertGraph(target,node,uidGraphIsWorkflow(node->type));
    int markdown=uidMarkdownKind(node->type);
    if (markdown) return convertMarkdown(target,node,markdown);
    if (!strcmp(node->type,"xui.colorPicker")) return convertColorPicker(target,node);
    if (!strcmp(node->type,"xui.datePicker")) return convertDatePicker(target,node);
    int navigation=uidNavigationKind(node->type);
    if (navigation) return convertNavigation(target,node,navigation);
    int inputKind=uidInputKind(node->type);
    if (inputKind) return convertInputControl(target,node,inputKind);
    if (!strcmp(node->type,"xui.chart")) return convertChart(target,node);
    if (uidBarKind(node->type)) return convertBar(target,node,uidBarKind(node->type));
    if (uidMenuKind(node->type)) return convertMenu(target,node,uidMenuKind(node->type));
    if (!strcmp(node->type,"xui.progress") || !strcmp(node->type,"xui.stepBar") ||
        !strcmp(node->type,"xui.qrCode") || !strcmp(node->type,"xui.image") || !strcmp(node->type,"xui.canvas"))
        return convertDisplay(target,node);
    int sectionKind=uidSectionKind(node->type);
    if (sectionKind) return convertSections(target,node,sectionKind);
    if (!strcmp(node->type,"xui.treeView")) {
        result = convertTree(target,node);
#define NUMBER(KEY, LABEL, DEFAULT, MIN, MAX) if (result == UID_OK) result = convertScalarField(target,node,KEY,UID_NUMBER);
#define COLOR(FIELD, KEY, LABEL, DEFAULT) if (result == UID_OK) result = convertScalarField(target,node,KEY,UID_COLOR);
        NUMBER("value.scrollY","",0,0,262144)
        NUMBER("behavior.scrollbarMode","",0,0,1)
        UID_TREE_METRICS(NUMBER)
        UID_TREE_BODY_COLORS(COLOR)
        UID_TREE_DECORATION_COLORS(COLOR)
        UID_TABLE_SCROLL_COLORS(COLOR)
#undef COLOR
#undef NUMBER
        return result;
    }
    if (!strcmp(node->type,"xui.tableGrid") || !strcmp(node->type,"xui.tableView")) {
        result = convertTable(target,node);
#define TABLE_NUMBER(KEY, LABEL, GROUP, DEFAULT, MIN, MAX) if (result == UID_OK) result = convertScalarField(target,node,KEY,UID_NUMBER);
#define TABLE_MODE(KEY, LABEL, DEFAULT, LIST) TABLE_NUMBER(KEY,LABEL,NULL,DEFAULT,0,0)
#define TABLE_COLOR(FIELD, KEY, LABEL, DEFAULT) if (result == UID_OK) result = convertScalarField(target,node,KEY,UID_COLOR);
        UID_TABLE_METRICS(TABLE_NUMBER)
        UID_TABLE_PLACEMENT(TABLE_NUMBER)
        UID_TABLE_MODE(TABLE_MODE)
        if (!strcmp(node->type,"xui.tableGrid")) { TABLE_MODE("behavior.editMode","",1,NULL) }
        UID_TABLE_BODY_COLORS(TABLE_COLOR)
        UID_TABLE_SCROLL_COLORS(TABLE_COLOR)
#undef TABLE_COLOR
#undef TABLE_MODE
#undef TABLE_NUMBER
        return result;
    }
    if (!strcmp(node->type, "xui.dockPanel")) return convertDock(target, node);
    if (!strcmp(node->type,"xui.widget")) {
        result = convertScalarField(target,node,"appearance.backgroundColor",UID_COLOR);
        return result == UID_OK ? convertScalarField(target,node,"appearance.borderColor",UID_COLOR) : result;
    }
    if (convertScalarFields(target, node, &result)) return result;
    if (!strcmp(node->type,"xui.hyperlink")) {
#define LINK_VALUE(KIND, KEY) if (result == UID_OK) result = convertScalarField(target,node,KEY,KIND);
#define LINK_COLOR(FIELD, SETTER, KEY, LABEL, DEFAULT) LINK_VALUE(UID_COLOR,KEY)
#define LINK_CHOICE(FIELD, SETTER, KEY, LABEL, DEFAULT, CHOICES) LINK_VALUE(UID_NUMBER,KEY)
#define LINK_BOOL(FIELD, KEY, LABEL) LINK_VALUE(UID_BOOL,KEY)
#define LINK_SPACING(FIELD, SETTER, KEY, LABEL) LINK_VALUE(UID_NUMBER,KEY)
        UID_HYPERLINK_COLORS(LINK_COLOR)
        UID_HYPERLINK_FLAGS(LINK_CHOICE)
        UID_HYPERLINK_UNDERLINES(LINK_BOOL)
        UID_HYPERLINK_SPACING(LINK_SPACING)
#undef LINK_SPACING
#undef LINK_BOOL
#undef LINK_CHOICE
#undef LINK_COLOR
#undef LINK_VALUE
        if (result != UID_OK) return result;
    }
    const char* label = text(field(node->source, "text"));
    return label ? uidSetProperty(target, node->converted, "text", uidString(label)) : UID_OK;
}

static int legacySectionHostCount(const char *rows, int available)
{
    if (beginRows(&rows)) return available;
    /* UIDesign limits child placement by serialized rows even when the
       native control supplies default pages or sections. */
    int count=0;
    while (rows && *rows && count<available) {
        size_t length=strcspn(rows,"\r\n");
        if (length) ++count;
        rows+=length;
        rows+=strspn(rows,"\r\n");
    }
    return count ? count : 1;
}

static int boundedSlotIndex(int index, int count)
{
    if (index<0) return 0;
    if (index>=count) return count-1;
    return index;
}

static int addNode(uid_document* target, legacy_node* node, const legacy_node* parent, int* width, int* height)
{
    const char* slot = "content";
    char slotName[UID_ID_CAPACITY];
    int kind=parent ? uidSectionKind(parent->type) : UID_SECTION_NONE;
    if (kind) {
        uid_sections sections;
        int result=uidSectionsGet(target,parent->converted,kind,&sections);
        if (result!=UID_OK) return result;
        if (!sections.count) { uidSectionsClear(&sections); return UID_INVALID; }
        const char *placement=kind==UID_SECTION_TABS ? "layout.tabPage" :
            kind==UID_SECTION_CAROUSEL ? "layout.carouselPage" : "layout.accordionSection";
        int selection=legacyInteger(property(node,placement),-1);
        int count=sections.count;
        if (kind==UID_SECTION_ACCORDION) {
            count=legacySectionHostCount(property(parent,"data.sections"),count);
        } else {
            int tabs=kind==UID_SECTION_TABS;
            if (selection<0)
                selection=legacyInteger(property(parent,tabs ? "data.selected" : "data.current"),0);
            int pageCount=legacyInteger(property(parent,"data.pageCount"),tabs ? 0 : 1);
            if (pageCount<1) pageCount=tabs ? legacySectionHostCount(property(parent,"data.items"),count) : 1;
            if (pageCount<count) count=pageCount;
        }
        int index=boundedSlotIndex(selection,count);
        snprintf(slotName,sizeof(slotName),"section_%d",sections.items[index].id);
        uidSectionsClear(&sections);
        slot=slotName;
    } else if (parent && !strcmp(parent->type, "xui.splitLayout")) {
        double pane = number(property(node, "layout.splitPane"), 0);
        double stableId = number(property(node, "layout.splitPaneId"), 0);
        for (int i = 0; stableId > 0 && i < parent->splitCount; ++i)
            if (stableId == parent->splitIds[i]) pane = i;
        int index = (int)fmin(parent->splitCount - 1, fmax(0, pane));
        snprintf(slotName, sizeof(slotName), "pane%d", parent->splitIds[index]);
        slot = slotName;
    } else if (parent && !strcmp(parent->type, "xui.dockPanel")) {
        uid_value value;
        uid_dock_windows windows;
        int result=uidGetProperty(target,parent->converted,"windows",&value);
        if (result==UID_OK) result=uidDockWindowsRead(value.text,&windows);
        if (result!=UID_OK) return result;
        if (!windows.count) { uidDockWindowsClear(&windows); return UID_INVALID; }
        int index=boundedSlotIndex(legacyInteger(property(node,"layout.dockWindow"),0),windows.count);
        snprintf(slotName,sizeof(slotName),"window_%d",windows.items[index].id);
        uidDockWindowsClear(&windows);
        slot = slotName;
    }
    int result = uidAddNode(target, node->type, parent ? parent->converted : uidDocumentRoot(target), slot, &node->converted);
    return result == UID_OK ? convertProperties(target, node, width, height) : result;
}

static int preserveMenuBarDefaults(xvalue* properties, const legacy_node* node)
{
    /* uidAddNode fills the modern defaults. Keep omitted shared fields sparse so
       each native part can retain the corresponding default from UIDesign. */
#define MENU_METRIC(FIELD,KEY,LABEL,STYLE,DEFAULT,MIN) KEY,
#define MENU_COLOR(FIELD,KEY,LABEL,STYLE,DEFAULT) KEY,
    static const char* const popupKeys[]={UID_MENU_METRICS(MENU_METRIC) UID_MENU_COLORS(MENU_COLOR)};
#undef MENU_COLOR
#undef MENU_METRIC
    for (size_t i=xrtValueCount(properties);i>0;--i) {
        const char* key=text(field(xrtValueArrayAt(properties,i-1),"id"));
        for (size_t k=0;key && k<sizeof(popupKeys)/sizeof(*popupKeys);++k) {
            if (strcmp(key,popupKeys[k])) continue;
            if (!property(node,key) && !xrtValueArrayRemove(properties,i-1,1)) return 0;
            break;
        }
    }
    return 1;
}

static int preserveOriginals(xvalue* form, const legacy_node* nodes, int count)
{
    xvalue* items = field(form, "nodes");
    for (size_t i = 0; i < xrtValueCount(items); ++i) {
        xvalue* item = xrtValueArrayAt(items, i);
        int id;
        if (!integer(item, "id", &id)) return 0;
        for (int j = 0; j < count; ++j) if (nodes[j].converted == (uid_id)id) {
            xvalue* properties=field(item,"properties");
            if (uidMenuKind(nodes[j].type)==UID_MENU_BAR && !preserveMenuBarDefaults(properties,&nodes[j])) return 0;
            xvalue* record = xrtValueObject();
            xvalue* original = xrtValueArray();
            int okay = record && original && xrtValueArrayAppend(original, nodes[j].source) &&
                xrtValueObjectSetNew(record, stringView("id"), xrtValueString(stringView("legacyNode"))) &&
                xrtValueObjectSetNew(record, stringView("kind"), xrtValueInt(UID_ARRAY)) &&
                xrtValueObjectSet(record, stringView("value"), original) &&
                xrtValueArrayAppend(properties, record);
            xrtValueRelease(original);
            xrtValueRelease(record);
            if (!okay) return 0;
        }
    }
    return 1;
}

typedef struct component_event {
    uid_id node;
    uid_binding binding;
    const xide_form_control* control;
    char handler[UID_ID_CAPACITY];
} component_event;

static int sameEventSignature(const xide_form_control* a, const xide_form_control* b)
{
    const char* ar=xideFormEventDefaultReturn(a), *br=xideFormEventDefaultReturn(b);
    if (strcmp(xideFormEventSender(a),xideFormEventSender(b)) ||
        (!!ar!=!!br) || (ar && strcmp(ar,br))) return 0;
    const xide_form_event_argument* ap=a->eventArguments, *bp=b->eventArguments;
    while (ap && ap->type && bp && bp->type) {
        if (strcmp(ap->type,bp->type)) return 0;
        ++ap;
        ++bp;
    }
    return !(ap && ap->type) && !(bp && bp->type);
}

static int componentNameUsed(const component_event* events, int count, const char* name)
{
    for (int i=0;i<count;++i)
        if (!strcmp(name,events[i].binding.handler) || !strcmp(name,events[i].handler)) return 1;
    return 0;
}

static int componentBusiness(uid_document* form, const char* stem, int hasArchive, char** business)
{
    int count=0, filled=0, result=UID_OK;
    for (int i=0;i<uidNodeCount(form);++i) {
        uid_node_info node;
        if (uidNodeAt(form,i,&node)!=UID_OK) return UID_INVALID;
        count+=node.binding_count;
    }
    component_event* events=count ? calloc((size_t)count,sizeof(*events)) : NULL;
    if (count && !events) return UID_ERROR;
    for (int i=0;!result && i<uidNodeCount(form);++i) {
        uid_node_info node;
        result=uidNodeAt(form,i,&node);
        for (int j=0;!result && j<node.binding_count;++j) {
            component_event* event=&events[filled++];
            event->node=node.id;
            result=uidGetBindingAt(form,node.id,j,&event->binding);
            event->control=xideFormEventControl(node.type,event->binding.event_id);
            if (!result && !event->control) result=UID_UNSUPPORTED;
        }
    }
    xbuffer output;
    int initialized=xrtBufferInit(&output);
    if (!initialized) result=UID_ERROR;
    char header[XIDE_FORM_STEM_CAPACITY+128];
    int length=snprintf(header,sizeof(header),"import xui\nfrom \"./%s.designer.xl\" import FormControls\n",stem);
    if (!result && (length<0 || (size_t)length>=sizeof(header) ||
        !xrtBufferAppend(&output,(xbytesview){(cbytes)header,(size_t)length}))) result=UID_ERROR;
    if (!result && hasArchive) {
        char note[XIDE_FORM_STEM_CAPACITY+256];
        int used=xideFormLegacyNotice(stem,note,sizeof(note));
        if (!used || !xrtBufferAppend(&output,(xbytesview){(cbytes)"\n",1}) ||
            !xrtBufferAppend(&output,(xbytesview){(cbytes)note,(size_t)used}) ||
            !xrtBufferAppend(&output,(xbytesview){(cbytes)"\n",1})) result=UID_ERROR;
    }
    unsigned alias=0;
    for (int i=0;!result && i<count;++i) {
        component_event* event=&events[i];
        const char* name=event->binding.handler;
        const component_event* shared=NULL;
        int rename=xideXlangReservedWord(name) || !strcmp(name,"xui") || !strcmp(name,"FormControls");
        for (int j=0;j<i;++j) {
            if (strcmp(name,events[j].binding.handler)) continue;
            if (sameEventSignature(event->control,events[j].control)) { shared=&events[j]; break; }
            rename=1;
        }
        if (shared) {
            snprintf(event->handler,sizeof(event->handler),"%s",shared->handler);
        } else {
            if (rename) {
                char candidate[UID_ID_CAPACITY];
                do {
                    snprintf(candidate,sizeof(candidate),"uidesign_event_%u",++alias);
                } while (componentNameUsed(events,count,candidate));
                strcpy(event->handler,candidate);
            } else {
                snprintf(event->handler,sizeof(event->handler),"%s",name);
            }
            if (rename) {
                char note[128];
                int written=snprintf(note,sizeof(note),"\n// 原 UIDesign 处理函数 %s",name);
                if (written<0 || (size_t)written>=sizeof(note) ||
                    !xrtBufferAppend(&output,(xbytesview){(cbytes)note,(size_t)written})) result=UID_ERROR;
            }
            char stub[512];
            if (!result && (xideFormFormatEventStub(NULL,event->handler,event->control,stub,sizeof(stub),NULL)!=XUI_OK ||
                !xrtBufferAppend(&output,(xbytesview){(cbytes)stub,strlen(stub)}))) result=UID_ERROR;
        }
        if (!result && strcmp(name,event->handler))
            result=uidSetBinding(form,event->node,event->binding.event_id,event->handler);
    }
    if (!result && xrtBufferAppend(&output,(xbytesview){(cbytes)"",1})) {
        *business=_strdup((const char*)xrtBufferView(&output).Data);
        if (!*business) result=UID_ERROR;
    } else if (!result) result=UID_ERROR;
    if (initialized) xrtBufferUnit(&output);
    free(events);
    return result;
}

static int convertComponentForm(const char* json, size_t size, const char* stem, const char* source,
                                const char* destination, int hasArchive, char** converted,
                                xide_form_sources* sources, char** business, xide_model_error* error)
{
    uid_context* registry=NULL;
    uid_document* form=NULL;
    uid_snapshot* snapshot=NULL;
    char* logic=NULL;
    int assetsChanged;
    int okay=uidContextCreate(&registry)==UID_OK && uidRegisterBuiltins(registry)==UID_OK &&
        uidDocumentLoad(registry,json,size,&form)==UID_OK &&
        xideFormRebaseAssets(form,source,destination,&assetsChanged)==UID_OK &&
        componentBusiness(form,stem,hasArchive,&logic)==UID_OK &&
        uidSnapshotCreate(form,&snapshot)==UID_OK && xideFormGenerate(snapshot,stem,sources)==UID_OK &&
        uidDocumentSerialize(form,converted,NULL)==UID_OK;
    if (snapshot) uidSnapshotDestroy(snapshot);
    if (form) uidDocumentDestroy(form);
    if (registry) uidContextDestroy(registry);
    if (okay && business) *business=logic;
    else free(logic);
    if (!okay) xideFormSourcesClear(sources);
    return okay ? 1 : failure(error,XIDE_MODEL_INVALID,"UIDesign 组件窗体的属性、控件层级或事件绑定无法导入。",0);
}

static int convertLegacyForm(const char* json, size_t size, const char* stem, const char* source, const char* destination,
                             int hasArchive, char** converted, xide_form_sources* sources, char** business,
                             xide_model_error* error)
{
    *converted = NULL;
    *sources = (xide_form_sources){0};
    if (!json || !size || size > UID_MAX_DOCUMENT_BYTES || memchr(json, 0, size) || !xideFormStemValid(stem))
        return failure(error, XIDE_MODEL_INVALID, "请提供有效的旧设计文件和窗体名称。", 0);
    xvalue* root = xrtJsonParse((xstrview){json, size});
    xvalue* list = field(field(root, "model"), "nodes");
    const char* format = text(field(root, "format"));
    if (format && !strcmp(format,"xui.uidesign.component")) {
        xrtValueRelease(root);
        return convertComponentForm(json,size,stem,source,destination,hasArchive,converted,sources,business,error);
    }
    if (size > LEGACY_V1_DOCUMENT_BYTES) {
        xrtValueRelease(root);
        return failure(error, XIDE_MODEL_INVALID, "UIDesign v1 设计文件超过 16 MiB。", 0);
    }
    int version;
    if (hasArchive || !format || strcmp(format, "xui.uidesign") || !integer(root, "version", &version) || version != 1 ||
        !list || xrtValueType(list) != XVALUE_ARRAY || xrtValueCount(list) >= UID_MAX_NODES) {
        xrtValueRelease(root);
        return failure(error, XIDE_MODEL_INVALID, "需要有效的 UIDesign v1 设计文件或 Shell 项目。", 0);
    }
    legacy_node nodes[UID_MAX_NODES] = {0};
    int count = (int)xrtValueCount(list), failedNode = 0;
    const char* message = "旧设计的控件层级或属性无效。";
    int valid = 1;
    for (int i = 0; valid && i < count; ++i) {
        legacy_node* node = &nodes[i];
        node->source = xrtValueArrayAt(list, i);
        xvalue* properties = field(node->source, "properties");
        valid = (!properties || xrtValueType(properties) == XVALUE_ARRAY) &&
                integer(node->source, "id", &node->id) && node->id > 0 && !findNode(nodes, i, node->id) &&
                integer(node->source, "parentId", &node->parent) && node->parent >= 0;
        failedNode = node->id;
        if (!valid) break;
        node->type = controlType(node->source);
        if (!node->type) { valid = 0; message = "当前窗体设计器还不支持该控件类型。"; }
        for (int j = i - 1; j >= 0; --j) {
            if (nodes[j].parent == node->parent) {
                node->previousSibling = &nodes[j];
                break;
            }
        }
    }
    uid_context* registry = NULL;
    uid_document *target = NULL, *roundtrip = NULL;
    uid_snapshot* snapshot = NULL;
    char* initial = NULL;
    char* encoded = NULL;
    int width = LEGACY_V1_ARTBOARD_WIDTH, height = LEGACY_V1_ARTBOARD_HEIGHT;
    valid = valid && uidContextCreate(&registry) == UID_OK && uidRegisterBuiltins(registry) == UID_OK &&
        uidDocumentCreate(registry, uidIdentifierValid(stem) ? stem : "ImportedForm", &target) == UID_OK &&
        uidBegin(target, "Import legacy form") == UID_OK;
    for (int done = 0; valid && done < count;) {
        int previous = done;
        for (int i = 0; valid && i < count; ++i) {
            legacy_node* node = &nodes[i];
            if (node->converted) continue;
            /* A parent can appear after its children in a saved legacy document. */
            if (node->previousSibling && !node->previousSibling->converted) continue;
            legacy_node* parent = findNode(nodes, count, node->parent);
            if (node->parent && (!parent || !parent->converted)) continue;
            failedNode = node->id;
            int result = addNode(target, node, parent, &width, &height);
            valid = result == UID_OK;
            if (result == UID_UNSUPPORTED) message = "此控件的布局无法完整导入，请检查窗格数量或投放位置。";
            if (valid) ++done;
        }
        if (done == previous) valid = 0;
    }
    if (valid) {
        failedNode = 0;
        int assetsChanged;
        valid = uidSetProperty(target, uidDocumentRoot(target), "text", uidString(stem)) == UID_OK &&
            uidSetProperty(target, uidDocumentRoot(target), "width", uidNumber(width < 4096 ? width : 4096)) == UID_OK &&
            uidSetProperty(target, uidDocumentRoot(target), "height", uidNumber(height < 4096 ? height : 4096)) == UID_OK &&
            xideFormRebaseAssets(target,source,destination,&assetsChanged)==UID_OK &&
            uidCommit(target) == UID_OK && uidDocumentSerialize(target, &initial, NULL) == UID_OK;
    }
    xvalue* model = valid ? xrtJsonParse(stringView(initial)) : NULL;
    size_t bytes = 0;
    if (model && preserveOriginals(model, nodes, count)) encoded = xrtJsonStringify(model, false, &bytes);
    if (encoded && uidDocumentLoad(registry, encoded, bytes, &roundtrip) == UID_OK &&
        uidSnapshotCreate(roundtrip, &snapshot) == UID_OK && xideFormGenerate(snapshot, stem, sources) == UID_OK)
        (void)uidDocumentSerialize(roundtrip, converted, NULL);
    if (!*converted) xideFormSourcesClear(sources);
    if (snapshot) uidSnapshotDestroy(snapshot);
    if (roundtrip) uidDocumentDestroy(roundtrip);
    if (target) uidDocumentDestroy(target);
    if (registry) uidContextDestroy(registry);
    uidFree(initial);
    xrtFree(encoded);
    xrtValueRelease(model);
    xrtValueRelease(root);
    return *converted ? 1 : failure(error, XIDE_MODEL_INVALID, message, failedNode);
}

int xideLegacyFormConvert(const char* json, size_t size, const char* stem, char** converted,
                          xide_form_sources* sources, xide_model_error* error)
{
    return convertLegacyForm(json,size,stem,NULL,NULL,0,converted,sources,NULL,error);
}

static int readBundleLength(const char** cursor, const char* end, size_t limit, size_t* length)
{
    const char* p=*cursor;
    if (p==end || *p<'0' || *p>'9') return 0;
    size_t value=0;
    while (p!=end && *p>='0' && *p<='9') {
        unsigned digit=(unsigned)(*p++-'0');
        if (value>(limit-digit)/10) return 0;
        value=value*10+digit;
    }
    if (p==end || *p!='\n') return 0;
    *length=value;
    *cursor=p+1;
    return 1;
}

static int importLegacyForm(xide_document_store* store, const char* source, const char* destination,
                            xide_model_error* error)
{
    char stem[XIDE_FORM_STEM_CAPACITY];
    if (!store || !source || !destination || !xideFormStem(destination, stem) || xidePathEqual(source, destination))
        return failure(error, XIDE_MODEL_INVALID, "请选择一个有效的新 .xform.json 文件。", 0);
    if (xideDocumentsSourcesHeld(store))
        return failure(error, XIDE_MODEL_CONFLICT, "源码事务正在处理文件，暂时无法导入窗体。", 0);
    xide_text_file original = {0};
    if (!xideTextFileReadLimit(source,UID_MAX_DOCUMENT_BYTES+LEGACY_SHELL_CODE_BYTES+64u,&original,error)) return 0;
    const char* archived=NULL;
    const char* raw=(const char*)original.raw+(original.bom ? 3 : 0);
    const char* end=(const char*)original.raw+original.rawLength;
    const char* design=raw;
    size_t designSize=(size_t)(end-raw);
    static const char bundle[]="UIDSHELL1\n";
    if ((size_t)(end-raw)>=sizeof(bundle)-1 && !memcmp(raw,bundle,sizeof(bundle)-1)) {
        design=raw+sizeof(bundle)-1;
        size_t codeSize;
        if (!readBundleLength(&design,end,UID_MAX_DOCUMENT_BYTES,&designSize) || !designSize ||
            !readBundleLength(&design,end,LEGACY_SHELL_CODE_BYTES,&codeSize) || designSize>(size_t)(end-design) ||
            codeSize!=(size_t)(end-design)-designSize) {
            xideTextFileClear(&original);
            return failure(error,XIDE_MODEL_INVALID,"UIDesign 项目中的设计或 C 源码长度无效。",0);
        }
        archived=design+designSize;
    }
    char *json=NULL,*logic=NULL;
    xide_form_sources generated = {0};
    int okay=convertLegacyForm(design,designSize,stem,source,destination,archived!=NULL,&json,&generated,&logic,error);
    char business[XIDE_FORM_STEM_CAPACITY+320];
    snprintf(business, sizeof(business),
             "import xui\nfrom \"./%s.designer.xl\" import FormControls\n\n// 双击设计画布上的控件即可添加事件。\n", stem);
    if (okay) okay=xideFormPublishNew(store,destination,json,&generated,logic ? logic : business,archived,error);
    xideTextFileClear(&original);
    free(logic);
    xideFormSourcesClear(&generated);
    uidFree(json);
    return okay;
}

int xideLegacyFormImport(xide_document_store* store, const char* source, const char* destination,
                         xide_model_error* error)
{
    xerror* previous = xrtTakeError();
    int okay = importLegacyForm(store, source, destination, error);
    xrtSetErrorTake(previous);
    return okay;
}
