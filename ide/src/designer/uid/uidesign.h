#ifndef UIDESIGN_H
#define UIDESIGN_H
/* UIDesign: UTF-8 C API. All mutation and callbacks run on the host UI
 * thread. Returned views are borrowed until the next mutation. No XUI types
 * or editor-private structs are part of the document API. */
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#define UID_API_VERSION 2u
#define UID_ID_CAPACITY 64
/* The standalone UIDesign model accepts 512 controls. The IDE also stores
 * a form root in the same node list. */
#define UID_MAX_NODES (512 + 1)
#define UID_MAX_PROPERTIES 192
#define UID_MAX_EVENTS 8
#define UID_MAX_EVENT_ARGS 4
#define UID_MAX_CHOICES 32
#define UID_MAX_TEXT 4096
#define UID_MAX_LIST_ROWS 256
#define UID_MAX_TREE_ITEMS 256
#define UID_MAX_TABLE_COLUMNS 64
#define UID_MAX_TABLE_ROWS 64
#define UID_MAX_TABLE_MERGES 512
#define UID_MAX_DOCK_WINDOWS 64
#define UID_MAX_SPLIT_PANES 16
#define UID_MAX_TABS_PAGES 32
#define UID_MAX_ACCORDION_SECTIONS 16
/* Converted forms store both editable properties and the original control data. */
#define UID_MAX_DOCUMENT_BYTES (32u * 1024u * 1024u)
typedef uint64_t uid_id;
typedef struct uid_context uid_context;
typedef struct uid_document uid_document;
typedef struct uid_snapshot uid_snapshot;
enum {
    UID_OK = 0,
    UID_ERROR = -1,
    UID_INVALID = -2,
    UID_NOT_FOUND = -3,
    UID_LIMIT = -4,
    UID_BUSY = -5,
    UID_UNSUPPORTED = -6,
    UID_CONFLICT = -7
};
enum { UID_STRING = 1, UID_NUMBER, UID_BOOL, UID_COLOR, UID_ARRAY };
enum { UID_READONLY = 1, UID_HIDDEN = 2, UID_MULTIEDIT = 4, UID_CUSTOM_EDITOR = 8, UID_INTEGER = 16 };
enum { UID_CONTAINER = 1, UID_ROOT = 2 };
typedef struct uid_value {
    int kind;
    double number;
    const char *text;
} uid_value;
typedef struct uid_choice {
    const char *name;
    int value;
} uid_choice;
typedef struct uid_property_desc {
    const char *id, *name, *category, *description;
    uid_value initial;
    uint32_t flags;
    double minimum, maximum;
    int (*validate)(const uid_document *, uid_id, const uid_value *, void *);
    void *user;
    const uid_choice *choices;
    int choice_count;
} uid_property_desc;
typedef struct uid_event_desc {
    const char *id, *name, *description;
    int argument_kind;
    int additional_argument_kinds[UID_MAX_EVENT_ARGS - 1]; /* Zero ends the signature. */
} uid_event_desc;
typedef struct uid_control_desc {
    size_t size;
    uint32_t version;
    const char *id, *name, *name_prefix, *default_event;
    uint32_t flags;
    const uid_property_desc *properties;
    int property_count;
    const uid_event_desc *events;
    int event_count;
} uid_control_desc;
typedef struct uid_node_info {
    uid_id id, parent;
    const char *type, *name, *slot;
    int property_count, binding_count;
} uid_node_info;
typedef struct uid_binding {
    char event_id[UID_ID_CAPACITY], handler[UID_ID_CAPACITY];
} uid_binding;
typedef struct uid_change {
    uid_id node;
    const char *property;
    uid_value value;
} uid_change;
enum { UID_LIST_INHERIT, UID_LIST_UNSELECTED, UID_LIST_SELECTED };
typedef struct uid_list_row {
    int id, enabled;
    char *text;
    int selection;
} uid_list_row;
typedef struct uid_list_rows {
    int count;
    uid_list_row items[UID_MAX_LIST_ROWS];
} uid_list_rows;

typedef struct uid_tree_item {
    int id, parent;
    int expanded, enabled, icon, checkbox, checked;
    char *text;
    int value, leaf;
} uid_tree_item;
typedef struct uid_tree_items {
    int count;
    uid_tree_item items[UID_MAX_TREE_ITEMS];
} uid_tree_items;
int uidTreeItemsRead(const char *json, uid_tree_items *);
int uidTreeItemsWrite(const uid_tree_items *, char **json);
void uidTreeItemsClear(uid_tree_items *);
int uidTreeFind(const uid_tree_items *, int id);
int uidTreeDepth(const uid_tree_items *, int index);
int uidTreeHasChildren(const uid_tree_items *, int id);
int uidTreeInitialVisible(const uid_tree_items *, int id);
int uidTreeIsDescendant(const uid_tree_items *, int index, int ancestor);
int uidTreeMoveItem(uid_tree_items *, int id, int parent, int before);

enum { UID_SECTION_NONE, UID_SECTION_TABS, UID_SECTION_ACCORDION, UID_SECTION_CAROUSEL };
typedef struct uid_section {
    int id, enabled;
    int dirty, expanded, value;
    double icon_x, icon_y, icon_width, icon_height;
    char *title, *icon;
} uid_section;
typedef struct uid_sections {
    int count;
    uid_section items[UID_MAX_TABS_PAGES];
} uid_sections;
int uidSectionKind(const char *control);
const char *uidSectionProperty(int kind);
int uidSectionSlotId(const char *slot);
int uidSectionIndex(const uid_sections *, int id);
int uidSectionLimit(int kind);
void uidSectionsClear(uid_sections *);
int uidSectionsRead(const char *json, int kind, uid_sections *);
int uidSectionsWrite(const uid_sections *, int kind, char **json);
int uidSectionsGet(const uid_document *, uid_id, int kind, uid_sections *);
double uidSectionContentHeight(const uid_document *, uid_id, int id);
enum { UID_COLUMN_TEXT, UID_COLUMN_NUMBER, UID_COLUMN_CHECKBOX, UID_COLUMN_INTEGER, UID_COLUMN_MULTILINE,
       UID_COLUMN_DATE, UID_COLUMN_TIME, UID_COLUMN_DATETIME, UID_COLUMN_ENUM, UID_COLUMN_COLOR, UID_COLUMN_PICKER,
       UID_COLUMN_CUSTOM, UID_COLUMN_FILE, UID_COLUMN_IMAGE, UID_COLUMN_TYPES };
enum { UID_EDIT_MIN=1, UID_EDIT_MAX=2, UID_EDIT_STEP=4, UID_EDIT_PRECISION=8, UID_EDIT_NULLABLE=16 };
typedef struct uid_table_editor_numbers {
    unsigned present;
    double minimum, maximum, step;
    int precision, nullable;
} uid_table_editor_numbers;
typedef struct uid_table_column {
    int id, type, resizable;
    double width;
    char *title, *key;
    int hidden, align, has_limits, has_style;
    double minimum, maximum;
    uint32_t background, text_color, grid_color;
    uid_table_editor_numbers editor;
} uid_table_column;
typedef struct uid_table_columns {
    int count;
    uid_table_column items[UID_MAX_TABLE_COLUMNS];
} uid_table_columns;
typedef struct uid_table_cell {
    int column;
    char *text;
} uid_table_cell;
typedef struct uid_table_row {
    int id, count;
    uid_table_cell cells[UID_MAX_TABLE_COLUMNS];
} uid_table_row;
typedef struct uid_table_rows {
    int count;
    uid_table_row items[UID_MAX_TABLE_ROWS];
} uid_table_rows;
int uidTableRowsRead(const char *json, uid_table_rows *);
int uidTableRowsWrite(const uid_table_rows *, char **out);
void uidTableRowsClear(uid_table_rows *);
void uidTableRowClear(uid_table_row *);
const char *uidTableRowText(const uid_table_row *, int column);
int uidTableRowSetText(uid_table_row *, int column, const char *text);
/* Styles use the same stable row and column identifiers as the sample records. */
typedef struct uid_table_style {
    int row, column; /* Column is zero for a row style. */
    double height;
    int selected, disabled, editing, invalid, dirty, type, row_span, column_span;
    char *tooltip;
    int has_colors;
    uint32_t background, text_color, grid_color;
} uid_table_style;
typedef struct uid_table_styles {
    int count;
    uid_table_style *items;
} uid_table_styles;
uid_table_style uidTableStyleDefault(int row, int column);
int uidTableStylesRead(const char *json, int cells, uid_table_styles *out);
int uidTableStylesWrite(const uid_table_styles *, int cells, char **out);
void uidTableStylesClear(uid_table_styles *);
void uidTableStylesRemove(uid_table_styles *, int index);
uid_table_style *uidTableStyleFind(const uid_table_styles *, int row, int column);
int uidTableStylesAppend(uid_table_styles *, uid_table_style);
typedef struct uid_table_merge {
    int row, column, rows, columns, enabled;
} uid_table_merge;
typedef struct uid_table_merges {
    int count;
    uid_table_merge items[UID_MAX_TABLE_MERGES];
} uid_table_merges;
int uidTableMergesRead(const char *json, uid_table_merges *);
int uidTableMergesWrite(const uid_table_merges *, char **out);
int uidTableMergeContains(const uid_table_merge *, int row, int column);
enum { UID_DOCK_DOCUMENT, UID_DOCK_LEFT, UID_DOCK_RIGHT, UID_DOCK_TOP, UID_DOCK_BOTTOM, UID_DOCK_REGIONS };
enum { UID_DOCK_DOCKED, UID_DOCK_AUTO_HIDE, UID_DOCK_FLOATING, UID_DOCK_HIDDEN };
typedef struct uid_dock_window {
    int id, region, active, closable;
    char *title, *pane, *content;
    int side, state, locked, has_bounds;
    double ratio, float_x, float_y, float_width, float_height;
} uid_dock_window;
typedef struct uid_dock_windows {
    int count;
    uid_dock_window items[UID_MAX_DOCK_WINDOWS];
} uid_dock_windows;
typedef struct uid_dock_window_move {
    int from, to;
} uid_dock_window_move;
typedef struct uid_dock_plan {
    int order[UID_MAX_DOCK_WINDOWS];
    int pane[UID_MAX_DOCK_WINDOWS];
    int side[UID_MAX_DOCK_WINDOWS];
} uid_dock_plan;
typedef struct uid_dock_bounds { double x, y, width, height; } uid_dock_bounds;
typedef struct uid_notice {
    uid_document *document;
    uint64_t document_id, revision;
    const char *command;
    int dirty, can_undo, can_redo;
} uid_notice;
typedef void (*uid_notify_proc)(const uid_notice *, void *);

uid_value uidString(const char *text);
uid_value uidNumber(double number);
uid_value uidBool(int value);
uid_value uidColor(uint32_t rgba);
uid_value uidArray(const char *json);
int uidListRowsRead(const char *json, uid_list_rows *out);
int uidListRowsWrite(const uid_list_rows *, char **out);
void uidListRowsClear(uid_list_rows *);
int uidListInitialSelection(const uid_list_rows *, int fallback, int multiple, int indices[UID_MAX_LIST_ROWS]);
int uidListMoveRow(uid_list_rows *, int from, int to, int initial);
int uidTableColumnsRead(const char *json, uid_table_columns *out);
int uidTableColumnsWrite(const uid_table_columns *, char **out);
void uidTableColumnClear(uid_table_column *);
void uidTableColumnsClear(uid_table_columns *);
int uidDockWindowsRead(const char *json, uid_dock_windows *out);
int uidDockWindowsWrite(const uid_dock_windows *, char **out);
void uidDockWindowsClear(uid_dock_windows *);
void uidDockWindowClear(uid_dock_window *);
int uidDockWindowIndex(const uid_dock_windows *, int window);
/* Apply the final records and move children of removed windows in one edit. */
int uidDockApplyWindows(uid_document *, uid_id parent, const char *json,
                        const uid_dock_window_move *, int move_count);
void uidDockPlan(const uid_dock_windows *, uid_dock_plan *);
void uidDockActivate(uid_dock_windows *, int index);
uid_dock_bounds uidDockFloatBounds(const uid_dock_window *);
int uidDockWindowHasChildren(const uid_document *, uid_id parent, int window);
int uidDockSlotId(const char *slot);
const char *uidDockRegionSizeProperty(int region);
enum { UID_SPLIT_GROW, UID_SPLIT_FIXED };
typedef struct uid_split_pane {
    int id, mode;
    double weight, fixed, minimum, maximum;
    char *title;
} uid_split_pane;
typedef struct uid_split_panes {
    int count;
    uid_split_pane items[UID_MAX_SPLIT_PANES];
} uid_split_panes;
int uidSplitPanesRead(const char *json, uid_split_panes *out);
int uidSplitPanesWrite(const uid_split_panes *, char **out);
void uidSplitPanesClear(uid_split_panes *);
int uidSplitPanesGet(const uid_document *, uid_id, uid_split_panes *, int *explicit_panes);
int uidSplitPaneId(const char *slot);
int uidSplitPaneIndex(const uid_split_panes *, int id);
int uidContextCreate(uid_context **out);
int uidContextDestroy(uid_context *context); /* BUSY while docs/snapshots/views live. */
const char *uidLastError(const uid_context *context);
int uidRegisterControl(uid_context *, const uid_control_desc *); /* copies metadata */
int uidRegisterBuiltins(uid_context *);
int uidControlCount(const uid_context *);
const uid_control_desc *uidControlAt(const uid_context *, int index);
const uid_control_desc *uidFindControl(const uid_context *, const char *type);
const uid_property_desc *uidFindProperty(const uid_context *, const char *type, const char *id);
const uid_event_desc *uidFindEvent(const uid_context *, const char *type, const char *id);
int uidEventArgumentKind(const uid_event_desc *, int index);
int uidSubscribe(uid_context *, uid_notify_proc, void *user, uint64_t *token);
void uidUnsubscribe(uid_context *, uint64_t token);

int uidDocumentCreate(uid_context *, const char *name, uid_document **out);
int uidDocumentLoad(uid_context *, const char *json, size_t size, uid_document **out);
int uidDocumentDestroy(uid_document *);
uint64_t uidDocumentId(const uid_document *);
uint64_t uidDocumentRevision(const uid_document *);
int uidDocumentDirty(const uid_document *);
/* Compare a serialized document against the canonical history checkpoint. */
int uidDocumentMatchesSaved(const uid_document *, const char *json);
uid_id uidDocumentRoot(const uid_document *);
int uidNodeCount(const uid_document *);
int uidNodeAt(const uid_document *, int index, uid_node_info *out);
int uidNodeGet(const uid_document *, uid_id, uid_node_info *out);
uid_id uidNodeFindName(const uid_document *, const char *name);
int uidGetProperty(const uid_document *, uid_id, const char *id, uid_value *out);
/* Enumerates persisted properties, including unknown extension data. Name is
 * node identity and is returned by uidNodeGet, not duplicated in this list. */
int uidGetPropertyAt(const uid_document *, uid_id, int index, const char **id, uid_value *out);
int uidGetBinding(const uid_document *, uid_id, const char *event_id, uid_binding *out);
int uidGetBindingAt(const uid_document *, uid_id, int index, uid_binding *out);
int uidValidateProperty(const uid_document *, uid_id, const char *, const uid_value *);
int uidBegin(uid_document *, const char *command);
int uidCommit(uid_document *);
int uidCancel(uid_document *);
int uidAddNode(uid_document *, const char *type, uid_id parent, const char *slot, uid_id *out);
int uidDeleteNode(uid_document *, uid_id);
int uidRenameNode(uid_document *, uid_id, const char *name);
int uidReparentNode(uid_document *, uid_id, uid_id parent, const char *slot);
int uidSetProperty(uid_document *, uid_id, const char *, uid_value);
int uidSetProperties(uid_document *, const uid_change *, int count);
int uidResetProperty(uid_document *, uid_id, const char *);
int uidSetBinding(uid_document *, uid_id, const char *event_id, const char *handler);
int uidCanUndo(const uid_document *);
int uidCanRedo(const uid_document *);
int uidUndo(uid_document *);
int uidRedo(uid_document *);
int uidDocumentSerialize(const uid_document *, char **out, size_t *size);
void uidFree(void *);
int uidSnapshotCreate(const uid_document *, uid_snapshot **out);
void uidSnapshotDestroy(uid_snapshot *);
const uid_document *uidSnapshotDocument(const uid_snapshot *);
uint64_t uidSnapshotRevision(const uid_snapshot *);
int uidDocumentMarkSaved(uid_document *, const uid_snapshot *); /* exact saved content */
int uidAcceptResult(const uid_document *, uint64_t document_id, uint64_t revision);
int uidIdentifierValid(const char *);

/* In-memory C backend. Does not write files or invoke a compiler. */
typedef struct uid_c_artifacts {
    char *header, *source;
    uint64_t revision;
} uid_c_artifacts;
int uidGenerateC(const uid_snapshot *, const char *symbol, uid_c_artifacts *out);
void uidCArtifactsFree(uid_c_artifacts *);
#ifdef __cplusplus
}
#endif
#endif
